#include "../double_rainbow_i.h"
#include "../core/ir_tx.h"
#include "../core/subghz_tx.h"

/*
 * Code cycler: step through every code of app->pack_info's packs, sending each
 * one, manually (Left/Right/OK) or automatically on a timer (hold OK).
 *
 * The infrared codes come first and the Sub-GHz codes, if the pack has any,
 * follow in the same list. Stepping wraps around, so Left from the first code
 * is the quick way to the Sub-GHz end.
 */

static const uint16_t interval_steps_ms[] = {250, 500, 750, 1000, 1500, 2000, 3000, 5000};
#define INTERVAL_DEFAULT_IDX 3 /* 1.0 s */

static uint32_t current_interval(const DoubleRainbow* app) {
    return interval_steps_ms[app->interval_idx];
}

static void double_rainbow_scene_code_cycler_view_callback(CyclerViewEvent event, void* context) {
    DoubleRainbow* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

static void double_rainbow_scene_code_cycler_timer_callback(void* context) {
    DoubleRainbow* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, DoubleRainbowEventAutoTick);
}

static uint32_t subghz_count(const DoubleRainbow* app) {
    return app->subghz_pack ? subghz_pack_count(app->subghz_pack) : 0;
}

static uint32_t total_count(const DoubleRainbow* app) {
    return codepack_count(app->pack) + subghz_count(app);
}

/* Sub-GHz packs carry no names; the remote index knows which remote and
 * button a code belongs to. */
static void subghz_names(
    DoubleRainbow* app,
    uint16_t code_index,
    char* remote_name,
    size_t remote_size,
    char* button,
    size_t button_size) {
    snprintf(remote_name, remote_size, "Sub-GHz");
    snprintf(button, button_size, "Code %u", code_index + 1);
    RemoteIndex* index = app->cycler_subghz_index;
    if(!index) return;

    const IdentifyData* data = remote_index_identify_data(index);
    for(uint16_t r = 0; r < data->remote_count; r++) {
        if(!identify_remote_has_code(data, r, code_index)) continue;
        remote_index_get_names(index, r, remote_name, remote_size, NULL, 0);
        uint16_t buttons = remote_index_buttons_begin(index, r);
        char name[CODEPACK_STR_LEN];
        uint16_t button_code;
        for(uint16_t b = 0; b < buttons; b++) {
            if(!remote_index_buttons_next(index, name, sizeof(name), &button_code)) break;
            if(button_code == code_index) {
                snprintf(button, button_size, "%s", name);
                break;
            }
        }
        return;
    }
}

/* Load a Sub-GHz code (position within the Sub-GHz pack) and show it. */
static bool load_and_show_subghz(DoubleRainbow* app, uint16_t code_index) {
    SubGhzCode* code = &app->subghz_code;
    if(!subghz_pack_load(app->subghz_pack, code_index, code)) {
        cycler_view_set_error(app->cycler, "Could not read code\nfrom Sub-GHz pack");
        return false;
    }

    char remote_name[REMOTE_INDEX_NAME_LEN], button[CODEPACK_STR_LEN];
    subghz_names(app, code_index, remote_name, sizeof(remote_name), button, sizeof(button));

    char detail[48];
    unsigned long mhz = code->frequency / 1000000, khz10 = (code->frequency / 10000) % 100;
    if(code->kind == SubGhzCodeKindKey) {
        /* The key text starts "Protocol: <name>\n" */
        const char* prefix = "Protocol: ";
        const char* name = code->key_text;
        size_t len = 0;
        if(code->key_text_len > strlen(prefix) && memcmp(name, prefix, strlen(prefix)) == 0) {
            name += strlen(prefix);
            while(len < code->key_text_len - strlen(prefix) && name[len] != '\n') len++;
        } else {
            name = "Key";
            len = 3;
        }
        snprintf(detail, sizeof(detail), "%.*s %lu.%02lu MHz", (int)len, name, mhz, khz10);
    } else {
        snprintf(
            detail, sizeof(detail), "RAW %lu.%02lu MHz %u pulses", mhz, khz10, code->timings_cnt);
    }

    cycler_view_set_code(
        app->cycler, app->index, total_count(app), button, remote_name, detail);
    return true;
}

/* Load app->index into app->code / app->subghz_code and refresh the screen. */
static bool load_and_show(DoubleRainbow* app) {
    uint32_t ir_total = codepack_count(app->pack);
    app->cycler_on_subghz = app->index >= ir_total;
    if(app->cycler_on_subghz) {
        return load_and_show_subghz(app, (uint16_t)(app->index - ir_total));
    }

    IrCode* code = &app->code;
    if(!codepack_load(app->pack, app->index, code)) {
        cycler_view_set_error(app->cycler, "Could not read code\nfrom code pack");
        return false;
    }

    char source[CODEPACK_STR_LEN + 16];
    if(code->shared > 1) {
        snprintf(source, sizeof(source), "%s +%u more", code->brand, code->shared - 1);
    } else {
        snprintf(source, sizeof(source), "%s", code->brand);
    }

    char detail[48];
    if(code->kind == IrCodeKindParsed) {
        snprintf(
            detail,
            sizeof(detail),
            "%s A:%lX C:%lX",
            code->protocol,
            (unsigned long)code->address,
            (unsigned long)code->command);
    } else {
        snprintf(
            detail,
            sizeof(detail),
            "RAW %lukHz %u pulses",
            (unsigned long)(code->frequency / 1000),
            code->timings_cnt);
    }

    cycler_view_set_code(app->cycler, app->index, total_count(app), code->button, source, detail);
    return true;
}

