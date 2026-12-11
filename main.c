/*
 * SUPER STRIKER 98  -  Futbol estilo ISS para PlayStation 1
 * PSn00bSDK, C, un solo archivo, sin dependencias externas.
 * 1 jugador (P1 vs CPU) o 2 jugadores (P1 vs P2). 11 vs 11.
 *
 * CONTROLES (sin balon)  : Cruceta mover | R1 correr | X cambiar jugador
 *                          O barrida | CUADRADO presionar
 * CONTROLES (con balon)  : Cruceta mover | R1 correr | X pase
 *                          TRIANGULO pase largo | O (mantener) disparo
 * START pausa | SELECT (en pausa) volver al menu
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <psxgpu.h>
#include <psxgte.h>
#include <psxpad.h>
#include <psxapi.h>
#include <inline_c.h>

/* ------------------------------------------------------------------ */
/* Constantes                                                         */
/* ------------------------------------------------------------------ */
#define OT_LEN   256
#define BUF_LEN  48000

#define PX   900      /* mitad del largo de la cancha (unidades) */
#define PZ   440      /* mitad del ancho */
#define GW   72       /* mitad del ancho del arco */
#define GH   46       /* alto del arco */
#define PH   62       /* alto de jugador */

#define CAM_TILT  440
#define CAM_DIST  1100
#define CAM_TY    0

#define RUN   36
#define SPR   48
#define CRUN  33
#define CSPR  43
#define GKSP  44

enum { ST_MENU, ST_PLAY, ST_PAUSE, ST_GOAL, ST_HALF, ST_END };

/* ------------------------------------------------------------------ */
/* Utilidades                                                         */
/* ------------------------------------------------------------------ */
static uint32_t seed = 12345;
static int rnd(void) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 16) & 0x7fff); }
static int iabs(int v) { return v < 0 ? -v : v; }
static int sgn(int v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); }
static int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
static int isqrt(int n) {
    int r = 0, b = 1 << 28;
    if (n <= 0) return 0;
    while (b > n) b >>= 2;
    while (b) {
        if (n >= r + b) { n -= r + b; r = (r >> 1) + b; } else r >>= 1;
        b >>= 2;
    }
    return r;
}

/* ------------------------------------------------------------------ */
/* Render: doble buffer + OT                                          */
/* ------------------------------------------------------------------ */
typedef struct {
    DISPENV  disp;
    DRAWENV  draw;
    uint32_t ot[OT_LEN];
    uint8_t  buf[BUF_LEN];
} RB;

static RB      rb[2];
static int     rbi = 0;
static uint32_t *ot;
static uint8_t  *pp, *pend;

static void *palloc(int n) {
    void *r;
    if (pp + n > pend) return 0;
    r = pp; pp += n; return r;
}

static void gfx_init(void) {
    ResetGraph(0);
    SetDefDrawEnv(&rb[0].draw, 0, 0, 320, 240);
    SetDefDispEnv(&rb[0].disp, 0, 240, 320, 240);
    SetDefDrawEnv(&rb[1].draw, 0, 240, 320, 240);
    SetDefDispEnv(&rb[1].disp, 0, 0, 320, 240);
    setRGB0(&rb[0].draw, 18, 70, 24);
    setRGB0(&rb[1].draw, 18, 70, 24);
    rb[0].draw.isbg = 1; rb[1].draw.isbg = 1;
    rbi = 0;
    ot = rb[0].ot; pp = rb[0].buf; pend = rb[0].buf + BUF_LEN;
    ClearOTagR(ot, OT_LEN);
    SetDispMask(1);
}

static void gfx_flip(void) {
    DrawSync(0);
    VSync(0);
    PutDispEnv(&rb[rbi].disp);
    DrawOTagEnv(&rb[rbi].ot[OT_LEN - 1], &rb[rbi].draw);
    rbi ^= 1;
    ot = rb[rbi].ot; pp = rb[rbi].buf; pend = rb[rbi].buf + BUF_LEN;
    ClearOTagR(ot, OT_LEN);
}

static void fquad(int slot, int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3,
                  int r, int g, int b) {
    POLY_F4 *p = (POLY_F4 *)palloc(sizeof(POLY_F4));
    if (!p) return;
    setPolyF4(p);
    setXY4(p, x0, y0, x1, y1, x2, y2, x3, y3);
    setRGB0(p, r, g, b);
    addPrim(&ot[slot], p);
}

static void rect(int slot, int x, int y, int w, int h, int r, int g, int b, int semi) {
    TILE *t;
    if (w <= 0 || h <= 0) return;
    t = (TILE *)palloc(sizeof(TILE));
    if (!t) return;
    setTile(t);
    setXY0(t, x, y);
    setWH(t, w, h);
    setRGB0(t, r, g, b);
    if (semi) setSemiTrans(t, 1);
    addPrim(&ot[slot], t);
}

/* ------------------------------------------------------------------ */
/* Fuente bitmap 8x8 propia (subida a VRAM como textura 4bpp)         */
/* ------------------------------------------------------------------ */
static const uint8_t FONT[44][8] = {
    {0,0,0,0,0,0,0,0},
    {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0},{0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0},
    {0x3C,0x66,0x06,0x0C,0x18,0x30,0x7E,0},{0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0},
    {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0},{0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0},
    {0x1C,0x30,0x60,0x7C,0x66,0x66,0x3C,0},{0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0},
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0},{0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0},
    {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0},{0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0},
    {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0},{0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0},
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0},{0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0},
    {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0},{0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0},
    {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0},{0x1E,0x0C,0x0C,0x0C,0x0C,0x6C,0x38,0},
    {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0},{0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0},
    {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0},{0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0},
    {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0},{0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0},
    {0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0},{0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0},
    {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0},{0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0},
    {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0},{0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0},
    {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0},{0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0},
    {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0},{0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0},
    {0,0x18,0x18,0,0x18,0x18,0,0},       /* : */
    {0,0,0,0x7E,0,0,0,0},                /* - */
    {0x18,0x18,0x18,0x18,0x18,0,0x18,0}, /* ! */
    {0,0,0,0,0,0x18,0x18,0},             /* . */
    {0x02,0x06,0x0C,0x18,0x30,0x60,0x40,0}, /* / */
    {0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0}, /* > */
    {0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0}  /* < */
};

