/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BRACKISH on the Move's screen, in one ink: a tank with what holds it, what is in it and what is done to it, a creature
 * as large as there is room for, and the die (docs/BRACKISH-SPEC.md 7, docs/M0-AUDIT.md 760). The approved mockup's own
 * drawing, line for line (docs/mockups/brackish: draw.js and life.js as they draw with `ink`): change both. All of it
 * comes from the numbers of BK_SLOT (brackish.h); nothing here knows the engine or the controls. Not in engine.list: the
 * page draws its own (web/js/brackish.js). */
#include "brackish_pic.h"
#include "brackish.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TAU 6.283185307179586
#define PI 3.141592653589793
/* where it is drawn: nothing leaves this box */
typedef struct { gfx *s; int x, y, w, h; } pen;
static double rnd(double v) { return floor(v + 0.5); }  /* (as the mockup rounds: a half goes up, under 0 too) */
static double hash1(double n) { const double v = sin(n * 127.1 + 11.7) * 43758.5453; return v - floor(v); }
static double lo2(double a, double b) { return a < b ? a : b; }
static double hi2(double a, double b) { return a > b ? a : b; }
static void rect(const pen *p, double x, double y, double w, double h, int on)
{
    int i, j, x0, y0, x1, y1;
    if (!(w > 0 && h > 0))
        return;
    x0 = (int)rnd(x), y0 = (int)rnd(y), x1 = x0 + (int)rnd(w), y1 = y0 + (int)rnd(h);
    for (j = y0 < 0 ? 0 : y0; j < y1 && j < p->h; j++)
        for (i = x0 < 0 ? 0 : x0; i < x1 && i < p->w; i++)
            g_set(p->s, p->x + i, p->y + j, on);
}
static void line(const pen *p, double x0, double y0, double x1, double y1)
{
    const int n = (int)hi2(1, ceil(hi2(fabs(x1 - x0), fabs(y1 - y0))));
    int i;
    for (i = 0; i <= n; i++)
        rect(p, x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, 1, 1, 1);
}
/* a block of metal: lit round its edge, dark in it */
static void slab(const pen *p, double x, double y, double a, double b)
{
    rect(p, x, y, a, b, 1);
    if (a > 3 && b > 3)
        rect(p, x + 1, y + 1, a - 2, b - 2, 0);
}

