typedef unsigned int U;
typedef unsigned int Ptr;
typedef int I;
#define STDCALL __attribute__((stdcall))
#define THISCALL __attribute__((thiscall))
#define NATIVE(offset,type) (*(type *)(image+(offset)))
typedef I (STDCALL *DialogProc)(void *, U, U, U);
typedef struct { double start, end, x, y; I easing, id; } Move;
typedef struct { double time, x, y; I id, padding; } Position;
typedef struct { double beat, rate, seconds; } Tempo;
typedef struct { Move *first, *end, *limit; } Vector;
typedef struct { double time, value; I id, padding; } Speed;
typedef struct { double start, end; I value, id; } Fade;
typedef struct { double time; I value, id; } AlphaChange;
typedef struct { double start, end, angle; I easing, id; } Rotate;
static Speed speeds[200];
static Fade fades[200];
static AlphaChange alpha_changes[2];
static Move moves[200];
static Position positions[2];
static Rotate rotations[128];
static AlphaChange copied_opacity[4];
static I parenting_tracks, rotations_added, opacity_added;
static I range_fixture, range_only;
static const char *range_start, *range_end;
static Tempo tempos[3];
static Ptr image;
static I alerts, dialogs, result, cancelled, added, abi_error, steps, line_action, confirm, default_count, save_blocked;
static I *size;
extern int tick_entry(Ptr address);
extern int marker_entry(Ptr address);
extern void key_entry(Ptr address, I key);
extern void add_move_entry(void);

static int same(const char *first, const char *second) {
    while (*first && *first == *second) {
        ++first;
        ++second;
    }
    return *first == *second;
}

static I sprites_created, checkboxes_created, children_added, fail_checkbox;
static void *create_sprite(const char *path) {
    if (!same(path, "line.png")) abi_error=40;
    ++sprites_created;
    return (void *)0x1000;
}
static void *create_checkbox(const char *a, const char *b, const char *c,
                             const char *d, const char *e, I type) {
    if (!same(a, "line2.png") || a!=b || a!=c || a!=d || a!=e || type) abi_error=41;
    ++checkboxes_created;
    return fail_checkbox ? 0 : (void *)0x2000;
}
static void *THISCALL get_parent(void *node) {
    if ((Ptr)node!=0x3000) abi_error=42;
    return (void *)0x4000;
}
static void THISCALL node_int(void *node, I value) {
    (void)value;
    if ((Ptr)node!=0x1000 && (Ptr)node!=0x2000) abi_error=43;
}
static void THISCALL node_data(void *node, const void *data) {
    if (((Ptr)node!=0x1000 && (Ptr)node!=0x2000) || !data) abi_error=44;
}
static void THISCALL node_child(void *scene, void *node, I order) {
    ++children_added;
    if ((Ptr)scene!=0x4000 || (order==-2 ? (Ptr)node!=0x1000 : order!=-1 || (Ptr)node!=0x2000))
        abi_error=45;
}
static void init_node_mocks(void) {
    NATIVE(0x7ab38,Ptr)=0x3000;
    NATIVE(0x56520,Ptr)=(Ptr)create_sprite;
    NATIVE(0x563a4,Ptr)=(Ptr)create_checkbox;
    NATIVE(0x5632c,Ptr)=(Ptr)get_parent;
    NATIVE(0x56484,Ptr)=(Ptr)node_data;
    NATIVE(0x561c8,Ptr)=(Ptr)node_data;
    NATIVE(0x56654,Ptr)=(Ptr)node_data;
    NATIVE(0x5622c,Ptr)=(Ptr)node_int;
    NATIVE(0x564c8,Ptr)=(Ptr)node_int;
    NATIVE(0x56130,Ptr)=(Ptr)node_int;
    NATIVE(0x56478,Ptr)=(Ptr)node_int;
    NATIVE(0x561b4,Ptr)=(Ptr)node_int;
    NATIVE(0x56174,Ptr)=(Ptr)node_child;
}

