#include "../double_rainbow_i.h"

/*
 * Main menu.
 *
 * Fixed features get an entry in MenuIndex and in on_event's switch.
 * Code-cycler packs are data only: build a pack with tools/build_codepack.py,
 * drop it in files/ and add it to double_rainbow_packs[].
 */

enum {
    MenuIndexUniversalLed,
    MenuIndexIdentifyLed,
    MenuIndexIdentifySubGhz,
    MenuIndexPackBase, /* packs follow: MenuIndexPackBase + i */
};

static const DoubleRainbowPackInfo double_rainbow_packs[] = {
    {.label = "LED Code Cycler",
     .asset = APP_ASSETS_PATH("led_lighting.irpk"),
     .subghz_asset = APP_ASSETS_PATH("subghz_led.sgpk"),
     .subghz_index = APP_ASSETS_PATH("subghz_led.irrm")},
};
#define PACK_COUNT COUNT_OF(double_rainbow_packs)

static void double_rainbow_scene_start_submenu_callback(void* context, uint32_t index) {
    DoubleRainbow* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void double_rainbow_scene_start_on_enter(void* context) {
    DoubleRainbow* app = context;
    Submenu* submenu = app->submenu;

    /* Free per-feature data that only lives while its screens are open */
    double_rainbow_identify_close(app);

    submenu_set_header(submenu, "Double Rainbow");
    submenu_add_item(
        submenu,
        "Universal LED Remote",
        MenuIndexUniversalLed,
        double_rainbow_scene_start_submenu_callback,
        app);
    submenu_add_item(
        submenu,
        "Identify LED Lights",
        MenuIndexIdentifyLed,
        double_rainbow_scene_start_submenu_callback,
        app);
    submenu_add_item(
        submenu,
        "Sub-GHz Identify Lights",
        MenuIndexIdentifySubGhz,
        double_rainbow_scene_start_submenu_callback,
        app);
    for(uint32_t i = 0; i < PACK_COUNT; i++) {
        submenu_add_item(
            submenu,
            double_rainbow_packs[i].label,
            MenuIndexPackBase + i,
            double_rainbow_scene_start_submenu_callback,
            app);
    }
    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(app->scene_manager, DoubleRainbowSceneStart));

    view_dispatcher_switch_to_view(app->view_dispatcher, DoubleRainbowViewSubmenu);
}

bool double_rainbow_scene_start_on_event(void* context, SceneManagerEvent event) {
    DoubleRainbow* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    scene_manager_set_scene_state(app->scene_manager, DoubleRainbowSceneStart, event.event);

    if(event.event == MenuIndexUniversalLed) {
        scene_manager_next_scene(app->scene_manager, DoubleRainbowSceneUniversal);
        return true;
    }
    if(event.event == MenuIndexIdentifyLed || event.event == MenuIndexIdentifySubGhz) {
        app->identify.medium = event.event == MenuIndexIdentifySubGhz ? IdentifyMediumSubGhz :
                                                                        IdentifyMediumIr;
        scene_manager_next_scene(app->scene_manager, DoubleRainbowSceneIdentifyIntro);
        return true;
    }
    if(event.event >= MenuIndexPackBase && event.event < MenuIndexPackBase + PACK_COUNT) {
        app->pack_info = &double_rainbow_packs[event.event - MenuIndexPackBase];
        scene_manager_next_scene(app->scene_manager, DoubleRainbowSceneCodeCycler);
        return true;
    }
    return false;
}

void double_rainbow_scene_start_on_exit(void* context) {
    DoubleRainbow* app = context;
    submenu_reset(app->submenu);
}
