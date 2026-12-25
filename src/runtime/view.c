/*
 * More pixels in a race: the game's own drawing, at twice its 640x480.
 *
 * A race's picture is drawn into a buffer in memory (0x4EB334), 640x480 (or 320x200), then copied to the
 * screen through the dashboard's mask, and the dials and panels are drawn over it. The size of the world in
 * it is a record of ten numbers per view (centre, focal width and height, rectangle): the road, cars, signs and
 * trees all go through it. So for the world alone, between 0x45A059 (which projects the road) and the end
 * of 0x45AC11 (which draws everything standing in it), the record is doubled and the buffer is one of
 * ours. The sky and hills are pictures without more detail: they are drawn as ever and doubled. Every second pixel
 * then goes into the game's own buffer, and the game carries on as if it had drawn that.
 *
 * What the window shows is put together when the frame is done: a pixel of the game's screen which is still the
 * world's is shown as the four it came from, any other (dashboard, dials, panels, text) as itself.
 *
 * And smoother: the race moves 30 times a second and is drawn once each time. With view_smooth the frame shows
 * the cars and the camera half way from their last places, and a sixtieth of a second later, while the game waits for
 * its next step, it is drawn again with them where they are. The places are put back after each drawing.
 *
 * Neither touches what the race goes by: view_check draws every frame both ways and
 * lists the program's memory that comes out different (docs/testing.md).
 */
#include <stdio.h>
#include <string.h>
#include <windows.h>

#include "recomp_types.h"
#include "dos32.h"
#include "view.h"

extern uint32_t g_eax, g_edx, g_esp;

int view_detail = 1, view_smooth, view_check;

#define BUFFER   0x4EB334      /* the race's picture: a shape */
#define SCREEN_W 0x5486E8
#define SCREEN_H 0x5486EC
#define VIEWER   0x5486A8      /* the camera */
#define VIEW     0x5486B0      /* +0 field of view, +14h table of 1/z, +1Ch the record */
#define SHAKE_X  0x5349B4
#define SHAKE_Y  0x5349B8
#define PALETTE  0x5624A8      /* what the game last set, 0x00BBGGRR */
enum { SHAPE_LINES = 0x28, SHAPE_PIXELS = 0x2C, NTAB = 1024 };
enum { R_CX = 2, R_CY, R_FW, R_FH, R_X, R_Y, R_W, R_H, R_N };

static int32_t rd(uint32_t a) { return *(int32_t*)dos32_mem(a); }
static void wr(uint32_t a, int32_t v) { *(int32_t*)dos32_mem(a) = v; }

static uint32_t big, big_px, big_tab, own_buffer, own_tab, view, rec;   /* guest addresses */
static int32_t own_rec[R_N], own_shake[2];
static int k = 1, in_big;                         /* this frame's factor */
static uint8_t hi[VIEW_H][VIEW_W], lo[VIEW_H / 2][VIEW_W / 2];   /* the finished world: ours, and what the game got */
static int hx, hy, hw, hh, fresh;                 /* its rectangle, in the game's pixels */

static uint8_t* row(uint32_t shape, int y) {
    return dos32_mem((uint32_t)(rd(shape + SHAPE_PIXELS) + rd((uint32_t)rd(shape + SHAPE_LINES) + 4 * y)));
}

