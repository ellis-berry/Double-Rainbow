#include "double_rainbow_i.h"

/* Identify session lifetime + small shared helpers. */

#define IDENTIFY_PACK  APP_ASSETS_PATH("led_lighting.irpk")
#define IDENTIFY_INDEX APP_ASSETS_PATH("led_lighting.irrm")

bool double_rainbow_identify_open(DoubleRainbow* app) {
    IdentifySession* s = &app->identify;
    if(s->engine) return true;

    s->pack = codepack_open(app->storage, IDENTIFY_PACK);
    if(s->pack) {
        s->index = remote_index_open(app->storage, IDENTIFY_INDEX, codepack_count(s->pack));
    }
    if(!s->pack || !s->index) {
        double_rainbow_identify_close(app);
        return false;
    }
    s->engine = identify_alloc(remote_index_identify_data(s->index));
    return true;
}

void double_rainbow_identify_close(DoubleRainbow* app) {
    IdentifySession* s = &app->identify;
    identify_free(s->engine);
    remote_index_close(s->index);
    codepack_close(s->pack);
    if(s->validator) validator_is_file_free(s->validator);
    memset(s, 0, sizeof(*s));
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