static uint16_t fontbuf[24 * 32] __attribute__((aligned(4)));
static uint16_t fontclut[16] __attribute__((aligned(4)));
static uint16_t font_tpage, font_clut;

static void font_init(void) {
    int g, x, y;
    RECT r;
    memset(fontbuf, 0, sizeof(fontbuf));
    memset(fontclut, 0, sizeof(fontclut));
    for (g = 0; g < 44; g++) {
        int gx = g % 16, gy = g / 16;
        for (y = 0; y < 8; y++) {
            uint8_t row = FONT[g][y];
            for (x = 0; x < 8; x++) {
                if (row & (0x80 >> x)) {
                    int tx = gx * 8 + x, ty = gy * 8 + y;
                    fontbuf[ty * 32 + (tx >> 2)] |= (uint16_t)(1 << ((tx & 3) * 4));
                }
            }
        }
    }
    fontclut[1] = 0x7FFF;
    r.x = 512; r.y = 0; r.w = 32; r.h = 24;
    LoadImage(&r, (uint32_t *)fontbuf);
    DrawSync(0);
    r.x = 512; r.y = 256; r.w = 16; r.h = 1;
    LoadImage(&r, (uint32_t *)fontclut);
    DrawSync(0);
    font_tpage = GetTPage(0, 0, 512, 0);
    font_clut = getClut(512, 256);
}

static int gidx(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c == ' ') return 0;
    if (c >= '0' && c <= '9') return 1 + (c - '0');
    if (c >= 'A' && c <= 'Z') return 11 + (c - 'A');
    switch (c) {
        case ':': return 37; case '-': return 38; case '!': return 39;
        case '.': return 40; case '/': return 41; case '>': return 42;
        case '<': return 43;
    }
    return 0;
}

static void glyph(int slot, int x, int y, int s, int gi, int r, int g, int b) {
    POLY_FT4 *p = (POLY_FT4 *)palloc(sizeof(POLY_FT4));
    int u = (gi % 16) * 8, v = (gi / 16) * 8;
    if (!p) return;
    setPolyFT4(p);
    setXY4(p, x, y, x + s, y, x, y + s, x + s, y + s);
    setUVWH(p, u, v, 8, 8);
    setRGB0(p, r >> 1, g >> 1, b >> 1);
    p->tpage = font_tpage;
    p->clut = font_clut;
    addPrim(&ot[slot], p);
}

static void text_layer(int x, int y, const char *s, int sc, int r, int g, int b) {
    int cx = x, gi;
    for (; *s; s++) {
        gi = gidx(*s);
        if (gi) glyph(0, cx, y, sc, gi, r, g, b);
        cx += sc;
    }
}

/* texto normal con sombra oscura */
static void text(int x, int y, const char *s, int sc, int r, int g, int b) {
    text_layer(x, y, s, sc, r, g, b);
    text_layer(x + (sc >= 16 ? 2 : 1), y + (sc >= 16 ? 2 : 1), s, sc, 0, 0, 0);
}

/* logo grande con relieve */
static void text_logo(int x, int y, const char *s, int sc, int r, int g, int b) {
    text_layer(x, y, s, sc, r, g, b);
    text_layer(x - 1, y - 1, s, sc, 255, 255, 220);
    text_layer(x + 2, y + 2, s, sc, 150, 60, 0);
    text_layer(x + 4, y + 4, s, sc, 0, 0, 0);
}

static int cat(char *d, int n, const char *s) { while (*s) d[n++] = *s++; d[n] = 0; return n; }
static int catn(char *d, int n, int v) {
    char t[12]; int k = 0;
    if (v < 0) { d[n++] = '-'; v = -v; }
    if (v == 0) t[k++] = '0';
    while (v > 0) { t[k++] = (char)('0' + v % 10); v /= 10; }
    while (k > 0) d[n++] = t[--k];
    d[n] = 0; return n;
}
static int cat2(char *d, int n, int v) { d[n++] = (char)('0' + (v / 10) % 10); d[n++] = (char)('0' + v % 10); d[n] = 0; return n; }

/* ------------------------------------------------------------------ */
/* Mandos                                                             */
/* ------------------------------------------------------------------ */
typedef struct { unsigned btn, prev, press; } Pad;
static Pad pads[2];
static uint8_t pad_buff[2][34];

static void pads_init(void) {
    InitPAD(pad_buff[0], 34, pad_buff[1], 34);
    StartPAD();
    ChangeClearPAD(0);
}

static void pads_read(void) {
    int i;
    for (i = 0; i < 2; i++) {
        PADTYPE *p = (PADTYPE *)pad_buff[i];
        unsigned b = 0;
        if (p->stat == 0) b = (unsigned)(~p->btn) & 0xFFFFu;
        pads[i].press = b & ~pads[i].prev;
        pads[i].prev = b;
        pads[i].btn = b;
    }
}

/* ------------------------------------------------------------------ */
/* Estado del partido                                                 */
/* ------------------------------------------------------------------ */
typedef struct { int x, z, fx, fz, anim, mv, slide, cool, pw; } Player;

static Player pl[22];
static int bx, bz, by, bvx, bvz, bvy;       /* subunidades (1/16 unidad) */
static int owner = -1, lastteam = 0, lastkick = -1, kickwait = 0, shield = 0;
static int atk[2] = { 1, -1 };
static int score[2];
static int ctrl[2] = { 9, 20 };
static int chaser[2];
static int humans = 0;
static int state = ST_MENU, stimer = 0, frames = 0, matchlen = 4 * 3600, half = 0, concede = 0, scorer = 0;
static int msel = 0, dur = 2;
static const int MINS[4] = { 1, 2, 3, 4 };

static const short FMX[11] = { -870, -600, -600, -600, -600, -320, -320, -320, -320, -110, -110 };
static const short FMZ[11] = { 0, -300, -100, 100, 300, -300, -100, 100, 300, -90, 90 };

static const uint8_t SHIRT[2][3] = { { 250, 215, 20 }, { 205, 25, 35 } };
static const uint8_t SHORTS[2][3] = { { 20, 60, 190 }, { 240, 240, 240 } };
static const uint8_t GKC[2][3] = { { 40, 170, 60 }, { 70, 70, 85 } };
static const char *TAB[2] = { "BRA", "ESP" };