/* A shape of our own, as the game's library makes them (0x480B20). */
static uint32_t room;
void nfs_start(void (*lifted)(void)) {            /* the program's entry: soon it takes all the memory there is */
    room = dos32_heap_alloc(0x1000 + 4 * VIEW_H + 4 * NTAB + 0x10 + VIEW_W * VIEW_H);
    lifted();
}
static int make_big(void) {
    if (big) return 1;
    uint32_t p = room;
    if (!p) return 0;
    uint32_t lines = p + 0x1000;
    big_tab = lines + 4 * VIEW_H;
    big_px = big_tab + 4 * NTAB;
    memcpy(dos32_mem(p), dos32_mem((uint32_t)rd(BUFFER)), 0x30);
    for (int y = 0; y < VIEW_H; y++) wr(lines + 4 * y, 0x10 + y * VIEW_W);
    memcpy(dos32_mem(big_px), dos32_mem((uint32_t)rd((uint32_t)rd(BUFFER) + SHAPE_PIXELS)), 0x10);
    wr(p + 0x20, VIEW_W);
    wr(p + SHAPE_LINES, (int32_t)lines);
    wr(p + SHAPE_PIXELS, (int32_t)big_px);
    big = p;
    return 1;
}

static void projection(void) {                    /* 0x433236: the view's record into the library's globals */
    g_eax = (uint32_t)rd(VIEWER); g_edx = 0;
    dos32_call(0x433236, 0, NULL);
}

static void target(uint32_t shape) {              /* draw into it, clipped to the record's rectangle */
    dos32_call(0x4AE660, 1, &shape);
    uint32_t c[4];
    c[0] = (uint32_t)rd(rec + 4 * R_X); c[1] = c[0] + (uint32_t)rd(rec + 4 * R_W);
    c[2] = (uint32_t)rd(rec + 4 * R_Y); c[3] = c[2] + (uint32_t)rd(rec + 4 * R_H);
    dos32_call(0x4AE83C, 4, c);
}

static void enter(void) {
    view = (uint32_t)rd(VIEW); rec = (uint32_t)rd(view + 0x1C); own_tab = (uint32_t)rd(view + 0x14);
    for (int i = R_CX; i < R_N; i++) { own_rec[i] = rd(rec + 4 * i); wr(rec + 4 * i, own_rec[i] * k); }
    own_shake[0] = rd(SHAKE_X); own_shake[1] = rd(SHAKE_Y);
    wr(SHAKE_X, own_shake[0] * k); wr(SHAKE_Y, own_shake[1] * k);
    for (int i = 0; i < NTAB; i++) wr(big_tab + 4 * i, rd(own_tab + 4 * i) * k);
    wr(view + 0x14, (int32_t)big_tab);
    projection();
    in_big = 1;
}

static void leave(void) {
    for (int i = R_CX; i < R_N; i++) wr(rec + 4 * i, own_rec[i]);
    wr(SHAKE_X, own_shake[0]); wr(SHAKE_Y, own_shake[1]);
    wr(view + 0x14, (int32_t)own_tab);
    projection();
    in_big = 0;
}

void nfs_road(void (*lifted)(void)) {             /* 0x45A059: the road's corners */
    k = 1;
    if (view_detail > 1 && rd(SCREEN_W) * view_detail <= VIEW_W && rd(SCREEN_H) * view_detail <= VIEW_H && make_big())
        k = view_detail;
    if (k == 1) { lifted(); return; }
    enter();
    lifted();
    leave();
}

void nfs_world(void (*lifted)(void)) {            /* 0x45AC11: the world, back to front, over the sky */
    if (k == 1) { fresh = 0; lifted(); return; }
    uint32_t a = g_eax, d = g_edx;
    own_buffer = (uint32_t)rd(BUFFER);
    enter();
    int x0 = own_rec[R_X], y0 = own_rec[R_Y], w = own_rec[R_W], h = own_rec[R_H];
    wr(big, rd(SCREEN_W) * k); wr(big + 4, rd(SCREEN_H) * k);
    target(big);
    wr(BUFFER, (int32_t)big);
    for (int y = y0; y < y0 + h; y++) {
        const uint8_t* s = row(own_buffer, y) + x0;
        uint8_t* t = row(big, y * k) + x0 * k;
        for (int x = 0; x < w; x++) memset(t + x * k, s[x], (size_t)k);
        for (int j = 1; j < k; j++) memcpy(row(big, y * k + j) + x0 * k, t, (size_t)(w * k));
    }
    g_eax = a; g_edx = d;
    lifted();
    leave();
    wr(BUFFER, (int32_t)own_buffer);
    target(own_buffer);
    for (int y = y0; y < y0 + h; y++) {
        const uint8_t* s = row(big, y * k) + x0 * k;
        uint8_t* t = row(own_buffer, y) + x0;
        for (int x = 0; x < w; x++) t[x] = s[x * k];
        memcpy(lo[y - y0], t, (size_t)w);
        for (int j = 0; j < k; j++) memcpy(hi[(y - y0) * k + j], row(big, y * k + j) + x0 * k, (size_t)(w * k));
    }
    hx = x0; hy = y0; hw = w; hh = h; fresh = 1;
}

