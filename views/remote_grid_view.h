#pragma once

/**
 * Grid of labelled remote buttons (3 columns, 4 rows visible, scrolls with a
 * scrollbar when there are more) with a "Sending..." progress overlay, in the
 * spirit of the stock universal remotes.
 *
 * Pure presentation: arrows move the selection, OK reports
 * RemoteGridEventPress, Back while sending reports RemoteGridEventCancel.
 * Back while idle is left to the view dispatcher (leaves the scene).
 */

#include <gui/view.h>
#include <stdbool.h>
#include <stdint.h>

#define REMOTE_GRID_COLS         3
#define REMOTE_GRID_VISIBLE_ROWS 4
#define REMOTE_GRID_MAX_ROWS     8
#define REMOTE_GRID_MAX_CELLS    (REMOTE_GRID_COLS * REMOTE_GRID_MAX_ROWS)

typedef enum {
    RemoteGridEventPress,
    RemoteGridEventCancel,
} RemoteGridEventType;

typedef void (*RemoteGridCallback)(RemoteGridEventType type, uint8_t index, void* context);

typedef struct RemoteGridView RemoteGridView;

RemoteGridView* remote_grid_view_alloc(void);
void remote_grid_view_free(RemoteGridView* grid);
View* remote_grid_view_get_view(RemoteGridView* grid);

void remote_grid_view_set_callback(RemoteGridView* grid, RemoteGridCallback callback, void* context);

/** Set the buttons. Labels must outlive the view (use string literals). */
void remote_grid_view_set_cells(RemoteGridView* grid, const char* const* labels, uint8_t count);

void remote_grid_view_set_selected(RemoteGridView* grid, uint8_t index);
uint8_t remote_grid_view_get_selected(RemoteGridView* grid);

/** Show/update the sending overlay for cell `index`; total == 0 hides it. */
void remote_grid_view_set_progress(RemoteGridView* grid, uint8_t index, uint32_t done, uint32_t total);
