/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of BAD RECEPTION (docs/M0-AUDIT.md 808): a radio whose stations are the song's tracks. No sound card.
 *
 *   fd-badrectest --cases DIR   every case of tests/badrec/ref.mjs played on the class itself, into DIR/<case>.f32
 *   fd-badrectest --bench       what it costs, a block of 128 at its worst
 *   fd-badrectest --export FILE a song with it, from a new engine, as a WAV file: made twice it is the same file
 *   fd-badrectest [DIR]         the rest: its choices against DIR/choices.txt, its words, its stations, their hits, NOTES, the project's file */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "scenes.h"
#include "device.h"
#include "badrec.h"
#define RX_MAX_OF(id) (dev_param(r_type(DT_BADREC)->dev, id)->kind == K_CONT ? 0 : (int)dev_param(r_type(DT_BADREC)->dev, id)->max)

static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static char d[1200], g_dir[400] = "build/badrec";
static FILE *from(const char *name) { char p[600]; snprintf(p, sizeof p, "%s/%s", g_dir, name); return fopen(p, "r"); }
extern const fd_inclass E_BADREC;

/* ------------------------------------------------------------------ the class by itself, its stations read from a file */
#define STEP117 5625
static float *g_st;                                     /* eight stations, left then right, g_len frames each */
static long g_len, g_at;
static int g_gone;                                      /* stations that are gaps, a bit each */
static const float *st_air(int k, int side)
{
    static float b[8][2][512];
    const float *s = g_st + (k * 2 + side) * g_len;
    const long at = g_at % g_len;
    long i;
    if (g_gone >> k & 1)
        return 0;
    if (at + 512 <= g_len)
        return s + at;
    for (i = 0; i < 512; i++)                           /* (round the end) */
        b[k][side][i] = s[(at + i) % g_len];
    return b[k][side];
}
static int st_is(int t, int k) { (void)t; return g_gone >> k & 1 ? RXS_SELF : RXS_LIVE; }
static int st_why(int t, int k) { (void)t, (void)k; return RXW_OFF; }
typedef struct { int k, s, pitch; float v, len, gap; } hitrow;
static hitrow *g_hit;
static int g_nhit;
static int stations_in(void)
{
    FILE *f = from("stations.f32");
    char line[200];
    long n;
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END), n = ftell(f), rewind(f), g_st = malloc((size_t)n), g_len = n / 4 / 16;
    if (fread(g_st, 1, (size_t)n, f) != (size_t)n) { fclose(f); return 0; }
    fclose(f), f = from("hits.txt"), g_hit = malloc(sizeof *g_hit * 2000);
    while (f && fgets(line, sizeof line, f) && g_nhit < 2000)
        g_nhit += sscanf(line, "%d %d %f %f %f %d", &g_hit[g_nhit].k, &g_hit[g_nhit].s, &g_hit[g_nhit].v, &g_hit[g_nhit].len, &g_hit[g_nhit].gap, &g_hit[g_nhit].pitch) == 6;
    if (f)
        fclose(f);
    return g_nhit;
}
typedef struct { long at; int w, a, s; float b; } ev;
typedef struct { void *z; float v[FD_NINSTV]; int uni, block; ev e[64]; int ne; long n; } rig;
static void rig_read(rig *g, const char *name)
{
    char p[100], line[600], *s;
    FILE *f;
    int i;
    snprintf(p, sizeof p, "%s.txt", name), f = from(p), g->ne = 0;
    if (!f || fscanf(f, "%ld %d\n", &g->n, &g->uni) != 2 || !fgets(line, sizeof line, f))
        exit(2);
    for (s = line, i = 0; i < RX_NP; i++)
        g->v[i] = strtof(s, &s);
    while (fgets(line, sizeof line, f)) {
        ev *e = &g->e[g->ne++];
        if (sscanf(line, "%ld %d %d %f %d", &e->at, &e->w, &e->a, &e->b, &e->s) < 4)
            exit(2);
    }
    fclose(f);
}
static void rig_run(rig *g, float *o)                   /* from Play, in blocks of g->block, cut where something is played */
{
    static const float none[FD_NINSTV];
    const int loops = 100;
    long at = 0, told = -1;
    int i = 0, k, j;
    float l[512], r[512];
    P.t[0].sblob[RXB_UNI] = (int16_t)g->uni, P.bpm = 117.6f, P.root = 7, P.scale = 1;
    g->z = calloc(1, E_BADREC.state_size), rx_bind(g->z, 0), rx_epoch();
    while (at < g->n) {
        long stop = at + g->block < g->n ? at + g->block : g->n;
        fd_inctx x = { FD_SR, 117.6f, (double)at / STEP117 / 4, g->v, { 0, 0 }, 1, 0 };
        (void)loops;
        for (; i < g->ne && g->e[i].at <= at; i++) {
            const ev *e = &g->e[i];
            if (e->w == 2) {
                float lv[FD_NINSTV] = { 0 };
                uint32_t lw[FD_NINSTV / 32] = { 1u << e->a };
                lv[e->a] = e->b, E_BADREC.lockw(g->z, lw, lv);
            } else if (e->w) {
                const uint32_t lw[FD_NINSTV / 32] = { 0 };
                const fd_noteon n = { e->a, (int)e->b, 0, 0, none, lw };
                E_BADREC.note_on(g->z, &x, &n);
            } else
                E_BADREC.note_off(g->z, &x, e->a);
        }
        if (i < g->ne && g->e[i].at < stop)
            stop = g->e[i].at;
        for (;; told++) {                               /* the hits that fall in this block and the grid's next line, told before it as the sequencer tells them */
            const long s = told + 1;
            if (s * STEP117 >= stop + 32)
                break;
            for (j = 0; j < g_nhit; j++)
                if (g_hit[j].s == s % (g_len / STEP117) && !(g_gone >> g_hit[j].k & 1))
                    rx_tell(g_hit[j].k, (double)s, g_hit[j].v, g_hit[j].len, g_hit[j].gap, g_hit[j].pitch);
        }
        memset(l, 0, sizeof l), memset(r, 0, sizeof r), g_at = at;
        E_BADREC.render(g->z, &x, l, r, (int)(stop - at));
        for (k = 0; k < stop - at; k++)
            o[2 * (at + k)] = l[k], o[2 * (at + k) + 1] = r[k];
        at = stop;
    }
    rx_unbind(g->z), free(g->z), g->z = 0;
}
static int each_case(int (*f)(rig *g, const char *name))
{
    FILE *l = from("cases.txt");
    char name[40];
    int n = 0;
    while (l && fscanf(l, "%39s", name) == 1) {
        static rig g;
        memset(&g, 0, sizeof g), rig_read(&g, name), g.block = 128, n += f(&g, name);
    }
    if (l)
        fclose(l);
    return n;
}
static int one_case(rig *g, const char *name)
{
    char p[600];
    float *o = malloc(sizeof *o * 2 * (size_t)g->n);
    FILE *f;
    rig_run(g, o), snprintf(p, sizeof p, "%s/%s.f32", g_dir, name), f = fopen(p, "wb");
    fwrite(o, sizeof *o, 2 * (size_t)g->n, f), fclose(f), free(o);
    return 1;
}
static char g_bad[200];
static int one_blocks(rig *g, const char *name)         /* the same bits whatever the blocks are */
{
    static const int B[] = { 32, 37, 512 };
    float *a = malloc(sizeof *a * 2 * (size_t)g->n), *b = malloc(sizeof *b * 2 * (size_t)g->n);
    long i, w = 0;
    int k, bad = 0;
    rig_run(g, a);
    for (k = 0; k < 3; k++) {
        g->block = B[k], rig_run(g, b);
        for (i = 0; i < 2 * g->n && a[i] == b[i]; i++)
            ;
        if (i < 2 * g->n && !bad++)
            w = i / 2, snprintf(g_bad, sizeof g_bad, "; %s in blocks of %d differs from %.3f s on", name, B[k], (double)w / FD_SR);
    }
    free(a), free(b);
    return !bad;
}
static double now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e6 + (double)t.tv_nsec / 1e3; }
static double g_us[2];
static int g_times = 3;
static int one_bench(rig *g, const char *name)
{
    float *o = malloc(sizeof *o * 2 * (size_t)g->n);
    double best = 1e9, t;
    int i;
    (void)name;
    for (i = 0; i < g_times; i++)
        t = now_us(), rig_run(g, o), t = now_us() - t, best = t < best ? t : best;
    best /= (double)g->n / 128, g_us[0] += best / 24, g_us[1] = best > g_us[1] ? best : g_us[1];
    free(o);
    return 1;
}

