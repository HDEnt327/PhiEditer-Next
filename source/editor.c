#include "editor.h"
#include "dialog_data.h"

#define WINAPI __attribute__((stdcall, force_align_arg_pointer))
#define USERPROC __attribute__((stdcall))
#define AT(image, offset, type) (*(type *)((image) + (offset)))

enum {
    SELECTED_EVENT = 0x6f900, EVENT_TYPE = 0x6f8c0,
    SPEED_VECTOR = 0x30, ALPHA_JUMP_VECTOR = 0x54, ALPHA_FADE_VECTOR = 0x78,
    ADD_SPEED = 0x5d60, ADD_ALPHA_FADE = 0x61a0,
    POSITION_VECTOR = 0x3c, MOVE_VECTOR = 0x60,
    TEMPO_BEGIN = 0x7a924, TEMPO_END = 0x7a928, ADD_MOVE = 0x6020,
    GET_MODULE_HANDLE = 0x560ec, GET_PROC_ADDRESS = 0x5609c, EDIT_MODE = 0x73526, EVENT_PANEL = 0x74cfb,
    KEY_SHIFT_LEFT = 12, KEY_SHIFT_RIGHT = 13, KEY_CTRL_LEFT = 14, KEY_CTRL_RIGHT = 15,
    KEY_F7 = 53, KEY_F8 = 54, KEY_F9 = 55, KEY_UPPER_L = 104, KEY_LOWER_L = 135,
    WM_INITDIALOG = 0x110, WM_COMMAND = 0x111, WM_CLOSE = 0x10,
    ID_OK = 1, ID_CANCEL = 2, ID_X = 101, ID_Y = 102, ID_STEPS = 103,
    ID_LINE_COUNT = 104, ID_ADD_LINE = 105, ID_REMOVE_LINE = 106,
    ID_FOLLOW_MOVE = 107, ID_FOLLOW_ROTATION = 108, ID_FOLLOW_ALPHA = 109, ID_FOLLOW_SPEED = 110,
    ID_START_BEAT = 111, ID_END_BEAT = 112, ID_RANGE_ONLY = 113,
};

typedef i32 (USERPROC *DialogProc)(void *, u32, uptr, uptr);

typedef struct {
    void *(USERPROC *active_window)(void);
    i32 (USERPROC *show_dialog)(void *, const void *, void *, DialogProc, uptr);
    i32 (USERPROC *end_dialog)(void *, i32);
    i32 (USERPROC *set_int)(void *, i32, u32, i32);
    u32 (USERPROC *get_text)(void *, i32, char *, i32);
    i32 (USERPROC *message_box)(void *, const char *, const char *, u32);
    i32 (USERPROC *check_button)(void *, i32, u32);
    u32 (USERPROC *button_checked)(void *, i32);
} UserApi;

typedef struct {
    uptr image;
    uptr line;
    enum EventType type;
    void *event;
    Curve curve;
    i32 x_easing, y_easing, steps;
    Sample samples[MAX_SEGMENTS];
    int count;
} Edit;

static UserApi api;
static int modifiers;
static int easing_pending;
static int lines_pending;
static int parenting_pending;
static int lines_open;
static int parenting_open;
static Edit *current_dialog;
static Parenting parenting;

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
    api.check_button = symbol(handle, "CheckDlgButton");
    api.button_checked = symbol(handle, "IsDlgButtonChecked");
    return api.active_window &&
           api.show_dialog && api.end_dialog && api.set_int && api.get_text && api.message_box;
}

static void explain(void *owner, const char *text) {
    api.message_box(owner, text, "PhiEditer - Event easing", 0x30);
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
        if (edit->type == MOVE)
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
        (edit->type == MOVE && !read_int(window, ID_Y, 1, 29, &edit->y_easing)) ||
        !read_int(window, ID_STEPS, 1, 1000, &edit->steps)) {
        explain(window, "Enter easing IDs from 1 to 29 and steps per beat from 1 to 1000.");
        return 1;
    }

    const Tempo *first = AT(edit->image, TEMPO_BEGIN, Tempo *);
    const Tempo *end = AT(edit->image, TEMPO_END, Tempo *);
    const char *error = sample_curve(edit->image, &edit->curve, edit->type,
                                       edit->x_easing, edit->y_easing, edit->steps,
                                       first, end, edit->samples, &edit->count);
    if (error) {
        explain(window, error);
        return 1;
    }
    api.end_dialog(window, 1);
    return 1;
}

