#include "subghz_pack.h"

#include <furi.h>

#define SUBGHZ_PACK_VERSION     1
#define SUBGHZ_PACK_HEADER_SIZE 7 /* "SGPK" u8 version u16 count */
#define SUBGHZ_PACK_CODE_HEAD   8 /* u8 kind, u8 preset, u32 frequency, u16 size */
#define SUBGHZ_PACK_BUFFER_SIZE (SUBGHZ_PACK_MAX_RAW_TIMINGS * sizeof(int32_t))

struct SubGhzPack {
    File* file;
    uint16_t count;
    uint16_t next;
    uint32_t* offsets; /* [count], built by the first subghz_pack_load() */
    /* int32_t so raw timings can be used in place */
    int32_t buffer[SUBGHZ_PACK_MAX_RAW_TIMINGS];
};

static bool read_exact(File* file, void* out, size_t size) {
    return storage_file_read(file, out, size) == size;
}

SubGhzPack* subghz_pack_open(Storage* storage, const char* path) {
    SubGhzPack* pack = malloc(sizeof(SubGhzPack));
    pack->file = storage_file_alloc(storage);
    pack->next = 0;
    pack->offsets = NULL;

    /* "SGPK" u8 version u16 count (little endian, like the MCU) */
    uint8_t header[SUBGHZ_PACK_HEADER_SIZE];
    if(storage_file_open(pack->file, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
       read_exact(pack->file, header, sizeof(header)) && memcmp(header, "SGPK", 4) == 0 &&
       header[4] == SUBGHZ_PACK_VERSION) {
        pack->count = (uint16_t)(header[5] | (header[6] << 8));
        return pack;
    }
    subghz_pack_close(pack);
    return NULL;
}

void subghz_pack_close(SubGhzPack* pack) {
    if(!pack) return;
    storage_file_close(pack->file);
    storage_file_free(pack->file);
    free(pack->offsets);
    free(pack);
}

uint16_t subghz_pack_count(const SubGhzPack* pack) {
    return pack->count;
}

bool subghz_pack_next(SubGhzPack* pack, SubGhzCode* out) {
    if(pack->next >= pack->count) return false;

    uint8_t head[SUBGHZ_PACK_CODE_HEAD];
    if(!read_exact(pack->file, head, sizeof(head))) return false;
    uint16_t size = (uint16_t)(head[6] | (head[7] << 8));
    if(size == 0 || size > SUBGHZ_PACK_BUFFER_SIZE) return false;
    if(!read_exact(pack->file, pack->buffer, size)) return false;
    pack->next++;

    memset(out, 0, sizeof(*out));
    out->frequency = (uint32_t)head[2] | ((uint32_t)head[3] << 8) | ((uint32_t)head[4] << 16) |
                     ((uint32_t)head[5] << 24);
    if(head[1] > SubGhzCodePresetOok270) return false;
    out->preset = head[1];

    if(head[0] == SubGhzCodeKindKey) {
        out->kind = SubGhzCodeKindKey;
        out->key_text = (const char*)pack->buffer;
        out->key_text_len = size;
        return true;
    }
    if(head[0] == SubGhzCodeKindRaw && size % sizeof(int32_t) == 0) {
        out->kind = SubGhzCodeKindRaw;
        out->timings = pack->buffer;
        out->timings_cnt = size / sizeof(int32_t);
        return true;
    }
    return false;
}

static bool subghz_pack_build_offsets(SubGhzPack* pack) {
    uint32_t* offsets = malloc((pack->count ? pack->count : 1) * sizeof(uint32_t));
    uint32_t position = SUBGHZ_PACK_HEADER_SIZE;
    for(uint16_t i = 0; i < pack->count; i++) {
        uint8_t head[SUBGHZ_PACK_CODE_HEAD];
        if(!storage_file_seek(pack->file, position, true) ||
           !read_exact(pack->file, head, sizeof(head))) {
            free(offsets);
            return false;
        }
        offsets[i] = position;
        position += SUBGHZ_PACK_CODE_HEAD + (uint32_t)(head[6] | (head[7] << 8));
    }
    pack->offsets = offsets;
    return true;
}

bool subghz_pack_load(SubGhzPack* pack, uint16_t index, SubGhzCode* out) {
    if(index >= pack->count) return false;
    if(!pack->offsets && !subghz_pack_build_offsets(pack)) return false;
    if(!storage_file_seek(pack->file, pack->offsets[index], true)) return false;
    pack->next = index;
    return subghz_pack_next(pack, out);
}
