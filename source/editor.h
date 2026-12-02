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
    double time, value;
    i32 id, padding;
} SpeedChange;

typedef struct {
    double time;
    i32 value, id;
} AlphaChange;

typedef struct {
    double start, end;
    i32 value, id;
} AlphaFade;

typedef struct {
    double start, end;
    double from_x, to_x, from_y, to_y;
} Curve;

enum EventType { MOVE = 2, ROTATE = 4, ALPHA = 6, SPEED = 7 };

typedef struct {
    double start, end, angle;
    i32 easing, id;
} Rotation;

enum { FOLLOW_MOVE = 1, FOLLOW_ROTATION = 2, FOLLOW_ALPHA = 4, FOLLOW_SPEED = 8 };

typedef struct {
    double seconds, x, y;
} Sample;

enum { MAX_SEGMENTS = 128 };

typedef struct {
    uptr image, child, parent;
    double start, end;
    Movement *move;
    Rotation *rotation;
    AlphaChange *alpha_start;
    SpeedChange *speed_start;
    Sample samples[MAX_SEGMENTS];
    double angles[MAX_SEGMENTS];
    AlphaFade fades[MAX_SEGMENTS];
    AlphaChange alpha[MAX_SEGMENTS];
    SpeedChange speed[MAX_SEGMENTS];
    int fade_count, alpha_count, speed_count;
    int tracks, count, move_count, rotation_count;
} Parenting;

const char *prepare_parenting(Parenting *edit, int child_id, int parent_id,
                              int event_id, int event_type, const double *beats,
                              int range_only, int tracks, int steps);
void apply_parenting(const Parenting *edit);

extern double call_scalar(uptr fn, double input, i32 easing);
extern void call_add_move(uptr fn, void *line, double start, double end,
                          double x, double y, i32 easing);

extern void call_add_alpha(uptr fn, void *line, double start, double end, i32 alpha);
extern void call_add_speed(uptr fn, void *line, double time, double speed);

const char *sample_curve(uptr image, const Curve *curve, enum EventType type,
                            int x_easing, int y_easing, int steps_per_beat,
                            const Tempo *first, const Tempo *end,
                            Sample *out, int *count);
const char *validate_tempo(const Tempo *first, const Tempo *end);

enum { FIRST_EXTRA_LINE = 30, LINE_CAPACITY = 50, LINE_COUNT = 0x6f8dc };
enum { LINES = 0x7ab38, LINE_STRIDE = 0x88, SELECTED_LINE = 0x6f924 };
extern int line_load_error __attribute__((visibility("hidden")));


void prepare_loaded_lines(uptr image);
void select_line(uptr image, i32 line);
const char *remove_line_error(uptr image);
int add_line(uptr image);
void remove_line(uptr image);