static void * STDCALL owner(void) { return (void *)0x888; }
static I STDCALL message(void *window, const char *text, const char *title, U flags) {
    ++alerts;
    return flags == 0x134 ? (confirm ? 6 : 7) : (window && text && title && flags);
}
static I STDCALL set_int(void *window, I item, U value, I sign) {
    if (!window || item < 101 || item > (line_action ? 104 : 103) ||
        (!line_action && !parenting_tracks && !value) || sign ||
        (item == 102 && NATIVE(0x6f8c0,I) != 2))
        abi_error = 1;
    return 1;
}
static I STDCALL end(void *window,I choice) { if (!window) abi_error=2; result=choice; return 1; }
static I STDCALL check_button(void *window, I item, U value) {
    if (!window || (item != 107 && item != 108) || value != 1) abi_error=47;
    return 1;
}
static U STDCALL button_checked(void *window, I item) {
    if (item == 113)
        return range_only;
    if (!window || item < 107 || item > 110) abi_error=48;
    return !!(parenting_tracks & (1 << (item - 107)));
}
static U STDCALL input_text(void *window,I item,char *out,I length) {
    if (!window || length < 3) abi_error=3;
    if (item == 111 || item == 112) {
        const char *value = item == 111 ? range_start : range_end;
        U count = 0;
        while (value && value[count] && count + 1 < (U)length) {
            out[count] = value[count];
            ++count;
        }
        out[count] = 0;
        return count;
    }
    if (item == 103 && steps == 16) {
        out[0]='1'; out[1]='6'; out[2]=0; return 2;
    }
    out[0]=(item==101 ? '4' : item==102 ? '5' : '8');
    if (item == 102 && NATIVE(0x6f8c0,I) != 2) abi_error=12;
    out[1]=0;
    return 1;
}
static I STDCALL dialog(void *instance,const void *tmpl,void *window,DialogProc callback,U arg) {
    ++dialogs;
    if ((Ptr)instance != image || !tmpl || (Ptr)tmpl % 4 || !window || arg != (line_action ? image : 0))
        abi_error = 4;
    if (!callback(window,0x110,0,arg)) abi_error=5;
    result=-2;
    if (!callback(window,0x111,line_action ? line_action : cancelled ? 2 : 1,0)) abi_error=6;
    return result;
}
static void * STDCALL module(const unsigned short *name) {
    if (name[0] != 'u' || name[9] != 'l' || name[10]) abi_error=7;
    return (void *)1;
}
static void * STDCALL symbol(void *handle, const char *name) {
    if (handle != (void *)1) abi_error=8;
    if (same(name,"GetActiveWindow")) return owner;
    if (same(name,"DialogBoxIndirectParamA")) return dialog;
    if (same(name,"EndDialog")) return end;
    if (same(name,"SetDlgItemInt")) return set_int;
    if (same(name,"GetDlgItemTextA")) return input_text;
    if (same(name,"MessageBoxA")) return message;
    if (same(name,"CheckDlgButton")) return check_button;
    if (same(name,"IsDlgButtonChecked")) return button_checked;
    abi_error=9; return 0;
}
void mock_insert(void *line,double start,double end_time,double x,double y,I easing,I unused) {
    if ((Ptr)line != image + 0x7ab38 || easing!=1 || unused) { abi_error=10; return; }
    if (range_fixture) {
        Move *end = NATIVE(0x7ab9c,Move *);
        Move *it = end;
        while (it != moves && (it - 1)->end > end_time) {
            *it = *(it - 1);
            --it;
        }
        *it = (Move){start,end_time,x,y,easing,100+added++};
        NATIVE(0x7ab9c,Move *)=end+1;
        return;
    }
    int i=++added;
    moves[i]=(Move){start,end_time,x,y,easing,100+i};
    NATIVE(0x7ab98,Vector).end=moves+i+1;
}
void mock_rotate(void *line, double start, double end, double angle, I easing, I unused) {
    if ((Ptr)line != image + 0x7ab38 || easing != 1 || unused) { abi_error=49; return; }
    if (range_fixture) {
        Rotate *last = NATIVE(0x7aba8,Rotate *);
        Rotate *it = last;
        while (it != rotations && (it - 1)->end > end) {
            *it = *(it - 1);
            --it;
        }
        *it = (Rotate){start,end,angle,easing,100+rotations_added++};
        NATIVE(0x7aba8,Rotate *)=last+1;
        return;
    }
    I i = rotations_added++;
    rotations[i]=(Rotate){start,end,angle,easing,100+i};
    NATIVE(0x7aba8,Rotate *)=rotations+i+1;
}
void mock_alpha(void *line, double start, double end, I value, I unused) {
    if ((Ptr)line != image + 0x7ab38 || unused) { abi_error=13; return; }
    ++added;
    fades[added]=(Fade){start,end,value,100+added};
    NATIVE(0x7abb4,Fade *)=fades+added+1;
}
void mock_opacity_jump(void *line, double time, I value) {
    if ((Ptr)line >= image + 0x7ab38 + 30 * 136 && time == 0 && value == 0)
        return;
    if ((Ptr)line != image + 0x7ab38 || opacity_added == 4) { abi_error=50; return; }
    copied_opacity[opacity_added++]=(AlphaChange){time,value,0};
}
void mock_speed(void *line, double time, double value) {
    if ((Ptr)line >= image + 0x7ab38 + 30 * 136 && time == 0) {
        ++default_count;
        return;
    }
    if ((Ptr)line != image + 0x7ab38) { abi_error=14; return; }
    ++added;
    speeds[1+added]=speeds[added];
    speeds[added]=(Speed){time,value,100+added,0};
    NATIVE(0x7ab6c,Speed *)=speeds+added+2;
}

