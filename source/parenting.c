#include "editor.h"

#define AT(base, offset, type) (*(type *)((base) + (offset)))

enum {
    POSITION = 0x3c, DIRECTION = 0x48, MOVEMENT = 0x60, ROTATION = 0x6c,
    TEMPO_BEGIN = 0x7a924, TEMPO_END = 0x7a928, REAL_TIME = 0x49c0, EASING = 0x4c30,
    ADD_MOVE = 0x6020, ADD_ROTATE = 0x60e0, ADD_ALPHA = 0x5f70, ADD_FADE = 0x61a0,
    ADD_SPEED = 0x5d60, SPEEDS = 0x30, ALPHAS = 0x54, FADES = 0x78,
};

typedef struct { double x, y; } Point;

typedef struct {
    const u8 *jumps, *jump_end, *ranges, *range_end;
    int jump_size, range_size, axes;
    const u8 *range_marker;
} Track;

extern void call_add_rotate(uptr fn, void *line, double start, double end,
                            double angle, i32 easing);
extern void call_add_instant_alpha(uptr fn, void *line, double time, i32 alpha);

static Track track(uptr line, int rotation) {
    int jumps = rotation ? DIRECTION : POSITION;
    int ranges = rotation ? ROTATION : MOVEMENT;
    return (Track){
        AT(line, jumps, const u8 *), AT(line, jumps + 4, const u8 *),
        AT(line, ranges, const u8 *), AT(line, ranges + 4, const u8 *),
        rotation ? 0x18 : sizeof(Position), rotation ? sizeof(Rotation) : sizeof(Movement),
        rotation ? 1 : 2, 0
    };
}

static Point point_at(const Track *track, const u8 *event, int offset) {
    return (Point){AT(event, offset, double),
                   track->axes == 2 ? AT(event, offset + 8, double) : 0};
}

// PEC ranges approach an absolute target from the latest instant event or
// completed range. At a shared timestamp an instant event takes precedence.
static Point evaluate(uptr image, const Track *track, double time) {
    Point value = {0, 0};
    double anchor = -1e100;
    const u8 *active = 0;
    for (const u8 *event = track->ranges; event != track->range_end; event += track->range_size) {
        if (event == track->range_marker)
            continue;
        double start = AT(event, 0, double), end = AT(event, 8, double);
        if (end <= time && end >= anchor) {
            anchor = end;
            value = point_at(track, event, 16);
        }
        if (start <= time && time < end)
            active = event;
    }
    for (const u8 *event = track->jumps; event != track->jump_end; event += track->jump_size) {
        double beat = AT(event, 0, double);
        if (beat <= time && beat >= anchor) {
            anchor = beat;
            value = point_at(track, event, 8);
        }
    }
    if (active) {
        double start = AT(active, 0, double), end = AT(active, 8, double);
        i32 easing = AT(active, track->range_size - 8, i32);
        double progress = call_scalar(image + EASING, (time - start) / (end - start), easing);
        Point target = point_at(track, active, 16);
        value.x += (target.x - value.x) * progress;
        value.y += (target.y - value.y) * progress;
    }
    return value;
}

static const char *validate_track(const Parenting *edit, const Track *track, int child,
                                  const u8 **first, int *count) {
    *first = 0;
    *count = 0;
    for (const u8 *event = track->jumps; event != track->jump_end; event += track->jump_size) {
        double time = AT(event, 0, double);
        if (time > edit->start && time <= edit->end)
            return "An instant position or direction change falls in the span. Split at the jump first.";
    }
    double previous_end = -1e100;
    for (const u8 *event = track->ranges; event != track->range_end; event += track->range_size) {
        double start = AT(event, 0, double), end = AT(event, 8, double);
        if (start >= edit->end || end <= edit->start)
            continue;
        if (child && (start < edit->start || end > edit->end))
            return "A child event crosses the start or end beat. Expand the range or split the event first.";
        if (!*first)
            *first = event;
        else if (child && event != *first + *count * track->range_size)
            return "Child events in the span must be consecutive on their track.";
        ++*count;
        if (event == track->range_marker)
            continue;
        if (!(start >= previous_end && start < end))
            return "There are overlapping or invalid events in the follow span.";
        previous_end = end;
    }
    return 0;
}

