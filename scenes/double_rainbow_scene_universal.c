#include "../double_rainbow_i.h"
#include "../core/ir_tx.h"
#include "../core/subghz_tx.h"

/*
 * Universal LED remote: each button sends every known IRDB code for that
 * function (all brands, deduplicated), like the stock universal TV remote,
 * and then the Sub-GHz codes for the same function, for lights with RF remotes.
 *
 * Sending is chunked: one code per DoubleRainbowEventUniversalSendNext event, so
 * input (Back = stop) is still processed between codes.
 *
 * IR packs (.irpk) come from tools/build_universal.py and Sub-GHz packs (.sgpk)
 * from tools/build_subghz_universal.py; the asset names must match the
 * FUNCTIONS table they share. A function need not have a Sub-GHz pack.
 */

#define TAG "DoubleRainbow"

typedef struct {
    const char* label;
    const char* asset; /* IR */
    const char* subghz_asset;
} UniversalButton;

#define UNIVERSAL_DIR "universal_led/"
static const UniversalButton universal_buttons[] = {
    {"Power", APP_ASSETS_PATH(UNIVERSAL_DIR "power.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "power.sgpk")},
    {"On", APP_ASSETS_PATH(UNIVERSAL_DIR "on.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "on.sgpk")},
    {"Off", APP_ASSETS_PATH(UNIVERSAL_DIR "off.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "off.sgpk")},
    {"Bright+", APP_ASSETS_PATH(UNIVERSAL_DIR "brighter.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "brighter.sgpk")},
    {"Bright-", APP_ASSETS_PATH(UNIVERSAL_DIR "dimmer.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "dimmer.sgpk")},
    {"White", APP_ASSETS_PATH(UNIVERSAL_DIR "white.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "white.sgpk")},
    {"Red", APP_ASSETS_PATH(UNIVERSAL_DIR "red.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "red.sgpk")},
    {"Green", APP_ASSETS_PATH(UNIVERSAL_DIR "green.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "green.sgpk")},
    {"Blue", APP_ASSETS_PATH(UNIVERSAL_DIR "blue.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "blue.sgpk")},
    {"Yellow", APP_ASSETS_PATH(UNIVERSAL_DIR "yellow.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "yellow.sgpk")},
    {"Orange", APP_ASSETS_PATH(UNIVERSAL_DIR "orange.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "orange.sgpk")},
    {"Pink", APP_ASSETS_PATH(UNIVERSAL_DIR "pink.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "pink.sgpk")},
    {"Purple", APP_ASSETS_PATH(UNIVERSAL_DIR "purple.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "purple.sgpk")},
    {"Cyan", APP_ASSETS_PATH(UNIVERSAL_DIR "cyan.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "cyan.sgpk")},
    {"Lt Green", APP_ASSETS_PATH(UNIVERSAL_DIR "light_green.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "light_green.sgpk")},
    {"Lt Blue", APP_ASSETS_PATH(UNIVERSAL_DIR "light_blue.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "light_blue.sgpk")},
    {"Warm W", APP_ASSETS_PATH(UNIVERSAL_DIR "warm_white.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "warm_white.sgpk")},
    {"Cool W", APP_ASSETS_PATH(UNIVERSAL_DIR "cool_white.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "cool_white.sgpk")},
    {"Flash", APP_ASSETS_PATH(UNIVERSAL_DIR "flash.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "flash.sgpk")},
    {"Strobe", APP_ASSETS_PATH(UNIVERSAL_DIR "strobe.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "strobe.sgpk")},
    {"Fade", APP_ASSETS_PATH(UNIVERSAL_DIR "fade.irpk"), APP_ASSETS_PATH(UNIVERSAL_DIR "fade.sgpk")},
};
#define BUTTON_COUNT COUNT_OF(universal_buttons)
_Static_assert(BUTTON_COUNT <= REMOTE_GRID_MAX_CELLS, "too many universal buttons for the grid");

/* Gap between consecutive codes so receivers see separate presses */
#define INTER_CODE_GAP_MS 40

static const char* universal_labels[BUTTON_COUNT];

static void double_rainbow_scene_universal_grid_callback(
    RemoteGridEventType type,
    uint8_t index,
    void* context) {
    DoubleRainbow* app = context;
    uint32_t event = type == RemoteGridEventPress ? DoubleRainbowEventUniversalPressBase + index :
                                                    DoubleRainbowEventUniversalCancel;
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

static void universal_stop(DoubleRainbow* app) {
    /* Sub-GHz codes are skipped when their frequency is not allowed in the
     * Flipper's region, so the count sent can be lower than the pack's */
    FURI_LOG_I(
        TAG,
        "%s: stopped at %lu/%lu, Sub-GHz sent %u/%u",
        universal_buttons[app->universal_button].label,
        app->index,
        app->universal_total,
        app->universal_subghz_sent,
        app->subghz_pack ? subghz_pack_count(app->subghz_pack) : 0);
    app->universal_sending = false;
    codepack_close(app->pack);
    app->pack = NULL;
    subghz_pack_close(app->subghz_pack);
    app->subghz_pack = NULL;
    notification_message(app->notifications, &sequence_blink_stop);
    remote_grid_view_set_progress(app->remote_grid, 0, 0, 0);
}

static void universal_start(DoubleRainbow* app, uint8_t button) {
    if(app->universal_sending) return;

    app->pack = codepack_open(app->storage, universal_buttons[button].asset);
    if(!app->pack) {
        notification_message(app->notifications, &sequence_error);
        return;
    }
    /* Opened now so the progress bar covers both phases */
    app->subghz_pack = subghz_pack_open(app->storage, universal_buttons[button].subghz_asset);
    app->universal_total = codepack_count(app->pack) +
                           (app->subghz_pack ? subghz_pack_count(app->subghz_pack) : 0);
    app->universal_sending = true;
    app->universal_button = button;
    app->index = 0;
    app->universal_subghz_sent = 0;
    notification_message(app->notifications, &sequence_blink_start_magenta);
    remote_grid_view_set_progress(app->remote_grid, button, 0, app->universal_total);
    view_dispatcher_send_custom_event(app->view_dispatcher, DoubleRainbowEventUniversalSendNext);
}

static void universal_send_next(DoubleRainbow* app) {
    if(!app->universal_sending) return; /* cancelled while event was queued */

    const uint32_t total = app->universal_total;
    const uint32_t ir_total = codepack_count(app->pack);
    if(app->index < ir_total) {
        if(codepack_load(app->pack, app->index, &app->code)) {
            ir_tx_send(&app->code);
            furi_delay_ms(INTER_CODE_GAP_MS);
        }
    } else {
        /* Infrared is done: the radio codes follow, LED colour shows the phase */
        if(app->index == ir_total) {
            notification_message(app->notifications, &sequence_blink_stop);
            notification_message(app->notifications, &sequence_blink_start_cyan);
        }
        SubGhzCode code;
        if(subghz_pack_next(app->subghz_pack, &code)) {
            if(subghz_tx_send(app->subghz_tx, &code)) app->universal_subghz_sent++;
            furi_delay_ms(INTER_CODE_GAP_MS);
        }
    }
    app->index++;

    if(app->index < total) {
        remote_grid_view_set_progress(app->remote_grid, app->universal_button, app->index, total);
        view_dispatcher_send_custom_event(app->view_dispatcher, DoubleRainbowEventUniversalSendNext);
    } else {
        universal_stop(app);
    }
}

void double_rainbow_scene_universal_on_enter(void* context) {
    DoubleRainbow* app = context;

    for(size_t i = 0; i < BUTTON_COUNT; i++) {
        universal_labels[i] = universal_buttons[i].label;
    }
    app->universal_sending = false;
    app->subghz_tx = subghz_tx_alloc();
    remote_grid_view_set_callback(app->remote_grid, double_rainbow_scene_universal_grid_callback, app);
    remote_grid_view_set_cells(app->remote_grid, universal_labels, BUTTON_COUNT);
    remote_grid_view_set_selected(
        app->remote_grid, scene_manager_get_scene_state(app->scene_manager, DoubleRainbowSceneUniversal));

    view_dispatcher_switch_to_view(app->view_dispatcher, DoubleRainbowViewRemoteGrid);
}

bool double_rainbow_scene_universal_on_event(void* context, SceneManagerEvent event) {
    DoubleRainbow* app = context;

    if(event.type == SceneManagerEventTypeBack) {
        /* Grid only lets Back through when idle, but be safe */
        if(app->universal_sending) {
            universal_stop(app);
            return true;
        }
        return false;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event >= DoubleRainbowEventUniversalPressBase &&
       event.event < DoubleRainbowEventUniversalPressBase + BUTTON_COUNT) {
        uint8_t button = event.event - DoubleRainbowEventUniversalPressBase;
        scene_manager_set_scene_state(app->scene_manager, DoubleRainbowSceneUniversal, button);
        universal_start(app, button);
        return true;
    }

    switch(event.event) {
    case DoubleRainbowEventUniversalSendNext:
        universal_send_next(app);
        return true;
    case DoubleRainbowEventUniversalCancel:
        if(app->universal_sending) universal_stop(app);
        return true;
    default:
        return false;
    }
}

void double_rainbow_scene_universal_on_exit(void* context) {
    DoubleRainbow* app = context;
    if(app->universal_sending) universal_stop(app);
    subghz_tx_free(app->subghz_tx);
    app->subghz_tx = NULL;
    remote_grid_view_set_callback(app->remote_grid, NULL, NULL);
}
