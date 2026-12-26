/*
 * The Need for Speed recomp - the host.
 *
 * The game's lifted code runs on pcrecomp's DOS/4GW host (runtime/dos32), which answers DOS, DPMI,
 * the BIOS, VESA, the timer, the keyboard, the mouse and MSCDEX. This file is the window around it
 * (pcrecomp's presenter, runtime/present: F12 scaling, F11 fullscreen, F10 settings, the pad), the
 * picture dos32 composes, the keys into it, and the switches test runs use.
 *
 * The game's drive C: is a data folder (default `data`) with NFS in it, as the CD's installer leaves
 * its smallest installation: the settings, the saves and the replays. D: is the disc's files,
 * `game\\cd`, read-only, which the game streams its films, tracks and sound from.
 *
 * The game drives a Sound Blaster itself (EA Canada's EACSNDF library): pcrecomp's sb.c is the card.
 *
 *   nfs [--game DIR] [--data DIR] [--args A] [--headless]
 *       [--seconds S] [--watchdog S] [--shot S FILE]... [--keys "S:key,..."]
 *       [--mailbox FILE] [--log] [--mute] [--wav FILE]
 *       [--scale MODE] [--look natural|vivid] [--fullscreen] [--windowed] [--classic] [--gdi] [--no-pad] [--detail 1|2] [--smooth 0|1]
 *
 * --args replaces what INSTALL writes after TNFS in NFS.BAT: the sound card (SB16 here), then GERMAN, LOWVIDEO
 * (the smaller films) or NOVIDEO.
 * --keys presses a key at S seconds: enter space esc up down left right ctrl alt shift tab f1..f10,
 * 0..9, a..z; key+S holds it S seconds, +key presses it and leaves it down, -key lets it up.
 * --watchdog ends the process S seconds after its start, whatever the game is doing.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define _USE_MATH_DEFINES
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp_types.h"
#include "dos32.h"
#include "audio.h"
#include "sb.h"
#include "present/present.h"
#include "view.h"

extern const uint32_t recomp_image_base, recomp_image_size, recomp_image_stack, recomp_entry_va;
extern const uint8_t recomp_image[];

static dos32_config cfg;
static int headless, mute, classic;
static const char* wav;
static double seconds;
static volatile LONG exit_code;

/* ---- test runs ------------------------------------------------------------ */

typedef struct { double at; char what[MAX_PATH]; } due_t;
static due_t shots[256], keys[1024];
static int nshots, nkeys, ishot, ikey, held_key, mouse_x, mouse_y;   /* held_key -1: the mouse button */
static double release_at;

/* The picture, taken on the game's thread at each retrace: a page that is done. Read from another
 * thread at any time (dos32_frame), a mode X page is seen while its planes are being swapped. */
#define PIC_W 1280
#define PIC_H 1024
static CRITICAL_SECTION pic_lock;
static uint32_t pic[PIC_W * PIC_H];
static int pic_w = 320, pic_h = 200, pic_ok, pic_k = 1;
static int driving;                 /* `drive`, below */
static double raced;                /* when a race's last frame was done */
static double now_s(void);
static void on_mouse(int x, int y, int buttons);
static volatile int pictures;       /* while it drives: how many different ones */
static void take_picture(void) {
    int w, h;
    if (raced && now_s() - raced < 0.1) return;      /* a race: its frames, whole, from nfs_race_frame */
    static uint32_t plain[PIC_W * PIC_H];
    if (dos32_frame(plain, PIC_W, PIC_H, &w, &h)) {
        EnterCriticalSection(&pic_lock);
        int k = view_compose(plain, w, h, pic);
        if (k == 1) memcpy(pic, plain, sizeof(uint32_t) * w * h);
        pic_w = w * k; pic_h = h * k; pic_k = k; pic_ok = 1;
        LeaveCriticalSection(&pic_lock);
    }
    if (!driving) return;
    static uint32_t was;
    uint32_t sum = 0;
    for (int i = 0; i < pic_w * pic_h; i++) sum = sum * 31 + pic[i];
    if (sum != was) { was = sum; pictures++; }
}
void nfs_race_frame(void (*lifted)(void)) {     /* 0x45C7BB */
    view_race_frame(lifted, now_s());
    raced = 0;
    if (view_detail > 1 || view_smooth) { take_picture(); raced = now_s(); }
}

static int key_code(const char* k) {
    static const struct { const char* n; int sc; } t[] = {
        {"enter",0x1C},{"space",0x39},{"esc",0x01},{"up",0xE048},{"down",0xE050},
        {"left",0xE04B},{"right",0xE04D},{"ctrl",0x1D},{"alt",0x38},{"shift",0x2A},
        {"tab",0x0F},{"y",0x15},{"n",0x31},{"f1",0x3B},{"f2",0x3C},{"f3",0x3D},{"f4",0x3E},
        {"f5",0x3F},{"f6",0x40},{"f7",0x41},{"f8",0x42},{"f9",0x43},{"f10",0x44}};
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) if (!_stricmp(k, t[i].n)) return t[i].sc;
    if (k[0] == '0' && k[1] == 'x') return (int)strtol(k, NULL, 16);   /* a raw scancode */
    if (k[0] >= '1' && k[0] <= '9' && !k[1]) return 0x02 + (k[0] - '1');
    if (k[0] == '0' && !k[1]) return 0x0B;
    if (k[0] && !k[1]) {
        static const char row[] = "qwertyuiop\0\0\0\0asdfghjkl\0\0\0\0\0zxcvbnm";
        const char* p = memchr(row, k[0] | 0x20, sizeof row);
        if (p) return 0x10 + (int)(p - row);
    }
    return 0;
}