/* ------------------------------------------------------------------ its choices, against the approved ones */
static void t_choices(void)
{
    FILE *f = from("choices.txt");
    static char line[4000];
    int nh = 0, nu = 0, nt = 0, nn = 0, nc = 0, bad = 0, i;
    d[0] = 0;
    while (f && fgets(line, sizeof line, f)) {
        char *s = line + 2;
        if (line[0] == 'h') {
            int a = (int)strtol(s, &s, 10), b = (int)strtol(s, &s, 10), c = (int)strtol(s, &s, 10);
            nh++, bad += rx_hash(a, b, c) * 4294967296.0 != strtod(s, &s);
        } else if (line[0] == 'u') {
            rx_uni u;
            int w = 0;
            rx_universe((int)strtol(s, &s, 10), &u), nu++;
            for (i = 0; i < 8; i++) w |= u.order[i] != strtol(s, &s, 10);
            for (i = 0; i < 8; i++) w |= u.side[i] != strtol(s, &s, 10);
            for (i = 0; i < 8; i++) w |= fabs(u.place[i] - strtod(s, &s)) > 1e-11;
            for (i = 0; i < 8; i++) w |= fabs(u.pow[i] - strtod(s, &s)) > 1e-11;
            bad += w;
        } else if (line[0] == 't' || line[0] == 'n') {
            const int nudge = line[0] == 'n', n = (int)strtol(s, &s, 10), want = nudge ? (int)strtol(s, &s, 10) : 0;
            float v[RX_NP];
            int got = 0, w = 0;
            for (i = 0; i < RX_NP; i++)
                v[i] = dev_param(r_type(DT_BADREC)->dev, i)->def;
            rx_throw(nudge ? 1 + n % 1023 : n, v);
            if (nudge)
                got = rx_nudge(v, n * 977);
            for (i = 0; i < RX_NP; i++)
                w |= fabs((double)v[i] - strtod(s, &s)) > 1.3e-7;
            bad += w || got != want, nt += !nudge, nn += nudge;
        } else if (line[0] == 'c') {
            extern int rx_cells(int uni, const float *v, long s0, int n, char *out);
            const int n = (int)strtol(s, &s, 10);
            const long s0 = strtol(s, &s, 10);
            float v[RX_NP];
            char out[500];
            for (i = 0; i < RX_NP; i++)
                v[i] = strtof(s, &s);
            rx_cells(n, v, s0, 100, out);
            if (strncmp(out, s + 1, 400) && !bad++)
                snprintf(d, sizeof d, "; universe %d at %ld: %.40s, not %.40s", n, s0, out, s + 1);
            nc += 100;
        }
    }
    if (f)
        fclose(f);
    snprintf(line, sizeof line, "%d hashes, %d universes, %d throws, %d nudges, %d cells; %d wrong%s", nh, nu, nt, nn, nc, bad, d);
    ok("every choice is the approved mockup's", nh == 4000 && nu == 1024 && nt == 1023 && nn == 1024 && nc == 200000 && !bad, line);
}


