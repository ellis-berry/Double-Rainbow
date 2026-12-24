#pragma once

/**
 * Export a Sub-GHz remote from the index as standard Flipper .sub files,
 * readable by the stock Sub-GHz app (Saved). The stock app has no multi-button
 * remote file, so a remote becomes a folder with one file per button.
 */

#include <storage/storage.h>
#include "remote_index.h"
#include "subghz_pack.h"

#define SUB_FILE_SAVED_DIR EXT_PATH("subghz")
#define SUB_FILE_EXTENSION ".sub"

/** Write remote `remote` to SUB_FILE_SAVED_DIR/<name>/<button>.sub.
 * Fails if the folder exists; a half-written folder is removed. */
bool sub_file_save_remote(
    Storage* storage,
    RemoteIndex* index,
    SubGhzPack* pack,
    uint16_t remote,
    const char* name);