static int dist_pp(const Player *a, const Player *b) {
    int dx = (a->x - b->x) >> 4, dz = (a->z - b->z) >> 4;
    return isqrt(dx * dx + dz * dz);
}
static int dist_ball(const Player *a) {
    int dx = (a->x - bx) >> 4, dz = (a->z - bz) >> 4;
    return isqrt(dx * dx + dz * dz);
}

static void kickoff(int t) {
    int i, k, tm;
    for (i = 0; i < 22; i++) {
        Player *p = &pl[i];
        tm = i / 11; k = i % 11;
        p->x = FMX[k] * atk[tm] * 16;
        p->z = FMZ[k] * atk[tm] * 16;
        p->fx = atk[tm]; p->fz = 0;
        p->anim = 0; p->mv = 0; p->slide = 0; p->cool = 0; p->pw = 0;
    }
    pl[t * 11 + 9].x = -atk[t] * 12 * 16;
    pl[t * 11 + 9].z = 0;
    owner = t * 11 + 9;
    bvx = bvz = bvy = 0; by = 0;
    shield = 50; lastteam = t; lastkick = -1; kickwait = 0;
    ctrl[t] = owner;
    ctrl[1 - t] = (1 - t) * 11 + 9;
    bx = pl[owner].x + pl[owner].fx * 160;
    bz = pl[owner].z;
}

static void start_match(void) {
    score[0] = score[1] = 0;
    atk[0] = 1; atk[1] = -1;
    half = 0; frames = 0;
    matchlen = MINS[dur] * 2 * 1800;   /* minutos "reales" del partido completo */
    state = ST_PLAY;
    kickoff(0);
}

static void go_menu(void) {
    humans = 0; state = ST_MENU;
    atk[0] = 1; atk[1] = -1;
    score[0] = score[1] = 0;
    kickoff(0);
}

/* ------------------------------------------------------------------ */
/* Acciones                                                           */
/* ------------------------------------------------------------------ */
static void release(int idx) {
    owner = -1; lastteam = idx / 11; lastkick = idx; kickwait = 14;
    pl[idx].cool = 10;
}

static void move_p(Player *p, int dx, int dz, int spd) {
    if (dx || dz) {
        if (dx && dz) spd = (spd * 181) >> 8;
        p->x += dx * spd; p->z += dz * spd;
        p->fx = dx; p->fz = dz;
        p->mv = 1; p->anim++;
    }
    p->x = clampi(p->x, -(PX - 6) * 16, (PX - 6) * 16);
    p->z = clampi(p->z, -(PZ - 4) * 16, (PZ - 4) * 16);
}

static void goto_p(Player *p, int tx, int tz, int spd) {
    int dx = tx - p->x, dz = tz - p->z, th = 10 * 16;
    int sx = dx > th ? 1 : (dx < -th ? -1 : 0);
    int sz = dz > th ? 1 : (dz < -th ? -1 : 0);
    move_p(p, sx, sz, spd);
}

static void do_pass(int idx, int lob) {
    Player *p = &pl[idx];
    int t = idx / 11, j, best = -1, bs = -100000;
    int px = p->x >> 4, pz = p->z >> 4, tx, tz, d, sp;
    for (j = t * 11; j < t * 11 + 11; j++) {
        int dx, dz, dd, dot, sc;
        if (j == idx) continue;
        dx = (pl[j].x >> 4) - px; dz = (pl[j].z >> 4) - pz;
        dd = isqrt(dx * dx + dz * dz);
        if (dd < 60 || dd > 800) continue;
        dot = dx * p->fx + dz * p->fz;
        if (dot <= 0) continue;
        sc = dot * 100 / dd - dd / 6;
        if (sc > bs) { bs = sc; best = j; }
    }
    if (best >= 0) {
        tx = (pl[best].x >> 4) - px + pl[best].fx * pl[best].mv * 25;
        tz = (pl[best].z >> 4) - pz + pl[best].fz * pl[best].mv * 25;
    } else {
        tx = p->fx * 300; tz = p->fz * 300;
    }
    d = isqrt(tx * tx + tz * tz);
    if (d < 1) d = 1;
    if (lob) {
        bvx = tx * 16 / 36; bvz = tz * 16 / 36; bvy = 90;
    } else {
        sp = clampi(d * 9 / 256 + 4, 5, 14);
        bvx = tx * sp * 16 / d; bvz = tz * sp * 16 / d; bvy = 0;
    }
    release(idx);
    if (best >= 0 && t < humans && best % 11) ctrl[t] = best;
}

static void do_shoot(int idx, int pw) {
    Player *p = &pl[idx];
    int t = idx / 11, tx, tz, d, sp, gz;
    if (p->fx * atk[t] >= 0) {
        gz = clampi((rnd() % 100) - 50 + p->fz * 15, -(GW - 14), GW - 14);
        tx = atk[t] * PX - (p->x >> 4);
        tz = gz - (p->z >> 4);
    } else {
        tx = p->fx * 300; tz = p->fz * 300;
    }
    d = isqrt(tx * tx + tz * tz);
    if (d < 1) d = 1;
    sp = 10 + pw * 12 / 60;
    bvx = tx * sp * 16 / d; bvz = tz * sp * 16 / d; bvy = 40 + pw;
    release(idx);
}

static void steal(int i) {
    if (owner >= 0) pl[owner].cool = 50;
    owner = i; lastteam = i / 11; pl[i].cool = 0;
    if (i / 11 < humans && (i % 11)) ctrl[i / 11] = i;
}

static void try_tackle(int i) {
    Player *p = &pl[i];
    if (owner < 0 || owner / 11 == i / 11 || shield > 0 || p->cool > 0) return;
    if (dist_pp(p, &pl[owner]) < 20) {
        p->cool = 35;
        if (rnd() % 100 < 32) steal(i);
    }
}