/* ------------------------------------------------------------------ in the whole engine: eight tracks, the last one's a radio */
static char why[80];
static int full(int op, int flags, int t, int c, int dv, int a, int b, int dd, float v, const void *blob, int nb)
{
    const fd_cmd k = { (uint16_t)op, (uint16_t)flags, 0, (int16_t)t, (int16_t)c, (int16_t)dv, -1, a, b, dd, v };
    fd_reply r;
    const int done = fd_cmd_apply(&k, blob, nb, &r);
    snprintf(why, sizeof why, "%s", r.err);
    return done ? r.result : -1000;
}
#define C(op, t, c, a, b, dd, v) full(op, 0, t, c, -1, a, b, dd, v, 0, 0)
#define T 7
#define STEPS(n) ((double)(n) * STEP117 / FD_SR)
static uint32_t g_seed = 1;
static unsigned any(unsigned n) { g_seed = g_seed * 1664525u + 1013904223u; return (g_seed >> 8) % n; }
static void blocks(long n) { while (n-- > 0) w_render(128); }
static void roll(double seconds) { blocks((long)(seconds * FD_SR / 128 + 0.5)); }
static void real(void) { rx_air = x_key_at, rx_station_is = rx_is_to, rx_why = rx_why_not; }
/* what every track's clip started, and what the radio was told, as they come */
typedef struct { int t, pitch, vel; int64_t tick; } tapped;
static tapped TAP[60000];
static int g_ntap;
static void tap(int t, int pitch, int vel, int64_t tick) { if (g_ntap < 60000) TAP[g_ntap++] = (tapped){ t, pitch, vel, tick }; }
typedef struct { int k, pitch; double at; float v, len, gap; } told;
static told TOLD[60000];
static int g_ntold;
static void tell(int k, double at, float v, float len, float gap, int pitch) { if (g_ntold < 60000) TOLD[g_ntold++] = (told){ k, pitch, at, v, len, gap }; }
static void put(int t, int c, int step, int pitch, int vel, float len) { C(FC_NOTE_PUT, t, c, step, pitch, vel, len * 24); }
static void val_to(int id, float v) { full(FC_PARAM_SET, 0, T, -1, DV_SOUND, id, -1, 0, v, 0, 0); }
static void universe_to(int n) { P.t[T].sblob[RXB_UNI] = (int16_t)n; }
/* the song: the eight made-up stations' notes on seven synths that hold a note as long as it lasts, all muted; a radio on the last track */
static void song(void)
{
    int t, i;
    w_new(), w_bpm(117.6f), g_ntap = g_ntold = 0;
    for (t = 0; t < FD_NT; t++) {
        C(FC_TRACK_TYPE, t, -1, 0, 0, 0, 0), w_engine(t, t == T ? EN_BADREC : EN_SUB, 0);
        C(FC_TRACK_CLEAR, t, -1, 1, 0, 0, 0);
        C(FC_CLIP_LEN, t, 0, 32, 0, 0, 0);
        if (t != T) {
            w_set(t, DV_SOUND, SY_AA, 0), w_set(t, DV_SOUND, SY_AS, 1), w_set(t, DV_SOUND, SY_AR, 0.1f);
            C(FC_TRACK_MUTE, t, -1, 1, 0, 0, 0);
        }
    }
    for (i = 0; i < g_nhit; i++)
        if (g_hit[i].k != T)
            put(g_hit[i].k, 0, g_hit[i].s, g_hit[i].pitch, (int)(g_hit[i].v * 127 + 0.5f), g_hit[i].len);
    for (t = 0; t < FD_NT; t++)
        C(FC_LAUNCH, t, 0, 1, 0, 0, 0);
    w_play(0);
}
static int row_of(int k, int s) { int i; for (i = 0; i < g_nhit; i++) if (g_hit[i].k == k && g_hit[i].s == s) return i; return -1; }
static int pick_of(int m, int r, int s)                 /* radio.js's pick(): the row of the tune's note that the beat's hit at step s plays; -1 none */
{
    int a[8], b[8], na = 0, nb = 0, i, j, w = s / 8;
    for (j = w * 8; j < w * 8 + 8; j++) {
        if ((i = row_of(m, j)) >= 0) a[na++] = i;
        if (row_of(r, j) >= 0) b[nb++] = j;
    }
    for (i = 0; i + 1 < nb && b[i + 1] <= s; i++)
        ;
    if (na)
        return a[na <= nb ? i % na : i * na / nb];
    for (j = 1; j <= 32; j++)
        if ((i = row_of(m, (w * 8 - j + 64) % 32)) >= 0)
            return i;
    return -1;
}
static int check_deal(int uni, int bars, int *dealt)    /* a universe played: every note of every station against what the approved mockup's rule says */
{
    static rx_now N[4000];
    static int seen[60000];
    const int steps = bars * 16;
    int s, i, k, bad = 0;
    int64_t from0;
    song(), universe_to(uni), val_to(RX_HOW, RXH_NOTES), val_to(RX_RECEP, 0.3f), val_to(RX_BORROW, 1), val_to(RX_LENGTH, 0.4f), val_to(RX_GRID, (float)(uni % 4));
    val_to(RX_TUNE, (float)rx_hash(uni, 3, 77)), val_to(RX_REACH, 0.8f);
    val_to(RX_DRIFT, 0), val_to(RX_FADE, 0);           /* (the needle stands: a cell that changes in the middle of a sixteenth has a check of its own, t_change) */
    q_tap = tap, w_play(1), w_render(128), from0 = Q.tick - q_song_tick();
    for (s = 0, i = 1; s < steps; i++) {
        if ((long)i * 128 >= (long)s * STEP117 + 128)   /* (the choices of a sixteenth stay as they are till the next: nobody touches it) */
            rx_now_of(T, &N[s++]);
        if (s < steps)
            w_render(128);
    }
    q_tap = 0, w_play(0), memset(seen, 0, sizeof seen);
    for (s = 0; s < steps - 1; s++)
        for (k = 0; k < T; k++) {
            const int moved = N[s].way == RXH_NOTES && N[s].m == k, at = s % 32, hit = moved ? row_of(N[s].r, at) >= 0 : row_of(k, at) >= 0, row = !hit ? -1 : moved ? pick_of(k, N[s].r, at) : row_of(k, at);
            const int again = s && !moved && N[s - 1].way == RXH_NOTES && N[s - 1].m == k;      /* (the cell is over: what it would be holding is struck again) */
            int n = 0, right = 0;
            for (i = 0; i < g_ntap; i++) {
                const double p = (double)(TAP[i].tick - from0) / FD_STEP;
                if (TAP[i].t != k || p < s - 0.05 || p >= s + 0.95)
                    continue;
                if (again && fabs(p - s) < 0.05 && !(row >= 0 && TAP[i].pitch == g_hit[row].pitch)) {
                    int j, held = 0;
                    for (j = 1; j < 32; j++) { const int q = row_of(k, (at - j + 32) % 32); held |= q >= 0 && s >= j && g_hit[q].pitch == TAP[i].pitch && g_hit[q].len > (float)j + 0.95f; }
                    bad += !held;
                    continue;
                }
                n++, right += row >= 0 && TAP[i].pitch == g_hit[row].pitch && fabs(p - s) < 0.05;
            }
            if (row >= 0 && N[s].way == RXH_NOTES && moved && at / 8 == 0 && s < 8 && row_of(k, row >= 0 ? g_hit[row].s : 0) >= 0 && g_hit[row].s >= 8)
                continue;                               /* (the tune rests in the song's first half bar: nothing has been played that could be again) */
            *dealt += moved && hit;
            if ((row >= 0) != (n == 1) || right != n) {
                if (!bad++)
                    snprintf(d, sizeof d, "; universe %d, sixteenth %d, station %d (%s; tune %d beat %d): %d notes, %d of them right, not %d", uni, s, k, moved ? "dealt" : "its own", N[s].m, N[s].r, n, right, row >= 0);
            }
        }
    return bad;
}
static void t_deal(void)
{
    char line[1300];
    int u, bad = 0, dealt = 0;
    d[0] = 0;
    for (u = 1; u <= 80; u++)
        bad += check_deal(u * 12, 8, &dealt);
    snprintf(line, sizeof line, "80 universes of 8 bars, %d notes dealt; %d sixteenths wrong%s", dealt, bad, d);
    ok("NOTES deals the approved mockup's notes, and every other one is its own track's", dealt > 1000 && !bad, line);
}

