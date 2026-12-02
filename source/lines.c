#include "editor.h"

#define AT(image, offset, type) (*(type *)((image) + (offset)))
#define THISCALL __attribute__((thiscall))

// Extra lines use the stock vectors and tag numbering. Their scene nodes
// are allocated only when needed, after the original 30-line startup.
typedef void (THISCALL *Visibility)(void *, int);
typedef void (*ClearSelection)(void);
extern void call_add_position(uptr fn, void *line, double time, double x, double y);
extern void call_add_instant_alpha(uptr fn, void *line, double time, i32 alpha);

int line_load_error;


static uptr line_address(uptr image, i32 line) {
    return image + LINES + line * LINE_STRIDE;
}

static void set_line_visible(uptr image, i32 id, int visible) {
    uptr line = line_address(image, id);
    void *sprite = AT(line, 0, void *);
    void *checkbox = AT(line, 4, void *);
    if (sprite)
        AT(image, 0x56478, Visibility)(sprite, visible);
    if (checkbox)
        AT(image, 0x561b4, Visibility)(checkbox, visible);
}

typedef struct { char text[16]; u32 size, capacity; } NativeString;
typedef struct { float x, y; } Anchor;
typedef void (THISCALL *SetColor)(void *, const u8 *);
typedef void *(*CreateSprite)(const NativeString *);
typedef void *(*CreateCheckbox)(const NativeString *, const NativeString *,
                                const NativeString *, const NativeString *,
                                const NativeString *, int);
typedef void *(THISCALL *GetParent)(void *);
typedef void (THISCALL *SetAnchor)(void *, const Anchor *);
typedef void (THISCALL *SetScale)(void *, float);
typedef void (THISCALL *SetTag)(void *, int);
typedef void (THISCALL *AddChild)(void *, void *, int);
typedef void (THISCALL *InitLine)(void *, int);

static int prepare_line_nodes(uptr image, int id) {
    const uptr line = line_address(image, id);
    if (AT(line, 0, void *) && AT(line, 4, void *))
        return 1;
    void *first = AT(image, LINES, void *);
    if (!first)
        return 0;
    void *scene = AT(image, 0x5632c, GetParent)(first);
    if (!scene)
        return 0;

    static const NativeString line_texture = {"line.png", 8, 15};
    static const NativeString checkbox_texture = {"line2.png", 9, 15};
    static const Anchor center = {0.5f, 0.5f};
    void *sprite = AT(image, 0x56520, CreateSprite)(&line_texture);
    void *checkbox = AT(image, 0x563a4, CreateCheckbox)(
        &checkbox_texture, &checkbox_texture, &checkbox_texture,
        &checkbox_texture, &checkbox_texture, 0);
    if (!sprite || !checkbox)
        return 0;

    AT(image, 0x56484, SetAnchor)(sprite, &center);
    AT(image, 0x564c8, SetScale)(sprite, (float)(AT(image, 0x75540, double) *
                                               AT(image, 0x5e328, double)));
    const u8 color[] = {AT(image, 0x793dc, u8), AT(image, 0x793e4, u8),
                        AT(image, 0x793e8, u8)};
    AT(image, 0x56654, SetColor)(sprite, color);
    AT(image, 0x561c8, SetAnchor)(checkbox, &center);
    AT(image, 0x5622c, SetScale)(checkbox, 2.0f);
    AT(image, 0x56130, SetTag)(checkbox, id + 100);
    AT(image, 0x56174, AddChild)(scene, sprite, -2);
    AT(image, 0x56174, AddChild)(scene, checkbox, -1);
    AT(line, 0, void *) = sprite;
    AT(line, 4, void *) = checkbox;
    ((InitLine)(image + 0x54e0))((void *)line, id);
    return 1;
}

void prepare_loaded_lines(uptr image) {
    // New scene. Previous node pointers belonged to the scene being replaced.
    int count = AT(image, LINE_COUNT, i32);
    for (int id = FIRST_EXTRA_LINE; id < LINE_CAPACITY; ++id) {
        uptr line = line_address(image, id);
        AT(line, 0, void *) = 0;
        AT(line, 4, void *) = 0;
    }
    for (int id = FIRST_EXTRA_LINE; id < count; ++id) {
        if (!prepare_line_nodes(image, id)) {
            AT(image, LINE_COUNT, i32) = id;
            line_load_error = 2;
            return;
        }
    }
    if (line_load_error)
        line_load_error = 2;
}