I mock_scan(I id, I fields, I *line, ...) {
    // Distinct values detect truncated or reordered variadic arguments.
    __builtin_va_list args;
    __builtin_va_start(args, line);
    for (I i=2; i<=fields; ++i) {
        if (__builtin_va_arg(args, I) != 100+i)
            abi_error=46;
    }
    __builtin_va_end(args);
    *line = id == -2 ? 0 : id;
    return id == -2 ? fields - 1 : fields;
}
void STDCALL mock_save_blocked(void) { ++save_blocked; }
extern int scan_test(Ptr address, int id, int fields, int last_argument);
static int scan(Ptr site, int id, int fields) {
    return scan_test(site, id, fields, 100+fields);
}
extern void read_test(Ptr address);
extern I post_read_test(Ptr address);
extern void save_test(Ptr address);
extern void select_test(Ptr address, int id);

static void ctrl_digit(int digit) {
    // Start at the native prefix load after the callback's Ctrl check.
    static const Ptr sites[] = {
        0x1b596, 0x1b627, 0x1b67e, 0x1b6db, 0x1b72e,
        0x1b781, 0x1b7d4, 0x1b827, 0x1b87a, 0x1b8cd,
    };
    ((void (*)(void))(image + sites[digit]))();
}

static int check_line_shortcuts(void) {
    NATIVE(0x6f8dc,I)=30;
    NATIVE(0x763a8,I)=-1;
    ctrl_digit(2);
    ctrl_digit(3);
    if (NATIVE(0x6f924,I)!=23) return 77;
    ctrl_digit(3);
    if (NATIVE(0x6f924,I)!=3 || NATIVE(0x763a8,I)!=-1) return 78;
    ctrl_digit(4);
    if (NATIVE(0x6f924,I)!=4 || NATIVE(0x763a8,I)!=-1) return 79;

    NATIVE(0x6f8dc,I)=41;
    ctrl_digit(4);
    ctrl_digit(9);
    if (NATIVE(0x6f924,I)!=4 || NATIVE(0x763a8,I)!=-1) return 80;

    NATIVE(0x6f8dc,I)=50;
    for (int id=30; id<50; ++id) {
        ctrl_digit(id/10);
        if (NATIVE(0x6f924,I)!=id/10 || NATIVE(0x763a8,I)!=id/10) return 81;
        ctrl_digit(id%10);
        if (NATIVE(0x6f924,I)!=id || NATIVE(0x763a8,I)!=-1) return 82;
    }
    return 0;
}

static void seed(int tempo_count,int position_count,double duration) {
    added=0;
    NATIVE(0x6f924,I)=0; NATIVE(0x6f900,I)=51; NATIVE(0x6f8c0,I)=2;
    tempos[0]=(Tempo){0,0.5,0};
    tempos[1]=(Tempo){0.375,0.25,0.1875};
    NATIVE(0x7a924,Tempo *)=tempos; NATIVE(0x7a928,Tempo *)=tempos+tempo_count;
    positions[0]=(Position){0,100,200,1,0};
    positions[1]=(Position){0.2,10,10,2,0};
    NATIVE(0x7ab74,Position *)=positions; NATIVE(0x7ab78,Position *)=positions+position_count;
    moves[0]=(Move){0,duration,200,400,1,51};
    NATIVE(0x7ab98,Vector)=(Vector){moves,moves+1,moves+200};
}
static void frame(void) {
    if (tick_entry(image+0xda44)!=0x12345678)
        abi_error=11;
}
static void press_key(I key) {
    key_entry(image+0x2bc20, key);
    key_entry(image+0x2bbc0, key);
}
static void press(void) {
    press_key(54);
    frame();
}