/* ---- a station's hits: each once, at its own time, as hard and as long as it was played, with the gap to the next */
static int told_is(int i, int k, double at, float v, float len, float gap, int pitch)
{
    const told *q = &TOLD[i];
    const int right = i < g_ntold && q->k == k && fabs(q->at - at) < 0.03 && fabs((double)(q->v - v)) < 0.005 && fabs((double)(q->len - len)) < 0.03 && fabs((double)(q->gap - gap)) < 0.05 && q->pitch == pitch;
    if (!right && !d[0])
        snprintf(d, sizeof d, "; hit %d of %d: station %d at %.3f, %.2f hard, %.2f long, %.2f to the next, note %d; not %d at %.3f, %.2f, %.2f, %.2f, %d", i, g_ntold, q->k, q->at, (double)q->v, (double)q->len, (double)q->gap, q->pitch, k, at,
                 (double)v, (double)len, (double)gap, pitch);
    return right;
}
static void merge(void)                                 /* a chord's notes are told one by one: here, as the radio takes them */
{
    int i, n = 0;
    for (i = 0; i < g_ntold; i++)
        if (n && TOLD[n - 1].k == TOLD[i].k && TOLD[i].at - TOLD[n - 1].at < 0.25)
            TOLD[n - 1].v = fmaxf(TOLD[n - 1].v, TOLD[i].v), TOLD[n - 1].len = fmaxf(TOLD[n - 1].len, TOLD[i].len), TOLD[n - 1].pitch = TOLD[i].pitch > TOLD[n - 1].pitch ? TOLD[i].pitch : TOLD[n - 1].pitch;
        else
            TOLD[n++] = TOLD[i];
    g_ntold = n;
}
static void bare(void)                                  /* the song without a note, the needle on the first two stations */
{
    int t;
    song();
    for (t = 0; t < T; t++)
        C(FC_TRACK_CLEAR, t, -1, 1, 0, 0, 0), C(FC_CLIP_LEN, t, 0, 16, 0, 0, 0);
    val_to(RX_DRIFT, 0), val_to(RX_FADE, 0), val_to(RX_TUNE, 0.12f), val_to(RX_RECEP, 0.5f), val_to(RX_LOCK, 0), val_to(RX_REACH, 1);
}
static void listen(double steps) { g_ntold = 0, rx_tap = tell, w_play(1), roll(STEPS(steps)), rx_tap = 0, w_play(0), merge(); }
static void t_hits(void)
{
    int good, i, n;
    char line[1500];
    d[0] = 0;
    bare(), put(0, 0, 0, 40, 100, 2), put(0, 0, 0, 47, 60, 3), put(0, 0, 0, 52, 90, 1), put(0, 0, 6, 45, 127, 1), put(1, 0, 4, 60, 64, 4);
    P.t[0].clip[0].n[3].micro = 8;                      /* (a third of a step late) */
    listen(16);
    good = g_ntold == 3 && told_is(0, 0, 0, 100 / 127.0f, 3, 6 + 8.0f * FD_MICRO / FD_STEP, 52) && told_is(1, 1, 4, 64 / 127.0f, 4, 16, 60) && told_is(2, 0, 6 + 8.0 * FD_MICRO / FD_STEP, 1, 1, 10 - 8.0f * FD_MICRO / FD_STEP, 45);
    snprintf(line, sizeof line, "a chord, a late note, two stations%s", d);
    ok("a chord is one hit, the hardest and the longest of it; a late note is late", good, line);
    d[0] = 0, bare(), put(0, 0, 0, 40, 100, 4), put(0, 0, 4, 43, 100, 4), w_trig(0, 0, 0, 2, 3), w_trig(0, 0, 4, 0, 50);         /* a ratchet of three; a step that falls one time in two */
    listen(64 * 16);
    for (i = n = 0; i < g_ntold; i++)
        n += fabs(fmod(TOLD[i].at, 16) - 4) < 0.05;
    good = g_ntold == 3 * 64 + n && n > 16 && n < 48 && told_is(0, 0, 0, 100 / 127.0f, 0.25f, 1 / 3.0f, 40) && told_is(1, 0, 1 / 3.0, 100 / 127.0f, 0.25f, 1 / 3.0f, 40) && told_is(2, 0, 2 / 3.0, 100 / 127.0f, 0.25f, 4 - 2 / 3.0f, 40);
    snprintf(line, sizeof line, "a ratchet 3 times, a step of 50%% %d times in 64 bars%s", n, d);
    ok("a ratchet is as many hits; a step that does not fall is none", good, line);
    /* a kit: its pads together one beat; a pad that is muted strikes nothing */
    d[0] = 0, bare(), C(FC_TRACK_TYPE, 0, -1, 2, 0, 0, 0), C(FC_LAUNCH, 0, 0, 1, 0, 0, 0), put(0, 0, 0, 36, 127, 1), put(0, 0, 0, 38, 90, 1), put(0, 0, 2, 42, 80, 1), put(0, 0, 4, 38, 70, 1), C(FC_PAD_MUTE, 0, -1, 42 - 36, 1, 0, 0);
    C(FC_TRACK_MUTE, 0, -1, 1, 0, 0, 0), listen(16);
    good = g_ntold == 2 && told_is(0, 0, 0, 1, 1, 4, 38) && told_is(1, 0, 4, 70 / 127.0f, 1, 12, 38);
    snprintf(line, sizeof line, "three steps, one of them a muted pad's: %d hits%s", g_ntold, d);
    ok("a kit's pads are one beat, a muted pad none", good, line);
    /* a note by hand, and one that arrives through a MIDI effect of its own time */
    d[0] = 0, bare(), g_ntold = 0, rx_tap = tell, w_play(1), roll(STEPS(5.5)), C(FC_PAD, 2, -1, 65, 77, 0, 0), roll(STEPS(3)), C(FC_PAD, 2, -1, 65, 0, 0, 0), roll(STEPS(4)), rx_tap = 0, w_play(0), merge();
    good = g_ntold == 1 && told_is(0, 2, TOLD[0].at, 77 / 127.0f, 1, 16, 65) && fabs(TOLD[0].at - 5.5) < 0.05;
    snprintf(line, sizeof line, "at %.2f sixteenths%s", TOLD[0].at, d);
    ok("a note by hand is a hit as it is played", good, line);
}
/* an audio track has no notes: eight strikes of a decaying tone, the sound of one bar */
static void t_rises(void)
{
    static const float HARD[8] = { 1, 0.5f, 0.25f, 1, 0.12f, 1, 0.5f, 1 };
    const int n = 16 * STEP117;
    float *x = malloc(sizeof *x * (size_t)n);
    char line[600], list[300] = "";
    int i, good;
    bare(), C(FC_TRACK_TYPE, 0, -1, 3, 0, 0, 0);
    for (i = 0; i < n; i++) {
        const int j = i / (2 * STEP117);
        const double t = (double)(i % (2 * STEP117)) / FD_SR;
        x[i] = (float)(0.6 * (double)HARD[j] * exp(-t * 14) * sin(2 * M_PI * 55 * t + 0.3));       /* (a low one: its own waves are no strikes) */
    }
    d_sample_set2(0, 0, x, n, 1, FD_SR, "STRIKES");
    C(FC_AUDIO_CLIP, 0, 0, 0, 0, 0, 0), C(FC_CLIP_LEN, 0, 0, 16, 0, 0, 0), C(FC_LAUNCH, 0, 0, 1, 0, 0, 0);
    g_ntold = 0, rx_tap = tell, w_play(1), roll(STEPS(16)), rx_tap = 0, w_play(0);
    good = g_ntold == 8;
    for (i = 0; i < g_ntold && i < 12; i++) {
        snprintf(list + strlen(list), sizeof list - strlen(list), " %.2f(%.2f)", TOLD[i].at, (double)TOLD[i].v);
        good &= i < 8 && fabs(TOLD[i].at - 2 * i) < 0.12 && TOLD[i].k == 0;
    }
    snprintf(line, sizeof line, "eight strikes a bar, %d told:%s", g_ntold, list);
    ok("an audio track is struck where its sound rises", good, line);

}