/* ------------------------------------------------------------------ */
/* IA                                                                 */
/* ------------------------------------------------------------------ */
static void cpu_attack(int i) {
    Player *p = &pl[i];
    int t = i / 11, gx = atk[t] * PX * 16, j, pressed = 0;
    int dxg = (gx - p->x) >> 4, dzg = (-p->z) >> 4;
    int dist = isqrt(dxg * dxg + dzg * dzg);
    goto_p(p, gx, p->z / 2, CRUN);
    if (p->cool > 0) return;
    if (dist < 340 && (rnd() & 7) == 0) {
        p->fx = atk[t];
        do_shoot(i, 25 + rnd() % 30);
        return;
    }
    for (j = (1 - t) * 11; j < (1 - t) * 11 + 11; j++)
        if (dist_pp(p, &pl[j]) < 55) pressed = 1;
    if ((pressed && (rnd() & 15) == 0) || (rnd() % 160) == 0) {
        do_pass(i, 0);
        p->cool = 30;
    }
}

static void cpu_home(int i, int k) {
    Player *p = &pl[i];
    int t = i / 11;
    int hx = FMX[k] * atk[t], hz = FMZ[k] * atk[t];
    int w = k <= 4 ? 25 : (k <= 8 ? 40 : 55);
    int bxu = bx >> 4, bzu = bz >> 4, tx, tz;
    tx = hx + (bxu - hx) * w / 100;
    tz = hz + (bzu - hz) * 20 / 100;
    if (owner >= 0 && owner / 11 == t && k > 4) tx += atk[t] * 120;
    tx = clampi(tx, -(PX - 80), PX - 80);
    goto_p(p, tx * 16, tz * 16, CRUN - 5);
}

static void gk_logic(int i) {
    Player *p = &pl[i];
    int t = i / 11, gxp = -atk[t] * (PX - 45) * 16, tz;
    if (owner == i) {
        p->fx = atk[t]; p->fz = 0;
        if (p->cool == 0) do_pass(i, 1);
        return;
    }
    if (owner < 0 && iabs(bx - gxp) < 260 * 16 && iabs(bz) < 260 * 16) {
        goto_p(p, bx, bz, GKSP + 6);
    } else {
        tz = clampi(bz / 2, -(GW + 10) * 16, (GW + 10) * 16);
        goto_p(p, gxp, tz, GKSP);
    }
}

static void player_ai(int i) {
    Player *p = &pl[i];
    int t = i / 11, k = i % 11;
    p->mv = 0;
    if (p->cool > 0) p->cool--;
    if (p->slide > 0) {
        p->slide--;
        move_p(p, p->fx, p->fz, 70);
        if (owner >= 0 && owner / 11 != t && shield == 0 && dist_pp(p, &pl[owner]) < 28) {
            if (rnd() % 100 < 70) steal(i);
            p->slide = 0;
        }
        return;
    }
    if (t < humans && ctrl[t] == i && state != ST_MENU) return;
    if (k == 0) { gk_logic(i); return; }
    if (owner == i) { cpu_attack(i); return; }
    if (i == chaser[t]) {
        goto_p(p, bx + bvx * 6, bz + bvz * 6, CSPR);
        try_tackle(i);
        return;
    }
    cpu_home(i, k);
}

static void update_ctrl(int t) {
    int k, i, best = -1, bd = 1 << 30, cur, d;
    if (owner >= 0 && owner / 11 == t) { if (owner % 11) ctrl[t] = owner; return; }
    for (k = 1; k < 11; k++) {
        i = t * 11 + k;
        d = dist_ball(&pl[i]);
        if (d < bd) { bd = d; best = i; }
    }
    cur = ctrl[t];
    if (cur < t * 11 || cur >= t * 11 + 11 || cur % 11 == 0) { ctrl[t] = best; return; }
    if ((pads[t].press & PAD_CROSS) || dist_ball(&pl[cur]) - bd > 40) ctrl[t] = best;
}

static void human_update(int t) {
    Pad *pd = &pads[t];
    int i = ctrl[t], dx = 0, dz = 0, spd;
    Player *p;
    if (i < t * 11 || i >= t * 11 + 11) return;
    p = &pl[i];
    if (p->slide > 0) return;
    if (pd->btn & PAD_LEFT) dx = -1;
    if (pd->btn & PAD_RIGHT) dx = 1;
    if (pd->btn & PAD_UP) dz = 1;
    if (pd->btn & PAD_DOWN) dz = -1;
    spd = (pd->btn & PAD_R1) ? SPR : RUN;
    move_p(p, dx, dz, spd);
    if (owner == i) {
        if (pd->press & PAD_CROSS) do_pass(i, 0);
        else if (pd->press & PAD_TRIANGLE) do_pass(i, 1);
        else if (pd->btn & PAD_CIRCLE) { if (p->pw < 60) p->pw++; }
        else if (p->pw > 0) { if (p->pw > 4) do_shoot(i, p->pw); p->pw = 0; }
    } else {
        p->pw = 0;
        if ((pd->press & PAD_CIRCLE) && p->cool == 0) { p->slide = 16; p->cool = 60; }
        else if (pd->press & PAD_SQUARE) try_tackle(i);
    }
}

/* ------------------------------------------------------------------ */
/* Balon, limites, goles                                              */
/* ------------------------------------------------------------------ */
static void give(int team, int x, int z, int fx, int fz, int gk) {
    int k, i, best = -1, bd = 1 << 30, d, dx, dz;
    if (gk) best = team * 11;
    else {
        for (k = 1; k < 11; k++) {
            i = team * 11 + k;
            dx = (pl[i].x >> 4) - x; dz = (pl[i].z >> 4) - z;
            d = dx * dx + dz * dz;
            if (d < bd) { bd = d; best = i; }
        }
    }
    pl[best].x = x * 16; pl[best].z = z * 16;
    pl[best].fx = fx; pl[best].fz = fz; pl[best].slide = 0; pl[best].cool = gk ? 40 : 0;
    owner = best; lastteam = team; bvx = bvz = bvy = 0; by = 0;
    shield = 45; kickwait = 0; lastkick = -1;
    if (!gk && team < humans) ctrl[team] = best;
    bx = pl[best].x + fx * 160; bz = pl[best].z + fz * 160;
}

static void on_goal(int side) {
    int def = (atk[0] == -side) ? 0 : 1;
    scorer = 1 - def; concede = def;
    score[scorer]++;
    owner = -1; bvx = bvz = bvy = 0; by = 0;
    bx = side * (PX + 30) * 16;
    bz = clampi(bz, -(GW - 8) * 16, (GW - 8) * 16);
    if (state == ST_PLAY) { state = ST_GOAL; stimer = 200; }
    else kickoff(concede);
}

