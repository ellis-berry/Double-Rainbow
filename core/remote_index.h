#pragma once

/**
 * Reader for .irrm remote indexes (tools/build_codepack.py --remotes-out).
 *
 * A remote index describes every IRDB remote as buttons that point at codes
 * in the matching .irpk pack (shared, never duplicated). Code-set membership
 * is loaded into RAM for identification; names and button lists are read
 * from the SD card on demand.
 */

#include <storage/storage.h>
#include "identify.h"

#define REMOTE_INDEX_NAME_LEN   48
#define REMOTE_INDEX_SOURCE_LEN 96

typedef struct RemoteIndex RemoteIndex;

/** Open and load an index; NULL if missing/malformed or code_count mismatches. */
RemoteIndex* remote_index_open(Storage* storage, const char* path, uint32_t expected_code_count);
void remote_index_close(RemoteIndex* index);

/** Membership data for the identify engine (owned by the index). */
const IdentifyData* remote_index_identify_data(const RemoteIndex* index);

/** Display name and default file name of remote r (either may be NULL). */
bool remote_index_get_names(
    RemoteIndex* index,
    uint16_t remote,
    char* name,
    size_t name_size,
    char* file_name,
    size_t file_name_size);

/** IRDB path the remote came from, e.g. "LED_Lighting/Tween/Tween.ir". */
bool remote_index_get_source(RemoteIndex* index, uint16_t remote, char* source, size_t source_size);

/** Start reading remote r's buttons; returns the number of buttons (0 on error). */
uint16_t remote_index_buttons_begin(RemoteIndex* index, uint16_t remote);

/** Next button of the remote opened with remote_index_buttons_begin. */
bool remote_index_buttons_next(
    RemoteIndex* index,
    char* button,
    size_t button_size,
    uint16_t* code_index);
