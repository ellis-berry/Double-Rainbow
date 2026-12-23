#pragma once

/**
 * Export a remote from the index as a standard Flipper .ir file, readable by
 * the stock Infrared app (Saved Remotes).
 */

#include <storage/storage.h>
#include "codepack.h"
#include "remote_index.h"

#define IR_FILE_SAVED_REMOTES_DIR EXT_PATH("infrared")
#define IR_FILE_EXTENSION         ".ir"

/** Write remote `remote` to IR_FILE_SAVED_REMOTES_DIR/<name>.ir. Fails if it exists. */
bool ir_file_save_remote(
    Storage* storage,
    RemoteIndex* index,
    Codepack* pack,
    uint16_t remote,
    const char* name);
