#pragma once

/**
 * Reader for .irpk code packs produced by tools/build_codepack.py.
 *
 * Packs have an offset table, so any code can be loaded by index with two
 * seeks; nothing but the current code is kept in RAM.
 */

#include <stdbool.h>
#include <stdint.h>
#include <storage/storage.h>

#define CODEPACK_MAX_RAW_TIMINGS 1024 /* keep in sync with MAX_RAW_TIMINGS */
#define CODEPACK_STR_LEN         48
#define CODEPACK_PROTO_LEN       16

typedef enum {
    IrCodeKindParsed = 0,
    IrCodeKindRaw = 1,
} IrCodeKind;

typedef struct {
    IrCodeKind kind;
    char brand[CODEPACK_STR_LEN];
    char button[CODEPACK_STR_LEN];
    uint16_t shared; /* number of IRDB remotes that contain this code */

    /* IrCodeKindParsed */
    char protocol[CODEPACK_PROTO_LEN];
    uint32_t address;
    uint32_t command;

    /* IrCodeKindRaw: timings point into the pack's buffer, valid until next load */
    uint32_t frequency;
    float duty_cycle;
    uint16_t timings_cnt;
    const uint32_t* timings;
} IrCode;

typedef struct Codepack Codepack;

/** Open a pack; returns NULL if missing or malformed. */
Codepack* codepack_open(Storage* storage, const char* path);

void codepack_close(Codepack* pack);

uint32_t codepack_count(const Codepack* pack);

/** Load code #index into out. Returns false on I/O or format errors. */
bool codepack_load(Codepack* pack, uint32_t index, IrCode* out);