static int near(double actual, double expected) {
    double delta = actual - expected;
    return delta > -0.00001 && delta < 0.00001;
}

static I check_parenting_ranges(void) {
    const Ptr parent = 0x7ab38 + 4 * 136;
    Position center={0,500,400,10,0};
    Move pan={100,104,580,400,1,11};
    Rotate turn={100,104,90,1,12};
    NATIVE(parent+0x3c,Position *)=&center;
    NATIVE(parent+0x40,Position *)=&center+1;
    NATIVE(parent+0x60,Move *)=&pan;
    NATIVE(parent+0x64,Move *)=&pan+1;
    NATIVE(parent+0x6c,Rotate *)=&turn;
    NATIVE(parent+0x70,Rotate *)=&turn+1;
    range_fixture=1;
    parenting_tracks=3;
    for (I guide=0; guide<=1; ++guide) {
        seed(1,1,0.5);
        rotations_added=0;
        positions[0].x=600;
        positions[0].y=400;
        moves[0]=(Move){98,99,600,400,1,10};
        moves[1]=(Move){101,102.5,630,400,1,11};
        moves[2]=(Move){102.5,104,660,400,1,12};
        if (guide)
            moves[3]=(Move){100,104,9000,9000,1,13};
        moves[3+guide]=(Move){105,106,710,400,1,14};
        NATIVE(0x7ab9c,Move *)=moves+4+guide;
        rotations[0]=(Rotate){100.5,102,20,1,15};
        rotations[1]=(Rotate){102,103.5,30,1,16};
        NATIVE(0x7aba4,Rotate *)=rotations;
        NATIVE(0x7aba8,Rotate *)=rotations+2;
        NATIVE(0x6f900,I)=guide ? 13 : -1;
        range_start=guide ? 0 : "200.000";
        range_end=guide ? 0 : "208";
        range_only=guide;
        press_key(53);
        frame();
        if (result!=1 || added!=62-guide || rotations_added!=62) return 89;
        if (moves[0].id!=10 || moves[65].id!=14 || moves[65].x!=710 ||
            moves[1].start!=100 || moves[64].end!=104 || rotations[63].end!=104) return 90;
        if (!near(moves[32].x,540+120*0.7071067811865476) ||
            !near(moves[32].y,400-120*0.7071067811865476) ||
            !near(rotations[31].angle,65) || !near(rotations[63].angle,120) ||
            !near(moves[64].x,580) || !near(moves[64].y,240)) return 91;
    }
    range_start="200";
    range_end="207.53";
    range_only=0;
    I previous_added=added, previous_alerts=alerts;
    press_key(53);
    frame();
    if (added!=previous_added || alerts!=previous_alerts+1 || moves[64].end!=104) return 92;
    return abi_error ? 20+abi_error : 0;
}

