#include "../double_rainbow_i.h"
#include "../core/ir_tx.h"

/*
 * Code cycler: step through every code of app->pack_info's pack, sending each
 * one, manually (Left/Right/OK) or automatically on a timer (hold OK).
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

/* Load app->index into app->code and refresh the screen. */
static bool load_and_show(DoubleRainbow* app) {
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

    cycler_view_set_code(
        app->cycler, app->index, codepack_count(app->pack), code->button, source, detail);
    return true;
}

static void send_current(DoubleRainbow* app) {
    if(ir_tx_send(&app->code)) {
        notification_message(app->notifications, &sequence_blink_magenta_10);
    }
}

static void step(DoubleRainbow* app, int32_t delta) {
    uint32_t total = codepack_count(app->pack);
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
    cycler_view_set_callback(app->cycler, NULL, NULL);
}
