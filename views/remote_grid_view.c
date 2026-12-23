#include "remote_grid_view.h"

#include <furi.h>
#include <gui/elements.h>

#define CELL_W 41 /* 3 x 41 = 123 px, leaving room for the 3 px scrollbar */
#define CELL_H 16
#define GRID_X 0

struct RemoteGridView {
    View* view;
    RemoteGridCallback callback;
    void* context;
};

typedef struct {
    const char* const* labels;
    uint8_t count;
    uint8_t selected;
    uint8_t top_row; /* first visible row */
    /* sending overlay */
    bool sending;
    uint8_t sending_index;
    uint32_t done;
    uint32_t total;
} RemoteGridModel;

static uint8_t row_count(const RemoteGridModel* model) {
    return (uint8_t)((model->count + REMOTE_GRID_COLS - 1) / REMOTE_GRID_COLS);
}

/* Scroll so the selected cell's row is visible. */
static void keep_selection_visible(RemoteGridModel* model) {
    const uint8_t row = model->selected / REMOTE_GRID_COLS;
    if(row < model->top_row) {
        model->top_row = row;
    } else if(row >= model->top_row + REMOTE_GRID_VISIBLE_ROWS) {
        model->top_row = (uint8_t)(row - REMOTE_GRID_VISIBLE_ROWS + 1);
    }
}

static void draw_grid(Canvas* canvas, const RemoteGridModel* model) {
    canvas_set_font(canvas, FontSecondary);
    const uint8_t first = model->top_row * REMOTE_GRID_COLS;
    const uint8_t last = (model->top_row + REMOTE_GRID_VISIBLE_ROWS) * REMOTE_GRID_COLS;
    for(uint8_t i = first; i < model->count && i < last; i++) {
        int32_t x = GRID_X + (i % REMOTE_GRID_COLS) * CELL_W;
        int32_t y = (i / REMOTE_GRID_COLS - model->top_row) * CELL_H;
        if(i == model->selected) {
            canvas_draw_rbox(canvas, x + 1, y + 1, CELL_W - 2, CELL_H - 2, 3);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_draw_rframe(canvas, x + 1, y + 1, CELL_W - 2, CELL_H - 2, 3);
        }
        canvas_draw_str_aligned(
            canvas, x + CELL_W / 2, y + CELL_H / 2, AlignCenter, AlignCenter, model->labels[i]);
        canvas_set_color(canvas, ColorBlack);
    }
    if(row_count(model) > REMOTE_GRID_VISIBLE_ROWS) {
        elements_scrollbar(canvas, model->selected / REMOTE_GRID_COLS, row_count(model));
    }
}

static void draw_sending(Canvas* canvas, const RemoteGridModel* model) {
    const int32_t x = 6, y = 8, w = 116, h = 48;
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x, y, w, h);
    canvas_set_color(canvas, ColorBlack);
    elements_bold_rounded_frame(canvas, x, y, w, h);

    char buf[32];
    canvas_set_font(canvas, FontPrimary);
    snprintf(buf, sizeof(buf), "Sending: %s", model->labels[model->sending_index]);
    canvas_draw_str_aligned(canvas, 64, y + 6, AlignCenter, AlignTop, buf);

    snprintf(buf, sizeof(buf), "%lu/%lu", (unsigned long)model->done, (unsigned long)model->total);
    float progress = model->total ? (float)model->done / (float)model->total : 0.0f;
    elements_progress_bar_with_text(canvas, x + 6, y + 19, w - 12, progress, buf);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, y + h - 4, AlignCenter, AlignBottom, "Back: stop");
}

static void remote_grid_view_draw(Canvas* canvas, void* model_ptr) {
    RemoteGridModel* model = model_ptr;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(!model->labels || model->count == 0) return;
    draw_grid(canvas, model);
    if(model->sending) draw_sending(canvas, model);
}

