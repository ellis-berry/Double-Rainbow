#include "double_rainbow_i.h"

static bool double_rainbow_custom_event_callback(void* context, uint32_t event) {
    DoubleRainbow* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool double_rainbow_back_event_callback(void* context) {
    DoubleRainbow* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static DoubleRainbow* double_rainbow_alloc(void) {
    DoubleRainbow* app = malloc(sizeof(DoubleRainbow));
    memset(app, 0, sizeof(DoubleRainbow));

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->storage = furi_record_open(RECORD_STORAGE);

    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&double_rainbow_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, double_rainbow_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, double_rainbow_back_event_callback);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->submenu = submenu_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DoubleRainbowViewSubmenu, submenu_get_view(app->submenu));

    app->cycler = cycler_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DoubleRainbowViewCycler, cycler_view_get_view(app->cycler));

    app->remote_grid = remote_grid_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DoubleRainbowViewRemoteGrid, remote_grid_view_get_view(app->remote_grid));

    app->dialog = dialog_ex_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DoubleRainbowViewDialog, dialog_ex_get_view(app->dialog));

    app->text_input = text_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DoubleRainbowViewTextInput, text_input_get_view(app->text_input));

    app->popup = popup_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DoubleRainbowViewPopup, popup_get_view(app->popup));

    app->identify_view = identify_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DoubleRainbowViewIdentify, identify_view_get_view(app->identify_view));

    return app;
}

static void double_rainbow_free(DoubleRainbow* app) {
    view_dispatcher_remove_view(app->view_dispatcher, DoubleRainbowViewSubmenu);
    view_dispatcher_remove_view(app->view_dispatcher, DoubleRainbowViewCycler);
    view_dispatcher_remove_view(app->view_dispatcher, DoubleRainbowViewRemoteGrid);
    view_dispatcher_remove_view(app->view_dispatcher, DoubleRainbowViewDialog);
    view_dispatcher_remove_view(app->view_dispatcher, DoubleRainbowViewTextInput);
    view_dispatcher_remove_view(app->view_dispatcher, DoubleRainbowViewPopup);
    view_dispatcher_remove_view(app->view_dispatcher, DoubleRainbowViewIdentify);
    submenu_free(app->submenu);
    cycler_view_free(app->cycler);
    remote_grid_view_free(app->remote_grid);
    dialog_ex_free(app->dialog);
    text_input_free(app->text_input);
    popup_free(app->popup);
    identify_view_free(app->identify_view);
    double_rainbow_identify_close(app);

    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);

    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t double_rainbow_app(void* p) {
    UNUSED(p);
    DoubleRainbow* app = double_rainbow_alloc();
    scene_manager_next_scene(app->scene_manager, DoubleRainbowSceneStart);
    view_dispatcher_run(app->view_dispatcher);
    double_rainbow_free(app);
    return 0;
}