static void write_bmp(const char* path) {
    int w, h;
    static uint32_t frame[PIC_W * PIC_H];
    if (!pic_ok) { printf("[shot] no graphics mode yet (mode %02X)\n", dos32_video_mode()); return; }
    EnterCriticalSection(&pic_lock);
    memcpy(frame, pic, sizeof frame); w = pic_w; h = pic_h;
    LeaveCriticalSection(&pic_lock);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    uint32_t stride = ((uint32_t)w * 3 + 3) & ~3u, size = stride * h;
    BITMAPINFOHEADER bh = { sizeof bh, w, h, 1, 24, BI_RGB };
    BITMAPFILEHEADER fh = { 0x4D42, sizeof fh + sizeof bh + size, 0, 0, sizeof fh + sizeof bh };
    fwrite(&fh, sizeof fh, 1, f);
    fwrite(&bh, sizeof bh, 1, f);
    uint8_t* row = calloc(1, stride);
    for (int y = h - 1; y >= 0; y--) {
        for (int x = 0; x < w; x++) {
            uint32_t p = frame[y * w + x];
            row[x * 3] = (uint8_t)p; row[x * 3 + 1] = (uint8_t)(p >> 8); row[x * 3 + 2] = (uint8_t)(p >> 16);
        }
        fwrite(row, stride, 1, f);
    }
    free(row);
    fclose(f);
    printf("[shot] %dx%d mode %02X -> %s\n", w, h, dos32_video_mode(), path);
}

/* Test runs: what is due, on a thread of its own (the game waits for long stretches without
 * touching the retrace, so nothing it does can be the clock). */
static LARGE_INTEGER qpf, qp0;
static double now_s(void) {
    if (dos32_virtual_clock) return dos32_time();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)(t.QuadPart - qp0.QuadPart) / qpf.QuadPart;
}

/* --mailbox FILE: lines dropped into FILE while the game runs are done as they arrive, 0.4 s apart: a
 * key or mouse action as in --keys, or `shot PATH`, `burst N DT PREFIX`, `peek ADDR N`, `mem ADDR LEN FILE`,
 * `dump FILE`, `where` (the lifted function running and the code addresses on the guest stack), `vga`,
 * `ptest DIR`, `drive 1|0 [SIDE [MAX]]` (the player's car along the road, with its keys) or `quit`. The
 * file is deleted when read. In --keys, `S:!line` does the same at S seconds. */
static char mailbox[MAX_PATH];
/* `drive 1`: the player's car kept on the road with the arrow keys alone, for
 * runs that go all the way. It reads what the game knows of the road (its nodes,
 * 6 m apart) and of the car; it writes nothing. Right for the PC release's
 * TNFS.EXE of Aug 28 1995 only. */
