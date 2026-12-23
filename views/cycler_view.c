#include "cycler_view.h"

#include <furi.h>
#include <gui/elements.h>

#define LINE_LEN 48

struct CyclerView {
    View* view;
    CyclerViewCallback callback;
    void* context;
};

typedef struct {
    uint32_t index;
    uint32_t total;
    char button[LINE_LEN];
    char source[LINE_LEN];
    char detail[LINE_LEN];
    bool auto_running;
    uint32_t interval_ms;
    bool has_error;
    char error[LINE_LEN];
} CyclerViewModel;

static void draw_fitted(Canvas* canvas, uint8_t x, uint8_t y, const char* text, size_t width) {
    FuriString* str = furi_string_alloc_set(text);
    elements_string_fit_width(canvas, str, width);
    canvas_draw_str(canvas, x, y, furi_string_get_cstr(str));
    furi_string_free(str);
}

static void cycler_view_draw(Canvas* canvas, void* model_ptr) {
    CyclerViewModel* model = model_ptr;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    if(model->has_error) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 22, AlignCenter, AlignBottom, "Error");
        canvas_set_font(canvas, FontSecondary);
        elements_multiline_text_aligned(canvas, 64, 30, AlignCenter, AlignTop, model->error);
        return;
    }

    /* Header: mode on the left, position on the right */
    char buf[24];
    canvas_set_font(canvas, FontSecondary);
    if(model->auto_running) {
        snprintf(
            buf,
            sizeof(buf),
            "AUTO %lu.%lus",
            (unsigned long)(model->interval_ms / 1000),
            (unsigned long)((model->interval_ms % 1000) / 100));
    } else {
        snprintf(buf, sizeof(buf), "Hold OK: auto");
    }
    canvas_draw_str(canvas, 0, 8, buf);
    snprintf(buf, sizeof(buf), "%lu/%lu", (unsigned long)model->index + 1, (unsigned long)model->total);
    canvas_draw_str_aligned(canvas, 128, 0, AlignRight, AlignTop, buf);
    canvas_draw_line(canvas, 0, 10, 127, 10);

    /* Body */
    canvas_set_font(canvas, FontPrimary);
    draw_fitted(canvas, 0, 22, model->button, 128);
    canvas_set_font(canvas, FontSecondary);
    draw_fitted(canvas, 0, 33, model->source, 128);
    draw_fitted(canvas, 0, 43, model->detail, 128);

    /* Footer */
    elements_button_left(canvas, "Prev");
    elements_button_center(canvas, model->auto_running ? "Stop" : "Send");
    elements_button_right(canvas, "Next");
}

static bool cycler_view_input(InputEvent* event, void* context) {
    CyclerView* cycler = context;
    if(!cycler->callback) return false;

    const bool press = event->type == InputTypeShort || event->type == InputTypeRepeat;
    CyclerViewEvent out;

    if(event->key == InputKeyLeft && press) {
        out = CyclerViewEventPrev;
    } else if(event->key == InputKeyRight && press) {
        out = CyclerViewEventNext;
    } else if(event->key == InputKeyOk && event->type == InputTypeShort) {
        out = CyclerViewEventSend;
    } else if(event->key == InputKeyOk && event->type == InputTypeLong) {
        out = CyclerViewEventToggleAuto;
    } else if(event->key == InputKeyUp && press) {
        out = CyclerViewEventFaster;
    } else if(event->key == InputKeyDown && press) {
        out = CyclerViewEventSlower;
    } else {
        /* Back (and anything unhandled) goes to the view dispatcher */
        return event->key != InputKeyBack;
    }

    cycler->callback(out, cycler->context);
    return true;
}

CyclerView* cycler_view_alloc(void) {
    CyclerView* cycler = malloc(sizeof(CyclerView));
    cycler->callback = NULL;
    cycler->context = NULL;
    cycler->view = view_alloc();
    view_allocate_model(cycler->view, ViewModelTypeLocking, sizeof(CyclerViewModel));
    view_set_context(cycler->view, cycler);
    view_set_draw_callback(cycler->view, cycler_view_draw);
    view_set_input_callback(cycler->view, cycler_view_input);
    with_view_model(
        cycler->view, CyclerViewModel * model, { memset(model, 0, sizeof(*model)); }, false);
    return cycler;
}

void cycler_view_free(CyclerView* cycler) {
    view_free(cycler->view);
    free(cycler);
}

View* cycler_view_get_view(CyclerView* cycler) {
    return cycler->view;
}

void cycler_view_set_callback(CyclerView* cycler, CyclerViewCallback callback, void* context) {
    cycler->callback = callback;
    cycler->context = context;
}

void cycler_view_set_code(
    CyclerView* cycler,
    uint32_t index,
    uint32_t total,
    const char* button,
    const char* source,
    const char* detail) {
    with_view_model(
        cycler->view,
        CyclerViewModel * model,
        {
            model->has_error = false;
            model->index = index;
            model->total = total;
            strlcpy(model->button, button, sizeof(model->button));
            strlcpy(model->source, source, sizeof(model->source));
            strlcpy(model->detail, detail, sizeof(model->detail));
        },
        true);
}

void cycler_view_set_auto(CyclerView* cycler, bool running, uint32_t interval_ms) {
    with_view_model(
        cycler->view,
        CyclerViewModel * model,
        {
            model->auto_running = running;
            model->interval_ms = interval_ms;
        },
        true);
}

void cycler_view_set_error(CyclerView* cycler, const char* error) {
    with_view_model(
        cycler->view,
        CyclerViewModel * model,
        {
            model->has_error = true;
            strlcpy(model->error, error, sizeof(model->error));
        },
        true);
}
