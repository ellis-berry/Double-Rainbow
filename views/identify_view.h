#pragma once

/**
 * Identify question screen.
 *
 *   sending: progress bar; Back stops sending
 *   idle   : "Did the lights change?"  [No] [Resend] [Yes]; Back = undo
 */

#include <gui/view.h>
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    IdentifyViewEventNo,
    IdentifyViewEventYes,
    IdentifyViewEventResend,
    IdentifyViewEventUndo,
    IdentifyViewEventStop,
} IdentifyViewEvent;

typedef void (*IdentifyViewCallback)(IdentifyViewEvent event, void* context);

typedef struct IdentifyView IdentifyView;

IdentifyView* identify_view_alloc(void);
void identify_view_free(IdentifyView* iv);
View* identify_view_get_view(IdentifyView* iv);

void identify_view_set_callback(IdentifyView* iv, IdentifyViewCallback callback, void* context);

/** Question header info. `detail` is shown under the question (e.g. the
 *  single code being tested, or a hint); may be empty. */
void identify_view_set_question(
    IdentifyView* iv,
    uint16_t question,
    uint16_t candidates,
    uint16_t batch_size,
    const char* detail);

/** sent < total shows the progress bar; sent >= total shows the question. */
void identify_view_set_progress(IdentifyView* iv, uint16_t sent, uint16_t total);