static void check_bounds(void) {
    int X = bx >> 4, Z = bz >> 4, side, def;
    if (X > PX || X < -PX) {
        side = X > 0 ? 1 : -1;
        if (iabs(Z) < GW && (by >> 4) < GH) { on_goal(side); return; }
        def = (atk[0] == -side) ? 0 : 1;
        if (lastteam == def) give(1 - def, side * (PX - 12), sgn(Z) * (PZ - 12) , -side, -sgn(Z), 0);
        else give(def, side * (PX - 110), 0, -side, 0, 1);
    } else if (Z > PZ || Z < -PZ) {
        side = Z > 0 ? 1 : -1;
        give(1 - lastteam, clampi(X, -(PX - 40), PX - 40), side * (PZ - 12), 0, -side, 0);
    }
}

static void ball_update(void) {
    int i, best = -1, bd = 1 << 30, spd;
    if (kickwait > 0) kickwait--;
    if (shield > 0) shield--;
    if (owner >= 0) {
        Player *p = &pl[owner];
        bx = p->x + p->fx * 160; bz = p->z + p->fz * 160;
        by = (p->mv && (p->anim & 7) >= 4) ? 50 : 0;
        bvx = bvz = bvy = 0;
        return;
    }
    bx += bvx; bz += bvz; by += bvy;
    if (by > 0) bvy -= 5;
    else {
        by = 0;
        if (bvy < -30) bvy = -bvy / 2; else bvy = 0;
        bvx = (bvx * 246) >> 8; bvz = (bvz * 246) >> 8;
        if (iabs(bvx) < 3) bvx = 0;
        if (iabs(bvz) < 3) bvz = 0;
    }
}

static void ball_pickup(void) {
    int i, best = -1, bd = 1 << 30, spd;
    if (owner >= 0) return;
    for (i = 0; i < 22; i++) {
        int dx, dz, d2, rad, hmax;
        if (pl[i].cool > 0) continue;
        if (i == lastkick && kickwait > 0) continue;
        rad = (i % 11 == 0) ? 26 : (pl[i].slide > 0 ? 22 : 15);
        hmax = ((i % 11 == 0) ? 70 : 22) * 16;
        if (by > hmax) continue;
        dx = (pl[i].x - bx) >> 4; dz = (pl[i].z - bz) >> 4;
        d2 = dx * dx + dz * dz;
        if (d2 < rad * rad && d2 < bd) { bd = d2; best = i; }
    }
    if (best < 0) return;
    spd = isqrt(bvx * bvx + bvz * bvz);
    if (best % 11 == 0 && spd >= 190 && rnd() % 100 < 40) {
        bvx = -bvx / 3; bvz = (rnd() % 80) - 40; bvy = 60;
        lastkick = best; kickwait = 20; lastteam = best / 11;
        return;
    }
    owner = best; lastteam = best / 11;
    bvx = bvz = bvy = 0;
    pl[best].cool = (best % 11 == 0) ? 60 : 0;
    if (best / 11 < humans && (best % 11)) ctrl[best / 11] = best;
}

static void compute_chasers(void) {
    int t, k, i, best, bd, d;
    for (t = 0; t < 2; t++) {
        chaser[t] = -1;
        if (owner >= 0 && owner / 11 == t) continue;
        best = -1; bd = 1 << 30;
        for (k = 1; k < 11; k++) {
            i = t * 11 + k;
            d = dist_ball(&pl[i]);
            if (d < bd) { bd = d; best = i; }
        }
        if (t < humans && ctrl[t] == best) continue;
        chaser[t] = best;
    }
}

static void sim(void) {
    int i, t;
    for (t = 0; t < humans; t++) update_ctrl(t);
    compute_chasers();
    for (i = 0; i < 22; i++) player_ai(i);
    for (t = 0; t < humans; t++) human_update(t);
    ball_update();
    check_bounds();
    if (state != ST_GOAL) ball_pickup();
}

/* ------------------------------------------------------------------ */
/* Camara y proyeccion con GTE                                        */
/* ------------------------------------------------------------------ */
static MATRIX cammat;
static int camx = 0, camz = 0, camxs = 0, camzs = 0;

static void cam_init(void) {
    SVECTOR rot;
    InitGeom();
    gte_SetGeomOffset(160, 120);
    gte_SetGeomScreen(300);
    rot.vx = CAM_TILT; rot.vy = 0; rot.vz = 0; rot.pad = 0;
    RotMatrix(&rot, &cammat);
    cammat.t[0] = 0; cammat.t[1] = CAM_TY; cammat.t[2] = CAM_DIST;
}

static void cam_update(void) {
    int tx = clampi(bx >> 4, -(PX - 250), PX - 250);
    int tz = (bz >> 4) / 4;
    camxs += (tx * 16 - camxs) >> 3;
    camzs += (tz * 16 - camzs) >> 3;
    camx = camxs >> 4; camz = camzs >> 4;
    gte_SetRotMatrix(&cammat);
    gte_SetTransMatrix(&cammat);
}

static int proj(int wx, int wy, int wz, int *sx, int *sy) {
    SVECTOR v;
    int32_t xy = 0, z = 0;
    v.vx = (int16_t)(wx - camx); v.vy = (int16_t)wy; v.vz = (int16_t)(wz - camz); v.pad = 0;
    gte_ldv0(&v);
    gte_rtps();
    gte_stsxy(&xy);
    gte_stsz(&z);
    *sx = (int16_t)(xy & 0xFFFF);
    *sy = (int16_t)((xy >> 16) & 0xFFFF);
    return (int)z;
}

/* ------------------------------------------------------------------ */
/* Dibujo de la cancha                                                */
/* ------------------------------------------------------------------ */
static void ground_quad(int slot, int xa, int za, int xb, int zb, int r, int g, int b) {
    int x0, y0, x1, y1, x2, y2, x3, y3;
    proj(xa, 0, zb, &x0, &y0);
    proj(xb, 0, zb, &x1, &y1);
    proj(xa, 0, za, &x2, &y2);
    proj(xb, 0, za, &x3, &y3);
    fquad(slot, x0, y0, x1, y1, x2, y2, x3, y3, r, g, b);
}