static const char *add_boundary(Parenting *edit, double time) {
    if (!(time > edit->start && time < edit->end))
        return 0;
    int at = 0;
    while (at < edit->count && edit->samples[at].seconds < time - 1e-8)
        ++at;
    if (at < edit->count && edit->samples[at].seconds <= time + 1e-8)
        return 0;
    if (edit->count >= MAX_SEGMENTS)
        return "Event boundaries would push this edit above 128 segments.";
    for (int i = edit->count; i > at; --i)
        edit->samples[i].seconds = edit->samples[i - 1].seconds;
    edit->samples[at].seconds = time;
    ++edit->count;
    return 0;
}

static const char *include_boundaries(Parenting *edit, const Track *track) {
    for (const u8 *event = track->ranges; event != track->range_end; event += track->range_size) {
        const char *error = add_boundary(edit, AT(event, 0, double));
        if (!error)
            error = add_boundary(edit, AT(event, 8, double));
        if (error)
            return error;
    }
    return 0;
}

static Point rotate_clockwise(Point point, double degrees) {
    double sine, cosine;
    double radians = degrees * 0.017453292519943295;
    __asm__("fsincos" : "=t"(cosine), "=u"(sine) : "0"(radians));
    return (Point){cosine * point.x + sine * point.y,
                   cosine * point.y - sine * point.x};
}

static const char *plan_speed(Parenting *edit) {
    SpeedChange *child = AT(edit->child, SPEEDS, SpeedChange *);
    const SpeedChange *child_end = AT(edit->child, SPEEDS + 4, SpeedChange *);
    double restore = 10; // JudgeLine::init default.
    double last = -1e100;
    int keep_end = 0;
    edit->speed_start = 0;
    for (; child != child_end; ++child) {
        double time = child->time;
        if (time > edit->start && time < edit->end)
            return "Remove child speed changes inside the span before following speed.";
        if (time == edit->start)
            edit->speed_start = child;
        if (time == edit->end)
            keep_end = 1;
        if (time <= edit->end && time >= last) {
            last = time;
            restore = child->value;
        }
    }

    const SpeedChange *event = AT(edit->parent, SPEEDS, SpeedChange *);
    const SpeedChange *end = AT(edit->parent, SPEEDS + 4, SpeedChange *);
    edit->speed[0] = (SpeedChange){edit->start, 10, 0, 0};
    edit->speed_count = 1;
    last = -1e100;
    for (; event != end; ++event) {
        if (event->time <= last)
            return "Parent speed changes must be sorted with distinct beats.";
        last = event->time;
        if (event->time <= edit->start)
            edit->speed[0].value = event->value;
        else if (event->time < edit->end) {
            if (edit->speed_count == MAX_SEGMENTS - 1)
                return "There are too many speed changes in this span.";
            edit->speed[edit->speed_count++] = *event;
        }
    }
    if (!keep_end)
        edit->speed[edit->speed_count++] = (SpeedChange){edit->end, restore, 0, 0};
    for (int i = 0; i < edit->speed_count; ++i)
        if (!__builtin_isfinite(edit->speed[i].value))
            return "A speed event contains an invalid value.";
    return 0;
}

