/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the MIDI effect zone (docs/DEVICES-PLAN.md 1.1, 2; docs/M0-AUDIT.md 140): a track's notes pass its MIDI
 * effects in order before its instrument, and what leaves the last is what goes on. No MIDI port: a track's notes
 * out as MIDI are what leaves its zone, so they are what is checked, taken from the engine's queue as a host takes
 * them. A MONITOR shows what reaches its place, which is how a check sees what another track's zone was given. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "scenes.h"
#include "glide.h"
#include "griii_maps.h"

static int failed;
static char d[900];
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static char g_why[80];
static int C(int op, int t, int c, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, dd, v };
    fd_reply r;
    const int done = fd_cmd_apply(&k, 0, 0, &r);
    snprintf(g_why, sizeof g_why, "%s", r.err);
    return done ? r.result : -1000;
}
static int CB(int op, int t, int a, int b, const char *text)
{
    fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, -1, -1, -1, a, b, 0, 0 };
    fd_reply r;
    const int done = fd_cmd_apply(&k, (const uint8_t *)text, (int)strlen(text), &r);
    snprintf(g_why, sizeof g_why, "%s", r.err);
    return done ? r.result : -1000;
}
#define ADD(tr, kind) C(FC_MIDI_FX, tr, -1, 1, -1, kind, 0)
#define SETV(tr, place, id, v) C(FC_PARAM_SET, tr, -1, id, -1, (int)P.t[tr].id_mfx[place], v)
#define PAD(tr, p, v) C(FC_PAD, tr, -1, p, v, 0, 0)

typedef struct { int st, d1, d2; int64_t k; } mev;       /* k: the clock, by the end of the stretch it came in */
static mev EV[2000];
static int nev;
static int tally[16][128];              /* every note out, as begun less ended, past EV's room too */
static long unbegun;                    /* ends of notes that never began */
static int take_max = 1 << 30;          /* what one block's take empties at most (the Move's host: 32) */
static void take(void)
{
    fd_mev e[64];
    int n, i, room = take_max;
    while (room > 0 && (n = q_midi_out_take(e, room < 64 ? room : 64)) > 0)
        for (room -= n, i = 0; i < n; i++) {
            int *c = &tally[e[i].st & 15][e[i].d1 & 127];
            if ((e[i].st & 0xF0) == 0x90 && e[i].d2)
                ++*c;
            else if (((e[i].st & 0xF0) == 0x80 || (e[i].st & 0xF0) == 0x90) && --*c < 0)
                unbegun++, *c = 0;
            else if ((e[i].st & 0xF0) == 0xB0 && e[i].d1 == 123)
                memset(tally[e[i].st & 15], 0, sizeof tally[0]);
            if (nev < 2000)
                EV[nev].st = e[i].st, EV[nev].d1 = e[i].d1, EV[nev].d2 = e[i].d2, EV[nev].k = Q.tick, nev++;
        }
}
static void run(double seconds)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    for (i = 0; i < blocks; i++)
        take(), w_render(128), take();
}
/* what went out since: "+60 -60" for a note of 60 begun and ended */
static const char *seen(int from)
{
    static char s[600];
    int i, at = 0;
    s[0] = 0;
    for (i = from; i < nev && at < 560; i++)
        if ((EV[i].st & 0xF0) == 0x90 || (EV[i].st & 0xF0) == 0x80)
            at += snprintf(s + at, sizeof s - (size_t)at, "%s%c%d", at ? " " : "", (EV[i].st & 0xF0) == 0x90 && EV[i].d2 ? '+' : '-', EV[i].d1);
    return s;
}
static void fresh(void)
{
    int t;
    w_init();
    w_new();
    w_bpm(120);
    for (t = 0; t < 4; t++)
        C(FC_TRACK_TYPE, t, -1, TY_SYNTH, 0, 0, 0);
    C(FC_ROUTE, -1, -1, FD_PORT(0, PT_EV_OUT), PT_MIDI_OUT, 1, 1.0f);       /* track 1's notes out on channel 1: what leaves its zone */
    run(0.05);
    nev = 0, unbegun = 0, memset(tally, 0, sizeof tally);
}
/* what went out on one channel since */
static const char *seen_ch(int from, int ch)
{
    static char s[600];
    int i, at = 0;
    s[0] = 0;
    for (i = from; i < nev && at < 560; i++)
        if (((EV[i].st & 0xF0) == 0x90 || (EV[i].st & 0xF0) == 0x80) && (EV[i].st & 15) == ch - 1)
            at += snprintf(s + at, sizeof s - (size_t)at, "%s%c%d", at ? " " : "", (EV[i].st & 0xF0) == 0x90 && EV[i].d2 ? '+' : '-', EV[i].d1);
    return s;
}
/* the beginnings alone, in order: "60 64 67" */
static const char *ons(int from)
{
    static char s[600];
    int i, at = 0;
    s[0] = 0;
    for (i = from; i < nev && at < 560; i++)
        if ((EV[i].st & 0xF0) == 0x90 && EV[i].d2)
            at += snprintf(s + at, sizeof s - (size_t)at, "%s%d", at ? " " : "", EV[i].d1);
    return s;
}
static int count_ons(int from, int p)
{
    int i, n = 0;
    for (i = from; i < nev; i++)
        n += (EV[i].st & 0xF0) == 0x90 && EV[i].d2 && (p < 0 || EV[i].d1 == p);
    return n;
}
static int sounding(int from)                           /* how many notes begun since are not ended */
{
    int i, n = 0;
    for (i = from; i < nev; i++)
        n += (EV[i].st & 0xF0) == 0x90 && EV[i].d2 ? 1 : ((EV[i].st & 0xF0) == 0x80 || (EV[i].st & 0xF0) == 0x90) ? -1 : 0;
    return n;
}
static int BLOB(int t, int place, int i, int v)
{
    const fd_cmd k = { FC_DEV_BLOB, 0, 0, (int16_t)t, -1, (int16_t)(DV_MFX1 + place), -1, i, v, 0, 0 };
    fd_reply r;
    return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000;
}
/* a key pressed and let go, a little apart */
static const char *key(int t, int p)
{
    const int at = nev;
    PAD(t, p, 100), run(0.02), PAD(t, p, 0), run(0.02);
    return seen(at);
}

/* ------------------------------------------------------------------ a clip's key goes up where its item, clip or launch is over (docs/M0-AUDIT.md 815) */
#define S16(k) (int)((k) / FD_STEP)
static int64_t g_play0;
static void NOTE(int c, int step, int pitch, int steps, int micro) { m_note_add(&P.t[0].clip[c], step, pitch, 100, steps * FD_SUB, micro); }
static void CLIP(int t, int c, int len)
{
    m_clip_init(&P.t[t].clip[c]);
    P.t[t].clip[c].used = 1, P.t[t].clip[c].len = (uint16_t)len, P.t[t].clip[c].pages = (uint16_t)((len + 15) / 16);
}
#define LAY(t, at, n, c, off) C(FC_ARR_LAY, t, -1, at, n, c, (float)(off))
#define ARP16(t) (ADD(t, MZ_ARP), SETV(t, 0, 2, 9), SETV(t, 0, 3, 1), SETV(t, 0, 5, 0.2f))      /* sixteenths, one octave, short */
static void play(int arr)
{
    C(FC_ARR_MODE, -1, -1, arr, 0, 0, 0), C(FC_ARR_SEEK, -1, -1, 0, 0, 1, 0);
    nev = 0, unbegun = 0;
    C(FC_PLAY, -1, -1, 1, 0, 0, 0), g_play0 = Q.tick;
}
static void to16(double s) { while ((double)(Q.tick - g_play0) < s * FD_STEP) take(), w_render(32), take(); }
/* what was struck at each sixteenth from Play on, up to the n-th: '.' nothing, a letter for the pitch (a 60, b 72, c 64, d 50, e 67, ? any other), a figure where more came at once */
static const char *line_of(int n)
{
    static char s[4][200];
    static int turn;
    char *o = s[turn++ & 3];
    int i;
    memset(o, '.', (size_t)n), o[n] = 0;
    for (i = 0; i < nev; i++) {
        const int k = S16(EV[i].k - g_play0), p = EV[i].d1;
        if ((EV[i].st & 0xF0) != 0x90 || !EV[i].d2 || (EV[i].st & 15) || k < 0 || k >= n)
            continue;
        o[k] = o[k] >= '2' && o[k] <= '8' ? (char)(o[k] + 1) : o[k] != '.' ? '2' : p == 60 ? 'a' : p == 72 ? 'b' : p == 64 ? 'c' : p == 50 ? 'd' : p == 67 ? 'e' : '?';
    }
    return o;
}
static int left_on(void) { int i, p, n = 0; for (i = 0; i < 16; i++) for (p = 0; p < 128; p++) n += tally[i][p]; return n; }
/* the same, in a process of its own: the dice are the same in each */
static int apart(void (*scene)(const int *), const int *a, mev *out, int cap)
{
    int fd[2], n = 0, st = 0;
    ssize_t g;
    pid_t kid;
    fflush(stdout);
    if (pipe(fd) || (kid = fork()) < 0)
        return -1;
    if (!kid) {
        const char *b = (const char *)EV;
        size_t left;
        int i;
        close(fd[0]), scene(a);
        for (i = 0; i < nev; i++)
            EV[i].k -= g_play0;                         /* (from Play on) */
        for (left = (size_t)nev * sizeof EV[0]; left && (g = write(fd[1], b, left)) > 0; left -= (size_t)g)
            b += g;
        _exit(left_on() ? 1 : 0);
    }
    close(fd[1]);
    while (n < cap * (int)sizeof *out && (g = read(fd[0], (char *)out + n, (size_t)(cap * (int)sizeof *out - n))) > 0)
        n += (int)g;
    close(fd[0]), waitpid(kid, &st, 0);
    return WIFEXITED(st) ? (WEXITSTATUS(st) ? -2 : n / (int)sizeof *out) : -1;
}
static int by_what(const void *a, const void *b)
{
    const mev *x = a, *y = b;
    return x->k != y->k ? (x->k < y->k ? -1 : 1) : x->st != y->st ? x->st - y->st : x->d1 != y->d1 ? x->d1 - y->d1 : x->d2 - y->d2;
}
/* every MIDI effect, and some in a row: which, up to three, and up to four values and one of its numbers */
typedef struct { const char *name; int kind[3]; struct { int place, id; float v; } v[5]; int nv, blob, bv, latch, one; } fxset;       /* latch: 1 it plays on when no key is down, 2 a key held may be silent (a miss, once through); one: with a single key (which of several it keeps hangs on the order they go up in) */
static const fxset FXS[] = {
    { "none, out as MIDI", { 0 }, { { 0, 0, 0 } }, 0, -1, 0, 0, 0 },
    { "MONITOR", { MZ_MONITOR }, { { 0, 0, 0 } }, 0, -1, 0, 0, 0 },
    { "TRANSPOSE", { MZ_TRANSPOSE }, { { 0, 0, 7 } }, 1, -1, 0, 0, 0 },
    { "SCALE", { MZ_SCALE }, { { 0, 0, 1 }, { 0, 2, 9 } }, 2, -1, 0, 0, 0 },
    { "CHANCE", { MZ_CHANCE }, { { 0, 0, 0.5f } }, 1, -1, 0, 2, 0 },
    { "MONO", { MZ_MONO }, { { 0, 0, 1 } }, 1, -1, 0, 0, 0 },
    { "HARMONIZE", { MZ_HARMONIZE }, { { 0, 0, 1 } }, 1, -1, 0, 0, 0 },
    { "ARP ON", { MZ_ARP }, { { 0, 2, 9 } }, 1, -1, 0, 0, 0 },
    { "ARP 1-SHOT", { MZ_ARP }, { { 0, 0, 1 }, { 0, 2, 9 }, { 0, 3, 4 } }, 3, -1, 0, 2, 0 },
    { "ARP ONCE", { MZ_ARP }, { { 0, 0, 2 }, { 0, 2, 9 }, { 0, 3, 4 } }, 3, -1, 0, 2, 0 },
    { "ARP HOLD", { MZ_ARP }, { { 0, 0, 3 }, { 0, 2, 9 } }, 2, -1, 0, 1, 0 },
    { "ARP RANDOM", { MZ_ARP }, { { 0, 1, 13 }, { 0, 2, 9 } }, 2, -1, 0, 0, 0 },
    { "REPEAT ON", { MZ_REPEAT }, { { 0, 0, 0 } }, 1, -1, 0, 0, 0 },
    { "REPEAT 1-SHOT", { MZ_REPEAT }, { { 0, 0, 1 }, { 0, 3, 16 } }, 2, -1, 0, 0, 0 },
    { "REPEAT ONCE", { MZ_REPEAT }, { { 0, 0, 2 }, { 0, 3, 16 } }, 2, -1, 0, 0, 0 },
    { "REPEAT HOLD", { MZ_REPEAT }, { { 0, 0, 3 } }, 1, -1, 0, 1, 0 },
    { "CHORD", { MZ_CHORD }, { { 0, 0, 0 } }, 1, -1, 0, 0, 0 },
    { "RANDOM NOTE", { MZ_RANDOM }, { { 0, 0, 5 }, { 0, 1, 5 } }, 2, -1, 0, 0, 0 },
    { "RANDOM NOTE, late and long", { MZ_RANDOM }, { { 0, 0, 5 }, { 0, 1, 5 }, { 0, 6, 0.13f }, { 0, 7, 2 }, { 0, 8, 4 } }, 5, -1, 0, 0, 0 },
    { "SELECT over TRANSPOSE and HARMONIZE", { MZ_SELECT, MZ_TRANSPOSE, MZ_HARMONIZE }, { { 0, 0, 1 }, { 0, 1, 2 }, { 1, 0, 7 } }, 3, -1, 0, 0, 0 },
    { "CHORALROOT", { MZ_CROOT }, { { 0, 9, 0 } }, 1, -1, 0, 0, 0 },
    { "CHORALROOT, STRUM", { MZ_CROOT }, { { 0, 9, 1 } }, 1, -1, 0, 0, 0 },
    { "CHORALROOT, ARP", { MZ_CROOT }, { { 0, 9, 3 } }, 1, -1, 0, 0, 0 },
    { "CHORALROOT, ARP, its HOLD on", { MZ_CROOT }, { { 0, 9, 3 } }, 1, 6, 1, 1, 1 },
    { "CHORALROOT, PATTERN", { MZ_CROOT }, { { 0, 9, 4 } }, 1, -1, 0, 0, 0 },
    { "CHORALROOT, HARP", { MZ_CROOT }, { { 0, 9, 5 } }, 1, -1, 0, 2, 0 },
    { "RAKE", { MZ_RAKE }, { { 0, 5, 0 }, { 0, 7, 0.6f }, { 0, 8, 1 } }, 3, -1, 0, 0, 0 },
    { "RAKE, latched", { MZ_RAKE }, { { 0, 5, 1 }, { 0, 7, 0.6f }, { 0, 8, 1 } }, 3, -1, 0, 1, 0 },
    { "GRIII", { MZ_GRIII }, { { 0, 0, 0 } }, 0, -1, 0, 1, 0 },
    { "HARMONOSCOPE", { MZ_HSCOPE }, { { 0, 0, 0 } }, 0, -1, 0, 0, 0 },
    { "CHORD into ARP", { MZ_CHORD, MZ_ARP }, { { 1, 2, 9 } }, 1, -1, 0, 0, 0 },
    { "ARP into HARMONIZE", { MZ_ARP, MZ_HARMONIZE }, { { 0, 2, 9 } }, 1, -1, 0, 0, 0 },
    { "MONO into ARP", { MZ_MONO, MZ_ARP }, { { 0, 0, 1 }, { 1, 2, 9 } }, 2, -1, 0, 0, 0 },
    { "RANDOM NOTE, long, into ARP", { MZ_RANDOM, MZ_ARP }, { { 0, 6, 0.13f }, { 1, 2, 9 } }, 2, -1, 0, 0, 0 },
};
#define NFXS (int)(sizeof FXS / sizeof FXS[0])
static void put_fx(int t, const fxset *f)
{
    int i;
    for (i = 0; i < 3 && f->kind[i]; i++)
        ADD(t, f->kind[i]);
    for (i = 0; i < f->nv; i++)
        SETV(t, f->v[i].place, f->v[i].id, f->v[i].v);
    if (f->blob >= 0)
        BLOB(t, 0, f->blob, f->bv);
}
/* a chord, its keys down one after the other, let go together at the second bar's line. a[1] 0: by the item's end, 1: written so; 2: by a stop in the session. a[2]: a key the hand holds meanwhile. a[3]: on a kit */
static void chord_scene(const int *a)
{
    static const int AT[4] = { 0, 2, 4, 6 }, PI[4] = { 60, 67, 64, 55 }, PK[4] = { 36, 43, 40, 38 };
    const int own = a[1] == 1;
    int i;
    fresh();
    if (a[3])
        C(FC_TRACK_TYPE, 0, -1, TY_KIT, 0, 0, 0);
    put_fx(0, &FXS[a[0]]);
    CLIP(0, 0, 64);
    for (i = FXS[a[0]].one ? 3 : 0; i < 4; i++)
        NOTE(0, AT[i], a[3] ? PK[i] : PI[i], (own ? 16 : 60) - AT[i], 0);
    if (a[1] < 2)
        LAY(0, 0, own ? 64 : 16, 0, 0);
    else
        Q.tr[0].clip = 0;
    play(a[1] < 2);
    if (a[2])
        to16(1.5), PAD(0, a[2], 90);
    to16(14.5);
    if (a[1] == 2)
        C(FC_LAUNCH, 0, -1, 0, 0, 0, 0);
    if (a[2])
        to16(27.5), PAD(0, a[2], 0);
    to16(62);
    if (FXS[a[0]].latch == 1) {                              /* (a latch plays on: that is what it is for) */
        C(FC_PLAY, -1, -1, 0, 0, 0, 0), C(FC_MIDI_FX, 0, -1, 0, 0, 0, 0), run(0.1);
    }
}
static mev OA[2000], OB[2000];
/* .. in order, without the notes at the line that end as they begin: of keys written to end together a MONO strikes one or two that are just going up; an item's end strikes none */
static int tidy(mev *e, int n, int *brief)
{
    int i, j;
    if (n < 1)
        return n;
    for (i = 0; i < n; i++)
        for (j = i + 1; j < n && (e[i].st & 0xF0) == 0x90 && e[j].k == e[i].k; j++)
            if ((e[j].st & 0xF0) == 0x80 && e[i].k >= 15 * FD_STEP && e[i].k < 17 * FD_STEP && e[j].d1 == e[i].d1 && (e[j].st & 15) == (e[i].st & 15)) {
                memmove(e + j, e + j + 1, (size_t)(n - j - 1) * sizeof *e), memmove(e + i, e + i + 1, (size_t)(n - i - 2) * sizeof *e);
                n -= 2, i--, ++*brief;
                break;
            }
    qsort(e, (size_t)n, sizeof *e, by_what);
    return n;
}
static void same_as_own_end(const char *what, int way, int hand, int kit)
{
    char bad[700] = "";
    int f, i, nbad = 0, all = 0;
    for (f = 0; f < NFXS; f++) {
        const int a[4] = { f, way, hand, kit }, b[4] = { f, 1, hand, kit };
        int brief = 0, own = 0, same;
        const int na = tidy(OA, apart(chord_scene, a, OA, 2000), &brief), nb = tidy(OB, apart(chord_scene, b, OB, 2000), &own);
        same = na == nb && na > 0 && !brief;
        for (i = 0; i < na && same; i++)
            same = !by_what(&OA[i], &OB[i]);
        all += na > 0 ? na : 0;
        if (!same)
            snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "%s%s (%d and %d)", nbad++ ? ", " : ": ", FXS[f].name, na, nb);
    }
    snprintf(d, sizeof d, "%d sets of MIDI effects, %d events; %d not as at the note's own end%s", NFXS, all, nbad, bad);
    ok(what, !nbad && all > 1000, d);
}