static I check_parenting(void) {
    const double offsets[][2] = {{100,0}, {0,100}, {-100,0}, {0,-100}};
    const Ptr parent = 0x7ab38 + 4 * 136;
    Position center = {0,500,400,10,0};
    Move pan = {0,0.5,600,450,1,11};
    Rotate turn = {0,0.5,90,1,12};
    NATIVE(parent+0x3c,Position *)=&center;
    NATIVE(parent+0x40,Position *)=&center+1;
    NATIVE(parent+0x60,Move *)=&pan;
    NATIVE(parent+0x64,Move *)=&pan+1;
    NATIVE(parent+0x6c,Rotate *)=&turn;
    NATIVE(parent+0x70,Rotate *)=&turn+1;
    NATIVE(0x73526,unsigned char)=1;
    NATIVE(0x74cfb,unsigned char)=1;
    line_action=0;
    parenting_tracks=3;
    steps=8;
    for (int side=0; side<4; ++side) {
        seed(1,1,0.5);
        rotations_added=0;
        NATIVE(0x7aba4,Rotate *)=rotations;
        NATIVE(0x7aba8,Rotate *)=rotations;
        double dx=offsets[side][0], dy=offsets[side][1];
        positions[0].x=moves[0].x=500+dx;
        positions[0].y=moves[0].y=400+dy;
        I previous_dialogs=dialogs;
        press_key(53);
        if (dialogs!=previous_dialogs) return 83;
        frame();
        if (result!=1 || added!=7 || rotations_added!=8 || moves[0].id!=51) return 84;
        if (!near(moves[7].x,600+dy) || !near(moves[7].y,450-dx) ||
            !near(rotations[7].angle,90) || moves[7].end!=0.5) return 85;
        if (!near(moves[3].x,550+(dx+dy)*0.7071067811865476) ||
            !near(moves[3].y,425+(dy-dx)*0.7071067811865476)) return 86;
    }

    // A rotation selection defines the span, and an unchecked move option
    // keeps the parent pivot fixed while the child still orbits.
    seed(1,1,0.5);
    NATIVE(0x7ab9c,Move *)=moves;
    positions[0].x=600;
    positions[0].y=400;
    rotations[0]=(Rotate){0,0.5,15,1,51};
    rotations_added=1;
    NATIVE(0x7aba8,Rotate *)=rotations+1;
    NATIVE(0x6f8c0,I)=4;
    parenting_tracks=2;
    press_key(53);
    frame();
    if (result!=1 || added!=8 || rotations_added!=8 || rotations[0].id!=51 ||
        !near(moves[8].x,500) || !near(moves[8].y,300) ||
        !near(rotations[7].angle,105)) return 87;
    seed(1,1,0.5);
    parenting_tracks=12;
    AlphaChange parent_opacity[]={{0,0,1},{0.375,240,2}};
    Fade parent_fade={0,0.25,200,3};
    Speed parent_speed[]={{0,20,1,0},{0.25,30,2,0}};
    NATIVE(parent+0x54,AlphaChange *)=parent_opacity;
    NATIVE(parent+0x58,AlphaChange *)=parent_opacity+2;
    NATIVE(parent+0x78,Fade *)=&parent_fade;
    NATIVE(parent+0x7c,Fade *)=&parent_fade+1;
    NATIVE(parent+0x30,Speed *)=parent_speed;
    NATIVE(parent+0x34,Speed *)=parent_speed+2;
    alpha_changes[0]=(AlphaChange){0,128,5};
    NATIVE(0x7ab8c,AlphaChange *)=alpha_changes;
    NATIVE(0x7ab90,AlphaChange *)=alpha_changes+1;
    NATIVE(0x7abb0,Fade *)=fades;
    NATIVE(0x7abb4,Fade *)=fades;
    speeds[0]=(Speed){0,12,6,0};
    NATIVE(0x7ab68,Speed *)=speeds;
    NATIVE(0x7ab6c,Speed *)=speeds+1;
    press_key(53);
    frame();
    if (result!=1 || added!=3 || opacity_added!=2 || moves[0].end!=0.5 ||
        alpha_changes[0].value!=0 || alpha_changes[0].id!=5 ||
        fades[1].start!=0 || fades[1].end!=0.25 || fades[1].value!=200 ||
        copied_opacity[0].time!=0.375 || copied_opacity[0].value!=240 ||
        copied_opacity[1].time!=0.5 || copied_opacity[1].value!=128 ||
        speeds[0].value!=20 || speeds[0].id!=6 || speeds[2].value!=30 ||
        speeds[2].time!=0.25 || speeds[3].value!=12 || speeds[3].time!=0.5) return 88;
    return abi_error ? 20+abi_error : check_parenting_ranges();
}