static const char *find_movement(Edit *edit, i32 id) {
    Movement *first = AT(edit->line, MOVE_VECTOR, Movement *);
    Movement *last = AT(edit->line, MOVE_VECTOR + 4, Movement *);
    Movement *selected = first;
    while (selected != last && selected->id != id)
        ++selected;
    if (selected == last)
        return "The selected movement event could not be found.";
    edit->event = selected;
    Curve *curve = &edit->curve;
    *curve = (Curve){selected->start, selected->end, 0, selected->x, 0, selected->y};
    if (selected->easing >= 1 && selected->easing <= 29)
        edit->x_easing = selected->easing;

    double anchor = -1e100;
    const Position *end = AT(edit->line, POSITION_VECTOR + 4, Position *);
    for (const Position *pos = AT(edit->line, POSITION_VECTOR, Position *); pos != end; ++pos) {
        if (pos->time > curve->start && pos->time < curve->end)
            return "A position jump falls inside this movement. Split it at the jump first.";
        if (pos->time <= curve->start && pos->time >= anchor) {
            anchor = pos->time;
            curve->from_x = pos->x;
            curve->from_y = pos->y;
        }
    }
    const Movement *previous = 0;
    for (const Movement *move = first; move != last; ++move) {
        if (move == selected)
            continue;
        if (move->start < curve->end && move->end > curve->start)
            return "Another movement overlaps this one. Separate the two movements first.";
        if (move->end <= curve->start && (!previous || move->end >= previous->end))
            previous = move;
    }
    if (previous && previous->end > anchor) {
        anchor = previous->end;
        curve->from_x = previous->x;
        curve->from_y = previous->y;
    }
    return anchor == -1e100 ? "Add a starting position event at or before this movement." : 0;
}

static const char *find_alpha(Edit *edit, i32 id) {
    AlphaFade *first = AT(edit->line, ALPHA_FADE_VECTOR, AlphaFade *);
    AlphaFade *last = AT(edit->line, ALPHA_FADE_VECTOR + 4, AlphaFade *);
    AlphaFade *selected = first;
    while (selected != last && selected->id != id)
        ++selected;
    if (selected == last)
        return "The selected alpha fade could not be found.";
    edit->event = selected;
    double start = selected->start, end = selected->end;
    double anchor = -1e100;
    i32 value = 0;
    const AlphaFade *previous = 0;
    for (const AlphaFade *fade = first; fade != last; ++fade) {
        if (fade == selected)
            continue;
        if (fade->start < end && fade->end > start)
            return "Another alpha fade overlaps this one.";
        if (fade->end <= start && (!previous || fade->end >= previous->end))
            previous = fade;
    }
    const AlphaChange *jumps = AT(edit->line, ALPHA_JUMP_VECTOR, AlphaChange *);
    const AlphaChange *stop = AT(edit->line, ALPHA_JUMP_VECTOR + 4, AlphaChange *);
    for (const AlphaChange *jump = jumps; jump != stop; ++jump) {
        if (jump->time > start && jump->time < end)
            return "An instant alpha change falls inside this fade.";
        if (jump->time <= start && jump->time >= anchor) {
            anchor = jump->time;
            value = jump->value;
        }
    }
    // The native fade evaluator reads the instant-alpha vector when a
    // previous fade exists. Require a defined baseline before splitting.
    if (anchor == -1e100)
        return "Add an instant alpha marker at or before this fade to set its starting opacity.";
    if (previous && previous->end > anchor)
        value = previous->value;
    if (value < 0 || value > 255 || selected->value < 0 || selected->value > 255)
        return "Alpha easing requires starting and ending opacity between 0 and 255.";
    edit->curve = (Curve){start, end, value, selected->value, 0, 0};
    return 0;
}