enum { W_SILENT, W_OTHER, W_EMPTY, W_SAME, W_SPLIT, W_LOOP, W_SEEK, W_JUMP, W_STOPNOW, W_STOPBAR, W_OVERNOW, W_OVERBAR, W_AGAINNOW, W_FOLSTOP, W_FOLNEXT, W_PLAYSTOP, W_PLAYJUMP, W_STOP, W_STOPPLAY, W_TOP, W_BACK, W_SCENE,
    W_STOPALL, W_ITEMDEL, W_ITEMCUT, W_CLIPDEL, W_NOTEDEL, W_NOTEEND, W_MUTE, W_EARLY, W_EARLYOTHER, W_N };
static const struct { const char *name; const char *is; } WAY[W_N] = {
    { "an item cut in a held note, silence after", "aaaaaaaaaaaaaaaa................................" },
    { "another clip with another note straight after", "aaaaaaaaaaaaaaaabbbbbbbbbbbbbbbb................" },
    { "a clip with nothing in it straight after", "aaaaaaaaaaaaaaaa................................" },
    { "the same clip straight after", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa................" },
    { "an item split in a held note", "aaaaaaaaaaaaaaaa................................" },
    { "the arrangement's loop jumping back", "........cccccccc........cccccccc........cccccccc" },
    { "a click on the ruler", "aaaaaaaaaaa....................................." },
    { "a jump that waits", "aaaaaaaaaaaaaaaa................................" },
    { "a clip stopped at once", "aaaaaaaaaaa....................................." },
    { "a clip stopped on the bar", "aaaaaaaaaaaaaaaa................................" },
    { "another clip launched at once", "aaaaaaaaaaabbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb" },
    { "another clip launched on the bar", "aaaaaaaaaaaaaaaabbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb" },
    { "the same clip launched at once", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa" },
    { "FOLLOW, stop", "aaaaaaaaaaaaaaaa................................" },
    { "FOLLOW, the next clip", "aaaaaaaaaaaaaaaabbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb" },
    { "Play while a stop waits", "aaaaaaaaaaa....................................." },
    { "Play while a jump waits", "aaaaaaaaaaa....................................." },
    { "Stop", "aaaaaaaaaaa....................................." },
    { "Stop, and Play in another place", "aaaaaaaaaaa.........bbbbbbbbbbbbbbbb............" },
    { "From the top, between two sixteenths", "aaaaaaaaaa2aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa" },
    { "back to the arrangement, where nothing lies", "aaaaaaaaaaa....................................." },
    { "a scene with nothing for the track", "aaaaaaaaaaaaaaaa................................" },
    { "STOP ALL", "aaaaaaaaaaaaaaaa................................" },
    { "the item taken out while it plays", "aaaaaaaaaaa....................................." },
    { "the item made shorter while it plays", "aaaaaaaaaaaa...................................." },
    { "the clip deleted while it plays, its stop on the bar", "aaaaaaaaaaaaaaaa................................" },
    { "its note deleted while it sounds: to the note's own end, as a plain one", "aaaaaaaaaaaaaaaaaaaaaaaa........................" },
    { "the note's own end", "aaaaaaaaaaaaaaaaaaaaaaaa........................" },
    { "the track muted: nothing goes out, as before", "aaaaaaaaaaa....................................." },
    { "the same clip straight after, its first note early: the new key stays down", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa................" },
    { "an early note struck, and another clip launched before its line", "aaaaaaaaaaaaaaaabbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb" },
};
static void way_scene(const int *a)
{
    const int w = a[0], arr = w <= W_JUMP || w == W_PLAYJUMP || w == W_STOP || w == W_STOPPLAY || w == W_TOP || w == W_ITEMDEL || w == W_ITEMCUT || w == W_MUTE || w == W_EARLY;
    fresh();
    ARP16(0);
    CLIP(0, 0, 64), NOTE(0, 0, 60, w == W_NOTEDEL || w == W_NOTEEND ? 24 : 60, 0);
    CLIP(0, 1, 64), NOTE(1, 0, 72, 60, 0);
    CLIP(0, 2, 16), CLIP(0, 3, 64), NOTE(3, 8, 64, 50, 0);
    if (w == W_FOLSTOP || w == W_FOLNEXT)
        CLIP(0, 0, 16), NOTE(0, 0, 60, 60, 0), P.t[0].clip[0].fol = w == W_FOLSTOP ? CF_STOP : CF_NEXT, P.t[0].clip[0].after = 1;
    if (w == W_EARLY || w == W_EARLYOTHER)
        CLIP(0, 0, 16), NOTE(0, 0, 60, 16, -12);
    P.launch = LAT_BAR;
    if (arr)
        LAY(0, 0, w == W_SPLIT ? 32 : w == W_LOOP ? 48 : 16, w == W_LOOP ? 3 : 0, 0);
    switch (w) {
    case W_OTHER: case W_STOPPLAY: LAY(0, 16, 16, 1, 0); break;
    case W_EMPTY: LAY(0, 16, 16, 2, 0); break;
    case W_SAME: case W_EARLY: LAY(0, 16, 16, 0, 0); break;
    case W_SPLIT: C(FC_ARR_EDIT, 0, -1, 0, 3, 16, 0); break;
    case W_LOOP: C(FC_ARR_LOOP, -1, -1, 0, 16, 1, 0); break;
    case W_TOP: case W_ITEMDEL: case W_SEEK: case W_STOP: case W_PLAYJUMP: C(FC_ARR_EDIT, 0, -1, 0, 1, 64, 0); break;
    }
    if (!arr)
        Q.tr[0].clip = 0;
    play(arr);
    to16(10.5);
    switch (w) {
    case W_SEEK: C(FC_ARR_SEEK, -1, -1, 200, 0, 1, 0); break;
    case W_JUMP: C(FC_ARR_SEEK, -1, -1, 200, 1, 1, 0); break;
    case W_STOPNOW: C(FC_LAUNCH, 0, -1, 1, 0, 0, 0); break;
    case W_STOPBAR: C(FC_LAUNCH, 0, -1, 0, 0, 0, 0); break;
    case W_OVERNOW: C(FC_LAUNCH, 0, 1, 1, 0, 0, 0); break;
    case W_OVERBAR: C(FC_LAUNCH, 0, 1, 0, 0, 0, 0); break;
    case W_AGAINNOW: C(FC_LAUNCH, 0, 0, 1, 0, 0, 0); break;
    case W_PLAYSTOP: C(FC_LAUNCH, 0, -1, 0, 0, 0, 0), C(FC_PLAY, -1, -1, 1, 0, 0, 0); break;
    case W_PLAYJUMP: C(FC_ARR_SEEK, -1, -1, 200, 1, 1, 0), C(FC_PLAY, -1, -1, 1, 0, 0, 0); break;
    case W_STOP: C(FC_PLAY, -1, -1, 0, 0, 0, 0); break;
    case W_STOPPLAY: C(FC_PLAY, -1, -1, 0, 0, 0, 0), C(FC_ARR_SEEK, -1, -1, 16, 0, 1, 0), to16(20), C(FC_PLAY, -1, -1, 1, 0, 0, 0); break;
    case W_TOP: C(FC_PLAY, -1, -1, 2, 0, 0, 0); break;
    case W_BACK: C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0); break;
    case W_SCENE: CLIP(1, 5, 16), m_note_add(&P.t[1].clip[5], 0, 60, 100, 24, 0), C(FC_SCENE, -1, -1, 5, 0, 0, 0); break;
    case W_STOPALL: C(FC_STOP_ALL, -1, -1, 0, 0, 0, 0); break;
    case W_ITEMDEL: C(FC_ARR_EDIT, 0, -1, 0, 5, 0, 0); break;
    case W_ITEMCUT: C(FC_ARR_EDIT, 0, -1, 0, 1, 12, 0); break;
    case W_CLIPDEL: C(FC_CLIP_OP, 0, 0, 0, 0, 0, 0); break;
    case W_NOTEDEL: C(FC_NOTE_DEL, 0, 0, 0, 60, 0, 0); break;
    case W_MUTE: C(FC_TRACK_MUTE, 0, -1, 1, 0, 0, 0); break;
    case W_EARLYOTHER: to16(15.75), C(FC_LAUNCH, 0, 1, 0, 0, 0, 0); break;
    }
    to16(48.5);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0), run(0.05);
}
static void item_ends(void)
{
    static const int KEYS[2] = { 72, 60 };
    int w, i, h;
    for (w = 0; w < W_N; w++) {                         /* an ARP over a held key, however the key's clip ends */
        const int a[1] = { w };
        const char *got;
        const int n = apart(way_scene, a, OA, 2000);
        g_play0 = 0;
        nev = n > 0 ? n : 0, memcpy(EV, OA, (size_t)nev * sizeof EV[0]);
        got = line_of(48);
        snprintf(d, sizeof d, "%s%s%s%s", got, strcmp(got, WAY[w].is) ? ", not " : "", strcmp(got, WAY[w].is) ? WAY[w].is : "", n < 0 ? "; a note left on" : "");
        {
            char nm[160];
            snprintf(nm, sizeof nm, "ARP: %s", WAY[w].name);
            ok(nm, n >= 0 && !strcmp(got, WAY[w].is), d);
        }
    }
    same_as_own_end("every MIDI effect: an item that ends lets its keys go as the notes' own ends do", 0, 0, 0);
    same_as_own_end("every MIDI effect: .. a stop in the session the same", 2, 0, 0);
    same_as_own_end("every MIDI effect: .. with another key held by hand all the while", 0, 72, 0);
    same_as_own_end("every MIDI effect: .. on a kit", 0, 0, 1);
    for (h = 0; h < 2; h++) {                           /* what the hand holds plays on after the item, until the hand lets go: another key, and the clip's own */
        char bad[500] = "";
        int nbad = 0;
        for (i = 0; i < NFXS; i++) {
            const int a[4] = { i, 0, KEYS[h], 0 }, n = apart(chord_scene, a, OA, 2000);
            int j, held = 0, on = 0, before = 0, late = 0;
            for (j = 0; j < n; j++) {
                const double at = (double)OA[j].k / FD_STEP;
                const int up = (OA[j].st & 0xF0) == 0x90 && OA[j].d2;
                on += up ? 1 : (OA[j].st & 0xF0) == 0x80 ? -1 : 0;
                if (at <= 25)
                    before = on;                        /* (what sounds two bars before the hand lets go) */
                held += up && at > 18 && at <= 27.4;
                late += up && at > 60;
            }
            if (n < 0 || (!(held || before) && FXS[i].latch != 2) || (late && FXS[i].latch != 1))
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "%s%s (%d struck, %d on; %d late%s)", nbad++ ? ", " : ": ", FXS[i].name, held, before, late, n < 0 ? "; left on" : "");
        }
        snprintf(d, sizeof d, "%d sets of MIDI effects, %d wrong%s", NFXS, nbad, bad);
        ok(h ? "the clip's own key held by hand as well: it plays on past the item, until the hand lets go" : "a key held by hand plays on past the item, until the hand lets go", !nbad, d);
    }
    fresh();                                            /* the hand's key, and the clip's: heard one by one */
    {
        ARP16(0), CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 16, 0, 0);
        play(1), to16(4.5), PAD(0, 60, 100), to16(24.5), PAD(0, 60, 0), to16(40);
        ok("ARP: the hand on the clip's own key past the item's end, and off", !strcmp(line_of(40), "aaaaaaaaaaaaaaaaaaaaaaaaa...............") && !left_on(), line_of(40));
    }
    fresh();
    {
        ARP16(0), CLIP(0, 0, 16), NOTE(0, 0, 60, 2, 0), LAY(0, 0, 32, 0, 0);
        play(1), to16(0.5), PAD(0, 60, 100), to16(24.5), PAD(0, 60, 0), to16(40);
        ok("ARP: .. and past the clip's own notes' ends", !strcmp(line_of(40), "aaaaaaaaaaaaaaaaaaaaaaaaa...............") && !left_on(), line_of(40));
    }
    fresh();                                            /* another track's notes */
    {
        C(FC_ROUTE, -1, -1, FD_PORT(1, PT_EV_OUT), FD_PORT(0, PT_EV_IN), 2, 0);
        ARP16(0), CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 16, 0, 0);
        CLIP(1, 0, 64), m_note_add(&P.t[1].clip[0], 14, 50, 100, 60 * FD_SUB, 0), LAY(1, 0, 32, 0, 0);
        play(1), to16(48);
        snprintf(d, sizeof d, "%s", line_of(48));
        ok("ARP: another track's key stays down past this track's item, and goes up with its own item", !strncmp(d, "aaaaaaaaaaaaaa", 14) && !strcmp(d + 16, "dddddddddddddddd................") && !left_on(), d);
    }
    fresh();                                            /* the same key from a clip and from another track */
    {
        C(FC_ROUTE, -1, -1, FD_PORT(1, PT_EV_OUT), FD_PORT(0, PT_EV_IN), 2, 0);
        ARP16(0), CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 16, 0, 0);
        CLIP(1, 0, 64), m_note_add(&P.t[1].clip[0], 2, 60, 100, 60 * FD_SUB, 0), LAY(1, 0, 32, 0, 0);
        play(1), to16(48);
        ok("ARP: .. the same key from both", !strcmp(line_of(48), "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa................") && !left_on(), line_of(48));
    }
    fresh();                                            /* no MIDI effect: out as MIDI a note ends where its item does */
    {
        int64_t off = -1;
        CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 16, 0, 0);
        play(1), to16(48);
        for (i = 0; i < nev; i++)
            if ((EV[i].st & 0xF0) == 0x80 && EV[i].d1 == 60 && off < FD_STEP)       /* (Play itself ends what sounds) */
                off = EV[i].k - g_play0;
        snprintf(d, sizeof d, "ends at %.2f sixteenths", (double)off / FD_STEP);
        ok("a plain track's note out as MIDI ends with its item", off >= 16 * FD_STEP && off < 16 * FD_STEP + FD_STEP / 8 && !left_on(), d);
    }
    fresh();                                            /* RAKE keeps what the hand holds over Stop, not what a clip held */
    {
        int a, b;
        ADD(0, MZ_RAKE), SETV(0, 0, 7, 0.6f), SETV(0, 0, 8, 1), SETV(0, 0, 5, 0);
        CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 64, 0, 0);
        play(1), to16(8), C(FC_PLAY, -1, -1, 0, 0, 0, 0), run(0.3), a = nev, run(2.0);
        b = count_ons(a, -1);
        snprintf(d, sizeof d, "%d struck in the two seconds after Stop", b);
        ok("RAKE: a clip's key goes up at Stop", !b && a > 2, d);
        PAD(0, 60, 100), play(1), to16(8), C(FC_PLAY, -1, -1, 0, 0, 0, 0), run(0.3), a = nev, run(2.0);
        b = count_ons(a, -1), PAD(0, 60, 0), run(0.3), a = nev, run(2.0);
        snprintf(d, sizeof d, "%d struck after Stop, %d after the hand let go", b, count_ons(a, -1));
        ok("RAKE: .. and the hand's stays down until it lets go", b > 2 && !count_ons(a, -1), d);
    }
    fresh();                                            /* the MIDI effect switched off, and taken out, under a clip's key and a hand's */
    {
        int ons_[2];
        for (i = 0; i < 2; i++) {
            fresh(), ARP16(0), CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 16, 0, 0);
            play(1), to16(2.5), PAD(0, 72, 100), to16(6.5), C(FC_MIDI_FX, 0, -1, i ? 0 : 3, 0, 0, 0), run(0.02);
            ons_[i] = left_on(), h = nev, to16(20), PAD(0, 72, 0), to16(40);
            ons_[i] = ons_[i] * 100 + left_on() * 10 + count_ons(h, -1);
        }
        snprintf(d, sizeof d, "%03d switched off, %03d taken out (left on, left on at the end, struck after)", ons_[0], ons_[1]);
        ok("ARP switched off or taken out while keys are held: nothing hangs, nothing is struck after", !ons_[0] && !ons_[1], d);
    }
}