/* 0x48F430, 0x48FB90 and 0x4A6C70 fill a road or car face from their tables of 768 lines each. In our higher picture
 * what lies below that is done as a second face, 480 lines higher, on rows which start 480 lines lower. */
#define CLIP_Y0 0x4F4AF4
#define CLIP_Y1 0x4F4AFC
#define ROWS    0x4F4B10
void nfs_face(void (*lifted)(void)) {             /* cdecl: texture, its corners, the face's four (x, y) */
    enum { LINES = 768, UP = 480 };
    int32_t y0 = rd(CLIP_Y0), y1 = rd(CLIP_Y1), rows = rd(ROWS), own[8];
    if (!in_big || y1 <= LINES) { lifted(); return; }
    uint32_t sp = g_esp, ret = (uint32_t)rd(sp), xy = (uint32_t)rd(sp + 12);
    memcpy(own, dos32_mem(xy), sizeof own);
    if (y0 < LINES) {
        wr(CLIP_Y1, LINES);
        lifted();
        g_esp = sp; wr(sp, (int32_t)ret);
    }
    for (int i = 1; i < 8; i += 2) wr(xy + 4 * i, own[i] - UP);
    wr(CLIP_Y0, (y0 > LINES ? y0 : LINES) - UP); wr(CLIP_Y1, y1 - UP); wr(ROWS, rows + 4 * UP);
    lifted();
    memcpy(dos32_mem(xy), own, sizeof own);
    wr(CLIP_Y0, y0); wr(CLIP_Y1, y1); wr(ROWS, rows);
}

/* ---- between two steps --------------------------------------------------------- */

#define CARS   0x543BA0
#define NCARS  0x5570B7
#define CAMERA 0x5348DC
#define MODE   0x4ED8E0        /* 1: a race (2 and 3 are replays) */
#define LOOP   0x430DA4        /* the race's main loop */
#define FRAME  0x45C7BB
enum { MAXCARS = 16, CAR_N = 0x48 / 4, CAM_N = 0x68 / 4, FAR_ = 20 << 16 };   /* 20 m in a step: put there, not driven */
typedef struct { uint32_t at[MAXCARS]; int n; int32_t car[MAXCARS][CAR_N], cam[CAM_N]; } places;
static places was, now;
static int again;
static double due;

static void look(places* p) {
    p->n = rd(NCARS) < MAXCARS ? rd(NCARS) : MAXCARS;
    for (int i = 0; i < p->n; i++) {
        p->at[i] = (uint32_t)rd(CARS + 4 * i);
        if (p->at[i]) memcpy(p->car[i], dos32_mem(p->at[i]), sizeof p->car[i]);
    }
    memcpy(p->cam, dos32_mem(CAMERA), sizeof p->cam);
}
static void put(const places* p) {
    for (int i = 0; i < p->n; i++) if (p->at[i]) memcpy(dos32_mem(p->at[i]), p->car[i], sizeof p->car[i]);
    memcpy(dos32_mem(CAMERA), p->cam, sizeof p->cam);
}
static int near_(const int32_t* a, const int32_t* b) {
    for (int i = 0; i < 3; i++) { int64_t d = (int64_t)a[i] - b[i]; if (d > FAR_ || d < -FAR_) return 0; }
    return 1;
}
static int32_t half(int32_t a, int32_t b) { return (int32_t)(((int64_t)a + b) >> 1); }
static int32_t half_turn(int32_t a, int32_t b) {      /* angles: 24 bits, some of them signed */
    int32_t d = (int32_t)((uint32_t)(b - a) << 8) >> 8;
    int32_t m = b - d / 2;
    return m < 0 && a >= 0 && b >= 0 ? m + (1 << 24) : m;
}
/* A car: place at +0, angles at +10h, its matrix at +24h. The camera: +0 which one, places at +10h and +1Ch, an
 * offset at +28h, angles from +40h on. */
