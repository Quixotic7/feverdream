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
static int g_kept;                                      /* all eight are kept sounds: the cases whose names begin with k */
static int st_is(int t, int k) { (void)t; return g_gone >> k & 1 ? RXS_SELF : g_kept ? RXS_KEPT : RXS_LIVE; }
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
/* the same stations as kept sounds in the places of track 0's radio, struck where the mockup's notes are, and not where they are found in the sound: so what is
 * compared is how they are played (what is found: t_found) */
static int g_skip[8][64];
static void keep_all(void)
{
    FILE *f = from("skips.txt");
    int k, s, w;
    while (f && fscanf(f, "%d %d %d", &k, &s, &w) == 3)
        g_skip[k & 7][s & 63] = w;
    if (f)
        fclose(f);
    P.t[0].type = TY_SYNTH, P.t[0].engine = EN_BADREC;
    for (k = 0; k < 8; k++) {
        float *q = malloc(sizeof *q * 2 * (size_t)(g_len + 4));
        memcpy(q, g_st + k * 2 * g_len, sizeof *q * (size_t)g_len), memcpy(q + g_len + 4, g_st + (k * 2 + 1) * g_len, sizeof *q * (size_t)g_len);
        memset(q + g_len, 0, 16), memset(q + 2 * g_len + 4, 0, 16);
        d_sample_set2(0, k, q, (int)g_len, 2, FD_SR, "S"), P.t[0].sblob[RXB_KEPT + k] = (int16_t)(g_len / STEP117);
    }
}
static void keep_hits(void)
{
    int k, i;
    rx_settle();
    for (k = 0; k < 8; k++) {
        rx_kept *K = (rx_kept *)(uintptr_t)rx_kept_of(0, k);
        for (K->nh = i = 0; i < g_nhit; i++)
            if (g_hit[i].k == k)
                K->h[K->nh++] = (rx_khit){ g_hit[i].s, g_hit[i].v, g_hit[i].len, g_hit[i].gap, g_hit[i].s * STEP117, g_skip[k][g_hit[i].s] };
    }
}
typedef struct { long at; int w, a, s; float b; } ev;
typedef struct { void *z; float v[FD_NINSTV]; int uni, block, twice; ev e[64]; int ne; long n; } rig;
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
static void rig_play(rig *g, float *o)                  /* from Play, in blocks of g->block, cut where something is played */
{
    static const float none[FD_NINSTV];
    long at = 0, told = -1;
    int i = 0, k, j;
    float l[512], r[512];
    rx_epoch();
    while (at < g->n) {
        long stop = at + g->block < g->n ? at + g->block : g->n;
        fd_inctx x = { FD_SR, 117.6f, (double)at / STEP117 / 4, g->v, { 0, 0 }, 1, 0 };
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
}
static void rig_run(rig *g, float *o)
{
    P.t[0].sblob[RXB_UNI] = (int16_t)g->uni, P.bpm = 117.6f, P.root = 7, P.scale = 1;
    g->z = calloc(1, E_BADREC.state_size), rx_bind(g->z, 0);
    if (g_kept)
        keep_hits();
    if (g->twice) {                                     /* once, and stopped for a second and a half; what is given back is the second time */
        fd_inctx x = { FD_SR, 117.6f, 0, g->v, { 0, 0 }, 0, 0 };
        float l[128], r[128];
        int i;
        rig_play(g, o), rx_epoch(), E_BADREC.all_off(g->z);
        for (i = 0; i < 517; i++)
            memset(l, 0, sizeof l), memset(r, 0, sizeof r), g_at = i * 128, E_BADREC.render(g->z, &x, l, r, 128);
    }
    rig_play(g, o);
    rx_unbind(g->z), free(g->z), g->z = 0;
}
static int g_ncase;
static int each_case(int (*f)(rig *g, const char *name))
{
    FILE *l = from("cases.txt");
    char name[40];
    int n = 0;
    g_ncase = g_kept = 0;
    while (l && fscanf(l, "%39s", name) == 1) {
        static rig g;
        memset(&g, 0, sizeof g), rig_read(&g, name), g.block = 128;
        if (name[0] == 'k' && !g_kept)
            g_kept = 1, keep_all();
        n += f(&g, name), g_ncase++;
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
static double g_us[2][2];
static int g_times = 3;
static int one_bench(rig *g, const char *name)
{
    float *o = malloc(sizeof *o * 2 * (size_t)g->n);
    double best = 1e9, t;
    int i;
    const int kept = name[0] == 'k';
    for (i = 0; i < g_times; i++)
        t = now_us(), rig_run(g, o), t = now_us() - t, best = t < best ? t : best;
    best /= (double)g->n / 128, g_us[kept][0] += best * 2 / 48, g_us[kept][1] = best > g_us[kept][1] ? best : g_us[kept][1];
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
static int fullp(int op, int flags, int t, int c, int dv, int pad, int a, int b, int dd, float v, const void *blob, int nb)
{
    const fd_cmd k = { (uint16_t)op, (uint16_t)flags, 0, (int16_t)t, (int16_t)c, (int16_t)dv, (int16_t)pad, a, b, dd, v };
    fd_reply r;
    const int done = fd_cmd_apply(&k, blob, nb, &r);
    snprintf(why, sizeof why, "%s", r.err);
    return done ? r.result : -1000;
}
static int full(int op, int flags, int t, int c, int dv, int a, int b, int dd, float v, const void *blob, int nb) { return fullp(op, flags, t, c, dv, -1, a, b, dd, v, blob, nb); }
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
/* a sound to keep, made here, and given to a station */
static float *g_pcm;                                    /* the sound that is given: left, then right */
static int g_pn;
static float *pcm_new(int n) { free(g_pcm), g_pcm = calloc((size_t)n * 2, sizeof *g_pcm), g_pn = n; return g_pcm; }
static int keep_snd(int t, int k, int ch, int rate, int flags, const char *name)       /* the sound into station k. -1000: refused, `why` says */
{
    const size_t n = 24 + sizeof *g_pcm * (size_t)g_pn * (size_t)ch;
    char *b = calloc(1, n);
    int r;
    snprintf(b, 24, "%s", name), memcpy(b + 24, g_pcm, n - 24), r = full(FC_PAD_SAMPLE, flags, t, -1, -1, k, rate, ch, 0, b, (int)n), free(b);
    return r;
}
static void tone(int at, int len, double hz, double top, int slow)     /* a note: it falls away (2: soon), or 1: comes up in a fifth of a second */
{
    int i;
    for (i = 0; i < len && at + i < g_pn; i++) {
        const double t = (double)i / FD_SR, e = slow == 1 ? (t < 0.2 ? t / 0.2 : 1) * (i > len - 2000 ? (len - i) / 2000.0 : 1) : exp(-t * (slow ? 45 : 14)) * (1 - exp(-i / 30.0));
        g_pcm[at + i] += (float)(top * e * sin(2 * M_PI * hz * t)), g_pcm[g_pn + at + i] = g_pcm[at + i];
    }
}
static int check_deal(int uni, int bars, unsigned kept, int *dealt)     /* a universe played: every note of every station against what the approved mockup's rule says. kept: those stations are kept sounds, struck where their tracks are */
{
    static rx_now N[4000];
    static int seen[60000];
    const int steps = bars * 16;
    int s, i, k, bad = 0;
    int64_t from0;
    song(), universe_to(uni), val_to(RX_HOW, RXH_NOTES), val_to(RX_RECEP, 0.3f), val_to(RX_BORROW, 1), val_to(RX_LENGTH, 0.4f), val_to(RX_GRID, (float)(uni % 4));
    val_to(RX_TUNE, (float)rx_hash(uni, 3, 77)), val_to(RX_REACH, 0.8f);
    val_to(RX_DRIFT, 0), val_to(RX_FADE, 0);           /* (the needle stands: a cell that changes in the middle of a sixteenth has a check of its own, t_change) */
    for (k = 0; k < T; k++)
        if (kept >> k & 1) {
            for (pcm_new((int)g_len), i = 0; i < g_nhit; i++)
                if (g_hit[i].k == k)
                    tone(g_hit[i].s * STEP117, STEP117, 900, 0.5, 2);
            keep_snd(T, k, 2, 0, 0, "BEAT");
        }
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
            *dealt += moved && hit && (!kept || (kept >> N[s].r & 1));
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
        bad += check_deal(u * 12, 8, 0, &dealt);
    snprintf(line, sizeof line, "80 universes of 8 bars, %d notes dealt; %d sixteenths wrong%s", dealt, bad, d);
    ok("NOTES deals the approved mockup's notes, and every other one is its own track's", dealt > 1000 && !bad, line);
    d[0] = 0;
    for (bad = dealt = 0, u = 1; u <= 60; u++)
        bad += check_deal(u * 16 + 3, 8, 0x25u << u % 2, &dealt);
    snprintf(line, sizeof line, "60 universes of 8 bars, three stations of each a kept sound; %d notes dealt on its beat; %d sixteenths wrong%s", dealt, bad, d);
    ok("NOTES deals a live track's notes on a kept sound's beat", dealt > 200 && !bad, line);
}

/* ------------------------------------------------------------------ the device */
static fd_track *k(void) { return &P.t[T]; }
static const fd_dev *dev(void) { return r_type(DT_BADREC)->dev; }
static const char *title(void) { static char s[32]; rx_title(T, 0, s, sizeof s); return s; }
static void t_device(void)
{
    const fd_devtype *ty = r_type(DT_BADREC);
    int seen[RX_NP] = { 0 }, once = 1, lab = 1, lock = 1, in = 1, i, j, n = 0;
    float v[RX_NP];
    for (i = 0; i < ty->dev->npage; i++)
        for (j = 0; j < ty->dev->page[i].n; j++)
            seen[ty->dev->page[i].ids[j]]++, n++;
    for (i = 0; i < RX_NP; i++) {
        const fd_param *p = &ty->dev->par[i];
        once &= seen[i] == 1, lab &= strlen(p->label) <= 10 && p->id == i, lock &= !!(p->flags & PF_LOCK);
    }
    for (j = 0; j < m_preset_n(EN_BADREC); j++)
        for (rx_preset(j, v, 0), i = 0; i < RX_NP; i++)
            in &= v[i] >= ty->dev->par[i].min && v[i] <= (ty->dev->par[i].kind == K_CONT ? 1 : ty->dev->par[i].max);
    snprintf(d, sizeof d, "%d values, %d on %d pages, %d presets from %s to %s, %d numbers kept beside; in a kit %s", ty->dev->npar, n, ty->dev->npage, m_preset_n(EN_BADREC), m_preset_name(EN_BADREC, 0), m_preset_name(EN_BADREC, 7), ty->blob,
             r_padable(EN_BADREC) ? "YES" : "no");
    ok("its 24 values each on a page once, every one a step can lock, 8 presets", ty->dev->npar == RX_NP && n == RX_NP && ty->dev->npage == 3 && once && lab && lock && in && m_preset_n(EN_BADREC) == 8 && ty->blob == RX_BLOB && ty->category == CAT_INSTRUMENT && !r_padable(EN_BADREC), d);
}
static void t_words(void)
{
    static const struct { int id; const char *w[5]; } SAID[] = {
        { RX_HOW, { "open", "deal", "notes" } }, { RX_GRID, { "a sixteenth", "an eighth", "a quarter", "a half", "one bar" } }, { RX_PAT, { "one bar", "2 bars", "4 bars", "8 bars" } },
        { RX_ONHIT, { "off", "nudge", "dice", "undo" } }, { RX_SET, { "hi-fi", "kitchen", "car", "pocket", "phone" } } };
    FILE *f = from("words.txt");
    char line[120], num[24], unit[12], say[64], got[40], bad[200] = "", low[64];
    int n = 0, wrong = 0, spoken = 0, i, j;
    while (f && fgets(line, sizeof line, f)) {
        char *bar = strchr(line, '|');
        const fd_param *p = &dev()->par[atoi(line)];
        const float v = (float)atof(strchr(line, ' ') + 1);
        bar[strcspn(bar, "\r\n")] = 0, par_text(p, v, num, unit, say), snprintf(got, sizeof got, "%s%s", num, unit);
        if (strcmp(got, bar + 1) && !wrong++)
            snprintf(bad, sizeof bad, "; %s at %g says %s, not %s", p->label, (double)v, got, bar + 1);
        n++;
        snprintf(low, sizeof low, "%s", say);           /* said: the name, a colon, and words, never letters in a row */
        j = strncmp(low, p->name, strlen(p->name)) || low[strlen(p->name)] != ':';
        for (i = (int)strlen(p->name) + 1; !j && low[i]; i++)
            j = low[i] >= 'A' && low[i] <= 'Z';
        if (j && !spoken++)
            snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "; %s at %g is said as %s", p->label, (double)v, say);
    }
    if (f)
        fclose(f);
    for (i = 0; i < (int)(sizeof SAID / sizeof SAID[0]); i++)   /* .. and a choice's words, which the mockup only draws, one for one */
        for (j = 0; j < 5 && SAID[i].w[j]; j++) {
            const fd_param *p = &dev()->par[SAID[i].id];
            par_text(p, (float)j, num, unit, say), snprintf(line, sizeof line, "%s: %s", p->name, SAID[i].w[j]);
            if (strcmp(say, line) && !spoken++)
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "; %s, not %s", say, line);
        }
    snprintf(d, sizeof d, "%d places tried, %d wrong, %d said badly%s", n, wrong, spoken, bad);
    ok("every value says what the approved mockup says", n > 18000 && !wrong && !spoken, d);
}
static void t_idle(void)                                /* what is grey, and in which words */
{
    static const struct { int id, a, b; float va, vb; const char *why; } ROW[] = {
        { RX_PACE, RX_DRIFT, RX_FADE, 0, 0, "Drift and Fade are off" }, { RX_PACE, RX_DRIFT, RX_FADE, 0.02f, 0, 0 }, { RX_PACE, RX_DRIFT, RX_FADE, 0, 0.02f, 0 }, { RX_FAR, RX_BLEED, RX_BLEED, 0, 0, "Bleed is off" }, { RX_FAR, RX_BLEED, RX_BLEED, 0.2f, 0.2f, 0 },
        { RX_PULSE, RX_STATIC, RX_STATIC, 0, 0, "Static is off" }, { RX_RANGE, RX_WHISTLE, RX_WHISTLE, 0, 0, "Whistle is off" }, { RX_GLIDE, RX_WHISTLE, RX_WHISTLE, 0, 0, "Whistle is off" }, { RX_BORROW, RX_RECEP, RX_RECEP, 1, 1, "Reception is full" },
        { RX_STATIC, RX_RECEP, RX_RECEP, 1, 1, "Reception is full" }, { RX_PULSE, RX_RECEP, RX_STATIC, 1, 0, "Reception is full" }, { RX_WHISTLE, RX_RECEP, RX_RECEP, 1, 1, "Reception is full" }, { RX_RANGE, RX_RECEP, RX_RECEP, 1, 1, "Reception is full" },
        { RX_GLIDE, RX_RECEP, RX_RECEP, 1, 1, "Reception is full" }, { RX_HOW, RX_BORROW, RX_BORROW, 0, 0, 0 }, { RX_LENGTH, RX_BORROW, RX_BORROW, 0, 0, 0 }, { RX_LOCK, RX_RECEP, RX_RECEP, 1, 1, 0 }, { RX_PULSE, RX_STATIC, RX_STATIC, 0.3f, 0.3f, 0 } };
    int i, bad = 0;
    char line[300] = "";
    for (i = 0; i < (int)(sizeof ROW / sizeof ROW[0]); i++) {
        float v[RX_NP];
        const char *w = 0, *l;
        rx_preset(0, v, 0), v[ROW[i].a] = ROW[i].va, v[ROW[i].b] = ROW[i].vb;
        l = rx_idle(v, ROW[i].id, &w);
        if (!l != !ROW[i].why || (w && strcmp(w, ROW[i].why)))
            if (!bad++)
                snprintf(line, sizeof line, "; %s: %s", dev()->par[ROW[i].id].label, w ? w : "lit");
    }
    snprintf(d, sizeof d, "%d cases, %d wrong%s", i, bad, line);
    ok("what does nothing is grey, and says why", !bad, d);
}
static void t_file(void)                                /* kept by the project, copied, its text short enough for a version that does not know it */
{
    float v[RX_NP], got[RX_NP];
    char *a, *b, *dv;
    size_t na, nb, text = 0;
    int16_t was[RX_BLOB];
    int i, same = 1, copied, twice, blob, none;
    w_new(), w_engine(T, EN_BADREC, 3), w_play(0);
    for (i = 0; i < RX_NKEPT; i++)                      /* all eight kept, each as a throw */
        C(FC_INST_ACT, T, -1, RXA_DICE, 1023 - i * 77, 0, 0), C(FC_INST_ACT, T, -1, RXA_NUDGE, i, 0, 0), C(FC_INST_ACT, T, -1, RXA_KEEP, i, 0, 0);
    for (i = 0; i < RX_NP; i++) {
        const fd_param *p = &dev()->par[i];
        v[i] = p->kind == K_CONT ? 0.03f + 0.039f * (float)i : p->min + (float)((i * 3 + 1) % (int)(p->max - p->min + 1)), w_set(T, DV_SOUND, i, v[i]);
    }
    a = st_to_text(&P, &na), none = !strstr(a, "\"sounds\":["), free(a);
    k()->sblob[RXB_KEPT + 2] = 64;
    w_lock(T, 0, 4, RX_ONHIT, 2), w_lock(T, 0, 4, RX_TUNE, 0.9f), memcpy(was, k()->sblob, sizeof was);
    a = st_to_text(&P, &na);
    if ((dv = strstr(a, "\"type\":46"))) {              /* (the whole of the device: from its bracket to the one that closes it) */
        int depth = 0;
        for (; *dv != '{'; dv--)
            ;
        for (text = 0; dv[text] && (depth += dv[text] == '{', depth -= dv[text] == '}', text++, depth > 0);)
            ;
    }
    C(FC_TRACK_COPY, 3, -1, T, 0, 0, 0);
    copied = P.t[3].engine == EN_BADREC && !memcmp(P.t[3].synth, k()->synth, sizeof(float) * RX_NP) && !memcmp(P.t[3].sblob, was, sizeof was) && P.t[3].layout == LY_RADIO && P.t[3].clip[0].nl == 2;
    w_new(), full(FC_PROJECT_LOAD, 0, -1, -1, -1, 0, 0, 0, 0, a, (int)na), memcpy(got, k()->synth, sizeof got);
    for (i = 0; i < RX_NP; i++)
        same &= fabsf(got[i] - v[i]) < 1e-5f;
    blob = !memcmp(k()->sblob, was, sizeof was);
    b = st_to_text(&P, &nb), twice = na == nb && !memcmp(a, b, na);
    snprintf(d, sizeof d, "24 values %s, its universe %d and eight kept moments %s, layout %s, %d locks; written again %s; a copy of the track %s; its text %d characters", same ? "the same" : "CHANGED", was[0], blob ? "the same" : "CHANGED", FD_LAYOUT_NAME[k()->layout],
             k()->clip[0].nl, twice ? "the same file" : "ANOTHER FILE", copied ? "has it all" : "DIFFERS", (int)text);
    ok("a project keeps it, and a track copied has all of it", same && blob && k()->engine == EN_BADREC && k()->layout == LY_RADIO && k()->clip[0].nl == 2 && twice && copied, d);
    ok("a radio that keeps no sound names none in the file", none, "");
    ok("a version that does not know it can keep it", text > 100 && text <= 2000, "its text is under the 2,000 characters the attic holds");
    free(a), free(b);
}
static void t_name(void)
{
    char a[7][32];
    int un[2];
    w_new(), w_engine(T, EN_BADREC, 2);
    snprintf(a[0], 32, "%s", title());
    C(FC_INST_ACT, T, -1, RXA_NUDGE, 5, 0, 0), snprintf(a[1], 32, "%s", title());
    C(FC_INST_ACT, T, -1, RXA_DICE, 417, 0, 0), snprintf(a[2], 32, "%s", title());
    C(FC_INST_ACT, T, -1, RXA_NUDGE, 6, 0, 0), C(FC_INST_ACT, T, -1, RXA_NUDGE, 7, 0, 0), snprintf(a[3], 32, "%s", title());
    full(FC_DEVICE_NAME, 0, T, -1, -1, 0, 0, 0, 0, "MURKY", 5), snprintf(a[4], 32, "%s", title());
    un[0] = k()->sblob[0], un[1] = k()->sblob[1];
    C(FC_INST_ACT, T, -1, RXA_NUDGE, 8, 0, 0), snprintf(a[5], 32, "%s", title());
    w_engine(T, EN_BADREC, 5), snprintf(a[6], 32, "%s", title());
    snprintf(d, sizeof d, "%s; %s; %s; %s; named %s (universe %d, nudges %d); nudged %s; another preset %s", a[0], a[1], a[2], a[3], a[4], un[0], un[1], a[5], a[6]);
    ok("its name: the preset's, the dice's universe, the nudges, or the player's own", !strcmp(a[0], rx_preset_name(2)) && !strncmp(a[1], a[0], strlen(a[0])) && !strcmp(a[1] + strlen(a[0]), " +1") && !strcmp(a[2], "DICE 417") && !strcmp(a[3], "DICE 417 +2") && !strcmp(a[4], "MURKY")
           && un[0] == 417 && !un[1] && !strcmp(a[5], "MURKY +1") && !strcmp(a[6], rx_preset_name(5)), d);
}
static void t_layout(void)
{
    int a, b, c, e, tanks, back;
    w_new(), a = k()->layout;
    w_engine(T, EN_BADREC, 0), b = k()->layout;
    w_engine(T, EN_BRACKISH, 0), tanks = k()->layout;
    w_engine(T, EN_BADREC, 0), back = k()->layout;
    w_engine(T, EN_FM, 0), c = k()->layout;
    w_engine(T, EN_BADREC, 0), k()->layout = LY_KEYS, w_engine(T, EN_BADREC, 4), e = k()->layout;
    snprintf(d, sizeof d, "%s, with BAD RECEPTION %s, with BRACKISH %s, back %s, FM %s; 2 OCTAVES chosen on it, through another preset: %s", FD_LAYOUT_NAME[a], FD_LAYOUT_NAME[b], FD_LAYOUT_NAME[tanks], FD_LAYOUT_NAME[back], FD_LAYOUT_NAME[c], FD_LAYOUT_NAME[e]);
    ok("its pads come with it and go with it", b == LY_RADIO && tanks == LY_TANKS && back == LY_RADIO && c == LY_INKEY && e == LY_KEYS, d);
}
static void t_views(void)
{
    const float *v;
    int n, none, i, j, bad = 0, off = 0, two = 0;
    song(), blocks(4), val_to(RX_DRIFT, 0), val_to(RX_LOCK, 0), val_to(RX_GLIDE, 0), val_to(RX_BORROW, 0.7f), w_play(1);
    for (i = 0; i <= 24; i++) {                         /* the needle stands where TUNE says, on the station that is nearest and no gap; and what is told is what is heard */
        rx_now w;
        float u, near = 9;
        val_to(RX_TUNE, (float)i / 24), roll(STEPS(i ? 7 : 7.5)), v = x_fx_view(T, RX_SLOT, 0);
        if (!v || !rx_now_of(T, &w)) { off++; continue; }
        u = v[1 + RXV_U];
        for (j = 0; j < T; j++) { const float a = fabsf(v[1 + RXV_PLACE + j] - u); near = a < near ? a : near; }
        off += fabsf(v[1 + RXV_PLACE + (int)v[1 + RXV_A]] - u) > near + 1e-4f;
        off += fabsf(u - (float)i / 3) > 1e-3f, off += (int)v[1 + RXV_WAY] != w.way + 1, off += (int)v[1 + RXV_M] != w.m, off += (w.r < 0 ? w.m : w.r) != ((int)v[1 + RXV_R] < 0 ? w.m : (int)v[1 + RXV_R]);
        off += fabs(remainder((double)v[1 + RXV_STEP] - (double)q_song_tick() / FD_STEP, 16)) > 0.03, two += w.r >= 0 && w.r != w.m;
    }
    w_play(0);
    snprintf(d, sizeof d, "25 places, the beat another station's at %d of them, %d told otherwise than they are", two, off);
    ok("its picture's needle, tune, beat and sixteenth are those that are heard", !off && two > 5, d);
    song(), blocks(4), w_play(1), roll(STEPS(5));
    v = x_fx_view(T, RX_SLOT, 0), n = v ? (int)v[0] : -1;
    for (i = 0; v && i < n; i++)
        bad += !isfinite(v[1 + i]);
    for (i = 0; v && i < RX_NP; i++)
        bad += v[1 + RXV_VAL + i] != k()->synth[i];
    for (i = 0; v && i < RX_NS; i++)
        bad += v[1 + RXV_ST + i] != (i == T ? RXS_SELF : RXS_LIVE);
    w_play(0), w_engine(T, EN_FM, 0), roll(0.1);
    none = !x_fx_view(T, RX_SLOT, 0) && !x_fx_view(-1, RX_SLOT, 0) && !x_fx_view(FD_NT, RX_SLOT, 0);
    snprintf(d, sizeof d, "%d numbers, %d not as they should be; another instrument %s", n, bad, none ? "has none" : "ANSWERS");
    ok("its picture, for a BAD RECEPTION alone", n == RX_VIEW && !bad && none, d);
}
static int top_of(int m, int step) { int i, p = -1; for (i = 0; i < g_nhit; i++) if (g_hit[i].k == m && g_hit[i].s == step && g_hit[i].pitch > p) p = g_hit[i].pitch; return p; }
static void t_heights(void)                             /* the bar in the picture: how hard each sixteenth is struck, and how high the note is that it plays, against the song's own notes */
{
    int i, j, u, b, seen[2] = { 0, 0 }, bad[2] = { 0, 0 }, low = 0, high = 0;
    song(), blocks(4), val_to(RX_BORROW, 1), val_to(RX_RECEP, 0.35f), w_play(1);
    for (u = 0; u < 24; u++) {
        const float *v;
        val_to(RX_TUNE, (u * 5 % 24) / 23.0f), roll(STEPS(u ? 16 : 5)), v = x_fx_view(T, RX_SLOT, 0), b = (int)(q_song_tick() / (16 * FD_STEP) % 2) * 16;
        for (i = 0; v && i < 16; i++) {
            const float *p = &v[1 + RXV_PLAN + i * 6];
            const int m = (int)p[0], r = (int)p[1] < 0 ? m : (int)p[1], hit = m == T || r == T || m < 0 ? -1 : row_of(r, b + i);
            int lo = 999, hi = -1, want;
            if (m < 0 || m == T || r == T)
                continue;
            if (fabsf(p[4] - (hit < 0 ? 0 : (float)(int)(g_hit[hit].v * 127 + 0.5f) / 127)) > 1e-4f)
                bad[0]++;
            want = m == r ? top_of(m, b + i) : hit >= 0 ? pick_of(m, r, b + i) : -1, want = m != r && want >= 0 ? g_hit[want].pitch : want;
            if (hit < 0 || want < 0)
                continue;
            for (j = 0; j < 16; j++) {
                const int q = top_of(m, b + j);
                if (q >= 0) lo = q < lo ? q : lo, hi = q > hi ? q : hi;
            }
            seen[m != r]++, low += p[5] < 0.01f, high += p[5] > 0.99f;
            if (fabsf(p[5] - (hi <= lo ? 0.5f : (float)(want - lo) / (float)(hi - lo))) > 1e-4f)
                bad[1]++;
        }
    }
    w_play(0), roll(0.1);
    snprintf(d, sizeof d, "%d struck steps of its own beat and %d of a borrowed one, %d as low as the bar goes, %d as high; %d struck otherwise than the song, %d at another height", seen[0], seen[1], low, high, bad[0], bad[1]);
    ok("the bar in its picture is the song's", seen[0] > 20 && seen[1] > 20 && low > 5 && high > 5 && !bad[0] && !bad[1], d);
}
static int undos(void) { const float *v = x_fx_view(T, RX_SLOT, 0); return v ? (int)v[1 + RXV_UNDO] : -1; }
static void t_hand(void)                                /* NUDGE, DICE, UNDO, KEEP and back, by hand */
{
    float v0[RX_NP], v1[RX_NP], v2[RX_NP], v3[RX_NP];
    char w[5][80];
    int r, u[4], steps, i, back, hit;
    w_new(), w_engine(T, EN_BADREC, 0), blocks(4), val_to(RX_ONHIT, 2), val_to(RX_LEVEL, 0.6f);
    memcpy(v0, k()->synth, sizeof v0), u[0] = undos();
    r = C(FC_INST_ACT, T, -1, RXA_DICE, 300, 0, 0), memcpy(v1, k()->synth, sizeof v1), u[1] = undos();
    steps = r == 300 && k()->sblob[0] == 300 && v1[RX_ONHIT] == 2 && v1[RX_LEVEL] == v0[RX_LEVEL] && v1[RX_TUNE] == v0[RX_TUNE] && memcmp(v0, v1, sizeof v0);
    r = C(FC_INST_ACT, T, -1, RXA_NUDGE, 9, 0, 0), memcpy(v2, k()->synth, sizeof v2), u[2] = undos(), steps &= r > 0 && r <= 4 && k()->sblob[1] == 1;
    r = C(FC_INST_ACT, T, -1, RXA_KEEP, 3, 0, 0), steps &= r == 4 && k()->sblob[RXB_MOM + 3 * RX_VMOM] == 301 && undos() == u[2];
    r = C(FC_INST_ACT, T, -1, RXA_UNDO, 0, 0, 0), steps &= r > 0 && !memcmp(k()->synth, v1, sizeof v1) && k()->sblob[1] == 0;
    C(FC_INST_ACT, T, -1, RXA_UNDO, 0, 0, 0), steps &= !memcmp(k()->synth, v0, sizeof v0) && k()->sblob[0] == 0, u[3] = undos();
    r = C(FC_INST_ACT, T, -1, RXA_RECALL, 3, 0, 0), memcpy(v3, k()->synth, sizeof v3), back = r == 4 && k()->sblob[0] == 300 && k()->sblob[1] == 1;
    for (i = 0; i < RX_NP; i++)
        back &= fabsf(v3[i] - v2[i]) < 1.1e-4f;
    C(FC_INST_ACT, T, -1, RXA_UNDO, 0, 0, 0), back &= !memcmp(k()->synth, v0, sizeof v0);
    back &= C(FC_INST_ACT, T, -1, RXA_RECALL, 6, 0, 0) == 0;       /* (an empty one) */
    snprintf(d, sizeof d, "steps to go back: %d, %d, %d, then %d; what was kept %s", u[0], u[1], u[2], u[3], back ? "came back, and went again" : "DID NOT COME BACK");
    ok("NUDGE, DICE, UNDO, KEEP and back, by hand", steps && back && u[1] == u[0] + 1 && u[2] == u[1] + 1 && u[3] == u[0], d);
    hit = C(FC_INST_ACT, T, -1, 9, 0, 0, 0) == -1000, snprintf(w[0], 80, "%s", why);
    hit &= C(FC_INST_ACT, T, -1, RXA_DICE, 1024, 0, 0) == -1000, snprintf(w[1], 80, "%s", why);
    hit &= C(FC_INST_ACT, T, -1, RXA_NUDGE, 1000000, 0, 0) == -1000, snprintf(w[2], 80, "%s", why);
    hit &= C(FC_INST_ACT, T, -1, RXA_KEEP, 8, 0, 0) == -1000, snprintf(w[3], 80, "%s", why);
    w_engine(T, EN_FM, 0), hit &= C(FC_INST_ACT, T, -1, RXA_DICE, 1, 0, 0) == -1000, snprintf(w[4], 80, "%s", why);
    snprintf(d, sizeof d, "%s. %s. %s. %s. On FM: %s", w[0], w[1], w[2], w[3], w[4]);
    ok("what cannot be done is refused in words", hit && w[0][0] && w[1][0] && w[2][0] && w[3][0] && w[4][0], d);
}
static void t_onhit(void)                               /* on a step: it lies over the player's values, is the same in the same bar, and is gone at STOP */
{
    int i, n[2], bars[2][4], own = 1, gone, alone, turned = 0;
    float v0[RX_NP];
    char a[80];
    song(), blocks(4);
    C(FC_CLIP_LEN, T, 0, 16, 0, 0, 0), put(T, 0, 0, 62, 100, 1), w_lock(T, 0, 0, RX_ONHIT, 2), w_lock(T, 0, 8, RX_ONHIT, 1);        /* DICE on its first step, with a note; NUDGE on its ninth, with none */
    memcpy(v0, k()->synth, sizeof v0);
    for (i = 0; i < 2; i++) {
        int b;
        w_play(1);
        for (b = 0; b < 4; b++) {
            const float *v;
            roll(STEPS(b ? 16 : 12)), v = x_fx_view(T, RX_SLOT, 0), bars[i][b] = (int)v[1 + RXV_UNI], n[i] = (int)v[1 + RXV_NUDGES];
            own &= !memcmp(v0, k()->synth, sizeof v0) && v[1 + RXV_THROWN] == 2;
        }
        w_play(0), roll(0.05), gone = x_fx_view(T, RX_SLOT, 0)[1 + RXV_THROWN] == 0;
        own &= gone;
    }
    w_play(1), roll(STEPS(12));                         /* a value turned while a throw is heard is the hand's; the others are thrown still */
    for (i = 0; i < RX_NP; i++)
        if (i != RX_ONHIT && i != RX_LEVEL && k()->synth[i] <= 1 && rx_heard(T, i) != k()->synth[i]) {
            const float to = rx_heard(T, i) > 0.5f ? 0.11f : 0.87f;
            const int other = i == RX_STATIC ? RX_PULSE : RX_STATIC;
            const float was = rx_heard(T, other);
            if (i == RX_HOW || i == RX_SET || i == RX_GRID || i == RX_PAT)
                continue;
            val_to(i, to), blocks(2), turned = rx_heard(T, i) == to && rx_heard(T, other) == was && x_fx_view(T, RX_SLOT, 0)[1 + RXV_THROWN] == 2;
            break;
        }
    w_play(0), roll(0.05);
    ok("a value turned while a throw is heard is the hand's", turned, i < RX_NP ? dev()->par[i].label : "NOTHING WAS THROWN");
    alone = C(FC_LANE_MODE, T, 0, RX_ONHIT, LANE_HOLD, (int)k()->id_src, 0) == -1000, snprintf(a, sizeof a, "%s", why);
    snprintf(d, sizeof d, "universes %d, %d, %d, %d, then %d, %d, %d, %d; %d nudge on top; its own values %s. A lane of it: %s", bars[0][0], bars[0][1], bars[0][2], bars[0][3], bars[1][0], bars[1][1], bars[1][2], bars[1][3], n[1], own ? "untouched, and heard again after STOP" : "CHANGED", a);
    ok("ON HIT on a step throws the same in the same bar, and is gone at STOP", !memcmp(bars[0], bars[1], sizeof bars[0]) && bars[0][0] != bars[0][1] && bars[0][1] != bars[0][2] && n[0] == 1 && n[1] == 1 && own && alone && a[0], d);
}

/* ---- every value is heard: a song of seven stations, eight seconds of it, each value at its bottom, and turned from there to its top after a second of it; then STATIC given by a
 * macro, by a modulator and by a lock on a step with no note */
#define HEARD (8 * FD_SR / 128)
static void a_run(int id, float v, float v1, int how, float *o)      /* v1: what it is turned to while the song plays; the same as v: not turned */
{
    int i;
    w_init(), song(), universe_to(5);                   /* (its stations are muted: heard through the radio alone, so that NOTES can deal them) */
    val_to(RX_RECEP, 0.3f), val_to(RX_BORROW, 0.9f), val_to(RX_TUNE, 0.26f), val_to(RX_REACH, 0.8f), val_to(RX_BLEED, 0.6f), val_to(RX_DRIFT, 0.3f), val_to(RX_FADE, 0.5f), val_to(RX_WHISTLE, 0.6f), val_to(RX_DIRT, 0.4f), val_to(RX_HOW, RXH_NOTES);
    put(T, 0, 0, 62, 100, 2), put(T, 0, 8, 69, 100, 2);
    if (how < 0)
        val_to(id, v);
    if (how == 0)
        C(FC_MAP, T, -1, id, ML_MAC, (int)k()->id_src, v), C(FC_MACRO, T, -1, 0, 0, 0, 1);
    if (how == 1)
        C(FC_MOD, T, -1, 0, 0, 1, 0), C(FC_MAP, T, -1, id, ML_MOD, (int)k()->id_src, v);
    if (how == 2)
        w_lock(T, 0, 4, id, v);
    for (w_play(1), i = 0; i < HEARD; i++) {
        if (i == HEARD / 8 && v1 != v)
            val_to(id, v1);
        memcpy(o + 256 * i, w_render(128), 256 * sizeof *o);
    }
}
static double apart(const float *a, const float *b)     /* their difference's level, in dB */
{
    double s = 1e-12;
    long i;
    for (i = 0; i < HEARD * 256; i++)
        s += (a[i] - (double)b[i]) * (a[i] - (double)b[i]);
    return 10 * log10(s / (HEARD * 256));
}
static void t_heard(void)
{
    static float a[HEARD * 256], b[HEARD * 256];
    static const char *const BY[] = { "a macro", "a modulator", "a lock on a step with no note" };
    char un[300] = "";
    double least = 99, q;
    int id, n = 0, h, what = -1;
    a_run(RX_LEVEL, 0.8f, 0.8f, -1, a), a_run(RX_LEVEL, 0.8f, 0.8f, -1, b);
    if (memcmp(a, b, sizeof a))
        snprintf(un, sizeof un, "two runs are not the same; "), n++;
    for (id = 0; id < RX_NP; id++) {
        const fd_param *p = &dev()->par[id];
        a_run(id, p->min, p->min, -1, a), a_run(id, p->min, id == RX_ONHIT ? 2 : p->kind == K_CONT ? 1 : p->max, -1, b), q = apart(a, b);
        if (q < least)
            least = q, what = id;
        if (q < -50)
            n++, snprintf(un + strlen(un), sizeof un - strlen(un), "%s (%.0f dB); ", p->label, q);
    }
    {                                                   /* a note of its own on the first step, or a key between Play and the first block: the stations' hits reach it all the same */
        int way, i, j, got;
        for (way = 0; way < 2; way++) {
            song(), blocks(4);
            if (!way)
                put(T, 0, 0, 62, 100, 2);
            w_play(1);
            if (way)
                C(FC_PAD, T, -1, 62, 100, 0, 0);
            for (got = i = 0; i < 60; i++) {
                const float *v = (w_render(128), x_fx_view(T, RX_SLOT, 0));
                for (j = 0; j < RX_NS; j++)
                    got += v[1 + RXV_HITS + j] > 0.3f;
            }
            if (!got)
                n++, snprintf(un + strlen(un), sizeof un - strlen(un), "the stations' hits, with %s; ", way ? "a key at Play" : "a note on step 1");
        }
    }
    for (h = 0; h < 3; h++) {
        a_run(RX_STATIC, h == 2 ? 0.4f : 0, h == 2 ? 0.4f : 0, h, a), a_run(RX_STATIC, h == 1 ? 0.8f : h ? 1 : 0.6f, h == 1 ? 0.8f : h ? 1 : 0.6f, h, b), q = apart(a, b);
        if (q < -60)
            n++, snprintf(un + strlen(un), sizeof un - strlen(un), "STATIC by %s (%.0f dB); ", BY[h], q);
    }
    snprintf(d, sizeof d, "24 values turned from their bottom to their top while it plays, the least is %s, %.1f dB apart; STATIC by a macro, a modulator and a lock; not heard: %s", dev()->par[what].label, least, n ? un : "none");
    ok("every value is heard, by hand, macro, modulator and lock", !n, d);
}
/* ---- a lane of its own clip that plays by itself (HOLD, STEP, GLIDE): TUNE held by it is TUNE's knob standing there, from the first note to the last, and moved by it
 * the knob turned with its steps. Its choices are made as a sixteenth begins, and every one was made from where the knob stood (811) */
static void l_run(int how, int moves, int own, float *o, int8_t *w)      /* how: 0 the knob, else LANE_*; own: notes of its own too; w: the whistles' two notes, a block */
{
    const float V[4] = { own ? 0.56f : 0.17f, 0.62f, 0.31f, 0.86f };
    int i, s, was = -1;
    w_init(), song(), universe_to(5), C(FC_CLIP_LEN, T, 0, 16, 0, 0, 0);
    val_to(RX_RECEP, 0.45f), val_to(RX_LOCK, 0.1f), val_to(RX_DRIFT, 0), val_to(RX_FADE, 0), val_to(RX_STATIC, 0.8f), val_to(RX_PULSE, 0.9f), val_to(RX_WHISTLE, 0.8f), val_to(RX_BLEED, 0), val_to(RX_HOW, RXH_OPEN);
    val_to(RX_TUNE, how ? 0.4f : V[0]);
    if (own)
        put(T, 0, 0, 62, 100, 2), put(T, 0, 4, 69, 100, 2), put(T, 0, 10, 65, 100, 2);
    w_lock(T, 0, 6, RX_STATIC, 0.1f);                   /* (and a step's own lock on another value: over with its step, whatever a lane goes on telling) */
    for (s = 0; s < 16 && how; s += how == LANE_STEP ? 1 : 4)
        w_lock(T, 0, s, RX_TUNE, moves ? V[s / 4] : V[0]);
    if (how)
        C(FC_LANE_MODE, T, 0, RX_TUNE, how, (int)k()->id_src, 0);
    for (w_play(1), i = 0; i < HEARD; i++) {
        const int at = (int)(((double)(q_song_tick() < 0 ? 0 : q_song_tick()) + 128 * 117.6 * FD_STEP * 4 / 60 / FD_SR) / FD_STEP) / 4 % 4;      /* (the beat this block comes to the end in) */
        const float *v;
        if (!how && moves && at != was)
            val_to(RX_TUNE, V[at]), was = at;
        memcpy(o + 256 * i, w_render(128), 256 * sizeof *o), v = x_fx_view(T, RX_SLOT, 0), w[2 * i] = (int8_t)v[1 + RXV_WN0], w[2 * i + 1] = (int8_t)v[1 + RXV_WN1];
    }
}
static void t_lanes(void)
{
    static const char *const W[4] = { "", "STEP", "HOLD", "GLIDE" };
    static float a[HEARD * 256], b[HEARD * 256];
    static int8_t wa[HEARD * 2], wb[HEARD * 2];
    char said[400] = "";
    int moves, how, i, bad = 0, notes = 0;
    for (moves = 0; moves < 2; moves++) {
        l_run(0, moves, 0, a, wa);
        for (i = 2; i < HEARD * 2; i++)
            notes += wa[i] != wa[i - 2];
        for (how = LANE_STEP; how <= (moves ? LANE_HOLD : LANE_GLIDE); how++) {
            int off = 0;
            double q;
            l_run(how, moves, 0, b, wb), q = apart(a, b);
            for (i = 0; i < HEARD * 2; i += 2)
                off += wa[i] != wb[i] || wa[i + 1] != wb[i + 1];
            bad += moves ? off > HEARD / 100 : off || q > -90;      /* (moved: the knob is a block early, and its hand is heard at once) */
            snprintf(said + strlen(said), sizeof said - strlen(said), "%s %s: other whistles in %d of %d blocks, %.0f dB apart; ", moves ? "moved by" : "held by", W[how], off, HEARD, q);
        }
        if (moves)
            bad += notes < 20;
    }
    ok("811: TUNE held by a lane of its clip is its knob standing there, and moved by one its knob turned with the steps", !bad, said);
    for (said[0] = 0, bad = 0, l_run(0, 0, 1, a, wa), how = LANE_STEP; how <= LANE_GLIDE; how++) {
        l_run(how, 0, 1, b, wb), bad += memcmp(a, b, sizeof a) != 0;
        snprintf(said + strlen(said), sizeof said - strlen(said), "held by %s: %.0f dB apart; ", W[how], apart(a, b));
    }
    ok("815: .. with notes of the radio's own too, to the bit: a lane that tells the same again is no news", !bad, said);
}
/* ---- LEVEL as the radio has it, its knob at 0.1, a step half a second: locks and lanes on a clip that begins, or begins again (815) */
static float g_lev[400];
static void level_from(int c, int step, float v, int mode)
{
    C(FC_CLIP_LEN, T, c, 16, 0, 0, 0), full(FC_PARAM_SET, 0, T, c, DV_SEQ, CL_SPEED, -1, 0, 2, 0, 0), w_lock(T, c, step, RX_LEVEL, v);
    if (mode)
        C(FC_LANE_MODE, T, c, RX_LEVEL, mode, (int)k()->id_src, 0);
}
static int level_is(double from, double to, float v)    /* .. in every block between those times */
{
    int i, n = 0, a = 0;
    for (i = (int)(from * FD_SR / 128 + 1.5); i < (int)(to * FD_SR / 128); i++)
        n++, a += fabsf(g_lev[i] - v) < 0.001f;
    snprintf(d + strlen(d), sizeof d - strlen(d), "%s%.1f to %.1f s at %.1f: %d of %d blocks", d[0] ? "; " : "", from, to, v, a, n);
    return n && a == n;
}
static void level_run(double sec, double at, int c)     /* at: clip c launched then, at once; -1 none */
{
    int i;
    for (w_play(1), i = 0; i < (int)(sec * FD_SR / 128) && i < 400; i++) {
        if (at >= 0 && i == (int)(at * FD_SR / 128))
            C(FC_LAUNCH, T, c, 1, 0, 0, 0);
        w_render(128), g_lev[i] = d_live(T, RX_LEVEL);
    }
    w_play(0), d[0] = 0;
}
static void t_begins(void)
{
    static const char *const W[3] = { "launched again", "three items end to end", "the timeline's loop" };
    char n[160];
    int i;
#define FRESH() (song(), w_bpm(120), val_to(RX_LEVEL, 0.1f), roll(0.5))
    for (i = 0; i < 2; i++) {                           /* the clip before had a lane of LEVEL */
        FRESH(), level_from(0, 0, 0.8f, i ? LANE_HOLD : 0), level_from(1, 0, 0.5f, 0);
        level_run(1.1, 0.25, 1);
        ok(i ? "815: a lock on a clip's first step is that step's own after a clip whose lane held the value" : "a lock on the first step of a clip launched after another, no note on it", (level_is(0, 0.25, 0.8f) & level_is(0.25, 0.74, 0.5f) & level_is(0.76, 1.1, 0.1f)), d);
    }
    for (i = 0; i < 3; i++) {                           /* the clip's lane, its one lock on the fourth step, and the clip begun again on the step it stands on */
        FRESH(), level_from(0, 3, 0.8f, LANE_HOLD);
        if (i)
            C(FC_ARR_LAY, T, -1, 0, i == 1 ? 1 : 16, 0, 0), i == 1 ? C(FC_ARR_LAY, T, -1, 1, 1, 0, 0), C(FC_ARR_LAY, T, -1, 2, 1, 0, 0) : 0, C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0), C(FC_ARR_SEEK, -1, -1, 0, 0, 1, 0);
        if (i == 2)
            C(FC_ARR_LOOP, -1, -1, 0, 2, 1, 0);
        level_run(i == 1 ? 0.37 : i ? 1.1 : 0.45, i ? -1 : 0.2, 0);
        snprintf(n, sizeof n, "815: a clip begun again on the step it stands on keeps what its lane holds: %s", W[i]);
        ok(n, level_is(0, i == 1 ? 0.37 : i ? 1.1 : 0.45, 0.8f), d);
    }
    FRESH(), level_from(0, 0, 0.5f, 0), C(FC_ARR_LAY, T, -1, 0, 16, 0, 0), C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0), C(FC_ARR_SEEK, -1, -1, 0, 0, 0, 0);
    level_run(1.1, -1, 0);
    ok("815: Play from the arrangement: a lock on the first step, no note on it, is heard", level_is(0, 0.49, 0.5f) & level_is(0.51, 1.1, 0.1f), d);
#undef FRESH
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
    {                                                   /* .. a chord by hand, the hardest of it first: what the radio itself took it for */
        float v[RX_VIEW];
        bare(), w_play(1), roll(STEPS(5.5)), C(FC_PAD, 2, -1, 60, 120, 0, 0), C(FC_PAD, 2, -1, 64, 30, 0, 0), C(FC_PAD, 2, -1, 67, 60, 0, 0), blocks(2);
        good = rx_view(T, v) == RX_VIEW && v[RXV_HITS + 2] > 0.85f, w_play(0);
        snprintf(line, sizeof line, "struck at 120, 30 and 60: %.2f", (double)v[RXV_HITS + 2]);
        ok("a chord by hand is one hit for the radio too, the hardest of it", good, line);
    }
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
    x = malloc(sizeof *x * (size_t)n);                  /* (the last one is the clip's) */
    for (i = 0; i < n; i++)                             /* half as loud again in its middle, 3.5 dB: that is no strike */
        x[i] = (float)((i < n / 2 ? 0.2 : 0.3) * sin(2 * M_PI * 220 * i / FD_SR));
    d_sample_set2(0, 0, x, n, 1, FD_SR, "LOUDER"), g_ntold = 0, rx_tap = tell, w_play(1), roll(STEPS(15)), rx_tap = 0, w_play(0);
    snprintf(line, sizeof line, "a sound that is 3.5 dB louder from its middle on: %d told, the first at %.2f", g_ntold, g_ntold ? TOLD[0].at : -1);
    ok(".. and not where it is a little louder", g_ntold == 1 && TOLD[0].at < 0.12, line);
}

