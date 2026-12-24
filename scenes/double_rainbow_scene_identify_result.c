#include "../double_rainbow_i.h"

/*
 * Result: the identified remote's name, or "No match" when the index has a
 * "none of these" entry and every question was answered No (then only Retry
 * and Back are offered).
 *   Retry  - start over
 *   Test   - send the remote's codes one by one to confirm the match
 *   Save   - export it to where the stock Infrared / Sub-GHz app lists it
 *   Back   - undo the last answer (handled by the question scene's on_enter)
 */

#define WRAP_COLS 24

static char header[32];
static char text[128];

/* Greedy word wrap into `out` (in-place '\n' insertion), at most 3 lines. */
static void wrap(const char* in, char* out, size_t out_size) {
    size_t col = 0, o = 0, lines = 1;
    for(size_t i = 0; in[i] && o + 1 < out_size; i++) {
        if(in[i] == ' ') {
            /* look ahead: does the next word fit on this line? */
            size_t w = 0;
            while(in[i + 1 + w] && in[i + 1 + w] != ' ') w++;
            if(col + 1 + w > WRAP_COLS && lines < 3) {
                out[o++] = '\n';
                col = 0;
                lines++;
                continue;
            }
        }
        out[o++] = in[i];
        col++;
    }
    out[o] = '\0';
}

void double_rainbow_scene_identify_result_on_enter(void* context) {
    DoubleRainbow* app = context;
    IdentifySession* s = &app->identify;
    DialogEx* dialog = app->dialog;

    const uint16_t count = identify_candidate_count(s->engine);
    s->result = identify_candidate(s->engine, 0);
    s->test_pos = 0;

    char name[REMOTE_INDEX_NAME_LEN] = "?";
    remote_index_get_names(
        s->index, s->result, name, sizeof(name), s->save_name, sizeof(s->save_name));

    if(double_rainbow_identify_is_no_match(app, s->result)) {
        const IdentifyData* data = remote_index_identify_data(s->index);
        snprintf(
            text,
            sizeof(text),
            "None of the %u known\nremotes changed the lights.",
            data->remote_count - 1);
        dialog_ex_set_header(dialog, "No match", 64, 0, AlignCenter, AlignTop);
        dialog_ex_set_text(dialog, text, 64, 26, AlignCenter, AlignCenter);
        dialog_ex_set_left_button_text(dialog, "Retry");
        dialog_ex_set_result_callback(dialog, double_rainbow_dialog_callback);
        dialog_ex_set_context(dialog, app);
        notification_message(app->notifications, &sequence_error);
        view_dispatcher_switch_to_view(app->view_dispatcher, DoubleRainbowViewDialog);
        return;
    }

    if(count > 1) {
        snprintf(header, sizeof(header), "Found! (%u identical)", count);
    } else {
        snprintf(header, sizeof(header), "Found it!");
    }
    wrap(name, text, sizeof(text));

    dialog_ex_set_header(dialog, header, 64, 0, AlignCenter, AlignTop);
    dialog_ex_set_text(dialog, text, 64, 26, AlignCenter, AlignCenter);
    dialog_ex_set_left_button_text(dialog, "Retry");
    dialog_ex_set_center_button_text(dialog, "Test");
    dialog_ex_set_right_button_text(dialog, "Save");
    dialog_ex_set_result_callback(dialog, double_rainbow_dialog_callback);
    dialog_ex_set_context(dialog, app);

    notification_message(app->notifications, &sequence_success);
    view_dispatcher_switch_to_view(app->view_dispatcher, DoubleRainbowViewDialog);
}

/* Send the next code of the result remote, preferring visible (non-poor) codes. */
static void send_test_code(DoubleRainbow* app) {
    IdentifySession* s = &app->identify;
    const IdentifyData* d = remote_index_identify_data(s->index);
    const uint16_t* codes = d->codes_pool + d->remote_start[s->result];
    const uint16_t n = d->remote_len[s->result];
    if(n == 0) return;

    uint16_t pick = codes[s->test_pos % n];
    for(uint16_t tries = 0; tries < n; tries++) {
        uint16_t c = codes[(s->test_pos + tries) % n];
        if(!(d->code_flags[c] & IDENTIFY_FLAG_POOR_TEST)) {
            pick = c;
            s->test_pos = (uint16_t)(s->test_pos + tries);
            break;
        }
    }
    s->test_pos++;

    if(double_rainbow_identify_send(app, pick)) {
        notification_message(
            app->notifications,
            s->medium == IdentifyMediumSubGhz ? &sequence_blink_cyan_10 :
                                                &sequence_blink_magenta_10);
    }
}

bool double_rainbow_scene_identify_result_on_event(void* context, SceneManagerEvent event) {
    DoubleRainbow* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case DoubleRainbowEventDialogLeft: /* Retry */
        identify_reset(app->identify.engine);
        scene_manager_set_scene_state(app->scene_manager, DoubleRainbowSceneIdentify, 1);
        scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, DoubleRainbowSceneIdentify);
        return true;
    case DoubleRainbowEventDialogCenter: /* Test */
        if(!double_rainbow_identify_is_no_match(app, app->identify.result)) send_test_code(app);
        return true;
    case DoubleRainbowEventDialogRight: /* Save */
        if(double_rainbow_identify_is_no_match(app, app->identify.result)) return true;
        scene_manager_next_scene(app->scene_manager, DoubleRainbowSceneIdentifySave);
        return true;
    default:
        return false;
    }
}

void double_rainbow_scene_identify_result_on_exit(void* context) {
    DoubleRainbow* app = context;
    dialog_ex_reset(app->dialog);
}
