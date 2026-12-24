#include "../double_rainbow_i.h"

/*
 * Identify question loop: send the engine's batch, ask "did the lights
 * change?", feed the answer back, repeat until the engine is done.
 *
 * Scene state 1 = fresh start (set by intro / Retry). Entering with state 0
 * means we came Back from the result screen: undo the last answer instead.
 */

#define INTER_CODE_GAP_MS 40

static void identify_view_callback(IdentifyViewEvent event, void* context) {
    DoubleRainbow* app = context;
    view_dispatcher_send_custom_event(
        app->view_dispatcher, DoubleRainbowEventIdentifyViewBase + event);
}

/* Refresh question text for the current batch. */
static void show_question(DoubleRainbow* app) {
    IdentifySession* s = &app->identify;
    uint16_t n;
    const uint16_t* batch = identify_batch(s->engine, &n);

    char detail[2 * CODEPACK_STR_LEN + 16] = ""; /* view trims to screen width */
    if(n == 1) {
        double_rainbow_identify_code_label(app, batch[0], detail, sizeof(detail));
    } else if(identify_batch_is_poor(s->engine)) {
        snprintf(detail, sizeof(detail), "On/off & brightness codes");
    } else {
        snprintf(detail, sizeof(detail), "Any change during the %u?", n);
    }
    identify_view_set_question(
        app->identify_view,
        identify_question_number(s->engine),
        double_rainbow_identify_remotes_left(app),
        n,
        detail);
}

static void stop_sending(DoubleRainbow* app) {
    IdentifySession* s = &app->identify;
    if(!s->sending) return;
    s->sending = false;
    notification_message(app->notifications, &sequence_blink_stop);
    uint16_t n;
    identify_batch(s->engine, &n);
    identify_view_set_progress(app->identify_view, n, n); /* show the question */
}

static void start_sending(DoubleRainbow* app) {
    IdentifySession* s = &app->identify;
    uint16_t n;
    identify_batch(s->engine, &n);
    s->send_pos = 0;
    s->sending = true;
    /* Same LED colours as the universal remote: magenta infrared, cyan radio */
    notification_message(
        app->notifications,
        s->medium == IdentifyMediumSubGhz ? &sequence_blink_start_cyan :
                                            &sequence_blink_start_magenta);
    identify_view_set_progress(app->identify_view, 0, n);
    view_dispatcher_send_custom_event(app->view_dispatcher, DoubleRainbowEventIdentifySendNext);
}

static void send_next(DoubleRainbow* app) {
    IdentifySession* s = &app->identify;
    if(!s->sending) return; /* stopped while the event was queued */

    uint16_t n;
    const uint16_t* batch = identify_batch(s->engine, &n);
    if(s->send_pos < n) {
        double_rainbow_identify_send(app, batch[s->send_pos]);
        furi_delay_ms(INTER_CODE_GAP_MS);
    }
    s->send_pos++;
    if(s->send_pos < n) {
        identify_view_set_progress(app->identify_view, s->send_pos, n);
        view_dispatcher_send_custom_event(app->view_dispatcher, DoubleRainbowEventIdentifySendNext);
    } else {
        stop_sending(app);
    }
}

/* Next question, or the result screen when nothing is left to ask. */
static void advance(DoubleRainbow* app) {
    if(identify_is_done(app->identify.engine)) {
        scene_manager_next_scene(app->scene_manager, DoubleRainbowSceneIdentifyResult);
        return;
    }
    show_question(app);
    start_sending(app);
}

void double_rainbow_scene_identify_on_enter(void* context) {
    DoubleRainbow* app = context;
    identify_view_set_callback(app->identify_view, identify_view_callback, app);
    app->identify.sending = false;

    bool fresh = scene_manager_get_scene_state(app->scene_manager, DoubleRainbowSceneIdentify);
    scene_manager_set_scene_state(app->scene_manager, DoubleRainbowSceneIdentify, 0);

    view_dispatcher_switch_to_view(app->view_dispatcher, DoubleRainbowViewIdentify);
    if(fresh) {
        advance(app);
    } else {
        /* Back from the result: re-ask the last question */
        identify_undo(app->identify.engine);
        show_question(app);
        uint16_t n;
        identify_batch(app->identify.engine, &n);
        identify_view_set_progress(app->identify_view, n, n);
    }
}

bool double_rainbow_scene_identify_on_event(void* context, SceneManagerEvent event) {
    DoubleRainbow* app = context;
    IdentifySession* s = &app->identify;

    if(event.type == SceneManagerEventTypeBack) {
        /* The view consumes Back; this only fires if something else sends it */
        stop_sending(app);
        return false;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == DoubleRainbowEventIdentifySendNext) {
        send_next(app);
        return true;
    }

    switch(event.event - DoubleRainbowEventIdentifyViewBase) {
    case IdentifyViewEventYes:
    case IdentifyViewEventNo:
        if(s->sending) return true;
        identify_answer(
            s->engine,
            event.event == DoubleRainbowEventIdentifyViewBase + IdentifyViewEventYes);
        advance(app);
        return true;
    case IdentifyViewEventResend:
        if(!s->sending) start_sending(app);
        return true;
    case IdentifyViewEventStop:
        stop_sending(app);
        return true;
    case IdentifyViewEventUndo:
        stop_sending(app);
        if(identify_undo(s->engine)) {
            show_question(app);
            uint16_t n;
            identify_batch(s->engine, &n);
            identify_view_set_progress(app->identify_view, n, n);
        } else {
            scene_manager_previous_scene(app->scene_manager); /* back to intro */
        }
        return true;
    default:
        return false;
    }
}

void double_rainbow_scene_identify_on_exit(void* context) {
    DoubleRainbow* app = context;
    stop_sending(app);
    identify_view_set_callback(app->identify_view, NULL, NULL);
}