/* ---- NOTES and everything that ends it (the spec's 5.4). The tune is station 2, one note as long as the clip; the beat is station 0, a note on every other step; a cell is a bar */
static float loud(int t) { return d_meter(t); }        /* (a muted track's: what it would sound) */
static void held(int every)                             /* every: a note of the beat's every so many steps; 8: each dealt note lasts up to the next */
{
    int i;
    bare(), put(2, 0, 0, 62, 100, 16);                  /* (the others have nothing: the needle has two stations and no more) */
    for (i = 0; i < 16; i += every)
        put(0, 0, i, 40, 127, 0.5f);
    val_to(RX_BORROW, 1), val_to(RX_HOW, RXH_NOTES), val_to(RX_LENGTH, every > 2 ? 1 : 0.1f), g_ntap = 0, q_tap = tap;
    w_play(1), roll(STEPS(1));
    C(FC_PAD, T, -1, 62, 127, 0, 0), C(FC_PAD, T, -1, 60, 127, 0, 0);          /* two pads held: the first one's tune in the second one's beat, whatever the needle does */
    roll(STEPS(16));
}
static int way(void) { rx_now w; rx_now_of(T, &w); return w.way; }
static int since(int t, int from) { int i, n = 0; for (i = from; i < g_ntap; i++) n += TAP[i].t == t; return n; }
/* ---- kept sounds, in the whole engine (the spec's section 6) */
static void station_in(int k)                           /* one of the approved mockup's stations as the sound to keep */
{
    pcm_new((int)g_len), memcpy(g_pcm, g_st + k * 2 * g_len, sizeof *g_pcm * (size_t)g_len * 2);
}
static int near_hit(const rx_kept *K, double at, double most) { int i; for (i = 0; i < K->nh; i++) if (fabs(K->h[i].at - at) < most) return i; return -1; }
static void t_found(void)
{
    static const float HARD[8] = { 1, 0.5f, 0.25f, 1, 0.12f, 1, 0.5f, 1 };
    const rx_kept *K;
    char list[300] = "", lost[200] = "", line[900];
    int i, k, good, miss = 0, all = 0, more = 0, slow, code[5];
    song(), pcm_new(16 * STEP117);
    for (i = 0; i < 8; i++)
        tone(i * 2 * STEP117, 2 * STEP117, 220, 0.6 * (double)HARD[i], 0);
    keep_snd(T, 0, 2, 0, 0, "EIGHT"), K = rx_kept_of(T, 0), good = K && K->nh == 8 && K->len == 16 && K->use == 16 * STEP117;
    for (i = 0; K && i < K->nh; i++)
        good &= fabs(K->h[i].at - 2 * i) < 0.02 && fabs((double)K->h[i].gap - 2) < 0.02 && !K->h[i].skip, snprintf(list + strlen(list), sizeof list - strlen(list), "%.2f(%.2f) ", K->h[i].at, (double)K->h[i].v);
    for (i = 0; K && i < K->nh; i++)                    /* (as hard as it rises over what there was: the faintest, after a loud one, is the weakest) */
        good &= i == 4 || K->h[i].v > K->h[4].v + 0.2f;
    pcm_new(16 * STEP117), tone(0, 5 * STEP117, 220, 0.4, 1), tone(8 * STEP117, 5 * STEP117, 330, 0.4, 1), keep_snd(T, 1, 2, 0, 0, "SLOW"), K = rx_kept_of(T, 1);
    slow = K && K->nh == 2 ? K->h[1].skip : -1, good &= slow > FD_SR / 14 && slow < FD_SR / 7;     /* (half its top after a tenth of a second) */
    for (k = 0; k < 8; k++) {                           /* the approved mockup's stations: where its notes are written, a hit is found; how many more there are is told */
        if (k == 3 || k == 7)                           /* (its chords and its drone have no strikes but their beginnings) */
            continue;
        station_in(k), keep_snd(T, 2, 2, 0, 0, "ONE"), K = rx_kept_of(T, 2);
        for (i = 0; i < g_nhit; i++)
            if (g_hit[i].k == k && (all++, !K || near_hit(K, g_hit[i].s, 0.12) < 0))
                miss++, snprintf(lost + strlen(lost), sizeof lost - strlen(lost), " %d at %d", k, g_hit[i].s);
        for (i = 0; K && i < K->nh; i++)
            more += row_of(k, (int)lround(K->h[i].at) % 32) < 0;
    }
    code[0] = rx_kept_code(16 * STEP117, FD_SR, 117.6f), code[1] = rx_kept_code(16 * STEP117, FD_SR, 125), code[2] = rx_kept_code(100, FD_SR, 120), code[3] = rx_kept_code(FD_SR * 20, FD_SR, 120), code[4] = rx_kept_code(48000 * 2, 48000, 120);
    good &= code[0] == 16 && code[1] == 17 && code[2] == 1 && code[3] == RX_MAXSTEPS + 1200 && code[4] == 16;
    snprintf(line, sizeof line, "%s; a slow note from %d frames on; the approved mockup's notes: %d of %d not found (station%s), %d hits where none is written; lengths %d %d %d %d %d", list, slow, miss, all, lost, more, code[0], code[1], code[2], code[3], code[4]);
    ok("a kept sound is struck where it is struck, as hard, and is as long as it was", good && miss * 10 <= all && more * 10 <= all, line);
}
static void t_codes(void)
{
    char list[300] = "", line[400];
    int i, good;
    for (i = 20, good = 1; i <= 300; i += i == 20 || i == 38 || i == 39 || i == 240 ? 1 : i == 21 ? 17 : i == 40 ? 200 : 59) {      /* longer than eight bars, kept at every tempo there is; and put back at another, as its file is by an undo or a page */
        const float s8 = 32 * 60 / (float)i;            /* (a minute is the most a place holds, so below 32 beats a minute none is longer) */
        int was, back;
        song(), w_bpm((float)i), pcm_new((s8 > 57 ? 59 : (int)s8 + 2) * FD_SR), tone(0, 9000, 300, 0.5, 2), keep_snd(T, 0, 1, 0, 0, "L"), was = P.t[T].sblob[RXB_KEPT];
        w_bpm(120), full(FC_PAD_FILE, 0, T, -1, -1, 0, was, 0, 0, "builtin:3", 9), back = P.t[T].sblob[RXB_KEPT];
        good &= back == was && was == (i < 32 ? (int)lround(59 * i / 15.0) : RX_MAXSTEPS + 10 * i);
        snprintf(list + strlen(list), sizeof list - strlen(list), " %d: %d, %d;", i, was, back);
    }
    for (i = RX_MAXSTEPS + 1; i < 4000; i++)
        good &= rx_kept_is(i) == (i >= RX_MAXSTEPS + 200 && i <= RX_MAXSTEPS + 3000);
    snprintf(line, sizeof line, "kept, and put back at 120:%s", list);
    ok(".. and one longer than eight bars at any tempo the project has, 20 to 300", good, line);
}
/* it keeps its pitch and its time at any tempo: eight ticks a bar, the radio on them alone, their beginnings and their waves counted */
static void alone(void)                                 /* one kept station and nothing else to hear */
{
    static const int OFF[] = { RX_STATIC, RX_WHISTLE, RX_BLEED, RX_BORROW, RX_DRIFT, RX_FADE, RX_DIRT };
    int i;
    for (i = 0; i < 7; i++)
        val_to(OFF[i], 0);
    val_to(RX_RECEP, 1), val_to(RX_LOCK, 1), val_to(RX_REACH, 1), val_to(RX_SET, 0), val_to(RX_LEVEL, 0.8f);
}
static float *g_out;                                    /* the left side of what came out */
static long g_no;
static void hear(double seconds)
{
    long i, n = (long)(seconds * FD_SR / 128);
    free(g_out), g_out = malloc(sizeof *g_out * 128 * (size_t)n), g_no = n * 128;
    for (i = 0; i < n; i++)
        memcpy(g_out + 128 * i, w_render(128), 128 * sizeof *g_out);
}
static double strength(long at, long n, double hz)      /* how much of that pitch there is */
{
    double a = 0, b = 0;
    long i;
    for (i = 0; i < n && at + i < g_no; i++)
        a += (double)g_out[at + i] * cos(2 * M_PI * hz * (double)i / FD_SR), b += (double)g_out[at + i] * sin(2 * M_PI * hz * (double)i / FD_SR);
    return sqrt(a * a + b * b) / (double)n;
}
static void t_tempo(void)
{
    static const float BPM[] = { 70, 117.6f, 140, 200 };
    char line[600] = "";
    int b, rate, good = 1;
    for (rate = 0; rate < 2; rate++)
        for (b = 0; b < 4; b++) {
            const double step = FD_SR * 15 / (double)BPM[b];
            double worst = 0, pitch = 99, loudest = 0;
            long i, was = -9999;
            int n = 0;
            song(), alone(), pcm_new(16 * STEP117);
            for (i = 0; i < 8; i++)
                tone((int)i * 2 * STEP117, 2 * STEP117, 880, 0.5, 2);
            keep_snd(T, 0, 2, rate ? 48000 : 0, 0, "TICKS"), P.t[T].sblob[RXB_KEPT] = 16, val_to(RX_TUNE, 0.001f), w_bpm(BPM[b]), rx_settle(), w_play(1);
            hear(16 * step / FD_SR * 2.2);
            for (i = 0; i < g_no; i++)
                loudest = fmax(loudest, fabs((double)g_out[i]));
            for (i = (long)(15.5 * step); i < (long)(31.5 * step) && i < g_no; i++)       /* its second time round: the slow volume has settled */
                if (fabs((double)g_out[i]) > loudest * 0.15 && i - was > step * 1.2) {
                    const double off = fmod((double)i + step, 2 * step) - step;
                    const double hz = rate ? 880 * 48000.0 / FD_SR : 880;
                    worst = fmax(worst, fabs(off)), n++, was = i;
                    pitch = fmin(pitch, strength(i + 100, 3000, hz) / fmax(1e-9, fmax(strength(i + 100, 3000, hz * 1.06), strength(i + 100, 3000, hz / 1.06))));
                }
            w_play(0);
            good &= n == 8 && worst < 200 && pitch > 2;
            snprintf(line + strlen(line), sizeof line - strlen(line), "%s%g: %d, %.0f frames off at most", b || rate ? "; " : "", (double)BPM[b], n, worst);
        }
    ok("at any tempo it is struck on its sixteenths, at its own pitch", good, line);
}
/* DEAL on a live track's beat: a sound of 32 notes, each its own pitch; which one is heard at each of the beat's hits, against the approved rule */
static void t_dealt(void)
{
    char line[400], first[160] = "";
    int uni, wrong = 0, n = 0;
    for (uni = 0; uni < 30; uni++) {
        static rx_now N[256];
        long s, i;
        const int m = uni % 7;
        song(), alone(), universe_to(100 + uni * 13), val_to(RX_BORROW, 1), val_to(RX_RECEP, 0.35f), val_to(RX_HOW, uni & 1 ? RXH_DEAL : RXH_NOTES), val_to(RX_LENGTH, 0.5f), val_to(RX_GRID, (float)(uni % 4)), val_to(RX_TUNE, (float)rx_hash(uni, 5, 5));
        pcm_new((int)g_len);
        for (i = 0; i < g_nhit; i++)
            if (g_hit[i].k == m)
                tone(g_hit[i].s * STEP117, STEP117, 400 * pow(2, g_hit[i].s / 14.0), 0.5, 0);
        keep_snd(T, m, 2, 0, 0, "PITCHES"), roll(0.05);
        g_no = 64L * STEP117 / 128 * 128, free(g_out), g_out = malloc(sizeof *g_out * (size_t)g_no);
        for (w_play(1), s = i = 0; i < g_no / 128; i++) {
            memcpy(g_out + 128 * i, w_render(128), 128 * sizeof *g_out);
            if ((i + 1) * 128 >= s * STEP117 + 128 && s < 64)
                rx_now_of(T, &N[s++]);
        }
        w_play(0);
        for (s = 0; s < 63; s++) {
            const int S = (int)(s % 32);
            int j, best = -1, want;
            double top = 0;
            if (N[s].way != RXH_DEAL || N[s].m != m || row_of(N[s].r, S) < 0 || N[s + 1].m != N[s].m || N[s + 1].r != N[s].r)
                continue;
            want = pick_of(m, N[s].r, S);
            for (j = 0; j < 32; j++) {
                const double q = row_of(m, j) < 0 ? 0 : strength(s * STEP117 + 150, 2400, 400 * pow(2, j / 14.0));
                if (q > top)
                    top = q, best = j;
            }
            n++;
            if (want < 0 || best != g_hit[want].s)
                if (!wrong++)
                    snprintf(first, sizeof first, "; universe %d, sixteenth %ld, tune %d on beat %d: its note at %d is heard, not that at %d", 100 + uni * 13, s, m, N[s].r, best, want < 0 ? -1 : g_hit[want].s);
        }
    }
    snprintf(line, sizeof line, "30 universes, %d hits of a live beat, %d of them on another note%s", n, wrong, first);
    ok("DEAL deals a kept sound's notes on a live track's beat, as the approved mockup does", n > 60 && !wrong, line);
}
/* what a project, undo, a copy and the rules make of them */
static int kept_is(int k, const char *name, int len) { return rx_kept_len(T, k) == len && (!len || (rx_kept_of(T, k) && !strncmp(d_sample_name(T, k), name, strlen(name)))); }
static int undo(int back) { return C(FC_UNDO, -1, -1, back, 0, 0, 0); }
static void bar_of(double hz) { int i; for (pcm_new(16 * STEP117), i = 0; i < 4; i++) tone(i * 4 * STEP117, 4 * STEP117, hz, 0.5, 0); }
static void t_kept_rules(void)
{
    char *a, *b, line[900], full1[90], full2[90], none[90], twice[90], *q;
    size_t na, nb;
    int i, pic, good, back, saved, big, miss, clean, copy, stay, grab, builtin, named, n0, n1;
    /* undo and redo: a sound, another over it, the track again */
    song(), bar_of(300), keep_snd(T, 0, 2, 0, 0, "ONE"), good = kept_is(0, "ONE", 16) && rx_is_to(T, 0) == RXS_KEPT;
    pcm_new(32 * STEP117), tone(0, STEP117, 500, 0.5, 0), keep_snd(T, 1, 2, 0, 0, "TWO"), good &= kept_is(1, "TWO", 32);
    C(FC_PAD_BUILTIN, T, -1, 0, 16, 0, 0), good &= kept_is(0, "", 0) && rx_is_to(T, 0) != RXS_KEPT;
    good &= C(FC_PAD_BUILTIN, T, -1, 0, 16, 0, 0) == -1000, snprintf(twice, sizeof twice, "%s", why);
    undo(0), back = kept_is(0, "ONE", 16) && kept_is(1, "TWO", 32), undo(0), back &= kept_is(1, "", 0) && kept_is(0, "ONE", 16), undo(0), back &= kept_is(0, "", 0);
    undo(1), back &= kept_is(0, "ONE", 16), undo(1), back &= kept_is(1, "TWO", 32), undo(1), back &= kept_is(0, "", 0) && kept_is(1, "TWO", 32), undo(0), back &= kept_is(0, "ONE", 16);
    keep_snd(T, 2, 2, 0, 0, "LONG"), keep_snd(T, 1, 2, 0, 0, "OTHER"), pcm_new(8 * STEP117), tone(0, STEP117, 700, 0.5, 0), keep_snd(T, 2, 2, 0, 0, "BRIEF");      /* (each as long as it was. Between the two of station 2 one of another station: sounds tried one after the other in one place are one step) */
    back &= kept_is(2, "BRIEF", 8), undo(0), back &= kept_is(2, "LONG", 32) && kept_is(1, "OTHER", 32), undo(0), undo(0), back &= kept_is(2, "", 0) && kept_is(1, "TWO", 32) && kept_is(0, "ONE", 16);
    /* the dice, a preset and its own steps back leave the stations as they are; a copy of the track has them */
    C(FC_INST_ACT, T, -1, RXA_DICE, 77, 0, 0), stay = kept_is(0, "ONE", 16), C(FC_INST_ACT, T, -1, RXA_NUDGE, 7, 0, 0), C(FC_INST_ACT, T, -1, RXA_UNDO, 0, 0, 0), stay &= kept_is(1, "TWO", 32), w_engine(T, EN_BADREC, 4), stay &= kept_is(0, "ONE", 16) && kept_is(1, "TWO", 32);
    C(FC_TRACK_COPY, 3, -1, T, 0, 0, 0), copy = rx_is_to(3, 0) == RXS_KEPT && rx_kept_of(3, 0) && rx_kept_of(3, 1) && rx_kept_of(3, 1)->nh == rx_kept_of(T, 1)->nh && rx_kept_of(3, 1)->len == 32;
    /* the last bar that was heard, taken at another tempo than the song has afterwards */
    song(), w_bpm(120), C(FC_TRACK_MUTE, 0, -1, 0, 0, 0, 0), w_play(1), roll(6.2), i = C(FC_GRAB, T, -1, 5, 2, 0, 0), grab = i == 2 && rx_kept_len(T, 5) == 32 && rx_kept_of(T, 5) && rx_kept_of(T, 5)->nh > 4, w_bpm(90), grab &= rx_kept_len(T, 5) == 32;
    roll(0.5), undo(0), grab &= rx_kept_len(T, 5) == 0, w_play(0), C(FC_TRACK_MUTE, 0, -1, 1, 0, 0, 0);
    /* saved and opened: a sound of the library by its name; one whose file is not there is a gap, and stays named */
    song(), builtin = C(FC_PAD_BUILTIN, T, -1, 2, 3, 0, 0) != -1000 && rx_is_to(T, 2) == RXS_KEPT, n0 = rx_kept_len(T, 2), n1 = rx_kept_of(T, 2) ? rx_kept_of(T, 2)->nh : -1;
    /* .. as the Move's browser names it: the same sound, as long as it was where that is said; no sound's name, and a file that is not there, refused */
    song(), named = full(FC_PAD_FILE, 0, T, -1, -1, 2, 0, 0, 0, "builtin:3", 9) == 2 && rx_kept_len(T, 2) == n0 && rx_kept_of(T, 2) && rx_kept_of(T, 2)->nh == n1 && !strcmp(P.t[T].slot[2].path, "builtin:3");
    named &= full(FC_PAD_FILE, 0, T, -1, -1, 2, 7, 0, 0, "builtin:3", 9) == 2 && rx_kept_len(T, 2) == 7 && full(FC_PAD_FILE, 0, T, -1, -1, 2, 200, 0, 0, "builtin:3", 9) == 2 && rx_kept_len(T, 2) == n0;
    named &= full(FC_PAD_FILE, 0, T, -1, -1, 2, 0, 0, 0, "builtin:16", 10) == -1000 && full(FC_PAD_FILE, 0, T, -1, -1, 2, 0, 0, 0, "nowhere.wav", 11) == -1000 && rx_kept_len(T, 2) == n0, undo(0), named &= !rx_kept_len(T, 2);
    song(), C(FC_PAD_BUILTIN, T, -1, 2, 3, 0, 0);
    a = st_to_text(&P, &na), saved = strstr(a, "builtin:3") != 0, song(), full(FC_PROJECT_LOAD, 0, -1, -1, -1, 0, 0, 0, 0, a, (int)na);
    saved &= builtin && n0 > 0 && rx_kept_len(T, 2) == n0 && rx_is_to(T, 2) == RXS_KEPT && rx_kept_of(T, 2) && rx_kept_of(T, 2)->nh == n1, b = st_to_text(&P, &nb), saved &= na == nb && !memcmp(a, b, na), free(b);
    q = strstr(a, "builtin:3"), memcpy(q, "gone1.wav", 9), full(FC_PROJECT_LOAD, 0, -1, -1, -1, 0, 0, 0, 0, a, (int)na);
    miss = rx_is_to(T, 2) == RXS_MISSING && !rx_kept_of(T, 2) && rx_kept_len(T, 2) == n0, b = st_to_text(&P, &nb), miss &= strstr(b, "gone1.wav") != 0, w_play(1), roll(0.5), w_play(0);
    free(a), free(b);
    /* clean lets go of what no station plays */
    song();
    bar_of(300), keep_snd(T, 0, 2, 0, 0, "KEPT"), C(FC_SOUNDS_CLEAN, -1, -1, 0, 0, 0, 0), clean = kept_is(0, "KEPT", 16);
    /* its bar in the picture, at rest and while it plays */
    song(), alone(), val_to(RX_TUNE, 0.001f), bar_of(300), keep_snd(T, 0, 2, 0, 0, "BAR"), pic = 1;
    for (i = 0; i < 2; i++) {
        const float *v = (i ? w_play(1) : 0, roll(1), x_fx_view(T, RX_SLOT, 0));
        int j;
        for (j = 0; j < 16; j++)
            pic &= v[1 + RXV_ST] == RXS_KEPT && v[1 + RXV_PLAN + j * 6] == 0 && (v[1 + RXV_PLAN + j * 6 + 4] > 0) == (j % 4 == 0);
    }
    w_play(0);
    /* the limit: 32 MB, 95 seconds of two channels */
    song(), pcm_new(60 * FD_SR), g_pcm[1000] = 0.5f, big = keep_snd(T, 0, 2, 0, 0, "A") == 0 && keep_snd(T, 1, 2, 0, 0, "B") == -1000, snprintf(full1, sizeof full1, "%s", why), big &= !rx_kept_len(T, 1) && kept_is(0, "A", RX_MAXSTEPS);
    big &= keep_snd(T, 1, 1, 0, 0, "B") == 1 && keep_snd(T, 0, 2, 0, 0, "C") == 0;       /* (one channel fits, and the same station's own room counts as free) */
    big &= keep_snd(T, 2, 1, 0, 0, "D") == -1000, snprintf(full2, sizeof full2, "%s", why);
    song(), none[0] = 0, w_engine(T, EN_SUB, 0), good &= C(FC_PAD_BUILTIN, T, -1, 0, 3, 0, 0) == -1000, snprintf(none, sizeof none, "%s", why);
    snprintf(line, sizeof line, "a sound, another, the track again: %s; undone and redone %s; dice, nudge and presets %s; a copy of the track %s", good ? "right" : "WRONG", back ? "right" : "WRONG", stay ? "leave them" : "CHANGE THEM", copy ? "has them" : "LACKS THEM");
    ok("a station's sound comes, goes, and is had back", good && back && stay && copy, line);
    ok("the last bars become a station, whatever the tempo is after", grab, "two bars at 120 are 32 sixteenths at 90 too; undone, it plays its track");
    snprintf(line, sizeof line, "opened again %s; a sound that is not there %s; clean %s", saved ? "the same" : "ANOTHER", miss ? "is a gap, and stays named" : "WRONG", clean ? "leaves a station its sound" : "TOOK A STATION'S SOUND");
    ok("its bar in the picture is where it is struck", pic, "a strike a beat, at rest and while it plays");
    ok("a project keeps them by name", saved && miss && clean, line);
    ok("a sound by its name, as the Move asks for it", named, "the engine's own as its button gives it; as long as it was, put back; no sound's name and a file that is not there are refused");
    snprintf(line, sizeof line, "%s. %s. %s. On a synth: %s", full1, full2, twice, none);
    ok("what the radio cannot hold is refused in words", big && !strcmp(full1, "The radio holds 95 seconds of kept sound. This needs 25 more") && full2[0] && twice[0] && none[0], line);
}
/* ---- a scene for a station, as the Move does it (805's recorder): played once from its start, out loud, without the radio's own track */
#define SCENE(t, scene, k) fullp(FC_AUDIO_REC, 0, t, scene, -1, k, 1, RS_MIX, 0, 3, 0, 0)
static void scene_song(void)                            /* what plays is clip 1, a track on its timeline among them; scene 3 is a clip of two bars, one of a bar in triplets, and one of the radio's own */
{
    int i;
    song(), w_bpm(118), snprintf(P.scene[2], sizeof P.scene[2], "BRIDGE");
    for (i = 1; i < 4; i++)
        C(FC_TRACK_MUTE, i, -1, 0, 0, 0, 0);
    C(FC_CLIP_LEN, 1, 2, 32, 0, 0, 0), C(FC_CLIP_LEN, 2, 2, 12, 0, 0, 0), C(FC_CLIP_LEN, T, 2, 64, 0, 0, 0), P.t[2].clip[2].feel = 1;
    for (i = 0; i < 32; i += 3)
        put(1, 2, i, 50 + i % 7, 100, 1);
    put(2, 2, 0, 72, 110, 2), put(2, 2, 6, 74, 110, 2), put(T, 2, 0, 62, 120, 30);
    val_to(RX_LEVEL, 1), val_to(RX_RECEP, 0.1f);
}
static int as_was(const char *text, size_t n)           /* the project, to the letter */
{
    size_t m;
    char *b = st_to_text(&P, &m);
    const int same = m == n && !memcmp(text, b, n);
    free(b);
    return same;
}
static double air_top(void)                             /* the loudest there is over a hundredth of a second, right now */
{
    double top = 0;
    int i, j;
    for (i = 0; i < 4; i++) {
        const float *o = w_render(128);
        for (j = 0; j < 256; j++)
            top = fmax(top, fabs((double)o[j]));
    }
    return top;
}
static void t_scene(void)
{
    static const char *const HOW[] = { "dropped", "ended", "stopped", "begun again", "the tempo changed", "Record on", "the radio gone" };
    const fd_rec *q = rc_get();
    float *want;
    char *text, line[900], bad[600] = "", no[6][90];
    size_t nt;
    int i, n, m, res, on, clean, stood, kept, name, off = 0, ran, back, solo, only, bars, hits = 0;
    double apart = 0, top = 0, alone_top;
    /* what it is to be: the same with the radio muted. And with the others muted instead, silence: nothing of the radio is in it, though it is the only one that sounds */
    w_init(), scene_song(), C(FC_TRACK_MUTE, T, -1, 1, 0, 0, 0), SCENE(T, 2, 6);
    while (rc_scene_on())
        w_render(128);
    fd_rec_settle(), n = d_sample_frames(T, 6), want = malloc(sizeof *want * (size_t)n), memcpy(want, d_sample_data(T, 6), sizeof *want * (size_t)n);
    scene_song(), C(FC_TRACK_MUTE, 1, -1, 1, 0, 0, 0), C(FC_TRACK_MUTE, 2, -1, 1, 0, 0, 0), w_play(1), roll(1), alone_top = air_top(), w_play(0), roll(2), SCENE(T, 2, 6), roll(0.1), alone_top = air_top() < 1e-6 ? alone_top : -1, C(FC_AUDIO_REC, T, -1, 2, 0, 0, 0), fd_rec_settle();
    /* with the clock standing, and the radio loud and soloed, and the master's DRIVE and GLUE up, which the station passes when it plays: once, at once; nothing of the project changes until the station has it */
    w_init(), scene_song(), w_set(0, DV_SMIX0 + 2, 1, 0.7f), w_set(0, DV_SMIX0 + 2, 2, 0.8f), bars = rx_scene_bars(T, 2), C(FC_ARR_SEEK, -1, -1, 1, 0, 0, 0), C(FC_TRACK_SOLO, T, -1, 1, 0, 0, 0), m = Q.apos, text = st_to_text(&P, &nt);
    res = SCENE(T, 2, 4), on = Q.playing && q->state == RC_ON && Q.tr[1].clip == 2 && Q.tr[4].clip == -1 && q_song_tick() == 0, roll(1), clean = as_was(text, nt), on &= Q.tr[1].clip == 2;
    for (i = 0; i < 4000 && rc_scene_on(); i++)
        w_render(128);
    stood = !Q.playing && Q.apos == m && Q.tr[1].clip == 0 && Q.tr[4].clip == 0 && Q.tr[T].clip == 0, clean &= as_was(text, nt), fd_rec_settle();
    kept = kept_is(4, "BRIDGE", 32) && d_sample_frames(T, 4) == n && d_sample_ch(T, 4) == 1 && q->state == RC_IDLE && rx_is_to(T, 4) == RXS_KEPT && rx_kept_of(T, 4) && rx_kept_of(T, 4)->nh > 7;
    for (i = 0; kept && i < 11; i++)                    /* (it begins on the scene's first frame: where the notes are, one every three sixteenths, are its hits, to a hundredth; not each is a rise) */
        for (m = 0; m < rx_kept_of(T, 4)->nh; m++)
            if (fabs(rx_kept_of(T, 4)->h[m].at - 3 * i) < 0.02) { hits += i ? 1 : 100; break; }
    for (i = 0; kept && i < n; i++)
        apart = fmax(apart, fabs((double)d_sample_data(T, 4)[i] - want[i])), top = fmax(top, fabs((double)want[i]));
    undo(0), back = !rx_kept_len(T, 4) && as_was(text, nt), undo(1), back &= kept_is(4, "BRIDGE", 32), undo(0);
    snprintf(line, sizeof line, "%d bars of it (%d), %d of its 11 notes where they are; %s, and the project meanwhile %s; %d frames, %g from the same with the radio muted and nothing on the master (the loudest %.2f; the radio alone %.3f before, nothing in it); then it %s; undone and redone %s", res, bars, hits % 100 + hits / 100, on ? "at once" : "NOT AT ONCE",
             clean ? "as it was" : "CHANGED", n, apart, top, alone_top, stood ? "stands where it stood" : "DOES NOT STAND", back ? "right" : "WRONG");
    ok("a scene becomes a station: played once from its start, without the radio, which is loud and soloed", res == 2 && bars == 2 && on && clean && kept && stood && back && apart < 1e-6 && top > 0.05 && hits > 107 && alone_top > 0.005, line), free(text);
    /* with the clock running, one track on its timeline: it runs on with what played, and the track is on its timeline again */
    scene_song(), name = SCENE(T, 0, 0) == 2, C(FC_AUDIO_REC, T, -1, 2, 0, 0, 0), fd_rec_settle(), P.scene[0][0] = 0;
    pcm_new(6 * STEP117), tone(0, 4000, 300, 0.5, 2), name &= keep_snd(T, 0, 1, 0, 0, "BEFORE") == 0;      /* (the station had a sound of six sixteenths: an undo gives it back as long as it was) */
    put(3, 1, 0, 48, 100, 4), C(FC_ARR_LAY, 3, -1, 0, 64, 1, 0), C(FC_ARR_BACK, 3, -1, 0, 0, 0, 0), w_play(1), roll(1.3), C(FC_LAUNCH, 1, 2, 1, 0, 0, 0), roll(0.2), m = Q.apos, i = P.afol >> 3 & 1, text = st_to_text(&P, &nt);
    res = SCENE(T, 0, 0), only = Q.tr[3].clip == 0 && Q.tr[1].clip == 0, roll(0.5), only &= Q.tr[3].clip == 0 && as_was(text, nt);
    while (rc_scene_on())
        w_render(128);
    ran = i && Q.playing && Q.tr[1].clip == 2 && Q.apos == m && Q.tr[3].clip == 1 && q_song_tick() < FD_STEP / 4, roll(0.6), ran &= Q.apos > m && Q.tr[3].clip == 1, fd_rec_settle(), name &= kept_is(0, "SCENE 1", 32);
    undo(0), name &= kept_is(0, "BEFORE", 6), undo(1), name &= kept_is(0, "SCENE 1", 32), solo = P.t[T].solo == 0, w_play(0), free(text);
    snprintf(line, sizeof line, "%s; afterwards %s; named %s", only ? "every track from its session" : "NOT THE SCENE", ran ? "the clip and the timeline that played, from where they were" : "SOMETHING ELSE", d_sample_name(T, 0));
    ok(".. with the clock running: the song runs on with what played before", res == 2 && only && ran && name && solo, line);
    /* called off, by whatever: nothing is kept, there is nothing to undo of it, and it stands with what played before */
    for (i = 0; i < 7; i++) {
        int u0, st;
        scene_song(), keep_snd(T, 2, 1, 0, 0, "OLD"), C(FC_LAUNCH, 1, 2, 1, 0, 0, 0), C(FC_ARR_SEEK, -1, -1, 2, 0, 0, 0), m = Q.apos, u0 = u_depth(), text = st_to_text(&P, &nt), w_play(1), roll(0.1);
        SCENE(T, 0, 2), roll(1);
        if (i == 0) C(FC_AUDIO_REC, T, -1, 2, 0, 0, 0);
        else if (i == 1) C(FC_AUDIO_REC, T, -1, 0, 0, 0, 0);
        else if (i == 2) C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        else if (i == 3) C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        else if (i == 4) w_bpm(100), blocks(4), w_bpm(118);
        else if (i == 5) C(FC_RECORD, -1, -1, 1, 0, 0, 0);
        else w_engine(T, EN_SUB, 0);
        blocks(4), roll(i == 6 ? 5 : 0), st = q->state, fd_rec_settle(), C(FC_RECORD, -1, -1, 0, 0, 0, 0);
        if (st != RC_DONE || q->state != RC_IDLE || Q.tr[1].clip != 2 || (i < 6 && (Q.playing || Q.apos != m || u_depth() != u0 || !kept_is(2, "OLD", rx_kept_len(T, 2)) || !as_was(text, nt))) || (i == 6 && P.t[T].engine != EN_SUB))
            off++, snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "; %s: %d, %d, clip %d, playing %d at %d (%d), %d steps (%d)", HOW[i], st, q->state, Q.tr[1].clip, Q.playing, Q.apos, m, u_depth(), u0);
        w_play(0), free(text);
    }
    snprintf(line, sizeof line, "dropped, ended, stopped, begun again, another tempo, Record on, the radio gone%s", off ? bad : ": nothing kept, nothing changed");
    ok(".. called off: nothing is kept, and the song stands where it stood", !off, line);
    /* whole, and not kept after all: no memory for its copy, the radio filled meanwhile, or gone. What it had stays, nothing is to be undone, and why is there to be said */
    for (i = 0, off = 0, bad[0] = 0; i < 4; i++) {
        static const char *const WHY[4][2] = { { "NO MEMORY", "There was no memory for it" }, { "NO ROOM", "The radio holds 95 seconds of kept sound" }, { "", "That track is no radio any more" }, { "", "" } };
        const char *brief, *said;
        int u0, was;
        scene_song(), keep_snd(T, 2, 1, 0, 0, "OLD"), was = rx_kept_len(T, 2), SCENE(T, 0, 2), roll(1);
        if (i == 1) w_bpm(20), C(FC_AUDIO_REC, T, -1, 2, 0, 0, 0), fd_rec_settle(), SCENE(T, 0, 2), roll(0.5), pcm_new(59 * FD_SR), keep_snd(T, 0, 2, 0, 0, "A"), pcm_new(33 * FD_SR), keep_snd(T, 1, 2, 0, 0, "B");
        if (i == 2) w_engine(T, EN_SUB, 0);
        if (i == 3) C(FC_AUDIO_REC, T, -1, 2, 0, 0, 0);
        while (rc_scene_on())
            w_render(128);
        u0 = u_depth(), n = rc_scenes(0);
        if (i == 0) {                                   /* (the host's part, where there is none to be had) */
            fd_cmd k = { 0 };
            k.op = FC_AUDIO_REC, k.flags = FD_CF_CONT, k.t = T, k.c = 0, k.dv = k.pad = -1, k.a = 3, fd_cmd_apply2(&k, 0, 0, 0, 0);
        } else
            fd_rec_settle();
        said = rc_scene_why(&brief);
        if (strcmp(brief, WHY[i][0]) || strncmp(said, WHY[i][1], strlen(WHY[i][1])) || (i == 3 && said[0]) || rc_scenes(0) != n || q->state != RC_IDLE || u_depth() != u0 || (i != 2 && !kept_is(2, "OLD", was)))
            off++, snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "; %d: '%s', '%s', kept %d", i, brief, said, rc_scenes(0) - n);
        else if (i < 3)
            snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "%s%s", i ? ". " : "", said);
        w_play(0);
    }
    ok(".. whole and yet not kept: why is said, and the station has what it had", !off, bad);
    /* how long a scene is: the page's own count is tried by the same numbers (web/js/main/09-selftest.js, rad808kept) */
    for (i = 0, off = 0, bad[0] = 0; i < 10; i++) {
        static const int L[10][4] = { { 16, 5, 0, 1 }, { 17, 5, 0, 2 }, { 16, 5, 1, 2 }, { 12, 5, 1, 1 }, { 16, 3, 0, 2 }, { 24, 4, 0, 2 }, { 32, 7, 0, 1 }, { 48, 6, 1, 3 }, { 256, 5, 0, 8 }, { 48, 2, 0, 8 } };
        fd_clip *c = &P.t[1].clip[9];
        w_new(), w_engine(T, EN_BADREC, 0), put(1, 9, 0, 60, 100, 1), C(FC_CLIP_LEN, 1, 9, L[i][0], 0, 0, 0), c->speed = (uint8_t)L[i][1], c->feel = (uint8_t)L[i][2];
        if (rx_scene_bars(T, 9) != L[i][3] || c->len != L[i][0])
            off++, snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "; %d steps, rate %d, feel %d: %d bars, not %d", c->len, c->speed, c->feel, rx_scene_bars(T, 9), L[i][3]);
    }
    w_new(), w_engine(T, EN_BADREC, 0), full(FC_CLIP_NAME, 0, 1, 9, -1, 0, 0, 0, 0, "MADE", 5), only = P.t[1].clip[9].used && !rx_scene_bars(T, 9), put(T, 9, 0, 60, 100, 1), only &= !rx_scene_bars(T, 9);
    snprintf(line, sizeof line, "ten lengths, by rate and feel%s; a clip with nothing in it, and the radio's own, %s", off ? bad : ": right", only ? "count for nothing" : "COUNT");
    ok(".. as long as its longest clip, to the bar line", !off && only, line);
    /* refused, in words */
    scene_song(), C(FC_RECORD, -1, -1, 1, 0, 0, 0), n = SCENE(T, 0, 0) == -1000, snprintf(no[0], sizeof no[0], "%s", why), C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    n &= SCENE(T, 5, 0) == -1000, snprintf(no[1], sizeof no[1], "%s", why), C(FC_CLIP_LEN, T, 5, 16, 0, 0, 0), put(T, 5, 0, 62, 100, 1), n &= SCENE(T, 5, 0) == -1000 && !strcmp(why, no[1]);
    n &= SCENE(2, 0, 0) == -1000, snprintf(no[2], sizeof no[2], "%s", why), n &= SCENE(T, 0, 0) == 2 && SCENE(T, 2, 0) == -1000, snprintf(no[3], sizeof no[3], "%s", why), C(FC_AUDIO_REC, T, -1, 2, 0, 0, 0);
    n &= SCENE(T, 0, 0) == -1000, snprintf(no[4], sizeof no[4], "%s", why), fd_rec_settle();
    pcm_new(60 * FD_SR), keep_snd(T, 1, 2, 0, 0, "A"), keep_snd(T, 3, 1, 0, 0, "B"), w_bpm(20), n &= SCENE(T, 0, 0) == -1000, snprintf(no[5], sizeof no[5], "%s", why), n &= q->state == RC_IDLE && !Q.playing;
    snprintf(line, sizeof line, "%s. %s. %s. %s. %s. %s", no[0], no[1], no[2], no[3], no[4], no[5]);
    ok(".. refused in words", n && !strcmp(no[0], "Record is on: switch it off first") && !strcmp(no[1], "That scene holds no clip of another track") && !strncmp(no[5], "The radio holds 95 seconds", 26), line);
    w_new(), w_bpm(117.6f), free(want);
}
/* ---- played, stopped and played again: the same bits, in the class by itself */
static int one_again(rig *g, const char *name)
{
    float *a = malloc(sizeof *a * 2 * (size_t)g->n), *b = malloc(sizeof *b * 2 * (size_t)g->n);
    long i;
    g->twice = 1, rig_run(g, a), g->twice = 0, rig_run(g, b);   /* (a: what is heard the second time) */
    for (i = 0; i < 2 * g->n && a[i] == b[i]; i++)
        ;
    if (i < 2 * g->n && !g_bad[0])
        snprintf(g_bad, sizeof g_bad, "; %s is another from %.3f s on", name, (double)(i / 2) / FD_SR);
    free(a), free(b);
    return i == 2 * g->n;
}
static double lasts(float length)                       /* how many sixteenths a dealt note is loud, its instrument's own fall with it */
{
    float v[4 * STEP117 / 32], top = 0;
    int i, n = 0;
    held(4), val_to(RX_LENGTH, length), roll(STEPS(16) - 32.0 / FD_SR);       /* (from the bar line on: the beat's note is half a sixteenth long, the next one four after it) */
    for (i = 0; i < (int)(sizeof v / sizeof v[0]); i++)
        w_render(32), v[i] = loud(2), top = v[i] > top ? v[i] : top;
    for (i = 0; i < (int)(sizeof v / sizeof v[0]); i++)
        n += v[i] > 0.3f * top;
    q_tap = 0, w_play(0), blocks(20);
    return n * 32.0 / STEP117;
}
static void t_length(void)
{
    const double own = lasts(0.5f), brief = lasts(0.25f), more = lasts(0.75f), all = lasts(1);
    snprintf(d, sizeof d, "of a beat's note half a sixteenth long, the next one four after it: %.2f loud as it is, %.2f shorter at 25 %%, %.2f at 75 %%, %.2f at 100 %%", own, own - brief, more, all);
    ok("a dealt note is as long as LENGTH says", own > 0.45 && own < 1 && fabs(own - brief - 0.1875) < 0.06 && fabs(more - 2.25) < 0.15 && all > 3.8, d);
}
static void t_change(void)
{
    static const struct { const char *what; int sounds, way; } ROW[] = {        /* sounds: a while after, its own long note is heard again (1), nothing of it is (0), the dealt go on (2) */
        { "nothing done", 2, RXH_NOTES }, { "its mute taken off", 0, RXH_OPEN }, { "a solo that lets it by", 0, RXH_OPEN }, { "the pads let go", 1, -1 }, { "HOW turned to OPEN", 1, RXH_OPEN }, { "STOP", 0, -1 },
        { "its clip stopped", 0, RXH_OPEN }, { "another clip launched, an empty one", 0, RXH_OPEN }, { "another instrument in the radio's place", 1, -1 }, { "the radio's track cleared", 1, -1 }, { "the radio switched off", 1, -1 },
        { "another project", 0, -1 }, { "its sequencer switched off", 0, RXH_OPEN }, { "an arp put on it", 0, RXH_OPEN }, { "its notes sent to another track, its level at nothing", 0, RXH_OPEN } };
    char bad[900] = "";
    const int rows = (int)(sizeof ROW / sizeof ROW[0]);
    int j, wrong = 0;
    for (j = 0; j < 2 * rows; j++) {                    /* once in short notes; and once in the middle of a long one, which must end there */
        const int i = j % rows, lng = j >= rows;
        int n, was, dealt, after, w;
        float l0, l1;
        held(lng ? 8 : 2), n = g_ntap, roll(STEPS(1.6)), was = way(), dealt = since(2, 0), n = g_ntap;
        if (lng && loud(2) < 0.02f)
            wrong++, snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "; no long note before %s", ROW[i].what);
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
        if (was != RXH_NOTES || dealt < (lng ? 1 : 6) || w != ROW[i].way || (ROW[i].sounds == 2 ? lng ? after : after < 1 : ROW[i].sounds ? after != 1 || l1 < 0.02f : after || l1 > 0.001f)) {
            wrong++;
            snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "; %s: %d before (%d dealt), %d after, %d notes, %.3f then %.3f", ROW[i].what, was, dealt, w, after, (double)l0, (double)l1);
        }
        q_tap = 0, w_play(0), blocks(20);
    }
    snprintf(d, sizeof d, "%d ways out, each in short notes and in the middle of a long one%s", rows - 1, bad);
    ok("every way out of NOTES ends the dealt notes, and its own go on where they should", !wrong, d);
}
/* What was just heard, or a scene, put in a place, and other sounds tried in that place after it: one undo gives back the grab, one more what the place had before it, whatever
 * kind of place it is: a radio's station, a sampler, one of an audio track's sixteen. Sounds tried one after the other stay one step */