static bool remote_grid_view_input(InputEvent* event, void* context) {
    RemoteGridView* grid = context;
    bool consumed = false;
    bool notify = false;
    RemoteGridEventType type = RemoteGridEventPress;
    uint8_t index = 0;

    with_view_model(
        grid->view,
        RemoteGridModel * model,
        {
            if(model->sending) {
                /* Swallow everything while sending; Back cancels. */
                consumed = true;
                if(event->key == InputKeyBack && event->type == InputTypeShort) {
                    notify = true;
                    type = RemoteGridEventCancel;
                    index = model->sending_index;
                }
            } else if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
                const uint8_t n = model->count;
                const uint8_t col = model->selected % REMOTE_GRID_COLS;
                const uint8_t rows = row_count(model);
                const uint8_t row = model->selected / REMOTE_GRID_COLS;
                uint8_t next = model->selected;

                switch(event->key) {
                case InputKeyLeft:
                    next = (model->selected + n - 1) % n;
                    consumed = true;
                    break;
                case InputKeyRight:
                    next = (model->selected + 1) % n;
                    consumed = true;
                    break;
                case InputKeyUp:
                    next = ((row + rows - 1) % rows) * REMOTE_GRID_COLS + col;
                    consumed = true;
                    break;
                case InputKeyDown:
                    next = ((row + 1) % rows) * REMOTE_GRID_COLS + col;
                    consumed = true;
                    break;
                case InputKeyOk:
                    if(event->type == InputTypeShort) {
                        notify = true;
                        type = RemoteGridEventPress;
                        index = model->selected;
                    }
                    consumed = true;
                    break;
                default:
                    break; /* Back: leave to the view dispatcher */
                }
                if(next >= n) next = n - 1; /* partial last row */
                model->selected = next;
                keep_selection_visible(model);
            }
        },
        consumed);

    if(notify && grid->callback) grid->callback(type, index, grid->context);
    return consumed;
}

RemoteGridView* remote_grid_view_alloc(void) {
    RemoteGridView* grid = malloc(sizeof(RemoteGridView));
    grid->callback = NULL;
    grid->context = NULL;
    grid->view = view_alloc();
    view_allocate_model(grid->view, ViewModelTypeLocking, sizeof(RemoteGridModel));
    view_set_context(grid->view, grid);
    view_set_draw_callback(grid->view, remote_grid_view_draw);
    view_set_input_callback(grid->view, remote_grid_view_input);
    with_view_model(
        grid->view, RemoteGridModel * model, { memset(model, 0, sizeof(*model)); }, false);
    return grid;
}

void remote_grid_view_free(RemoteGridView* grid) {
    view_free(grid->view);
    free(grid);
}

View* remote_grid_view_get_view(RemoteGridView* grid) {
    return grid->view;
}

void remote_grid_view_set_callback(RemoteGridView* grid, RemoteGridCallback callback, void* context) {
    grid->callback = callback;
    grid->context = context;
}

void remote_grid_view_set_cells(RemoteGridView* grid, const char* const* labels, uint8_t count) {
    furi_check(count <= REMOTE_GRID_MAX_CELLS);
    with_view_model(
        grid->view,
        RemoteGridModel * model,
        {
            model->labels = labels;
            model->count = count;
            if(model->selected >= count) model->selected = 0;
            model->top_row = 0;
            keep_selection_visible(model);
            model->sending = false;
        },
        true);
}

void remote_grid_view_set_selected(RemoteGridView* grid, uint8_t index) {
    with_view_model(
        grid->view,
        RemoteGridModel * model,
        {
            if(index < model->count) model->selected = index;
            keep_selection_visible(model);
        },
        true);
}

uint8_t remote_grid_view_get_selected(RemoteGridView* grid) {
    uint8_t selected = 0;
    with_view_model(grid->view, RemoteGridModel * model, { selected = model->selected; }, false);
    return selected;
}

void remote_grid_view_set_progress(RemoteGridView* grid, uint8_t index, uint32_t done, uint32_t total) {
    with_view_model(
        grid->view,
        RemoteGridModel * model,
        {
            model->sending = total > 0;
            model->sending_index = index;
            model->done = done;
            model->total = total;
        },
        true);
}
