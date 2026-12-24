#pragma once

/* Internal app state shared by all scenes. */

#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/submenu.h>
#include <gui/modules/dialog_ex.h>
#include <gui/modules/text_input.h>
#include <gui/modules/popup.h>
#include <gui/modules/validators.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include "core/codepack.h"
#include "core/identify.h"
#include "core/remote_index.h"
#include "core/subghz_pack.h"
#include "core/subghz_tx.h"
#include "views/cycler_view.h"
#include "views/remote_grid_view.h"
#include "views/identify_view.h"
#include "scenes/double_rainbow_scene.h"

/** One view per screen type; scenes switch between them. */
typedef enum {
    DoubleRainbowViewSubmenu,
    DoubleRainbowViewCycler,
    DoubleRainbowViewRemoteGrid,
    DoubleRainbowViewDialog,
    DoubleRainbowViewTextInput,
    DoubleRainbowViewPopup,
    DoubleRainbowViewIdentify,
} DoubleRainbowView;

/** Custom events delivered to the active scene's on_event. */
typedef enum {
    /* 0..99 are CyclerViewEvent values forwarded unchanged */
    DoubleRainbowEventAutoTick = 100,
    /* Universal remote */
    DoubleRainbowEventUniversalSendNext = 110,
    DoubleRainbowEventUniversalCancel = 111,
    DoubleRainbowEventUniversalPressBase = 200, /* + button index */
    /* Identify: IdentifyViewEvent values are forwarded as 300 + value */
    DoubleRainbowEventIdentifyViewBase = 300,
    DoubleRainbowEventIdentifySendNext = 320,
    DoubleRainbowEventDialogLeft = 330,
    DoubleRainbowEventDialogCenter = 331,
    DoubleRainbowEventDialogRight = 332,
    DoubleRainbowEventTextInputDone = 340,
    DoubleRainbowEventPopupDone = 341,
} DoubleRainbowEvent;

#define DOUBLE_RAINBOW_SAVE_NAME_LEN 25

/** What an Identify session sends: the same screens serve both. */
typedef enum {
    IdentifyMediumIr,
    IdentifyMediumSubGhz,
} IdentifyMedium;

/** State of the Identify feature, alive from its intro screen until the menu. */
typedef struct {
    IdentifyMedium medium; /* set by the menu before the intro screen */
    Codepack* pack;      /* IR: code table the index points into */
    SubGhzPack* subghz_pack; /* Sub-GHz: code table the index points into */
    SubGhzTx* subghz_tx; /* Sub-GHz: holds the radio during the session */
    RemoteIndex* index;  /* remotes as lists of code indices */
    Identify* engine;    /* elimination state */
    uint16_t send_pos;   /* next batch entry to send */
    bool sending;
    uint16_t result;     /* identified remote */
    uint16_t test_pos;   /* Result screen "Test" button cycles through its codes */
    char save_name[DOUBLE_RAINBOW_SAVE_NAME_LEN];
    ValidatorIsFile* validator;
} IdentifySession;

/** A pack the code cycler can step through (see scene_start.c). */
typedef struct {
    const char* label; /* menu text and header */
    const char* asset; /* IR pack in the app's assets folder */
    /* Optional Sub-GHz codes, stepped through after the IR ones: the pack and
     * the remote index that names its codes (both NULL if there are none) */
    const char* subghz_asset;
    const char* subghz_index;
} DoubleRainbowPackInfo;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    NotificationApp* notifications;
    Storage* storage;

    Submenu* submenu;
    CyclerView* cycler;
    RemoteGridView* remote_grid;
    DialogEx* dialog;
    TextInput* text_input;
    Popup* popup;
    IdentifyView* identify_view;

    /* The open pack and current code; owned by whichever scene is active */
    Codepack* pack;
    IrCode code;
    uint32_t index;

    /* Code cycler state. Positions 0..IR count-1 are app->pack's codes, the
     * rest are app->subghz_pack's */
    RemoteIndex* cycler_subghz_index; /* names for the Sub-GHz codes */
    SubGhzCode subghz_code; /* current code when it is a Sub-GHz one */
    bool cycler_on_subghz;
    const DoubleRainbowPackInfo* pack_info; /* set by the menu before entering the cycler */
    FuriTimer* auto_timer;
    bool auto_running;
    uint8_t interval_idx;

    /* Universal remote state */
    bool universal_sending;
    uint8_t universal_button;
    uint32_t universal_total; /* IR codes + Sub-GHz codes of the pressed button */
    uint16_t universal_subghz_sent;
    SubGhzPack* subghz_pack; /* NULL if the function has no Sub-GHz codes */
    SubGhzTx* subghz_tx; /* holds the radio while the scene is open */

    /* Identify state (NULL members when not in use) */
    IdentifySession identify;
} DoubleRainbow;

/* double_rainbow_identify.c: everything that differs between an infrared and
 * a Sub-GHz session, so the identify scenes do not have to care */
bool double_rainbow_identify_open(DoubleRainbow* app);
void double_rainbow_identify_close(DoubleRainbow* app);
/** Transmit code #code of the session's pack (blocking). */
bool double_rainbow_identify_send(DoubleRainbow* app, uint16_t code);
/** Short description of one code for the question screen. */
void double_rainbow_identify_code_label(DoubleRainbow* app, uint16_t code, char* out, size_t size);
/** Candidates still possible, not counting the "none of these" entry. */
uint16_t double_rainbow_identify_remotes_left(DoubleRainbow* app);
/** True for the index's "none of these" entry (a remote without codes). */
bool double_rainbow_identify_is_no_match(DoubleRainbow* app, uint16_t remote);
/** Export the result as app->identify.save_name where the stock apps list it. */
bool double_rainbow_identify_save(DoubleRainbow* app);
/** Folder and extension the export goes to (extension "" = a folder). */
const char* double_rainbow_identify_save_dir(const DoubleRainbow* app);
const char* double_rainbow_identify_save_extension(const DoubleRainbow* app);

/* Forward DialogEx results as DoubleRainbowEventDialog* custom events. */
void double_rainbow_dialog_callback(DialogExResult result, void* context);