static void t_grabbed(void)
{
    static const struct { const char *what; int type, slot; } ROW[] = { { "a station", 0, 5 }, { "a sampler", 1, 0 }, { "an audio track", 3, 2 } };
    char bad[500] = "", line[700], name[6][24];
    int i, j, k, wrong = 0;
    for (i = 0; i < 4; i++) {                           /* (the last: a scene kept by a station) */
        const int r = i % 3, t = r ? 6 : T, slot = ROW[r].slot;
        int good = 1;
#define NAMED(q) snprintf(name[q], sizeof name[q], "%s", d_sample_name(t, slot))
        song(), w_bpm(120), C(FC_TRACK_MUTE, 0, -1, 0, 0, 0, 0), C(FC_TRACK_TYPE, t, -1, ROW[r].type, 0, 0, 0), NAMED(5);
        C(FC_PAD_BUILTIN, t, -1, slot, 1, 0, 0), NAMED(0);
        if (i < 3) w_play(1), roll(4.2), good &= C(FC_GRAB, t, -1, slot, 1, 0, 0) == 1, w_play(0);
        else {
            C(FC_CLIP_LEN, 1, 2, 16, 0, 0, 0), put(1, 2, 0, 60, 100, 4), good &= SCENE(t, 2, slot) >= 1;
            while (rc_scene_on())
                w_render(128);
            fd_rec_settle();
        }
        NAMED(1), C(FC_PAD_BUILTIN, t, -1, slot, 2, 0, 0), C(FC_PAD_BUILTIN, t, -1, slot, 3, 0, 0), NAMED(2);
        good &= strcmp(name[0], name[1]) && strcmp(name[1], name[2]);
        undo(0), NAMED(3), good &= !strcmp(name[3], name[1]), undo(0), NAMED(4), good &= !strcmp(name[4], name[0]);
        if (i < 3) undo(0), good &= !strcmp(d_sample_name(t, slot), name[5]), undo(1), good &= !strcmp(d_sample_name(t, slot), name[0]);      /* (before the first: what the place began with. The scene's clip was made between) */
        for (j = 0; j < 2; j++)
            undo(1), NAMED(3 + j), good &= !strcmp(name[3 + j], name[1 + j]);
        for (j = 0; j < 2; j++)                         /* (and tried again after an undo: its step is still its own) */
            undo(0);
        undo(1), C(FC_PAD_BUILTIN, t, -1, slot, 4, 0, 0), undo(0), NAMED(3), good &= !strcmp(name[3], name[1]);
#undef NAMED
        if (!good) {
            wrong++, k = (int)strlen(bad), snprintf(bad + k, sizeof bad - (size_t)k, "; %s%s: %s, %s, %s, then %s, %s", ROW[r].what, i == 3 ? "'s scene" : "", name[0], name[1], name[2], name[3], name[4]);
        }
    }
    snprintf(line, sizeof line, "a station, its scene, a sampler, an audio track%s", wrong ? bad : ": the grab, then what was there before it");
    ok("a grab is not lost by the sounds tried in its place after it", !wrong, line);
}
/* another instrument in the place of a radio that keeps sounds (or of a WAVES that has its own): undone, all is as it was, a sound with no file yet and one whose file is
 * missing too; the project's file and CLEAN UNUSED SOUNDS name what the stations play. The clip plays on, a mute set since stays, and the steps before it can still be undone */
