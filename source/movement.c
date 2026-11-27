#include "editor.h"

enum { REAL_TIME = 0x49c0, REAL_BEAT = 0x4a50, EASING = 0x4c30 };

static double to_beat(uptr image, double seconds) {
    // Existing events are saved with three decimal places in PEC.
    double beat = call_scalar(image + REAL_BEAT, seconds, 0);
    if (!(beat >= -1000000 && beat <= 1000000))
        return 2e6;
    int milli = (int)(beat * 1000 + (beat < 0 ? -0.5 : 0.5));
    return milli / 1000.0;
}

const char *sample_movement(uptr image, const Movement *move, double x0, double y0,
                            int x_easing, int y_easing, int steps_per_beat,
                            const Tempo *first, const Tempo *end,
                            Sample *out, int *count) {
    if (!first || !end || end <= first || (end - first > 1 && first->beat != 0))
        return "The chart needs a tempo map starting at beat zero.";
    for (const Tempo *tempo = first; tempo != end; ++tempo) {
        if (!(tempo->seconds_per_beat > 0) || !__builtin_isfinite(tempo->seconds_per_beat) ||
            !__builtin_isfinite(tempo->beat) ||
            (tempo != first && tempo->beat < (tempo - 1)->beat))
            return "The chart needs a valid, sorted tempo map.";
    }

    double start_beat = to_beat(image, move->start);
    double end_beat = to_beat(image, move->end);
    double beat_span = end_beat - start_beat;
    if (!(start_beat < 2e6 && end_beat < 2e6 && beat_span > 0))
        return "This movement needs a positive duration at PEC precision.";

    double divisions = beat_span * steps_per_beat;
    if (divisions > MAX_SEGMENTS)
        return "This edit would exceed 128 segments. Use fewer steps per beat.";
    int segments = (int)divisions;
    if (segments + 0.00000001 < divisions)
        ++segments;
    if (segments < 2)
        return "Use more steps per beat to produce at least two segments.";

    int written = 0;
    double previous_time = move->start;
    const Tempo *change = first + 1;
    while (change < end && change->beat <= start_beat)
        ++change;

    // Keep original endpoints exactly. Align intermediate times to PEC's
    // millibeat precision and include tempo changes in the interpolation grid.
    for (int i = 1; i <= segments; ) {
        double beat = (i == segments) ? end_beat : start_beat + beat_span * i / segments;
        int milli = (int)(beat * 1000 + (beat < 0 ? -0.5 : 0.5));
        beat = milli / 1000.0;
        int last = i == segments;
        if (change < end && change->beat < beat - 0.0005) {
            milli = (int)(change->beat * 1000 + (change->beat < 0 ? -0.5 : 0.5));
            beat = milli / 1000.0;
            ++change;
            last = 0;
        } else {
            ++i;
        }
        while (change < end && change->beat <= beat + 0.0005)
            ++change;
        if (written == MAX_SEGMENTS)
            return "Tempo changes would push this edit above 128 segments.";

        double time = last ? move->end : call_scalar(image + REAL_TIME, beat, 0);
        // The native motion comparator uses a 0.01-second near-equality window.
        if (!(time - previous_time > 0.01))
            return "Two boundaries are 10 ms apart or closer. Use fewer steps per beat.";
        double progress = (beat - start_beat) / beat_span;
        out[written].seconds = time;
        out[written].x = last ? move->x : x0 + (move->x - x0) *
                        call_scalar(image + EASING, progress, x_easing);
        out[written].y = last ? move->y : y0 + (move->y - y0) *
                        call_scalar(image + EASING, progress, y_easing);
        if (!__builtin_isfinite(out[written].x) || !__builtin_isfinite(out[written].y))
            return "The selected axes produce a non-finite coordinate.";
        previous_time = time;
        ++written;
    }
    *count = written;
    return 0;
}