static const char *find_speed(Edit *edit, i32 id) {
    const SpeedChange *first = AT(edit->line, SPEED_VECTOR, SpeedChange *);
    const SpeedChange *last = AT(edit->line, SPEED_VECTOR + 4, SpeedChange *);
    const SpeedChange *selected = 0;
    for (const SpeedChange *speed = first; speed != last; ++speed) {
        if (speed != first && !((speed - 1)->time <= speed->time))
            return "The speed events are out of order. Save and reopen the chart first.";
        if (speed->id == id)
            selected = speed;
    }
    if (!selected)
        return "The selected speed event could not be found.";
    if (selected == first)
        return "Select a speed marker with an earlier speed marker on this judge line.";
    const SpeedChange *previous = selected - 1;
    if (!(previous->time < selected->time) ||
        (selected + 1 != last && (selected + 1)->time <= selected->time) ||
        (previous != first && (previous - 1)->time == previous->time))
        return "The speed anchors need distinct beats. Check for duplicate speed markers.";
    edit->curve = (Curve){previous->time, selected->time, previous->value, selected->value, 0, 0};
    return 0;
}

static i32 opacity(double value) {
    if (value <= 0)
        return 0;
    if (value >= 255)
        return 255;
    return (i32)(value + 0.5);
}

static void apply_easing(Edit *edit) {
    uptr image = edit->image;
    void *line = (void *)edit->line;
    Sample *samples = edit->samples;
    // Keep the original event's ID, and use native methods for new markers.
    if (edit->type == MOVE) {
        Movement *move = edit->event;
        move->end = samples[0].seconds;
        move->x = samples[0].x;
        move->y = samples[0].y;
        move->easing = 1;
        for (int i = 1; i < edit->count; ++i)
            call_add_move(image + ADD_MOVE, line, samples[i-1].seconds, samples[i].seconds,
                          samples[i].x, samples[i].y, 1);
    } else if (edit->type == ALPHA) {
        AlphaFade *fade = edit->event;
        fade->end = samples[0].seconds;
        fade->value = opacity(samples[0].x);
        for (int i = 1; i < edit->count; ++i)
            call_add_alpha(image + ADD_ALPHA_FADE, line, samples[i-1].seconds,
                           samples[i].seconds, opacity(samples[i].x));
    } else {
        // Speed is piecewise constant. Existing markers supply both endpoints.
        for (int i = 0; i + 1 < edit->count; ++i)
            call_add_speed(image + ADD_SPEED, line, samples[i].seconds, samples[i].x);
    }
    AT(image, SELECTED_EVENT, i32) = -1;
    AT(image, EVENT_TYPE, i32) = -1;
}

static void linearize_selection(uptr image, void *owner) {
    i32 line = AT(image, SELECTED_LINE, i32);
    i32 id = AT(image, SELECTED_EVENT, i32);
    i32 type = AT(image, EVENT_TYPE, i32);
    if (line < 0 || line >= AT(image, LINE_COUNT, i32) || line >= LINE_CAPACITY || id < 0 || (type != MOVE && type != ALPHA && type != SPEED)) {
        explain(owner, "Select one movement, alpha fade, or speed event in the judge-line event editor.");
        return;
    }
    Edit edit;
    edit.image = image;
    edit.line = image + LINES + line * LINE_STRIDE;
    edit.type = type;
    edit.x_easing = 1;
    edit.y_easing = 1;
    edit.steps = 8;
    const char *error;
    const u8 *dialog;
    if (type == MOVE) {
        error = find_movement(&edit, id);
        dialog = move_dialog;
    } else if (type == ALPHA) {
        error = find_alpha(&edit, id);
        dialog = alpha_dialog;
    } else {
        error = find_speed(&edit, id);
        dialog = speed_dialog;
    }
    if (error) {
        explain(owner, error);
        return;
    }

    current_dialog = &edit;
    i32 result = api.show_dialog((void *)image, dialog, owner, easing_dialog, 0);
    current_dialog = 0;
    if (result == -1)
        explain(owner, "Windows could not open the easing dialog.");
    if (result == 1)
        apply_easing(&edit);
}

static void show_line_state(void *window, uptr image) {
    i32 selected = AT(image, SELECTED_LINE, i32);
    api.set_int(window, ID_LINE_COUNT, AT(image, LINE_COUNT, i32), 0);
    api.set_int(window, ID_X, selected < 0 ? 0 : selected, 0);
}