static char g_names[80][64];
static int g_named;
int fd_host_clean(char (*names)[64], int n);
int fd_host_clean(char (*names)[64], int n) { memcpy(g_names, names, sizeof *names * (size_t)(n < 80 ? n : 80)), g_named = n; return 0; }
static int is_named(const char *a) { int i, n = 0; for (i = 0; i < g_named; i++) n += !strcmp(g_names[i], a); return n; }
static char *places(int t)                              /* what its places say and hold (a radio has eight), from malloc */
{
    char *a = calloc(1, 8000), *p = a;
    int i;
    for (i = 0; i < (P.t[t].engine == EN_BADREC ? 8 : 16); i++)
        p += sprintf(p, "%d '%s' %p %d %d %d %d %s;", i, P.t[t].slot[i].path, (const void *)d_sample_data(t, i), d_sample_frames(t, i), d_slot_missing(t, i), P.t[t].slot[i].src, i < 8 && P.t[t].engine == EN_BADREC ? rx_kept_len(t, i) : 0, d_sample_data(t, i) ? d_sample_name(t, i) : "");
    return a;
}
static int same_but_next(const char *a, const char *b)  /* two projects' texts, but for the number the next new device gets */
{
    const char *p = strstr(a, "\"nextid\":"), *q = strstr(b, "\"nextid\":");
    return p && q && p - a == q - b && !memcmp(a, b, (size_t)(p - a)) && !strcmp(strchr(p, '\n'), strchr(q, '\n'));
}
static void t_other(void)
{
    static const struct { const char *what; int engine, kind; } WAY[] = { { "SUB", EN_SUB, 0 }, { "ZONES", EN_ZONES, 0 }, { "ELASTICAT", EN_ELASTI, 0 }, { "WAVES or the radio", -1, 0 }, { "a ZONES preset", EN_ZONES, 1 },
        { "an ELASTICAT preset", EN_ELASTI, 1 }, { "a ZONES chain", EN_ZONES, 2 }, { "an ELASTICAT chain", EN_ELASTI, 2 }, { "SUB, then ZONES", EN_SUB, 3 }, { "ELASTICAT, then ZONES", EN_ELASTI, 3 } };
    const int ways = (int)(sizeof WAY / sizeof WAY[0]);
    char bad[900] = "", line[1100];
    int from, w, i, wrong = 0;
    for (from = 0; from < 2; from++)
        for (w = 0; w < ways; w++) {
            const int en = WAY[w].engine < 0 ? from ? EN_BADREC : EN_WAVES : WAY[w].engine, kind = WAY[w].kind;
            char *a, *b, *c, *q, *pl[4], *txt = 0;
            size_t na, nb, n = 0;
            float before;
            int64_t t0;
            int good = 0, r;
            song(), C(FC_TRACK_TYPE, 1, -1, 0, 0, 0, 0), w_engine(1, kind == 1 || kind == 2 ? en : EN_SUB, 0);
            if (en == EN_ZONES && kind) C(FC_ZONE, 1, -1, 1, 60, 60, 0), snprintf(P.t[1].slot[0].path, 100, "zone.wav");
            if (en == EN_ELASTI && kind) for (i = 0; i < 4; i++) C(FC_PAD_BUILTIN, 1, -1, i, 4 + i, 0, 0);
            if (from) {
                w_engine(T, EN_WAVES, 0);
                for (i = 0; i < 3; i++) C(FC_PAD_BUILTIN, T, -1, i ? 7 * i + 1 : 0, 1 + i, 0, 0);
            } else
                w_play(1), C(FC_TRACK_MUTE, 0, -1, 0, 0, 0, 0), roll(5), C(FC_GRAB, T, -1, 0, 1, 0, 0), C(FC_GRAB, T, -1, 1, 2, 0, 0), C(FC_GRAB, T, -1, 5, 1, 0, 0), w_play(0);
            snprintf(P.t[T].slot[0].path, sizeof P.t[T].slot[0].path, "proj:ONE.wav");
            snprintf(P.t[T].slot[from ? 15 : 5].path, sizeof P.t[T].slot[0].path, "proj:GONE.wav"), d_sample_missing(T, from ? 15 : 5, 1);
            before = P.t[T].insp[0][0], C(FC_INSERT_ADD, T, -1, -1, 0, 0, 0);       /* (a step of its devices before it) */
            w_play(1), roll(3), t0 = Q.tr[T].t0;
            a = st_to_text(&P, &na), pl[0] = places(T);
            if (kind == 1) txt = st_preset_text(&P, 1, -1, 0, "OTHER", &n);
            if (kind == 2) txt = st_kit_text(&P, 1, "OTHER", &n, 1);
            r = txt ? full(FC_PRESET_LOAD, 0, T, -1, -1, 0, kind == 2, 0, 0, txt, (int)n) : C(FC_ENGINE, T, -1, en, 0, 0, 0);
            if (kind == 3) r = r == -1000 ? r : C(FC_ENGINE, T, -1, EN_ZONES, 0, 0, 0);
            good |= r == -1000 || P.t[T].engine != (kind == 3 ? EN_ZONES : en);
            pl[1] = places(T), blocks(40);
#define BACK(dir) (undo(dir), kind == 3 ? undo(dir) : 0)
            BACK(0), P.t[T].dname[0] = from ? 0 : P.t[T].dname[0], b = st_to_text(&P, &nb), pl[2] = places(T);     /* (a synth's preset leaves its name behind when it is undone, a WAVES' as any: not what is asked here) */
            good |= !same_but_next(a, b) << 1 | (strcmp(pl[0], pl[2]) != 0) << 2 | (kind != 2 && Q.tr[T].t0 != t0) << 3;
            BACK(1), pl[3] = places(T), good |= (strcmp(pl[1], pl[3]) != 0) << 4;
            C(FC_TRACK_MUTE, 3, -1, 0, 0, 0, 0), C(FC_TRACK_MUTE, T, -1, 1, 0, 0, 0), blocks(40), BACK(0), free(pl[2]), pl[2] = places(T);
            good |= (strcmp(pl[0], pl[2]) != 0) << 5 | (kind != 2 && !P.t[T].mute) << 6;
            c = st_to_text(&P, &nb), q = strstr(c, "\"sounds\":[\"proj:ONE.wav\",\""), good |= (!q || !strstr(q, "proj:GONE.wav")) << 7;
            if (kind != 2) undo(0), good |= (P.t[T].ins[0] != 0 || P.t[T].insp[0][0] != before) << 8, undo(1);
            g_named = 0, C(FC_SOUNDS_CLEAN, -1, -1, 0, 0, 0, 0), good |= (!is_named("ONE.wav") || !is_named("GONE.wav")) << 9;
            free(pl[2]), pl[2] = places(T), good |= (strcmp(pl[0], pl[2]) != 0) << 10;
            w_play(0), w_new(), full(FC_PROJECT_LOAD, 0, -1, -1, -1, 0, 0, 0, 0, c, (int)nb), good |= (strcmp(P.t[T].slot[0].path, "proj:ONE.wav") != 0) << 11;
            if (good)
                wrong++, i = (int)strlen(bad), snprintf(bad + i, sizeof bad - (size_t)i, "; %s to %s: %x", from ? "WAVES" : "a radio", WAY[w].what, good);
            free(a), free(b), free(c), free(txt);
            for (i = 0; i < 4; i++) free(pl[i]);
        }
#undef BACK
    snprintf(line, sizeof line, "a radio's and a WAVES', %d ways each%s", ways, wrong ? bad : ": undone, redone, undone, cleaned up, saved and opened");
    ok("another instrument tried and undone: the sounds it kept are all there", !wrong, line);
}
/* The edges of a borrowed cell. Every strike of the tune's track is worked out from the rule and compared, none more and none less: a note is the cell's that the sixteenth
 * lies in which it is played for (up to a quarter of a sixteenth before it); of a borrowed cell's, none is played and one is dealt on each of the beat's hits; every other one
 * is played once, at its own time; and what is still held for a sixteenth or more when a borrowed cell ends is struck there again. The track's own notes: a run with nothing
 * borrowed. The second half moves the needle by hand in that quarter: always one strike there */