/* .. and who holds a key, from the second reading: what an effect keeps of the keys it was given, wherever their ends come from or fail to come (815) */
static int struck16(double a, double b)                 /* how many strikes from sixteenth a to b */
{
    int i, n = 0;
    for (i = 0; i < nev; i++) {
        const double s = (double)(EV[i].k - g_play0) / FD_STEP;
        n += s >= a && s < b && (EV[i].st & 0xF0) == 0x90 && EV[i].d2;
    }
    return n;
}
static int on_at(double at)                             /* .. how many notes sound there */
{
    int i, n = 0;
    for (i = 0; i < nev && (double)(EV[i].k - g_play0) / FD_STEP <= at; i++)
        n += (EV[i].st & 0xF0) == 0x90 && EV[i].d2 ? 1 : (EV[i].st & 0xF0) == 0x80 ? -1 : 0;
    return n;
}
static void rake_on(int place, int latch) { SETV(0, place, 7, 0.6f), SETV(0, place, 8, 1), SETV(0, place, 5, (float)latch); }      /* its LFO swings it */
static void midi_key(int t, int p, int v) { C(FC_MIDI_IN, t, -1, v ? 0x9F : 0x8F, p, v, 0); }
static void midi_from(const char *src, int t, int p, int v)      /* .. a device's, on its channel 1 */
{
    const fd_cmd k = { FC_MIDI_IN, 0, 0, (int16_t)t, -1, -1, -1, v ? 0x90 : 0x80, p, v, 0 };
    fd_reply r;
    fd_cmd_apply(&k, (const uint8_t *)src, (int)strlen(src), &r);
}
static void who_holds(void)
{
    static const char *const WHEN[7] = { "Stop", "From the top", "Stop and Play", "the first switched off and on", "RAKE switched off and on", "the first taken out", "another effect put first" };
    int w, x, i, n;
    for (w = 0; w < 7; w++) {                           /* RAKE keeps its keys over a Stop: only those whose ends still reach it */
        char bad[500] = "";
        int nbad = 0, all = 0, ran = 0;
        for (x = 0; x < MZ_N; x++) {
            const int s = x != 0;
            if (x == MZ_GRIII || (!x && (w == 3 || w == 5)))
                continue;
            fresh();
            if (x)
                ADD(0, x);
            ADD(0, MZ_RAKE), rake_on(s, 0);
            if (x == MZ_RAKE)
                rake_on(0, 0);
            CLIP(0, 0, 64), NOTE(0, 0, 60, 12, 0), LAY(0, 0, 16, 0, 0);
            play(1), to16(8), ran += count_ons(0, -1) > 0;
            switch (w) {
            case 0: C(FC_PLAY, -1, -1, 0, 0, 0, 0); break;
            case 1: C(FC_PLAY, -1, -1, 2, 0, 0, 0); break;
            case 2: C(FC_PLAY, -1, -1, 0, 0, 0, 0), C(FC_PLAY, -1, -1, 1, 0, 0, 0); break;
            case 3: C(FC_MIDI_FX, 0, -1, 3, 0, 0, 0), to16(9), C(FC_MIDI_FX, 0, -1, 3, 0, 1, 0); break;
            case 4: C(FC_MIDI_FX, 0, -1, 3, s, 0, 0), to16(13), C(FC_MIDI_FX, 0, -1, 3, s, 1, 0); break;
            case 5: C(FC_MIDI_FX, 0, -1, 0, 0, 0, 0); break;
            case 6: ADD(0, MZ_MONITOR), C(FC_MIDI_FX, 0, -1, 2, s + 1, 0, 0); break;
            }
            to16(56), i = nev, to16(96), n = count_ons(i, -1), all++;
            if (n || left_on())
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "%s%s (%d struck%s)", nbad++ ? ", " : ": ", x ? FD_MFX_NAME[x] : "alone", n, left_on() ? "; left on" : "");
        }
        snprintf(d, sizeof d, "%d effects before it, %d with a drone%s", all, nbad, bad);
        {
            char nm[160];
            snprintf(nm, sizeof nm, "RAKE behind any other effect, under a clip's key: nothing drones after %s", WHEN[w]);
            ok(nm, !nbad && ran > 10, d);
        }
    }
    fresh();                                            /* RAKE first and another put behind it: the clip's note ends there, and RAKE hears it */
    ADD(0, MZ_RAKE), rake_on(0, 0), CLIP(0, 0, 64), NOTE(0, 0, 60, 12, 0), LAY(0, 0, 64, 0, 0);
    play(1), to16(8), ADD(0, MZ_TRANSPOSE), to16(20), C(FC_PLAY, -1, -1, 0, 0, 0, 0), run(0.3), i = nev, run(2.0), n = count_ons(i, -1);
    snprintf(d, sizeof d, "%d struck after Stop", n);
    ok("RAKE: another effect put behind it under a clip's key", !n, d);
    fresh();                                            /* .. a hand's key let go while it is off */
    ADD(0, MZ_RAKE), rake_on(0, 0), PAD(0, 60, 100), run(0.5), n = count_ons(0, -1), C(FC_MIDI_FX, 0, -1, 3, 0, 0, 0), run(0.3), PAD(0, 60, 0), run(0.3);
    C(FC_MIDI_FX, 0, -1, 3, 0, 1, 0), run(0.3), i = nev, run(2.0), i = count_ons(i, -1);
    snprintf(d, sizeof d, "%d struck while the key was down, %d after", n, i);
    ok("RAKE: a hand's key let go while it was off", n && !i, d);
    for (w = 0; w < 3; w++) {                           /* latched, it plays the ring on, until the next item's key begins another */
        int own, old;
        fresh();
        if (w)
            ADD(0, MZ_MONITOR);
        ADD(0, MZ_RAKE), rake_on(w > 0, 1);
        CLIP(0, 0, 16), NOTE(0, 0, 60, 12, 0), CLIP(0, 1, 16), NOTE(1, 0, 67, 12, 0), LAY(0, 0, 16, 0, 0), LAY(0, 16, 64, 1, 0);
        play(1), to16(8);
        if (w == 2)
            C(FC_PLAY, -1, -1, 0, 0, 0, 0), C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        else
            C(FC_PLAY, -1, -1, 2, 0, 0, 0);
        for (to16(32), i = nev, to16(72), own = old = 0; i < nev; i++)
            if ((EV[i].st & 0xF0) == 0x90 && EV[i].d2)
                own += EV[i].d1 % 12 == 7, old += EV[i].d1 % 12 == 0;
        snprintf(d, sizeof d, "%d strikes of the second item's key, %d of the first's", own, old);
        ok(w == 0 ? "RAKE latched, From the top: the second item has its own ring" : w == 1 ? ".. behind another effect" : ".. Stop and Play", own > 5 && !old, d);
    }
    {                                                   /* the hand taps the clip's own key, then holds it past the item: the clip's end takes nothing of the hand's */
        char bad[600] = "";
        int nbad = 0;
        for (i = 0; i < NFXS; i++) {
            int held, late, at15, at20;
            fresh(), put_fx(0, &FXS[i]);
            CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 16, 0, 0);
            play(1), to16(4.5), PAD(0, 60, 100), to16(6.5), PAD(0, 60, 0), to16(8.5), PAD(0, 60, 100), to16(28), PAD(0, 60, 0), to16(70);
            held = struck16(17, 27.9), at15 = on_at(15), at20 = on_at(20), late = struck16(60, 70);
            if (FXS[i].latch != 2 && (!(held || at20) || (at15 && !at20 && !held) || (!FXS[i].latch && (late || left_on()))))
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "%s%s (%d struck, %d on at 20; %d late)", nbad++ ? ", " : ": ", FXS[i].name, held, at20, late);
        }
        snprintf(d, sizeof d, "%d sets of MIDI effects, %d wrong%s", NFXS, nbad, bad);
        ok("every MIDI effect: the hand taps the clip's own key, holds it, and plays on past the item", !nbad, d);
    }
    {                                                   /* two others hold the clip's own key: one lets go, the other's stays: the pads and MIDI in, then two other tracks */
        char got[2][60];
        fresh();
        ARP16(0), CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 16, 0, 0);
        play(1), to16(2.5), PAD(0, 60, 100), to16(4.5), midi_key(0, 60, 90), to16(20.5), PAD(0, 60, 0), to16(32.5), midi_key(0, 60, 0), to16(40);
        snprintf(got[0], sizeof got[0], "%s", line_of(40));
        fresh();
        C(FC_ROUTE, -1, -1, FD_PORT(1, PT_EV_OUT), FD_PORT(0, PT_EV_IN), 2, 0), C(FC_ROUTE, -1, -1, FD_PORT(2, PT_EV_OUT), FD_PORT(0, PT_EV_IN), 2, 0);
        ARP16(0), CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 8, 0, 0);
        for (i = 1; i < 3; i++)
            CLIP(i, 0, 64), m_note_add(&P.t[i].clip[0], 2 * i, 60, 100, 60 * FD_SUB, 0), LAY(i, 0, 16 * i, 0, 0);
        play(1), to16(40);
        snprintf(got[1], sizeof got[1], "%s", line_of(40));
        snprintf(d, sizeof d, "%s and %s", got[0], got[1]);
        ok("ARP: the pads and MIDI in on the clip's own key, let go one after the other", !strcmp(got[0], "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa......."), got[0]);
        ok("ARP: .. two other tracks on it", !strcmp(got[1], "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa........"), got[1]);
    }
    fresh();                                            /* a pad held over Stop, which every effect but RAKE forgets: the clip's same key ends with its item */
    ARP16(0), CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 16, 0, 0);
    PAD(0, 60, 100), play(1), to16(4), C(FC_PLAY, -1, -1, 0, 0, 0, 0), run(0.2), play(1), to16(40), PAD(0, 60, 0), to16(44);
    ok("ARP: a key held over Stop is forgotten: the clip's same key ends with its item", !strcmp(line_of(40), "aaaaaaaaaaaaaaaa........................") && !left_on(), line_of(40));
    fresh();                                            /* what goes up at Stop strikes nothing: MONO has another key to go back to */
    ADD(0, MZ_MONO), SETV(0, 0, 0, 1), CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), NOTE(0, 4, 64, 56, 0), LAY(0, 0, 64, 0, 0);
    play(1), to16(8), i = nev, C(FC_PLAY, -1, -1, 0, 0, 0, 0), run(0.2);
    snprintf(d, sizeof d, "at Stop: %s", seen(i));
    ok("MONO: a key that goes up at Stop strikes no other", !count_ons(i, -1) && !left_on(), d);
    fresh();                                            /* CHORALROOT: a key the hand holds too is not struck again as the clip's ends */
    ADD(0, MZ_CROOT), SETV(0, 0, 9, 0), CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 16, 0, 0);
    play(1), to16(4.5), PAD(0, 60, 100), to16(28), PAD(0, 60, 0), to16(32);
    snprintf(d, sizeof d, "%d struck from the item's end on, %d sounding at sixteenth 20, %d at 30", struck16(15.5, 32), on_at(20), on_at(30));
    ok("CHORALROOT: the hand on the clip's own key: its chord sounds on past the item, struck no more", !struck16(15.5, 32) && on_at(20) == 3 && !on_at(30), d);
    {                                                   /* RANDOM NOTE makes another note of each: the clip's own ends, whatever stands behind it */
        int wrong = 0, apart_ = 0;
        for (w = 0; w < 6; w++) {
            unsigned char p[128] = { 0 };
            fresh();
            ADD(0, MZ_RANDOM), SETV(0, 0, 0, 12), SETV(0, 0, 1, 12), ADD(0, MZ_ARP), SETV(0, 1, 2, 9), SETV(0, 1, 3, 1), SETV(0, 1, 5, 0.2f);
            CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 16, 0, 0);
            play(1), to16(4.5 + w), PAD(0, 60, 100), to16(28), PAD(0, 60, 0), to16(40);
            for (i = n = 0; i < nev; i++)
                if (S16(EV[i].k - g_play0) >= 12 && S16(EV[i].k - g_play0) < 16 && (EV[i].st & 0xF0) == 0x90 && EV[i].d2)
                    n += !p[EV[i].d1], p[EV[i].d1] = 1;
            apart_ += n == 2, memset(p, 0, sizeof p);
            for (i = n = 0; i < nev; i++)
                if (S16(EV[i].k - g_play0) >= 18 && S16(EV[i].k - g_play0) < 27 && (EV[i].st & 0xF0) == 0x90 && EV[i].d2)
                    n += !p[EV[i].d1], p[EV[i].d1] = 1;
            wrong += n != 1 || struck16(30, 40);
        }
        snprintf(d, sizeof d, "two notes apart in %d of 6 scenes; after the item other than the hand's one in %d", apart_, wrong);
        ok("RANDOM NOTE into ARP, the hand on the clip's own key: after the item the hand's note alone", apart_ > 2 && !wrong, d);
    }
    {                                                   /* MONITOR shows the key down while the hand holds it */
        uint8_t o[FD_ZMON];
        int a, b;
        fresh();
        ADD(0, MZ_MONITOR), CLIP(0, 0, 64), NOTE(0, 0, 60, 60, 0), LAY(0, 0, 16, 0, 0);
        play(1), to16(4.5), PAD(0, 60, 100), to16(20), z_monitor(0, 0, o), a = o[16 + 7] >> 4 & 1, PAD(0, 60, 0), z_monitor(0, 0, o), b = o[16 + 7] >> 4 & 1;
        snprintf(d, sizeof d, "lit past the item: %d; when the hand lets go: %d", a, b);
        ok("MONITOR: the clip's own key held by hand stays lit", a && !b, d);
    }
    fresh();                                            /* a track with nothing but its instrument: nobody else hears a key, and it is as it always was */
    C(FC_ROUTE, -1, -1, FD_PORT(0, PT_EV_OUT), PT_MIDI_OUT, 0, 1.0f);
    CLIP(0, 0, 64), NOTE(0, 0, 60, 24, 0), LAY(0, 0, 16, 0, 0), play(1), to16(20), i = z_key(0, 60), to16(26), n = z_key(0, 60);
    snprintf(d, sizeof d, "at sixteenth 20 %d, at 26 %d (-1 up)", i, n);
    ok("a plain track: its key goes by the note's written end, for its modulators and a glide's tail", i == 60 && n < 0, d);
    {                                                   /* a note that goes to the next one lands early on the step its clip begins again with: it sounds on over the line, struck once */
        int key, up;
        fresh();
        C(FC_ROUTE, -1, -1, FD_PORT(0, PT_EV_OUT), PT_MIDI_OUT, 0, 1.0f);
        ADD(0, MZ_MONITOR), CLIP(0, 0, 16), NOTE(0, 0, 64, 8, -12), NOTE(0, 12, 60, 2, 0);
        for (i = 0; i < P.t[0].clip[0].nn; i++)
            if (P.t[0].clip[0].n[i].step == 12)
                m_shape_set(&P.t[0].clip[0].n[i], NB_NEXT, 1);
        LAY(0, 0, 16, 0, 0), LAY(0, 16, 16, 0, 0), play(1), to16(22), key = z_key(0, 64), to16(25), up = z_key(0, 64);
        snprintf(d, sizeof d, "at sixteenth 22 the instrument holds it by key %d, at 25 by %d", key, up);
        ok("a note that glides into the next round's early first note sounds on over the item's line", key == 60 && up < 0, d);
    }
    /* MONO, the hand resting on a key the clip plays too (the last hand on 815) */
    fresh();                                            /* the clip's comes past by CHANCE while another key is over the hand's: the hand's sounds again, once, and ends as it is let go */
    ADD(0, MZ_MONO), SETV(0, 0, 0, 1), CLIP(0, 0, 16), NOTE(0, 8, 60, 2, 0), LAY(0, 0, 16, 0, 0);
    play(1), to16(2.5), PAD(0, 60, 100), to16(5.5), PAD(0, 64, 100), to16(7), SETV(0, 0, 0, 0), to16(11), SETV(0, 0, 0, 1), to16(12.5), PAD(0, 64, 0), to16(14), PAD(0, 60, 0), to16(20);
    ok("MONO: a clip's note that CHANCE let past on the hand's own key leaves nothing sounding", on_at(13.5) == 1 && !left_on() && !unbegun, seen(0));
    fresh();                                            /* a long note of the clip's comes back after a short one, though the hand is on the short one's key; and the hand's sounds when both are over */
    ADD(0, MZ_MONO), SETV(0, 0, 0, 1), CLIP(0, 0, 16), NOTE(0, 2, 64, 12, 0), NOTE(0, 4, 60, 1, 0), NOTE(0, 8, 60, 1, 0), LAY(0, 0, 16, 0, 0);
    play(1), to16(0.5), PAD(0, 60, 100), to16(15.5), PAD(0, 60, 0), to16(20);
    ok("MONO: the clip's long note comes back while the hand rests on the short one's key", !strcmp(seen(0), "+60 -60 +64 -64 +60 -60 +64 -64 +60 -60 +64 -64 +60 -60") && !left_on(), seen(0));
    fresh();                                            /* the clip's note over, the hand's key is as old as the hand's strike: the newest yet, or under what was struck after it */
    ADD(0, MZ_MONO), SETV(0, 0, 0, 1), CLIP(0, 0, 16), NOTE(0, 4, 60, 1, 0), LAY(0, 0, 16, 0, 0);
    play(1), to16(0.5), PAD(0, 64, 90), to16(1.5), PAD(0, 60, 90), to16(8), i = z_key(0, 60), to16(12), PAD(0, 60, 0), to16(14), PAD(0, 64, 0), to16(18);
    snprintf(d, sizeof d, "C at sixteenth 8: %d (-1 up); %s", i, seen(0));
    ok("MONO: the key the hand struck last sounds on after a short note of the clip's on it", i == 60 && !strcmp(seen(0), "+64 -64 +60 -60 +60 -60 +64 -64") && !left_on(), d);
    fresh();                                            /* another track's end on that key is not the clip's: the clip's note, and a third track's, sound on */
    for (i = 1; i < 3; i++)
        C(FC_TRACK_TYPE, i, -1, TY_SYNTH, 0, 0, 0), CLIP(i, 0, 16), m_note_add(&P.t[i].clip[0], 3, 60, 100, (i == 1 ? 3 : 12) * FD_SUB, 0), C(FC_ROUTE, -1, -1, FD_PORT(i, PT_EV_OUT), FD_PORT(0, PT_EV_IN), 2, 0), LAY(i, 0, 16, 0, 0);
    ADD(0, MZ_MONO), SETV(0, 0, 0, 1), CLIP(0, 0, 16), NOTE(0, 2, 64, 12, 0), NOTE(0, 4, 60, 8, 0), LAY(0, 0, 16, 0, 0);
    play(1), to16(7), i = z_key(0, 60), n = z_key(0, 64), to16(20);
    snprintf(d, sizeof d, "C at sixteenth 7: %d, E: %d (-1 up); %s", i, n, seen(0));
    ok("MONO: another track's note that ends on the clip's key does not end the clip's", i == 60 && n < 0 && !left_on(), d);
    fresh();                                            /* the hand's strike that CHANCE let past, on a note of the clip's by MONO: the key is the hand's from there */
    ADD(0, MZ_MONO), SETV(0, 0, 0, 1), CLIP(0, 0, 16), NOTE(0, 2, 64, 12, 0), NOTE(0, 4, 60, 4, 0), LAY(0, 0, 16, 0, 0);
    play(1), to16(5), SETV(0, 0, 0, 0), to16(6), PAD(0, 60, 90), SETV(0, 0, 0, 1), to16(15), PAD(0, 60, 0), to16(20);
    ok("MONO: a hand's key that CHANCE let past over the clip's note stays the hand's", !strcmp(seen(0), "+64 -64 +60 -60 +60 -60") && !left_on(), seen(0));
    fresh();                                            /* the hand's strike let past by CHANCE before the clip's note came: MONO never had it, so it is under the clip's long note, which comes back */
    ADD(0, MZ_MONO), SETV(0, 0, 0, 0), CLIP(0, 0, 16), NOTE(0, 2, 64, 12, 0), NOTE(0, 4, 60, 1, 0), LAY(0, 0, 16, 0, 0);
    play(1), to16(0.5), PAD(0, 60, 90), to16(1), SETV(0, 0, 0, 1), to16(8), i = z_key(0, 64), n = on_at(8), to16(15.5), PAD(0, 60, 0), to16(20);
    snprintf(d, sizeof d, "E at sixteenth 8: %d (-1 up), %d on; %s", i, n, seen(0));
    ok("MONO: the clip's long note comes back over a hand's key that CHANCE let past", i == 64 && n == 1 && !left_on(), d);
    fresh();                                            /* behind SCALE each note brings its own end: the clip's C sharp, made a C and let past by CHANCE, ends before the hand's C does */
    ADD(0, MZ_SCALE), SETV(0, 0, 0, 1), SETV(0, 0, 1, 0), SETV(0, 0, 2, 0), ADD(0, MZ_MONO), SETV(0, 1, 0, 1), CLIP(0, 0, 16), NOTE(0, 2, 64, 4, 0), NOTE(0, 4, 61, 10, 0), LAY(0, 0, 16, 0, 0);
    play(1), to16(0.5), PAD(0, 60, 90), to16(3), SETV(0, 1, 0, 0), to16(5), SETV(0, 1, 0, 1), to16(14.7), i = z_key(0, 60), to16(15.5), PAD(0, 60, 0), to16(20);
    snprintf(d, sizeof d, "C at sixteenth 14.7: %d (-1 up); %s", i, seen(0));
    ok("MONO behind SCALE: the hand's key sounds on when the clip's note on the same pitch ends", i == 60 && !left_on(), d);
    {                                                   /* a MIDI keyboard's key let go after another track is chosen goes up where it went down: the clip's own note there keeps its length */
        static const int KIND[6] = { MZ_MONITOR, MZ_TRANSPOSE, MZ_MONO, MZ_HARMONIZE, MZ_REPEAT, MZ_ARP };
        char bad[300] = "", alone[600];
        int nbad = 0;
        for (i = 0; i < 6; i++) {
            for (w = 0; w < 2; w++) {
                fresh(), ADD(0, KIND[i]), CLIP(0, 0, 16), NOTE(0, 8, 60, 2, 0), LAY(0, 0, 64, 0, 0), play(1), to16(2);
                if (w)
                    midi_from("KEYS", 0, 60, 90);
                to16(5);
                if (w)
                    midi_from("KEYS", 1, 60, 0);
                to16(7), n = nev, to16(48);
                if (!w)
                    snprintf(alone, sizeof alone, "%s", seen(n));
            }
            if (strcmp(alone, seen(n)) || left_on())
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "%s%s", nbad++ ? ", " : ": ", FD_MFX_NAME[KIND[i]]);
        }
        snprintf(d, sizeof d, "6 MIDI effects, %d wrong%s", nbad, bad);
        ok("a MIDI keyboard's key let go with another track chosen goes up where it went down", !nbad, d);
    }
    fresh();                                            /* .. and no other keyboard's: two of them, each on a track of its own, on the same key */
    for (i = 0; i < 2; i++)
        strcpy(P.t[i].mfrom, i ? "B" : "A"), P.t[i].mon = MON_IN;
    midi_from("A", 3, 60, 90), midi_from("B", 3, 60, 90), run(0.05), i = z_key(0, 60), n = z_key(1, 60);
    midi_from("A", 3, 60, 0), run(0.05);
    snprintf(d, sizeof d, "both down: %d and %d; the first let go: %d and %d (-1 up)", i, n, z_key(0, 60), z_key(1, 60));
    ok(".. and another keyboard's same key on another track stays down", i == 60 && n == 60 && z_key(0, 60) < 0 && z_key(1, 60) == 60, d);
}