#define CARS       0x543BA0   /* pointers to the cars; [0] is the player */
#define NCARS      0x5570B7   /* how many, the traffic and the police with them */
#define ROAD_NODES 0x53EB00   /* 36 bytes a node: x, y, z at +8, 16.16 metres */
#define LAST_NODE  0x543B0C   /* on a circuit, how many */
#define STEP       0x5338C8   /* 60 a second */
#define CIRCUIT    0x53DCC4   /* laps, not a stage */
enum { CAR_X = 0, CAR_Z = 8, CAR_HEADING = 0x10, CAR_NODE = 0x48, CAR_SPEED = 0x70 };
static double drive_side = 3, drive_max = 60;   /* metres right of the middle; metres a second */
static int32_t gi(uint32_t a) { return *(int32_t*)dos32_mem(a); }
static void hold(int sc, int down) {
    static unsigned char is[128];
    if (is[sc] != down) dos32_key(sc, is[sc] = (unsigned char)down);
}
static void drive(void) {
    enum { UP = 0x48, LEFT = 0x4B, RIGHT = 0x4D, DOWN = 0x50 };
    static double told;
    uint32_t car = driving ? (uint32_t)gi(CARS) : 0, road = driving ? (uint32_t)gi(ROAD_NODES) : 0;   /* no guest memory yet at the start */
    if (!car || !road) { hold(UP, 0); hold(DOWN, 0); hold(LEFT, 0); hold(RIGHT, 0); return; }
    int at = gi(car + CAR_NODE), nodes = gi(LAST_NODE), last = nodes + 60, circuit = gi(CIRCUIT) != 0;
#define NODE(k) (road + 36 * (circuit ? (k) % nodes : (k) < last ? (k) : last))
#define NX(k) (gi(NODE(k) + 8) / 65536.0)
#define NZ(k) (gi(NODE(k) + 16) / 65536.0)
    if (nodes <= 0) return;
    double x = gi(car + CAR_X) / 65536.0, z = gi(car + CAR_Z) / 65536.0, v = gi(car + CAR_SPEED) / 65536.0;
    double heading = gi(car + CAR_HEADING) / 16777216.0 * 2 * M_PI;
    int k = at + 2 + (int)(v * 0.8 / 6);
    double dx = NX(k + 1) - NX(k), dz = NZ(k + 1) - NZ(k), len = hypot(dx, dz) + 1e-6;
    /* The lane: the asked one, unless a car is in it that would be reached within 3.5 seconds. */
    static double side;
    double best = 1e9, lane[5] = { drive_side, drive_side + 3.5, drive_side - 3.5, drive_side + 7, drive_side - 7 }, to = drive_side;
    int ncars = gi(NCARS);
    for (int c = 0; c < 5; c++) {
        double cost = c + (fabs(lane[c] - side) > 1 ? 1.5 : 0);
        for (int i = 1; i < ncars && i < 16; i++) {
            uint32_t o = (uint32_t)gi(CARS + 4 * i);
            if (!o || o == car) continue;
            int on = gi(o + CAR_NODE);
            if (circuit && on < at) on += nodes;
            if (on < at || on > at + 60 || on >= last + (circuit ? nodes : 0)) continue;
            double ox = gi(o + CAR_X) / 65536.0, oz = gi(o + CAR_Z) / 65536.0;
            double ex = NX(on + 1) - NX(on), ez = NZ(on + 1) - NZ(on), el = hypot(ex, ez) + 1e-6;
            double lat = ((ox - NX(on)) * ez - (oz - NZ(on)) * ex) / el, gap = 6.0 * (on - at);
            double oh = gi(o + CAR_HEADING) / 16777216.0 * 2 * M_PI, along = cos(remainder(oh - atan2(ex, ez), 2 * M_PI));
            double closing = v - along * gi(o + CAR_SPEED) / 65536.0;
            if (closing > 0.5 && gap / closing < 3.5 && fabs(lat - lane[c]) < 2.8) cost += 20 / (0.5 + gap / closing);
        }
        if (cost < best) { best = cost; to = lane[c]; }
    }
    side = to;
    double tx = NX(k) + side * dz / len, tz = NZ(k) - side * dx / len;
    double err = remainder(atan2(tx - x, tz - z) - heading, 2 * M_PI);
    double vmax = drive_max;                          /* the speed each bend ahead allows, plus what the brakes take off before it */
    for (int j = 0; j < 40; j++) {
        double a = atan2(NX(at + j + 2) - NX(at + j), NZ(at + j + 2) - NZ(at + j));
        double b = atan2(NX(at + j + 4) - NX(at + j + 2), NZ(at + j + 4) - NZ(at + j + 2));
        double c = fabs(remainder(b - a, 2 * M_PI)) / 12;
        double w = sqrt((c > 1e-5 ? 7.0 / c : 1e6) + 2 * 5.0 * 6 * j);
        if (w < vmax) vmax = w;
    }
    double dead = 0.02;
    hold(LEFT, err < -dead); hold(RIGHT, err > dead);
    hold(UP, v < vmax); hold(DOWN, v > vmax + 3);
    static double moved, shifted;              /* standing: in neutral, as at the start and after a police stop */
    double t = now_s();
    if (v > 1) moved = t;
    if (t - moved > 2 && t - shifted > 3) { shifted = t; hold(0x1E, 1); }
    else if (t - shifted > 0.3) hold(0x1E, 0);
    if (t - told >= 1) {
        told = t;
        printf("[drive] %.1fs node %d v %.1f of %.1f err %+.3f lane %.1f step %d pictures %d\n", told, at, v, vmax, err, side, gi(STEP), pictures);
    }
}
static void on_pad(const present_pad* p, unsigned buttons);
static int command(const char* line, double t) {   /* 1 = it was one */
    if (!strncmp(line, "shot ", 5)) write_bmp(line + 5);
    else if (!strncmp(line, "burst ", 6)) {   /* burst N DT PREFIX: N shots DT s apart, PREFIX00.bmp.. */
        int n; double dt; char pre[MAX_PATH];
        if (sscanf(line + 6, "%d %lf %259s", &n, &dt, pre) == 3)
            for (int k = 0; k < n && nshots < 256; k++, nshots++) {
                shots[nshots].at = t + k * dt;
                snprintf(shots[nshots].what, MAX_PATH, "%s%02d.bmp", pre, k);
            }
    }
    else if (!strcmp(line, "quit")) dos32_quit = 1;
    else if (headless && !strncmp(line, "ptest ", 6)) present_test(line + 6);   /* the picture now, drawn at every scaling, into DIR; with a window its thread owns the device */
    else if (!strcmp(line, "vga")) dos32_vga_dump();
    else if (!strncmp(line, "dump ", 5)) {   /* dump FILE: the program's image and data as they are now */
        FILE* d = fopen(line + 5, "wb");
        if (d) { fwrite(dos32_mem(recomp_image_base), 1, recomp_image_size, d); fclose(d); printf("[dump] %.3fs %s\n", now_s(), line + 5); }
    }
    else if (!strncmp(line, "mem ", 4)) {   /* mem ADDR LEN FILE (hex): any guest memory */
        unsigned a = 0, n = 0; char to[MAX_PATH];
        if (sscanf(line + 4, "%x %x %259s", &a, &n, to) == 3) {
            FILE* d = fopen(to, "wb");
            if (d) { fwrite(dos32_mem(a), 1, n, d); fclose(d); printf("[mem] %.3fs %s\n", now_s(), to); }
        }
    }
    else if (!strncmp(line, "drive ", 6)) sscanf(line + 6, "%d %lf %lf", &driving, &drive_side, &drive_max);
    else if (!strncmp(line, "peek ", 5)) {   /* peek ADDR N: N guest dwords */
        unsigned a = 0, n = 1;
        sscanf(line + 5, "%x %u", &a, &n);
        printf("[peek] %.3fs %08X:", now_s(), a);
        for (unsigned k = 0; k < n && k < 64; k++) printf(" %08X", *(uint32_t*)dos32_mem(a + 4 * k));
        printf("\n");
    }
    else if (!strncmp(line, "pad ", 4)) {   /* pad LX LT RT: the stick and triggers, with no pad */
        present_pad p = { 0 };
        sscanf(line + 4, "%f %f %f", &p.lx, &p.lt, &p.rt);
        on_pad(&p, 0);
    }
    else if (!strcmp(line, "where")) {   /* the lifted function running, and code addresses on the stack */
        extern uint32_t g_esp;
        printf("[where] in 0x%08X, esp 0x%08X:", g_cur_func, g_esp);
        for (int k = 0; k < 64; k++) {
            uint32_t v = *(uint32_t*)dos32_mem(g_esp + 4 * k);
            if (v >= recomp_image_base && v < recomp_image_base + 0xB07CF) printf(" %08X", v);
        }
        printf("\n");
    }
    else return 0;
    return 1;
}

