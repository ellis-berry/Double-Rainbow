#include "ir_file.h"

#include <flipper_format/flipper_format.h>
#include <furi.h>

static void u32_to_le(uint32_t v, uint8_t out[4]) {
    out[0] = v & 0xFF;
    out[1] = (v >> 8) & 0xFF;
    out[2] = (v >> 16) & 0xFF;
    out[3] = (v >> 24) & 0xFF;
}

static bool write_signal(FlipperFormat* ff, const char* name, const IrCode* code) {
    if(!flipper_format_write_comment_cstr(ff, "")) return false;
    if(!flipper_format_write_string_cstr(ff, "name", name)) return false;

    if(code->kind == IrCodeKindParsed) {
        uint8_t address[4], command[4];
        u32_to_le(code->address, address);
        u32_to_le(code->command, command);
        return flipper_format_write_string_cstr(ff, "type", "parsed") &&
               flipper_format_write_string_cstr(ff, "protocol", code->protocol) &&
               flipper_format_write_hex(ff, "address", address, sizeof(address)) &&
               flipper_format_write_hex(ff, "command", command, sizeof(command));
    }

    return flipper_format_write_string_cstr(ff, "type", "raw") &&
           flipper_format_write_uint32(ff, "frequency", &code->frequency, 1) &&
           flipper_format_write_float(ff, "duty_cycle", &code->duty_cycle, 1) &&
           flipper_format_write_uint32(ff, "data", code->timings, code->timings_cnt);
}

bool ir_file_save_remote(
    Storage* storage,
    RemoteIndex* index,
    Codepack* pack,
    uint16_t remote,
    const char* name) {
    FuriString* path = furi_string_alloc_printf(
        "%s/%s%s", IR_FILE_SAVED_REMOTES_DIR, name, IR_FILE_EXTENSION);
    storage_simply_mkdir(storage, IR_FILE_SAVED_REMOTES_DIR);

    FlipperFormat* ff = flipper_format_file_alloc(storage);
    bool ok = false;
    bool created = false;
    do {
        char display_name[REMOTE_INDEX_NAME_LEN], source[REMOTE_INDEX_SOURCE_LEN];
        if(!remote_index_get_names(index, remote, display_name, sizeof(display_name), NULL, 0))
            break;
        if(!remote_index_get_source(index, remote, source, sizeof(source))) break;
        uint16_t buttons = remote_index_buttons_begin(index, remote);
        if(buttons == 0) break;
        /* open_new fails if the file exists: never overwrite a saved remote */
        if(!flipper_format_file_open_new(ff, furi_string_get_cstr(path))) break;
        created = true;
        if(!flipper_format_write_header_cstr(ff, "IR signals file", 1)) break;
        if(!flipper_format_write_comment_cstr(ff, "Exported by Double Rainbow")) break;
        FuriString* line = furi_string_alloc_printf("Copy of: %s", display_name);
        bool comments_ok = flipper_format_write_comment(ff, line);
        furi_string_printf(line, "Source: Flipper-IRDB/%s", source);
        comments_ok = comments_ok && flipper_format_write_comment(ff, line);
        furi_string_free(line);
        if(!comments_ok) break;

        ok = true;
        char button[CODEPACK_STR_LEN];
        IrCode code;
        for(uint16_t i = 0; i < buttons && ok; i++) {
            uint16_t code_index;
            ok = remote_index_buttons_next(index, button, sizeof(button), &code_index) &&
                 codepack_load(pack, code_index, &code) && write_signal(ff, button, &code);
        }
    } while(false);

    flipper_format_free(ff); /* closes the file */
    /* Remove a half-written file, but never one that existed before */
    if(!ok && created) storage_simply_remove(storage, furi_string_get_cstr(path));
    furi_string_free(path);
    return ok;
}
