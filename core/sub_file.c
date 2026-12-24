#include "sub_file.h"

#include <furi.h>
#include <lib/flipper_format/flipper_format_i.h>
#include <lib/toolbox/stream/stream.h>

#define BUTTON_NAME_LEN   48
#define RAW_VALUES_A_LINE 512 /* what the stock app writes and expects */
/* Packed keys ask for fewer repeats than the stock app's default, to keep
 * elimination batches short; an exported file should behave like any other */
#define REPEAT_FIELD "Repeat:"

/* "Bright +/-" -> "Bright_", unique within the folder thanks to the number. */
static void button_file_name(FuriString* out, const char* button, uint16_t number) {
    furi_string_printf(out, "%02u_", number);
    for(const char* c = button; *c; c++) {
        bool keep = (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
                    (*c >= '0' && *c <= '9') || *c == '-' || *c == '+';
        furi_string_push_back(out, keep ? *c : '_');
    }
}

/* Copy the key-file body line by line, leaving out REPEAT_FIELD. */
static bool write_key_text(FlipperFormat* ff, const SubGhzCode* code) {
    Stream* stream = flipper_format_get_raw_stream(ff);
    const char* text = code->key_text;
    const char* end = text + code->key_text_len;
    while(text < end) {
        const char* line_end = memchr(text, '\n', (size_t)(end - text));
        size_t len = line_end ? (size_t)(line_end - text) + 1 : (size_t)(end - text);
        bool is_repeat = len >= strlen(REPEAT_FIELD) &&
                         memcmp(text, REPEAT_FIELD, strlen(REPEAT_FIELD)) == 0;
        if(!is_repeat && stream_write(stream, (const uint8_t*)text, len) != len) return false;
        text += len;
    }
    return true;
}

static bool write_raw(FlipperFormat* ff, const SubGhzCode* code) {
    if(!flipper_format_write_string_cstr(ff, "Protocol", "RAW")) return false;
    for(uint16_t i = 0; i < code->timings_cnt; i += RAW_VALUES_A_LINE) {
        uint16_t n = code->timings_cnt - i;
        if(n > RAW_VALUES_A_LINE) n = RAW_VALUES_A_LINE;
        if(!flipper_format_write_int32(ff, "RAW_Data", code->timings + i, n)) return false;
    }
    return true;
}

static bool write_button(
    Storage* storage,
    const char* path,
    const SubGhzCode* code,
    const char* remote_name,
    const char* source,
    const char* button) {
    bool raw = code->kind == SubGhzCodeKindRaw;
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    FuriString* line = furi_string_alloc();
    bool ok = false;
    do {
        if(!flipper_format_file_open_new(ff, path)) break;
        if(!flipper_format_write_header_cstr(
               ff, raw ? "Flipper SubGhz RAW File" : "Flipper SubGhz Key File", 1)) {
            break;
        }
        if(!flipper_format_write_comment_cstr(ff, "Exported by Double Rainbow")) break;
        furi_string_printf(line, "Copy of: %s, button %s", remote_name, button);
        if(!flipper_format_write_comment(ff, line)) break;
        furi_string_printf(line, "Source: UberGuidoZ/Flipper/%s", source);
        if(!flipper_format_write_comment(ff, line)) break;
        if(raw && !flipper_format_write_comment_cstr(ff, "Trimmed to the start of the capture")) {
            break;
        }
        if(!flipper_format_write_uint32(ff, "Frequency", &code->frequency, 1)) break;
        if(!flipper_format_write_string_cstr(
               ff,
               "Preset",
               code->preset == SubGhzCodePresetOok270 ? "FuriHalSubGhzPresetOok270Async" :
                                                        "FuriHalSubGhzPresetOok650Async")) {
            break;
        }
        ok = raw ? write_raw(ff, code) : write_key_text(ff, code);
    } while(false);
    furi_string_free(line);
    flipper_format_free(ff); /* closes the file */
    return ok;
}

bool sub_file_save_remote(
    Storage* storage,
    RemoteIndex* index,
    SubGhzPack* pack,
    uint16_t remote,
    const char* name) {
    FuriString* dir = furi_string_alloc_printf("%s/%s", SUB_FILE_SAVED_DIR, name);
    FuriString* path = furi_string_alloc();
    FuriString* file_name = furi_string_alloc();
    bool ok = false;
    bool created = false;
    do {
        char display_name[REMOTE_INDEX_NAME_LEN], source[REMOTE_INDEX_SOURCE_LEN];
        if(!remote_index_get_names(index, remote, display_name, sizeof(display_name), NULL, 0))
            break;
        if(!remote_index_get_source(index, remote, source, sizeof(source))) break;
        uint16_t buttons = remote_index_buttons_begin(index, remote);
        if(buttons == 0) break;

        /* The index is read from one file position, and loading a code is a
         * different file, so buttons can be read as we go */
        storage_simply_mkdir(storage, SUB_FILE_SAVED_DIR);
        /* Never write into a folder that was already there */
        if(storage_common_exists(storage, furi_string_get_cstr(dir))) break;
        if(!storage_simply_mkdir(storage, furi_string_get_cstr(dir))) break;
        created = true;

        ok = true;
        char button[BUTTON_NAME_LEN];
        SubGhzCode code;
        for(uint16_t i = 0; i < buttons && ok; i++) {
            uint16_t code_index;
            ok = remote_index_buttons_next(index, button, sizeof(button), &code_index) &&
                 subghz_pack_load(pack, code_index, &code);
            if(!ok) break;
            button_file_name(file_name, button, (uint16_t)(i + 1));
            furi_string_printf(
                path,
                "%s/%s%s",
                furi_string_get_cstr(dir),
                furi_string_get_cstr(file_name),
                SUB_FILE_EXTENSION);
            ok = write_button(
                storage, furi_string_get_cstr(path), &code, display_name, source, button);
        }
    } while(false);

    /* Remove a half-written folder, but never one that existed before */
    if(!ok && created) storage_simply_remove_recursive(storage, furi_string_get_cstr(dir));
    furi_string_free(file_name);
    furi_string_free(path);
    furi_string_free(dir);
    return ok;
}