static int alpha_at(uptr line, double time) {
    const AlphaChange *jump = AT(line, ALPHAS, AlphaChange *);
    const AlphaChange *jump_end = AT(line, ALPHAS + 4, AlphaChange *);
    const AlphaFade *fade = AT(line, FADES, AlphaFade *);
    const AlphaFade *fade_end = AT(line, FADES + 4, AlphaFade *);
    double anchor = -1e100;
    int value = 0;
    const AlphaFade *active = 0;
    for (; fade != fade_end; ++fade) {
        if (fade->end <= time && fade->end >= anchor) {
            value = fade->value;
            anchor = fade->end;
        }
        if (fade->start <= time && time < fade->end)
            active = fade;
    }
    for (; jump != jump_end; ++jump) {
        if (jump->time <= time && jump->time >= anchor) {
            value = jump->value;
            anchor = jump->time;
        }
    }
    double opacity = value;
    if (active)
        opacity += ((double)active->value - value) *
                   (time - active->start) / (active->end - active->start);
    if (opacity < 0) return 0;
    if (opacity > 255) return 255;
    return (int)opacity;
}

static const char *plan_alpha(Parenting *edit) {
    AlphaChange *jump = AT(edit->child, ALPHAS, AlphaChange *);
    const AlphaChange *jump_end = AT(edit->child, ALPHAS + 4, AlphaChange *);
    const AlphaFade *fade = AT(edit->child, FADES, AlphaFade *);
    const AlphaFade *fade_end = AT(edit->child, FADES + 4, AlphaFade *);
    edit->alpha_start = 0;
    int keep_end = 0;
    for (; fade != fade_end; ++fade)
        if (fade->start < edit->end && fade->end > edit->start)
            return "Move or remove overlapping child fades before following alpha.";
    for (; jump != jump_end; ++jump) {
        if (jump->time > edit->start && jump->time < edit->end)
            return "Remove child opacity jumps inside the span before following alpha.";
        if (jump->time == edit->start)
            edit->alpha_start = jump;
        if (jump->time == edit->end)
            keep_end = 1;
    }

    const AlphaChange *parent_jumps = AT(edit->parent, ALPHAS, AlphaChange *);
    jump_end = AT(edit->parent, ALPHAS + 4, AlphaChange *);
    fade = AT(edit->parent, FADES, AlphaFade *);
    fade_end = AT(edit->parent, FADES + 4, AlphaFade *);
    edit->alpha[0] = (AlphaChange){edit->start, alpha_at(edit->parent, edit->start), 0};
    edit->alpha_count = 1;
    edit->fade_count = 0;
    for (const AlphaChange *event = parent_jumps; event != jump_end; ++event) {
        if (event->time <= edit->start || event->time >= edit->end)
            continue;
        if (event->value < 0 || event->value > 255)
            return "Parent opacity jumps must use values from 0 to 255.";
        if (edit->alpha_count == MAX_SEGMENTS - 1)
            return "There are too many opacity jumps in this span.";
        edit->alpha[edit->alpha_count++] = *event;
    }
    double last = -1e100;
    for (; fade != fade_end; ++fade) {
        if (fade->start >= edit->end || fade->end <= edit->start)
            continue;
        if (!(fade->start >= last && fade->end > fade->start))
            return "The parent has overlapping or invalid fades.";
        for (const AlphaChange *event = parent_jumps; event != jump_end; ++event)
            if (event->time > fade->start && event->time < fade->end)
                return "Split the parent fade at any opacity jumps before following it.";
        last = fade->end;
        if (edit->fade_count == MAX_SEGMENTS)
            return "There are too many fades in this span.";
        double start = fade->start > edit->start ? fade->start : edit->start;
        double end = fade->end < edit->end ? fade->end : edit->end;
        int value = end == fade->end ? fade->value : alpha_at(edit->parent, end);
        if (value < 0 || value > 255)
            return "Parent fade targets must use values from 0 to 255.";
        edit->fades[edit->fade_count++] = (AlphaFade){start, end, value, 0};
    }
    if (!keep_end)
        edit->alpha[edit->alpha_count++] =
            (AlphaChange){edit->end, alpha_at(edit->child, edit->end), 0};
    return 0;
}

