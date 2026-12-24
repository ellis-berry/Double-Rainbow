#pragma once

/**
 * Reader for .sgpk Sub-GHz packs produced by tools/build_subghz_universal.py.
 *
 * Packs are read front to back with subghz_pack_next(), or by index with
 * subghz_pack_load(); only the current code is kept in RAM.
 */

#include <stdbool.h>
#include <stdint.h>
#include <storage/storage.h>

#define SUBGHZ_PACK_MAX_RAW_TIMINGS 2048 /* keep in sync with RAW_MAX_TIMINGS */

typedef enum {
    SubGhzCodeKindKey = 0, /* Flipper key-file text for a protocol encoder */
    SubGhzCodeKindRaw = 1, /* timings */
} SubGhzCodeKind;

typedef enum {
    SubGhzCodePresetOok650 = 0,
    SubGhzCodePresetOok270 = 1,
} SubGhzCodePreset;

/** One code. The pointers go into the pack's buffer and are valid until the
 * next subghz_pack_next() or subghz_pack_close(). */
typedef struct {
    SubGhzCodeKind kind;
    SubGhzCodePreset preset;
    uint32_t frequency; /* Hz */

    /* SubGhzCodeKindKey: "Protocol: ..\nBit: ..\n..", not NUL-terminated */
    const char* key_text;
    uint16_t key_text_len;

    /* SubGhzCodeKindRaw: microseconds, positive = carrier on */
    const int32_t* timings;
    uint16_t timings_cnt;
} SubGhzCode;

typedef struct SubGhzPack SubGhzPack;

/** Open a pack; returns NULL if missing or malformed. */
SubGhzPack* subghz_pack_open(Storage* storage, const char* path);

void subghz_pack_close(SubGhzPack* pack);

uint16_t subghz_pack_count(const SubGhzPack* pack);

/** Read the next code. Returns false at the end or on I/O or format errors. */
bool subghz_pack_next(SubGhzPack* pack, SubGhzCode* out);

/** Load code #index; subghz_pack_next() continues after it. The first call
 * scans the pack once to find where each code starts. */
bool subghz_pack_load(SubGhzPack* pack, uint16_t index, SubGhzCode* out);
