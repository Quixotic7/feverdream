/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of devices as things with state of their own (docs/M0-AUDIT.md 22): an effect's sound goes with the device
 * wherever it is moved, two of a kind are two, the delay and the reverb work in a track's chain, a large effect's
 * memory comes from another thread and the sound passes until it has, and what is let go is given back.
 * No sound card: every check plays into memory and measures what came out. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "device.h"
#include "view.h"

static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static int C(int op, int t, int c, int a, int b, int d, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, d, v };
    fd_reply r;
    return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000;
}
static int CP(int op, int t, int pad, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, FD_CF_CONT, 0, (int16_t)t, -1, -1, (int16_t)pad, a, b, dd, v };
    fd_reply r;
    return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000;
}
/* a value of the effect at a place of track t; step under 0: the value itself, else a lock on that step of clip 0 */
static void val(int t, int place, int id, float v, int step)
{
    const fd_cmd k = { FC_PARAM_SET, 0, 0, (int16_t)t, (int16_t)(step < 0 ? -1 : 0), -1, -1, id, step < 0 ? -1 : step, (int32_t)P.t[t].id_ins[place], v };
    fd_cmd_apply(&k, 0, 0, 0);
}

#define NOUT (44100 * 30)
static float OUT[NOUT];
static long nout;
static void rec(double seconds)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    for (i = 0; i < blocks && nout + 128 <= NOUT; i++) {
        memcpy(OUT + nout, w_render(128), sizeof(float) * 128);
        nout += 128;
    }
}
static float peak(long a, long b)
{
    float p = 0;
    long i;
    for (i = a < 0 ? 0 : a; i < b && i < nout; i++)
        if (fabsf(OUT[i]) > p)
            p = fabsf(OUT[i]);
    return p;
}
static int cmpd(const void *a, const void *b) { return *(const double *)a < *(const double *)b ? -1 : *(const double *)a > *(const double *)b; }
/* the middle length of a wave, in frames: from one upward crossing of nothing to the next */
static double period(long a, long b)
{
    static double d[20000];
    double last = -1;
    int n = 0;
    long i;
    for (i = a + 1; i < b && i < nout && n < 20000; i++)
        if (OUT[i - 1] < 0 && OUT[i] >= 0) {
            const double at = (double)i - (double)OUT[i] / (double)(OUT[i] - OUT[i - 1]);
            if (last >= 0)
                d[n++] = at - last;
            last = at;
        }
    if (!n)
        return 0;
    qsort(d, (size_t)n, sizeof d[0], cmpd);
    return d[n / 2];
}
/* a value of track t's instrument; step under 0: the value itself, else a lock on that step of clip 0 */
static void ival(int t, int id, float v, int step)
{
    const fd_cmd k = { FC_PARAM_SET, 0, 0, (int16_t)t, (int16_t)(step < 0 ? -1 : 0), -1, -1, id, step < 0 ? -1 : step, (int32_t)P.t[t].id_src, v };
    fd_cmd_apply(&k, 0, 0, 0);
}
static int onsets(long a, long b, float thr, int gap, long *out, int max)
{
    long i, quiet = gap;
    int n = 0;
    for (i = a; i < b && i < nout && n < max; i++) {
        if (fabsf(OUT[i]) > thr) {
            if (quiet >= gap)
                out[n++] = i;
            quiet = 0;
        } else
            quiet++;
    }
    return n;
}
#define HIT 49                  /* the kit's fourteenth pad: the clave, short and sharp */
/* a new project, quiet enough to stay under the ceiling, the kit striking the clave on the first step of each bar */
static void fresh(void)
{
    w_init();
    C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
    C(FC_MASTER, -1, -1, 0, 0, 0, 0.5f);
    C(FC_TEMPO, -1, -1, 0, 0, 0, 120);
    C(FC_NOTE_TOGGLE, 0, 0, 0, HIT, 0, 0);
    nout = 0;
}
/* A note or a lock entered while nothing plays is sounded once, to be heard. That is let ring out first, so that what
 * is measured is the clip playing and nothing else. */
static void go(void)
{
    int i;
    for (i = 0; i < 344 * 3; i++)
        w_render(128);
    nout = 0;
    K(FC_LAUNCH, 0, 0, -1, 0, 0, 0, 0), w_play(1);
}
static void delay_at(int t, int time, float fb, float mix)
{
    const int at = C(FC_INSERT_ADD, t, -1, -1, IN_DELAY, 0, 0);
    val(t, at, 0, (float)time, -1), val(t, at, 1, fb, -1), val(t, at, 3, 0, -1), val(t, at, 4, m_dw_of_mix(IN_DELAY, mix), -1);     /* (mix as the old MIX: its DRY/WET with the same balance, 233) */
}

/* a device described inside this program, to try what the engine says to descriptions that will not do, and a large one */
typedef struct { float buf[70000]; int w; } big_t;
static void big_run(void *state, const float *v, const fd_fxctx *x, float *l, float *r, int n)
{
    big_t *z = state;
    int i;
    (void)x;
    for (i = 0; i < n; i++) {
        const float was = z->buf[z->w];
        z->buf[z->w] = l[i], z->w = (z->w + 1) % 70000;
        l[i] += was * v[0], r[i] += was * v[0];
    }
}
static const fd_fxclass BIG = { 0, sizeof(big_t), big_run, 0 };
static const fd_valdesc BIGV[1] = { { 0, "Amount", "AMOUNT", FD_V_CONT, 0, 100, 0.5f, FD_C_LIN, FD_U_PCT, 0 } };
/* a command that carries text: a preset's or a kit's. Returns what it gave, or -1000 with why in g_why */
static char g_why[64];
static int T(int op, int t, int a, const char *text)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, -1, -1, -1, a, 0, 0, 0 };
    fd_reply r;
    const int done = fd_cmd_apply(&k, text, (int)strlen(text), &r);
    snprintf(g_why, sizeof g_why, "%s", r.err);
    return done ? r.result : -1000;
}
static int TB(int op, int t, int b, const char *text)    /* a kit or a preset loaded with b: 1 a chain, its effects in place of the track's (docs/M0-AUDIT.md 138, 139) */
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, -1, -1, -1, -1, b, 0, 0 };
    fd_reply r;
    const int done = fd_cmd_apply(&k, text, (int)strlen(text), &r);
    snprintf(g_why, sizeof g_why, "%s", r.err);
    return done ? r.result : -1000;
}
static int g_loaded;
static char g_log[600];
static void logline(const char *s) { snprintf(g_log + strlen(g_log), sizeof g_log - strlen(g_log), "%s; ", s); }

/* an instrument from outside that reads how hard the pads are pressed (docs/M0-AUDIT.md 594) */
static float g_presst[4];
static int g_pressn;
static void pr_on(void *st, const fd_inctx *x, const fd_noteon *n) { (void)x, (void)n, *(int *)st = 1; }
static void pr_off(void *st, const fd_inctx *x, int pitch) { (void)x, (void)pitch, *(int *)st = 0; }
static void pr_all(void *st) { *(int *)st = 0; }
static int pr_render(void *st, const fd_inctx *x, float *l, float *r, int n) { (void)l, (void)r, (void)n; g_presst[0] = x->press, g_pressn++; return *(int *)st; }