/* ---- NOTES and everything that ends it (the spec's 5.4). The tune is station 2, one note as long as the clip; the beat is station 0, a note on every other step; a cell is a bar */
static float loud(int t) { return d_meter(t); }        /* (a muted track's: what it would sound) */
static void held(void)
{
    int i;
    bare(), put(2, 0, 0, 62, 100, 16);
    for (i = 0; i < 16; i += 2)
        put(0, 0, i, 40, 127, 0.5f);
    for (i = 0; i < T; i++)                             /* the others have nothing: the needle has two stations and no more */
        ;
    val_to(RX_BORROW, 1), val_to(RX_HOW, RXH_NOTES), val_to(RX_LENGTH, 0.1f), g_ntap = 0, q_tap = tap;
    w_play(1), roll(STEPS(1));
    C(FC_PAD, T, -1, 62, 127, 0, 0), C(FC_PAD, T, -1, 60, 127, 0, 0);          /* two pads held: the first one's tune in the second one's beat, whatever the needle does */
    roll(STEPS(16));
}
static int way(void) { rx_now w; rx_now_of(T, &w); return w.way; }
static int since(int t, int from) { int i, n = 0; for (i = from; i < g_ntap; i++) n += TAP[i].t == t; return n; }
static void t_change(void)
{
    static const struct { const char *what; int sounds, way; } ROW[] = {        /* sounds: a while after, its own long note is heard again (1), nothing of it is (0), the dealt go on (2) */
        { "nothing done", 2, RXH_NOTES }, { "its mute taken off", 0, RXH_OPEN }, { "a solo that lets it by", 0, RXH_OPEN }, { "the pads let go", 1, -1 }, { "HOW turned to OPEN", 1, RXH_OPEN }, { "STOP", 0, -1 },
        { "its clip stopped", 0, RXH_OPEN }, { "another clip launched, an empty one", 0, RXH_OPEN }, { "another instrument in the radio's place", 1, -1 }, { "the radio's track cleared", 1, -1 }, { "the radio switched off", 1, -1 },
        { "another project", 0, -1 }, { "its sequencer switched off", 0, RXH_OPEN }, { "an arp put on it", 0, RXH_OPEN }, { "its notes sent to another track, its level at nothing", 0, RXH_OPEN } };
    char bad[900] = "";
    int i, wrong = 0;
    for (i = 0; i < (int)(sizeof ROW / sizeof ROW[0]); i++) {
        int n, was, dealt, after, w;
        float l0, l1;
        held(), n = g_ntap, roll(STEPS(1.6)), was = way(), dealt = since(2, 0), n = g_ntap;
        switch (i) {
        case 1: C(FC_TRACK_MUTE, 2, -1, 0, 0, 0, 0); break;
        case 2: C(FC_TRACK_MUTE, 2, -1, 0, 0, 0, 0), C(FC_TRACK_SOLO, 2, -1, 1, 0, 0, 0); break;
        case 3: C(FC_PAD, T, -1, 62, 0, 0, 0), C(FC_PAD, T, -1, 60, 0, 0, 0), val_to(RX_BORROW, 0), val_to(RX_SLIP, 0); break;
        case 4: val_to(RX_HOW, RXH_OPEN); break;
        case 5: w_play(0); break;
        case 6: C(FC_LAUNCH, 2, -1, 1, 0, 0, 0); break;
        case 7: C(FC_LAUNCH, 2, 3, 1, 0, 0, 0); break;
        case 8: w_engine(T, EN_SUB, 0); break;
        case 9: C(FC_TRACK_CLEAR, T, -1, 0, 0, 0, 0); break;
        case 10: C(FC_DEVICE_POWER, T, -1, 1, 0, 0, 0); break;
        case 11: w_new(); break;
        case 12: C(FC_DEVICE_POWER, 2, -1, 0, 0, 0, 0); break;
        case 13: C(FC_MIDI_FX, 2, -1, 1, -1, MZ_ARP, 0); break;
        case 14: C(FC_TRACK_MUTE, 2, -1, 0, 0, 0, 0), w_set(2, DV_MIX, MX_LEVEL, 0), C(FC_ROUTE, -1, -1, 2 * 4 + 1, 5 * 4 + 0, 2, 0); break;
        default: break;
        }
        roll(0.02), w = way(), roll(STEPS(2.2)), l0 = loud(2), after = since(2, n), roll(STEPS(1)), l1 = loud(2);
        if (was != RXH_NOTES || dealt < 6 || w != ROW[i].way || (ROW[i].sounds == 2 ? after < 1 : ROW[i].sounds ? after != 1 || l1 < 0.02f : after || l1 > 0.001f)) {
            wrong++;
            snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "; %s: %d before (%d dealt), %d after, %d notes, %.3f then %.3f", ROW[i].what, was, dealt, w, after, (double)l0, (double)l1);
        }
        q_tap = 0, w_play(0), blocks(20);
    }
    snprintf(d, sizeof d, "%d ways out%s", i - 1, bad);
    ok("every way out of NOTES ends the dealt notes, and its own go on where they should", !wrong, d);
}
static void t_hang(void)                                /* anything at all, 20,000 times: then every clip stops, and every track must fall silent */
{
    char hung[300] = "", line[600];
    int i, t, rounds = 0, wrong = 0, dealt = 0;
    int pads[24][2], np = 0;
    g_seed = 4711, song(), w_play(1);
    for (i = 0; i < 20000; i++) {
        t = (int)any(8);
        switch (any(26)) {
        case 0: case 1: C(FC_TRACK_MUTE, t, -1, (int)any(4) > 0, 0, 0, 0); break;
        case 2: C(FC_TRACK_SOLO, t, -1, any(4) == 0, 0, 0, 0); break;
        case 3: w_set(t, DV_MIX, MX_LEVEL, any(3) ? 0.7f : 0); break;
        case 4: val_to(RX_HOW, (float)any(3)); break;
        case 5: case 6: case 7: { const int id = (int)any(RX_NP); if (id != RX_HOW) val_to(id, RX_MAX_OF(id) ? (float)any(1 + (unsigned)RX_MAX_OF(id)) : (float)any(101) / 100); break; }
        case 8: case 9: case 10: case 11: if (np < 24) { pads[np][0] = any(3) ? T : (int)any(7), pads[np][1] = (int)(pads[np][0] == T ? (any(3) ? 60 + any(8) : any(16)) : 48 + any(30)), C(FC_PAD, pads[np][0], -1, pads[np][1], 1 + (int)any(127), 0, 0), np++; } break;
        case 12: case 13: case 14: case 15: if (np) { const int j = (int)any((unsigned)np); np--, C(FC_PAD, pads[j][0], -1, pads[j][1], 0, 0, 0), pads[j][0] = pads[np][0], pads[j][1] = pads[np][1]; } break;
        case 16: C(FC_LAUNCH, t, any(5) ? 0 : (int)any(3) - 1, (int)any(2), 0, 0, 0); break;
        case 17: w_play((int)any(3)); break;
        case 18: C(FC_UNDO, -1, -1, (int)any(2), 0, 0, 0); break;
        case 19: C(FC_INST_ACT, T, -1, 1 + (int)any(5), (int)any(8), 0, 0); break;
        case 20: C(FC_DEVICE_POWER, t, -1, (int)any(2), any(4) != 0, 0, 0); break;
        case 21: C(FC_NOTE_PUT, t, 0, (int)any(32), t == T ? 60 + (int)any(8) : 40 + (int)any(40), 1 + (int)any(127), (float)(6 + any(200))); break;
        case 22: if (any(6) == 0) w_engine(t, t == T ? (any(2) ? EN_BADREC : EN_SUB) : EN_SUB, 0), w_set(t, DV_SOUND, t == T ? 90 : SY_AS, 1); break;
        case 23: C(FC_ROUTE, -1, -1, t * 4 + 1 + 2 * (int)any(2), any(3) ? 32 : (int)any(8) * 4 + 2 * (int)any(2), (int)any(3), 0); break;
        case 24: { const int z = 1 + (int)any(MZ_N - 1); C(FC_MIDI_FX, t, -1, any(2) ? 1 : 0, any(2) ? -1 : 0, any(3) || z == MZ_GRIII ? 0 : z, 0); break; }        /* (GRIII plays on by itself when every clip has stopped) */
        default: w_bpm(60 + (float)any(140)); break;
        }
        blocks((long)any(24));
        dealt += way() == RXH_NOTES;
        if (i % 250 == 249) {                           /* every hand off, every clip at its end */
            for (; np; np--)
                C(FC_PAD, pads[np - 1][0], -1, pads[np - 1][1], 0, 0, 0);
            w_bpm(140);
            for (t = 0; t < FD_NT; t++)
                C(FC_LAUNCH, t, -1, 1, 0, 0, 0);
            C(FC_ROUTE, -1, -1, T * 4 + 3, 32, 1, 0);   /* (the radio's own static goes into no other track) */
            roll(1.5), rounds++;
            for (t = 0; t < T; t++)
                if (loud(t) > 0.002f && !wrong++)
                    snprintf(hung, sizeof hung, "; round %d: track %d still sounds, %.3f", rounds, t, (double)loud(t));
            if (rounds % 8 == 0 || P.t[T].engine != EN_BADREC)
                song();
            for (t = 0; t < FD_NT; t++)
                C(FC_LAUNCH, t, 0, 1, 0, 0, 0);
            w_play(1);
        }
    }
    w_play(0);
    snprintf(line, sizeof line, "%d times, NOTES at work in %d of them; %d rests, %d tracks still sounding%s", i, dealt, rounds, wrong, hung);
    ok("no note hangs, whatever is done", !wrong && dealt > 1000, line);
}