static void read_mailbox(double t) {
    char line[MAX_PATH], mine[MAX_PATH + 4];
    snprintf(mine, sizeof mine, "%s.in", mailbox);   /* taken by renaming it: the next one can't be lost */
    if (!MoveFileExA(mailbox, mine, MOVEFILE_REPLACE_EXISTING)) return;
    FILE* f = fopen(mine, "r");
    if (!f) return;
    double at = t;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (command(line, t)) continue;
        if (line[0] && nkeys < 1024) {
            keys[nkeys].at = at;
            strcpy(keys[nkeys++].what, line);
            at += 0.4;
        }
    }
    fclose(f);
    remove(mine);
}

static void script_step(void) {
    double t = now_s();
    static int tick;
    if (mailbox[0] && ++tick % 40 == 0) read_mailbox(t);
    drive();
    while (ishot < nshots && t >= shots[ishot].at) write_bmp(shots[ishot++].what);
    if (held_key && t >= release_at) {
        if (held_key < 0) on_mouse(mouse_x, mouse_y, 0); else dos32_key(held_key, 0);
        held_key = 0;
    }
    while (!held_key && ikey < nkeys && t >= keys[ikey].at) {
        if (keys[ikey].what[0] == '!') { command(keys[ikey++].what + 1, t); continue; }
        if (keys[ikey].what[0] == '+' || keys[ikey].what[0] == '-') {   /* +key goes down and stays, -key comes up */
            int sc = key_code(keys[ikey].what + 1);
            printf("[keys] %.1fs %s\n", t, keys[ikey].what);
            if (sc) dos32_key(sc, keys[ikey].what[0] == '+');
            ikey++;
            continue;
        }
        char* hold = strchr(keys[ikey].what, '+');   /* key+S: hold it S seconds */
        double dur = hold ? (*hold = 0, atof(hold + 1)) : 0.15;
        int mx, my;
        const char* w = keys[ikey].what;
        if (sscanf(w, "click@%d;%d", &mx, &my) == 2 || sscanf(w, "rclick@%d;%d", &mx, &my) == 2 ||
            sscanf(w, "move@%d;%d", &mx, &my) == 2) {
            int click = w[0] == 'c' ? 1 : w[0] == 'r' ? 2 : 0;   /* screen pixels */
            printf("[keys] %.1fs %s\n", t, keys[ikey].what);
            ikey++;
            on_mouse(mx, my, click);
            if (click) { held_key = -1; release_at = t + dur; mouse_x = mx; mouse_y = my; }
            continue;
        }
        int sc = key_code(keys[ikey].what);
        printf("[keys] %.1fs %s\n", t, keys[ikey].what);
        ikey++;
        if (sc) { dos32_key(sc, 1); held_key = sc; release_at = t + dur; }
    }
    if (seconds > 0 && t >= seconds) { printf("[nfs] %.0f s: done\n", seconds); dos32_quit = 1; }
}

static DWORD WINAPI script_thread(LPVOID p) {
    (void)p;
    for (;;) { script_step(); Sleep(5); }
}

static int parse_due(const char* s, due_t* d, int n, int max) {
    while (s && *s && n < max) {
        char* end;
        d[n].at = strtod(s, &end);
        if (*end != ':') break;
        s = end + 1;
        int k = 0;
        while (*s && *s != ',' && k < MAX_PATH - 1) d[n].what[k++] = *s++;
        d[n].what[k] = 0;
        n++;
        if (*s == ',') s++;
    }
    return n;
}

static void nfs_mute(int on) { audio_master(on ? 0 : 127); }

/* ---- the window: pcrecomp's presenter --------------------------------------- */