/* ------------------------------------------------------------------ what lives in it, drawn by hand (life.js) */
static const char *const SMALL[10][8] = { { 0 },
    { "b....ccc...", "bb.cccdddc.", ".bcccddewkc", "bb.bccccdc.", "b....bcc..." },
    { "p.bbb.", ".pccck", "p.ab.." },
    { "..ddddd..", ".ddeeddc.", "cdddddccc", "bcccccccb", ".b.b.b.b.", ".b..b..b.", "..b..b.b." },
    { "c.........c", "cd.w...w.dc", ".c.ccccc.c.", "..ckcccke..", "..ccccccc..", ".b.b.b.b.b." },
    { "..cc......cc..", ".cddc....cdewd", "cc..cd..dc.dkd", "c....cddc..cc.", "......bb......" },
    { "c.....ccccc...", "cc..cccccccdd.", ".cccccccccdwkd", "..bbccccccdddd", "...beeeeeee...", "....bb..bb...." },
    { "......bbl..", "..cccb..l..", ".cdddcc....", "bccddwkc...", ".bccccccw..", "bbbccmmw...", "b.bbccccc..", "...bbbb...." },
    { "..cd.cd.cd..", ".cddxcdxddd.", "ccddxcdxdkdd", "bccdxccxcddm", ".bccxbcxbcc.", ".b.b.b.b.b.." },
    { ".......h.h.h", "........hhh.", "b......ddddd", "bb....hdkddk", ".bccccdddddd", "..bccccdkkd.", "..bbccccdd..", "...b..b....." },
};
static const char *const LARGE[10][16] = { { 0 },
    { "........bbb........", ".......bccdb.......", "a.....bccddddb.....", "bb...bccdddeeddb...", "bcb.bcccddeeeeddc..", ".bcbccccdddeedwwkc.", "..bcccccddddddwkkcc", ".bcbbcccccddddddcb.", "bcb..bbcccccccccb..", "bb.....bbbccccbb...", "a.......bab.ba.....", ".......ba...b......" },
    { "..bbb.", "ppcccbk", "..aab." },
    { "....ddddd....", "..ddeeeeddd..", ".cdeeddddddc.", ".cdedcddcdcc.", "ccddccddccdcb", "cccdcccdcccbb", "bcccccccccbbb", ".bacbacbacba." },
    { ".bc...........cb.", "bcd...........dcb", "bd.b...w.w...b.db", "bcdb..wkwkw..bdcb", ".bcb...c.c...bcb.", "..bb.ccdddcc.bb..", "...bccddeeddccb..", "..bccdddddddddcb.", "..abcccddddccccb.", "...aabcccccccba.." },
    { 0 },
    { 0 },
    { "...........dddd.........", "........cdddeeddd.......", "......ccccddddddddc.....", "a....ccccccdddddwwdc....", "ba..bccccccccdddwkddc...", "bba.bbccccccccccddddcc..", ".bbbbbbccccccccccccccdd.", "..bbbbbbccccccccbwbwbwb.", "..babbbbbcccccbmmmmmmm..", ".bbabbbbbbcccbmrrmmmm...", "bba.abbbbbbccbmrrrmmw...", "ba..aabbbbbbccbmwmwmwd..", "a....aabbbbbbcccwcwcdc..", "......aaabbbbbccccccc...", "........aaabbbbbbb......", "...........aaaa........." },
    { "......cdd...cddd...cdd......", "....cdeeec.cdeeeec.cdeeeec..", "...cdeeeddbdeeeeddbdeeeeedc.", "..bcdeeddcbddeeddcbddeeeeddc", "..bcddddccbcddddccbcddkkdddd", "..bccddccabccddccabccdkkddem", "..abccccaaabcccaaaabccddddem", "...aabbaa..abbbaa...abbbccm." },
    { "..................dddddd....", "................ddeeeeeedd..", "aa.............ddeeeeeeeeddc", "abba...........deekkeeekkedc", ".abcb.....cddddceekweeekwedc", ".abccccccdddeeeddeeeeeeeeedc", "..abbccccddddddddcekeeekeedb", "..aabbbbcccccddddccekkkeedcb", "....aabbbbbcccccccbccddddcb.", ".......aabbbbbbbbb..bbbbb..." },
};
/* a letter's tone in one ink: 0 dark, 1 a dither, 2 lit */
static const char *const TONE[10] = { "",
    "a0b1c2d2e2w2k0",
    "a1b2c2p2k0",
    "a1b2c2d2e2",
    "a0b1c2d2e2w2k0",
    "a0b1c2d2e2w2k0",
    "a0b1c2d2e2w2k0",
    "a1b1c2d2e2m0r2w2k0l2",
    "a1b2c2d2e2m1k0x2",
    "a1b2c2d2e2g1h2w2k0",
};
static int tone(int kind, char c)
{
    const char *q = TONE[kind];
    while (*q && *q != c)
        q += 2;
    return *q ? q[1] - '0' : 2;
}
/* a creature large, facing right, k dots to a dot: its light tones lit, its middle ones a dither */
typedef struct { const pen *p; double cx, cy; int k, kind; } beast_t;
static void put(const beast_t *b, double x, double y, int q)
{
    const int on = q > 1 || (q == 1 && !(((int)x + (int)y) & 1));
    rect(b->p, b->cx + x * b->k, b->cy + y * b->k, b->k, b->k, on);
}
static void putc_(const beast_t *b, double x, double y, char c) { put(b, x, y, tone(b->kind, c)); }
static double bend(int kind, double w, int i)
{
    return kind == 1 ? (i < 8 ? sin(w - i * 0.35) * 1.7 * (8 - i) / 8 : 0) : i < 12 ? sin(w * 0.55 - i * 0.35) * 2.4 * (12 - i) / 12 : 0;
}
static void stamp(const beast_t *b, int ox, int oy, double w)
{
    int i, j;
    for (j = 0; j < 16 && LARGE[b->kind][j]; j++)
        for (i = 0; LARGE[b->kind][j][i]; i++)
            if (LARGE[b->kind][j][i] != '.')
                putc_(b, ox + i, oy + j + (b->kind == 1 || b->kind == 9 ? rnd(bend(b->kind, w, i)) : 0), LARGE[b->kind][j][i]);
}
static double tri(double v) { return 2 * fabs(2 * (v - floor(v + 0.5))) - 1; }
static void creature(const beast_t *b, double t, double f, double u, double walk, double lure)
{
    const double w = t * (4 + 10 * f);
    int i, j, q, s;
    switch (b->kind) {
    case 1: {
        const int fin = sin(w * 0.8) > 0;
        stamp(b, -9, -6, w);
        putc_(b, 1, 2 + fin, 'b'), putc_(b, 0, 3 + fin, 'b'), putc_(b, -1, 3 + fin, 'a'), putc_(b, 1, 3 + fin, 'a');
        break;
    }
    case 2:
        for (q = 0; q < 5; q++) {
            const double x = rnd((q - 2) * 4 + sin(w * 0.3 + q * 2) * 1.5), y = rnd(((q * 5) % 7 - 3) * 1.3 + sin(w * 0.4 + q));
            for (j = 0; j < 3; j++)
                for (i = 0; LARGE[2][j][i]; i++)
                    if (LARGE[2][j][i] != '.')
                        putc_(b, x + i - 3, y + j - 1 + (i < 1 && sin(w * 1.6 + q * 2) > 0), LARGE[2][j][i]);
        }
        break;
    case 3: {                                           /* it squeezes, and what hangs from it follows late */
        const double sq = u < 0.35 ? sin(u / 0.35 * PI) : 0;
        for (q = 0; q < 7; q++) {
            const double x0 = (q - 3) * 1.8 * (1 - 0.35 * sq);
            const int len = q % 2 ? 11 : 7;
            for (j = 0; j < len; j++)
                putc_(b, rnd(x0 + sin(w * 0.35 - j * 0.5 + q) * (0.4 + j * 0.16)), 2 + j - rnd(sq * 2), j > len - 3 ? 'a' : q % 2 ? 'b' : j & 1 ? 'c' : 'd');
        }
        for (j = 0; j < 8; j++) {
            const double e = 1 - 0.28 * sq * (j / 7.0);
            for (i = -7; i <= 7; i++) {
                const int z = (int)rnd(i / e) + 6;
                if (z >= 0 && z < 13 && LARGE[3][j][z] != '.')
                    putc_(b, i, j - 6 - rnd(sq * 2), LARGE[3][j][z]);
            }
        }
        break;
    }
    case 4:
        for (s = -1; s <= 1; s += 2)
            for (q = 0; q < 3; q++) {
                const int up = sin(w * 1.5 + q * 2 + s) > 0;
                const double x = s * (5 + q * 1.5);
                putc_(b, rnd(x), trunc(4 - q * 0.5), 'b'), putc_(b, rnd(x + s), 5 - up, 'b'), putc_(b, rnd(x + s * 2), 6 - up, 'a');
            }
        for (j = 0; j < 10; j++)
            for (i = 0; LARGE[4][j][i]; i++)
                if (LARGE[4][j][i] != '.')
                    putc_(b, i - 8, j - 5 - (j < 5 && (i < 4 || i > 12) ? sin(w * 0.5 + (i < 8 ? 0 : 2)) > 0.3 : 0), LARGE[4][j][i]);
        break;
    case 5: {                                           /* a ribbon that is all muscle */
        static const struct { int8_t x, j; char c; } HEAD[17] = { { 13, -2, 'c' }, { 14, -2, 'd' }, { 15, -2, 'd' }, { 16, -1, 'd' }, { 17, -1, 'c' }, { 14, -1, 'd' }, { 15, -1, 'w' }, { 15, 0, 'k' }, { 14, 0, 'c' },
                                                                  { 16, 0, 'c' }, { 17, 0, 'c' }, { 13, 1, 'b' }, { 14, 1, 'b' }, { 15, 2, 'a' }, { 16, 2, 'b' }, { 13, 2, 'a' }, { 14, 2, 'a' } };
        const double y = rnd(sin(28 * 0.42 - w * 0.9));
        for (s = 0; s <= 28; s++) {
            const double v = s / 28.0, y1 = rnd(sin(s * 0.42 - w * 0.9) * (3.6 - 2.6 * v));
            const int tk = v < 0.12 ? 1 : v < 0.3 ? 2 : 3;
            for (j = -1; j <= tk; j++)
                putc_(b, s - 14, y1 + j - 1, j == -1 ? (s % 2 ? 'b' : 'a') : j == 0 ? 'd' : j == tk ? 'a' : s % 5 == 0 ? 'e' : j == 1 ? 'c' : 'b');
        }
        for (i = 0; i < 17; i++)
            putc_(b, HEAD[i].x, y + HEAD[i].j, HEAD[i].c);
        put(b, 16, y + 1, 2), put(b, 17, y + 1, 2);
        break;
    }
    case 6: {                                           /* drawn from its back and its belly, column by column */
        static const int8_t BACK[33] = { 0, 0, 1, 1, 1, 0, 0, -1, -1, -2, -3, -3, -4, -4, -5, -5, -5, -5, -6, -6, -6, -6, -6, -6, -6, -5, -5, -5, -4, -4, -3, -2, -1 };
        static const int8_t BELLY[33] = { 1, 1, 2, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 5, 5, 5, 4, 4, 3, 2 };
        static const struct { int8_t x, y; char c; } TAIL[9] = { { -17, -1, 'c' }, { -18, -2, 'c' }, { -19, -3, 'd' }, { -20, -3, 'b' }, { -17, 2, 'b' }, { -18, 3, 'b' }, { -19, 3, 'a' }, { -18, -1, 'b' }, { -18, 2, 'a' } };
        const double b0 = rnd(sin(w * 0.22) * 2.2), fl = rnd(sin(w * 0.25) * 1.4);
        for (i = 0; i < 33; i++) {
            const double by = i < 14 ? sin(w * 0.22 - i * 0.16) * 2.2 * (14 - i) / 14 : 0;
            const int y0 = (int)rnd(BACK[i] + by), y1 = (int)rnd(BELLY[i] + by);
            for (j = y0; j <= y1; j++) {
                const double v = (double)(j - y0) / hi2(1, y1 - y0);
                putc_(b, i - 16, j, j == y0 && i > 8 ? 'd' : v < 0.3 && i > 6 ? 'c' : v < 0.62 || i < 12 ? 'b' : i > 14 ? (i % 2 ? 'e' : 'd') : 'a');
            }
        }
        for (i = 0; i < 9; i++)
            putc_(b, TAIL[i].x, TAIL[i].y + b0, TAIL[i].c);
        for (q = 0; q < 6; q++) {
            const double y = trunc(4 + q * 0.5 + (q > 2 ? fl : 0));
            putc_(b, 1 - q, y, 'a'), putc_(b, 2 - q, y, 'c');
        }
        putc_(b, 9, 0, 'w'), putc_(b, 9, 1, 'k'), putc_(b, 10, 1, 'k');
        for (q = 0; q < 5; q++)
            putc_(b, 11 + q, 2 - (q > 2), 'a');
        break;
    }
    case 7: {                                           /* its lamp swings in front of it */
        static const int8_t STALK[8][2] = { { 0, -9 }, { 1, -10 }, { 2, -11 }, { 4, -12 }, { 6, -13 }, { 8, -13 }, { 10, -12 }, { 12, -11 } };
        static const int8_t HALO[8][2] = { { -1, 0 }, { 2, 0 }, { -1, 1 }, { 2, 1 }, { 0, -1 }, { 1, -1 }, { 0, 2 }, { 1, 2 } };
        const double glow = lure >= 0 ? hi2(0, 1 - lure / 0.5) : 0, sw = sin(t * 1.9) * 1.6, lx = rnd(13 + sw), ly = rnd(-10 + cos(t * 1.9) * 0.8);
        const int open = 1 + (glow > 0.5);
        for (j = 0; j < 16; j++)
            for (i = 0; LARGE[7][j][i]; i++)
                if (LARGE[7][j][i] != '.')
                    putc_(b, i - 12, j - 8 + (i < 6 ? rnd(sin(w * 0.6 - i * 0.4) * 1.4 * (6 - i) / 6) : 0) + (j > 10 && i > 12 ? open - 1 : 0), LARGE[7][j][i]);
        for (i = 0; i < 8; i++) {
            const double v = STALK[i][0] / 12.0;
            putc_(b, rnd(STALK[i][0] + sw * v), STALK[i][1], 'd'), putc_(b, rnd(STALK[i][0] + 1 + sw * v), STALK[i][1], 'c');
        }
        for (i = 0; i < 4; i++)
            put(b, lx + (i & 1), ly + (i >> 1), 2);
        for (i = 0; i < 8; i++)
            put(b, lx + HALO[i][0], ly + HALO[i][1], 2);
        if (glow > 0.05) {
            const int r = 3 + (int)rnd((1 - glow) * 5);
            const int R[8][2] = { { r, 0 }, { -r, 0 }, { 0, r }, { 0, -r }, { r - 1, r - 1 }, { 1 - r, r - 1 }, { r - 1, 1 - r }, { 1 - r, 1 - r } };
            for (i = 0; i < 8; i++)
                put(b, lx + R[i][0], ly + R[i][1], 2);
        }
        break;
    }
    case 8: {                                           /* eight legs, two and two, and never in a hurry */
        const int br = sin(t * 2.2) > 0.4;
        for (s = 1; s >= 0; s--)
            for (q = 0; q < 4; q++) {
                const double go = tri(walk * 0.5 + q * 0.25 + s * 0.5), x = -10 + q * 5.8 + s * 1.5 + go * 1.6;
                const int up = go > 0.2 && f > 0.06;
                for (j = 0; j < 4; j++)
                    for (i = 0; i < 3; i++)
                        putc_(b, rnd(x + i), 2 + j - up, s ? 'a' : i == 0 ? 'b' : j < 2 ? 'd' : 'c');
                putc_(b, rnd(x), 6 - up, s ? 'a' : 'e'), putc_(b, rnd(x + 2), 6 - up, s ? 'a' : 'e');
            }
        for (j = 0; j < 8; j++)
            for (i = 0; LARGE[8][j][i]; i++)
                if (LARGE[8][j][i] != '.') {
                    putc_(b, i - 14, j - 5 - (j < 3 ? br : 0), LARGE[8][j][i]);
                    if (br && j == 2)
                        putc_(b, i - 14, j - 5, LARGE[8][j][i]);
                }
        break;
    }
    case 9: {                                           /* gills like feathers, and a face that has never known trouble */
        static const double GILL[5][4] = { { 3, -4, -0.9, -1 }, { 6, -6, -0.35, -1.2 }, { 1, -1, -1.2, -0.45 }, { 10, -6, 0.35, -1.2 }, { 13, -4, 0.8, -1 } };
        for (s = 0; s < 5; s++)
            for (j = 0; j < 5; j++) {
                const double x = rnd(GILL[s][0] + GILL[s][2] * j + sin(t * (2.4 + 3 * f) - j * 0.7 + s) * 0.35 * j), y = rnd(GILL[s][1] + GILL[s][3] * j);
                putc_(b, x, y, 'g');
                if (j) {
                    putc_(b, x + 1, y, 'h');
                    if (j % 2) putc_(b, x - 1, y + 1, 'h');
                }
            }
        for (s = 0; s < 2; s++) {
            const double x = s ? -2 : -5, k = rnd(sin(w * 0.6 + (s ? 1.6 : 0)) * 1.4);
            for (j = 0; j < 4; j++)
                putc_(b, x + rnd(k * j / 3), 3 + j, j < 3 ? 'c' : 'b'), putc_(b, x + 1 + rnd(k * j / 3), 3 + j, 'b');
        }
        for (i = 0; i < 11; i++) {
            const double y = rnd(-3 + i * 0.25 + bend(9, w, i));
            putc_(b, i - 15, y - 1, 'b'), putc_(b, i - 15, y, 'c');
        }
        stamp(b, -14, -5, w);
        break;
    }
    default: break;
    }
}
void bk_beast(gfx *s, int kind, int y, int h, double t)
{
    static const uint8_t CY[10] = { 0, 15, 15, 12, 14, 16, 16, 19, 14, 18 };      /* (from the top of a place 31 high) */
    const pen p = { s, 0, y, GW, h };
    const beast_t b = { &p, 64 + (kind == 6 ? 4 : 0), CY[kind % 10] + (h - 31) / 2, kind == 7 || kind == 3 ? 1 : 2, kind % 10 };
    int i;
    creature(&b, t, 0.5, fmod(t * 0.8, 1), t * 2.5, fmod(t, 1.1) - 0.2);
    for (i = 0; i < 6; i++)                             /* bubbles */
        rect(&p, 8 + i * 21 + 2 * sin(t * 2 + i), h - 1 - fmod(t * (6 + i * 2) + i * 11, 30), i % 2 ? 2 : 1, i % 2 ? 2 : 1, 1);
}