/* ---- it never hears itself: whatever goes where, a station is played before the radio, and its own sound reaches it by no way round */
static int g_late, g_air;
static const float *air_seen(int k, int side)
{
    const float *x = x_key_at(k, side);
    g_air++, g_late += !x;
    return x;
}
static void t_round(void)
{
    char line[600];
    int i, t, k, rounds = 0, closed = 0, live = 0;
    g_seed = 99, d[0] = 0, g_late = g_air = 0;
    for (i = 0; i < 400; i++) {
        int two = i % 3;
        song(), rx_station_is = rx_is_to;
        for (t = 0; t < two; t++)
            w_engine(2 + 3 * t, EN_BADREC, 0);
        for (k = 0; k < 6; k++) {
            const int a = (int)any(8), b = (int)any(8);
            if (any(4)) C(FC_ROUTE, -1, -1, a * 4 + 3, b * 4 + 2, 1 + (int)any(2), 0);
            else C(FC_TRACK_TYPE, a, -1, 3, 0, 0, 0), C(FC_AUDIO_FROM, a, -1, 4 + b, 1, 0, 0);
        }
        w_play(1), blocks(8);                           /* (a route that is made or taken away is let up and down first) */
        roll(0.1), rx_air = air_seen, blocks(8), rx_air = x_key_at;
        /* every way a sound can go, one after the other: no radio may be on a round */
        for (t = 0; t < FD_NT; t++) {
            unsigned at = 1u << t, was = 0;
            int u;
            if (!rx_is(t))
                continue;
            rounds++;
            while (at != was) {
                was = at;
                for (u = 0; u < FD_NT; u++)
                    for (k = 0; (was >> u & 1) && k < FD_NT; k++)
                        if ((P.t[u].outs >> k & 1) || P.t[k].afrom == AF_TRACK + u || (rx_is(k) && k != u && rx_is_to(k, u) < RXS_SELF)) {
                            closed += k == t, at |= 1u << k;
                        }
            }
            for (k = 0; k < FD_NT; k++)
                live += rx_is_to(t, k) == RXS_LIVE;
        }
        w_play(0);
    }
    snprintf(line, sizeof line, "%d radios among 400 songs of routes, %d stations; %d rounds, %d stretches of %d late", rounds, live, closed, g_late, g_air);
    ok("a radio never hears itself, and hears its stations in time", !closed && !g_late && live > 1000 && g_air > 1000, line);
}