static void hline(int x0, int x1, int z, int w) { ground_quad(OT_LEN - 3, x0, z - w, x1, z + w, 235, 235, 235); }
static void vline(int x, int z0, int z1, int w) { ground_quad(OT_LEN - 3, x - w, z0, x + w, z1, 235, 235, 235); }

static void seg(int x0, int z0, int x1, int z1, int w) {
    int a, b, c, d, e, f, g, h;
    if (iabs(x1 - x0) >= iabs(z1 - z0)) {
        proj(x0, 0, z0 + w, &a, &b); proj(x1, 0, z1 + w, &c, &d);
        proj(x0, 0, z0 - w, &e, &f); proj(x1, 0, z1 - w, &g, &h);
    } else {
        proj(x0 - w, 0, z0, &a, &b); proj(x1 - w, 0, z1, &c, &d);
        proj(x0 + w, 0, z0, &e, &f); proj(x1 + w, 0, z1, &g, &h);
    }
    fquad(OT_LEN - 3, a, b, c, d, e, f, g, h, 235, 235, 235);
}

static const short CC[16] = { 120, 111, 85, 46, 0, -46, -85, -111, -120, -111, -85, -46, 0, 46, 85, 111 };
static const short CS[16] = { 0, 46, 85, 111, 120, 111, 85, 46, 0, -46, -85, -111, -120, -111, -85, -46 };

static void draw_goal(int s) {
    int gx = s * PX, bk = s * (PX + 70);
    int fx0, fy0, tx0, ty0, fx1, fy1, tx1, ty1, bx0, by0, bx1, by1, cx0, cy0, cx1, cy1;
    proj(gx, 0, -GW, &fx0, &fy0); proj(gx, -GH, -GW, &tx0, &ty0);
    proj(gx, 0, GW, &fx1, &fy1);  proj(gx, -GH, GW, &tx1, &ty1);
    proj(bk, -GH, -GW, &bx0, &by0); proj(bk, -GH, GW, &bx1, &by1);
    proj(bk, 0, -GW, &cx0, &cy0); proj(bk, 0, GW, &cx1, &cy1);
    /* postes y travesano (se insertan primero => quedan encima de la red) */
    rect(OT_LEN - 5, fx0 - 1, ty0, 3, fy0 - ty0, 245, 245, 245, 0);
    rect(OT_LEN - 5, fx1 - 1, ty1, 3, fy1 - ty1, 245, 245, 245, 0);
    fquad(OT_LEN - 5, tx0, ty0 - 1, tx1, ty1 - 1, tx0, ty0 + 1, tx1, ty1 + 1, 245, 245, 245);
    /* red: fondo + techo */
    fquad(OT_LEN - 4, bx0, by0, bx1, by1, cx0, cy0, cx1, cy1, 120, 128, 122);
    fquad(OT_LEN - 4, tx0, ty0, tx1, ty1, bx0, by0, bx1, by1, 150, 158, 152);
}

static void draw_pitch(void) {
    int i, a, b, yfar, yfar2;
    /* franjas de cesped */
    for (i = 0; i < 12; i++) {
        int xa = -PX + i * 150, xb = xa + 150;
        if (i & 1) ground_quad(OT_LEN - 2, xa, -PZ, xb, PZ, 38, 138, 48);
        else       ground_quad(OT_LEN - 2, xa, -PZ, xb, PZ, 46, 156, 56);
    }
    /* lineas */
    hline(-PX, PX, -PZ, 3); hline(-PX, PX, PZ, 3);
    vline(-PX, -PZ, PZ, 3); vline(PX, -PZ, PZ, 3);
    vline(0, -PZ, PZ, 2);
    for (i = -1; i <= 1; i += 2) {
        int bxl = i * (PX - 260), gxl = i * (PX - 100);
        vline(bxl, -230, 230, 2);
        hline(bxl, i * PX, -230, 2); hline(bxl, i * PX, 230, 2);
        vline(gxl, -110, 110, 2);
        hline(gxl, i * PX, -110, 2); hline(gxl, i * PX, 110, 2);
    }
    for (i = 0; i < 16; i++) {
        int j = (i + 1) & 15;
        seg(CC[i], CS[i], CC[j], CS[j], 2);
    }
    draw_goal(-1); draw_goal(1);
    /* gradas y publicidad */
    proj(0, 0, PZ + 10, &a, &yfar);
    proj(0, -10, PZ + 10, &a, &yfar2);
    yfar = clampi(yfar, 10, 200);
    for (i = 0; i < 70; i++) {
        int x = (i * 53 + i * i * 7) % 318;
        int y = (i * 29) % (yfar > 8 ? yfar - 6 : 2);
        int c = (i * 97) % 5;
        int r = c == 0 ? 220 : (c == 1 ? 60 : (c == 2 ? 230 : (c == 3 ? 240 : 90)));
        int g = c == 0 ? 60 : (c == 1 ? 90 : (c == 2 ? 200 : (c == 3 ? 240 : 90)));
        int bl = c == 0 ? 60 : (c == 1 ? 220 : (c == 2 ? 40 : (c == 3 ? 240 : 200)));
        if ((((frames >> 3) + i) & 7) == 0) y -= 1;
        rect(OT_LEN - 1, x, y < 0 ? 0 : y, 2, 3, r, g, bl, 0);
    }
    rect(OT_LEN - 1, 0, yfar - 6, 320, 6, 190, 200, 235, 0);
    rect(OT_LEN - 1, 0, 0, 320, yfar - 6, 48, 48, 72, 0);
}

