typedef unsigned int U;
typedef unsigned int Ptr;
typedef int I;
#define STDCALL __attribute__((stdcall))
#define NATIVE(offset,type) (*(type *)(image+(offset)))
typedef I (STDCALL *DialogProc)(void *, U, U, U);
typedef struct { double start, end, x, y; I easing, id; } Move;
typedef struct { double time, x, y; I id, padding; } Position;
typedef struct { double beat, rate, seconds; } Tempo;
typedef struct { Move *first, *end, *limit; } Vector;
static Move moves[200];
static Position positions[2];
static Tempo tempos[3];
static Ptr image;
static I alerts, dialogs, result, cancelled, added, abi_error, steps;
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

static void * STDCALL owner(void) { return (void *)0x888; }
static I STDCALL message(void *window, const char *text, const char *title, U flags) {
    ++alerts;
    return window && text && title && flags;
}
static I STDCALL set_int(void *window, I item, U value, I sign) {
    if (!window || item < 101 || item > 103 || !value || sign)
        abi_error = 1;
    return 1;
}
static I STDCALL end(void *window,I choice) { if (!window) abi_error=2; result=choice; return 1; }
static U STDCALL input_text(void *window,I item,char *out,I length) {
    if (!window || length < 3) abi_error=3;
    if (item == 103 && steps == 16) {
        out[0]='1'; out[1]='6'; out[2]=0; return 2;
    }
    out[0]=(item==101 ? '4' : item==102 ? '5' : '8');
    out[1]=0;
    return 1;
}
static I STDCALL dialog(void *instance,const void *tmpl,void *window,DialogProc callback,U arg) {
    ++dialogs;
    if ((Ptr)instance != image || !tmpl || (Ptr)tmpl % 4 || !window || arg)
        abi_error = 4;
    if (!callback(window,0x110,0,0)) abi_error=5;
    result=-2;
    if (!callback(window,0x111,cancelled ? 2 : 1,0)) abi_error=6;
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
    abi_error=9; return 0;
}
void mock_insert(void *line,double start,double end_time,double x,double y,I easing,I unused) {
    if ((Ptr)line != image + 0x7ab38 || easing!=1 || unused) { abi_error=10; return; }
    int i=++added;
    moves[i]=(Move){start,end_time,x,y,easing,100+i};
    NATIVE(0x7ab98,Vector).end=moves+i+1;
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
int run(Ptr address, Ptr marker_rva) {
    image=address;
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
    return abi_error ? 20+abi_error : 0;
}