static void send_current(DoubleRainbow* app) {
    if(app->cycler_on_subghz) {
        /* Same LED colours as the universal remote: magenta infrared, cyan radio */
        if(subghz_tx_send(app->subghz_tx, &app->subghz_code)) {
            notification_message(app->notifications, &sequence_blink_cyan_10);
        }
    } else if(ir_tx_send(&app->code)) {
        notification_message(app->notifications, &sequence_blink_magenta_10);
    }
}

static void step(DoubleRainbow* app, int32_t delta) {
    uint32_t total = total_count(app);
    app->index = (app->index + total + delta) % total;
    if(load_and_show(app)) send_current(app);
}

static void set_auto(DoubleRainbow* app, bool running) {
    app->auto_running = running;
    if(running) {
        furi_timer_start(app->auto_timer, furi_ms_to_ticks(current_interval(app)));
    } else {
        furi_timer_stop(app->auto_timer);
    }
    cycler_view_set_auto(app->cycler, running, current_interval(app));
}

void double_rainbow_scene_code_cycler_on_enter(void* context) {
    DoubleRainbow* app = context;

    app->index = 0;
    app->auto_running = false;
    app->interval_idx = INTERVAL_DEFAULT_IDX;
    app->auto_timer = furi_timer_alloc(
        double_rainbow_scene_code_cycler_timer_callback, FuriTimerTypePeriodic, app);

    cycler_view_set_callback(app->cycler, double_rainbow_scene_code_cycler_view_callback, app);
    cycler_view_set_auto(app->cycler, false, current_interval(app));

    app->pack = codepack_open(app->storage, app->pack_info->asset);
    if(app->pack && app->pack_info->subghz_asset) {
        /* Without its Sub-GHz part the cycler still works for infrared */
        app->subghz_pack = subghz_pack_open(app->storage, app->pack_info->subghz_asset);
        if(app->subghz_pack) {
            app->subghz_tx = subghz_tx_alloc();
            app->cycler_subghz_index = remote_index_open(
                app->storage, app->pack_info->subghz_index, subghz_pack_count(app->subghz_pack));
        }
    }
    if(app->pack) {
        load_and_show(app);
    } else {
        cycler_view_set_error(app->cycler, "Code pack missing.\nReinstall the app.");
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, DoubleRainbowViewCycler);
}

bool double_rainbow_scene_code_cycler_on_event(void* context, SceneManagerEvent event) {
    DoubleRainbow* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(!app->pack) return true; /* error screen: only Back does anything */

    switch(event.event) {
    case CyclerViewEventPrev:
        set_auto(app, false);
        step(app, -1);
        break;
    case CyclerViewEventNext:
        set_auto(app, false);
        step(app, 1);
        break;
    case CyclerViewEventSend:
        if(app->auto_running) {
            set_auto(app, false); /* OK while auto-cycling = stop on this code */
        } else {
            send_current(app);
        }
        break;
    case CyclerViewEventToggleAuto:
        set_auto(app, !app->auto_running);
        if(app->auto_running) send_current(app);
        break;
    case CyclerViewEventFaster:
        if(app->interval_idx > 0) app->interval_idx--;
        if(app->auto_running) set_auto(app, true);
        cycler_view_set_auto(app->cycler, app->auto_running, current_interval(app));
        break;
    case CyclerViewEventSlower:
        if(app->interval_idx < COUNT_OF(interval_steps_ms) - 1) app->interval_idx++;
        if(app->auto_running) set_auto(app, true);
        cycler_view_set_auto(app->cycler, app->auto_running, current_interval(app));
        break;
    case DoubleRainbowEventAutoTick:
        if(app->auto_running) step(app, 1);
        break;
    default:
        return false;
    }
    return true;
}

void double_rainbow_scene_code_cycler_on_exit(void* context) {
    DoubleRainbow* app = context;
    furi_timer_stop(app->auto_timer);
    furi_timer_free(app->auto_timer);
    app->auto_timer = NULL;
    app->auto_running = false;
    codepack_close(app->pack);
    app->pack = NULL;
    remote_index_close(app->cycler_subghz_index);
    app->cycler_subghz_index = NULL;
    subghz_pack_close(app->subghz_pack);
    app->subghz_pack = NULL;
    if(app->subghz_tx) subghz_tx_free(app->subghz_tx);
    app->subghz_tx = NULL;
    app->cycler_on_subghz = false;
    cycler_view_set_callback(app->cycler, NULL, NULL);
}
