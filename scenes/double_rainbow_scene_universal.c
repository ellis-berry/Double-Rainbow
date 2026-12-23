#include "../double_rainbow_i.h"
#include "../core/ir_tx.h"

/*
 * Universal LED remote: each button sends every known IRDB code for that
 * function (all brands, deduplicated), like the stock universal TV remote.
 *
 * Sending is chunked: one code per DoubleRainbowEventUniversalSendNext event, so
 * input (Back = stop) is still processed between codes.
 *
 * Packs come from tools/build_universal.py; the asset names must match its
 * FUNCTIONS table.
 */

typedef struct {
    const char* label;
    const char* asset;
} UniversalButton;

#define UNIVERSAL_DIR "universal_led/"
static const UniversalButton universal_buttons[] = {
    {"Power", APP_ASSETS_PATH(UNIVERSAL_DIR "power.irpk")},
    {"On", APP_ASSETS_PATH(UNIVERSAL_DIR "on.irpk")},
    {"Off", APP_ASSETS_PATH(UNIVERSAL_DIR "off.irpk")},
    {"Bright+", APP_ASSETS_PATH(UNIVERSAL_DIR "brighter.irpk")},
    {"Bright-", APP_ASSETS_PATH(UNIVERSAL_DIR "dimmer.irpk")},
    {"White", APP_ASSETS_PATH(UNIVERSAL_DIR "white.irpk")},
    {"Red", APP_ASSETS_PATH(UNIVERSAL_DIR "red.irpk")},
    {"Green", APP_ASSETS_PATH(UNIVERSAL_DIR "green.irpk")},
    {"Blue", APP_ASSETS_PATH(UNIVERSAL_DIR "blue.irpk")},
    {"Yellow", APP_ASSETS_PATH(UNIVERSAL_DIR "yellow.irpk")},
    {"Orange", APP_ASSETS_PATH(UNIVERSAL_DIR "orange.irpk")},
    {"Pink", APP_ASSETS_PATH(UNIVERSAL_DIR "pink.irpk")},
    {"Purple", APP_ASSETS_PATH(UNIVERSAL_DIR "purple.irpk")},
    {"Cyan", APP_ASSETS_PATH(UNIVERSAL_DIR "cyan.irpk")},
    {"Lt Green", APP_ASSETS_PATH(UNIVERSAL_DIR "light_green.irpk")},
    {"Lt Blue", APP_ASSETS_PATH(UNIVERSAL_DIR "light_blue.irpk")},
    {"Warm W", APP_ASSETS_PATH(UNIVERSAL_DIR "warm_white.irpk")},
    {"Cool W", APP_ASSETS_PATH(UNIVERSAL_DIR "cool_white.irpk")},
    {"Flash", APP_ASSETS_PATH(UNIVERSAL_DIR "flash.irpk")},
    {"Strobe", APP_ASSETS_PATH(UNIVERSAL_DIR "strobe.irpk")},
    {"Fade", APP_ASSETS_PATH(UNIVERSAL_DIR "fade.irpk")},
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
    app->universal_sending = false;
    codepack_close(app->pack);
    app->pack = NULL;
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
    app->universal_sending = true;
    app->universal_button = button;
    app->index = 0;
    notification_message(app->notifications, &sequence_blink_start_magenta);
    remote_grid_view_set_progress(app->remote_grid, button, 0, codepack_count(app->pack));
    view_dispatcher_send_custom_event(app->view_dispatcher, DoubleRainbowEventUniversalSendNext);
}

static void universal_send_next(DoubleRainbow* app) {
    if(!app->universal_sending) return; /* cancelled while event was queued */

    const uint32_t total = codepack_count(app->pack);
    if(codepack_load(app->pack, app->index, &app->code)) {
        ir_tx_send(&app->code);
        furi_delay_ms(INTER_CODE_GAP_MS);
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
    remote_grid_view_set_callback(app->remote_grid, NULL, NULL);
}