static int nfs_frame(present_frame* f) {
    static uint32_t shown[PIC_W * PIC_H];   /* the presenter draws from it after we return */
    EnterCriticalSection(&pic_lock);
    memcpy(shown, pic, sizeof shown);
    int w = pic_w, h = pic_h;
    LeaveCriticalSection(&pic_lock);
    memset(f, 0, sizeof *f);
    f->px = shown; f->w = w; f->h = h; f->bpp = 32;
    f->aspect_w = 4; f->aspect_h = 3;    /* 320x200's pixels were tall; the VESA modes are 4:3 already */
    return 1;
}

/* ---- the pad ----------------------------------------------------------------- */

/* On the keys the game starts with (its Controls Setup), so controller.ini remaps it. The game's own joystick is
 * left out: it wants a calibration page at the start. But what a joystick or a wheel gave the race is one number,
 * so in a race the stick and the triggers put theirs there (nfs_controls), unless "Analogue steering and
 * pedals" is off. */
#define PAD_KEYS "; The Need for Speed's Xbox controller: each input presses a key of the game's\r\n" \
    "; Controls Setup (arrows, A and Z the gears, C camera, SPACE handbrake, H horn).\r\n" \
    "stick_left = LEFTARROW\r\nstick_right = RIGHTARROW\r\nstick_up = UPARROW\r\nstick_down = DOWNARROW\r\n" \
    "dpad_up = UPARROW\r\ndpad_down = DOWNARROW\r\ndpad_left = LEFTARROW\r\ndpad_right = RIGHTARROW\r\n" \
    "rt = UPARROW\r\nlt = DOWNARROW\r\nrb = A\r\nlb = Z\r\na = ENTER\r\nb = H\r\nx = SPACE\r\ny = C\r\n" \
    "start = ESCAPE\r\n"

static int analogue = 1;
static volatile float pad_steer, pad_gas, pad_brake;       /* -1..1, 0..1, 0..1 */
static void on_pad(const present_pad* p, unsigned buttons) {
    (void)buttons;
    float m = fabsf(p->lx);
    pad_steer = m < 0.15f ? 0 : (p->lx > 0 ? 1 : -1) * (m - 0.15f) / 0.85f;
    pad_gas = p->rt; pad_brake = p->lt;
}

/* 0x44ED8B: the controls into 0x5358D8 + 16 * player: steering in bits 0-5 (20h straight on, a key gives 0
 * or 3Ch), the pedals in bits 6-11 (1Eh neither, the gas key 5, the brake key 3Ch), gears, handbrake
 * and horn above them. */
void nfs_controls(void (*lifted)(void)) {
    lifted();
    if (!analogue || classic) return;
    uint32_t* c = (uint32_t*)dos32_mem(0x5358D8 + 16 * *(uint32_t*)dos32_mem(0x55707C));
    int steer = *c & 63, pedal = *c >> 6 & 63;
    if (pad_steer != 0) steer = 0x20 + (int)(pad_steer * (pad_steer < 0 ? 0x20 : 0x1C));
    if (pedal == 5 && pad_gas > 0) pedal = 0x1E - (int)(pad_gas * 0x19 + 0.5f);       /* the trigger's key is down: how far? */
    if (pedal == 0x3C && pad_brake > 0) pedal = 0x1E + (int)(pad_brake * 0x1E + 0.5f);
    *c = (*c & ~0xFFFu) | (uint32_t)(steer | pedal << 6);
}

/* ---- F10 ---------------------------------------------------------------------- */

enum { ID_DETAIL1 = 1, ID_DETAIL2, ID_SMOOTH, ID_ANALOGUE };
static void nfs_menu(void* m) {
    HMENU d = CreatePopupMenu();
    AppendMenuA(d, MF_STRING | (view_detail == 1 ? MF_CHECKED : 0), ID_DETAIL1, "As it was");
    AppendMenuA(d, MF_STRING | (view_detail == 2 ? MF_CHECKED : 0), ID_DETAIL2, "Twice as fine (1280x960)");
    AppendMenuA(m, MF_POPUP, (UINT_PTR)d, "Road and cars");
    AppendMenuA(m, MF_STRING | (view_smooth ? MF_CHECKED : 0), ID_SMOOTH, "&60 pictures a second in a race");
    AppendMenuA(m, MF_STRING | (analogue ? MF_CHECKED : 0), ID_ANALOGUE, "Analogue steering and pedals");
}
static void nfs_command(int id) {
    if (id == ID_DETAIL1 || id == ID_DETAIL2) present_ini_set_int(present_title.section, "detail", view_detail = id);
    else if (id == ID_SMOOTH) present_ini_set_int(present_title.section, "smooth", view_smooth = !view_smooth);
    else if (id == ID_ANALOGUE) present_ini_set_int(classic ? "classic" : "controller", "analogue", analogue = !analogue);
}

/* The game adds up the mouse's motion (int 33h, 0Bh) in a pointer of its own, which so drifts from where the
 * window's pointer is. Whenever that one moves, the game's goes where it is. */