int run(Ptr address, Ptr marker_rva, Ptr alpha_marker, Ptr speed_marker) {
    image=address;
    NATIVE(0x6f8dc,I)=30;
    NATIVE(0x560ec,Ptr)=(Ptr)module; NATIVE(0x5609c,Ptr)=(Ptr)symbol;
    NATIVE(0x6f008,I)=0x12345678;
    NATIVE(0x73526,unsigned char)=1;
    NATIVE(0x74cfb,unsigned char)=1;
    seed(1,1,0.5);
    press_key(104);
    frame();
    if (dialogs || alerts) return 15;
    key_entry(image+0x2bc20, 12);
    key_entry(image+0x2bc20, 15);
    press_key(135);
    key_entry(image+0x2bbc0, 12);
    key_entry(image+0x2bbc0, 15);
    if (dialogs || alerts) return 16;  // The keyboard callback only queues.
    frame();
    if (abi_error) return 20+abi_error;
    if (alerts || dialogs!=1 || added!=7 || NATIVE(0x6f900,I)!=-1) return 2;
    if (moves[0].id!=51 || moves[0].start!=0 || moves[0].end!=0.0625) return 3;
    if (moves[0].x!=123.4375 || moves[0].y!=203.125 || moves[3].x!=175 || moves[3].y!=250) return 4;
    for (int i=1; i<=added; ++i)
        if (moves[i].start!=moves[i-1].end || moves[i].easing!=1) return 5;
    if (moves[7].end!=0.5 || moves[7].x!=200 || moves[7].y!=400) return 6;
    frame(); if (dialogs!=1) return 7;

    seed(1,1,0.5); cancelled=1; press(); cancelled=0;
    if (added || dialogs!=2 || moves[0].end!=0.5 || NATIVE(0x6f900,I)!=51) return 8;
    NATIVE(0x74cfb,unsigned char)=0;
    press();
    NATIVE(0x74cfb,unsigned char)=1;
    if (dialogs!=2 || alerts!=1 || added) return 9;
    seed(1,2,0.5); press(); if (dialogs!=2 || alerts!=2 || added) return 10;
    seed(2,1,0.34375); press(); if (added!=7 || alerts!=2 || moves[2].end!=0.1875) return 11;
    seed(1,1,0.5); tempos[0].rate=0.05; steps=16; press();
    if (alerts!=3 || added) return 12;
    size=(I *)(image+0x7a82c); *size=0;
    if (marker_entry(image+marker_rva)!=2) return 13;
    *size=1;
    if (marker_entry(image+marker_rva)!=1) return 14;
    *size=0;
    if (marker_entry(image+alpha_marker)!=2) return 30;
    *size=1;
    if (marker_entry(image+alpha_marker)!=1) return 31;
    size=(I *)(image+0x7a8ec); *size=0;
    if (marker_entry(image+speed_marker)!=2) return 32;
    *size=1;
    if (marker_entry(image+speed_marker)!=1) return 33;

    seed(1,1,0.5);
    steps=0;
    NATIVE(0x6f8c0,I)=6;
    fades[0]=(Fade){0,0.5,160,51};
    alpha_changes[0]=(AlphaChange){0,0,21};
    NATIVE(0x7ab8c,AlphaChange *)=alpha_changes;
    NATIVE(0x7ab90,AlphaChange *)=alpha_changes+1;
    NATIVE(0x7abb0,Fade *)=fades;
    NATIVE(0x7abb4,Fade *)=fades+1;
    press();
    if (added!=7 || fades[0].end!=0.0625 || fades[0].value!=38 || fades[0].id!=51)
        return 34;
    if (fades[3].value!=120 || fades[7].value!=160 || fades[7].end!=0.5)
        return 35;
    for (int i=1; i<=added; ++i)
        if (fades[i].start!=fades[i-1].end) return 36;

    seed(1,1,0.5);
    NATIVE(0x6f8c0,I)=7;
    speeds[0]=(Speed){0,10,20,0};
    speeds[1]=(Speed){0.5,30,51,0};
    NATIVE(0x7ab68,Speed *)=speeds;
    NATIVE(0x7ab6c,Speed *)=speeds+2;
    press();
    if (added!=7 || speeds[1].time!=0.0625 || speeds[4].value!=25)
        return 37;
    if (speeds[0].value!=10 || speeds[0].id!=20 ||
        speeds[8].time!=0.5 || speeds[8].value!=30 || speeds[8].id!=51) return 38;

    added=0;
    NATIVE(0x6f900,I)=20;
    NATIVE(0x6f8c0,I)=7;
    I old_alerts=alerts, old_dialogs=dialogs;
    press();
    if (added || alerts!=old_alerts+1 || dialogs!=old_dialogs) return 39;
    seed(1,1,0.5);
    tempos[0].rate=0.0625;
    NATIVE(0x6f8c0,I)=6;
    fades[0]=(Fade){0,0.0625,160,51};
    NATIVE(0x7abb4,Fade *)=fades+1;
    press();
    if (added!=7 || fades[0].end!=0.0078125 || fades[7].end!=0.0625)
        return 40;

    seed(1,1,0.5);
    NATIVE(0x6f8c0,I)=6;
    NATIVE(0x7ab90,AlphaChange *)=alpha_changes;
    old_alerts=alerts;
    old_dialogs=dialogs;
    press();
    if (added || alerts!=old_alerts+1 || dialogs!=old_dialogs) return 41;
    init_node_mocks();
    NATIVE(0x7ab38+30*136+0x60,Ptr)=(Ptr)moves;
    NATIVE(0x7ab38+30*136+0x64,Ptr)=(Ptr)(moves+1);
    read_test(image+0xd6e9);
    if (NATIVE(0x6f8dc,I)!=30 || NATIVE(0x7ab38+30*136+0x64,Ptr)!=(Ptr)moves) return 50;
    if (post_read_test(image+0xd6ee)!=1 || sprites_created || checkboxes_created) return 70;
    if (scan(image+0x8565,49,3)!=3 || NATIVE(0x6f8dc,I)!=50) return 51;
    if (scan(image+0x8565,50,3)!=0 || NATIVE(0x6f8dc,I)!=50) return 52;
    if (scan(image+0x8565,-1,3)!=0 || scan(image+0x8565,-2,3)!=0) return 53;
    save_test(image+0x8880);
    if (save_blocked!=1) return 54;
    read_test(image+0xd6e9);
    save_test(image+0x8880);
    if (save_blocked!=1) return 55;
    select_test(image+0x1b5d3,99);
    if (NATIVE(0x6f924,I)!=0) return 56;
    if (scan(image+0x8565,33,3)!=3) return 57;
    select_test(image+0x1b5d3,33);
    if (NATIVE(0x6f924,I)!=33) return 58;

    if (post_read_test(image+0xd6ee)!=1 || sprites_created!=4 ||
        checkboxes_created!=4 || children_added!=8 ||
        NATIVE(0x7ab38+33*136+0x2c,I)!=33) return 71;
    read_test(image+0xd6e9);
    if (scan(image+0x8565,30,3)!=3) return 72;
    fail_checkbox=1;
    if (post_read_test(image+0xd6ee)!=1 || NATIVE(0x6f8dc,I)!=30 ||
        NATIVE(0x7ab38+30*136,Ptr)) return 73;
    save_test(image+0x8880);
    if (save_blocked!=2) return 74;
    fail_checkbox=0;
    read_test(image+0xd6e9);
    if (post_read_test(image+0xd6ee)!=1) return 75;

    NATIVE(0x6f8dc,I)=30;
    NATIVE(0x6f924,I)=0;
    line_action=105;
    press_key(55); frame();
    if (NATIVE(0x6f8dc,I)!=31 || NATIVE(0x6f924,I)!=30 || default_count!=2) return 59;

    line_action=106;
    confirm=0;
    press_key(55); frame();
    if (NATIVE(0x6f8dc,I)!=31) return 60;

    confirm=1;
    unsigned char note[0x40];
    *(I *)(note+8)=30;
    NATIVE(0x7aa50,Ptr)=(Ptr)note;
    NATIVE(0x7aa54,Ptr)=(Ptr)(note+sizeof(note));
    press_key(55); frame();
    if (NATIVE(0x6f8dc,I)!=31) return 61;

    NATIVE(0x7aa54,Ptr)=(Ptr)note;
    press_key(55); frame();
    if (NATIVE(0x6f8dc,I)!=30 || NATIVE(0x6f924,I)!=29) return 62;
    NATIVE(0x6f8dc,I)=50;
    line_action=105;
    old_alerts=alerts;
    press_key(55); frame();
    if (NATIVE(0x6f8dc,I)!=50 || alerts!=old_alerts+1) return 63;

    line_action=106;
    NATIVE(0x6f8dc,I)=31;
    NATIVE(0x7ab38+30*136+0x60,Ptr)=(Ptr)moves;
    NATIVE(0x7ab38+30*136+0x64,Ptr)=(Ptr)(moves+1);
    old_alerts=alerts;
    press_key(55); frame();
    if (NATIVE(0x6f8dc,I)!=31 || alerts!=old_alerts+1) return 64;
    static const struct { Ptr site; I line, fields; } scan_cases[] = {
#include "scan_cases.h"
    };
    read_test(image+0xd6e9);
    for (U i=0; i<sizeof(scan_cases)/sizeof(scan_cases[0]); ++i) {
        I expected = scan_cases[i].line >= 0 && scan_cases[i].line < 50
                   ? scan_cases[i].fields : 0;
        if (scan(image+scan_cases[i].site,scan_cases[i].line,scan_cases[i].fields)!=expected)
            return 76;
    }
    if (abi_error) return 20+abi_error;
    I shortcut_error=check_line_shortcuts();
    return shortcut_error ? shortcut_error : check_parenting();
}
