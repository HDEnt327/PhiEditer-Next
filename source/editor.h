typedef unsigned int u32;
typedef unsigned short u16;
typedef int i32;
typedef unsigned char u8;
typedef __UINTPTR_TYPE__ uptr;

typedef struct {
    double start, end, x, y;
    i32 easing, id;
} Movement;

typedef struct {
    double time, x, y;
    i32 id, padding;
} Position;

typedef struct {
    double beat, seconds_per_beat, seconds;
} Tempo;

typedef struct {
    Movement *begin, *end, *limit;
} Moves;

typedef struct {
    double seconds, x, y;
} Sample;

enum { MAX_SEGMENTS = 128 };

extern double call_scalar(uptr fn, double input, i32 easing);
extern void call_add_move(uptr fn, void *line, double start, double end,
                          double x, double y, i32 easing);

const char *sample_movement(uptr image, const Movement *move, double x0, double y0,
                            int x_easing, int y_easing, int steps_per_beat,
                            const Tempo *first, const Tempo *end,
                            Sample *out, int *count);