static volatile int point_x, point_y, pointed;      /* in 1/65536 of the picture */
static void on_mouse(int x, int y, int buttons) {
    point_x = (int)(((int64_t)x << 16) / pic_w); point_y = (int)(((int64_t)y << 16) / pic_h);
    dos32_mouse(x / pic_k, y / pic_k, buttons);
    pointed = 1;                            /* after the motion: the game may be reading it right now */
}
extern uint32_t g_cur_func, g_eax;
static void one_page(uint32_t caller);
void nfs_mouse(void (*lifted)(void)) {      /* 0x4AB44F: x, y at 0x4F437C, their limits at 0x4F444C */
    uint32_t caller = g_cur_func;           /* the function itself, once it has run */
    int moved = pointed;                    /* before the read: what comes later is the next one's */
    if (moved) pointed = 0;
    lifted();
    one_page(caller);
    if (!moved) return;
    int32_t *at = (int32_t*)dos32_mem(0x4F437C), *lim = (int32_t*)dos32_mem(0x4F444C);
    at[0] = lim[0] + (int32_t)(((int64_t)(lim[2] - lim[0]) * point_x) >> 16);
    at[1] = lim[1] + (int32_t)(((int64_t)(lim[3] - lim[1]) * point_y) >> 16);
}

present_hooks present_title = {
    .name = "The Need for Speed",
    .ini = "nfs.ini",
    .section = "display",
    .frame = nfs_frame,
    .key = dos32_key,
    .mouse = on_mouse,
    .mute = nfs_mute,
    .menu = nfs_menu,
    .command = nfs_command,
};

/* ---- the menus' key ----------------------------------------------------------- */

/* The menus ask 0x409408 which key is down and act on it as long as it is, but for a page's first 0.15 s.
 * A page took longer than that to open from a 1995 CD; here it opens at once, so Enter, Space or Esc held
 * a moment too long also acted on the next page ("Head to head" became "Single race"). A press now belongs to
 * the page that saw it first: any other sees none until the key is let go. A page is its function, found by its
 * first instructions (push ebp; mov ebp, esp). */
#define KEY_DOWN 0x4F3FE4      /* the keyboard handler's table, by scan code */
static uint32_t press_page, key_page;
static uint32_t page_of(uint32_t p) {
    for (p += 7; p > 0x400000 && memcmp(dos32_mem(p), "\x55\x89\xE5", 3); p--) {}      /* past the pushes, when it is a function's start */
    return p;
}
static void one_page(uint32_t caller) {            /* and a click, which only the pages below act on */
    static const uint32_t pages[] = {   /* those which call 0x409408 */
        0x401139, 0x401B4A, 0x406679, 0x406D14, 0x4074AB, 0x40783C, 0x40A022, 0x40A870, 0x40B77A, 0x40C857, 0x40DAC2,
        0x410240, 0x411695, 0x412B99, 0x413EF6, 0x4149C4, 0x415D3E, 0x41723C, 0x41858E, 0x41A0A7, 0x41BC2F, 0x41EE44,
        0x41FD6D, 0x421152, 0x421F69, 0x422C78, 0x423C24, 0x424732, 0x425DAB, 0x427356, 0x4286A2, 0x429FC9, 0x42B0B8,
        0x42BD4E, 0x42CDDA, 0x42DFBD, 0x42F495, 0x473002 };
    static uint32_t open_page;          /* the last page which saw the button up */
    static int spent;
    int32_t* buttons = (int32_t*)dos32_mem(0x4F4384);
    uint32_t p = key_page ? key_page : page_of(caller), i = 0;
    while (i < sizeof pages / sizeof pages[0] && p - pages[i] > 7) i++;
    if (i == sizeof pages / sizeof pages[0]) p = 0;     /* a helper: it can't tell */
    if (!*buttons) { spent = 0; if (p) open_page = p; }
    else if (p && open_page != p) spent = 1;
    if (spent && !classic) g_eax = (uint32_t)(*buttons = 0);
}
void nfs_page_mouse(void (*lifted)(void)) {     /* 0x47ECF8: what a page calls for the mouse, on its way to nfs_mouse */
    uint32_t page = key_page;
    if (!page) key_page = page_of(g_cur_func);
    lifted();
    key_page = page;
}
static int up(int sc) { return !*dos32_mem(KEY_DOWN + sc); }
static void script_step(void);
/* --fast, while `drive` is on: a line each time the game's step counter has moved, for comparing two
 * builds: the player's car as the game has it, and a hash of the start of every car's record. */
static void step_log(void) {
    static int was = -1;
    uint32_t car = driving ? (uint32_t)gi(CARS) : 0;
    if (!car || gi(STEP) == was) return;
    was = gi(STEP);
    uint32_t h = 2166136261u;           /* FNV-1a */
    int n = gi(NCARS);
    for (int i = 0; i < n && i < 16; i++) {
        uint32_t o = (uint32_t)gi(CARS + 4 * i);
        for (int k = 0; o && k < 0x74; k++) h = (h ^ *(uint8_t*)dos32_mem(o + k)) * 16777619u;
    }
    printf("[step] %d node %d x %08X z %08X heading %08X v %08X cars %d %08X\n", was, gi(car + CAR_NODE), gi(car + CAR_X), gi(car + CAR_Z), gi(car + CAR_HEADING), gi(car + CAR_SPEED), n, h);
}
static void on_poll(void) {
    if (dos32_virtual_clock) {          /* --fast: the program's own turns are the clock, and the script runs on it */
        static int in;
        static double next;
        if (in) return;
        in = 1;
        dos32_advance(1e-5);            /* the turns since the last poll, on a PC of the day; polls again */
        step_log();
        if (now_s() >= next) { next = now_s() + 0.005; script_step(); }
        in = 0;
    }
    if (press_page && up(0x1C) && up(0x39) && up(0x01)) press_page = 0;
    view_idle(now_s());
}
void nfs_menu_key(void (*lifted)(void)) {
    uint32_t page = page_of(g_cur_func);
    key_page = page;                    /* it reads the mouse too */
    lifted();
    key_page = 0;
    if (classic || (g_eax != 0x0D && g_eax != 0x20 && g_eax != 0x1B)) return;
    if (!press_page) press_page = page;
    else if (press_page != page) g_eax = 0;
}