void select_line(uptr image, i32 id) {
    i32 *selected = (i32 *)(image + SELECTED_LINE);
    if (*selected < -1 || *selected >= AT(image, LINE_COUNT, i32))
        *selected = -1;
    // Recycle the previous line's event markers before switching its index.
    ((ClearSelection)(image + 0x6b00))();
    ((ClearSelection)(image + 0x8f80))();
    AT(image, 0x763a8, i32) = -1;
    *selected = id;
}

static int has_notes(uptr image, i32 id) {
    static const struct { u32 vector, stride, line; } tracks[] = {
        {0x7aa50, 0x40, 0x08}, {0x7aa44, 0x48, 0x10},
        {0x7aa68, 0x40, 0x08}, {0x7aa5c, 0x40, 0x08}
    };
    for (u32 i = 0; i < sizeof(tracks) / sizeof(tracks[0]); ++i) {
        const u8 *end = AT(image, tracks[i].vector + 4, const u8 *);
        for (const u8 *note = AT(image, tracks[i].vector, const u8 *);
             note != end; note += tracks[i].stride) {
            if (AT(note, tracks[i].line, i32) == id)
                return 1;
        }
    }
    return 0;
}

static int defaults_only(uptr line) {
    static const u32 ranges[] = {0x60, 0x6c, 0x78};
    for (u32 i = 0; i < sizeof(ranges) / sizeof(ranges[0]); ++i) {
        if (AT(line, ranges[i], uptr) != AT(line, ranges[i] + 4, uptr))
            return 0;
    }
    const SpeedChange *speed = AT(line, 0x30, const SpeedChange *);
    const SpeedChange *rotation = AT(line, 0x48, const SpeedChange *);
    const Position *position = AT(line, 0x3c, const Position *);
    const AlphaChange *alpha = AT(line, 0x54, const AlphaChange *);
    return (!speed || AT(line, 0x34, const SpeedChange *) == speed ||
            (AT(line, 0x34, const SpeedChange *) == speed + 1 && speed->time == 0 && speed->value == 10)) &&
           (!rotation || AT(line, 0x4c, const SpeedChange *) == rotation ||
            (AT(line, 0x4c, const SpeedChange *) == rotation + 1 && rotation->time == 0 && rotation->value == 0)) &&
           (!position || AT(line, 0x40, const Position *) == position ||
            (AT(line, 0x40, const Position *) == position + 1 && position->time == 0 &&
             position->x == 0 && position->y == 0)) &&
           (!alpha || AT(line, 0x58, const AlphaChange *) == alpha ||
            (AT(line, 0x58, const AlphaChange *) == alpha + 1 && alpha->time == 0 && alpha->value == 0));
}

const char *remove_line_error(uptr image) {
    const int count = AT(image, LINE_COUNT, i32);
    if (count <= FIRST_EXTRA_LINE)
        return "The original 30 lines are kept. Only added lines can be removed.";
    if (count > LINE_CAPACITY)
        return "The active line count is invalid.";
    if (has_notes(image, count - 1))
        return "The last line contains notes. Move or delete them before removing the line.";
    if (!defaults_only(line_address(image, count - 1)))
        return "The last line contains edited events. Clear its custom events before removing it.";
    if (AT(image, 0x7aa40, u32) || AT(image, 0x7aa0c, u32))
        return "Undo or Redo could restore chart content. Save and reopen the chart before removing the last line.";
    return 0;
}

int add_line(uptr image) {
    int count = AT(image, LINE_COUNT, i32);
    if (!prepare_line_nodes(image, count))
        return 0;
    void *line = (void *)line_address(image, count);
    // Seed the same four defaults the editor uses for an empty line. They
    // keep the line invisible until edited and retain its ID on PEC reload.
    if (AT(line, 0x30, uptr) == AT(line, 0x34, uptr))
        call_add_speed(image + 0x5d60, line, 0, 10);
    if (AT(line, 0x3c, uptr) == AT(line, 0x40, uptr))
        call_add_position(image + 0x5e10, line, 0, 0, 0);
    if (AT(line, 0x48, uptr) == AT(line, 0x4c, uptr))
        call_add_speed(image + 0x5ec0, line, 0, 0);
    if (AT(line, 0x54, uptr) == AT(line, 0x58, uptr))
        call_add_instant_alpha(image + 0x5f70, line, 0, 0);

    AT(image, LINE_COUNT, i32) = count + 1;
    set_line_visible(image, count, 1);
    select_line(image, count);
    return 1;
}

void remove_line(uptr image) {
    int last = AT(image, LINE_COUNT, i32) - 1;
    if (AT(image, SELECTED_LINE, i32) == last)
        select_line(image, last - 1);
    set_line_visible(image, last, 0);
    AT(image, LINE_COUNT, i32) = last;
}
