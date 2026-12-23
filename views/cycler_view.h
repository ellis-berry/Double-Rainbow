#pragma once

/**
 * Generic "step through a list of codes" screen.
 *
 * Pure presentation: it draws what it is told and reports button presses as
 * CyclerViewEvent values. The scene decides what an event means.
 *
 *   Left / Right   previous / next (hold to repeat)
 *   OK             send current code (stops auto mode)
 *   Hold OK        start / stop auto cycling
 *   Up / Down      auto cycling faster / slower
 */

#include <gui/view.h>
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    CyclerViewEventPrev,
    CyclerViewEventNext,
    CyclerViewEventSend,
    CyclerViewEventToggleAuto,
    CyclerViewEventFaster,
    CyclerViewEventSlower,
} CyclerViewEvent;

typedef void (*CyclerViewCallback)(CyclerViewEvent event, void* context);

typedef struct CyclerView CyclerView;

CyclerView* cycler_view_alloc(void);
void cycler_view_free(CyclerView* cycler);
View* cycler_view_get_view(CyclerView* cycler);

void cycler_view_set_callback(CyclerView* cycler, CyclerViewCallback callback, void* context);

/** Update the displayed code. Strings are copied. */
void cycler_view_set_code(
    CyclerView* cycler,
    uint32_t index,
    uint32_t total,
    const char* button,
    const char* source,
    const char* detail);

void cycler_view_set_auto(CyclerView* cycler, bool running, uint32_t interval_ms);

/** Show a full-screen error instead of a code (e.g. missing code pack). */
void cycler_view_set_error(CyclerView* cycler, const char* error);
