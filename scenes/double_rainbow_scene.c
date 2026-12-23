#include "double_rainbow_scene.h"

#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_enter,
static void (*const double_rainbow_on_enter_handlers[])(void*) = {
#include "double_rainbow_scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_event,
static bool (*const double_rainbow_on_event_handlers[])(void* context, SceneManagerEvent event) = {
#include "double_rainbow_scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_exit,
static void (*const double_rainbow_on_exit_handlers[])(void* context) = {
#include "double_rainbow_scene_config.h"
};
#undef ADD_SCENE

const SceneManagerHandlers double_rainbow_scene_handlers = {
    .on_enter_handlers = double_rainbow_on_enter_handlers,
    .on_event_handlers = double_rainbow_on_event_handlers,
    .on_exit_handlers = double_rainbow_on_exit_handlers,
    .scene_num = DoubleRainbowSceneNum,
};