// 0 is blank, 1 is a valid beat, and -1 is malformed.
static int read_beat(void *window, int item, double *beat) {
    char field[24];
    u32 length = api.get_text(window, item, field, sizeof(field));
    if (!length)
        return 0;
    if (length >= sizeof(field) - 1)
        return -1;
    u32 i = field[0] == '-';
    int negative = i != 0;
    int whole = 0, fraction = 0, divisor = 1;
    int digits = 0, point = 0;
    for (; i < length; ++i) {
        if (field[i] == '.' && !point) {
            point = 1;
            continue;
        }
        int digit = field[i] - '0';
        if (digit < 0 || digit > 9)
            return -1;
        ++digits;
        if (point) {
            if (divisor == 1000)
                return -1;
            fraction = fraction * 10 + digit;
            divisor *= 10;
        } else {
            whole = whole * 10 + digit;
            if (whole > 1000000)
                return -1;
        }
    }
    if (!digits || (whole == 1000000 && fraction))
        return -1;
    double value = whole + (double)fraction / divisor;
    *beat = negative ? -value : value;
    return 1;
}

static i32 WINAPI parenting_dialog(void *window, u32 message, uptr arg, uptr data) {
    (void)data;
    uptr image = parenting.image;
    int child = AT(image, SELECTED_LINE, i32);
    if (message == WM_INITDIALOG) {
        api.set_int(window, ID_X, child == 0 ? 1 : 0, 0);
        api.set_int(window, ID_STEPS, 8, 0);
        api.check_button(window, ID_FOLLOW_MOVE, 1);
        api.check_button(window, ID_FOLLOW_ROTATION, 1);
        return 1;
    }
    if (message == WM_CLOSE || (message == WM_COMMAND && (u16)arg == ID_CANCEL)) {
        api.end_dialog(window, 0);
        return 1;
    }
    if (message != WM_COMMAND || (u16)arg != ID_OK)
        return 0;
    int parent, steps;
    if (!read_int(window, ID_X, 0, AT(image, LINE_COUNT, i32) - 1, &parent) ||
        !read_int(window, ID_STEPS, 1, 1000, &steps)) {
        explain(window, "Enter an active parent line ID and steps per beat from 1 to 1000.");
        return 1;
    }
    double beats[2];
    int start = read_beat(window, ID_START_BEAT, &beats[0]);
    int end = read_beat(window, ID_END_BEAT, &beats[1]);
    if (start < 0 || end < 0 || start != end) {
        explain(window, "Enter both beats with up to three decimal places, or leave both blank to use the selected event.");
        return 1;
    }
    int tracks = (api.button_checked(window, ID_FOLLOW_MOVE) ? FOLLOW_MOVE : 0) |
                 (api.button_checked(window, ID_FOLLOW_ROTATION) ? FOLLOW_ROTATION : 0) |
                 (api.button_checked(window, ID_FOLLOW_ALPHA) ? FOLLOW_ALPHA : 0) |
                 (api.button_checked(window, ID_FOLLOW_SPEED) ? FOLLOW_SPEED : 0);
    const char *error = prepare_parenting(&parenting, child, parent, AT(image, SELECTED_EVENT, i32),
                                          AT(image, EVENT_TYPE, i32), start ? beats : 0,
                                          api.button_checked(window, ID_RANGE_ONLY), tracks, steps);
    if (error)
        explain(window, error);
    else
        api.end_dialog(window, 1);
    return 1;
}

static void parent_selection(uptr image, void *owner) {
    int child = AT(image, SELECTED_LINE, i32);
    if (child < 0 || child >= AT(image, LINE_COUNT, i32) || child >= LINE_CAPACITY) {
        explain(owner, "Select a child judge line first.");
        return;
    }
    if (!api.check_button || !api.button_checked) {
        explain(owner, "Windows could not load the line parenting controls.");
        return;
    }
    parenting.image = image;
    parenting_open = 1;
    i32 result = api.show_dialog((void *)image, parent_dialog, owner, parenting_dialog, 0);
    parenting_open = 0;
    if (result == -1)
        explain(owner, "Windows could not open the line parenting dialog.");
    if (result == 1) {
        apply_parenting(&parenting);
        AT(image, SELECTED_EVENT, i32) = -1;
        AT(image, EVENT_TYPE, i32) = -1;
    }
}