int main(int argc, char **argv)
{
    w_init();
    if (argc > 2 && !strcmp(argv[1], "--cases"))
        snprintf(g_dir, sizeof g_dir, "%s", argv[2]);
    else if (argc > 1 && argv[1][0] != '-')
        snprintf(g_dir, sizeof g_dir, "%s", argv[1]);
    rx_air = st_air, rx_station_is = st_is, rx_why = st_why;
    if (!stations_in()) {
        printf("FAIL no stations in %s: node tests/badrec/ref.mjs cases %s\n", g_dir, g_dir);
        return 1;
    }
    if (argc > 1 && !strcmp(argv[1], "--cases"))
        return !each_case(one_case);
    if (argc > 1 && !strcmp(argv[1], "--bench")) {
        g_times = argc > 2 ? atoi(argv[2]) : 3, each_case(one_bench);
        printf("a block of 128: %.2f us as it comes, %.2f at its worst\n", g_us[0], g_us[1]);
        return 0;
    }
    t_choices();
    snprintf(d, sizeof d, "%d of 24 cases the same bits in blocks of 32, 37, 128 and 512%s", each_case(one_blocks), g_bad);
    ok("its sound does not hang on the block's size", !g_bad[0], d);
    real(), t_deal(), t_hits(), t_rises(), t_change(), t_round(), t_hang();
    printf("%s\n", failed ? "FAILED" : "all of BAD RECEPTION is well");
    return failed != 0;
}