const char *prepare_parenting(Parenting *edit, int child_id, int parent_id,
                              int event_id, int event_type, const double *beats,
                              int range_only, int tracks, int steps) {
    uptr image = edit->image;
    int count = AT(image, LINE_COUNT, i32);
    if (child_id < 0 || child_id >= count || child_id >= LINE_CAPACITY ||
        parent_id < 0 || parent_id >= count || parent_id >= LINE_CAPACITY || parent_id == child_id)
        return "Choose a different active line as the parent.";
    if (tracks < 1 || tracks > (FOLLOW_MOVE | FOLLOW_ROTATION | FOLLOW_ALPHA | FOLLOW_SPEED))
        return "Choose at least one track to follow.";

    edit->child = image + LINES + child_id * LINE_STRIDE;
    edit->parent = image + LINES + parent_id * LINE_STRIDE;
    edit->tracks = tracks;
    Track child_move = track(edit->child, 0), child_rotation = track(edit->child, 1);
    Track parent_move = track(edit->parent, 0), parent_rotation = track(edit->parent, 1);
    const Tempo *tempo = AT(image, TEMPO_BEGIN, Tempo *);
    const Tempo *tempo_end = AT(image, TEMPO_END, Tempo *);
    if (beats) {
        if (range_only)
            return "Use either typed beats or the selected event as a range marker.";
        const char *error = validate_tempo(tempo, tempo_end);
        if (error)
            return error;
        edit->start = call_scalar(image + REAL_TIME, beats[0], 0);
        edit->end = call_scalar(image + REAL_TIME, beats[1], 0);
    } else {
        if (event_id < 0 || (event_type != MOVE && event_type != ROTATE))
            return "Enter start and end beats or select a ranged child move or rotation event.";
        Track *selection = event_type == MOVE ? &child_move : &child_rotation;
        const u8 *selected = selection->ranges;
        while (selected != selection->range_end &&
               AT(selected, selection->range_size - 4, i32) != event_id)
            selected += selection->range_size;
        if (selected == selection->range_end)
            return "The selected child event could not be found.";
        edit->start = AT(selected, 0, double);
        edit->end = AT(selected, 8, double);
        if (range_only) {
            int writes_track = event_type == MOVE ? tracks & (FOLLOW_MOVE | FOLLOW_ROTATION)
                                                 : tracks & FOLLOW_ROTATION;
            if (!writes_track)
                return "Enable following on the range marker's track so the bake can replace it.";
            selection->range_marker = selected;
        }
    }
    if (!(edit->end > edit->start) || !__builtin_isfinite(edit->start) ||
        !__builtin_isfinite(edit->end))
        return "The end beat must be after the start beat.";
    edit->alpha_count = edit->fade_count = edit->speed_count = 0;
    const char *error = (tracks & FOLLOW_ALPHA) ? plan_alpha(edit) : 0;
    if (!error && (tracks & FOLLOW_SPEED))
        error = plan_speed(edit);
    if (error)
        return error;
    edit->count = 0;
    if (!(tracks & (FOLLOW_MOVE | FOLLOW_ROTATION)))
        return 0;

    const u8 *matched;
    error = validate_track(edit, &child_move, 1, &matched, &edit->move_count);
    edit->move = (Movement *)matched;
    if (error)
        return error;
    edit->rotation = 0;
    if (tracks & FOLLOW_ROTATION) {
        error = validate_track(edit, &child_rotation, 1, &matched, &edit->rotation_count);
        edit->rotation = (Rotation *)matched;
        int parent_count;
        if (!error)
            error = validate_track(edit, &parent_rotation, 0, &matched, &parent_count);
        if (error)
            return error;
    }
    if (tracks & FOLLOW_MOVE) {
        int parent_count;
        error = validate_track(edit, &parent_move, 0, &matched, &parent_count);
        if (error)
            return error;
    }

    // Share the easing tool's millibeat grid and tempo-map validation.
    const Curve span = {edit->start, edit->end, 0, 0, 0, 0};
    error = sample_curve(image, &span, ROTATE, 1, 1, steps,
                         tempo, tempo_end, edit->samples, &edit->count);
    if (!error)
        error = include_boundaries(edit, &child_move);
    if (!error && (tracks & FOLLOW_ROTATION))
        error = include_boundaries(edit, &child_rotation);
    if (!error && (tracks & FOLLOW_MOVE))
        error = include_boundaries(edit, &parent_move);
    if (!error && (tracks & FOLLOW_ROTATION))
        error = include_boundaries(edit, &parent_rotation);
    if (error)
        return error;
    if (edit->count < edit->move_count ||
        ((tracks & FOLLOW_ROTATION) && edit->count < edit->rotation_count))
        return "Use more steps per beat to replace all child events and the range marker.";

    Point origin = evaluate(image, &parent_move, edit->start);
    double initial_angle = (tracks & FOLLOW_ROTATION)
                         ? evaluate(image, &parent_rotation, edit->start).x : 0;
    double previous = edit->start;
    for (int i = 0; i < edit->count; ++i) {
        Sample *sample = &edit->samples[i];
        double time = sample->seconds;
        if (!(time - previous > 0.01))
            return "Two boundaries are 10 ms apart or closer. Use fewer steps per beat.";
        previous = time;
        Point center = (tracks & FOLLOW_MOVE) ? evaluate(image, &parent_move, time) : origin;
        Point child = evaluate(image, &child_move, time);
        double turn = (tracks & FOLLOW_ROTATION)
                    ? evaluate(image, &parent_rotation, time).x - initial_angle : 0;
        if (!(turn >= -1e8 && turn <= 1e8))
            return "The parent rotation is too large or invalid.";
        Point offset = rotate_clockwise((Point){child.x - origin.x, child.y - origin.y}, turn);
        sample->x = center.x + offset.x;
        sample->y = center.y + offset.y;
        edit->angles[i] = (tracks & FOLLOW_ROTATION)
                        ? evaluate(image, &child_rotation, time).x + turn : 0;
        if (!__builtin_isfinite(sample->x) || !__builtin_isfinite(sample->y) ||
            !__builtin_isfinite(edit->angles[i]))
            return "A track contains invalid coordinates or rotation.";
    }
    return 0;
}