static i32 WINAPI manage_lines(void *window, u32 message, uptr arg, uptr image) {
    // Win32 supplies the image parameter only on initialization.
    static uptr chart_image;
    if (message == WM_INITDIALOG) {
        chart_image = image;
        show_line_state(window, chart_image);
        return 1;
    }
    if (message == WM_CLOSE || (message == WM_COMMAND && (u16)arg == ID_CANCEL)) {
        api.end_dialog(window, 0);
        return 1;
    }
    if (message != WM_COMMAND)
        return 0;

    const i32 count = AT(chart_image, LINE_COUNT, i32);
    switch ((u16)arg) {
    case ID_OK: {
        i32 line;
        if (!read_int(window, ID_X, 0, count - 1, &line)) {
            explain(window, "Enter a line ID from 0 through the active line count minus one.");
            return 1;
        }
        select_line(chart_image, line);
        api.end_dialog(window, 0);
        return 1;
    }
    case ID_ADD_LINE:
        if (count >= LINE_CAPACITY)
            explain(window, "This build supports up to 50 judge lines.");
        else {
            if (add_line(chart_image))
                api.end_dialog(window, 0);
            else
                explain(window, "PhiEditer could not create the judge-line preview controls.");
        }
        return 1;
    case ID_REMOVE_LINE: {
        const char *error = remove_line_error(chart_image);
        if (error)
            explain(window, error);
        else if (api.message_box(window,
                    "Remove the highest-numbered line? Only its default events will be dropped on save.",
                    "PhiEditer - Remove last line", 0x134) == 6) {
            remove_line(chart_image);
            api.end_dialog(window, 0);
        }
        return 1;
    }
    default:
        return 0;
    }
}

// Called directly by the chart's Cocos2d keyboard listeners. Queue the
// command for the next frame so the modal dialog never runs inside dispatch.
void editor_key(i32 key, i32 pressed) {
    if (key >= KEY_SHIFT_LEFT && key <= KEY_CTRL_RIGHT) {
        int bit = 1 << (key - KEY_SHIFT_LEFT);
        modifiers = pressed ? modifiers | bit : modifiers & ~bit;
    }
    if (lines_open || parenting_open || current_dialog)
        return;
    if (pressed && key == KEY_F7)
        parenting_pending = 1;
    if (pressed && key == KEY_F9)
        lines_pending = 1;
    if (pressed && (key == KEY_F8 ||
        ((key == KEY_UPPER_L || key == KEY_LOWER_L) && (modifiers & 3) && (modifiers & 12)))) {
        easing_pending = 1;
    }
}

void editor_tick(uptr image) {
    if (current_dialog || lines_open || parenting_open)
        return;
    if (!easing_pending && !lines_pending && !parenting_pending && line_load_error != 2)
        return;
    static int api_ready;
    if (!api_ready && !(api_ready = resolve_user_api(image)))
        return;

    void *owner = api.active_window();
    if (line_load_error == 2) {
        line_load_error = 1;
        explain(owner, "Some PEC records could not be loaded. Supported line IDs are 0-49. Saving this chart is disabled to protect the original file.");
    }
    if (lines_pending) {
        lines_pending = 0;
        easing_pending = 0;
        parenting_pending = 0;
        if (line_load_error) {
            explain(owner, "Reopen a chart with valid line IDs before changing its judge lines.");
            return;
        }
        lines_open = 1;
        i32 result = api.show_dialog((void *)image, lines_dialog, owner, manage_lines, image);
        lines_open = 0;
        if (result == -1)
            explain(owner, "Windows could not open the judge line dialog.");
        return;
    }
    if (!easing_pending && !parenting_pending)
        return;
    int parent = parenting_pending;
    parenting_pending = 0;
    easing_pending = 0;
    if (!AT(image, EDIT_MODE, u8) || !AT(image, EVENT_PANEL, u8)) {
        explain(owner, "Open judge-line event editing and select an event first.");
        return;
    }
    if (parent && line_load_error)
        explain(owner, "Reopen a valid chart before applying line parenting.");
    else if (parent)
        parent_selection(image, owner);
    else
        linearize_selection(image, owner);
}

_Static_assert(sizeof(Movement) == 0x28, "Native movement size");
_Static_assert(sizeof(Position) == 0x20, "Native position size");
_Static_assert(sizeof(Tempo) == 0x18, "Native BPM entry size");

_Static_assert(sizeof(AlphaFade) == 0x18 && sizeof(AlphaChange) == 0x10, "Native alpha event sizes");
_Static_assert(sizeof(SpeedChange) == 0x18, "Native speed event size");
