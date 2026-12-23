#include "remote_index.h"

#include <furi.h>
#include <string.h>

#define REMOTE_INDEX_MAGIC   "IRRM"
#define REMOTE_INDEX_VERSION 2

struct RemoteIndex {
    File* file;
    uint32_t* offsets;
    uint8_t* flags;
    uint16_t* pool;
    uint32_t* start;
    uint16_t* len;
    IdentifyData data;
};

static bool rd(File* f, void* buf, size_t n) {
    return storage_file_read(f, buf, n) == n;
}

static bool rd16(File* f, uint16_t* v) {
    uint8_t b[2];
    if(!rd(f, b, 2)) return false;
    *v = (uint16_t)(b[0] | (b[1] << 8));
    return true;
}

static bool rd32(File* f, uint32_t* v) {
    uint8_t b[4];
    if(!rd(f, b, 4)) return false;
    *v = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    return true;
}

/* Length-prefixed string into dst (or skipped when dst is NULL). */
static bool rd_pstr(File* f, char* dst, size_t dst_size) {
    uint8_t n;
    if(!rd(f, &n, 1)) return false;
    size_t keep = 0;
    if(dst && dst_size) {
        keep = n < dst_size - 1 ? n : dst_size - 1;
        if(!rd(f, dst, keep)) return false;
        dst[keep] = '\0';
    }
    return n == keep || storage_file_seek(f, n - keep, false);
}

void remote_index_close(RemoteIndex* index) {
    if(!index) return;
    storage_file_close(index->file);
    storage_file_free(index->file);
    free(index->offsets);
    free(index->flags);
    free(index->pool);
    free(index->start);
    free(index->len);
    free(index);
}

RemoteIndex* remote_index_open(Storage* storage, const char* path, uint32_t expected_code_count) {
    RemoteIndex* index = malloc(sizeof(RemoteIndex));
    memset(index, 0, sizeof(RemoteIndex));
    index->file = storage_file_alloc(storage);
    File* f = index->file;

    bool ok = false;
    do {
        if(!storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) break;
        char magic[4];
        uint16_t version, reserved;
        uint32_t remotes, codes;
        if(!rd(f, magic, 4) || memcmp(magic, REMOTE_INDEX_MAGIC, 4) != 0) break;
        if(!rd16(f, &version) || version != REMOTE_INDEX_VERSION) break;
        if(!rd16(f, &reserved) || !rd32(f, &remotes) || !rd32(f, &codes)) break;
        if(remotes == 0 || remotes > 0xFFFE || codes != expected_code_count || codes > 0xFFFF) break;

        index->flags = malloc(codes);
        index->offsets = malloc(remotes * sizeof(uint32_t));
        index->start = malloc(remotes * sizeof(uint32_t));
        index->len = malloc(remotes * sizeof(uint16_t));
        if(!rd(f, index->flags, codes)) break;
        bool offsets_ok = true;
        for(uint32_t r = 0; r < remotes && offsets_ok; r++) {
            offsets_ok = rd32(f, &index->offsets[r]);
        }
        if(!offsets_ok) break;

        /* Pass 1: sizes. Pass 2: read code sets into one pool. */
        uint32_t pool_len = 0;
        bool sizes_ok = true;
        for(uint32_t r = 0; r < remotes && sizes_ok; r++) {
            sizes_ok = storage_file_seek(f, index->offsets[r], true) && rd_pstr(f, NULL, 0) &&
                       rd_pstr(f, NULL, 0) && rd_pstr(f, NULL, 0) && rd16(f, &index->len[r]);
            index->start[r] = pool_len;
            pool_len += index->len[r];
        }
        if(!sizes_ok) break;

        index->pool = malloc((pool_len ? pool_len : 1) * sizeof(uint16_t));
        bool pool_ok = true;
        for(uint32_t r = 0; r < remotes && pool_ok; r++) {
            uint16_t n;
            pool_ok = storage_file_seek(f, index->offsets[r], true) && rd_pstr(f, NULL, 0) &&
                      rd_pstr(f, NULL, 0) && rd_pstr(f, NULL, 0) && rd16(f, &n) &&
                      rd(f, index->pool + index->start[r], n * sizeof(uint16_t));
        }
        if(!pool_ok) break;

        index->data = (IdentifyData){
            .remote_count = (uint16_t)remotes,
            .code_count = (uint16_t)codes,
            .code_flags = index->flags,
            .codes_pool = index->pool, /* file is little endian, like the MCU */
            .remote_start = index->start,
            .remote_len = index->len,
        };
        ok = true;
    } while(false);

    if(!ok) {
        remote_index_close(index);
        return NULL;
    }
    return index;
}

const IdentifyData* remote_index_identify_data(const RemoteIndex* index) {
    return &index->data;
}

bool remote_index_get_names(
    RemoteIndex* index,
    uint16_t remote,
    char* name,
    size_t name_size,
    char* file_name,
    size_t file_name_size) {
    if(remote >= index->data.remote_count) return false;
    File* f = index->file;
    return storage_file_seek(f, index->offsets[remote], true) && rd_pstr(f, name, name_size) &&
           rd_pstr(f, file_name, file_name_size);
}

bool remote_index_get_source(RemoteIndex* index, uint16_t remote, char* source, size_t source_size) {
    if(!remote_index_get_names(index, remote, NULL, 0, NULL, 0)) return false;
    return rd_pstr(index->file, source, source_size);
}

uint16_t remote_index_buttons_begin(RemoteIndex* index, uint16_t remote) {
    if(!remote_index_get_source(index, remote, NULL, 0)) return 0;
    File* f = index->file;
    uint16_t n_unique, n_buttons;
    if(!rd16(f, &n_unique)) return 0;
    if(!storage_file_seek(f, n_unique * sizeof(uint16_t), false)) return 0;
    if(!rd16(f, &n_buttons)) return 0;
    return n_buttons;
}

bool remote_index_buttons_next(
    RemoteIndex* index,
    char* button,
    size_t button_size,
    uint16_t* code_index) {
    return rd_pstr(index->file, button, button_size) && rd16(index->file, code_index);
}
