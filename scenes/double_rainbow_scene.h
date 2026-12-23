#pragma once

#include <gui/scene_manager.h>

/* Scene ids: DoubleRainbowScene<Name> */
#define ADD_SCENE(prefix, name, id) DoubleRainbowScene##id,
typedef enum {
#include "double_rainbow_scene_config.h"
    DoubleRainbowSceneNum,
} DoubleRainbowScene;
#undef ADD_SCENE

extern const SceneManagerHandlers double_rainbow_scene_handlers;

/* Handler prototypes */
#define ADD_SCENE(prefix, name, id) void prefix##_scene_##name##_on_enter(void*);
#include "double_rainbow_scene_config.h"
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) \
    bool prefix##_scene_##name##_on_event(void* context, SceneManagerEvent event);
#include "double_rainbow_scene_config.h"
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) void prefix##_scene_##name##_on_exit(void* context);
#include "double_rainbow_scene_config.h"
#undef ADD_SCENE