static const char* prog_args = "SB16";

static void copy_tree(const char* from, const char* to) {
    char pat[MAX_PATH], a[MAX_PATH], b[MAX_PATH];
    WIN32_FIND_DATAA fd;
    CreateDirectoryA(to, NULL);
    snprintf(pat, MAX_PATH, "%s\\*", from);
    HANDLE f = FindFirstFileA(pat, &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == '.') continue;
        snprintf(a, MAX_PATH, "%s\\%s", from, fd.cFileName);
        snprintf(b, MAX_PATH, "%s\\%s", to, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) copy_tree(a, b);
        else CopyFileA(a, b, TRUE);
    } while (FindNextFileA(f, &fd));
    FindClose(f);
}

/* What INSTALL leaves on the hard disk for its smallest installation: GAMEDATA, the extender (the game
 * checks its size) and GAMEDATA\CONFIG\PATHS.DAT, eighteen folders of 80 bytes each: those it writes
 * to on C:, the rest on the CD, by the language and the films' quality in the arguments. The slashes
 * are INSTALL's: the game's file search cuts a path at \ and : only, so with / it lists bare names. */
static void install(const char* disc, const char* root) {
    int de = strstr(prog_args, "GERMAN") != NULL, low = strstr(prog_args, "LOWVIDEO") != NULL;
    const char* const dir[18] = {
        "gamedata/config/", "gamedata/savegame/", de ? "D:\\frontend\\gspeech\\" : "D:\\frontend\\speech\\",
        "D:\\simdata\\soundbnk\\", "D:\\frontend\\music\\", de ? "D:\\frontend\\gart\\" : "D:\\frontend\\art\\",
        "gamedata/modem/", low ? "D:\\frontend\\movielow\\" : "D:\\frontend\\movie\\", "gamedata/replay/",
        "D:\\simdata\\misc\\", de ? "D:\\simdata\\gtrackfm\\" : "D:\\simdata\\trackfam\\",
        de ? "D:\\simdata\\gslides\\" : "D:\\simdata\\slides\\", "D:\\simdata\\carfams\\", "D:\\simdata\\soundbnk\\",
        "D:\\simdata\\carspecs\\", de ? "D:\\simdata\\gdash\\" : "D:\\simdata\\dash\\", "D:\\simdata\\misc\\",
        de ? "D:\\frontend\\gshow\\" : "D:\\frontend\\show\\" };
    char from[MAX_PATH], to[MAX_PATH], paths[18][80] = { 0 };
    CreateDirectoryA(root, NULL);
    snprintf(to, MAX_PATH, "%s\\NFS", root);
    CreateDirectoryA(to, NULL);
    snprintf(from, MAX_PATH, "%s\\DOS4GW.EXE", disc);
    snprintf(to, MAX_PATH, "%s\\NFS\\DOS4GW.EXE", root);
    CopyFileA(from, to, TRUE);
    snprintf(from, MAX_PATH, "%s\\GAMEDATA", disc);
    snprintf(to, MAX_PATH, "%s\\NFS\\GAMEDATA", root);
    copy_tree(from, to);                       /* never over a file that is there */
    snprintf(to, MAX_PATH, "%s\\NFS\\GAMEDATA\\SAVEGAME", root);
    CreateDirectoryA(to, NULL);
    snprintf(to, MAX_PATH, "%s\\NFS\\GAMEDATA\\CONFIG\\PATHS.DAT", root);
    for (int i = 0; i < 18; i++) strcpy(paths[i], dir[i]);
    FILE* f = fopen(to, "wb");
    if (f) { fwrite(paths, sizeof paths, 1, f); fclose(f); }
}

static DWORD WINAPI watchdog(LPVOID s) {
    Sleep((DWORD)(uintptr_t)s * 1000);
    printf("[nfs] watchdog\n");
    TerminateProcess(GetCurrentProcess(), 124);
    return 0;
}

static DWORD WINAPI game_thread(LPVOID p) {
    (void)p;
    cfg.args = prog_args;
    exit_code = dos32_run(&cfg);
    printf("[nfs] exited (%ld)\n", exit_code);
    if (!headless) present_close();
    return 0;
}

