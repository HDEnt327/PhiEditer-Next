#include "editor.h"
#include "dialog_data.h"

#define WINAPI __attribute__((stdcall, force_align_arg_pointer))
#define USERPROC __attribute__((stdcall))
#define AT(image, offset, type) (*(type *)((image) + (offset)))

enum {
    SELECTED_LINE = 0x6f924, SELECTED_EVENT = 0x6f900, EVENT_TYPE = 0x6f8c0,
    LINES = 0x7ab38, LINE_STRIDE = 0x88, POSITION_VECTOR = 0x3c, MOVE_VECTOR = 0x60,
    TEMPO_BEGIN = 0x7a924, TEMPO_END = 0x7a928, ADD_MOVE = 0x6020,
    GET_MODULE_HANDLE = 0x560ec, GET_PROC_ADDRESS = 0x5609c, EDIT_MODE = 0x73526, EVENT_PANEL = 0x74cfb,
    KEY_SHIFT_LEFT = 12, KEY_SHIFT_RIGHT = 13, KEY_CTRL_LEFT = 14, KEY_CTRL_RIGHT = 15,
    KEY_F8 = 54, KEY_UPPER_L = 104, KEY_LOWER_L = 135,
    WM_INITDIALOG = 0x110, WM_COMMAND = 0x111, WM_CLOSE = 0x10,
    ID_OK = 1, ID_CANCEL = 2, ID_X = 101, ID_Y = 102, ID_STEPS = 103,
};

typedef i32 (USERPROC *DialogProc)(void *, u32, uptr, uptr);

typedef struct {
    void *(USERPROC *active_window)(void);
    i32 (USERPROC *show_dialog)(void *, const void *, void *, DialogProc, uptr);
    i32 (USERPROC *end_dialog)(void *, i32);
    i32 (USERPROC *set_int)(void *, i32, u32, i32);
    u32 (USERPROC *get_text)(void *, i32, char *, i32);
    i32 (USERPROC *message_box)(void *, const char *, const char *, u32);
} UserApi;

typedef struct {
    uptr image;
    uptr line;
    Movement *event;
    double x0, y0;
    i32 x_easing, y_easing, steps;
    Sample samples[MAX_SEGMENTS];
    int count;
} Edit;

static UserApi api;
static int modifiers;
static int easing_pending;
static Edit *current_dialog;

typedef void *(USERPROC *ModuleLookup)(const u16 *);
typedef void *(USERPROC *SymbolLookup)(void *, const char *);

static int resolve_user_api(uptr image) {
    static const u16 user32[] = {'u','s','e','r','3','2','.','d','l','l',0};
    ModuleLookup module = AT(image, GET_MODULE_HANDLE, ModuleLookup);
    SymbolLookup symbol = AT(image, GET_PROC_ADDRESS, SymbolLookup);
    void *handle = module(user32);
    if (!handle)
        return 0;
    api.active_window = symbol(handle, "GetActiveWindow");
    api.show_dialog = symbol(handle, "DialogBoxIndirectParamA");
    api.end_dialog = symbol(handle, "EndDialog");
    api.set_int = symbol(handle, "SetDlgItemInt");
    api.get_text = symbol(handle, "GetDlgItemTextA");
    api.message_box = symbol(handle, "MessageBoxA");
    return api.active_window &&
           api.show_dialog && api.end_dialog && api.set_int && api.get_text && api.message_box;
}

static void explain(void *owner, const char *text) {
    api.message_box(owner, text, "PhiEditer - Independent axis easing", 0x30);
}

static int read_int(void *window, int item, int low, int high, int *result) {
    char field[16];
    u32 length = api.get_text(window, item, field, sizeof(field));
    if (!length || length == sizeof(field) - 1)
        return 0;
    int value = 0;
    for (u32 i = 0; i < length; ++i) {
        if (field[i] < '0' || field[i] > '9')
            return 0;
        value = value * 10 + (field[i] - '0');
        if (value > high)
            return 0;
    }
    if (value < low)
        return 0;
    *result = value;
    return 1;
}

static i32 WINAPI easing_dialog(void *window, u32 message, uptr arg, uptr data) {
    (void)data;
    Edit *edit = current_dialog;
    if (message == WM_INITDIALOG) {
        api.set_int(window, ID_X, edit->x_easing, 0);
        api.set_int(window, ID_Y, edit->y_easing, 0);
        api.set_int(window, ID_STEPS, edit->steps, 0);
        return 1;
    }
    if (message == WM_CLOSE || (message == WM_COMMAND && (u16)arg == ID_CANCEL)) {
        api.end_dialog(window, 0);
        return 1;
    }
    if (message != WM_COMMAND || (u16)arg != ID_OK)
        return 0;
    if (!read_int(window, ID_X, 1, 29, &edit->x_easing) ||
        !read_int(window, ID_Y, 1, 29, &edit->y_easing) ||
        !read_int(window, ID_STEPS, 1, 1000, &edit->steps)) {
        explain(window, "Enter easing IDs from 1 to 29 and steps per beat from 1 to 1000.");
        return 1;
    }

    const Tempo *first = AT(edit->image, TEMPO_BEGIN, Tempo *);
    const Tempo *end = AT(edit->image, TEMPO_END, Tempo *);
    const char *error = sample_movement(edit->image, edit->event, edit->x0, edit->y0,
                                       edit->x_easing, edit->y_easing, edit->steps,
                                       first, end, edit->samples, &edit->count);
    if (error) {
        explain(window, error);
        return 1;
    }
    api.end_dialog(window, 1);
    return 1;
}