/* ------------------------------------------------------------------ the tank. It can lean, turn over and fly, and its water stays level */
typedef struct {
    const pen *p;
    const float *T;                                     /* BKT_* */
    double cx, cy, ca, sa, W, H, hh, th, foot, Wi, Hi, oy;
    double T0, air, blob, water, t;
    int lid;
} tank_t;
static const uint8_t LID[12] = { 0, 0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 1 };
/* how the wall runs: 1 straight, less where the tank narrows. h 0 the floor, 1 the rim; v SHAPE */
static double at5(const double *A, double v) { const double p = lo2(3.999, v * 4); const int i = (int)floor(p); return A[i] + (A[i + 1] - A[i]) * (p - i); }
static double wall(double v, double h)
{
    static const double CUT[5] = { 0, 1, 0.1, 1, 0 }, CONE[5] = { 0, 0, 1, 0, 0 };
    const double b = hi2(0, 1 - h / 0.45);
    return 1 - at5(CUT, v) * 0.42 * b * b - at5(CONE, v) * 0.42 * pow(hi2(0, h), 1.5);
}
static double wide(const tank_t *k, double ly) { return k->W / 2 * wall(k->T[BKT_SHAPE], (ly + k->hh) / k->H); }
static void out(const tank_t *k, double lx, double ly, double *q) { q[0] = k->cx + lx * k->ca + ly * k->sa, q[1] = k->cy + lx * k->sa - ly * k->ca; }     /* from inside the tank (ly up) to the picture */
static int inside(const tank_t *k, double X, double Y)
{
    const double dx = X + 0.5 - k->cx, dy = k->cy - (Y + 0.5), lx = dx * k->ca - dy * k->sa, ly = dx * k->sa + dy * k->ca;
    return ly > -k->hh + k->foot && ly < k->hh - (k->lid ? k->th : 0) && fabs(lx) < wide(k, ly) - k->th;
}
static void dab(const tank_t *k, double X, double Y, int a, int b)
{
    int i, j;
    X = rnd(X), Y = rnd(Y);
    for (j = 0; j < b; j++)
        for (i = 0; i < a; i++)
            if (inside(k, X + i, Y + j))
                rect(k->p, X + i, Y + j, 1, 1, 1);
}
/* a place in the water: x along it, d 0 the lowest point, 1 the surface; or up the whole tank, if it is a stone */
static void place(const tank_t *k, double x, double d, double m, int stone, double side, double *q)
{
    const double up = k->T[stone ? BKT_UP : BKT_PHI], nx = sin(up), ny = cos(up), lo = -(fabs(nx) * k->Wi + fabs(ny) * k->Hi) / 2, span = -2 * lo;
    const double hgt = lo + (stone ? lo2(span - m, m + d * (span - 2 * m)) : hi2(m, lo2(k->T0 - m * 0.7, d * k->T0))), wx = k->Wi / 2 - side, wy = k->Hi / 2 - m;
    double a = -1e9, b = 1e9, v, lx, ly, e;             /* the width of the tank at that height */
    if (fabs(ny) > 1e-3) {
        const double p1 = (-wx - hgt * nx) / ny, p2 = (wx - hgt * nx) / ny;
        a = hi2(a, lo2(p1, p2)), b = lo2(b, hi2(p1, p2));
    }
    if (fabs(nx) > 1e-3) {
        const double p1 = (hgt * ny - wy) / nx, p2 = (hgt * ny + wy) / nx;
        a = hi2(a, lo2(p1, p2)), b = lo2(b, hi2(p1, p2));
    }
    v = a < b ? a + (b - a) * x : (a + b) / 2;
    lx = hgt * nx + v * ny, ly = hgt * ny - v * nx;
    if (k->air > 0.01) {
        const double r = stone ? 1 : lo2(0.9, k->blob);
        lx = lx * (1 - k->air) + (x - 0.5) * k->Wi * 0.85 * r * k->air, ly = ly * (1 - k->air) + (d - 0.5) * k->Hi * 0.75 * r * k->air;
    }
    ly = hi2(-wy, lo2(wy, ly)) + k->oy;
    e = hi2(0, lo2(wx, wide(k, ly) - k->th - side));
    out(k, hi2(-e, lo2(e, lx)), ly, q);
}
static void star(const pen *p, double X, double Y, double f)      /* a blow: four splinters flying off it */
{
    const double z = rnd(1 + f * 34);
    X = rnd(X), Y = rnd(Y);
    rect(p, X - z, Y, 1, 1, 1), rect(p, X + z, Y, 1, 1, 1), rect(p, X, Y - z, 1, 1, 1), rect(p, X, Y + z, 1, 1, 1);
}
static void ground(const pen *p, int floor_)
{
    int x;
    for (x = 0; x < p->w; x += 2)
        rect(p, x, floor_, 1, 1, 1);
}
static void post(const pen *p, double mid, int beam, int floor_, int H0)
{
    rect(p, mid, beam, 1, floor_ - beam, 1), rect(p, mid - H0 * 0.3, floor_, H0 * 0.6, 1, 1);
}
static void fishes(const tank_t *k, double spin, double cold)
{
    const float *T = k->T;
    const int kind = (int)T[BKT_CREATURE] % 10, count = (int)hi2(1, T[BKT_NFISH]), walks = kind == 8, sw = kind ? (int)strlen(SMALL[kind][0]) : 0;
    int i, pass, j, q, d, sh = 0;
    while (kind && sh < 8 && SMALL[kind][sh])
        sh++;
    for (i = 0; i < (int)T[BKT_NFISH] && i < 6 && kind; i++) {
        const float *c = T + BKT_FISH + 13 * i;         /* x y to f u flash atx aty runs rot walk lure bite */
        const double fx = spin != 0 ? 0.5 + (c[0] - 0.5) * (1 - spin) + 0.4 * spin * sin(TAU * (T[BKT_P] + (double)i / count)) : c[0], lw = sw / 2.0, lh = sh / 2.0, slow = 1 - 0.92 * cold * (walks ? 0 : 1);
        const int side = walks ? (int)c[9] : 0, hot = c[5] >= 0 && c[5] < 0.16, turn = (int)rnd(T[BKT_ANG] / (PI / 2)), way = (((side == 1 ? 3 : side == 3 ? 1 : 0) + (walks ? turn : 0)) % 4 + 4) % 4;
        const int wob = (int)floor(k->t * (3 + 14 * c[3]) * slow + i) & 1;
        double at[2], X, Y;
        if (walks)
            out(k, (c[0] - 0.5) * 2 * hi2(1, wide(k, (c[1] - 0.5) * k->H * 0.9) - k->th - (side ? lh : lw)), (c[1] - 0.5) * (k->Hi - 2 * (side ? lw : lh)) + k->oy, at);
        else
            place(k, 0.05 + fx * 0.9, k->water > 0.02 ? c[1] / k->water : 0, lh, 0, lw, at);
        X = rnd(at[0]), Y = rnd(at[1]);
#define PUT(px, py, on) do { \
            const double x_ = (px) * c[2], y_ = (py), a_ = way == 0 ? x_ : way == 1 ? -y_ : way == 2 ? -x_ : y_, b_ = way == 0 ? y_ : way == 1 ? x_ : way == 2 ? -y_ : -x_; \
            if (inside(k, X + a_, Y + b_)) rect(k->p, X + a_, Y + b_, 1, 1, on); } while (0)
        for (pass = 0; pass < 2; pass++)                /* dark all round it first, so that it stands off the water's dither */
            for (j = 0; j < sh; j++)
                for (q = 0; q < sw; q++) {
                    const char z = SMALL[kind][j][q];
                    const int x = q - (sw >> 1), y = j - (sh >> 1) + (wob && q < 3 && !walks);
                    if (z == '.')
                        continue;
                    if (pass)
                        PUT(x, y, !(z == 'k' || z == 'm' || z == 'x'));
                    else {
                        PUT(x + 1, y, 0); PUT(x - 1, y, 0); PUT(x, y + 1, 0); PUT(x, y - 1, 0);
                    }
                }
        if (!hot)
            continue;
        if (walks) {
            for (d = -1; d <= 1; d += 2)
                for (q = 0; q < 2; q++)
                    PUT(d * (10 + q * 3 + floor(c[5] * 30)) / 2, 2 - q, 1);
            continue;
        }
#undef PUT
        place(k, c[6], k->water > 0.02 ? c[7] / k->water : 0, 2, 0, 2, at);
        if (kind == 5) {                                /* it lets go: a bolt upwards */
            double x = at[0], y = at[1];
            for (q = 0; q < 6; q++) {
                const double x2 = x + (hash1(q + floor(k->t * 30)) - 0.5) * 5, y2 = y - 2;
                line(k->p, x, y, x2, y2), x = x2, y = y2;
            }
        } else if (kind < 5 || kind == 7)
            star(k->p, at[0], at[1], c[5]);
    }
}
void bk_ink(gfx *s, const float *v, int x0, int y0, int w, int h, int H0, double t)
{
    static const double CRACKS[4][7][2] = { { { -0.5, 0.18 }, { -0.36, 0.1 }, { -0.3, 0.24 }, { -0.16, 0.12 }, { -0.08, 0.2 }, { 0.04, 0.02 } }, { { 0.5, -0.12 }, { 0.38, -0.2 }, { 0.33, -0.04 }, { 0.2, -0.16 }, { 0.1, -0.08 } },
        { { 0.22, 0.5 }, { 0.2, 0.36 }, { 0.3, 0.28 }, { 0.18, 0.16 }, { 0.26, 0.04 }, { 0.14, -0.04 } }, { { -0.2, -0.5 }, { -0.24, -0.36 }, { -0.12, -0.28 }, { -0.2, -0.16 }, { -0.06, -0.12 } } };
    static const uint8_t NCR[4] = { 6, 5, 6, 5 };
    const pen P = { s, x0, y0, w, h }, *p = &P;
    const float *T = v + BKV_WHOLE, *rain = T + BK_VTANK + 1 + 2 * BK_VMARKS, *bubs = rain + 1 + 3 * BK_VRAIN, *bumps = bubs + 1 + 3 * BK_VBUBS;
    const double water = T[BKT_WATER], cold = hi2(0, 0.5 - T[BKT_HEAT]) * 2, hot = hi2(0, T[BKT_HEAT] - 0.5) * 2, near = 0.74 + 0.26 * T[BKT_Z], hs = T[BKT_HS] ? T[BKT_HS] : 1, asp = T[BKT_ASP] ? T[BKT_ASP] : 1, spl = T[BKT_SPL], spa = T[BKT_SPA], rub = T[BKT_RUB];
    const int kind = (int)T[BKT_K] % 12, fl = h - 1, beam = 2, a0 = T[BKT_A] != 0, liquid = (int)T[BKT_LIQUID], stones = (int)T[BKT_STONES];
    const double mid = rnd(w / 2.0), H = rnd(H0 * hs * near), W = rnd(H0 * hs * asp * near), restY = fl - H0 / 2.0;
    tank_t K = { p, T, mid + T[BKT_X] * H0, restY - T[BKT_Y] * H0 + (H0 - H) / 2, cos(T[BKT_ANG]), sin(T[BKT_ANG]), W, H, H / 2, 1, 1, W - 2, H - 1, 0.5, 0, T[BKT_AIR] * (1 - cold), 0, water, t, LID[kind] };
    const tank_t *k = &K;
    const double cx = K.cx, cy = K.cy, hh = K.hh, rim = wide(k, hh);
    double tl[2], tr[2], bl[2], br[2], nx, ny, spanA, spanB, lo, sm, lg, wv, spin, rough, frost, q2[2];
    int i, j, sd;
    if (H < 1 || W < 3)
        return;
    out(k, -rim, hh, tl), out(k, rim, hh, tr), out(k, -wide(k, -hh), -hh, bl), out(k, wide(k, -hh), -hh, br);
    /* ---- what holds it */
    if (kind <= 2) {                                    /* a rail, and its lines */
        const double a = H0 * 0.62;
        double x;
        for (x = mid - H0; x < mid + H0; x += 2)
            rect(p, x, beam, 1, 1, 1);
        if (kind == 2)
            line(p, mid, beam, tl[0], tl[1]), line(p, mid, beam, tr[0], tr[1]), rect(p, mid - 1, beam - 1, 3, 3, 1);
        else
            line(p, mid - a, beam, tl[0], tl[1]), line(p, mid + a, beam, tr[0], tr[1]);
    }
    if (kind == 3 || kind == 4 || kind == 5 || (kind >= 8 && kind <= 10))
        ground(p, fl);
    if (kind == 3) {                                    /* springs */
        const double yb = (bl[1] + br[1]) / 2, xb = (bl[0] + br[0]) / 2;
        for (sd = -1; sd <= 1; sd += 2) {
            double px = mid + sd * H0 * 0.28, py = fl;
            for (i = 1; i <= 8; i++) {
                const double u = i / 8.0, x = mid + (xb - mid) * u + sd * H0 * 0.28 + (i == 8 ? 0 : (i & 1 ? 1 : -1) * H0 * 0.1), y = fl + (yb - fl) * u;
                line(p, px, py, x, y), px = x, py = y;
            }
        }
    }
    if (kind == 4) {                                    /* a pad, and what throws it up */
        const double up = T[BKT_Y] > 0.12f ? 0 : H0 * 0.1;
        slab(p, mid - W * 0.55, fl - up - 1, W * 1.1, 1);
        if (T[BKT_AIR] > 0.05f)
            for (i = 0; i < 7; i++) {
                const double x = cx + (i - 3) * W * 0.12, y = cy + H * 0.56 + (i & 1) * 2, q = H0 * (0.14 + 0.16 * hash1(i + floor(t * 18))) * (1 - abs(i - 3) * 0.18);
                for (j = 0; j < q && y + j < fl; j += 2)
                    rect(p, x - (1 - j / q), y + j, hi2(1, 2 * (1 - j / q)), 1, 1);
            }
    }
    if (kind == 5)
        for (sd = -1; sd <= 1; sd += 2)
            line(p, mid + sd * H0 * 0.66, fl, cx, cy);
    if (kind == 6) {                                    /* a road under it, a bump where each stone lands */
        const double s0 = a0 ? 16 * ((double)T[BKT_N] + T[BKT_P]) : 0, sp = H0 * 0.23, wx = H0 * 0.37;
        for (j = 0; j < w; j++) {
            const double q = s0 + (j - mid - wx) / sp;
            double g = 0;
            for (i = 0; i < 16; i++)
                g = hi2(g, bumps[i] * hi2(0, 1 - fabs(fmod(fmod(q - i, 16) + 24, 16) - 8) / 0.7));
            if (g > 0.02 || j % 2 == 0)
                rect(p, j, fl - rnd(g * H0 * 0.13), 1, 1, 1);
        }
    }
    if (kind == 7) {
        for (i = 0; i < 32; i++) {
            const double a = TAU * i / 32;
            const int lit = a0 && (int)floor(T[BKT_P] * 32.0) == i;
            if (!(i % 2) || lit)
                rect(p, mid + H0 * 0.72 * sin(a), fl - H0 * (0.02 + 0.42 * (0.5 - 0.5 * cos(a))), lit ? 2 : 1, 1, 1);
        }
        if (T[BKT_Z] > 0.5f)
            post(p, mid, beam, fl, H0);
    }
    if (kind == 8) {                                    /* a stirrer, its lamps going round with the beat */
        const double bw = H0 * 0.8, bh = hi2(3, H0 * 0.18), a = a0 ? T[BKT_P] * 4.0 : -1;
        slab(p, mid - bw / 2, fl - bh, bw, bh + 1);
        for (i = 0; i < 4; i++)
            if (a >= 0 && (int)floor(a) == i)
                rect(p, mid - bw / 2 + 2 + i * (bw - 4) / 4, fl - bh / 2 - 1, hi2(1, (bw - 4) / 4 - 2), 1, 1);
    }
    if (kind == 9)
        for (sd = -1; sd <= 1; sd += 2) {               /* two hands */
            const double wl = sd < 0 ? mid - H0 * 1.35 - 3 : mid + H0 * 1.35, edge = cx + sd * W / 2, xa = sd < 0 ? wl + 3 : edge, xb = sd < 0 ? edge : wl;
            rect(p, xa, cy, xb - xa, 1, 1);
            slab(p, wl, cy - H * 0.26, 3, H * 0.52);
        }
    if (kind == 11)
        for (i = 0; i < 5; i++)
            rect(p, mid + (hash1(i + 3) - 0.5) * H0 * 2.6 + sin(t * 0.5 + i) * 2, fl - H0 * (0.15 + 1.35 * hash1(i + 43)) + sin(t * 0.7 + i * 2) * 2, 1, 1, 1);
    if (hot > 0.04) {                                   /* HEAT, over the middle: flames under it, as high as it is hot */
        const double base = lo2(fl, hi2(bl[1], br[1]) + H0 * 0.2 + 2);
        for (i = 0; i < 5; i++) {
            const double f = hot * H0 * 0.3 * (0.5 + 0.5 * sin(t * 11 + i * 2.4) * sin(t * 7 + i)) * (1 - fabs(i - 2.0) / 5), x = cx + (i - 2.0) * W * 0.84 / 5;
            for (j = 0; j < f + 1; j++) {
                const double e = 1 - j / (f + 1), g = j / (f + 1);
                if ((j + i) % 2 == 0)
                    rect(p, x - e + sin(t * 9 + i + j * 0.5) * g * 1.5, base - j - 1, hi2(1, 2 * e), 1, 1);
            }
        }
    }
    /* ---- the water's own up, and how high it stands */
    nx = sin(T[BKT_PHI]), ny = cos(T[BKT_PHI]), spanA = fabs(nx) * K.Wi, spanB = fabs(ny) * K.Hi, lo = -(spanA + spanB) / 2, sm = lo2(spanA, spanB) + 0.001, lg = hi2(spanA, spanB), wv = lo2(0.99, water);
    K.T0 = wv < sm / (2 * lg) ? sqrt(2 * sm * lg * wv) : wv < 1 - sm / (2 * lg) ? wv * lg + sm / 2 : spanA + spanB - sqrt(2 * sm * lg * (1 - wv));
    K.blob = lo2(1.08, sqrt(4 * water / PI));
    spin = kind == 8 ? T[BKT_A] * (1 - cold) : 0, rough = lo2(1, water * 3), frost = cold > 0.94 ? 1e9 : cold * cold * K.T0 * 0.9;
    {                                                   /* ---- the picture of it, dot by dot: every one asks where it is inside the tank */
        const int n = (int)ceil(hypot(W, H)) + 6, ox = (int)rnd(cx - n / 2.0), oy = (int)rnd(cy - n / 2.0);
        const double ring = T[BKT_LOUD] > 0.012f && ((int)floor(t * 30) & 1) ? 0.7 : 0;
        for (j = 0; j < n; j++)
            for (i = 0; i < n; i++) {
                const int X = ox + i, Y = oy + j;
                const double dx = X + 0.5 - cx, dy = cy - (Y + 0.5), lx = dx * K.ca - dy * K.sa, ly = dx * K.sa + dy * K.ca, al = fabs(lx), top = hh - ly, bot = ly + hh;
                double e, u, f, q;
                if (X < 0 || Y < 0 || X >= w || Y >= h || top < 0 || bot < 0)
                    continue;
                e = wide(k, ly);
                if (al > e + (top < 1 && !K.lid ? 1 : 0))
                    continue;
                if (al + ring > e - 1 || bot < 1 || (K.lid && top < 1)) {
                    g_set(s, x0 + X, y0 + Y, 1);
                    continue;
                }
                if (water < 0.01)
                    continue;
                /* how far under the surface it is; 0 or less is out of it */
                u = lo2(1, hi2(0, (lx * ny - ly * nx) / K.Wi + 0.5));
                f = K.T0 + (0.07 * H * T[BKT_S2] * cos(TAU * u) + (hot > 0.4 ? (hot - 0.4) * 0.05 * H * sin(u * 40 + t * 23) : 0)) * rough
                    + (spin != 0 ? spin * 1.25 * H * lo2(water, 1 - water * 0.75) * (pow(fabs(2 * u - 1), 0.7) - 0.59) : 0) - (lx * nx + (ly - K.oy) * ny - lo);
                q = f / hi2(1, K.T0);
                if (K.air > 0.01) {
                    const double qx = lx / (K.Wi / 2), qy = ly / (K.Hi / 2), d = hypot(qx, qy), a = atan2(qy, qx), rr = K.blob * (1 + 0.1 * sin(3 * a + 2.2 * t) + 0.07 * sin(5 * a - 3.1 * t));
                    f = f * (1 - K.air) + (rr - d) * K.Hi / 2 * K.air;
                    if (K.air > 0.5) q = 1 - d / rr;
                }
                if (f <= 0)
                    continue;
                if (f < 1 || (frost > 0.5 && f < frost ? (X + 2 * Y) % 5 == 0 : liquid == 2 || q > 0.8 ? (X + Y) % 2 == 0 : (X + (Y & 1) * 2) % 4 == 0 && (liquid != 1 || Y % 2 == 0)))
                    g_set(s, x0 + X, y0 + Y, 1);
            }
    }
    if (spin != 0)                                      /* what goes round in a whirl */
        for (i = 0; i < 8; i++) {
            const double a = TAU * (T[BKT_P] + i / 7.0) + i, d = 0.12 + 0.1 * i, len = hi2(1, fabs(cos(a)) * H * 0.22 * spin);
            dab(k, cx + (0.16 + 0.32 * d) * K.Wi * sin(a) - len / 2, cy + H / 2 - 1 - d * K.T0 * 0.8, (int)rnd(len), 1);
        }
    for (i = 0; i < (int)T[BKT_NST] && i < 6; i++) {    /* the stones */
        const float *c = T + BKT_ST + 3 * i;
        double X, Y;
        place(k, spin != 0 ? 0.5 + (0.44 * sin(TAU * (T[BKT_P] - i / 4.0)) * spin + (c[0] - 0.5) * (1 - spin)) : c[0], c[1], 1.5, 1, 1.5, q2);
        X = rnd(q2[0]), Y = rnd(q2[1]);
        if (stones == 2) rect(p, X - 1, Y, 3, 1, 1);
        else rect(p, X - 1, Y - 1, 2, 2, 1);
        if (c[2] >= 0 && c[2] < 0.12f)
            star(p, X, Y, c[2] + 0.02);
    }
    for (i = 0; i < (int)bubs[0] && i < BK_VBUBS; i++)
        if (!(bubs[3 + 3 * i] > 0)) {
            place(k, bubs[1 + 3 * i], bubs[2 + 3 * i], 2, 0, 2, q2);
            dab(k, q2[0], q2[1], liquid == 3 ? 5 : 1, liquid == 3 ? 5 : 1);
        }
    fishes(k, spin, cold);
    if (kind == 6)
        for (sd = -1; sd <= 1; sd += 2) {               /* wheels */
            const double r = H0 * 0.1, a = a0 ? T[BKT_P] * 40.0 : 0;
            double y;
            out(k, sd * lo2(H0 * 0.37, wide(k, -hh) * 0.8), -H / 2, q2);
            for (y = -r; y <= r; y++) {
                const double e = sqrt(hi2(0, r * r - y * y));
                rect(p, q2[0] - e, q2[1] + r + y, 2 * e, 1, 1);
            }
            rect(p, q2[0] + cos(a) * r * 0.6, q2[1] + r + sin(a) * r * 0.6, 1, 1, 0);
        }
    if (kind == 5)
        slab(p, cx - 2, cy - 2, 4, 4);
    if (kind == 7 && T[BKT_Z] <= 0.5f)
        post(p, mid, beam, fl, H0);
    if (T[BKT_CRACK] > 0.02f)                           /* cracks: each longer as CRACK goes up */
        for (i = 0; i < 4; i++) {
            const double len = hi2(0, lo2(1, T[BKT_CRACK] * 1.7 - i * 0.22)) * (NCR[i] - 1);
            for (j = 0; j < len; j++) {
                const double u = lo2(1, len - j), *a = CRACKS[i][j], *b = CRACKS[i][j + 1], ea = 2 * wide(k, a[1] * H) - 1, eb = 2 * wide(k, b[1] * H) - 1;
                double c0[2], c1[2];
                out(k, a[0] * ea, a[1] * (H - 1), c0), out(k, (a[0] + (b[0] - a[0]) * u) * eb, (a[1] + (b[1] - a[1]) * u) * (H - 1), c1);
                line(p, c0[0], c0[1], c1[0], c1[1]);
            }
        }
    if (rub > 0.02)                                     /* RUB: a light that goes round the rim */
        for (i = 1; i >= 0; i--) {
            const double a = t * (2.2 + 2 * rub) - i * 0.12;
            out(k, rim * 0.98 * sin(a), hh + 1 - cos(a) * 0.5, q2), rect(p, q2[0] - 1, q2[1] - 1, 2, 2, 1);
        }
    for (i = 0; i < (int)rain[0] && i < BK_VRAIN; i++) {     /* RAIN: each drop falls to where it lands as it is heard */
        const double X = cx + (rain[1 + 3 * i] - 0.5) * W * 0.92, age = rain[2 + 3 * i], to = lo2(tl[1], tr[1]) + (K.lid ? 0 : H * (1 - lo2(1, water)) * 0.9), u = 1 + age / 0.12;
        if (age < 0) {
            if (u > 0)
                rect(p, X, u * u * to, 1, 3, 1), rect(p, X, u * u * to + 2, 1, 1, 1);
        } else if (age < 0.12)
            for (sd = -1; sd <= 1; sd += 2)
                for (j = 1; j < 3; j++)
                    rect(p, X + sd * (1 + age * 40 * j) * 0.7, to - 1 - age * 26 / j, 1, 1, 1);
    }
    if (!K.lid && cold < 0.7 && spl >= 0 && spl < 0.6 && spa > 0.08)      /* what is thrown up: drops that leave the rim and fall */
        for (i = 0; i < 7; i++) {
            const double vx = (hash1(i + T[BKT_SPN] * 9.0) - 0.5) * 2.2, vy = 0.7 + 1.9 * hash1(i * 3 + 50 + (double)T[BKT_SPN]), s2 = spl - 0.05 * hash1(i + 70);
            const double X = cx + (vx * s2 + (hash1(i + 9) - 0.5) * 0.8) * H0, Y = tl[1] * 0.5 + tr[1] * 0.5 - (vy * s2 - 4.2 * s2 * s2) * H0 * lo2(1, spa * 1.4);
            if (Y < fl && s2 > 0.02)
                rect(p, X, Y, 1, 1, 1);
        }
    if ((kind == 4 || kind == 10 || kind == 3) && spl >= 0 && spl < 0.25 && spa > 0.08 && T[BKT_Y] < 0.5f)
        for (sd = -1; sd <= 1; sd += 2)
            for (i = 0; i < 5; i++)
                rect(p, cx + sd * (W * 0.5 + (0.1 + spl * 3) * H0 * (0.4 + 0.3 * i)), fl - (1 + (i & 1) * 2) - i, 1, 1, 1);
    if (T[BKT_RIP] >= 0 && T[BKT_RIP] < 0.5f)           /* RIPPLE goes on to the next */
        for (sd = -1; sd <= 1; sd += 2)
            for (j = -3; j <= 3; j++)
                rect(p, cx + sd * (W / 2 + 3 + T[BKT_RIP] * 50.0 - abs(j) * 0.7), cy + j * 2, 1, 2, 1);
    {                                                   /* the ear: on its wire, in the tank with everything else. Under water it lights */
        const double ey = T[BKT_EARY] - 0.5, ex = (T[BKT_EARX] - 0.5) * 2;
        double X, Y, r[2];
        out(k, ex * hi2(0, wide(k, ey * H) - 4), ey * (H - 7), q2), X = rnd(q2[0]), Y = rnd(q2[1]);
        out(k, ex * rim * 0.9, hh + 3, r), line(p, X, Y - 2, r[0], r[1]);
        rect(p, X - 2, Y - 3, 5, 6, 0), rect(p, X - 1, Y - 2, 3, 4, 1), rect(p, X, Y - 1, 1, 2, 0);
        if (T[BKT_UNDER] > 0.5f)
            for (sd = -1; sd <= 1; sd += 2)
                rect(p, X + sd * (3 + (int)floor(t * 5) % 2), Y - 1, 1, 2, 1);
    }
}

/* ------------------------------------------------------------------ DICE and UNDO, twice their size */
void bk_die(gfx *s, int x, int y, int n)                /* a die from the front, 24 by 24, its face 1..6 */
{
    static const char *const PIPS[7] = { "", "11", "0022", "001122", "00200222", "0020110222", "002001210222" };
    const char *q;
    g_fill(s, x + 4, y + 4, 24, 24, 1);
    for (q = PIPS[n % 7]; *q; q += 2)
        g_fill(s, x + 8 + (q[0] - '0') * 6, y + 8 + (q[1] - '0') * 6, 4, 4, 0);
}
void bk_back(gfx *s, int x, int y)                      /* the arrow back */
{
    static const char *const A[8] = { "....#.......", "...##.......", "..#########.", "...##.....##", "....#......#", "...........#", "..........##", "...#######.." };
    int i, j;
    for (j = 0; j < 8; j++)
        for (i = 0; i < 12; i++)
            if (A[j][i] == '#')
                g_fill(s, x + 2 * (2 + i), y + 2 * (4 + j), 2, 2, 1);
}