static void halfway(const places* a, const places* b, places* m) {
    *m = *b;
    for (int i = 0; i < b->n; i++) {
        if (i >= a->n || !b->at[i] || a->at[i] != b->at[i] || !near_(a->car[i], b->car[i])) continue;
        for (int j = 0; j < CAR_N; j++)
            if (j < 3 || j >= 9) m->car[i][j] = half(a->car[i][j], b->car[i][j]);
            else if (j >= 4 && j < 7) m->car[i][j] = half_turn(a->car[i][j], b->car[i][j]);
    }
    for (int j = 4; j < 14; j++) m->cam[j] = half(a->cam[j], b->cam[j]);
    for (int j = 16; j < 22; j++) m->cam[j] = half_turn(a->cam[j], b->cam[j]);
}

/* What a drawing moves on by itself: smoke and skid marks (0x54FF00-0x555000, their count at 0x4ED9BC), and the count
 * of pictures by which the game sets its own detail (0x4ED8B5, 8 bytes). A step's second drawing leaves them. */
static void lasting(int put) {
    static const uint32_t at[][2] = { { 0x54FF00, 0x5100 }, { 0x4ED9BC, 4 }, { 0x4ED8B5, 8 } };
    static uint8_t was_[3][0x5100];
    for (int i = 0; i < 3; i++) if (put) memcpy(dos32_mem(at[i][0]), was_[i], at[i][1]); else memcpy(was_[i], dos32_mem(at[i][0]), at[i][1]);
}

/* A test. The drawing is done the other way, its marks on the program's memory noted and taken back, and done again
 * as the game does it: what then differs is what the other way leaves behind that the game's own doesn't. */
enum { DATA = 0x4E0000, DATA_N = 0x8D000, CAR_ALL = 0x600, ALL = DATA_N + MAXCARS * CAR_ALL };
static uint8_t before[ALL], other[ALL], after[ALL], seen[ALL];
static const uint32_t interrupts[][2] = {           /* theirs, whatever is drawn: the clock, the keys, the sound */
    { 0x4E8CC0, 8 }, { 0x4F3F80, 0x160 }, { 0x4F80B8, 4 }, { 0x518000, 0x2000 }, { 0x522C00, 0x2600 }, { 0x533810, 0x20 } };