int main(void)
{
    /* ---- an empty zone: as before */
    fresh();
    ok("with no MIDI effects a key goes out as it was played", !strcmp(key(0, 60), "+60 -60"), seen(0));

    /* ---- TRANSPOSE */
    fresh();
    {
        const int at = ADD(0, MZ_TRANSPOSE);
        SETV(0, 0, 0, 7), SETV(0, 0, 1, 1);
        snprintf(d, sizeof d, "place %d: %s", at, key(0, 60));
        ok("TRANSPOSE: semitones and an octave, the note's end with it", at == 0 && !strcmp(seen(0), "+79 -79"), d);
        SETV(0, 0, 1, 6);
        ok("TRANSPOSE: a note pushed past 127 is dropped, and its end with it", !strcmp(key(0, 60), ""), seen(0));
        SETV(0, 0, 1, 0), SETV(0, 0, 2, 0);
        ok("TRANSPOSE: CHANCE at nothing lets every note through as it came", !strcmp(key(0, 60), "+60 -60"), seen(0));
        C(FC_MIDI_FX, 0, -1, 3, 0, 0, 0);
        SETV(0, 0, 2, 1);
        ok("a MIDI effect switched off passes notes as they came", !strcmp(key(0, 60), "+60 -60") && (P.t[0].moff & 1), seen(0));
    }

    /* ---- held notes, and a change while one is held */
    fresh();
    {
        int at;
        ADD(0, MZ_TRANSPOSE), SETV(0, 0, 0, 5);
        at = nev;
        PAD(0, 60, 100), run(0.02);
        SETV(0, 0, 0, 2);                               /* turned while the key is down: its end still ends what it began */
        PAD(0, 60, 0), run(0.02);
        ok("a value turned while a key is held: the key's end ends the note it began", !strcmp(seen(at), "+65 -65"), seen(at));
        at = nev;
        PAD(0, 60, 100), run(0.02);
        C(FC_MIDI_FX, 0, -1, 0, 0, 0, 0);               /* taken out while held */
        run(0.02);
        PAD(0, 60, 0), run(0.02);
        snprintf(d, sizeof d, "%s; zone %d", seen(at), m_mfx_n(&P.t[0]));
        ok("a MIDI effect taken out while a key is held: what it put out ends then", !strncmp(seen(at), "+62 -62", 7) && m_mfx_n(&P.t[0]) == 0, d);
    }

    /* ---- HARMONIZE, and two notes that come to one pitch */
    fresh();
    {
        int at;
        ADD(0, MZ_HARMONIZE);                           /* first values: the note, a fifth and an octave up */
        ok("HARMONIZE: the note, a fifth and an octave above it, each ended with it", !strcmp(key(0, 60), "+60 +67 +72 -60 -67 -72") || !strcmp(seen(0), "+60 +67 +72 -60 -72 -67") || !strcmp(seen(0), "+60 +67 +72 -72 -67 -60"), seen(0));
        at = nev;
        PAD(0, 60, 100), run(0.02), PAD(0, 72, 100), run(0.02);
        snprintf(d, sizeof d, "%s / ", seen(at));
        at = nev;
        PAD(0, 60, 0), run(0.02);
        strcat(d, seen(at));
        ok("two keys that both make 72: 72 begins again, and the first let go leaves it sounding", strstr(d, "-72 +72 +79 +84 / ") && strstr(d, "-60") && strstr(d, "-67") && !strstr(strstr(d, "/"), "-72"), d);
        at = nev - 0;
        PAD(0, 72, 0), run(0.02);
        snprintf(d, sizeof d, "%s", seen(at));
        ok(".. and it ends with the second", strstr(d, "-72") && strstr(d, "-79") && strstr(d, "-84"), d);
        SETV(0, 0, 0, 0), SETV(0, 0, 3, -12);
        ok("HARMONIZE without ORIGINAL: only the intervals", !strcmp(key(0, 60), "+67 +72 +48 -67 -72 -48") || (strstr(seen(nev - 6), "+48") && !strstr(seen(nev - 6), "+60")), seen(nev - 6));
    }

    /* ---- SCALE */
    fresh();
    {
        ADD(0, MZ_SCALE);
        SETV(0, 0, 0, 1), SETV(0, 0, 1, 0), SETV(0, 0, 2, 0);        /* its own: C major */
        snprintf(d, sizeof d, "%s, ", key(0, 61)), strcat(d, key(0, 66)), strcat(d, ", "), strcat(d, key(0, 64));
        ok("SCALE, its own C major: C# goes down to C, F# to F, E stays", !strcmp(d, "+60 -60, +65 -65, +64 -64"), d);
        SETV(0, 0, 0, 0);                               /* FROM TRACK: the track's own scale, D minor */
        P.t[0].ssrc = SS_TRACK, P.t[0].sroot = 2, P.t[0].sscale = 1;
        ok("SCALE from the track: D minor takes C# down to C", !strcmp(key(0, 61), "+60 -60"), seen(nev - 2));
        P.t[0].ssrc = SS_NONE;
        ok("SCALE from a track with no scale: every note is in it", !strcmp(key(0, 61), "+61 -61"), seen(nev - 2));
        SETV(0, 0, 0, 1), SETV(0, 0, 2, 9);             /* its own: C major pentatonic (C D E G A) */
        snprintf(d, sizeof d, "%s, ", key(0, 71)), strcat(d, key(0, 65)), strcat(d, ", "), strcat(d, key(0, 66)), strcat(d, ", "), strcat(d, key(0, 70));
        ok("SCALE takes a note to the nearest in the scale, up or down: in C major pentatonic B goes up to C, F down to E, F# up to G, A# down to A",
           !strcmp(d, "+72 -72, +64 -64, +67 -67, +69 -69"), d);
        SETV(0, 0, 2, 0);                               /* C major: D# is as near D as E */
        ok("SCALE: a note as near one below as one above goes down (D# to D in C major)", !strcmp(key(0, 63), "+62 -62"), seen(nev - 2));
        SETV(0, 0, 2, 9), SETV(0, 0, 4, 1);
        ok("SCALE PULL DOWN: always down, as before (B to A in C major pentatonic)", !strcmp(key(0, 71), "+69 -69"), seen(nev - 2));
        {                                               /* an old project's SCALE, version 1 with no PULL: it keeps pulling down */
            char *txt, *at, *cp;
            const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply r;
            SETV(0, 0, 4, 0);
            {
                size_t tn = 0;
                txt = st_to_text(&P, &tn), cp = txt;
            }
            at = cp ? strstr(cp, "\"type\":114,\"ver\":2") : 0;
            if (at) {
                char *pp = strstr(at, ",\"4\":");
                at[strlen("\"type\":114,\"ver\":")] = '1';
                if (pp) {                               /* (no PULL in a version 1 SCALE) */
                    char *e = pp + 1;
                    while (*e && *e != ',' && *e != '}')
                        e++;
                    memmove(pp, e, strlen(e) + 1);
                }
                fd_cmd_apply(&kk, (const uint8_t *)cp, (int)strlen(cp), &r);
                run(0.05);
            }
            snprintf(d, sizeof d, "found %d, PULL %g, B gives %s", at != 0, P.t[0].mfxp[0][4], key(0, 71));
            ok("SCALE in an old project keeps pulling down (B to A); a new one goes to the nearest", at && P.t[0].mfxp[0][4] == 1 && strstr(d, "+69 -69"), d);
            free(cp);
            fresh(), ADD(0, MZ_SCALE), SETV(0, 0, 0, 1), SETV(0, 0, 2, 9);
            snprintf(d, sizeof d, "PULL %g, B gives %s", P.t[0].mfxp[0][4], key(0, 71));
            ok("SCALE added now: PULL NEAREST", P.t[0].mfxp[0][4] == 0 && strstr(d, "+72 -72"), d);
        }
    }

    /* ---- CHANCE, MONO */
    fresh();
    {
        int at, i, n = 0;
        ADD(0, MZ_CHANCE), SETV(0, 0, 0, 0);
        ok("CHANCE at nothing drops every note, and its end", !strcmp(key(0, 60), ""), seen(0));
        SETV(0, 0, 0, 0.5f);
        at = nev;
        for (i = 0; i < 200; i++)
            PAD(0, 60, 100), PAD(0, 60, 0), run(0.003);
        for (i = at; i < nev; i++)
            n += (EV[i].st & 0xF0) == 0x90 && EV[i].d2;
        snprintf(d, sizeof d, "%d of 200 through, %d ends", n, nev - at - n);
        ok("CHANCE at half lets about half through, each with its end", n > 70 && n < 130 && nev - at == 2 * n, d);
    }
    fresh();
    {
        int at;
        ADD(0, MZ_MONO);
        at = nev;
        PAD(0, 60, 100), run(0.02), PAD(0, 64, 100), run(0.02), PAD(0, 60, 0), run(0.02), PAD(0, 64, 0), run(0.02);
        ok("MONO: a new note ends the one before; letting the first go then does nothing", !strcmp(seen(at), "+60 -60 +64 -64"), seen(at));
        at = nev;                                       /* C held, a trill of E and G over it: each end brings C back */
        PAD(0, 60, 90), run(0.02), PAD(0, 64, 100), run(0.02), PAD(0, 64, 0), run(0.02);
        PAD(0, 67, 100), run(0.02), PAD(0, 67, 0), run(0.02);
        snprintf(d, sizeof d, "%s (C back at %d)", seen(at), nev >= at + 5 ? EV[at + 4].d2 : -1);
        ok("MONO: when the newest note ends, the note still held sounds again, as hard as it was played", !strcmp(seen(at), "+60 -60 +64 -64 +60 -60 +67 -67 +60") && EV[at + 4].d2 == 90, d);
        at = nev;
        PAD(0, 60, 0), run(0.02);
        ok("MONO: .. and ends with its own key", !strcmp(seen(at), "-60") && !tally[0][60], seen(at));
        at = nev;                                       /* three held: the newest still held comes back, then the one under it */
        PAD(0, 60, 100), run(0.02), PAD(0, 62, 100), run(0.02), PAD(0, 64, 100), run(0.02);
        PAD(0, 64, 0), run(0.02), PAD(0, 62, 0), run(0.02), PAD(0, 60, 0), run(0.02);
        ok("MONO: three held, let go from the top: each one under sounds again in turn", !strcmp(seen(at), "+60 -60 +62 -62 +64 -64 +62 -62 +60 -60"), seen(at));
    }

    /* ---- the order of the zone */
    fresh();
    {
        char a[64], b[64];
        ADD(0, MZ_TRANSPOSE), ADD(0, MZ_SCALE);
        SETV(0, 0, 0, 1);                               /* up a semitone, then into C major */
        SETV(0, 1, 0, 1), SETV(0, 1, 1, 0), SETV(0, 1, 2, 0);
        snprintf(a, sizeof a, "%s", key(0, 64));        /* E up to F: in the scale */
        C(FC_MIDI_FX, 0, -1, 2, 1, 0, 0);               /* SCALE first, then TRANSPOSE */
        snprintf(b, sizeof b, "%s", key(0, 64));        /* E stays E, then up to F */
        snprintf(d, sizeof d, "%s / %s, then %s", a, b, key(0, 66));
        ok("the zone's order is the notes' order: TRANSPOSE then SCALE, and SCALE then TRANSPOSE", !strcmp(a, "+65 -65") && !strcmp(b, "+65 -65") && P.t[0].mfx[0] == MZ_SCALE && strstr(d, "then +66 -66"), d);
    }

    /* ---- the sequencer's notes, recording what was played, a lock */
    fresh();
    {
        int at, i, n61 = 0, n60 = 0;
        ADD(0, MZ_TRANSPOSE), SETV(0, 0, 0, 1);
        w_toggle(0, 0, 0, 60), w_toggle(0, 0, 4, 60);
        C(FC_PARAM_SET, 0, 0, 0, 4, (int)P.t[0].id_mfx[0], 12);       /* step 5 locks SEMIS at 12 */
        at = nev;
        C(FC_LAUNCH, 0, 0, 0, 0, 0, 0), w_play(1), run(0.6), w_play(0), run(0.05);
        for (i = at; i < nev; i++)
            if ((EV[i].st & 0xF0) == 0x90 && EV[i].d2)
                n61 += EV[i].d1 == 61, n60 += EV[i].d1 == 72;
        snprintf(d, sizeof d, "%s", seen(at));
        ok("the sequencer's notes pass the zone; a step's lock holds a MIDI effect's value for that step", n61 >= 1 && n60 >= 1 && !strstr(d, "+60") && !strstr(d, "-60"), d);
        C(FC_RECORD, -1, -1, 1, 0, 0, 0), w_play(1), run(0.1);
        PAD(0, 67, 100), run(0.05), PAD(0, 67, 0), run(0.05);
        w_play(0), C(FC_RECORD, -1, -1, 0, 0, 0, 0), run(0.05);
        n61 = 0;
        for (i = 0; i < P.t[0].clip[0].nn; i++)
            n61 += P.t[0].clip[0].n[i].pitch == 67, n60 += P.t[0].clip[0].n[i].pitch == 68;
        snprintf(d, sizeof d, "%d notes, 67 x%d", P.t[0].clip[0].nn, n61);
        ok("a clip records what was played, before the zone", n61 == 1, d);
    }

    /* ---- MONITOR, another track's notes, the zone's far end */
    fresh();
    {
        uint8_t m[FD_ZMON];
        int got, n, p0, v0, from0, len0;
        C(FC_ROUTE, -1, -1, FD_PORT(0, PT_EV_OUT), FD_PORT(1, PT_EV_IN), 2, 0);   /* track 1's notes also play track 2 */
        ADD(0, MZ_TRANSPOSE), SETV(0, 0, 0, 3);
        ADD(1, MZ_MONITOR);
        PAD(0, 60, 90), run(0.05);
        got = z_monitor(1, 0, m);
        n = m[4], p0 = m[32 + 8], v0 = m[32 + 9], from0 = m[32 + 10];
        snprintf(d, sizeof d, "got %d, %d events, newest %d at %d from %d, sounding %d", got, n, p0, v0, from0, (m[16 + 63 / 8] >> (63 & 7)) & 1);
        ok("another track's notes reach this one's zone as they left that one's: a MONITOR shows 63 from track 1", got && n == 1 && p0 == 63 && v0 == 90 && from0 == ZF_TRACK + 0 && ((m[16 + 63 / 8] >> (63 & 7)) & 1), d);
        PAD(0, 60, 0), run(0.05);
        z_monitor(1, 0, m);
        memcpy(&len0, m + 32 + 4, 4);
        snprintf(d, sizeof d, "length %d ticks, sounding %d", len0, (m[16 + 63 / 8] >> (63 & 7)) & 1);
        ok("MONITOR: a note's end gives its row its length, and it no longer sounds", len0 > 0 && !((m[16 + 63 / 8] >> (63 & 7)) & 1), d);
        SETV(1, 0, 1, 1);                               /* HOLD */
        PAD(1, 50, 100), PAD(1, 50, 0);
        z_monitor(1, 0, m);
        ok("MONITOR on HOLD keeps its list as it was", m[4] == 1, "");
        SETV(1, 0, 1, 0), SETV(1, 0, 0, 1);             /* SHOW ALL: ends are rows of their own */
        PAD(1, 50, 100), PAD(1, 50, 0), run(0.02);
        z_monitor(1, 0, m);
        snprintf(d, sizeof d, "%d events, newest vel %d", m[4], m[32 + 9]);
        ok("MONITOR showing ALL lists a note's end as an event", m[4] == 3 && m[32 + 9] == 0 && m[32 + 12 + 9] == 100 && m[32 + 1 * 12 + 10] == ZF_PAD, d);
        C(FC_MIDI_FX, 1, -1, 4, 0, 0, 0);
        z_monitor(1, 0, m);
        ok("MONITOR's CLEAR forgets what it showed", m[4] == 0, "");
        ok("a place that is no MONITOR shows nothing", !z_monitor(1, 1, m) && !z_monitor(0, 0, m), "");
    }

    /* ---- kept: undo, the project's file, a preset, a copy, refusals */
    fresh();
    {
        char *text, *pre;
        size_t n, pn;
        static fd_project q;
        int r1, r2, r3, ok1;
        ADD(0, MZ_TRANSPOSE), ADD(0, MZ_HARMONIZE), SETV(0, 0, 0, -5), SETV(0, 1, 2, 4);
        C(FC_MIDI_FX, 0, -1, 3, 1, 0, 0);
        text = st_to_text(&P, &n);
        ok1 = text && strstr(text, "\"role\":\"midi\"") != 0;
        memset(&q, 0, sizeof q);
        r1 = text && st_from_text(&q, text, n);
        snprintf(d, sizeof d, "read %d: %d %d, values %g %g, off %d, ids %u %u / %u %u", r1, q.t[0].mfx[0], q.t[0].mfx[1], (double)q.t[0].mfxp[0][0], (double)q.t[0].mfxp[1][2], q.t[0].moff,
                 (unsigned)q.t[0].id_mfx[0], (unsigned)q.t[0].id_mfx[1], (unsigned)P.t[0].id_mfx[0], (unsigned)P.t[0].id_mfx[1]);
        ok("a project's file keeps its MIDI effects: kinds, values, which is off, ids", ok1 && r1 && q.t[0].mfx[0] == MZ_TRANSPOSE && q.t[0].mfx[1] == MZ_HARMONIZE && q.t[0].mfxp[0][0] == -5 && q.t[0].mfxp[1][2] == 4
           && q.t[0].moff == 2 && q.t[0].id_mfx[0] == P.t[0].id_mfx[0] && q.t[0].id_mfx[1] == P.t[0].id_mfx[1], d);
        free(text);
        pre = st_preset_text(&P, 0, FD_PLACE_MFX + 1, 0, "WIDE", &pn);
        r2 = pre ? CB(FC_PRESET_LOAD, 2, -1, 0, pre) : -2;
        snprintf(d, sizeof d, "result %d: track 3 holds %d with NOTE 4 at %g; %s", r2, P.t[2].mfx[0], (double)P.t[2].mfxp[0][3], g_why);
        ok("a MIDI effect's preset goes onto another track's zone", r2 == FD_PLACE_MFX && P.t[2].mfx[0] == MZ_HARMONIZE && P.t[2].mfxp[0][2] == 4, d);
        free(pre);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        ok("undo takes the preset's MIDI effect off again", P.t[2].mfx[0] == MZ_NONE, "");
        C(FC_TRACK_COPY, 3, -1, 0, 0, 0, 0);
        snprintf(d, sizeof d, "%d %d, ids %u %u", P.t[3].mfx[0], P.t[3].mfx[1], (unsigned)P.t[3].id_mfx[0], (unsigned)P.t[0].id_mfx[0]);
        ok("a track copied brings its MIDI effects as devices of its own", P.t[3].mfx[0] == MZ_TRANSPOSE && P.t[3].mfx[1] == MZ_HARMONIZE && P.t[3].id_mfx[0] && P.t[3].id_mfx[0] != P.t[0].id_mfx[0], d);
        ADD(0, MZ_MONO), ADD(0, MZ_CHANCE);
        r3 = ADD(0, MZ_MONITOR);
        snprintf(d, sizeof d, "%d: %s", r3, g_why);
        ok("a zone holds four, and a fifth is refused in words", r3 == -1000 && strstr(g_why, "four") && m_mfx_n(&P.t[0]) == 4, d);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        ok("undo takes the last MIDI effect added off again", m_mfx_n(&P.t[0]) == 3, "");
        C(FC_TRACK_TYPE, 5, -1, TY_AUDIO, 0, 0, 0);
        r3 = ADD(5, MZ_MONO);
        ok("an audio track has no MIDI effects, and says why", r3 == -1000 && strstr(g_why, "audio"), g_why);
        r3 = C(FC_DEVICE_CHOOSE, 0, -1, 7 + 2, 0, 0, 0);
        snprintf(d, sizeof d, "%d, chosen %d", r3, P.t[0].dev_sel);
        ok("a MIDI effect can be the track's chosen device", r3 != -1000 && P.t[0].dev_sel == 9, d);
        r3 = C(FC_DEVICE_CHOOSE, 0, -1, 7 + 3, 0, 0, 0);
        ok(".. but not a place the zone does not fill", r3 == -1000, "");
        r3 = C(FC_DEVICE_CHOOSE, 0, -1, FD_DEV_MACROS, 0, 0, 0);      /* its macros (docs/M0-AUDIT.md 203): chosen, kept when its devices go, saved, read back */
        {
            static fd_project q;
            size_t n = 0;
            int was = P.t[0].dev_sel, kept, back;
            char *text;
            C(FC_MIDI_FX, 0, -1, 1, 0, 0, 0);
            kept = P.t[0].dev_sel;
            text = st_to_text(&P, &n);
            memset(&q, 0, sizeof q);
            back = text && st_from_text(&q, text, n) ? q.t[0].dev_sel : -1;
            free(text);
            snprintf(d, sizeof d, "%d, chosen %d, a MIDI effect taken out %d, read back %d", r3, was, kept, back);
            ok("a track's MACROS can be its chosen device, saved with the project", r3 != -1000 && was == FD_DEV_MACROS && kept == was && back == was, d);
            C(FC_UNDO, -1, -1, 0, 0, 0, 0);
            C(FC_TRACK_TYPE, 6, -1, TY_EMPTY, 0, 0, 0);
            r3 = C(FC_DEVICE_CHOOSE, 6, -1, FD_DEV_MACROS, 0, 0, 0);
            ok(".. but an empty track has none", P.t[6].type == TY_EMPTY && r3 == -1000, g_why);
        }
    }


    /* ---- faults a second reader found in group 1 (docs/M0-AUDIT.md 141) */
    fresh();
    {
        int at;
        C(FC_ROUTE, -1, -1, FD_PORT(0, PT_EV_OUT), FD_PORT(1, PT_EV_IN), 2, 0);       /* track 1's notes also play track 2, */
        ADD(1, MZ_MONITOR);                             /* (what reaches track 2 is what its MONITOR sees sounding) */
        run(0.02), at = nev;
        PAD(0, 60, 100), run(0.02);
        {
            uint8_t m[FD_ZMON];
            int was, now;
            z_monitor(1, 0, m), was = m[16 + 60 / 8] >> (60 % 8) & 1;
            ADD(0, MZ_TRANSPOSE), run(0.02);            /* the first MIDI effect, added while the key is down */
            PAD(0, 60, 0), run(0.05);
            z_monitor(1, 0, m), now = m[16 + 60 / 8] >> (60 % 8) & 1;
            snprintf(d, sizeof d, "sounding on track 2 before %d, after %d", was, now);
            ok("the first MIDI effect added while a key sounds leaves nothing hanging on the track its notes also play", was && !now, d);
        }
        (void)seen_ch;
    }
    fresh();
    {
        int at;
        ADD(0, MZ_TRANSPOSE), SETV(0, 0, 0, 5), run(0.02);
        at = nev;
        PAD(0, 60, 100), run(0.02);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), run(0.02);       /* (the semitones undone, then the TRANSPOSE itself) */
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), run(0.02);
        PAD(0, 60, 0), run(0.05);
        snprintf(d, sizeof d, "%s, %d sounding", seen(at), sounding(at));
        ok("undoing a MIDI effect while a key is held ends what it put out", sounding(at) == 0 && strstr(seen(at), "+65 -65"), d);
    }
    fresh();
    {
        int at;
        ADD(0, MZ_HARMONIZE), ADD(0, MZ_TRANSPOSE), run(0.02);       /* a fifth and an octave added, then nothing moved */
        at = nev;
        PAD(0, 60, 100), run(0.02), PAD(0, 72, 100), run(0.02);
        {
            const int at2 = nev;
            PAD(0, 72, 0), run(0.02);
            snprintf(d, sizeof d, "%s, then %s", seen(at), seen(at2));
            ok("two keys that come to one pitch at a later place: the pitch sounds until the last of them ends", !strstr(seen(at2), "-72"), d);
        }
        PAD(0, 60, 0), run(0.02);
        snprintf(d, sizeof d, "%s, %d sounding", seen(at), sounding(at));
        ok(".. and ends with it, leaving nothing", sounding(at) == 0 && strstr(seen(at), "-72"), d);
    }

    /* ---- ARP (docs/DEVICES-PLAN.md 2.1): the clock runs when the transport is stopped, at the project's tempo */
    fresh();
    {
        int at, a;
        a = ADD(0, MZ_ARP);
        at = nev;
        PAD(0, 64, 100), PAD(0, 60, 90), PAD(0, 67, 80);
        run(2.05);                                      /* 120 a minute, 1/8: four steps a second */
        snprintf(d, sizeof d, "place %d: %s", a, ons(at));
        ok("ARP: UP over two passes an octave apart, at its rate, with the clock stopped", a == 0 && !strncmp(ons(at), "60 64 67 72 76 79 60 64", 23), d);
        snprintf(d, sizeof d, "%d notes in two seconds", count_ons(at, -1));
        ok("ARP: four steps a second at 1/8 and 120", count_ons(at, -1) >= 7 && count_ons(at, -1) <= 9, d);
        {
            int i, v1 = -1, same = 1;
            for (i = at; i < nev; i++)
                if ((EV[i].st & 0xF0) == 0x90 && EV[i].d2) {
                    if (v1 < 0) v1 = EV[i].d2;
                    same &= EV[i].d2 == v1;
                }
            snprintf(d, sizeof d, "velocity %d, all the same %d", v1, same);
            ok("ARP: VELOCITY FIRST plays every note at the first key's", v1 == 100 && same, d);
        }
        PAD(0, 64, 0), PAD(0, 60, 0), PAD(0, 67, 0);
        run(0.5);
        at = nev, run(1.0);
        snprintf(d, sizeof d, "%s, %d sounding", seen(at), sounding(0));
        ok("ARP ON: the keys let go, it stops and leaves nothing sounding", count_ons(at, -1) == 0 && sounding(0) == 0, d);
        /* its patterns: step 2 a REST (it uses up its note), step 3 up a fifth */
        BLOB(0, 0, 1, 1), BLOB(0, 0, 16 + 2, 7);
        at = nev;
        PAD(0, 60, 100), PAD(0, 64, 100), PAD(0, 67, 100);
        run(1.05);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("ARP: a REST in the mod pattern uses up its note; a transpose step moves its note", !strncmp(ons(at), "60 74 72", 8), d);
        PAD(0, 60, 0), PAD(0, 64, 0), PAD(0, 67, 0), run(0.5);
        BLOB(0, 0, 1, 0), BLOB(0, 0, 16 + 2, 0);
        SETV(0, 0, 0, 3);                               /* HOLD */
        at = nev;
        PAD(0, 60, 100), PAD(0, 67, 100), run(0.01), PAD(0, 60, 0), PAD(0, 67, 0);
        run(1.05);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("ARP HOLD: the keys let go, it plays on", count_ons(at, -1) >= 3, d);
        PAD(0, 48, 100), run(0.01), PAD(0, 48, 0);
        at = nev, run(1.05);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("ARP HOLD: a key after all were let go is a new set", count_ons(at, 67) == 0 && count_ons(at, 79) == 0 && count_ons(at, 48) >= 1, d);
        SETV(0, 0, 0, 2);                               /* ONCE */
        C(FC_MIDI_FX, 0, -1, 3, 0, 0, 0), C(FC_MIDI_FX, 0, -1, 3, 0, 1, 0), run(0.1);      /* (off and on: begun again) */
        at = nev;
        PAD(0, 60, 100), PAD(0, 64, 100), run(3.0);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("ARP ONCE: one pass over both octaves, then it stops though the keys are held", !strcmp(ons(at), "60 64 72 76"), d);
        PAD(0, 60, 0), PAD(0, 64, 0), run(0.5);
        SETV(0, 0, 0, 0), SETV(0, 0, 1, 2);             /* ON, UP DOWN */
        at = nev;
        PAD(0, 60, 100), PAD(0, 64, 100), PAD(0, 67, 100), run(2.05);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("ARP UP DOWN: C E G E, then the next octave", !strncmp(ons(at), "60 64 67 64 72 76 79 76", 23), d);
        PAD(0, 60, 0), PAD(0, 64, 0), PAD(0, 67, 0), run(0.5);
        ok("ARP: nothing left sounding", sounding(0) == 0, seen(0));
    }
    /* its patterns go with the project and with a preset */
    fresh();
    {
        static fd_project q;                            /* (a project is megabytes: not on the stack) */
        size_t tn = 0, pn = 0;
        char *text, *pre;
        ADD(0, MZ_ARP), BLOB(0, 0, 4, 7), BLOB(0, 0, 16 + 4, -12);
        text = st_to_text(&P, &tn);
        snprintf(d, sizeof d, "%s", text && strstr(text, "\"blob\":[0,0,0,0,7") ? "kept" : "not in the file");
        ok("an arp's patterns are written into the project's file", text && strstr(text, "\"blob\":[0,0,0,0,7,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,-12]"), d);
        ok(".. and read back", text && st_from_text(&q, text, tn) && q.t[0].mblob[0][4] == 7 && q.t[0].mblob[0][20] == -12, "");
        free(text);
        pre = st_preset_text(&P, 0, FD_PLACE_MFX + 0, 0, "UPS", &pn);
        CB(FC_PRESET_LOAD, 2, -1, 0, pre);
        snprintf(d, sizeof d, "%d %d %d", P.t[2].mfx[0], P.t[2].mblob[0][4], P.t[2].mblob[0][20]);
        ok("an arp's preset brings its patterns", P.t[2].mfx[0] == MZ_ARP && P.t[2].mblob[0][4] == 7 && P.t[2].mblob[0][20] == -12, d);
        free(pre);
        BLOB(0, 0, 4, 3);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        ok("a pattern step changed is a step of undo", P.t[0].mblob[0][4] == 7, "");
        ok("a device with no data refuses a number of it", BLOB(1, 0, 0, 1) == -1000, "");
    }

    /* ---- REPEAT (2.2) */
    fresh();
    {
        int at;
        ADD(0, MZ_REPEAT);
        at = nev;
        PAD(0, 60, 100), run(1.02), PAD(0, 60, 0), run(0.5);
        snprintf(d, sizeof d, "%s", seen(at));
        ok("REPEAT ON: a held key struck again at 1/8 while held, its first at once", count_ons(at, 60) >= 4 && count_ons(at, 60) <= 5 && sounding(at) == 0, d);
        SETV(0, 0, 0, 2), SETV(0, 0, 3, 3);             /* ONCE, three */
        at = nev;
        PAD(0, 62, 100), run(2.0), PAD(0, 62, 0), run(0.2);
        snprintf(d, sizeof d, "%s", seen(at));
        ok("REPEAT ONCE: so many strikes, then no more", count_ons(at, 62) == 3, d);
        SETV(0, 0, 6, 1), SETV(0, 0, 7, 0.5f), SETV(0, 0, 8, 1.0f);       /* FADE VEL 50 to 100 % */
        at = nev;
        PAD(0, 62, 100), run(1.0), PAD(0, 62, 0), run(0.2);
        snprintf(d, sizeof d, "%d %d %d", EV[at].d2, nev > at + 2 ? EV[at + 2].d2 : -1, nev > at + 4 ? EV[at + 4].d2 : -1);
        ok("REPEAT FADE VEL: from START at the first strike to END at the last", EV[at].d2 == 50 && nev > at + 4 && EV[at + 4].d2 == 100, d);
    }

    /* ---- CHORD (2.3) */
    fresh();
    {
        ADD(0, MZ_CHORD);
        ok("CHORD: MAJOR on a key, the triad (BALANCE 40)", !strcmp(key(0, 60), "+60 +64 +67 -60 -64 -67") || (count_ons(nev - 6, -1) == 3 && sounding(0) == 0), seen(0));
        SETV(0, 0, 1, 12);                              /* m7 */
        nev = 0;
        key(0, 60);
        ok("CHORD: m7, four notes", count_ons(0, -1) == 4 && sounding(0) == 0, seen(0));
        SETV(0, 0, 2, 0);                               /* BALANCE 0: the root alone */
        nev = 0, key(0, 60);
        ok("CHORD: BALANCE 0 is the root alone", !strcmp(seen(0), "+60 -60"), seen(0));
        SETV(0, 0, 2, 40), SETV(0, 0, 0, 2);            /* MANUAL (CUSTOM, its own mode now: docs/HARMONOSCOPE.md): its own offsets */
        BLOB(0, 0, 0, 0), BLOB(0, 0, 1, 5), BLOB(0, 0, 2, 10);
        nev = 0, key(0, 60);
        ok("CHORD MANUAL: the note and its own offsets", !strncmp(ons(0), "60 65 70", 8), seen(0));
        SETV(0, 0, 0, 1), SETV(0, 0, 3, 1), SETV(0, 0, 5, 0);       /* INTERVAL, on a scale of its own (C major), three notes */
        nev = 0, key(0, 62);
        ok("CHORD INTERVAL: thirds in the scale on the note's degree (D: D F A)", !strcmp(ons(0), "62 65 69"), seen(0));
        SETV(0, 0, 0, 0), SETV(0, 0, 1, 0), SETV(0, 0, 2, 40);       /* BASIC, MAJOR, the triad: a key held while BALANCE turns */
        PAD(0, 60, 100), run(0.05);
        {
            int at = nev, same;
            char was[600];
            SETV(0, 0, 2, 45), run(0.05);               /* the same three notes, the third fading: nothing struck again */
            same = nev == at;
            at = nev;
            SETV(0, 0, 2, 0), run(0.05);                /* the root alone: the chord ends and the root is struck again */
            snprintf(was, sizeof was, "%s", seen(at));
            ok("CHORD: a key held, its chord struck again when BALANCE changes its notes, and not when they stay", same && strstr(was, "-64") && strstr(was, "+60") && !strstr(was, "+64"), was);
        }
        PAD(0, 60, 0), run(0.05);
        ok("CHORD: the key let go ends what it struck again", sounding(0) == 0, seen(0));
    }

    /* ---- RANDOM NOTE (2.5) */
    fresh();
    {
        int i, ok1 = 1, n72 = 0, at;
        ADD(0, MZ_RANDOM), SETV(0, 0, 3, 1);            /* OCT + 1 */
        for (i = 0; i < 40; i++) {
            at = nev;
            key(0, 60);
            ok1 &= !strcmp(seen(at), "+60 -60") || !strcmp(seen(at), "+72 -72");
            n72 += !strcmp(seen(at), "+72 -72");
        }
        snprintf(d, sizeof d, "%d of 40 an octave up", n72);
        ok("RANDOM NOTE: OCT + 1 plays the note or an octave up, each ended", ok1 && n72 > 5 && n72 < 35, d);
        SETV(0, 0, 3, 0), SETV(0, 0, 7, 16);            /* DELAY up to a whole note */
        at = nev;
        PAD(0, 60, 100), run(0.001);
        i = count_ons(at, 60);
        run(2.2), PAD(0, 60, 0), run(0.05);
        snprintf(d, sizeof d, "%d at once; %s", i, seen(at));
        ok("RANDOM NOTE: DELAY holds the note back, and it still ends", count_ons(at, 60) == 1 && sounding(at) == 0, d);
        {   /* a key shorter than its delay (docs/M0-AUDIT.md 174): the note still plays, as long as the key was down */
            int early, n;
            SETV(0, 0, 7, 7), SETV(0, 0, 8, 7);         /* DELAY 1/16 to 1/16: 0.125 s at 120 */
            at = nev;
            PAD(0, 60, 100), run(0.06), PAD(0, 60, 0), run(0.03);
            early = count_ons(at, 60);
            run(0.07), n = count_ons(at, 60), i = sounding(at);
            run(0.12);
            snprintf(d, sizeof d, "%d before its delay was up, %d after; sounding %d then, %d later", early, n, i, sounding(at));
            ok("RANDOM NOTE: a key let go before its delay is up still plays, for as long as it was down", early == 0 && n == 1 && i == 1 && sounding(at) == 0, d);
            at = nev;
            for (i = 0; i < 8; i++)                     /* eight short keys a sixteenth apart */
                PAD(0, 62, 100), run(0.06), PAD(0, 62, 0), run(0.065);
            run(0.4);
            snprintf(d, sizeof d, "%d of 8", count_ons(at, 62));
            ok("RANDOM NOTE: eight short keys with DELAY at 1/16 are eight notes, each ended", count_ons(at, 62) == 8 && sounding(at) == 0, d);
        }
    }

    /* ---- SELECT (2.5) */
    fresh();
    {
        int at;
        ADD(0, MZ_SELECT), SETV(0, 0, 0, 1);            /* UP over the next two */
        ADD(0, MZ_TRANSPOSE), SETV(0, 1, 0, 1);
        ADD(0, MZ_TRANSPOSE), SETV(0, 2, 0, 2);
        ADD(0, MZ_TRANSPOSE), SETV(0, 3, 0, 12);        /* after its lanes: every note */
        at = nev;
        key(0, 60), key(0, 60), key(0, 60);
        snprintf(d, sizeof d, "%s", seen(at));
        ok("SELECT UP: each note through one of the next two in turn, then on past them, each ended", !strcmp(seen(at), "+73 -73 +74 -74 +73 -73"), d);
    }

    /* ---- what the second reader found (docs/M0-AUDIT.md 142) */
    fresh();
    {
        int at = nev;
        q_emit(0, Q.tick + 10, -1, 0, 60, 100, FD_STEP * 2, 0);
        q_emit(0, Q.tick + 10 + FD_STEP, -1, 0, 62, 100, FD_STEP, 1);
        run(1.0);
        snprintf(d, sizeof d, "%s", seen(at));
        ok("a slide out as MIDI: the note slid from ends after the new one begins", !strcmp(seen(at), "+60 +62 -60 -62"), d);
    }
    fresh();
    {
        int at;
        ADD(0, MZ_RANDOM);
        at = nev;
        q_emit(0, Q.tick + 10, -1, 0, 60, 100, FD_STEP * 2, 0);
        q_emit(0, Q.tick + 10 + FD_STEP, -1, 0, 62, 100, FD_STEP, 1);
        run(1.0);
        snprintf(d, sizeof d, "%s", seen(at));
        ok("a slide through RANDOM NOTE: nothing left sounding", sounding(at) == 0 && count_ons(at, -1) == 2, d);
    }
    fresh();
    {
        int at;
        ADD(0, MZ_CHORD);
        at = nev;
        q_emit(0, Q.tick + 10, -1, 0, 60, 100, FD_STEP * 2, 0);
        q_emit(0, Q.tick + 10 + FD_STEP, -1, 0, 64, 100, FD_STEP, 1);
        run(1.0);
        snprintf(d, sizeof d, "%s", seen(at));
        ok("a slide from a chord to one sharing a note: nothing left sounding", sounding(at) == 0, d);
    }
    fresh();
    {
        int at, i, all60 = 1;
        ADD(0, MZ_SELECT), SETV(0, 0, 0, 1), SETV(0, 0, 1, 2);     /* UP over ARP and a TRANSPOSE */
        ADD(0, MZ_ARP);
        ADD(0, MZ_TRANSPOSE), SETV(0, 2, 0, 1);
        at = nev;
        PAD(0, 60, 100), run(0.6), PAD(0, 60, 0), run(0.5);
        for (i = at; i < nev; i++)
            if ((EV[i].st & 0xF0) == 0x90 && EV[i].d2 && EV[i].d1 % 12 != 0)
                all60 = 0;                              /* (its octaves, never the other lane's +1) */
        snprintf(d, sizeof d, "%s", ons(at));
        ok("an arp in a SELECT's lane: what it plays goes on past the other lane", all60 && count_ons(at, -1) >= 2 && sounding(at) == 0, d);
    }
    fresh();
    {
        int at, n1, n2;
        ADD(0, MZ_ARP);
        PAD(0, 60, 100), run(3.0);
        at = nev;
        SETV(0, 0, 2, 15), run(0.3);                    /* 1/8 to 1/64 */
        n1 = count_ons(at, -1);
        run(3.0);
        SETV(0, 0, 2, 0);                               /* to a whole note */
        at = nev, run(20.0);
        n2 = count_ons(at, -1);
        PAD(0, 60, 0), run(0.2);
        snprintf(d, sizeof d, "%d in 0.3 s at 1/64, %d in 20 s at 1/1", n1, n2);
        ok("ARP RATE turned while it runs: its steps from then at the new rate", n1 >= 8 && n1 <= 11 && n2 >= 9 && n2 <= 11, d);
    }
    fresh();
    {
        int at;
        ADD(0, MZ_ARP), SETV(0, 0, 0, 3);               /* HOLD */
        PAD(0, 60, 100), run(0.01), PAD(0, 60, 0), run(0.5);
        SETV(0, 0, 0, 0);                               /* ON, no key down */
        at = nev, run(2.0);
        snprintf(d, sizeof d, "%d notes", count_ons(at, -1));
        ok("ARP from HOLD to ON with no key down: it stops", count_ons(at, -1) == 0 && sounding(0) == 0, d);
    }
    fresh();
    {
        int at, i, good = 1;
        const char *o;
        ADD(0, MZ_SELECT), SETV(0, 0, 0, 1), SETV(0, 0, 1, 3);     /* UP over three */
        ADD(0, MZ_TRANSPOSE), SETV(0, 1, 0, 1);
        ADD(0, MZ_TRANSPOSE), SETV(0, 2, 0, 2);
        ADD(0, MZ_TRANSPOSE), SETV(0, 3, 0, 3);
        at = nev;
        for (i = 0; i < 66; i++)
            PAD(0, 60, 100), run(0.005), PAD(0, 60, 0), run(0.005);
        o = ons(at);
        for (i = 0; i < 66 && good; i++)
            good = atoi(o) == 61 + i % 3, o = strchr(o, ' ') ? strchr(o, ' ') + 1 : "";
        snprintf(d, sizeof d, "note %d out of turn", i);
        ok("SELECT UP over three: in turn past 64 notes", good, d);
    }
    fresh();
    {
        size_t pn = 0;
        char *pre, *b, *e;
        int i;
        ADD(0, MZ_ARP), BLOB(0, 0, 4, 7);
        pre = st_preset_text(&P, 0, FD_PLACE_MFX + 0, 0, "PLAIN", &pn);
        b = pre ? strstr(pre, ",\"blob\":[") : 0;
        e = b ? strchr(b, ']') : 0;
        if (e)
            memmove(b, e + 1, strlen(e + 1) + 1);
        BLOB(0, 0, 4, 9);
        i = CB(FC_PRESET_LOAD, 0, FD_PLACE_MFX + 0, 0, pre);
        snprintf(d, sizeof d, "%s, step 5 %d (%d %s)", b ? "no data" : "data left in", P.t[0].mblob[0][4], i, g_why);
        ok("a preset without patterns into an arp: the arp's own, not what was there", b && P.t[0].mblob[0][4] == 0, d);
        free(pre);
    }

    /* ---- devices group 5 (docs/M0-AUDIT.md 145): CHORALROOT, RAKE, GRIII */
    fresh();
    {
        int at;
        ADD(0, MZ_CROOT);                               /* MAJ down at first */
        at = nev;
        PAD(0, 60, 100), run(0.05);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("CHORALROOT: a root with MAJ down is a major chord", !strcmp(ons(at), "60 64 67"), d);
        PAD(0, 60, 0), run(0.05);
        snprintf(d, sizeof d, "%s", seen(at));
        ok("CHORALROOT: the root let go ends the chord", sounding(at) == 0, d);
        BLOB(0, 0, 0, 2 | 32);                          /* MIN and M7 */
        at = nev, key(0, 60);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("CHORALROOT: MIN and M7 make a minor seventh", !strcmp(ons(at), "60 63 67 70"), d);
        BLOB(0, 0, 0, 4), SETV(0, 0, 1, 1);             /* MAJ, VOICING +1: the lowest up */
        at = nev, key(0, 60);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("CHORALROOT: VOICING +1 takes the lowest note up an octave", !strcmp(ons(at), "64 67 72"), d);
        SETV(0, 0, 1, 0), SETV(0, 0, 2, 3);             /* BASS at 0 octaves: the root an octave under */
        at = nev, key(0, 60);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("CHORALROOT: BASS adds the root low", !strcmp(ons(at), "48 60 64 67"), d);
        SETV(0, 0, 2, 0), BLOB(0, 0, 0, 0), SETV(0, 0, 3, 1);       /* KEY C major, no chord key */
        at = nev, key(0, 62);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("CHORALROOT: KEY with no chord key plays the chord that belongs on the root (D minor in C)", !strcmp(ons(at), "62 65 69"), d);
        at = nev, key(0, 61);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("CHORALROOT: KEY snaps a root outside the scale down (C# to C)", !strcmp(ons(at), "60 64 67"), d);
        SETV(0, 0, 3, 0), SETV(0, 0, 8, 2), BLOB(0, 0, 0, 4 | 8);    /* SECRET ALL, MAJ + SUS: augmented */
        at = nev, key(0, 60);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("CHORALROOT: SECRET lets MAJ and SUS make an augmented chord", !strcmp(ons(at), "60 64 68"), d);
        SETV(0, 0, 8, 0), BLOB(0, 0, 0, 4), SETV(0, 0, 15, 0);       /* CHANCE none: the root alone */
        at = nev, key(0, 60);
        snprintf(d, sizeof d, "%s", seen(at));
        ok("CHORALROOT: a note that fails CHANCE goes through alone", !strcmp(seen(at), "+60 -60"), d);
    }
    fresh();
    {
        int at, n1;
        ADD(0, MZ_CROOT), SETV(0, 0, 9, 1);             /* STRUM, about 40 ms apart */
        at = nev;
        PAD(0, 60, 100), run(0.01);
        n1 = count_ons(at, -1);
        run(0.3);
        snprintf(d, sizeof d, "%d at first; %s", n1, ons(at));
        ok("CHORALROOT STRUM: the chord's notes one after another", n1 == 1 && !strcmp(ons(at), "60 64 67"), d);
        PAD(0, 60, 0), run(0.05);
        ok("CHORALROOT STRUM: let go, nothing sounds", sounding(at) == 0, seen(at));
        SETV(0, 0, 9, 3);                               /* ARP at 1/8 */
        at = nev;
        PAD(0, 60, 100), run(0.9), PAD(0, 60, 0), run(0.3);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("CHORALROOT ARP: the chord walked up at 1/8 over one octave, round again, and it stops when let go", !strcmp(ons(at), "60 64 67 60") && sounding(at) == 0, d);
    }
    fresh();
    {
        int at, n;
        ADD(0, MZ_RAKE);
        PAD(0, 60, 100), PAD(0, 64, 100), PAD(0, 67, 100), run(0.05);
        PAD(0, 60, 0), PAD(0, 64, 0), PAD(0, 67, 0);
        at = nev, run(0.3);
        ok("RAKE: nothing plays by itself", count_ons(at, -1) == 0, seen(at));
        BLOB(0, 0, 1, 2000), BLOB(0, 0, 0, 1);          /* a push of two turns a second; LATCH keeps the chord */
        run(1.5);
        n = count_ons(at, -1);
        snprintf(d, sizeof d, "%d notes: %s", n, ons(at));
        ok("RAKE: a push spins the pick and the notes it crosses sound", n >= 4, d);
        BLOB(0, 0, 2, 1), run(0.05);                    /* stopped dead */
        at = nev, run(1.5);
        snprintf(d, sizeof d, "%s", seen(at));
        ok("RAKE: stopped, nothing more sounds, and what sounded has ended", count_ons(at, -1) == 0 && sounding(0) == 0, d);
    }
    {   /* WIND and CHIMES (docs/M0-AUDIT.md 174): the pendulums meet at a hand's speeds */
        static const int turns[4] = { 1, 2, 4, 8 };
        int e, k, n[2][4], strum[4], lfo;
        for (e = 0; e < 3; e++)
            for (k = 0; k < 4; k++) {
                int at;
                fresh();
                ADD(0, MZ_RAKE), SETV(0, 0, 0, e == 0 ? 3 : e == 1 ? 2 : 0), SETV(0, 0, 3, 0);      /* WIND, CHIMES, STRUM; no friction */
                PAD(0, 60, 100), PAD(0, 64, 100), PAD(0, 67, 100), run(0.05);
                PAD(0, 60, 0), PAD(0, 64, 0), PAD(0, 67, 0);
                at = nev;
                BLOB(0, 0, 1, turns[k] * 1000), BLOB(0, 0, 0, 1), run(5.0);
                if (e < 2) n[e][k] = count_ons(at, -1); else strum[k] = count_ons(at, -1);
            }
        fresh();
        ADD(0, MZ_RAKE), SETV(0, 0, 0, 3), SETV(0, 0, 8, 1.0f);
        PAD(0, 60, 100), PAD(0, 64, 100), PAD(0, 67, 100), run(0.05);
        PAD(0, 60, 0), PAD(0, 64, 0), PAD(0, 67, 0);
        k = nev, run(10.0), lfo = count_ons(k, -1);
        snprintf(d, sizeof d, "in 5 s at 1, 2, 4, 8 turns a second: CHIMES %d %d %d %d; STRUM %d %d %d %d",
                 n[1][0], n[1][1], n[1][2], n[1][3], strum[0], strum[1], strum[2], strum[3]);
        (void)lfo;

        ok("RAKE CHIMES: more than the pick's own notes, from two turns a second", n[1][1] > strum[1] && n[1][2] > strum[2] && n[1][3] > strum[3], d);
    }

    {   /* WIND (docs/mockups/midifx/NOTES.md 3): a pendulum sounds by itself each time it swings through its place of rest,
         * as hard as it swings; measured against the five aims, by the count of docs/M0-AUDIT.md 174 */
        static const int milli[3] = { 500, 2000, 8000 };
        int k, i, at, cnt[3], top[3], early, late, lfo, ltop;
        for (k = 0; k < 3; k++) {
            fresh();
            ADD(0, MZ_RAKE), SETV(0, 0, 0, 3), SETV(0, 0, 3, 0);      /* WIND, no friction */
            PAD(0, 60, 100), PAD(0, 64, 100), PAD(0, 67, 100), run(0.05);
            PAD(0, 60, 0), PAD(0, 64, 0), PAD(0, 67, 0);
            at = nev;
            BLOB(0, 0, 1, milli[k]), BLOB(0, 0, 0, 1), run(5.0), cnt[k] = count_ons(at, -1), top[k] = 0;
            for (i = at; i < nev; i++)
                if ((EV[i].st & 0xF0) == 0x90 && EV[i].d2 > top[k])
                    top[k] = EV[i].d2;
        }
        BLOB(0, 0, 2, 1), run(0.02);                    /* (8 turns a second) stopped dead */
        at = nev, run(4.0), early = count_ons(at, -1);
        at = nev, run(4.0), late = count_ons(at, -1);
        fresh();
        ADD(0, MZ_RAKE), SETV(0, 0, 0, 3), SETV(0, 0, 8, 1.0f);       /* the LFO alone, at full depth */
        PAD(0, 60, 100), PAD(0, 64, 100), PAD(0, 67, 100), run(0.05);
        PAD(0, 60, 0), PAD(0, 64, 0), PAD(0, 67, 0);
        at = nev, run(10.0), lfo = count_ons(at, -1), ltop = 0;
        for (i = at; i < nev; i++)
            if ((EV[i].st & 0xF0) == 0x90 && EV[i].d2 > ltop)
                ltop = EV[i].d2;
        snprintf(d, sizeof d, "notes a second at half a turn %.1f (strongest %d), at 2 turns %.1f (%d), at 8 turns %.1f (%d); stopped: %d in the first 4 s, %d after; the LFO alone: %.1f a second (%d)",
                 cnt[0] / 5.0, top[0], cnt[1] / 5.0, top[1], cnt[2] / 5.0, top[2], early, late, lfo / 10.0, ltop);
        ok("RAKE WIND: half a turn a second, 1 to 3 notes a second, none stronger than 45", cnt[0] >= 5 && cnt[0] <= 15 && top[0] <= 45, d);
        ok("RAKE WIND: 2 turns a second, 7 to 11 notes a second", cnt[1] >= 35 && cnt[1] <= 55, d);
        ok("RAKE WIND: 8 turns a second, 25 to 35 a second, the strongest 127", cnt[2] >= 125 && cnt[2] <= 175 && top[2] == 127, d);
        ok("RAKE WIND: the pick stopped, the notes thin out and end within 4 seconds", early > 0 && late == 0, d);
        ok("RAKE WIND: the LFO alone at full depth, at least a note a second", lfo >= 10, d);
    }
    fresh();
    {
        int at, k, s, h;
        ADD(0, MZ_GRIII), SETV(0, 0, 10, 1);            /* (EUCLID: a new GRIII starts in MAPS, 11.15) */
        at = nev, run(0.5);
        ok("GRIII: stopped, it plays nothing", count_ons(at, -1) == 0, seen(at));
        at = nev;
        w_play(1), run(1.98);                           /* one bar at 120 */
        k = count_ons(at, 36), s = count_ons(at, 38), h = count_ons(at, 42);
        snprintf(d, sizeof d, "kick %d snare %d hat %d", k, s, h);
        ok("GRIII: each voice its share of sixteen steps (8, 5 and 11 in a bar)", k == 8 && s == 5 && h == 11, d);
        w_play(0), run(0.1);
        ok("GRIII: stopped, nothing left sounding", sounding(at) == 0, seen(at));
        SETV(0, 0, 8, 64);                              /* DROP at its fourth stage: all but the hats gone */
        at = nev;
        w_play(1), run(1.98), w_play(0), run(0.1);
        snprintf(d, sizeof d, "kick %d snare %d hat %d perc %d", count_ons(at, 36), count_ons(at, 38), count_ons(at, 42), count_ons(at, 37));
        ok("GRIII: DROP fades the groups out in turn", count_ons(at, 36) == 0 && count_ons(at, 38) == 0 && count_ons(at, 37) == 0 && count_ons(at, 42) == 0, d);
        SETV(0, 0, 8, 80);                              /* the last stage: the hats back */
        at = nev;
        w_play(1), run(1.98), w_play(0), run(0.1);
        snprintf(d, sizeof d, "kick %d hat %d", count_ons(at, 36), count_ons(at, 42));
        ok("GRIII: DROP's last stage brings the hats back", count_ons(at, 36) == 0 && count_ons(at, 42) > 0, d);
    }

    /* ---- GRIII's MAPS engine (docs/DEVICES-PLAN.md 11.6, 11.15): at three places on the square and three densities, a bar's
     * hits of each voice are the map's columns over 255 less the density, as core/griii_maps.h has them */
    {
        static const int place[3][2] = { { 0, 0 }, { 128, 128 }, { 255, 255 } }, dens[3] = { 64, 128, 200 }, note[4] = { 36, 38, 42, 37 }, layer[4] = { 0, 1, 2, 2 };
        int pl, dn, vc, bad = 0, total = 0;
        char why[200] = "";
        for (pl = 0; pl < 3; pl++)
            for (dn = 0; dn < 3; dn++) {
                int at, want[4] = { 0 }, c;
                fresh();
                ADD(0, MZ_GRIII);
                SETV(0, 0, 11, place[pl][0]), SETV(0, 0, 12, place[pl][1]);
                for (vc = 0; vc < 4; vc++)
                    SETV(0, 0, vc, dens[dn]);
                for (vc = 0; vc < 4; vc++)                  /* (the spec's blend of the four nearest maps, on its own) */
                    for (c = 0; c < 32; c++) {
                        const float fx = place[pl][0] / 255.0f * 4.0f, fy = place[pl][1] / 255.0f * 4.0f;
                        const int x0 = fx >= 4 ? 3 : (int)fx, y0 = fy >= 4 ? 3 : (int)fy;
                        const float ax = fx - x0, ay = fy - y0;
                        const float a = GR_MAPS[y0 * 5 + x0][layer[vc]][c], b2 = GR_MAPS[y0 * 5 + x0 + 1][layer[vc]][c], d2 = GR_MAPS[(y0 + 1) * 5 + x0][layer[vc]][c], e = GR_MAPS[(y0 + 1) * 5 + x0 + 1][layer[vc]][c];
                        if ((a + (b2 - a) * ax) * (1 - ay) + (d2 + (e - d2) * ax) * ay > 255 - dens[dn])
                            want[vc]++;
                    }
                at = nev;
                w_play(1), run(1.98), w_play(0), run(0.1);  /* one bar at 120: 32 thirty-seconds */
                for (vc = 0; vc < 4; vc++) {
                    const int got = count_ons(at, note[vc]);
                    total++;
                    if (got != want[vc]) {
                        bad++;
                        if (strlen(why) < 150)
                            snprintf(why + strlen(why), sizeof why - strlen(why), "X%d Y%d D%d voice %d: %d of %d; ", place[pl][0], place[pl][1], dens[dn], vc + 1, got, want[vc]);
                    }
                }
            }
        snprintf(d, sizeof d, "%d of %d voice-bars as the table has them %s", total - bad, total, why);
        ok("GRIII MAPS: at three places and three densities each voice plays the map's columns over the threshold (11.15)", bad == 0, d);
    }

    /* ---- the second reader's findings on group 5 (docs/M0-AUDIT.md 145) */
    fresh();
    {
        int at, i, ok1 = 1;
        uint8_t z[FD_ZVIEW];
        ADD(0, MZ_CROOT), SETV(0, 0, 9, 1), SETV(0, 0, 12, 2);     /* STRUM, ORDER UP DOWN */
        at = nev, PAD(0, 60, 100), run(0.3), PAD(0, 60, 0), run(0.05);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("CHORALROOT STRUM UP DOWN: the first strum goes up, each note once", !strcmp(ons(at), "60 64 67"), d);
        at = nev, PAD(0, 60, 100), run(0.3), PAD(0, 60, 0), run(0.05);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("CHORALROOT STRUM UP DOWN: the next goes down", !strcmp(ons(at), "67 64 60"), d);
        SETV(0, 0, 12, 3);                              /* DOWN UP (two strums since: back where it began): the first down */
        at = nev, PAD(0, 60, 100), run(0.3), PAD(0, 60, 0), run(0.05);
        snprintf(d, sizeof d, "%s", ons(at));
        ok("CHORALROOT STRUM DOWN UP: the first strum goes down", !strcmp(ons(at), "67 64 60"), d);
        SETV(0, 0, 12, 0), SETV(0, 0, 9, 3), BLOB(0, 0, 6, 1);    /* ARP with HOLD: it goes on after the root is let go */
        key(0, 60), run(0.5);
        at = nev, run(0.6);
        snprintf(d, sizeof d, "%d while held", count_ons(at, -1));
        ok("CHORALROOT ARP HOLD: the arp goes on with no key down", count_ons(at, -1) > 0, d);
        BLOB(0, 0, 6, 0), run(0.05);                    /* HOLD let go: it ends */
        at = nev, run(0.8);
        snprintf(d, sizeof d, "%s", seen(at));
        ok("CHORALROOT ARP HOLD: HOLD let go with no root down ends the arp", count_ons(at, -1) == 0, d);
        SETV(0, 0, 2, 4);                               /* BASS at the root itself, which the arp lands on */
        at = nev;
        PAD(0, 60, 100), run(0.45);                     /* past the first step's gate, before the fourth step */
        for (i = at; i < nev; i++)                      /* the last word on 60 (an arp step on it strikes it anew): it is on */
            if (((EV[i].st & 0xF0) == 0x80 || (EV[i].st & 0xF0) == 0x90) && EV[i].d1 == 60)
                ok1 = (EV[i].st & 0xF0) == 0x90 && EV[i].d2;
        snprintf(d, sizeof d, "%s", seen(at));
        ok("CHORALROOT: a BASS the arp lands on is held while the root is", ok1, d);
        PAD(0, 60, 0), run(0.3);
        ok("CHORALROOT: and ends with it", sounding(at) == 0, seen(at));
        (void)z;
    }
    fresh();
    {
        int at, n, p;
        uint8_t z[FD_ZVIEW];
        ADD(0, MZ_RAKE), SETV(0, 0, 1, 2), SETV(0, 0, 2, 4);      /* UP DOWN over four octaves: more places than the ring holds */
        for (p = 40; p < 56; p++)
            PAD(0, p, 100);
        run(0.05);
        BLOB(0, 0, 1, 3000), BLOB(0, 0, 0, 1), run(0.5);
        n = z_view(0, 0, z) ? z[0] : -1;
        snprintf(d, sizeof d, "%d places", n);
        ok("RAKE: sixteen keys over four octaves stay within the ring (no writing past it)", n > 0 && n <= 32, d);
        BLOB(0, 0, 2, 1);
        for (p = 40; p < 56; p++)
            PAD(0, p, 0);
        run(0.05);
        SETV(0, 0, 5, 0);                               /* LATCH off: the chord is what is held */
        for (p = 40; p < 55; p++)                       /* fifteen keys, one struck again (sixteen held, fifteen in the chord), then a seventeenth */
            PAD(0, p, 100);
        PAD(0, 40, 100), PAD(0, 55, 100), run(0.05);
        PAD(0, 40, 0);
        for (p = 40; p < 56; p++)
            PAD(0, p, 0);
        run(0.05);
        n = z_view(0, 0, z) ? z[0] : -1;
        snprintf(d, sizeof d, "%d places left", n);
        ok("RAKE: LATCH off, a seventeenth key held and let go leaves nothing on the ring", n == 0, d);
        at = nev;
        BLOB(0, 0, 1, 3000), BLOB(0, 0, 0, 2), run(0.5);
        ok("RAKE: and a push then plays nothing", count_ons(at, -1) == 0, seen(at));
    }
    fresh();
    {
        int at, k;
        ADD(0, MZ_GRIII), SETV(0, 0, 10, 1);            /* (EUCLID: a new GRIII starts in MAPS, 11.15) */
        BLOB(0, 0, 0, 8);                               /* the kick at its fastest RATE */
        w_play(1), run(1.98);
        BLOB(0, 0, 0, 3);                               /* then back to 1/16 */
        at = nev, run(1.98);
        k = count_ons(at, 36);
        snprintf(d, sizeof d, "kick %d in the bar after", k);
        ok("GRIII: after a RATE change from fast to slow the voice goes on at once", k == 8, d);
        w_play(0), run(0.1);
    }

    /* ---- the lead's review of groups 1 and 2 (docs/M0-AUDIT.md 146) */
