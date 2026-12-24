#include "double_rainbow_i.h"

#include "core/ir_file.h"
#include "core/ir_tx.h"
#include "core/sub_file.h"

/* Identify session lifetime, the parts that depend on the medium, and small
 * shared helpers. */

#define IDENTIFY_PACK         APP_ASSETS_PATH("led_lighting.irpk")
#define IDENTIFY_INDEX        APP_ASSETS_PATH("led_lighting.irrm")
#define IDENTIFY_SUBGHZ_PACK  APP_ASSETS_PATH("subghz_led.sgpk")
#define IDENTIFY_SUBGHZ_INDEX APP_ASSETS_PATH("subghz_led.irrm")

bool double_rainbow_identify_open(DoubleRainbow* app) {
    IdentifySession* s = &app->identify;
    if(s->engine) return true;

    if(s->medium == IdentifyMediumSubGhz) {
        s->subghz_pack = subghz_pack_open(app->storage, IDENTIFY_SUBGHZ_PACK);
        if(s->subghz_pack) {
            s->index = remote_index_open(
                app->storage, IDENTIFY_SUBGHZ_INDEX, subghz_pack_count(s->subghz_pack));
        }
    } else {
        s->pack = codepack_open(app->storage, IDENTIFY_PACK);
        if(s->pack) {
            s->index = remote_index_open(app->storage, IDENTIFY_INDEX, codepack_count(s->pack));
        }
    }
    if(!s->index) {
        double_rainbow_identify_close(app);
        return false;
    }
    if(s->medium == IdentifyMediumSubGhz) s->subghz_tx = subghz_tx_alloc();
    s->engine = identify_alloc(remote_index_identify_data(s->index));
    return true;
}

void double_rainbow_identify_close(DoubleRainbow* app) {
    IdentifySession* s = &app->identify;
    IdentifyMedium medium = s->medium;
    identify_free(s->engine);
    remote_index_close(s->index);
    codepack_close(s->pack);
    subghz_pack_close(s->subghz_pack);
    if(s->subghz_tx) subghz_tx_free(s->subghz_tx);
    if(s->validator) validator_is_file_free(s->validator);
    memset(s, 0, sizeof(*s));
    s->medium = medium; /* the menu's choice outlives a failed open */
}

bool double_rainbow_identify_send(DoubleRainbow* app, uint16_t code_index) {
    IdentifySession* s = &app->identify;
    if(s->medium == IdentifyMediumSubGhz) {
        SubGhzCode code;
        return subghz_pack_load(s->subghz_pack, code_index, &code) &&
               subghz_tx_send(s->subghz_tx, &code);
    }
    IrCode code;
    return codepack_load(s->pack, code_index, &code) && ir_tx_send(&code);
}

void double_rainbow_identify_code_label(
    DoubleRainbow* app,
    uint16_t code_index,
    char* out,
    size_t size) {
    IdentifySession* s = &app->identify;
    out[0] = '\0';
    if(s->medium == IdentifyMediumIr) {
        IrCode code;
        if(codepack_load(s->pack, code_index, &code)) {
            snprintf(out, size, "Code: %s (%s)", code.button, code.brand);
        }
        return;
    }
    /* Sub-GHz packs carry no names: say whose remote the code is from */
    const IdentifyData* data = remote_index_identify_data(s->index);
    for(uint16_t r = 0; r < data->remote_count; r++) {
        char name[REMOTE_INDEX_NAME_LEN];
        if(identify_remote_has_code(data, r, code_index) &&
           remote_index_get_names(s->index, r, name, sizeof(name), NULL, 0)) {
            snprintf(out, size, "From: %s", name);
            return;
        }
    }
}

bool double_rainbow_identify_is_no_match(DoubleRainbow* app, uint16_t remote) {
    const IdentifyData* data = remote_index_identify_data(app->identify.index);
    return remote >= data->remote_count || data->remote_len[remote] == 0;
}

uint16_t double_rainbow_identify_remotes_left(DoubleRainbow* app) {
    Identify* engine = app->identify.engine;
    uint16_t count = identify_candidate_count(engine);
    uint16_t left = 0;
    for(uint16_t n = 0; n < count; n++) {
        if(!double_rainbow_identify_is_no_match(app, identify_candidate(engine, n))) left++;
    }
    return left;
}

bool double_rainbow_identify_save(DoubleRainbow* app) {
    IdentifySession* s = &app->identify;
    if(s->medium == IdentifyMediumSubGhz) {
        return sub_file_save_remote(
            app->storage, s->index, s->subghz_pack, s->result, s->save_name);
    }
    return ir_file_save_remote(app->storage, s->index, s->pack, s->result, s->save_name);
}

const char* double_rainbow_identify_save_dir(const DoubleRainbow* app) {
    return app->identify.medium == IdentifyMediumSubGhz ? SUB_FILE_SAVED_DIR :
                                                          IR_FILE_SAVED_REMOTES_DIR;
}

const char* double_rainbow_identify_save_extension(const DoubleRainbow* app) {
    return app->identify.medium == IdentifyMediumSubGhz ? "" : IR_FILE_EXTENSION;
}

void double_rainbow_dialog_callback(DialogExResult result, void* context) {
    DoubleRainbow* app = context;
    uint32_t event;
    switch(result) {
    case DialogExResultLeft:
        event = DoubleRainbowEventDialogLeft;
        break;
    case DialogExResultCenter:
        event = DoubleRainbowEventDialogCenter;
        break;
    case DialogExResultRight:
        event = DoubleRainbowEventDialogRight;
        break;
    default:
        return;
    }
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}