static uint8_t* part(int i, int* n) {               /* the data, then each car */
    uint32_t car = i ? (uint32_t)rd(CARS + 4 * (i - 1)) : 0;
    *n = i ? CAR_ALL : DATA_N;
    return !i ? dos32_mem(DATA) : car && i <= rd(NCARS) ? dos32_mem(car) : NULL;
}
static void save(uint8_t* to) {
    for (int i = 0, n; i <= MAXCARS; i++) { uint8_t* m = part(i, &n); if (m) memcpy(to, m, (size_t)n); to += n; }
}
static void restore(uint8_t* from) {
    for (int i = 0; i < 6; i++) memcpy(from + interrupts[i][0] - DATA, dos32_mem(interrupts[i][0]), interrupts[i][1]);
    for (int i = 0, n; i <= MAXCARS; i++) { uint8_t* m = part(i, &n); if (m) memcpy(m, from, (size_t)n); from += n; }
}
static void compare(void) {
    save(after);
    for (uint32_t a = g_esp - 0x8000 - DATA, i = 0; i < 0x8000; i++) if (a + i < DATA_N) seen[a + i] = 1;      /* the stack */
    for (int i = 0; i < 6; i++) memset(seen + interrupts[i][0] - DATA, 1, interrupts[i][1]);
    for (int i = 0; i < ALL; i += 4) {
        int j = i;
        for (; j < ALL && !seen[j] && memcmp(other + j, after + j, 4); j += 4) seen[j] = 1;
        if (j == i) continue;
        if (i < DATA_N) printf("[check] %06X-%06X\n", DATA + i, DATA + j - 1);
        else printf("[check] car %d +%03X-%03X\n", (i - DATA_N) / CAR_ALL, (i - DATA_N) % CAR_ALL, (j - DATA_N - 1) % CAR_ALL);
        i = j;
    }
}

static void frame(void (*lifted)(void), double t) {
    due = 0;
    if (!view_smooth || rd(MODE) != 1) { was.n = 0; lifted(); return; }
    look(&now);
    int ok = was.n && was.cam[0] == now.cam[0] && near_(was.cam + 4, now.cam + 4) && !rd(0x533848) && !rd(0x5486D4);
    if (ok) {
        places mid;
        halfway(&was, &now, &mid);
        put(&mid);
        lifted();
        put(&now);
        due = t + 1 / 60.0;
    } else lifted();
    was = now;
}
void view_race_frame(void (*lifted)(void), double t) {      /* 0x45C7BB */
    if (again) { lifted(); return; }
    if (!view_check || rd(MODE) != 1) { frame(lifted, t); return; }
    uint32_t sp = g_esp, ret = (uint32_t)rd(sp);
    save(before);
    frame(lifted, t);
    if (due) { g_esp = sp; wr(sp, (int32_t)ret); lasting(0); lifted(); lasting(1); }
    save(other); restore(before);
    g_esp = sp; wr(sp, (int32_t)ret);
    int d = view_detail; view_detail = 1; due = 0;
    lifted();
    view_detail = d;
    compare();
}

void view_idle(double t) {      /* from dos32_on_poll */
    extern uint32_t g_cur_func;
    if (!due || t < due || g_cur_func != LOOP) return;
    due = 0;
    again = 1;
    lasting(0);
    dos32_call(FRAME, 0, NULL);
    lasting(1);
    again = 0;
}

/* The game's picture, w x h, with the world's own pixels put in: the factor, or 1 if there are none.
 * To be asked when a frame is done, on the game's thread. */
int view_compose(const uint32_t* pic, int w, int h, uint32_t* out) {
    int same = 0;
    if (!fresh || k == 1 || w != rd(SCREEN_W) || h != rd(SCREEN_H)) return 1;
    uint32_t pal[256];
    for (int i = 0; i < 256; i++) {               /* as dos32_frame makes it of the card's six bits */
        uint32_t p = (uint32_t)rd(PALETTE + 4 * i), r = p >> 2 & 63, g = p >> 10 & 63, b = p >> 18 & 63;
        pal[i] = (r << 18 | (r >> 4) << 16) | (g << 10 | (g >> 4) << 8) | (b << 2 | b >> 4);
    }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint32_t p = pic[y * w + x];
            int u = x - hx, v = y - hy, world = u >= 0 && v >= 0 && u < hw && v < hh && pal[lo[v][u]] == p;
            same += world;
            for (int j = 0; j < k; j++)
                for (int i = 0; i < k; i++) out[(y * k + j) * w * k + x * k + i] = world ? pal[hi[v * k + j][u * k + i]] : p;
        }
    if (same * 10 < hw * hh * 3) { fresh = 0; return 1; }   /* another screen by now (the dashboard hides half of the world at most) */
    return k;
}
