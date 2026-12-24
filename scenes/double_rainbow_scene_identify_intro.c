#include "../double_rainbow_i.h"

/* Instructions, then Start. Leaving this scene back to the menu ends the session. */

void double_rainbow_scene_identify_intro_on_enter(void* context) {
    DoubleRainbow* app = context;
    DialogEx* dialog = app->dialog;

    bool subghz = app->identify.medium == IdentifyMediumSubGhz;
    dialog_ex_set_header(
        dialog,
        subghz ? "Sub-GHz Identify" : "Identify LED Lights",
        64,
        0,
        AlignCenter,
        AlignTop);
    dialog_ex_set_text(
        dialog,
        subghz ? "Turn the lights ON and\nstay within a few metres.\nWatch while codes send." :
                 "Turn the lights ON and\npoint the Flipper at them.\nWatch while codes send.",
        64,
        13,
        AlignCenter,
        AlignTop);
    dialog_ex_set_center_button_text(dialog, "Start");
    dialog_ex_set_result_callback(dialog, double_rainbow_dialog_callback);
    dialog_ex_set_context(dialog, app);

    view_dispatcher_switch_to_view(app->view_dispatcher, DoubleRainbowViewDialog);
}

bool double_rainbow_scene_identify_intro_on_event(void* context, SceneManagerEvent event) {
    DoubleRainbow* app = context;

    if(event.type == SceneManagerEventTypeBack) {
        double_rainbow_identify_close(app);
        return false; /* default: back to the menu */
    }
    if(event.type != SceneManagerEventTypeCustom || event.event != DoubleRainbowEventDialogCenter) {
        return false;
    }

    if(!double_rainbow_identify_open(app)) {
        dialog_ex_set_header(app->dialog, "Error", 64, 0, AlignCenter, AlignTop);
        dialog_ex_set_text(
            app->dialog, "Remote data missing.\nReinstall the app.", 64, 20, AlignCenter, AlignTop);
        dialog_ex_set_center_button_text(app->dialog, NULL);
        notification_message(app->notifications, &sequence_error);
        return true;
    }
    identify_reset(app->identify.engine);
    scene_manager_set_scene_state(app->scene_manager, DoubleRainbowSceneIdentify, 1); /* fresh */
    scene_manager_next_scene(app->scene_manager, DoubleRainbowSceneIdentify);
    return true;
}

void double_rainbow_scene_identify_intro_on_exit(void* context) {
    DoubleRainbow* app = context;
    dialog_ex_reset(app->dialog);
}