int main(void)
{
    static float dry[44100 * 2];
    char d[240];
    long on[16];
    float pk;
    int n, i, base;

    g_loaded = fd_devices_load("build/devices", logline);      /* devices from outside: the example, built as a library by itself */

    /* ---- the sound alone, to compare with */
    fresh();
    base = x_states();
    go();
    rec(2);
    memcpy(dry, OUT, sizeof dry);
    pk = peak(0, nout);
    n = onsets(0, nout, pk * 0.2f, 3000, on, 16);
    snprintf(d, sizeof d, "%d strike in two seconds, level %.3f; %d effects hold state in a new project (the two returns)", n, pk, base);
    ok("the kit alone: one strike a bar", n == 1 && pk > 0.02f && base == 2, d);

    /* ---- the delay in a track's chain */
    fresh();
    delay_at(0, 6, 0, 1);                               /* a quarter note: 22050 frames at 120 */
    go();
    rec(2);
    n = onsets(0, nout, pk * 0.2f, 3000, on, 16);
    snprintf(d, sizeof d, "%d sounds; the echo %ld frames after the strike (22050 is a quarter note at 120)", n, n > 1 ? on[1] - on[0] : -1);
    ok("a delay in a track's chain echoes in time", n == 2 && labs(on[1] - on[0] - 22050) <= 2 && x_states() == base + 1, d);

    fresh();
    delay_at(0, 6, 0.6f, 0);
    go();
    rec(2);
    for (i = 0, n = 0; i < 44100 * 2; i++)
        n += OUT[i] != dry[i];
    snprintf(d, sizeof d, "%d of 88200 frames differ from the sound without it", n);
    ok("with its MIX at nothing a delay leaves the sound exactly as it was", n == 0, d);

    /* ---- the reverb in a track's chain */
    fresh();
    val(0, C(FC_INSERT_ADD, 0, -1, -1, IN_REVERB, 0, 0), 4, 0.8f, -1);
    go();
    rec(2);
    {
        float tail = peak(30000, 60000), was;
        nout = 44100 * 2, memcpy(OUT, dry, sizeof dry), was = peak(30000, 60000);
        snprintf(d, sizeof d, "level %.5f from 0.7 to 1.4 seconds after the strike; %.5f without it", tail, was);
        ok("a reverb in a track's chain rings on after the sound", tail > 0.001f && was < tail * 0.1f, d);
    }
    fresh();
    val(0, C(FC_INSERT_ADD, 0, -1, -1, IN_REVERB, 0, 0), 4, 0, -1);
    go();
    rec(2);
    for (i = 0, n = 0; i < 44100 * 2; i++)
        n += OUT[i] != dry[i];
    snprintf(d, sizeof d, "%d of 88200 frames differ", n);
    ok("with its MIX at nothing a reverb leaves the sound exactly as it was", n == 0, d);

    /* ---- two of a kind are two */
    fresh();
    delay_at(0, 4, 0, 0.8f);                            /* an eighth: 11025 (MIX 80: DRY/WET 50, the strike and each echo alike: 233) */
    delay_at(0, 6, 0, 0.8f);                            /* a quarter: 22050 */
    go();
    rec(1.9);
    n = onsets(0, nout, pk * 0.2f, 3000, on, 16);
    snprintf(d, sizeof d, "%d sounds, at %ld, %ld, %ld and %ld frames after the strike", n, n > 0 ? 0L : -1, n > 1 ? on[1] - on[0] : -1, n > 2 ? on[2] - on[0] : -1, n > 3 ? on[3] - on[0] : -1);
    ok("two delays in one chain are two: the strike, each one's echo, and the echo of the echo", n == 4 && labs(on[1] - on[0] - 11025) <= 2 && labs(on[2] - on[0] - 22050) <= 2 && labs(on[3] - on[0] - 33075) <= 2
       && x_states() == base + 2, d);

    /* ---- its sound goes with it when it is moved */
    {
        float stay, moved;
        fresh();
        delay_at(0, 6, 0.7f, 1);
        C(FC_INSERT_ADD, 0, -1, -1, IN_EQ, 0, 0);
        go();
        rec(0.7);                                       /* past the first echo */
        rec(1.2);
        stay = peak(44100 - 200, 44100 + 3000);         /* the second echo, with nothing moved */
        fresh();
        delay_at(0, 6, 0.7f, 1);
        C(FC_INSERT_ADD, 0, -1, -1, IN_EQ, 0, 0);
        go();
        rec(0.7);
        {
            const uint32_t id = P.t[0].id_ins[0];
            C(FC_INSERT_MOVE, 0, -1, 0, 1, 0, 0);       /* the delay goes past the equaliser */
            rec(1.2);
            moved = peak(44100 - 200, 44100 + 3000);
            snprintf(d, sizeof d, "the second echo is %.4f where it stayed and %.4f where it was moved; the device kept its id %u at place %d", stay, moved, (unsigned)id, P.t[0].id_ins[1] == id ? 2 : 0);
            ok("an effect moved in its chain keeps what was ringing in it", stay > 0.005f && moved > stay * 0.8f && moved < stay * 1.25f && P.t[0].id_ins[1] == id && P.t[0].ins[1] == IN_DELAY, d);
        }
    }

    /* ---- taken out, its state is given back; put back by undo, it works again */
    fresh();
    delay_at(0, 6, 0, 1);
    {
        const int with = x_states();
        int after, again;
        C(FC_INSERT_SET, 0, -1, 0, IN_NONE, 0, 0);
        w_render(128);
        after = x_states();
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        go();
        rec(2);
        again = x_states();
        n = onsets(0, nout, pk * 0.2f, 3000, on, 16);
        snprintf(d, sizeof d, "%d effects held state with it, %d once it was taken out, %d after undo; %d sounds, the echo %ld frames on", with, after, again, n, n > 1 ? on[1] - on[0] : -1);
        ok("an effect taken out gives its state back, and undo brings a working one back", with == base + 1 && after == base && again == base + 1 && n == 2 && labs(on[1] - on[0] - 22050) <= 2 && P.t[0].ins[0] == IN_DELAY, d);
    }
    fresh();
    for (i = 0; i < 300; i++) {
        C(FC_INSERT_ADD, i % FD_NT, -1, -1, i % 2 ? IN_DELAY : IN_REVERB, 0, 0);
        w_render(128);
        C(FC_INSERT_SET, i % FD_NT, -1, 0, IN_NONE, 0, 0);
        w_render(128);
    }
    snprintf(d, sizeof d, "%d effects hold state after it, as before it; nothing waits", x_states());
    ok("three hundred large effects put in and taken out leave nothing behind", x_states() == base && !x_waiting(), d);

    /* ---- a lock on one of its later values */
    fresh();
    C(FC_NOTE_TOGGLE, 0, 0, 8, HIT, 0, 0);              /* a second strike, half way through the bar */
    delay_at(0, 6, 0, 1);
    val(0, 0, 4, 0, 8);                                 /* on that step the delay's fifth value, MIX, is locked at nothing */
    go();
    rec(1.95);
    n = onsets(0, nout, pk * 0.2f, 3000, on, 16);
    snprintf(d, sizeof d, "%d sounds in the bar: at 0, %ld and %ld; none at 66150, where the second strike's echo would be", n, n > 1 ? on[1] : -1, n > 2 ? on[2] : -1);
    ok("a step can lock an effect's fifth value", n == 3 && labs(on[1] - FD_OUT_LATE - 22050) <= 40 && labs(on[2] - FD_OUT_LATE - 44100) <= 40 && P.t[0].clip[0].nl == 1, d);     /* (the way out is FD_OUT_LATE frames late) */

    /* ---- the file */
    {
        static fd_project a, b;
        size_t na = 0, nb = 0;
        char *ta, *tb;
        fresh();
        delay_at(2, 3, 0.31f, 0.42f);
        val(2, C(FC_INSERT_ADD, 2, -1, -1, IN_REVERB, 0, 0), 3, 0.77f, -1);
        a = P;
        ta = st_to_text(&a, &na);
        i = st_from_text(&b, ta, na);
        tb = st_to_text(&b, &nb);
        snprintf(d, sizeof d, "track 3 holds %s and %s; the delay's TIME %g, FEEDBACK %.2f, MIX %.2f; the reverb's PREDELAY %.2f", FD_INSERT_NAME[b.t[2].ins[0]], FD_INSERT_NAME[b.t[2].ins[1]],
                 (double)b.t[2].insp[0][0], (double)b.t[2].insp[0][1], (double)b.t[2].insp[0][4], (double)b.t[2].insp[1][3]);
        ok("a delay and a reverb in a chain are saved and opened with all five of their values", i && na == nb && !memcmp(ta, tb, na) && b.t[2].ins[0] == IN_DELAY && b.t[2].ins[1] == IN_REVERB
           && b.t[2].insp[0][0] == 3 && fabsf(b.t[2].insp[0][4] - m_dw_of_mix(IN_DELAY, 0.42f)) < 1e-4f && fabsf(b.t[2].insp[1][3] - 0.77f) < 1e-4f && b.t[2].id_ins[0] == a.t[2].id_ins[0], d);
        free(ta), free(tb);
    }

    /* ---- memory from another thread: the change is made, and the memory comes after */
    {
        fd_prep p;
        fd_reply r;
        int rounds = 0, first, firstwait;
        float through;
        fresh();
        go();
        for (i = 0; i < 6; i++) {                       /* six delays made as a host with two threads makes them: the change, with no memory ready but the one spare */
            const fd_cmd k = { FC_INSERT_ADD, 0, 0, (int16_t)i, -1, -1, -1, -1, IN_DELAY, 0, 0 };
            fd_cmd_prepare(&k, 0, 0, &p);
            fd_cmd_apply2(&k, 0, 0, &p, &r);
        }
        rec(0.01);
        first = x_states() - base, firstwait = x_waiting();
        through = peak(0, nout);
        while (x_waiting() && rounds < 20) {            /* the other thread's part, a turn at a time, the sound going on between */
            x_provide();
            rec(0.01);
            rounds++;
        }
        snprintf(d, sizeof d, "%d of the six had memory at the first block and %s waited; the sound passed meanwhile (level %.3f); all six had it after %d turns of the other thread", first, firstwait ? "the rest" : "none",
                 through, rounds);
        ok("a large effect whose memory has not come lets the sound pass, and takes its memory when it comes", first >= 1 && first < 6 && firstwait && through > 0.02f && rounds >= 1 && rounds <= 6 && x_states() == base + 6 && !x_waiting(), d);
    }

    /* ---- instruments: a track's synth is a device with its own voices (docs/M0-AUDIT.md 23) */
    {
        const int synths = d_states();
        uint32_t was, now;
        float sub, fm, back;
        int env_sub, env_fm, after;
        float lvl = 0;
        fresh();
        C(FC_NOTE_TOGGLE, 0, 0, 0, HIT, 0, 0);          /* the kit rests: only the synth on track 2 is heard */
        C(FC_NOTE_TOGGLE, 1, 0, 0, 48, 0, 0);
        C(FC_NOTE_SET, 1, 0, 0, 48, 100, 8);
        was = P.t[1].id_src;
        K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0);
        for (i = 0; i < 344 * 3; i++)
            w_render(128);
        nout = 0, w_play(1);
        rec(0.5);
        sub = peak(0, nout), env_sub = d_env(1, 1, &lvl);
        C(FC_ENGINE, 1, -1, EN_FM, 0, 0, 0);            /* another instrument on the track: another device */
        now = P.t[1].id_src, after = d_states();
        nout = 0;
        rec(2.2);                                       /* the bar comes round: the new one plays the note */
        fm = peak(44100 + 22050, nout), env_fm = d_env(1, 1, &lvl);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        nout = 0;
        rec(2.2);
        back = peak(44100 + 22050, nout);
        snprintf(d, sizeof d, "level %.3f as SUB, %.3f as FM, %.3f after undo; the device was %u, then %u, then %u again; %d instruments hold state throughout; SUB shows its envelope (%d), FM its own (%d)",
                 sub, fm, back, (unsigned)was, (unsigned)now, (unsigned)P.t[1].id_src, after, env_sub, env_fm);
        ok("a synth swapped for another is another device with its own voices, and undo brings the first back", sub > 0.01f && fm > 0.01f && back > 0.01f && now != was && P.t[1].id_src == was && P.t[1].engine == EN_SUB
           && after == synths && d_states() == synths && env_sub >= 0 && env_fm >= 0, d);     /* (every instrument shows its envelope now: docs/DEVICES-PLAN.md 7.2) */
    }
    {
        const int synths = (fresh(), d_states());
        int kit, again;
        for (i = 0; i < 300; i++) {
            C(FC_ENGINE, 1 + i % 2, -1, i % 3, 0, 0, 0);
            w_render(128);
        }
        C(FC_TRACK_TYPE, 1, -1, TY_KIT, 0, 0, 0);
        w_render(128);
        kit = d_states();
        C(FC_TRACK_TYPE, 1, -1, TY_SYNTH, 0, 0, 0);
        w_render(128);
        again = d_states();
        snprintf(d, sizeof d, "%d synth tracks in a new project; after three hundred swaps and a track made a kit, %d instruments hold state; made a synth again, %d", synths, kit, again);
        ok("instruments swapped three hundred times, and a track made a kit and back, leave nothing behind", synths == 5 && kit == synths - 1 && again == synths && !d_waiting(), d);
    }
    {
        fd_prep p;
        fd_reply r;
        int first, rounds = 0;
        float quiet, loud;
        fresh();
        C(FC_NOTE_TOGGLE, 0, 0, 0, HIT, 0, 0);
        for (i = 1; i < 8; i++)
            if (P.t[i].type == TY_SYNTH)
                C(FC_NOTE_TOGGLE, i, 0, 0, 55 + i, 0, 0), C(FC_NOTE_SET, i, 0, 0, 55 + i, 100, 16);
        for (i = 0; i < 344 * 3; i++)
            w_render(128);                              /* what entering the notes sounded has rung out; nothing plays yet */
        for (i = 1; i < 8; i++)
            if (P.t[i].type == TY_SYNTH)
                K(FC_LAUNCH, i, 0, -1, 0, 0, 0, 0);     /* the first of these starts it playing: each track's one long note is due at once */
        for (i = 1; i < 8; i++)                         /* every synth made a string in that same moment, as a host with two threads does it: no memory ready but the one spare */
            if (P.t[i].type == TY_SYNTH) {
                const fd_cmd k = { FC_ENGINE, 0, 0, (int16_t)i, -1, -1, -1, EN_PLUCK, 0, 0, 0 };
                fd_cmd_prepare(&k, 0, 0, &p);
                fd_cmd_apply2(&k, 0, 0, &p, &r);
            }
        for (i = 0; i < 40; i++)
            w_render(128);                              /* a tenth of a second with no other thread at work */
        first = d_states();
        {
            const int sounding = d_voices();
            int all;
            while (d_waiting() && rounds < 20) {
                x_provide();
                w_render(128);
                rounds++;
            }
            nout = 0;
            rec(2.2);                                   /* the bar comes round, and all five strings are plucked */
            all = d_voices();
            snprintf(d, sizeof d, "%d of the five had memory when their note was due, and %d voice sounded; all had it after %d turns of the other thread, and when the bar came round %d sounded", first, sounding, rounds, all);
            ok("an instrument whose memory has not come is silent, and plays when it comes", first >= 1 && first < 5 && sounding == first && rounds >= 1 && rounds <= 5 && d_states() == 5 && !d_waiting() && all == 5, d);
        }
        (void)quiet, (void)loud;
    }

    /* ---- a device from outside the engine (docs/M0-AUDIT.md 25) */
    {
        const fd_devtype *w = r_type_uid("feverdream.wobble");
        float lo, hi, open_lo = 9, open_hi = -9;
        int at;
        snprintf(d, sizeof d, "%d loaded: %s", g_loaded, g_log);
        ok("the example devices are loaded from their libraries, and WOBBLE is a kind of effect like any other", g_loaded == 4 && w && !strcmp(w->dev->name, "WOBBLE") && w->dev->npar == 4 && w->category == CAT_FX && w->kind >= IN_N
           && r_type_ins(w->kind) == w && r_type(w->type) == w && strstr(w_catalog(), "\"uid\":\"feverdream.wobble\"") && strstr(w_catalog(), "\"choices\":[\"1 BAR\""), d);
        if (w) {
            fresh();
            C(FC_NOTE_TOGGLE, 0, 0, 0, HIT, 0, 0);      /* the kit rests; a saw on track 2 holds one long note */
            C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_SET, 1, 0, 0, 60, 100, 16);
            at = C(FC_INSERT_ADD, 1, -1, -1, w->kind, 0, 0);
            val(1, at, 1, 0, -1), val(1, at, 2, 1, -1), val(1, at, 3, 0, -1);        /* no swing, wide open */
            for (i = 0; i < 344 * 3; i++)
                w_render(128);
            K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0);
            nout = 0, rec(1.5);
            hi = peak(22050, nout);
            val(1, at, 2, 0.05f, -1);                   /* nearly shut */
            nout = 0, rec(1.5);
            lo = peak(22050, nout);
            snprintf(d, sizeof d, "a saw through it: level %.4f wide open, %.4f nearly shut; %d effects hold state", hi, lo, x_states());
            ok("it is handed the sound and changes it", at == 0 && hi > 0.02f && lo < hi * 0.25f && x_states() == base + 1, d);
            val(1, at, 2, 0.9f, -1), val(1, at, 1, 1, -1), val(1, at, 0, 2, -1);     /* swinging all the way, once a quarter note */
            for (i = 0; i < 344 * 2; i++) {
                const float o = (w_render(128), x_insert_gain(1, at));
                open_lo = o < open_lo ? o : open_lo, open_hi = o > open_hi ? o : open_hi;
            }
            snprintf(d, sizeof d, "over two seconds it showed itself open from %.2f to %.2f", open_lo, open_hi);
            ok("it is handed the clock, and what it shows of itself reaches the engine", open_lo < 0.1f && open_hi > 0.85f, d);
            {
                static fd_project a, b;
                size_t na = 0, nb = 0, nc = 0;
                char *ta, *tb, *tc, *u;
                a = P;
                ta = st_to_text(&a, &na);
                i = st_from_text(&b, ta, na);
                tb = st_to_text(&b, &nb);
                snprintf(d, sizeof d, "the file calls it by its uid: %s; opened, track 2's first effect is %s with CUTOFF %.2f", strstr(ta, "\"uid\":\"feverdream.wobble\"") ? "yes" : "NO",
                         dev_insert(b.t[1].ins[0])->name, (double)b.t[1].insp[0][2]);
                ok("a project keeps a device from outside by what it is called, and opens with it", i && strstr(ta, "\"uid\":\"feverdream.wobble\"") && na == nb && !memcmp(ta, tb, na) && b.t[1].ins[0] == w->kind
                   && fabsf(b.t[1].insp[0][2] - 0.9f) < 1e-4f, d);
                /* the same project where that device is not installed: it is kept as it was written, and written back */
                for (u = ta; (u = strstr(u, "feverdream.wobble")); u += 17)
                    memcpy(u, "nobody.elsewhere.", 17);
                i = st_from_text(&b, ta, na);
                tc = st_to_text(&b, &nc);
                {
                    static fd_project c2;
                    static char obj[600];
                    size_t nd = 0;
                    char *td, *from = strstr(ta, "\"uid\":\"nobody.elsewhere.\""), *to;
                    int kept, stable;
                    while (from > ta && *from != '{')                           /* the device as the file wrote it: from its brace to the one that ends its values */
                        from--;
                    to = strstr(from, "}}");
                    snprintf(obj, sizeof obj, "%.*s", to ? (int)(to + 2 - from) : 0, from);
                    kept = obj[0] && strstr(tc, obj) != 0;
                    st_from_text(&c2, tc, nc);
                    td = st_to_text(&c2, &nd);
                    stable = nd == nc && !memcmp(tc, td, nc);
                    snprintf(d, sizeof d, "opened: %s; track 2 then has %d effects and the device kept aside; its %d bytes are in the file saved again, to the letter: %s; opened and saved once more the file is the same: %s",
                             i ? "yes" : "no", m_insert_n(&b.t[1]), (int)strlen(obj), kept ? "yes" : "NO", stable ? "yes" : "NO");
                    ok("a project whose device is not installed opens without it, keeps it, and saves it back untouched", i && m_insert_n(&b.t[1]) == 0 && b.nattic > 0 && !st_lost() && kept && stable, d);
                    free(td);
                }
                free(ta), free(tb), free(tc);
            }
        }
    }
    {
        char why[5][160];
        const fd_devdesc good = { FD_DEVICE_API, "test.big", "BIG", "Big state", 2, 1, BIGV, &BIG, 0, 1, 0, 0 };
        fd_devdesc bad = good;
        int r[5], kind, before;
        bad.api = 99, r[0] = r_register(&bad, why[0], 160);
        bad = good, bad.uid = "Has Capitals", r[1] = r_register(&bad, why[1], 160);
        bad = good, bad.uid = "feverdream.wobble", r[2] = r_register(&bad, why[2], 160);
        bad = good, bad.fx = 0, r[3] = r_register(&bad, why[3], 160);
        bad = good, bad.nval = 17, r[4] = r_register(&bad, why[4], 160);
        snprintf(d, sizeof d, "another draft: %s / %s / %s", why[0], why[2], why[4]);
        ok("a description that will not do is refused, in words, and nothing is registered", !r[0] && !r[1] && !r[2] && !r[3] && !r[4] && !r_type_uid("test.big") && why[0][0] && why[1][0] && why[2][0] && why[3][0] && why[4][0], d);
        i = r_register(&good, why[0], 160);
        kind = r_type_uid("test.big") ? r_type_uid("test.big")->kind : 0;
        fresh();
        before = x_states();
        for (n = 0; n < 6; n++)
            C(FC_INSERT_ADD, n, -1, -1, kind, 0, 0);
        go();
        rec(0.5);
        snprintf(d, sizeof d, "a device with %zu KB of state, six of it made: %d effects hold state (%d before), nothing waits, level %.3f", sizeof(big_t) / 1024, x_states(), before, peak(0, nout));
        ok("a device from outside with a large state gets its memory like the engine's own", i && kind >= IN_N && x_states() == before + 6 && !x_waiting() && peak(0, nout) > 0.02f, d);
    }

    /* ---- an instrument from outside the engine (docs/M0-AUDIT.md 27) */
    {
        const fd_devtype *p = r_type_uid("feverdream.ping");
        snprintf(d, sizeof d, "PING is engine %d, with %d values on %d page; %d instruments may be chosen", p ? p->kind : -1, p ? p->dev->npar : 0, p ? p->dev->npage : 0, r_engines());
        ok("the example instrument is loaded from its library and is a kind of instrument like any other", p && p->category == CAT_INSTRUMENT && p->kind >= EN_N && r_type_engine(p->kind) == p && p->dev->npar == 5
           && r_inclass(p->kind) && !strcmp(m_preset_name(p->kind, 0), "INIT") && strstr(w_catalog(), "\"uid\":\"feverdream.ping\""), d);
        if (p) {
            const int synths = d_states();
            uint32_t was;
            float early, late, gone, second;
            double per;
            fresh();
            C(FC_NOTE_TOGGLE, 0, 0, 0, HIT, 0, 0);      /* the kit rests */
            C(FC_NOTE_TOGGLE, 1, 0, 0, 57, 0, 0), C(FC_NOTE_SET, 1, 0, 0, 57, 100, 4);         /* the A below middle C, held four steps */
            was = P.t[1].id_src;
            C(FC_ENGINE, 1, -1, p->kind, 0, 0, 0);
            ival(1, 2, 0, -1);                          /* no partial: a plain sine, to count its waves */
            for (i = 0; i < 344 * 3; i++)
                w_render(128);
            K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0);
            nout = 0, rec(1.9);
            per = period(500, 12000), early = peak(0, 4000), late = peak(16000, 20000), gone = peak(60000, 80000);
            snprintf(d, sizeof d, "a wave every %.2f frames (the A at 220 is 200.45); level %.4f at the strike, %.4f a third of a second on, %.5f after it was let go; the device was %u and is %u; %d instruments hold state",
                     per, early, late, gone, (unsigned)was, (unsigned)P.t[1].id_src, d_states());
            ok("it is handed notes and its values, and plays them in tune, dying away", fabs(per - 200.45) < 0.3 && early > 0.02f && late < early * 0.5f && late > early * 0.005f && gone < 0.0005f && P.t[1].id_src != was
               && P.t[1].engine == p->kind && d_states() == synths, d);
            C(FC_NOTE_TOGGLE, 1, 0, 8, 57, 0, 0), C(FC_NOTE_SET, 1, 0, 8, 57, 100, 4);         /* a second note, half way through the bar .. */
            ival(1, 4, 0, 8);                           /* .. whose step locks LEVEL at nothing */
            for (i = 0; i < 344 * 3; i++)
                w_render(128);
            K(FC_PLAY, -1, -1, -1, 0, 0, 0, 0);
            for (i = 0; i < 344; i++)
                w_render(128);
            K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0);
            nout = 0, rec(1.9);
            early = peak(0, 4000), second = peak(44100, 48100);
            snprintf(d, sizeof d, "the first note at level %.4f; the second, whose step locks LEVEL at nothing, at %.5f", early, second);
            ok("a step's lock on one of its values comes with the note", early > 0.02f && second < 0.0005f && P.t[1].clip[0].nl == 1, d);
            {
                static fd_project a, b;
                size_t na = 0, nb = 0, nc = 0;
                char *ta, *tb, *tc, *u;
                a = P;
                ta = st_to_text(&a, &na);
                i = st_from_text(&b, ta, na);
                tb = st_to_text(&b, &nb);
                n = i && na == nb && !memcmp(ta, tb, na) && b.t[1].engine == p->kind && b.t[1].id_src == a.t[1].id_src && fabsf(b.t[1].synth[0] - 0.6f) < 1e-4f && b.t[1].synth[2] == 0;
                for (u = ta; (u = strstr(u, "feverdream.ping")); u += 15)
                    memcpy(u, "nobody.pingless", 15);
                i = st_from_text(&b, ta, na);
                tc = st_to_text(&b, &nc);
                snprintf(d, sizeof d, "opened with it: the same file again, engine %d, DECAY %.2f; opened where it is not installed: track 2 has the engine's own SUB (%s), the device is kept aside (%d bytes) and still named in the file: %s",
                         p->kind, 0.6, b.t[1].engine == EN_SUB ? "yes" : "NO", b.nattic, strstr(tc, "nobody.pingless") ? "yes" : "NO");
                ok("a project keeps an instrument from outside by its uid; where it is not installed the track gets an instrument of the engine's own and the other is kept", n && i && b.t[1].engine == EN_SUB && b.nattic > 0
                   && !st_lost() && strstr(tc, "\"uid\":\"nobody.pingless\""), d);
                free(ta), free(tb), free(tc);
            }
            C(FC_UNDO, -1, -1, 0, 0, 0, 0), C(FC_UNDO, -1, -1, 0, 0, 0, 0), C(FC_UNDO, -1, -1, 0, 0, 0, 0), C(FC_UNDO, -1, -1, 0, 0, 0, 0);
            w_render(128);
            snprintf(d, sizeof d, "after undo the track holds engine %d again, device %u; %d instruments hold state", P.t[1].engine, (unsigned)P.t[1].id_src, d_states());
            ok("undo puts the engine's own instrument back", P.t[1].engine == EN_SUB && P.t[1].id_src == was && d_states() == synths && !d_waiting(), d);
        }
    }

    /* ---- draft 1 of the interface (devices/README.md): an instrument of up to 128 values, on a kit's pad, in C++, with a version */
    {
        const fd_devtype *m = r_type_uid("feverdream.modal");
        static fd_valdesc wide[129];
        static char wl[129][8];
        char why[4][160];
        int r[4], k;
        for (k = 0; k < 129; k++)
            snprintf(wl[k], sizeof wl[k], "W%d", k), wide[k] = (fd_valdesc){ (uint8_t)k, wl[k], wl[k], FD_V_CONT, 0, 100, 0.5f, FD_C_LIN, FD_U_PCT, 0 };
        snprintf(d, sizeof d, "MODAL is %s, engine %d, %d values on %d pages, version %u, a pad's sound: %s",
                 m ? "loaded" : "NOT LOADED", m ? m->kind : -1, m ? m->dev->npar : 0, m ? m->dev->npage : 0, m ? (unsigned)r_ver(m) : 0, m && r_padable(m->kind) ? "yes" : "no");
        ok("the C++ example instrument is loaded, with its forty values on five pages, its version, and a place on a pad", m && m->category == CAT_INSTRUMENT && m->dev->npar == 40 && m->dev->npage == 5
           && r_ver(m) == 1 && r_padable(m->kind) && !r_padable(r_type_uid("feverdream.ping")->kind) && strstr(w_catalog(), "\"uid\":\"feverdream.modal\",\"dver\":1,\"pad\":1"), d);
        if (m) {
            fd_devdesc wd = { FD_DEVICE_API, "test.wide", "WIDE", "Every value", 1, 128, wide, 0, r_inclass(m->kind), 3, FD_DEV_PAD, 0 };
            fd_devdesc bad = wd;
            const fd_devtype *w;
            bad.uid = "test.wider", bad.nval = 129, r[0] = r_register(&bad, why[0], 160);        /* (nval is a byte: 129 is a real count) */
            bad = wd, bad.uid = "test.flagged", bad.flags = 1u << 31, r[1] = r_register(&bad, why[1], 160);
            bad = wd, bad.uid = "test.padfx", bad.in = 0, bad.fx = &BIG, bad.nval = 1, bad.val = BIGV, r[2] = r_register(&bad, why[2], 160);
            r[3] = r_register(&wd, why[3], 160);
            w = r_type_uid("test.wide");
            snprintf(d, sizeof d, "129 values: %s / a flag it does not know: %s / an effect on a pad: %s; 128 values: %s, %d pages, the last \"%s\", version %u",
                     why[0], why[1], why[2], r[3] ? "registered" : why[3], w ? w->dev->npage : 0, w ? w->dev->page[15].name : "", w ? (unsigned)r_ver(w) : 0);
            ok("an instrument may have 128 values, sixteen pages of eight; more, a flag it does not know, or an effect on a pad are refused", !r[0] && !r[1] && !r[2] && r[3] && w && w->dev->npage == 16
               && w->dev->page[15].n == 8 && w->dev->page[15].ids[7] == 127 && r_ver(w) == 3 && !r_type_uid("test.wider") && !r_type_uid("test.padfx"), d);
        }
        if (m) {                                        /* on a synth track: a lock on a value past the thirty-second */
            float early, second;
            fresh();
            C(FC_NOTE_TOGGLE, 0, 0, 0, HIT, 0, 0);      /* (the kit's note out: this track alone) */
            C(FC_ENGINE, 1, -1, m->kind, 0, 0, 0);
            C(FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0), C(FC_NOTE_SET, 1, 0, 0, 60, 100, 4);
            C(FC_NOTE_TOGGLE, 1, 0, 8, 60, 0, 0), C(FC_NOTE_SET, 1, 0, 8, 60, 100, 4);
            ival(1, 34, 0, 8);                          /* LEVEL, value 34, at nothing on the second note's step */
            for (i = 0; i < 344 * 3; i++)
                w_render(128);
            K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0), w_play(1);
            nout = 0, rec(1.9);
            early = peak(0, 6000), second = peak(44100, 50100);
            snprintf(d, sizeof d, "the first note at %.4f; the second, whose step locks LEVEL (value 34) at nothing, at %.5f; %d locks", early, second, P.t[1].clip[0].nl);
            ok("on a synth track it plays, and a step's lock on its 35th value comes with the note", P.t[1].engine == m->kind && early > 0.02f && second < 0.0005f && P.t[1].clip[0].nl == 1
               && P.t[1].clip[0].l[0].param == 34, d);
        }
        if (m) {                                        /* on a kit's pad */
            const int pad = 4, note = 36 + pad;
            int states, r1, r2;
            uint32_t id;
            float early, second, alone;
            fresh();
            C(FC_NOTE_TOGGLE, 0, 0, 0, HIT, 0, 0);
            states = d_states();
            r1 = C(FC_PAD_SOURCE, 0, -1, pad, SRC_EXT, m->kind, 0);
            r2 = C(FC_PAD_SOURCE, 0, -1, pad + 1, SRC_EXT, r_type_uid("feverdream.ping")->kind, 0);  /* PING does not say it may be one */
            id = P.t[0].slot[pad].id;
            C(FC_NOTE_TOGGLE, 0, 0, 0, note, 0, 0), C(FC_NOTE_SET, 0, 0, 0, note, 110, 4);
            C(FC_NOTE_TOGGLE, 0, 0, 8, note, 0, 0), C(FC_NOTE_SET, 0, 0, 8, note, 110, 4);
            {
                const fd_cmd q = { FC_PARAM_SET, 0, 0, 0, 0, -1, -1, 34, 8, (int32_t)id, 0 };        /* the pad's LEVEL locked at nothing on the second note */
                const fd_cmd b = { FC_PARAM_SET, 0, 0, 0, -1, -1, -1, 38, -1, (int32_t)id, 0.25f };  /* and its BASE turned, to find in the file */
                fd_cmd_apply(&q, 0, 0, 0), fd_cmd_apply(&b, 0, 0, 0);
            }
            go();
            rec(1.9);
            early = peak(0, 6000), second = peak(44100, 50100);
            snprintf(d, sizeof d, "PAD_SOURCE gave %d (PING's: %d); pad %d holds %s, device %u; %d instruments hold state (%d before); the first hit at %.4f, the second (LEVEL, value 34, locked at nothing) at %.5f",
                     r1, r2, pad + 1, P.t[0].slot[pad].src == SRC_EXT ? dev_engine(P.t[0].slot[pad].eng)->name : "something else", (unsigned)id, d_states(), states, early, second);
            ok("on a kit's pad it is the pad's sound, with a state of its own, and a lock on its 35th value comes with the hit", r1 == pad && r2 == -1000 && P.t[0].slot[pad].src == SRC_EXT && P.t[0].slot[pad].eng == m->kind
               && id && d_states() == states + 1 && early > 0.02f && second < 0.0005f && fabsf(P.t[0].slot[pad].x[38] - 0.25f) < 1e-6f, d);
            {
                static fd_project a, b;
                size_t na = 0, nb = 0;
                char *ta, *tb, want[200];
                int same, opened, hasver;
                a = P;
                ta = st_to_text(&a, &na);
                opened = st_from_text(&b, ta, na);
                tb = st_to_text(&b, &nb);
                same = opened && na == nb && !memcmp(ta, tb, na);
                snprintf(want, sizeof want, "\"role\":\"pad\",\"at\":%d,\"type\":%d,\"ver\":1,\"on\":1,\"uid\":\"feverdream.modal\"", pad, m->type);
                hasver = strstr(ta, want) != 0;
                snprintf(d, sizeof d, "the pad in the file as %s: %s; opened: pad %d holds %s, device %u, BASE %.2f, the lock %s; saved again, the same text: %s",
                         want, hasver ? "yes" : "NO", pad + 1, b.t[0].slot[pad].src == SRC_EXT ? "MODAL" : "another", (unsigned)b.t[0].slot[pad].id, (double)b.t[0].slot[pad].x[38],
                         b.t[0].clip[0].nl == 1 && b.t[0].clip[0].l[0].param == 34 && b.t[0].clip[0].l[0].inst == id ? "kept" : "LOST", same ? "yes" : "NO");
                ok("a project keeps the pad's instrument by its uid and version, its values and its lock, and reads them back", hasver && same && b.t[0].slot[pad].src == SRC_EXT && b.t[0].slot[pad].eng == m->kind
                   && b.t[0].slot[pad].id == id && fabsf(b.t[0].slot[pad].x[38] - 0.25f) < 1e-4f && b.t[0].clip[0].nl == 1 && b.t[0].clip[0].l[0].param == 34 && !st_lost(), d);
                P = b;                                  /* .. and plays them as it did */
                go();
                rec(1.9);
                alone = peak(0, 6000), second = peak(44100, 50100);
                snprintf(d, sizeof d, "reopened: the first hit at %.4f (%.4f before), the second at %.5f", alone, early, second);
                ok("the project reopened plays the pad as it did", alone > 0.02f && fabsf(alone - early) < early * 0.05f && second < 0.0005f, d);
                free(ta), free(tb);
            }
            {                                           /* what is mapped to it moves it, as an instrument of the engine's on a pad: the wheel, a lane of the arrangement, and both (811) */
                static float was[22050];
                static const char *const HOW[4] = { "the knob", "the wheel", "a lane", "a lane and the wheel" };
                float by[4] = { 0 }, low = 0;
                int h, j;
                for (h = -1; h < 4; h++) {              /* -1: LEVEL where its knob is in the others. 0: turned to where they take it */
                    fresh(), C(FC_NOTE_TOGGLE, 0, 0, 0, HIT, 0, 0), C(FC_PAD_SOURCE, 0, -1, pad, SRC_EXT, m->kind, 0), id = P.t[0].slot[pad].id;
                    K(FC_PARAM_SET, 0, -1, -1, 34, -1, (int)id, h ? 0.2f : 0.7f);
                    if (h == 1 || h == 3)
                        C(FC_MAP, 0, -1, 34, ML_EXP + 16 * XS_WHEEL, (int)id, h == 1 ? 0.5f : 0.3f), C(FC_EXPR, 0, -1, XS_WHEEL, 0, 0, 1);
                    if (h > 1)
                        CP(FC_ARR_LANE, 0, C(FC_ARR_ALANE, 0, -1, 0, 34, (int)id, 0), 0, 0, 0, h == 2 ? 0.7f : 0.4f), C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0), C(FC_ARR_LAY, 0, 0, 0, 64, 0, 0), C(FC_ARR_SEEK, -1, -1, 0, 0, 0, 0);
                    rec(0.1), w_play(1), rec(0.1), nout = 0, C(FC_PAD, 0, -1, note, 110, 0, 0), rec(0.49);
                    if (!h) memcpy(was, OUT, sizeof was);
                    for (j = 0; j < 21000; j++)
                        if (h < 0) low = fmaxf(low, fabsf(OUT[j])); else by[h] = fmaxf(by[h], fabsf(OUT[j] - was[j]));
                    C(FC_EXPR, 0, -1, XS_WHEEL, 0, 0, 0), w_play(0);
                }
                for (j = 0, second = 0; j < 21000; j++)
                    second = fmaxf(second, fabsf(was[j]));
                snprintf(d, sizeof d, "LEVEL at 0.2 is %.4f loud, at 0.7 %.4f; off the knob turned there by", low, second);
                for (h = 1; h < 4; h++)
                    snprintf(d + strlen(d), sizeof d - strlen(d), " %.2g with %s%s", by[h], HOW[h], h < 3 ? "," : "");
                ok("a value of an instrument from outside on a pad is moved by the wheel, by a lane of the arrangement and by both, as by its knob", low > 0.001f && second > 2 * low && by[1] < 0.01f * second && by[2] < 0.01f * second && by[3] < 0.01f * second, d);
            }
            fresh();
            C(FC_NOTE_TOGGLE, 0, 0, 0, HIT, 0, 0);
            C(FC_PAD_SOURCE, 0, -1, pad, SRC_EXT, m->kind, 0);
            for (i = 0; i < 8; i++)
                w_render(128);
            r1 = d_states();
            C(FC_UNDO, -1, -1, 0, 0, 0, 0);
            for (i = 0; i < 8; i++)
                w_render(128);
            snprintf(d, sizeof d, "with MODAL on the pad %d instruments hold state; undone, the pad holds %s and %d do", r1, P.t[0].slot[pad].src == SRC_SAMPLE ? "a sampler" : "something else", d_states());
            ok("undo puts the pad's sampler back and the instrument gives its state back", P.t[0].slot[pad].src == SRC_SAMPLE && d_states() == r1 - 1 && !d_waiting(), d);
        }
    }

    /* ---- presets and kits (docs/M0-AUDIT.md 28) */
    {
        static const char SUBP[] = "{\"feverdream-preset\":1,\"name\":\"DARK\",\"device\":{\"type\":16,\"ver\":1,\"preset\":1,\"p\":{\"8\":0.2000,\"9\":0.7000}}}";
        static const char FMP[] = "{\"feverdream-preset\":1,\"name\":\"GLASS\",\"device\":{\"type\":17,\"ver\":1,\"p\":{\"2\":0.9000}}}";
        static const char PINGP[] = "{\"feverdream-preset\":1,\"name\":\"LONG\",\"device\":{\"type\":1001,\"uid\":\"feverdream.ping\",\"ver\":1,\"p\":{\"0\":0.9500,\"1\":0}}}";
        static const char GONEP[] = "{\"feverdream-preset\":1,\"name\":\"X\",\"device\":{\"type\":1007,\"uid\":\"nobody.elsewhere\",\"ver\":1,\"p\":{\"0\":0.5}}}";
        static const char DELP[] = "{\"feverdream-preset\":1,\"name\":\"SLAP\",\"device\":{\"type\":40,\"ver\":1,\"p\":{\"0\":2,\"1\":0.1000,\"4\":0.9000}}}";
        static const char REVP[] = "{\"feverdream-preset\":1,\"name\":\"HALL\",\"device\":{\"type\":49,\"ver\":1,\"p\":{\"5\":0.9100,\"6\":0.8800}}}";
        uint32_t was;
        int r1, r2, r3, r4, r5, r6, r7;
        fresh();
        was = P.t[1].id_src;
        r1 = T(FC_PRESET_LOAD, 1, -1, SUBP);
        snprintf(d, sizeof d, "track 2 is SUB still (%s), the engine's preset %d under it, CUTOFF %.2f and RESONANCE %.2f; the same device %u", P.t[1].engine == EN_SUB ? "yes" : "NO", P.t[1].preset,
                 (double)P.t[1].synth[SY_CUT], (double)P.t[1].synth[SY_RES], (unsigned)P.t[1].id_src);
        ok("a synth's preset puts its values on the track's instrument", r1 == -1 && P.t[1].engine == EN_SUB && P.t[1].preset == 1 && fabsf(P.t[1].synth[SY_CUT] - 0.2f) < 1e-4f && fabsf(P.t[1].synth[SY_RES] - 0.7f) < 1e-4f
           && P.t[1].id_src == was, d);
        r2 = T(FC_PRESET_LOAD, 1, -1, FMP);
        m_ids_fix(&P);
        snprintf(d, sizeof d, "track 2 is %s now, INDEX %.2f, another device (%u)", FD_ENGINE_NAME[P.t[1].engine % EN_N], (double)P.t[1].synth[FM_INDEX], (unsigned)P.t[1].id_src);
        ok("a preset of another instrument makes that the track's instrument", r2 == -1 && P.t[1].engine == EN_FM && fabsf(P.t[1].synth[FM_INDEX] - 0.9f) < 1e-4f && P.t[1].id_src != was, d);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        snprintf(d, sizeof d, "undone: %s with CUTOFF %.2f, device %u", FD_ENGINE_NAME[P.t[1].engine % EN_N], (double)P.t[1].synth[SY_CUT], (unsigned)P.t[1].id_src);
        ok("loading a preset is a step of undo", P.t[1].engine == EN_SUB && fabsf(P.t[1].synth[SY_CUT] - 0.2f) < 1e-4f && P.t[1].id_src == was, d);
        r3 = T(FC_PRESET_LOAD, 1, -1, PINGP);
        snprintf(d, sizeof d, "track 2 holds %s with DECAY %.2f and PARTIAL %g", dev_engine(P.t[1].engine)->name, (double)P.t[1].synth[0], (double)P.t[1].synth[1]);
        ok("an instrument from outside takes a preset, found by its uid", r3 == -1 && r_type_uid("feverdream.ping") && P.t[1].engine == r_type_uid("feverdream.ping")->kind && fabsf(P.t[1].synth[0] - 0.95f) < 1e-4f
           && P.t[1].synth[1] == 0, d);
        r4 = T(FC_PRESET_LOAD, 1, -1, GONEP);
        snprintf(d, sizeof d, "%s", g_why);
        ok("a preset for a device that is not installed is refused, and says which", r4 == -1000 && strstr(g_why, "nobody.elsewhere") && P.t[1].engine == r_type_uid("feverdream.ping")->kind, d);
        r5 = T(FC_PRESET_LOAD, 2, -1, DELP);
        r6 = T(FC_PRESET_LOAD, 2, 0, REVP);
        snprintf(d, sizeof d, "an effect's preset was added at place %d (DELAY, TIME %g, MIX %.2f); a return's went into the chain's reverb return B holds (SIZE %.2f, DECAY %.2f): %d", r5 + 1, (double)P.t[2].insp[0][0],
                 (double)P.t[2].insp[0][4], (double)P.retp[1][0], (double)P.retp[1][1], r6);
        ok("an effect's preset is added to a chain, and a return's goes into the return that holds it", r5 == 0 && P.t[2].ins[0] == IN_DELAY && P.t[2].insp[0][0] == 2 && fabsf(P.t[2].insp[0][4] - m_dw_of_mix(IN_DELAY, 0.9f)) < 1e-4f && r6 == 1     /* (a preset from before DRY/WET: its MIX 90 as DRY/WET, 233) */
           && fabsf(P.retp[1][0] - 0.91f) < 1e-4f && fabsf(P.retp[1][1] - 0.88f) < 1e-4f && P.retp[1][4] == 1 && m_insert_n(&P.t[2]) == 1, d);
        r7 = T(FC_PRESET_LOAD, 0, -1, SUBP);
        snprintf(d, sizeof d, "%s", g_why);
        r1 = T(FC_PRESET_LOAD, 1, -1, "{\"feverdream-kit\":1}");
        snprintf(d + strlen(d), sizeof d - strlen(d), " / a kit's text as a preset: %s", g_why);
        ok("a synth's preset on a kit track, and text that is no preset, are refused in words", r7 == -1000 && r1 == -1000, d);
    }
    {
        static const char KIT[] = "{\"feverdream-kit\":1,\"name\":\"TEST KIT\",\"devices\":["
            "{\"id\":900,\"role\":\"pad\",\"at\":0,\"type\":22,\"ver\":1,\"on\":1,\"p\":{\"1\":33.0000,\"4\":0.7500}},"
            "{\"id\":901,\"role\":\"pad\",\"at\":1,\"type\":21,\"ver\":1,\"on\":1,\"path\":\"builtin:5\",\"p\":{\"2\":0.6100}},"
            "{\"id\":902,\"role\":\"strip\",\"at\":1,\"type\":23,\"ver\":1,\"on\":1,\"p\":{\"0\":2,\"1\":1}},"
            "{\"id\":903,\"role\":\"pad\",\"at\":2,\"type\":21,\"ver\":1,\"on\":1,\"path\":\"/nowhere/gone.wav\",\"p\":{}},"
            "{\"id\":904,\"role\":\"ins\",\"at\":0,\"type\":40,\"ver\":1,\"on\":1,\"p\":{\"0\":4,\"4\":0.3000}},"
            "{\"id\":905,\"role\":\"ins\",\"at\":1,\"type\":1009,\"uid\":\"nobody.elsewhere\",\"ver\":1,\"on\":1,\"p\":{}}]}";
        uint32_t id0, id1, sid1;
        int notes, left, bad1, bad2;
        fresh();
        C(FC_INSERT_ADD, 0, -1, -1, IN_EQ, 0, 0);
        id0 = P.t[0].slot[0].id, id1 = P.t[0].slot[1].id, sid1 = P.t[0].slot[1].sid, notes = P.t[0].clip[0].nn;
        left = TB(FC_KIT_LOAD, 0, 1, KIT);                           /* as a chain: its effects too */
        go();
        rec(1);
        snprintf(d, sizeof d, "pad 1 is a drum synth at pitch %g (a new device: %s), pad 2 a sampler of %s tuned %.2f (the same device: %s) in choke group %g entering after 1 effect, pad 3 names %s and is %s; its effect is %s;"
                 " %d of the kit's devices is not installed and was left out; the clip's %d note is as it was; level %.3f", (double)P.t[0].slot[0].d[DR_PITCH], P.t[0].slot[0].id != id0 ? "yes" : "NO", d_sample_name(0, 1),
                 (double)P.t[0].slot[1].p[SM_TUNE], P.t[0].slot[1].id == id1 ? "yes" : "NO", (double)P.t[0].slot[1].strip[PS_CHOKE], P.t[0].slot[2].path, (d_missing(0) >> 2) & 1 ? "marked missing" : "NOT marked",
                 FD_INSERT_NAME[P.t[0].ins[0] % IN_N], left, P.t[0].clip[0].nn, peak(0, nout));
        ok("a chain puts its pads, their routing and its effects on a kit track, and leaves the clips alone", left == 1 && P.t[0].slot[0].src == SRC_DRUM && P.t[0].slot[0].d[DR_PITCH] == 33 && P.t[0].slot[0].id != id0 && P.t[0].slot[0].id
           && P.t[0].slot[1].src == SRC_SAMPLE && !strcmp(P.t[0].slot[1].path, "builtin:5") && fabsf(P.t[0].slot[1].p[SM_TUNE] - 0.61f) < 1e-4f && P.t[0].slot[1].id == id1 && P.t[0].slot[1].sid == sid1
           && P.t[0].slot[1].strip[PS_CHOKE] == 2 && P.t[0].slot[1].strip[PS_ENTRY] == 1 && !strcmp(P.t[0].slot[2].path, "/nowhere/gone.wav") && ((d_missing(0) >> 2) & 1) && !((d_missing(0) >> 1) & 1)
           && P.t[0].ins[0] == IN_DELAY && P.t[0].insp[0][0] == 4 && m_insert_n(&P.t[0]) == 1 && P.t[0].id_ins[0] && P.t[0].clip[0].nn == notes && notes == 1 && peak(0, nout) > 0.01f, d);
        bad1 = T(FC_KIT_LOAD, 1, 0, KIT);
        snprintf(d, sizeof d, "%s", g_why);
        bad2 = T(FC_KIT_LOAD, 0, 0, "{\"feverdream-preset\":1}");
        snprintf(d + strlen(d), sizeof d - strlen(d), " / %s", g_why);
        ok("a kit on a track that is not a kit, and text that is no kit, are refused in words", bad1 == -1000 && bad2 == -1000 && P.t[0].ins[0] == IN_DELAY, d);
        P.t[0].insp[0][0] = 2;                          /* the same text as a kit alone: the track's effects stay as they are, none added */
        left = TB(FC_KIT_LOAD, 0, 0, KIT);
        snprintf(d, sizeof d, "%d effects, the first %s with its value at %g", m_insert_n(&P.t[0]), FD_INSERT_NAME[P.t[0].ins[0] % IN_N], (double)P.t[0].insp[0][0]);
        ok("a kit alone leaves the track's effects as they were", left >= 0 && m_insert_n(&P.t[0]) == 1 && P.t[0].ins[0] == IN_DELAY && P.t[0].insp[0][0] == 2 && P.t[0].slot[0].d[DR_PITCH] == 33, d);
    }
    {   /* a synth's chain (docs/M0-AUDIT.md 139): the instrument, the track's effects and what reaches the instrument, as one */
        char *text;
        size_t n = 0;
        int r1, r2, r3, r4, eng0, eng1, back, und, old;
        float cut;
        char w[32];
        fresh();
        C(FC_INSERT_ADD, 1, -1, -1, IN_REVERB, 0, 0);
        P.t[1].synth[SY_CUT] = 0.3f;
        r1 = C(FC_MAP, 1, -1, SY_CUT, ML_EXP + 16 * XS_VEL, (int)P.t[1].id_src, 0.5f);
        eng0 = P.t[1].engine;
        text = st_kit_text(&P, 1, "SYN", &n, 1);
        C(FC_ENGINE, 1, -1, EN_FM, 0, 0, 0);                /* another instrument, and another effect after the reverb */
        C(FC_INSERT_ADD, 1, -1, -1, IN_DELAY, 0, 0);
        old = m_insert_n(&P.t[1]), eng1 = P.t[1].engine;
        r2 = text ? TB(FC_PRESET_LOAD, 1, 1, text) : -1000;
        cut = P.t[1].synth[SY_CUT];
        back = P.t[1].engine == eng0 && fabsf(cut - 0.3f) < 1e-4f && m_insert_n(&P.t[1]) == 1 && P.t[1].ins[0] == IN_REVERB && P.t[1].id_ins[0]
            && P.t[1].nmap == 1 && P.t[1].map[0].inst == P.t[1].id_src && P.t[1].map[0].param == SY_CUT;
        snprintf(d, sizeof d, "the mapping made: %s; %d effects before, loaded (%d): %s with CUTOFF %.2f, %d effects, the first %s, %d mappings", r1 >= 0 ? "yes" : "NO", old, r2,
                 dev_engine(P.t[1].engine)->name, (double)cut, m_insert_n(&P.t[1]), FD_INSERT_NAME[P.t[1].ins[0] % IN_N], P.t[1].nmap);
        ok("a synth's chain brings its instrument, its effects in place of the track's, and what reaches the instrument", r1 >= 0 && text && strstr(text, "\"chain\":1") && r2 == -1 && back, d);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        und = P.t[1].engine == eng1 && m_insert_n(&P.t[1]) == old;
        snprintf(w, sizeof w, "%s", dev_engine(P.t[1].engine)->name);
        r3 = TB(FC_PRESET_LOAD, 1, 0, text);            /* read as a preset, by an engine that knows no chains: the instrument only */
        snprintf(d, sizeof d, "undone: %s with %d effects (it had %s and %d); as a preset: %s, %d effects", w, und ? old : -1, dev_engine(eng1)->name, old, dev_engine(P.t[1].engine)->name, m_insert_n(&P.t[1]));
        ok("undo gives the track back as it was, and the chain read as a preset is the instrument alone", und && eng1 != eng0 && r3 == -1 && P.t[1].engine == eng0 && m_insert_n(&P.t[1]) == old, d);
        r4 = TB(FC_PRESET_LOAD, 0, 1, text);
        snprintf(d, sizeof d, "%s", g_why);
        ok("a synth's chain is refused on a kit, in words", r4 == -1000 && strstr(g_why, "synth track"), d);
        {   /* a rack onto a kit, the track made a synth's for it (b 3): ONE step of undo. A second undo is the step before, on
             * another track, and leaves the kit alone (it wrote a synth's chain over the kit: docs/M0-AUDIT.md 159) */
            static fd_track was;
            const int n0 = m_insert_n(&P.t[1]);
            int r5, conv, one, two;
            C(FC_INSERT_ADD, 1, -1, -1, IN_DRIVE, 0, 0);    /* the step before the load: another track's */
            was = P.t[0];
            r5 = TB(FC_PRESET_LOAD, 0, 3, text);
            conv = P.t[0].type == TY_SYNTH;
            C(FC_UNDO, -1, -1, 0, 0, 0, 0);
            one = P.t[0].type == TY_KIT && P.t[0].engine == was.engine && P.t[0].seq == was.seq && m_insert_n(&P.t[1]) == n0 + 1;
            C(FC_UNDO, -1, -1, 0, 0, 0, 0);
            two = P.t[0].type == TY_KIT && P.t[0].engine == was.engine && P.t[0].seq == was.seq && m_insert_n(&P.t[0]) == m_insert_n(&was) && !memcmp(P.t[0].synth, was.synth, sizeof was.synth);
            snprintf(d, sizeof d, "loaded (%d), a synth track: %s; one undo: %s; a second: track 1 is type %d engine %d seq %d (it was %d, %d, %d), the other track has %d effects (%d before its step)", r5, conv ? "yes" : "NO",
                     one ? "the kit is back" : "NOT BACK", P.t[0].type, P.t[0].engine, P.t[0].seq, was.type, was.engine, was.seq, m_insert_n(&P.t[1]), n0);
            ok("a rack loaded onto a kit is one step of undo: a second undo leaves the kit as it was", r5 == -1 && conv && one && two && m_insert_n(&P.t[1]) == n0, d);
        }
        free(text);
    }
    {   /* a pad's preset: a drum synth, a sampler pad with the sound it names, one whose sound is gone; and a sampler track's */
        static const char DRUMP[] = "{\"feverdream-preset\":1,\"name\":\"LOW TOM\",\"device\":{\"type\":22,\"ver\":1,\"path\":\"drum:3\",\"p\":{\"1\":31.0000,\"4\":0.6600}}}";
        static const char SMPP[] = "{\"feverdream-preset\":1,\"name\":\"TIGHT RIM\",\"device\":{\"type\":21,\"ver\":1,\"path\":\"builtin:5\",\"p\":{\"2\":0.5800,\"4\":0.2500}}}";
        static const char GONEP[] = "{\"feverdream-preset\":1,\"name\":\"GONE\",\"device\":{\"type\":21,\"ver\":1,\"path\":\"/nowhere/gone.wav\",\"p\":{}}}";
        static const char SAMP[] = "{\"feverdream-preset\":1,\"name\":\"S\",\"device\":{\"type\":19,\"ver\":1,\"path\":\"builtin:7\",\"p\":{\"2\":0.4200}}}";
        uint32_t id2, id6, sid2;
        int r1, r2, r3, r4, r5, r6;
        float choke;
        char w5[64];
        fresh();
        C(FC_PAD_SELECT, 0, -1, 6, 0, 0, 0);
        { const fd_cmd k = { FC_PARAM_SET, 0, 0, 0, -1, -1, -1, PS_CHOKE, -1, (int32_t)P.t[0].slot[2].sid, 3 }; fd_cmd_apply(&k, 0, 0, 0); }
        id2 = P.t[0].slot[2].id, id6 = P.t[0].slot[6].id, sid2 = P.t[0].slot[2].sid;
        r1 = T(FC_PRESET_LOAD, 0, 2, DRUMP);            /* onto a named pad */
        r2 = T(FC_PRESET_LOAD, 0, -1, SMPP);            /* onto the chosen pad */
        r3 = T(FC_PRESET_LOAD, 0, 9, GONEP);
        choke = P.t[0].slot[2].strip[PS_CHOKE];
        snprintf(d, sizeof d, "pad 3 is a drum synth at pitch %g, decay %.2f (another device: %s; its routing kept: choke group %g); the chosen pad 7 plays %s tuned %.2f (the same device: %s); pad 10 names %s and is %s",
                 (double)P.t[0].slot[2].d[DR_PITCH], (double)P.t[0].slot[2].d[DR_DECAY], P.t[0].slot[2].id != id2 ? "yes" : "NO", (double)choke, d_sample_name(0, 6), (double)P.t[0].slot[6].p[SM_TUNE],
                 P.t[0].slot[6].id == id6 ? "yes" : "NO", P.t[0].slot[9].path, (d_missing(0) >> 9) & 1 ? "marked missing" : "NOT marked");
        ok("a pad's preset puts its device, its values and its sound on a kit's pad, and leaves the pad's routing", r1 == 2 && r2 == 6 && r3 == 9 && P.t[0].slot[2].src == SRC_DRUM && P.t[0].slot[2].d[DR_PITCH] == 31
           && fabsf(P.t[0].slot[2].d[DR_DECAY] - 0.66f) < 1e-4f && P.t[0].slot[2].id != id2 && P.t[0].slot[2].id && P.t[0].slot[2].sid == sid2 && choke == 3 && !strcmp(P.t[0].slot[6].path, "builtin:5")
           && !strcmp(d_sample_name(0, 6), FD_BUILTIN_NAME[5]) && fabsf(P.t[0].slot[6].p[SM_TUNE] - 0.58f) < 1e-4f && P.t[0].slot[6].id == id6 && !strcmp(P.t[0].slot[9].path, "/nowhere/gone.wav")
           && ((d_missing(0) >> 9) & 1) && !((d_missing(0) >> 6) & 1), d);
        C(FC_TRACK_TYPE, 3, -1, TY_SAMPLER, 0, 0, 0);
        r4 = T(FC_PRESET_LOAD, 3, -1, SAMP);
        r5 = T(FC_PRESET_LOAD, 1, -1, DRUMP), snprintf(w5, sizeof w5, "%s", g_why);
        r6 = T(FC_PRESET_LOAD, 0, -1, SAMP);
        snprintf(d, sizeof d, "the sampler track plays %s tuned %.2f; a pad's preset on a synth track: %s; a sampler's on a kit: %s", d_sample_name(3, 0), (double)P.t[3].slot[0].p[SM_TUNE], w5, g_why);
        ok("a sampler's preset goes on a sampler track, and each kind is refused where it does not belong", r4 == 0 && !strcmp(d_sample_name(3, 0), FD_BUILTIN_NAME[7]) && fabsf(P.t[3].slot[0].p[SM_TUNE] - 0.42f) < 1e-4f
           && r5 == -1000 && r6 == -1000, d);
    }

    /* ---- every kind is in the registry with a state of a known size */
    {
        const fd_devtype *dl = r_type(DT_DELAY_INS), *rv = r_type(DT_REVERB_INS);
        snprintf(d, sizeof d, "DELAY has %d values and the panel \"%s\"; REVERB has %d and \"%s\"; a place has room for %d", dl ? dl->dev->npar : 0, dl ? dl->panel : "", rv ? rv->dev->npar : 0, rv ? rv->panel : "", FD_INSP);
        ok("the delay and the reverb are kinds of effect in the registry", dl && rv && dl->dev->npar == 5 && rv->dev->npar == RVB_NP && dl->kind == IN_DELAY && rv->kind == IN_REVERB && FD_INSP >= 16, d);
    }

    {   /* a kit's pads as things to move about, and its second bank (docs/M0-AUDIT.md 50) */
        static fd_project q;
        fd_inst in[FD_NINST];
        char p0[64], p1[64], n0[24], n1[24], *text;
        size_t tn = 0;
        uint32_t id0, id1;
        float quiet, moved, copied, cleared;
        int listed0, listed1, listed2, f20, bad, back;
        fresh();
        w_play(0);
        rec(1.5);
        snprintf(p0, sizeof p0, "%s", P.t[0].slot[0].path), snprintf(p1, sizeof p1, "%s", P.t[0].slot[1].path);
        snprintf(n0, sizeof n0, "%s", d_sample_name(0, 0)), snprintf(n1, sizeof n1, "%s", d_sample_name(0, 1));
        id0 = P.t[0].slot[0].id, id1 = P.t[0].slot[1].id;
        listed0 = r_list(&P, 0, in, FD_NINST);
        nout = 0, C(FC_PAD, 0, -1, 56, 100, 0, 0), rec(0.4), quiet = peak(0, nout), C(FC_PAD, 0, -1, 56, 0, 0, 0);
        snprintf(d, sizeof d, "a new kit lists %d devices; its second bank is empty: pad 21 (note 56) struck sounds %.4f", listed0, quiet);
        ok("a kit's second bank is there, empty and silent, and is no device until something is put on it", m_pad_empty(&P.t[0].slot[20]) && !m_pad_listed(&P.t[0], 20) && m_pad_listed(&P.t[0], 3) && quiet == 0, d);
        C(FC_PAD_SWAP, 0, -1, 0, 1, 0, 0);
        snprintf(d, sizeof d, "pad 1 held %s (%s), pad 2 %s (%s); swapped: pad 1 holds %s, pad 2 %s; each device kept its id: %s", p0, n0, p1, n1, P.t[0].slot[0].path, P.t[0].slot[1].path,
                 P.t[0].slot[0].id == id1 && P.t[0].slot[1].id == id0 ? "yes" : "NO");
        ok("two pads swapped change what they hold, sound and all, and each device keeps its id", !strcmp(P.t[0].slot[0].path, p1) && !strcmp(P.t[0].slot[1].path, p0) && P.t[0].slot[0].id == id1 && P.t[0].slot[1].id == id0
           && !strcmp(d_sample_name(0, 0), n1) && !strcmp(d_sample_name(0, 1), n0), d);
        C(FC_PAD_SWAP, 0, -1, 1, 20, 0, 0);             /* into the second bank: moved, since the pad there was empty */
        listed1 = r_list(&P, 0, in, FD_NINST), f20 = d_sample_frames(0, 20);
        rec(0.5);
        nout = 0, C(FC_PAD, 0, -1, 37, 100, 0, 0), rec(0.4), quiet = peak(0, nout), C(FC_PAD, 0, -1, 37, 0, 0, 0);
        rec(0.5);
        nout = 0, C(FC_PAD, 0, -1, 56, 100, 0, 0), rec(0.4), moved = peak(0, nout), C(FC_PAD, 0, -1, 56, 0, 0, 0);
        snprintf(d, sizeof d, "pad 2 swapped with pad 21: pad 21 holds %s, %d frames, the device %u it was; pad 2 is empty; the kit lists %d devices (2 more); note 37 sounds %.4f and note 56 %.4f",
                 P.t[0].slot[20].path, f20, (unsigned)P.t[0].slot[20].id, listed1, quiet, moved);
        ok("a pad swapped with an empty one has moved, into the second bank too, and plays there", !strcmp(P.t[0].slot[20].path, p0) && P.t[0].slot[20].id == id0 && m_pad_empty(&P.t[0].slot[1]) && listed1 == listed0 + 2
           && f20 > 0 && quiet == 0 && moved > 0.01f, d);
        C(FC_PAD_COPY, 0, -1, 20, 3, 0, 0);
        rec(0.5);
        nout = 0, C(FC_PAD, 0, -1, 39, 100, 0, 0), rec(0.4), copied = peak(0, nout), C(FC_PAD, 0, -1, 39, 0, 0, 0);
        bad = C(FC_PAD_COPY, 0, -1, 1, 5, 0, 0);
        snprintf(d, sizeof d, "pad 21 copied onto pad 4: it holds %s, %d frames, as a device of its own (%u, the other %u), and sounds %.4f; a copy of the empty pad 2: %s", P.t[0].slot[3].path,
                 d_sample_frames(0, 3), (unsigned)P.t[0].slot[3].id, (unsigned)P.t[0].slot[20].id, copied, bad == -1000 ? "refused" : "TAKEN");
        ok("a pad copied is a second device with the same sound and values; an empty pad is not copied", !strcmp(P.t[0].slot[3].path, p0) && d_sample_frames(0, 3) == f20 && P.t[0].slot[3].id && P.t[0].slot[3].id != P.t[0].slot[20].id
           && P.t[0].slot[3].sid != P.t[0].slot[20].sid && copied > 0.01f && bad == -1000, d);
        text = st_to_text(&P, &tn);
        back = text && st_from_text(&q, text, tn);
        snprintf(d, sizeof d, "written and read back (%d bytes): pad 21 holds %s, pad 2 %s, pad 4 %s", (int)tn, q.t[0].slot[20].path, q.t[0].slot[1].path[0] ? q.t[0].slot[1].path : "nothing", q.t[0].slot[3].path);
        ok("the project's file keeps a pad of the second bank and a pad emptied in the first", back && !strcmp(q.t[0].slot[20].path, p0) && m_pad_empty(&q.t[0].slot[1]) && !strcmp(q.t[0].slot[3].path, p0) && m_pad_empty(&q.t[0].slot[21]), d);
        free(text);
        C(FC_PAD_CLEAR, 0, -1, 20, 0, 0, 0);
        listed2 = r_list(&P, 0, in, FD_NINST);
        rec(0.5);
        nout = 0, C(FC_PAD, 0, -1, 56, 100, 0, 0), rec(0.4), cleared = peak(0, nout), C(FC_PAD, 0, -1, 56, 0, 0, 0);
        snprintf(d, sizeof d, "pad 21 cleared: empty, no device (the kit lists %d again), and note 56 sounds %.4f; a pad on a synth track: %s", listed2, cleared, C(FC_PAD_CLEAR, 1, -1, 0, 0, 0, 0) == -1000 ? "refused" : "TAKEN");
        ok("a pad cleared holds nothing and plays nothing", m_pad_empty(&P.t[0].slot[20]) && listed2 == listed0 && cleared == 0 && C(FC_PAD_SWAP, 1, -1, 0, 1, 0, 0) == -1000, d);
    }
    {   /* ---- the pads' pressure, to an instrument from outside (594) */
        static const fd_inclass IN = { 0, sizeof(int), pr_on, pr_off, pr_all, pr_render, 0, 0, 0 };
        static const fd_devdesc D1 = { FD_DEVICE_API, "test.press", "PRESS", "Press", 1, 0, 0, 0, &IN, 1, FD_DEV_PRESS, 0 }, D2 = { FD_DEVICE_API, "test.later", "LATER", "Later", 1, 0, 0, 0, &IN, 1, 1u << 31, 0 };
        char why[160] = "";
        const int a = r_register(&D1, why, sizeof why), b = r_register(&D2, why, sizeof why);
        const fd_devtype *y = r_type_uid("test.press");
        float p0, p1, p2;
        w_init(), w_new();
        C(FC_ENGINE, 1, -1, y ? y->kind : 0, 0, 0, 0);
        w_render(128), p0 = g_presst[0];
        C(FC_EXPR, 1, -1, XS_PRESS, 0, 0, 0.75f), w_render(128), p1 = g_presst[0];
        C(FC_EXPR, 2, -1, XS_PRESS, 0, 0, 0.25f), w_render(128), p2 = g_presst[0];
        snprintf(d, sizeof d, "at rest %.2f, pressed %.2f, another track pressed %.2f; %d stretches; one that asks for what is not known: %s", p0, p1, p2, g_pressn, why);
        ok("an instrument from outside is handed its own track's pressure, every stretch", a && !b && p0 == 0 && fabsf(p1 - 0.75f) < 0.01f && p2 == p1 && g_pressn >= 3, d);
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
