#include "subghz_pack.h"

#include <furi.h>

#define SUBGHZ_PACK_VERSION     1
#define SUBGHZ_PACK_BUFFER_SIZE (SUBGHZ_PACK_MAX_RAW_TIMINGS * sizeof(int32_t))

struct SubGhzPack {
    File* file;
    uint16_t count;
    uint16_t next;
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

    /* "SGPK" u8 version u16 count (little endian, like the MCU) */
    uint8_t header[7];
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
    free(pack);
}

uint16_t subghz_pack_count(const SubGhzPack* pack) {
    return pack->count;
}

bool subghz_pack_next(SubGhzPack* pack, SubGhzCode* out) {
    if(pack->next >= pack->count) return false;

    /* u8 kind, u8 preset, u32 frequency, u16 size */
    uint8_t head[8];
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