#define AZ_PWR_T 6                                      /* (core/midifx.c's AZ_PWR and AZ_CHORD, a mod step's kinds) */
#define AZ_CHORD_T 7
    fresh();
    {
        int at, m;
        for (m = 0; m < 2; m++) {                       /* HOLD to ON, then HOLD to ONCE, with no key down */
            fresh();
            ADD(0, MZ_REPEAT), SETV(0, 0, 0, 3), SETV(0, 0, 3, 16);
            PAD(0, 60 + m, 100), run(0.02), PAD(0, 60 + m, 0), run(0.6);
            at = nev, run(0.5);
            snprintf(d, sizeof d, "%d strikes", count_ons(at, -1));
            ok(m ? "REPEAT HOLD: it goes on with no key down (before ONCE)" : "REPEAT HOLD: it goes on with no key down", count_ons(at, -1) > 0, d);
            SETV(0, 0, 0, m ? 2 : 0), run(0.05);
            at = nev, run(1.0);
            snprintf(d, sizeof d, "%d strikes after", count_ons(at, -1));
            ok(m ? "REPEAT from HOLD to ONCE with no key down: it stops" : "REPEAT from HOLD to ON with no key down: it stops", count_ons(at, -1) == 0 && sounding(0) == 0, d);
        }
    }
    fresh();
    {
        int at, pat;
        static const char *const want[2] = { "71 67 71 64 71 60", "71 67 71 64 71 60 71 64" };
        for (pat = 0; pat < 2; pat++) {
            fresh();
            ADD(0, MZ_ARP), SETV(0, 0, 1, 9 + pat), SETV(0, 0, 3, 1);           /* HI-UP, HI-UP DOWN; one pass */
            at = nev;
            PAD(0, 60, 100), PAD(0, 64, 100), PAD(0, 67, 100), PAD(0, 71, 100), run(2.05);
            PAD(0, 60, 0), PAD(0, 64, 0), PAD(0, 67, 0), PAD(0, 71, 0), run(0.3);
            snprintf(d, sizeof d, "%s", ons(at));
            ok(pat ? "ARP HI-UP DOWN over C E G B: BGBEBCBE, as the plan has it" : "ARP HI-UP over C E G B: BGBEBC, as the plan has it", !strncmp(ons(at), want[pat], strlen(want[pat])), d);
        }
    }
    fresh();
    {
        int at, k, i, bad;
        for (k = 0; k < 2; k++) {                       /* a mod pattern of CHORD steps, then of PWR CHORD steps; two passes, OCT DIST 7 */
            fresh();
            ADD(0, MZ_ARP), SETV(0, 0, 3, 2), SETV(0, 0, 4, 7), SETV(0, 0, 11, 1), BLOB(0, 0, 0, k ? AZ_PWR_T : AZ_CHORD_T);
            at = nev;
            PAD(0, 60, 100), PAD(0, 64, 100), run(1.3), PAD(0, 60, 0), PAD(0, 64, 0), run(0.3);
            bad = 0;
            for (i = at; i < nev; i++)
                bad |= (EV[i].st & 0xF0) == 0x90 && EV[i].d2 && (EV[i].d1 == 72 || EV[i].d1 == 76);
            snprintf(d, sizeof d, "%s", ons(at));
            ok(k ? "ARP PWR CHORD steps: the second pass OCT DIST up (7), not an octave" : "ARP CHORD steps: the second pass OCT DIST up (7), not an octave", !bad && count_ons(at, 67) > 0 && count_ons(at, 71) > 0, d);
        }
    }

    /* ---- RAKE, review G (153) */
    {
        uint8_t z[FD_ZVIEW];
        char ring[300];
        int at, n, i, p, st;
#define RING() do { int q_ = 0; ring[0] = 0; n = z_view(0, 0, z) ? z[0] : -1; \
        for (i = 0; i < n && i < 28; i++) q_ += snprintf(ring + q_, sizeof ring - (size_t)q_, "%s%d", q_ ? " " : "", z[4 + i]); } while (0)
        fresh();
        ADD(0, MZ_RAKE);
        PAD(0, 60, 100), PAD(0, 64, 100), PAD(0, 67, 100), run(0.05);
        SETV(0, 0, 2, 3), SETV(0, 0, 1, 1), run(0.05);  /* RANGE 3, STYLE DOWN, the keys still held */
        RING();
        ok("RAKE: STYLE and RANGE change the ring at once, not at the next key", !strcmp(ring, "91 88 84 79 76 72 67 64 60"), ring);
        PAD(0, 60, 0), PAD(0, 64, 0), PAD(0, 67, 0), run(0.05);
        SETV(0, 0, 5, 0), run(0.05);                    /* LATCH off with no key down */
        RING();
        at = nev, BLOB(0, 0, 1, 2000), BLOB(0, 0, 0, 1), run(1.0);
        snprintf(d, sizeof d, "%d places; a push sounds %d", n, count_ons(at, -1));
        ok("RAKE: LATCH off with no key down empties the ring", n == 0 && count_ons(at, -1) == 0, d);
        BLOB(0, 0, 2, 1), run(0.05);
        PAD(0, 60, 100), PAD(0, 64, 100), run(0.05);   /* two keys held across Play and Stop */
        w_play(1), run(0.1), w_play(0), run(0.1);
        RING();
        snprintf(d, sizeof d, "[%s]", ring);
        ok("RAKE: the transport's Stop keeps the ring of the keys still held", !strcmp(ring, "88 84 76 72 64 60"), d);
        PAD(0, 60, 0), PAD(0, 64, 0), run(0.05);
        RING();
        snprintf(d, sizeof d, "%d places", n);
        ok("RAKE: and their letting go after it empties it (LATCH off)", n == 0, d);

        fresh();
        ADD(0, MZ_RAKE), SETV(0, 0, 1, 13), SETV(0, 0, 2, 1);      /* CHORD, one octave: six keys at one place */
        for (p = 0; p < 6; p++)
            PAD(0, 60 + 2 * p, 100);
        run(0.05);
        at = nev, BLOB(0, 0, 1, 3000), BLOB(0, 0, 0, 1), run(1.0), BLOB(0, 0, 2, 1), run(1.0);
        for (p = 0, i = 0; p < 6; p++)
            i += count_ons(at, 60 + 2 * p) > 0;
        snprintf(d, sizeof d, "%s", ons(at));
        ok("RAKE CHORD: the place sounds every key of the chord, not four", i == 6, d);

        fresh();
        ADD(0, MZ_RAKE), SETV(0, 0, 2, 4);              /* keys near the top over four octaves */
        PAD(0, 110, 100), PAD(0, 115, 100), run(0.05);
        RING();
        ok("RAKE: notes past 127 are left off the ring, not 127 again", !strcmp(ring, "110 115 122 127"), ring);

        for (st = 8; st <= 10; st++) {                  /* the arp's orders: CON & DIV, PINKY UP, PINKY UP DOWN */
            static const char *const want[3] = { "60 71 64 67 64 71", "71 67 71 64 71 60", "71 67 71 64 71 60 71 64" };
            fresh();
            ADD(0, MZ_RAKE), SETV(0, 0, 1, (float)st), SETV(0, 0, 2, 1);
            PAD(0, 60, 100), PAD(0, 64, 100), PAD(0, 67, 100), PAD(0, 71, 100), run(0.05);
            RING();
            snprintf(d, sizeof d, "STYLE %d: [%s], the arp's [%s]", st, ring, want[st - 8]);
            ok("RAKE: STYLE 8 to 10 go round in the arp's order", !strcmp(ring, want[st - 8]), d);
        }

        fresh();                                        /* QUANTIZE 1/16 at 100 %: twelve places at 4.7 turns a second, many a cell */
        ADD(0, MZ_RAKE), SETV(0, 0, 9, 2), SETV(0, 0, 10, 1.0f), SETV(0, 0, 2, 4), SETV(0, 0, 3, 0);
        PAD(0, 60, 100), PAD(0, 64, 100), PAD(0, 67, 100), run(0.05);
        w_play(1), run(0.01);
        at = nev, BLOB(0, 0, 1, 4700), BLOB(0, 0, 0, 1), run(1.0);
        n = count_ons(at, -1);
        snprintf(d, sizeof d, "%d notes in eight sixteenths: %s", n, ons(at));
        ok("RAKE QUANTIZE: the notes in one cell become one", n >= 7 && n <= 9, d);
        w_play(0), run(0.1);