int main(int argc, char** argv) {
    const char* game = "game";
    const char* data = "data";
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);   /* the presenter's lines, in order, in a redirected log */
    present_load_settings();             /* nfs.ini; the options below override it */
    view_detail = present_ini_int("display", "detail", 1) == 2 ? 2 : 1;
    view_smooth = present_ini_int("display", "smooth", 0);
    analogue = present_ini_int("controller", "analogue", 1);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--headless")) headless = 1;
        else if (!strcmp(argv[i], "--fast")) dos32_virtual_clock = headless = 1;
        else if (!strcmp(argv[i], "--classic")) {      /* the monitor's plain pixels, whatever the ini says */
            classic = view_detail = 1;
            view_smooth = 0;
            present_title.section = "classic";     /* what is changed here is saved there: the player's settings stay */
            char* v[] = { argv[0], "--scale", "nearest", "--look", "natural" };
            for (int k = 1; k < 5; k++) present_arg(5, v, &k);
        }
        else if (present_arg(argc, argv, &i)) {}   /* --scale, --fullscreen, --gdi... */
        else if (!strcmp(argv[i], "--log")) cfg.log = 1;
        else if (!strcmp(argv[i], "--detail") && i + 1 < argc) view_detail = atoi(argv[++i]) > 1 ? 2 : 1;
        else if (!strcmp(argv[i], "--smooth") && i + 1 < argc) view_smooth = atoi(argv[++i]) != 0;
        else if (!strcmp(argv[i], "--check")) view_check = 1;
        else if (!strcmp(argv[i], "--mute")) mute = 1;
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
        else if (!strcmp(argv[i], "--game") && i + 1 < argc) game = argv[++i];
        else if (!strcmp(argv[i], "--data") && i + 1 < argc) data = argv[++i];
        else if (!strcmp(argv[i], "--watchdog") && i + 1 < argc)
            CloseHandle(CreateThread(NULL, 0, watchdog, (LPVOID)(uintptr_t)atoi(argv[++i]), 0, NULL));
        else if (!strcmp(argv[i], "--args") && i + 1 < argc) prog_args = argv[++i];
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = atof(argv[++i]);
        else if (!strcmp(argv[i], "--shot") && i + 2 < argc && nshots < 256) {
            shots[nshots].at = atof(argv[++i]);
            GetFullPathNameA(argv[++i], MAX_PATH, shots[nshots++].what, NULL);
        } else if (!strcmp(argv[i], "--keys") && i + 1 < argc) nkeys = parse_due(argv[++i], keys, nkeys, 1024);
        else if (!strcmp(argv[i], "--mailbox") && i + 1 < argc) GetFullPathNameA(argv[++i], MAX_PATH, mailbox, NULL);
        else {
            printf("usage: nfs [--game DIR] [--data DIR] [--args A] [--headless] [--fast] [--seconds S] [--watchdog S]\n"
                   "       [--shot S FILE] [--keys \"S:key,...\"] [--mailbox FILE] [--log] [--mute] [--wav FILE]\n"
                   "       [--scale MODE] [--look natural|vivid] [--fullscreen] [--windowed] [--classic] [--gdi] [--no-pad] [--detail 1|2] [--smooth 0|1]\n");
            return 1;
        }
    }
    static char root[MAX_PATH], src[MAX_PATH], disc[MAX_PATH], probe[MAX_PATH];
    GetFullPathNameA(data, MAX_PATH, root, NULL);
    GetFullPathNameA(game, MAX_PATH, src, NULL);
    snprintf(disc, MAX_PATH, "%s\\cd", src);
    snprintf(probe, MAX_PATH, "%s\\SIMDATA\\TRACKFAM", disc);
    if (GetFileAttributesA(probe) == INVALID_FILE_ATTRIBUTES) {
        printf("The Need for Speed recomp: no %s. Run Setup.cmd, or tools\\unpack.py with your CD.\n", probe);
        return 1;
    }
    install(disc, root);
    cfg.root = root;
    cfg.cd = disc;
    cfg.cwd = "\\NFS";
    int sb16 = strstr(prog_args, "SB16") != NULL;
    cfg.env = sb16 ? "BLASTER=A220 I5 D1 H5 T6" : "BLASTER=A220 I5 D1 T4";
    cfg.progname = "C:\\NFS\\TNFS.EXE";
    cfg.image = recomp_image;
    cfg.image_base = recomp_image_base;
    cfg.image_size = recomp_image_size;
    cfg.entry = recomp_entry_va;
    cfg.stack = recomp_image_stack;
    InitializeCriticalSection(&pic_lock);
    dos32_joystick(0, 0, 0, 0, 0);       /* an empty port: with no answer at all the game asks to calibrate one */
    dos32_on_retrace = take_picture;
    dos32_on_poll = on_poll;             /* sb_init's goes in front of it */
    QueryPerformanceFrequency(&qpf);
    QueryPerformanceCounter(&qp0);
    printf("The Need for Speed recomp: %s as C:\\, %s as D:\\\n", root, disc);

    if (getenv("PCRECOMP_MUTE") && atoi(getenv("PCRECOMP_MUTE"))) mute = 1;
    audio_init(headless || mute);        /* a sound device unless headless or muted */
    if (sb16) sb16_init(0x220, 5, 1, 5); else sb_init(0x220, 5, 1);
    if (!dos32_virtual_clock) audio_pump(wav);   /* without one, the mix at the clock's pace (and --wav) */

    if (!dos32_virtual_clock && (mailbox[0] || nkeys || nshots || seconds > 0)) CloseHandle(CreateThread(NULL, 0, script_thread, NULL, 0, NULL));
    HANDLE t = CreateThread(NULL, 256u << 20, game_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (headless) { WaitForSingleObject(t, INFINITE); return (int)exit_code; }
    present_pad_joystick = on_pad;
    present_pad_keys(PAD_KEYS);
    present_run();                       /* until the window closes, or the game ends */
    dos32_quit = 1;
    WaitForSingleObject(t, 5000);
    return (int)exit_code;
}
