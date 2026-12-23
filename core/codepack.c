#include "codepack.h"

#include <furi.h>
#include <string.h>

#define CODEPACK_MAGIC       "IRPK"
#define CODEPACK_VERSION     1
#define CODEPACK_HEADER_SIZE 12 /* magic + version + reserved + count */

struct Codepack {
    File* file;
    uint32_t count;
    uint32_t* timings; /* CODEPACK_MAX_RAW_TIMINGS scratch buffer for raw codes */
};

static bool read_exact(File* file, void* buf, size_t size) {
    return storage_file_read(file, buf, size) == size;
}

static bool read_u8(File* file, uint8_t* v) {
    return read_exact(file, v, sizeof(*v));
}

static bool read_u16(File* file, uint16_t* v) {
    uint8_t b[2];
    if(!read_exact(file, b, sizeof(b))) return false;
    *v = (uint16_t)(b[0] | (b[1] << 8));
    return true;
}

static bool read_u32(File* file, uint32_t* v) {
    uint8_t b[4];
    if(!read_exact(file, b, sizeof(b))) return false;
    *v = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    return true;
}

/* Length-prefixed string; truncated to fit dst, remainder skipped. */
static bool read_pstr(File* file, char* dst, size_t dst_size) {
    uint8_t len;
    if(!read_u8(file, &len)) return false;
    size_t keep = len < dst_size - 1 ? len : dst_size - 1;
    if(!read_exact(file, dst, keep)) return false;
    dst[keep] = '\0';
    if(len > keep && !storage_file_seek(file, len - keep, false)) return false;
    return true;
}

Codepack* codepack_open(Storage* storage, const char* path) {
    Codepack* pack = malloc(sizeof(Codepack));
    pack->file = storage_file_alloc(storage);
    pack->timings = NULL;
    pack->count = 0;

    bool ok = false;
    do {
        if(!storage_file_open(pack->file, path, FSAM_READ, FSOM_OPEN_EXISTING)) break;
        char magic[4];
        uint16_t version, reserved;
        if(!read_exact(pack->file, magic, sizeof(magic))) break;
        if(memcmp(magic, CODEPACK_MAGIC, sizeof(magic)) != 0) break;
        if(!read_u16(pack->file, &version) || version != CODEPACK_VERSION) break;
        if(!read_u16(pack->file, &reserved)) break;
        if(!read_u32(pack->file, &pack->count) || pack->count == 0) break;
        ok = true;
    } while(false);

    if(!ok) {
        codepack_close(pack);
        return NULL;
    }
    pack->timings = malloc(sizeof(uint32_t) * CODEPACK_MAX_RAW_TIMINGS);
    return pack;
}

void codepack_close(Codepack* pack) {
    if(!pack) return;
    storage_file_close(pack->file);
    storage_file_free(pack->file);
    free(pack->timings);
    free(pack);
}

uint32_t codepack_count(const Codepack* pack) {
    return pack->count;
}

bool codepack_load(Codepack* pack, uint32_t index, IrCode* out) {
    if(index >= pack->count) return false;
    File* file = pack->file;

    uint32_t offset;
    if(!storage_file_seek(file, CODEPACK_HEADER_SIZE + index * sizeof(uint32_t), true)) return false;
    if(!read_u32(file, &offset)) return false;
    if(!storage_file_seek(file, offset, true)) return false;

    uint8_t kind;
    if(!read_u8(file, &kind)) return false;
    if(!read_pstr(file, out->brand, sizeof(out->brand))) return false;
    if(!read_pstr(file, out->button, sizeof(out->button))) return false;
    if(!read_u16(file, &out->shared)) return false;

    if(kind == IrCodeKindParsed) {
        out->kind = IrCodeKindParsed;
        out->timings = NULL;
        out->timings_cnt = 0;
        if(!read_pstr(file, out->protocol, sizeof(out->protocol))) return false;
        if(!read_u32(file, &out->address)) return false;
        if(!read_u32(file, &out->command)) return false;
        return true;
    }

    if(kind == IrCodeKindRaw) {
        uint16_t duty_permille, count;
        out->kind = IrCodeKindRaw;
        out->protocol[0] = '\0';
        if(!read_u32(file, &out->frequency)) return false;
        if(!read_u16(file, &duty_permille)) return false;
        if(!read_u16(file, &count) || count == 0 || count > CODEPACK_MAX_RAW_TIMINGS) return false;
        if(!read_exact(file, pack->timings, count * sizeof(uint32_t))) return false;
        out->duty_cycle = duty_permille / 1000.0f;
        out->timings_cnt = count;
        out->timings = pack->timings; /* pack is little endian, like the MCU */
        return true;
    }

    return false;
}