static const char *find_movement(uptr image, Edit *edit) {
    i32 line_index = AT(image, SELECTED_LINE, i32);
    i32 id = AT(image, SELECTED_EVENT, i32);
    if (AT(image, EVENT_TYPE, i32) != 2 || id < 0 || line_index < 0 || line_index >= 50)
        return "Select one movement event in the judge-line event editor first.";
    edit->image = image;
    edit->line = image + LINES + line_index * LINE_STRIDE;
    Moves *moves = (Moves *)(edit->line + MOVE_VECTOR);
    edit->event = 0;
    for (Movement *move = moves->begin; move != moves->end; ++move) {
        if (move->id == id) {
            edit->event = move;
            break;
        }
    }
    if (!edit->event)
        return "The selected movement event could not be found on this judge line.";

    const double start = edit->event->start;
    const double end = edit->event->end;
    const Position *first = AT(edit->line, POSITION_VECTOR, Position *);
    const Position *last = AT(edit->line, POSITION_VECTOR + 4, Position *);
    double anchor = -1e100;
    for (const Position *position = first; position != last; ++position) {
        if (position->time > start && position->time < end)
            return "A position jump falls inside this movement. Split it at the jump first.";
        if (position->time <= start && position->time >= anchor) {
            anchor = position->time;
            edit->x0 = position->x;
            edit->y0 = position->y;
        }
    }
    const Movement *previous = 0;
    for (Movement *move = moves->begin; move != moves->end; ++move) {
        if (move == edit->event)
            continue;
        if (move->start < end && move->end > start)
            return "Another movement overlaps this one. Separate the two movements first.";
        if (move->end <= start && (!previous || move->end >= previous->end))
            previous = move;
    }
    if (previous && previous->end > anchor) {
        anchor = previous->end;
        edit->x0 = previous->x;
        edit->y0 = previous->y;
    }
    if (anchor == -1e100)
        return "Add a starting position event at or before this movement.";
    return 0;
}

static void linearize_selected_move(uptr image, void *owner) {
    Edit edit;
    const char *error = find_movement(image, &edit);
    if (error) {
        explain(owner, error);
        return;
    }

    edit.x_easing = edit.event->easing >= 1 && edit.event->easing <= 29 ? edit.event->easing : 1;
    edit.y_easing = 1;
    edit.steps = 8;
    current_dialog = &edit;
    i32 result = api.show_dialog((void *)image, dialog_template, owner, easing_dialog, 0);
    current_dialog = 0;
    if (result == -1) {
        explain(owner, "Windows could not open the easing dialog.");
        return;
    }
    if (result != 1)
        return;

    // Reuse the first event's ID so its existing marker remains valid. The
    // native method creates new IDs, vector entries, and marker-map entries.
    edit.event->end = edit.samples[0].seconds;
    edit.event->x = edit.samples[0].x;
    edit.event->y = edit.samples[0].y;
    edit.event->easing = 1;
    for (int i = 1; i < edit.count; ++i) {
        const Sample *sample = &edit.samples[i];
        call_add_move(image + ADD_MOVE, (void *)edit.line, (sample - 1)->seconds,
                      sample->seconds, sample->x, sample->y, 1);
    }

    AT(image, SELECTED_EVENT, i32) = -1;
    AT(image, EVENT_TYPE, i32) = -1;
}

// Called directly by the chart's Cocos2d keyboard listeners. Queue the
// command for the next frame so the modal dialog never runs inside dispatch.
void editor_key(i32 key, i32 pressed) {
    if (key >= KEY_SHIFT_LEFT && key <= KEY_CTRL_RIGHT) {
        int bit = 1 << (key - KEY_SHIFT_LEFT);
        modifiers = pressed ? modifiers | bit : modifiers & ~bit;
    }
    if (pressed && (key == KEY_F8 ||
        ((key == KEY_UPPER_L || key == KEY_LOWER_L) && (modifiers & 3) && (modifiers & 12)))) {
        easing_pending = 1;
    }
}

void editor_tick(uptr image) {
    if (!easing_pending || current_dialog)
        return;
    easing_pending = 0;

    static int api_ready;
    if (!api_ready && !(api_ready = resolve_user_api(image)))
        return;
    void *owner = api.active_window();
    if (!AT(image, EDIT_MODE, u8) || !AT(image, EVENT_PANEL, u8)) {
        explain(owner, "Open judge-line event editing and select a movement event first.");
        return;
    }
    linearize_selected_move(image, owner);
}

_Static_assert(sizeof(Movement) == 0x28, "Native movement size");
_Static_assert(sizeof(Position) == 0x20, "Native position size");
_Static_assert(sizeof(Tempo) == 0x18, "Native BPM entry size");