void apply_parenting(const Parenting *edit) {
    double start = edit->start;
    for (int i = 0; i < edit->count; ++i) {
        const Sample *sample = &edit->samples[i];
        if (i < edit->move_count) {
            Movement *move = &edit->move[i];
            *move = (Movement){start, sample->seconds, sample->x, sample->y, 1, move->id};
        } else {
            call_add_move(edit->image + ADD_MOVE, (void *)edit->child,
                          start, sample->seconds, sample->x, sample->y, 1);
        }
        if (edit->tracks & FOLLOW_ROTATION) {
            if (i < edit->rotation_count) {
                Rotation *rotation = &edit->rotation[i];
                *rotation = (Rotation){start, sample->seconds, edit->angles[i], 1, rotation->id};
            } else {
                call_add_rotate(edit->image + ADD_ROTATE, (void *)edit->child,
                                start, sample->seconds, edit->angles[i], 1);
            }
        }
        start = sample->seconds;
    }
    void *line = (void *)edit->child;
    for (int i = 0; i < edit->alpha_count; ++i) {
        const AlphaChange *event = &edit->alpha[i];
        if (i == 0 && edit->alpha_start)
            edit->alpha_start->value = event->value;
        else
            call_add_instant_alpha(edit->image + ADD_ALPHA, line, event->time, event->value);
    }
    for (int i = 0; i < edit->fade_count; ++i) {
        const AlphaFade *event = &edit->fades[i];
        call_add_alpha(edit->image + ADD_FADE, line, event->start, event->end, event->value);
    }
    for (int i = 0; i < edit->speed_count; ++i) {
        const SpeedChange *event = &edit->speed[i];
        if (i == 0 && edit->speed_start)
            edit->speed_start->value = event->value;
        else
            call_add_speed(edit->image + ADD_SPEED, line, event->time, event->value);
    }
}

_Static_assert(sizeof(Rotation) == 0x20, "Native rotation size");