typedef struct { int kit, early, swing, ratch; float len; } edge_row;
static int g_grid;
static void edge_song(const edge_row *e, int uni)
{
    int i;
    bare(), universe_to(uni);
    if (e->kit)
        C(FC_TRACK_TYPE, 2, -1, 2, 0, 0, 0), C(FC_CLIP_LEN, 2, 0, 16, 0, 0, 0), C(FC_LAUNCH, 2, 0, 1, 0, 0, 0), C(FC_TRACK_MUTE, 2, -1, 1, 0, 0, 0);
    for (i = 0; i < 16; i++)
        put(2, 0, i, e->kit ? 42 : 50 + i, 100, e->len), P.t[2].clip[0].t[i].ratch = (uint8_t)e->ratch;
    for (i = 0; i < P.t[2].clip[0].nn; i++)
        P.t[2].clip[0].n[i].micro = (int8_t)-e->early;
    if (e->swing)
        C(FC_FN, 2, 0, 0, 0, LF_SWING, 0), C(FC_FN, 2, 0, 3, 0, 0, (float)e->swing);
    for (i = 0; i < 16; i += 2)
        put(0, 0, i, 40, 127, 0.5f);
    val_to(RX_BORROW, 0.6f), val_to(RX_HOW, RXH_NOTES), val_to(RX_GRID, (float)g_grid), val_to(RX_LENGTH, 0.1f), val_to(RX_RECEP, 0.3f), val_to(RX_TUNE, 0.2f);
}
#define NEAR(a, b, by) ((a) - (b) <= (by) && (b) - (a) <= (by))
static int edge_count(const edge_row *e, int uni, int *cells, char *say, int cap)       /* how many strikes are wrong */
{
    static tapped OWN[4000], GOT[4000];
    static int cell[600];
    const int steps = 100;
    int no = 0, ng = 0, i, j, s, bad = 0;
    int64_t from0;
    static uint8_t used[4000];
    for (i = 0; i < 2; i++) {                           /* first with nothing borrowed */
        edge_song(e, uni), val_to(RX_HOW, i ? RXH_NOTES : RXH_OPEN), g_ntap = 0, q_tap = tap, w_play(1), w_render(128), from0 = Q.tick - q_song_tick();
        for (s = 0, j = 1; s < steps; j++) {
            if ((long)j * 128 >= (long)s * STEP117 + 128) {
                rx_now w;
                rx_now_of(T, &w), cell[s++] = w.way == RXH_NOTES && w.m == 2;
            }
            w_render(128);
        }
        q_tap = 0, w_play(0), blocks(20);
        for (j = 0; j < g_ntap && (i ? ng : no) < 4000; j++)
            if (TAP[j].t == 2)
                TAP[j].tick -= from0, i ? (GOT[ng++] = TAP[j]) : (OWN[no++] = TAP[j]);
    }
    memset(used, 0, sizeof used);
#define TAKE(p, at, by) do { for (j = 0; j < ng && (used[j] || ((p) >= 0 && GOT[j].pitch != (p)) || !NEAR(GOT[j].tick, (int64_t)(at), by)); j++) { } \
        if (j < ng) used[j] = 1; else if (!bad++) snprintf(say, (size_t)cap, "none at %.3f", (double)(at) / FD_STEP); } while (0)
    for (i = 0; i < no; i++) {                          /* the track's own */
        s = (int)((OWN[i].tick + FD_STEP / 4) / FD_STEP);
        if (s < steps - 1 && !cell[s])
            TAKE(OWN[i].pitch, OWN[i].tick, 0);
    }
    for (s = 0; s < steps - 1; s++) {
        if (s && cell[s - 1] && !cell[s])               /* what is held over the end */
            for (i = 0; i < no; i++) {
                const int64_t edge = (int64_t)s * FD_STEP;
                int over = OWN[i].tick + FD_STEP / 4 >= edge || OWN[i].tick + (int64_t)(e->len * FD_STEP) - edge < FD_STEP - 8 || e->ratch > 1;
                for (j = 0; j < no && !over; j++)       /* (its clip strikes that pitch again before then, or soon after) */
                    over = OWN[j].pitch == OWN[i].pitch && OWN[j].tick > OWN[i].tick && OWN[j].tick < edge + FD_STEP - 8;
                if (!over)
                    TAKE(OWN[i].pitch, edge, 8);
            }
        *cells += s && cell[s - 1] != cell[s];
        if (cell[s] && !(s & 1))                        /* the beat's hit */
            TAKE(-1, (int64_t)s * FD_STEP, 8);
    }