static void draw_player(int i) {
    Player *p = &pl[i];
    int t = i / 11, k = i % 11, sx, sy, hx, hy, z, slot, h, w, hd, tr, sh, lg, lw, ph, jump = 0;
    int sr, sg, sb, X = p->x >> 4, Z = p->z >> 4;
    z = proj(X, 0, Z, &sx, &sy);
    proj(X, -PH, Z, &hx, &hy);
    h = sy - hy;
    if (h < 6 || sx < -30 || sx > 350) return;
    slot = clampi(z >> 3, 6, OT_LEN - 8);
    w = h * 6 / 10;
    if (k == 0) { sr = GKC[t][0]; sg = GKC[t][1]; sb = GKC[t][2]; }
    else { sr = SHIRT[t][0]; sg = SHIRT[t][1]; sb = SHIRT[t][2]; }
    /* sombra */
    rect(OT_LEN - 4, sx - w / 2 - 1, sy - 1, w + 3, 3, 20, 80, 28, 0);
    if (state == ST_GOAL && t == scorer) jump = ((p->anim >> 2) & 1) * 3;
    sy -= jump;
    if (p->slide > 0) {
        rect(slot, sx - h / 2, sy - h / 4, h, h / 4 + 1, sr, sg, sb, 0);
        rect(slot, sx + p->fx * (h / 3) - 2, sy - h / 4, 4, 4, 235, 190, 150, 0);
        return;
    }
    hd = h * 22 / 100; tr = h * 36 / 100; sh = h * 16 / 100;
    lg = h - hd - tr - sh; if (lg < 2) lg = 2;
    lw = w / 3; if (lw < 2) lw = 2;
    ph = p->mv ? ((p->anim >> 2) & 1) : 0;
    /* orden: lo ultimo insertado se dibuja primero */
    rect(slot, sx - w / 4, sy - h, w / 2 + 1, hd - 1, 235, 190, 150, 0);          /* cabeza */
    rect(slot, sx - w / 4, sy - h, w / 2 + 1, 2, 40, 30, 20, 0);                    /* pelo */
    rect(slot, sx - w / 2 - 1, sy - h + hd, 2, tr - 1, 235, 190, 150, 0);          /* brazos */
    rect(slot, sx + w / 2, sy - h + hd, 2, tr - 1, 235, 190, 150, 0);
    rect(slot, sx - w / 2, sy - h + hd, w, tr, sr, sg, sb, 0);                      /* camiseta */
    rect(slot, sx - w / 2, sy - h + hd + tr, w, sh, SHORTS[t][0], SHORTS[t][1], SHORTS[t][2], 0);
    rect(slot, sx - lw - 0, sy - lg + (ph ? 0 : 1), lw, lg - (ph ? 0 : 1), 235, 235, 235, 0);   /* piernas */
    rect(slot, sx + 1, sy - lg + (ph ? 1 : 0), lw, lg - (ph ? 1 : 0), 235, 235, 235, 0);
    rect(slot, sx - lw + p->fx, sy - 1, lw * 2 + 1, 2, 25, 25, 25, 0);              /* botines */
}

static void draw_ball(void) {
    int sx, sy, z, sz, a, b;
    z = proj(bx >> 4, -((by >> 4) + 3), bz >> 4, &sx, &sy);
    sz = 5000 / (z > 100 ? z : 100) + 2;
    proj(bx >> 4, 0, bz >> 4, &a, &b);
    rect(OT_LEN - 4, a - sz / 2, b - 1, sz + 2, 2, 20, 80, 28, 0);
    rect(clampi(z >> 3, 6, OT_LEN - 8), sx - sz / 2, sy - sz / 2, sz, sz, 250, 250, 250, 0);
    rect(clampi(z >> 3, 6, OT_LEN - 8), sx - sz / 2 - 1, sy - sz / 2 - 1, sz + 2, sz + 2, 20, 20, 20, 0);
}

static void draw_markers(void) {
    int t, i, sx, sy, hx, hy;
    for (t = 0; t < humans; t++) {
        int r = t ? 70 : 255, g = t ? 130 : 70, b = t ? 255 : 70;
        i = ctrl[t];
        if (i < 0 || i >= 22) continue;
        proj(pl[i].x >> 4, 0, pl[i].z >> 4, &sx, &sy);
        proj(pl[i].x >> 4, -PH, pl[i].z >> 4, &hx, &hy);
        rect(3, hx - 3, hy - 9, 7, 2, r, g, b, 0);
        rect(3, hx - 2, hy - 7, 5, 2, r, g, b, 0);
        rect(3, hx - 1, hy - 5, 3, 2, r, g, b, 0);
    }
}

static void draw_radar(void) {
    int i, x0 = 124, y0 = 203, w = 72, h = 34, rx, ry;
    rect(2, x0, y0, w, h, 10, 70, 20, 1);
    rect(1, x0 + w / 2, y0, 1, h, 200, 230, 200, 0);
    for (i = 0; i < 22; i++) {
        rx = x0 + ((pl[i].x >> 4) + PX) * w / (2 * PX);
        ry = y0 + (PZ - (pl[i].z >> 4)) * h / (2 * PZ);
        rect(1, rx - 1, ry - 1, 2, 2, SHIRT[i / 11][0], SHIRT[i / 11][1], SHIRT[i / 11][2], 0);
    }
    rx = x0 + ((bx >> 4) + PX) * w / (2 * PX);
    ry = y0 + (PZ - (bz >> 4)) * h / (2 * PZ);
    rect(0, rx - 1, ry - 1, 3, 3, 255, 255, 255, 0);
}

static void draw_hud(void) {
    char b[40]; int n, gs, t;
    rect(2, 100, 1, 120, 24, 0, 0, 40, 1);
    rect(1, 100, 1, 120, 1, 255, 255, 255, 0);
    rect(1, 100, 24, 120, 1, 255, 255, 255, 0);
    rect(1, 100, 1, 1, 24, 255, 255, 255, 0);
    rect(1, 219, 1, 1, 24, 255, 255, 255, 0);
    n = cat(b, 0, TAB[0]); n = cat(b, n, " "); n = catn(b, n, score[0]);
    n = cat(b, n, "-"); n = catn(b, n, score[1]); n = cat(b, n, " "); cat(b, n, TAB[1]);
    text(106, 4, b, 8, 255, 255, 255);
    gs = frames * 5400 / matchlen;
    n = cat2(b, 0, gs / 60); n = cat(b, n, ":"); n = cat2(b, n, gs % 60);
    n = cat(b, n, half ? "  2T" : "  1T");
    text(118, 14, b, 8, 255, 230, 80);
    for (t = 0; t < humans; t++) {
        int pw = pl[ctrl[t]].pw;
        if (ctrl[t] >= 0 && pw > 0)
            rect(1, t ? 230 : 10, 228, pw * 80 / 60, 5, 255, 60 + (60 - pw) * 3, 40, 0);
    }
    draw_radar();
}