#undef RING
    }

    /* ---- GRIII, review G (153) */
    fresh();
    {
        uint8_t z[FD_ZVIEW];
        uint32_t a;
        int at, i;
        ADD(0, MZ_GRIII), SETV(0, 0, 10, 1), SETV(0, 0, 8, 72);            /* DROP in its fifth stage: the hats fading back in */
        at = nev;
        w_play(1), run(7.98), w_play(0), run(0.1);
        snprintf(d, sizeof d, "DROP 72, four bars: kick %d snare %d hat %d perc %d", count_ons(at, 36), count_ons(at, 38), count_ons(at, 42), count_ons(at, 37));
        ok("GRIII: DROP's fifth stage fades the hats back in, not silence", count_ons(at, 42) > 0 && count_ons(at, 36) == 0 && count_ons(at, 38) == 0 && count_ons(at, 37) == 0, d);
        fresh();
        ADD(0, MZ_GRIII), SETV(0, 0, 10, 1);            /* (EUCLID: a new GRIII starts in MAPS, 11.15) */
        BLOB(0, 0, 32, 1), BLOB(0, 0, 32 + 4, 255), BLOB(0, 0, 32 + 5, 0), BLOB(0, 0, 32 + 6, 16);     /* scene B: the kick on every step */
        for (i = 1; i < 4; i++)
            BLOB(0, 0, 32 + 4 + 3 * i, 0), BLOB(0, 0, 32 + 5 + 3 * i, 0), BLOB(0, 0, 32 + 6 + 3 * i, 16);
        SETV(0, 0, 9, 1.0f), run(0.05);                 /* SCENE at B, the transport stopped */
        z_view(0, 0, z), memcpy(&a, z, 4);
        snprintf(d, sizeof d, "the kick's ring shown stopped: %08x (%d hits)", (unsigned)a, __builtin_popcount(a));
        ok("GRIII: stopped, its rings are shown as SCENE will play them", a == 0xffffu, d);
    }

    /* ---- CHORALROOT, review G (153) */
    fresh();
    {
        uint8_t z[FD_ZVIEW];
        int at, n1, i, inr = 1;
        ADD(0, MZ_CROOT), SETV(0, 0, 5, 2);             /* FREE, LOCK on (its first) */
        PAD(0, 60, 100), run(0.1), PAD(0, 60, 0), run(0.1);
        at = nev;
        BLOB(0, 0, 0, 2), BLOB(0, 0, 1, 1), run(0.2);   /* MIN clicked with no root down: it stays down */
        n1 = sounding(at);
        run(1.0);
        snprintf(d, sizeof d, "sounding %d at first, %d a second later: %s", n1, sounding(at), seen(at));
        ok("CHORALROOT FREE with LOCK: a clicked key's chord sounds a beat, then ends", n1 == 3 && sounding(at) == 0, d);
        SETV(0, 0, 5, 0), BLOB(0, 0, 0, 0), run(0.1);

        SETV(0, 0, 9, 2), SETV(0, 0, 10, 1.0f), BLOB(0, 0, 2, 0), BLOB(0, 0, 0, 4);    /* SLOP, RATE 500 ms, AMOUNT 0; MAJ */
        at = nev, PAD(0, 60, 100), run(0.1);
        snprintf(d, sizeof d, "in the first 100 ms: %s", ons(at));
        ok("CHORALROOT SLOP: the first note at once, as STRUM's", count_ons(at, 60) == 1 && count_ons(at, -1) == 1, d);
        PAD(0, 60, 0), run(0.2);

        SETV(0, 0, 9, 1), SETV(0, 0, 13, 4), SETV(0, 0, 10, 0);       /* STRUM, RANGE 4, RATE 5 ms: MAJ 6 M7 MAJ7 9 is 28 notes */
        BLOB(0, 0, 0, 4 | 0xF0);
        at = nev, PAD(0, 36, 100), run(1.0);
        snprintf(d, sizeof d, "%d of 28 begun, %d sounding", count_ons(at, -1), sounding(at));
        ok("CHORALROOT: a strum of 28 notes plays all 28", count_ons(at, -1) == 28 && sounding(at) == 28, d);
        PAD(0, 36, 0), run(0.2);

        SETV(0, 0, 9, 0), SETV(0, 0, 13, 1), SETV(0, 0, 7, 1), BLOB(0, 0, 0, 4 | 16);   /* ADD NOTE, 6TH OCTAVE UP; MAJ 6 */
        at = nev, PAD(0, 60, 100), run(0.1);
        BLOB(0, 0, 0, 4 | 16 | 32), run(0.1);         /* M7 added: the sixth goes up an octave */
        snprintf(d, sizeof d, "%s; %d sounding (60 64 67 70 81)", seen(at), sounding(at));
        ok("CHORALROOT ADD NOTE: a sixth that moves up ends where it was", sounding(at) == 5 && count_ons(at, 81) == 1, d);
        PAD(0, 60, 0), run(0.2);

        BLOB(0, 0, 0, 4), SETV(0, 0, 7, 0), SETV(0, 0, 1, -12);       /* VOICING -12 on the lowest root */
        at = nev, PAD(0, 0, 100), run(0.1);
        z_view(0, 0, z);
        for (i = 0; i < z[0]; i++)
            inr &= z[1 + i] <= 127;
        snprintf(d, sizeof d, "played [%s], %d shown", ons(at), z[0]);
        ok("CHORALROOT VOICING: never below 0 (the chord plays, and is shown in range)", count_ons(at, -1) == 3 && inr && z[0] == 3, d);
        PAD(0, 0, 0), run(0.2);
    }

    {   /* CHORALROOT's chord names: one rule on the Move and in the page (web/test.mjs has the same table) (review G, 153) */
        static const struct { int keys, root, kind; const char *want; } N[] = {
            { 4, 60, 2, "CMAJ" },
            { 36, 60, 2, "C7" },
            { 34, 57, 1, "AMIN7" },
            { 68, 65, 2, "FMAJ7" },
            { 9, 62, 4, "D5" },
            { 148, 67, 2, "G69" },
            { 0, 61, -1, "C#" },
            { 18, 64, 1, "EMIN6" },
            { 12, 60, 5, "CAUG" },
            { 0, 71, 0, "BDIM" } };
        char nm[24], bad[200] = "";
        int i, good = 1;
        for (i = 0; i < (int)(sizeof N / sizeof N[0]); i++) {
            z_chord_name(N[i].keys, N[i].root, N[i].kind, nm, sizeof nm);
            if (strcmp(nm, N[i].want))
                good = 0, snprintf(bad + strlen(bad), sizeof bad - strlen(bad), " %s for %s", nm, N[i].want);
        }
        ok("CHORALROOT: chord names by the shared rule (MAJ off under an extension, 7, MAJ7)", good, bad);
    }
    fresh();                                            /* three CHORALROOTs over four octaves, and a host that takes nothing meanwhile: far more notes than MIDI out's queue holds (review G, 153; 809) */
    {
        const long was = (long)Q.dropped;
        int i, k;
        for (i = 0; i < 3; i++)
            ADD(0, MZ_CROOT), SETV(0, i, 13, 4);
        for (k = 0; k < 12; k++) {
            for (i = 0; i < 4; i++)
                PAD(0, 48 + 3 * i + k % 3, 100);
            for (i = 0; i < 4 * (1 + k % 4); i++)
                w_render(128);
            for (i = 0; i < 4; i++)
                PAD(0, 48 + 3 * i + k % 3, 0);
            for (i = 0; i < 7; i++)
                w_render(128);
        }
        run(1.0);
        snprintf(d, sizeof d, "%ld notes the queue had no room for; %ld ends sent for notes that never began", (long)Q.dropped - was, unbegun);
        ok("MIDI out: a note dropped in a flood sends no end either", (long)Q.dropped > was && unbegun == 0, d);
    }
    fresh();                                            /* CHORALROOT into two HARMONIZEs, eight keys at once and let go at once: every note out ends */
    {
        const long was = (long)Q.dropped;
        int i, k, p, left = 0;
        ADD(0, MZ_CROOT), SETV(0, 0, 13, 4), ADD(0, MZ_HARMONIZE), ADD(0, MZ_HARMONIZE);
        take_max = 0;                                   /* (a host that has not taken them yet: the queue full of their beginnings) */
        for (k = 0; k < 6; k++) {
            for (i = 0; i < 8; i++)
                PAD(0, 40 + 5 * i + k, 100);
            run(0.006);                                 /* let go a block later: the queue still full of their beginnings */
            for (i = 0; i < 8; i++)
                PAD(0, 40 + 5 * i + k, 0);
            run(0.05);
        }
        run(1.0);
        take_max = 1 << 30, run(0.1);
        for (i = 0; i < 16; i++)
            for (p = 0; p < 128; p++)
                left += tally[i][p];
        snprintf(d, sizeof d, "%ld dropped in the flood; %d notes left on at MIDI out, %ld ends for notes never begun", (long)Q.dropped - was, left, unbegun);
        ok("MIDI out: a flood leaves no note on", (long)Q.dropped > was && left == 0 && unbegun == 0, d);
    }

    {
        const char *doc = fd_cmd_doc(FC_MIDI_FX);
        char k[24];
        int i, all = 1, miss = 0;
        for (i = 1; i < MZ_N; i++) {                    /* "7 ARP", "14 GRIII": each kind by its number and name */
            snprintf(k, sizeof k, "%d %s", i, FD_MFX_NAME[i]);
            if (!doc || !strstr(doc, k))
                all = 0, miss = miss ? miss : i;
        }
        snprintf(d, sizeof d, "first missing: %d", miss);
        ok("MIDI_FX's words name every kind there is", all, d);
    }

    item_ends();
    who_holds();

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