#undef TAKE
    for (j = 0; j < ng; j++)
        if (!used[j] && GOT[j].tick < (int64_t)(steps - 2) * FD_STEP && !bad++)
            snprintf(say, (size_t)cap, "one too many at %.3f, pitch %d", (double)GOT[j].tick / FD_STEP, GOT[j].pitch);
    return bad;
}
static void t_edges(void)
{
    static const edge_row ROW[] = { { 0, 0, 0, 1, 1 }, { 0, 1, 0, 1, 1 }, { 0, 4, 0, 1, 1 }, { 0, 6, 0, 1, 1 }, { 0, 7, 0, 1, 1 }, { 0, 4, 0, 1, 1.1f }, { 0, 4, 0, 1, 2 }, { 0, 1, 0, 1, 3 }, { 0, 0, 0, 1, 2 }, { 0, 0, 0, 1, 3 },
        { 0, 4, 60, 1, 1 }, { 0, 0, 60, 1, 1 }, { 0, 0, 0, 2, 1 }, { 0, 0, 0, 4, 1 }, { 0, 1, 0, 4, 1 }, { 0, 4, 60, 3, 1 },
        { 1, 0, 0, 1, 1 }, { 1, 1, 0, 1, 1 }, { 1, 4, 0, 1, 1 }, { 1, 6, 0, 1, 1 }, { 1, 7, 0, 1, 1 }, { 1, 0, 0, 1, 2 }, { 1, 0, 0, 1, 3 }, { 1, 4, 0, 1, 3 }, { 1, 4, 60, 1, 1 }, { 1, 0, 0, 4, 1 }, { 1, 1, 0, 3, 1 } };
    const int rows = (int)(sizeof ROW / sizeof ROW[0]);
    char bad[700] = "", line[900];
    int i, wrong = 0, cells = 0, uni, n[2] = { 0, 0 }, tries = 0;
    for (i = 0; i < rows; i++)
        for (uni = 0; uni < 2; uni++) {
            char say[80] = "";
            int w;
            g_grid = uni ? 1 : 2, w = edge_count(&ROW[i], uni * 7, &cells, say, sizeof say);
            if (w && ++wrong < 7)
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "; %s, %d/24 early, swing %d, ratchet %d, length %.1f: %d wrong, %s", ROW[i].kit ? "a kit" : "a synth", ROW[i].early, ROW[i].swing, ROW[i].ratch, (double)ROW[i].len, w, say);
        }
    snprintf(line, sizeof line, "%d edges, notes up to 7/24 early, swung, ratcheted and long, on a synth and a kit%s", cells, bad);
    ok("a borrowed cell's edge: every note is struck once, by its clip or by the beat", !wrong && cells > 400, line);
    bad[0] = 0, wrong = 0;
    for (uni = 0; uni < 240; uni++) {                   /* the needle moved by hand between an early note and the edge it is early for */
        static const edge_row H[] = { { 0, 5, 0, 1, 0.8f }, { 1, 5, 0, 1, 0.8f }, { 0, 6, 0, 1, 0.8f } };
        const int s = 8 + 2 * (int)any(12);
        int64_t from0, edge;
        int k = 0, before;
        rx_now w;
        g_grid = 1, edge_song(&H[uni % 3], uni), val_to(RX_BORROW, uni & 1 ? 0.6f : 1), g_ntap = 0, q_tap = tap, w_play(1), w_render(32), from0 = Q.tick - q_song_tick(), edge = from0 + (int64_t)s * FD_STEP;
        while (Q.tick < edge - H[uni % 3].early * 48 + 8)
            w_render(32);
        for (i = (int)any(24); i > 0 && Q.tick < edge - 20; i--)
            w_render(32);
        rx_now_of(T, &w), before = w.way == RXH_NOTES && w.m == 2;
        switch (any(6)) {
        case 0: C(FC_INST_ACT, T, -1, RXA_DICE, 1 + (int)any(1023), 0, 0), val_to(RX_HOW, RXH_NOTES); break;
        case 1: val_to(RX_TUNE, (float)any(100) / 100); break;
        case 2: val_to(RX_BORROW, any(2) ? 1 : 0); break;
        case 3: w_engine(T, EN_SUB, 0); break;
        case 4: C(FC_DEVICE_POWER, T, -1, 1, 0, 0, 0); break;
        default: C(FC_PAD, T, -1, any(2) ? 62 : 60, 127, 0, 0), C(FC_PAD, T, -1, any(2) ? 60 : 62, 127, 0, 0); break;
        }
        while (Q.tick < edge + 250)
            w_render(32);
        rx_now_of(T, &w), i = w.way == RXH_NOTES && w.m == 2, tries += before != i, n[i]++;
        for (i = 0; i < g_ntap; i++)
            k += TAP[i].t == 2 && TAP[i].tick >= edge - 300 && TAP[i].tick < edge + 250;
        if (k != 1 && !wrong++)
            snprintf(bad, sizeof bad, "; try %d, sixteenth %d: %d strikes, borrowed %d before and %d after", uni, s, k, before, w.way == RXH_NOTES && w.m == 2);
        C(FC_PAD, T, -1, 62, 0, 0, 0), C(FC_PAD, T, -1, 60, 0, 0, 0), q_tap = 0, w_play(0), blocks(20);
    }
    snprintf(line, sizeof line, "240 times by DICE, TUNE, BORROW, the pads, another instrument and its switch, %d of them into or out of a borrowed cell; %d not one strike%s", tries, wrong, bad);
    ok("a hand that moves the needle right before an edge: never two strikes, never none", !wrong && tries > 40, line);
}
/* a note of the clip before is not struck again after a borrowed cell; and hits by hand are told where they are while a track with its instrument off plays its clip */
static void t_over(void)
{
    char line[300];
    int i, n, dealt, old = 0, own = 0, told[2], late = 0;
    bare(), q_tap = tap, P.launch = 0, C(FC_CLIP_LEN, 2, 0, 128, 0, 0, 0), put(2, 0, 0, 40, 100, 128), C(FC_CLIP_LEN, 2, 1, 16, 0, 0, 0);
    for (i = 0; i < 16; i += 4)
        put(2, 1, i, 72, 100, 1);
    for (i = 0; i < 16; i += 2)
        put(0, 0, i, 40, 127, 0.5f);
    val_to(RX_BORROW, 0), val_to(RX_HOW, RXH_NOTES), val_to(RX_LENGTH, 0.1f), val_to(RX_SLIP, 0), g_ntap = 0, w_play(1), roll(STEPS(8)), C(FC_LAUNCH, 2, 1, 1, 0, 0, 0), roll(STEPS(24)), n = g_ntap;
    C(FC_PAD, T, -1, 62, 127, 0, 0), C(FC_PAD, T, -1, 60, 127, 0, 0), roll(STEPS(4)), dealt = since(2, n), C(FC_PAD, T, -1, 62, 0, 0, 0), C(FC_PAD, T, -1, 60, 0, 0, 0), roll(STEPS(13));
    for (i = n; i < g_ntap; i++)
        old += TAP[i].t == 2 && TAP[i].pitch == 40, own += TAP[i].t == 2 && TAP[i].pitch == 72;
    q_tap = 0, w_play(0), blocks(20);
    snprintf(line, sizeof line, "%d dealt, %d of the clip's that plays, %d of the one before", dealt, own, old);
    ok("a note of the clip before is not struck after a borrowed cell", dealt && own > dealt && !old, line);
    for (i = 0; i < 2; i++) {
        bare(), put(3, 0, 0, 50, 100, 1);
        if (i)
            C(FC_DEVICE_POWER, 3, -1, 1, 0, 0, 0);
        g_ntold = 0, rx_tap = tell, w_play(1), roll(STEPS(1.9));
        for (n = 0; n < 6; n++)
            C(FC_PAD, 2, -1, 65, 77 + n, 0, 0), roll(STEPS(1)), C(FC_PAD, 2, -1, 65, 0, 0, 0), roll(STEPS(1));
        rx_tap = 0, w_play(0);
        for (told[i] = n = 0; n < g_ntold; n++)
            if (TOLD[n].k == 2)
                late += fabs(TOLD[n].at - 1.9 - 2 * told[i]++) > 0.05;
    }
    snprintf(line, sizeof line, "six by hand: %d told with it on, %d with it off, %d not where they are", told[0], told[1], late);
    ok("a track whose instrument is off takes no hit played by hand away", told[0] == 6 && told[1] == 6 && !late, line);
}
/* two radios, one that plays the session and one that follows its timeline, which began a beat into a bar: each deals as it does alone */
static void t_two(void)
{
    static tapped GOT[3][2000];
    int run, i, n[3], same[2] = { 1, 1 }, j;
    int64_t from0 = 0;
    char line[200];
    for (run = 0; run < 3; run++) {                     /* the timeline's alone, the session's alone, both */
        bare();
        for (i = 0; i < 16; i++)
            put(2, 0, i, 50 + i, 100, 1), put(4, 0, i, 70 + i, 100, 1);
        for (i = 0; i < 16; i += i % 8 == 3 ? 5 : 3)
            put(0, 0, i, 40, 127, 0.5f);
        if (run == 0) w_engine(T, EN_SUB, 0);
        if (run != 1) w_engine(6, EN_BADREC, 0);
        for (i = 6; i < 8; i++)
            if (rx_is(i))
                full(FC_PARAM_SET, 0, i, -1, DV_SOUND, RX_HOW, -1, 0, RXH_NOTES, 0, 0), full(FC_PARAM_SET, 0, i, -1, DV_SOUND, RX_DRIFT, -1, 0, 0, 0, 0);
        C(FC_ARR_SEEK, -1, -1, 4, 0, 1, 0), C(FC_ARR_BACK, 6, -1, 0, 0, 0, 0), g_ntap = 0, q_tap = tap, w_play(1), blocks(1), from0 = Q.tick - q_song_tick();
        if (run != 1) C(FC_PAD, 6, -1, 64, 127, 0, 0), C(FC_PAD, 6, -1, 60, 127, 0, 0);
        if (run != 0) C(FC_PAD, T, -1, 62, 127, 0, 0), C(FC_PAD, T, -1, 60, 127, 0, 0);
        roll(STEPS(80)), q_tap = 0, w_play(0), blocks(20);
        for (i = n[run] = 0; i < g_ntap && n[run] < 2000; i++)
            if (TAP[i].t == (run == 1 ? 2 : 4) || (run == 2 && TAP[i].t == 2))
                GOT[run][n[run]] = TAP[i], GOT[run][n[run]++].tick -= from0;
    }
    for (run = 0; run < 2; run++)
        for (i = j = 0; i < n[2] || j < n[run]; i++) {
            if (i < n[2] && GOT[2][i].t != (run ? 2 : 4))
                continue;
            same[run] &= i < n[2] && j < n[run] && GOT[2][i].pitch == GOT[run][j].pitch && NEAR(GOT[2][i].tick, GOT[run][j].tick, 8), j++;
        }
    snprintf(line, sizeof line, "%d notes dealt by the timeline's, %s, and %d by the session's, %s", n[0], same[0] ? "the same" : "OTHERS", n[1], same[1] ? "the same" : "OTHERS");
    ok("a radio on its timeline and one in the session each keep their own half bars", same[0] && same[1] && n[0] > 20 && n[1] > 20, line);
}
/* why NOTES is not at work, though it is chosen: the panel, the large view and the Move say it by the number given here (badrec.h, RXW_*) */
static void t_why(void)
{
    static const struct { const char *what; int why; } ROW[] = { { "muted, by its clip", RXW_CAN }, { "heard by itself", RXW_HEARD }, { "its notes sent on", RXW_SENT }, { "its clip stopped", RXW_NOCLIP }, { "an audio track", RXW_AUDIO },
        { "an arp", RXW_PLAYS }, { "another radio's already", RXW_TAKEN }, { "its sequencer off", RXW_OFF }, { "an audio track heard by itself", RXW_AUDIO } };
    const int rows = (int)(sizeof ROW / sizeof ROW[0]), n = 16 * STEP117;
    char bad[600] = "", line[800];
    int i, j, wrong = 0;
    for (i = 0; i < rows; i++) {
        const float *v;
        if (ROW[i].why == RXW_AUDIO) {
            float *x = malloc(sizeof *x * (size_t)n);
            bare(), C(FC_TRACK_TYPE, 2, -1, 3, 0, 0, 0);
            for (j = 0; j < n; j++)
                x[j] = (float)(0.6 * exp(-(double)(j % (4 * STEP117)) / FD_SR * 9) * sin(2 * M_PI * 110 * j / FD_SR));
            d_sample_set2(2, 0, x, n, 1, FD_SR, "STRIKES"), C(FC_AUDIO_CLIP, 2, 0, 0, 0, 0, 0), C(FC_CLIP_LEN, 2, 0, 16, 0, 0, 0), C(FC_LAUNCH, 2, 0, 1, 0, 0, 0), C(FC_TRACK_MUTE, 2, -1, i != rows - 1, 0, 0, 0);
            for (j = 0; j < 16; j += 4)
                put(0, 0, j, 40, 127, 0.5f);
            val_to(RX_BORROW, 1), val_to(RX_HOW, RXH_NOTES), w_play(1), roll(STEPS(1)), C(FC_PAD, T, -1, 62, 127, 0, 0), C(FC_PAD, T, -1, 60, 127, 0, 0), roll(STEPS(16));
        } else
            held(4);
        switch (ROW[i].why) {
        case RXW_HEARD: C(FC_TRACK_MUTE, 2, -1, 0, 0, 0, 0); break;
        case RXW_SENT: C(FC_TRACK_MUTE, 2, -1, 0, 0, 0, 0), w_set(2, DV_MIX, MX_LEVEL, 0), C(FC_ROUTE, -1, -1, 2 * 4 + 1, 5 * 4 + 0, 2, 0); break;
        case RXW_NOCLIP: C(FC_LAUNCH, 2, -1, 1, 0, 0, 0); break;
        case RXW_PLAYS: C(FC_MIDI_FX, 2, -1, 1, -1, MZ_ARP, 0); break;
        case RXW_TAKEN:                                 /* (a radio on a lower track, set as this one is, with the same two pads held) */
            w_engine(5, EN_BADREC, 0);
            for (j = 0; j < RX_NP; j++)
                w_set(5, DV_SOUND, j, P.t[T].synth[j]);
            C(FC_PAD, 5, -1, 62, 127, 0, 0), C(FC_PAD, 5, -1, 60, 127, 0, 0);
            break;
        case RXW_OFF: C(FC_DEVICE_POWER, 2, -1, 0, 0, 0, 0); break;
        default: break;
        }
        roll(0.02), v = x_fx_view(T, RX_SLOT, 0);
        if (!v || (int)v[1 + RXV_WHY] != ROW[i].why || (int)v[1 + RXV_WAY] != (ROW[i].why ? RXH_OPEN : RXH_NOTES) + 1 || (int)v[1 + RXV_M] != 2)
            wrong++, snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "; %s: reason %d, way %d, station %d", ROW[i].what, v ? (int)v[1 + RXV_WHY] : -1, v ? (int)v[1 + RXV_WAY] : -1, v ? (int)v[1 + RXV_M] : -1);
        C(FC_PAD, T, -1, 62, 0, 0, 0), C(FC_PAD, T, -1, 60, 0, 0, 0), C(FC_PAD, 5, -1, 62, 0, 0, 0), C(FC_PAD, 5, -1, 60, 0, 0, 0), q_tap = 0, w_play(0), blocks(20);
    }
    snprintf(line, sizeof line, "nine ways for a tune's track to be%s", wrong ? bad : ": each has its own reason, an audio track that it has no pitch, however it is heard");
    ok("why NOTES cannot move a station's notes is told as it is", !wrong, line);
}
static void t_hang(void)                                /* anything at all, 20,000 times: then every clip stops, and every track must fall silent */
{
    char hung[300] = "", line[600];
    int i, t, rounds = 0, wrong = 0, dealt = 0;
    int pads[24][2], np = 0;
    g_seed = 4711, song(), w_play(1);
    for (i = 0; i < 20000; i++) {
        t = (int)any(8);
        switch (any(27)) {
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
        case 25:                                        /* a station's sound comes, changes and goes while it plays */
            if (P.t[T].engine != EN_BADREC)
                break;
            if (any(3) == 0) C(FC_PAD_BUILTIN, T, -1, (int)any(8), any(3) ? 16 : (int)any(16), 0, 0);
            else if (any(6) == 0) C(FC_SOUNDS_CLEAN, -1, -1, 0, 0, 0, 0);
            else if (any(3) == 0) C(FC_GRAB, T, -1, (int)any(8), 1, 0, 0);
            else pcm_new(500 + (int)any(90000)), tone((int)any(9000), 9000, 300, 0.5, 2), tone(g_pn / 2, 9000, 300, 0.5, 2), keep_snd(T, (int)any(8), 1 + (int)any(2), any(3) ? 0 : 48000, 0, "ANY");
            break;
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

/* ---- a song with it as a file: the eight stations, the needle wandering, NOTES at work, two notes that throw; twenty seconds */
static int export(const char *path)
{
    const long all = 20 * FD_SR / 128;
    const uint32_t bytes = (uint32_t)(all * 128 * 4), h[11] = { 0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 0x00020001, FD_SR, FD_SR * 4, 0x00100004, 0x61746164, bytes };
    FILE *f = fopen(path, "wb");
    long i;
    int j;
    if (!f)
        return perror(path), 1;
    song(), universe_to(417), val_to(RX_RECEP, 0.35f), val_to(RX_BLEED, 0.6f), val_to(RX_DRIFT, 0.4f), put(T, 0, 8, 62, 90, 6), put(T, 0, 24, 65, 120, 4), w_lock(T, 0, 8, RX_ONHIT, 2), w_lock(T, 0, 24, RX_ONHIT, 1);
    for (w_play(1), fwrite(h, 4, 11, f), i = 0; i < all; i++) {
        const float *o = w_render(128);
        int16_t w[256];
        for (j = 0; j < 256; j++)
            w[j] = (int16_t)lroundf(fmaxf(-1, fminf(1, o[(j & 1) * 128 + j / 2])) * 32767);
        fwrite(w, 2, 256, f);
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv)
{
    int i;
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
        printf("a block of 128: %.2f us as it comes, %.2f at its worst; with eight kept sounds %.2f and %.2f\n", g_us[0][0], g_us[0][1], g_us[1][0], g_us[1][1]);
        return 0;
    }
    if (argc > 2 && !strcmp(argv[1], "--export"))
        return real(), export(argv[2]);
    t_choices();
    i = each_case(one_blocks), snprintf(d, sizeof d, "%d of %d cases the same bits in blocks of 32, 37, 128 and 512%s", i, g_ncase, g_bad);
    ok("its sound does not hang on the block's size", !g_bad[0], d);
    g_bad[0] = 0, i = each_case(one_again), snprintf(d, sizeof d, "%d of %d cases the same bits the second time%s", i, g_ncase, g_bad);
    ok("played, stopped and played again, it is the same", !g_bad[0], d);
    real(), t_device(), t_words(), t_idle(), t_file(), t_name(), t_layout(), t_views(), t_heights(), t_hand(), t_onhit(), t_heard(), t_lanes(), t_begins(), t_deal(), t_hits(), t_rises(), t_length(), t_change(), t_why(), t_found(), t_codes(), t_tempo(), t_dealt(), t_kept_rules(), t_scene(), t_grabbed(), t_other(), t_over(), t_two(), t_edges(), t_round(), t_hang();
    printf("%s\n", failed ? "FAILED" : "all of BAD RECEPTION is well");
    return failed != 0;
}
