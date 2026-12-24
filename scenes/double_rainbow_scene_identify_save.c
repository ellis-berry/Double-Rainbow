#include "../double_rainbow_i.h"

/*
 * Name the identified remote and export it where the stock apps list it:
 * infrared as a standard .ir file in /ext/infrared (Infrared > Saved Remotes),
 * Sub-GHz as a folder of .sub files in /ext/subghz (Sub-GHz > Saved).
 * (FAT SD cards have no symlinks, so these are real files built from the
 * shared code table.)
 */

#define POPUP_TIMEOUT_MS 2500

static void text_input_callback(void* context) {
    DoubleRainbow* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, DoubleRainbowEventTextInputDone);
}

static void popup_callback(void* context) {
    DoubleRainbow* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, DoubleRainbowEventPopupDone);
}

void double_rainbow_scene_identify_save_on_enter(void* context) {
    DoubleRainbow* app = context;
    IdentifySession* s = &app->identify;
    TextInput* input = app->text_input;

    if(!s->validator) {
        /* Rejects names that already exist where the export goes */
        s->validator = validator_is_file_alloc_init(
            double_rainbow_identify_save_dir(app),
            double_rainbow_identify_save_extension(app),
            "");
    }
    text_input_set_header_text(input, "Name this remote");
    text_input_set_minimum_length(input, 1);
    text_input_set_validator(input, validator_is_file_callback, s->validator);
    text_input_set_result_callback(
        input, text_input_callback, app, s->save_name, sizeof(s->save_name), false);

    scene_manager_set_scene_state(app->scene_manager, DoubleRainbowSceneIdentifySave, 0);
    view_dispatcher_switch_to_view(app->view_dispatcher, DoubleRainbowViewTextInput);
}

static void show_popup(DoubleRainbow* app, bool ok) {
    static char text[64];
    Popup* popup = app->popup;
    if(ok) {
        snprintf(
            text,
            sizeof(text),
            "%s\n> %s",
            app->identify.medium == IdentifyMediumSubGhz ? "Sub-GHz > Saved" :
                                                           "Infrared > Saved Remotes",
            app->identify.save_name);
        popup_set_header(popup, "Saved!", 64, 6, AlignCenter, AlignTop);
    } else {
        snprintf(
            text,
            sizeof(text),
            "Could not write\n%s%s",
            app->identify.save_name,
            double_rainbow_identify_save_extension(app));
        popup_set_header(popup, "Save failed", 64, 6, AlignCenter, AlignTop);
    }
    popup_set_text(popup, text, 64, 24, AlignCenter, AlignTop);
    popup_set_callback(popup, popup_callback);
    popup_set_context(popup, app);
    popup_set_timeout(popup, POPUP_TIMEOUT_MS);
    popup_enable_timeout(popup);
    view_dispatcher_switch_to_view(app->view_dispatcher, DoubleRainbowViewPopup);
}

bool double_rainbow_scene_identify_save_on_event(void* context, SceneManagerEvent event) {
    DoubleRainbow* app = context;

    if(event.type == SceneManagerEventTypeBack) {
        /* Back on the popup = same as its timeout */
        if(scene_manager_get_scene_state(app->scene_manager, DoubleRainbowSceneIdentifySave)) {
            event.type = SceneManagerEventTypeCustom;
            event.event = DoubleRainbowEventPopupDone;
        } else {
            return false; /* Back on the keyboard: return to the result */
        }
    }
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == DoubleRainbowEventTextInputDone) {
        bool ok = double_rainbow_identify_save(app);
        notification_message(app->notifications, ok ? &sequence_success : &sequence_error);
        /* state: 1 = saved, 2 = failed */
        scene_manager_set_scene_state(
            app->scene_manager, DoubleRainbowSceneIdentifySave, ok ? 1 : 2);
        show_popup(app, ok);
        return true;
    }
    if(event.event == DoubleRainbowEventPopupDone) {
        uint32_t state =
            scene_manager_get_scene_state(app->scene_manager, DoubleRainbowSceneIdentifySave);
        if(state == 1) {
            scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, DoubleRainbowSceneStart);
        } else {
            scene_manager_previous_scene(app->scene_manager); /* back to the result */
        }
        return true;
    }
    return false;
}

void double_rainbow_scene_identify_save_on_exit(void* context) {
    DoubleRainbow* app = context;
    text_input_reset(app->text_input);
    popup_reset(app->popup);
}