static void panel(int x, int y, int w, int h) {
    rect(2, x, y, w, h, 10, 20, 70, 1);
    rect(1, x, y, w, 2, 255, 255, 255, 0);
    rect(1, x, y + h - 2, w, 2, 255, 255, 255, 0);
    rect(1, x, y, 2, h, 255, 255, 255, 0);
    rect(1, x + w - 2, y, 2, h, 255, 255, 255, 0);
}

static void draw_overlay(void) {
    char b[40]; int n;
    if (state == ST_MENU) {
        text_logo(100, 14, "SUPER", 24, 255, 215, 40);
        text_logo(76, 42, "STRIKER", 24, 255, 215, 40);
        text(112, 74, "FUTBOL 98", 16, 120, 220, 255);
        panel(80, 108, 160, 88);
        if (msel >= 0) rect(1, 86, 118 + msel * 20 - 2, 148, 14, 40, 90, 220, 0);
        text(110, 120, "1 JUGADOR", 8, 255, 255, 255);
        text(110, 140, "2 JUGADORES", 8, 255, 255, 255);
        n = cat(b, 0, "TIEMPO: "); n = catn(b, n, MINS[dur]); cat(b, n, " MIN");
        text(110, 160, b, 8, 255, 255, 255);
        text(94, 118 + msel * 20, ">", 8, 255, 230, 60);
        text(96, 181, "X: ACEPTAR", 8, 200, 200, 200);
        text(40, 222, "SUPER STRIKER 98  PSN00BSDK", 8, 200, 220, 255);
    } else if (state == ST_PAUSE) {
        rect(2, 0, 0, 320, 240, 0, 0, 30, 1);
        text(112, 20, "PAUSA", 16, 255, 255, 255);
        text(24, 60, "CRUCETA  MOVER", 8, 255, 255, 255);
        text(24, 72, "R1  CORRER", 8, 255, 255, 255);
        text(24, 90, "CON BALON", 8, 255, 220, 80);
        text(24, 102, "X  PASE    TRIANGULO  LARGO", 8, 255, 255, 255);
        text(24, 114, "O  MANTENER Y SOLTAR  DISPARO", 8, 255, 255, 255);
        text(24, 132, "SIN BALON", 8, 255, 220, 80);
        text(24, 144, "X  CAMBIAR JUGADOR", 8, 255, 255, 255);
        text(24, 156, "O  BARRIDA   CUADRADO  PRESIONAR", 8, 255, 255, 255);
        text(24, 190, "START  CONTINUAR", 8, 120, 255, 120);
        text(24, 204, "SELECT  MENU PRINCIPAL", 8, 255, 120, 120);
    } else if (state == ST_GOAL) {
        text_logo(88, 88, "GOOOL!", 24, 255, 255, 255);
        n = cat(b, 0, TAB[scorer]);
        text(128, 124, b, 16, 255, 230, 80);
    } else if (state == ST_HALF) {
        panel(50, 80, 220, 60);
        text(76, 90, "MEDIO TIEMPO", 16, 255, 255, 255);
        n = catn(b, 0, score[0]); n = cat(b, n, " - "); catn(b, n, score[1]);
        text(130, 116, b, 16, 255, 230, 80);
    } else if (state == ST_END) {
        panel(30, 70, 260, 100);
        text(40, 80, "FIN DEL PARTIDO", 16, 255, 255, 255);
        n = cat(b, 0, TAB[0]); n = cat(b, n, " "); n = catn(b, n, score[0]);
        n = cat(b, n, " - "); n = catn(b, n, score[1]); n = cat(b, n, " "); cat(b, n, TAB[1]);
        text(80, 108, b, 16, 255, 230, 80);
        if (score[0] == score[1]) text(104, 136, "EMPATE", 8, 255, 255, 255);
        else text(96, 136, score[0] > score[1] ? "GANA BRASIL" : "GANA ESPANA", 8, 255, 255, 255);
        text(88, 150, "START: MENU", 8, 120, 255, 120);
    }
}

static void render(void) {
    int i;
    cam_update();
    draw_pitch();
    for (i = 0; i < 22; i++) draw_player(i);
    draw_ball();
    if (state == ST_PLAY || state == ST_PAUSE || state == ST_GOAL) draw_markers();
    if (state != ST_MENU) draw_hud();
    draw_overlay();
}

/* ------------------------------------------------------------------ */
/* Bucle principal                                                    */
/* ------------------------------------------------------------------ */
static void update(void) {
    int i;
    switch (state) {
    case ST_MENU:
        humans = 0;
        sim();
        if (pads[0].press & PAD_UP) msel = (msel + 2) % 3;
        if (pads[0].press & PAD_DOWN) msel = (msel + 1) % 3;
        if (msel == 2) {
            if (pads[0].press & PAD_RIGHT) dur = (dur + 1) & 3;
            if (pads[0].press & PAD_LEFT) dur = (dur + 3) & 3;
        }
        if ((pads[0].press & (PAD_CROSS | PAD_START)) && msel < 2) {
            humans = msel + 1;
            start_match();
        }
        break;
    case ST_PLAY:
        if (pads[0].press & PAD_START) { state = ST_PAUSE; break; }
        sim();
        if (state != ST_PLAY) break;
        frames++;
        if (half == 0 && frames >= matchlen / 2) { state = ST_HALF; stimer = 220; }
        else if (frames >= matchlen) state = ST_END;
        break;
    case ST_PAUSE:
        if (pads[0].press & PAD_START) state = ST_PLAY;
        if (pads[0].press & PAD_SELECT) go_menu();
        break;
    case ST_GOAL:
        for (i = 0; i < 22; i++) {
            if (i / 11 == scorer) { pl[i].mv = 1; pl[i].anim++; }
            else pl[i].mv = 0;
        }
        if (--stimer <= 0) { state = ST_PLAY; kickoff(concede); }
        break;
    case ST_HALF:
        if (--stimer <= 0) {
            half = 1; atk[0] = -1; atk[1] = 1;
            state = ST_PLAY; kickoff(1);
        }
        break;
    case ST_END:
        if (pads[0].press & PAD_START) go_menu();
        break;
    }
}

int main(void) {
    gfx_init();
    font_init();
    cam_init();
    pads_init();
    go_menu();
    camxs = 0; camzs = 0;
    while (1) {
        pads_read();
        update();
        render();
        gfx_flip();
    }
    return 0;
}
