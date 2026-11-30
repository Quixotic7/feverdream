/* SPDX-License-Identifier: MPL-2.0 */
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
    val(t, at, 0, (float)time, -1), val(t, at, 1, fb, -1), val(t, at, 3, 0, -1), val(t, at, 4, mix, -1);
}

int main(void)
{
    static float dry[44100 * 2];
    char d[240];
    long on[16];
    float pk;
    int n, i, base;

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
    delay_at(0, 4, 0, 1);                               /* an eighth: 11025 */
    delay_at(0, 6, 0, 1);                               /* a quarter: 22050 */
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
    ok("a step can lock an effect's fifth value", n == 3 && labs(on[1] - 22050) <= 40 && labs(on[2] - 44100) <= 40 && P.t[0].clip[0].nl == 1, d);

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
           && b.t[2].insp[0][0] == 3 && fabsf(b.t[2].insp[0][4] - 0.42f) < 1e-4f && fabsf(b.t[2].insp[1][3] - 0.77f) < 1e-4f && b.t[2].id_ins[0] == a.t[2].id_ins[0], d);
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
        snprintf(d, sizeof d, "level %.3f as SUB, %.3f as FM, %.3f after undo; the device was %u, then %u, then %u again; %d instruments hold state throughout; SUB shows its envelope (%d), FM none (%d)",
                 sub, fm, back, (unsigned)was, (unsigned)now, (unsigned)P.t[1].id_src, after, env_sub, env_fm);
        ok("a synth swapped for another is another device with its own voices, and undo brings the first back", sub > 0.01f && fm > 0.01f && back > 0.01f && now != was && P.t[1].id_src == was && P.t[1].engine == EN_SUB
           && after == synths && d_states() == synths && env_sub >= 0 && env_fm == -1, d);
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

    /* ---- every kind is in the registry with a state of a known size */
    {
        const fd_devtype *dl = r_type(DT_DELAY_INS), *rv = r_type(DT_REVERB_INS);
        snprintf(d, sizeof d, "DELAY has %d values and the panel \"%s\"; REVERB has %d and \"%s\"; a place has room for %d", dl ? dl->dev->npar : 0, dl ? dl->panel : "", rv ? rv->dev->npar : 0, rv ? rv->panel : "", FD_INSP);
        ok("the delay and the reverb are kinds of effect in the registry", dl && rv && dl->dev->npar == 5 && rv->dev->npar == 5 && dl->kind == IN_DELAY && rv->kind == IN_REVERB && FD_INSP >= 16, d);
    }

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
