#include "identify_view.h"

#include <furi.h>
#include <gui/elements.h>

#define DETAIL_LEN 64

struct IdentifyView {
    View* view;
    IdentifyViewCallback callback;
    void* context;
};

typedef struct {
    uint16_t question;
    uint16_t candidates;
    uint16_t batch_size;
    uint16_t sent;
    uint16_t total;
    char detail[DETAIL_LEN];
} IdentifyViewModel;

static bool is_sending(const IdentifyViewModel* m) {
    return m->sent < m->total;
}

static void identify_view_draw(Canvas* canvas, void* model_ptr) {
    IdentifyViewModel* m = model_ptr;
    char buf[32];
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    canvas_set_font(canvas, FontPrimary);
    snprintf(buf, sizeof(buf), "Question %u", m->question);
    canvas_draw_str(canvas, 0, 9, buf);
    canvas_set_font(canvas, FontSecondary);
    snprintf(buf, sizeof(buf), "%u left", m->candidates);
    canvas_draw_str_aligned(canvas, 128, 1, AlignRight, AlignTop, buf);
    canvas_draw_line(canvas, 0, 11, 127, 11);

    if(is_sending(m)) {
        snprintf(buf, sizeof(buf), "Sending %u code%s... watch!", m->total, m->total == 1 ? "" : "s");
        canvas_draw_str(canvas, 0, 23, buf);
        snprintf(buf, sizeof(buf), "%u/%u", m->sent, m->total);
        elements_progress_bar_with_text(canvas, 0, 28, 128, (float)m->sent / m->total, buf);
        canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "Back: stop");
        return;
    }

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 0, 25, "Did the lights change?");
    canvas_set_font(canvas, FontSecondary);
    if(m->detail[0]) {
        FuriString* s = furi_string_alloc_set(m->detail);
        elements_string_fit_width(canvas, s, 128);
        canvas_draw_str(canvas, 0, 37, furi_string_get_cstr(s));
        furi_string_free(s);
    }
    canvas_draw_str(canvas, 0, 47, "Back: undo last answer");

    elements_button_left(canvas, "No");
    elements_button_center(canvas, "Resend");
    elements_button_right(canvas, "Yes");
}

static bool identify_view_input(InputEvent* event, void* context) {
    IdentifyView* iv = context;
    if(event->type != InputTypeShort) {
        /* swallow press/release/long of handled keys, let Back through */
        return event->key != InputKeyBack;
    }

    bool sending = false;
    with_view_model(iv->view, IdentifyViewModel * m, { sending = is_sending(m); }, false);

    IdentifyViewEvent out;
    if(sending) {
        if(event->key != InputKeyBack) return true; /* ignore while sending */
        out = IdentifyViewEventStop;
    } else {
        switch(event->key) {
        case InputKeyLeft:
            out = IdentifyViewEventNo;
            break;
        case InputKeyRight:
            out = IdentifyViewEventYes;
            break;
        case InputKeyOk:
            out = IdentifyViewEventResend;
            break;
        case InputKeyBack:
            out = IdentifyViewEventUndo;
            break;
        default:
            return true;
        }
    }
    if(iv->callback) iv->callback(out, iv->context);
    return true;
}

IdentifyView* identify_view_alloc(void) {
    IdentifyView* iv = malloc(sizeof(IdentifyView));
    iv->callback = NULL;
    iv->context = NULL;
    iv->view = view_alloc();
    view_allocate_model(iv->view, ViewModelTypeLocking, sizeof(IdentifyViewModel));
    view_set_context(iv->view, iv);
    view_set_draw_callback(iv->view, identify_view_draw);
    view_set_input_callback(iv->view, identify_view_input);
    with_view_model(
        iv->view, IdentifyViewModel * m, { memset(m, 0, sizeof(*m)); }, false);
    return iv;
}

void identify_view_free(IdentifyView* iv) {
    view_free(iv->view);
    free(iv);
}

View* identify_view_get_view(IdentifyView* iv) {
    return iv->view;
}

void identify_view_set_callback(IdentifyView* iv, IdentifyViewCallback callback, void* context) {
    iv->callback = callback;
    iv->context = context;
}

void identify_view_set_question(
    IdentifyView* iv,
    uint16_t question,
    uint16_t candidates,
    uint16_t batch_size,
    const char* detail) {
    with_view_model(
        iv->view,
        IdentifyViewModel * m,
        {
            m->question = question;
            m->candidates = candidates;
            m->batch_size = batch_size;
            strlcpy(m->detail, detail ? detail : "", sizeof(m->detail));
        },
        true);
}

void identify_view_set_progress(IdentifyView* iv, uint16_t sent, uint16_t total) {
    with_view_model(
        iv->view,
        IdentifyViewModel * m,
        {
            m->sent = sent;
            m->total = total;
        },
        true);
}
