/* SPDX-License-Identifier: MPL-2.0 */
/* Checks of ELASTICAT (docs/M0-AUDIT.md 103): Elasticat's engine as an instrument of this engine. It is put on a track
 * by the commands the page sends, given a sound as a sampler is, played through the engine's own calls, and what comes
 * out is measured. No sound card.
 *
 *   fd-elastitest */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "device.h"
#include "elasti.h"
#include "elasti_fx.h"
#define EC_TRACKS 1
#include "third_party/elasticat/ec_dsp.h"

extern fd_param EL_PAR[EL_NP];
static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
char *w_save(void);

#define NOUT (44100 * 8)
static float OUT[NOUT], OUTR[NOUT];
static long nout;
static void rec(double seconds)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    int k;
    for (i = 0; i < blocks && nout + 128 <= NOUT; i++) {
        const float *o = w_render(128);
        for (k = 0; k < 128; k++)
            OUT[nout] = o[k], OUTR[nout++] = o[128 + k];
    }
}
static double rmsof(const float *b, double a, double z)
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR), n = 0;
    double s = 0;
    for (i = ia < 0 ? 0 : ia; i < ib && i < nout; i++, n++)
        s += (double)b[i] * b[i];
    return n ? sqrt(s / (double)n) : 0;
}
static double rms(double a, double z) { return rmsof(OUT, a, z); }
static double hz(double a, double z)
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR), n = 0;
    double first = 0, last = 0;
    for (i = ia + 1; i < ib && i < nout; i++)
        if (OUT[i - 1] < 0 && OUT[i] >= 0) {
            const double at = (double)(i - 1) + (double)(-OUT[i - 1] / (OUT[i] - OUT[i - 1]));
            if (!n++)
                first = at;
            last = at;
        }
    return n > 1 ? (double)(n - 1) * FD_SR / (last - first) : 0;
}
static void note(int key, int vel) { K(FC_PAD, 1, -1, -1, key, vel, 0, 0); }
static void hush(void)
{
    int i;
    w_play(0);
    for (i = 0; i < 4; i++)
        nout = 0, rec(0.5);
    nout = 0;
}
static void set(int id, float real)         /* a value, as it is shown */
{
    const fd_param *p = &EL_PAR[id];
    float v = real;
    if (p->kind == K_CONT)
        v = p->curve == CV_EXP ? logf(real / p->min) / logf(p->max / p->min) : (real - p->min) / (p->max - p->min);
    w_set(1, DV_SOUND, id, v);
}
/* a sound handed to track 1 as a page hands one: 24 bytes of name, then its frames */
static void sound(const float *pcm, int n, const char *name)
{
    char *blob = calloc(1, 24 + sizeof(float) * (size_t)n);
    const fd_cmd k = { FC_PAD_SAMPLE, 0, 0, 1, -1, -1, -1, 0, 0, 0, 0 };
    snprintf(blob, 24, "%s", name);
    memcpy(blob + 24, pcm, sizeof(float) * (size_t)n);
    fd_cmd_apply(&k, blob, 24 + (int)sizeof(float) * n, 0);
    free(blob);
}
#define SN 88200
static float TONE[SN], STAIR[SN];
static float stair_hz(int i) { return 200.0f + 50.0f * (float)i; }

int main(void)
{
    char d[200];
    float view[EL_VIEW];
    const fd_devtype *ty;
    int i, k;
    for (i = 0; i < SN; i++) {
        const int seg = i / (SN / 16);
        TONE[i] = 0.5f * sinf(6.2831853f * 220.0f * (float)i / FD_SR);
        STAIR[i] = 0.5f * sinf(6.2831853f * stair_hz(seg) * (float)(i % (SN / 16)) / FD_SR);       /* sixteen stretches, each its own tone */
    }
    el_setup();
    w_new();
    w_master(0.8f);

    {   /* the device: its name, its values, each on a page once, labels a Move row can hold */
        int seen[EL_NP] = { 0 }, once = 1, lab = 1, n = 0;
        ty = r_type(DT_ELASTI);
        if (ty) {
            for (i = 0; i < ty->dev->npage; i++)
                for (k = 0; k < ty->dev->page[i].n; k++)
                    seen[ty->dev->page[i].ids[k]]++, n++;
            for (i = 0; i < EL_NP; i++)
                once &= seen[i] == 1, lab &= strlen(EL_PAR[i].label) <= 9 && EL_PAR[i].id == i;
        }
        snprintf(d, sizeof d, "%s, %d values on %d pages", ty ? ty->dev->name : "?", n, ty ? ty->dev->npage : 0);
        ok("ELASTICAT is a device with 115 values, each on a page once, and labels of nine letters at the most", ty && ty->dev->npar == EL_NP && EL_NP == 115 && once && lab && n == EL_NP, d);
        snprintf(d, sizeof d, "the engine asks %zu bytes, a state has %u", ec_dsp_mem_size(), (unsigned)E_ELASTI.state_size);
        ok("a state has room for an engine of one track", ec_dsp_mem_size() + 4096 < E_ELASTI.state_size, d);
    }

    w_engine(1, EN_ELASTI, 0);
    rec(0.05);
    {   /* no sound yet: silent, and nothing falls over */
        note(60, 100), rec(0.3), note(60, 0), rec(0.1);
        snprintf(d, sizeof d, "rms %.5f", rms(0, 0.4));
        ok("with no sound to read it is silent", rms(0, 0.4) < 1e-5 && P.t[1].engine == EN_ELASTI, d);
    }

    sound(TONE, SN, "TONE");
    hush();
    {   /* TRIG: the stretch at the note's pitch, for as long as the key is held */
        double f0, f1, on, off;
        set(EL_MACH, ELM_TRIG);
        note(60, 100), rec(0.5), f0 = hz(0.1, 0.45), on = rms(0.1, 0.45);
        note(60, 0), rec(0.4), off = rms(0.7, 0.9);
        nout = 0, note(72, 100), rec(0.5), f1 = hz(0.1, 0.45), note(72, 0), rec(0.3);
        snprintf(d, sizeof d, "middle C: %.1f Hz at %.3f, then %.5f; an octave up: %.1f Hz", f0, on, off, f1);
        ok("TRIG plays the sound at the note's pitch and stops when the key is let go", fabs(f0 - 220) < 2 && fabs(f1 - 440) < 4 && on > 0.05 && off < 0.002, d);
    }
    hush();
    {   /* more keys at once: chord notes */
        double one, two;
        note(60, 100), rec(0.4), one = rms(0.1, 0.4);
        note(67, 100), rec(0.4), two = rms(0.5, 0.8);
        el_view(1, view);
        note(60, 0), note(67, 0), rec(0.5);
        snprintf(d, sizeof d, "one %.3f, two %.3f, then %.5f", one, two, rms(1.1, 1.3));
        ok("TRIG: a second key held is a chord note", two > one * 1.15 && rms(1.1, 1.3) < 0.002, d);
    }
    hush();
    sound(STAIR, SN, "STAIR");
    hush();
    {   /* SLICE: a note is a slice */
        double f[3];
        set(EL_MACH, ELM_SLICE);
        note(60, 100), rec(0.1), f[0] = hz(0.01, 0.09), note(60, 0), rec(0.3);
        nout = 0, note(63, 100), rec(0.1), f[1] = hz(0.01, 0.09), note(63, 0), rec(0.3);
        nout = 0, note(60 + 16 + 5, 100), rec(0.1), f[2] = hz(0.01, 0.09), note(60 + 16 + 5, 0), rec(0.3);
        snprintf(d, sizeof d, "middle C %.0f Hz (%.0f), three up %.0f (%.0f), twenty-one up %.0f (%.0f)", f[0], stair_hz(0), f[1], stair_hz(3), f[2], stair_hz(5));
        ok("SLICE: middle C is the first slice, each key up the next, and round again past the last", fabs(f[0] - stair_hz(0)) < 6 && fabs(f[1] - stair_hz(3)) < 6 && fabs(f[2] - stair_hz(5)) < 6, d);
    }
    hush();
    {   /* S.POLY: two at once */
        int v2;
        set(EL_MACH, ELM_POLY), set(EL_POLY, 1);
        note(60, 100), note(64, 100), rec(0.05);
        el_view(1, view), v2 = (int)view[4];
        note(60, 0), note(64, 0), rec(0.4);
        snprintf(d, sizeof d, "%d voices", v2);
        ok("S.POLY sounds two slices at once", v2 == 2, d);
        set(EL_POLY, 0);
    }
    hush();
    sound(TONE, SN, "TONE");
    hush();
    {   /* LOOP: with the transport; a note opens it */
        double before, after, stopped, held, let;
        w_new(), w_master(0.8f), w_engine(1, EN_ELASTI, 0), sound(TONE, SN, "TONE");
        hush();
        set(EL_MACH, ELM_LOOP);
        w_play(1);
        rec(0.3), before = rms(0.05, 0.3);
        note(60, 100), rec(0.1), note(60, 0), rec(0.5), after = rms(0.6, 0.9);
        w_play(0);
        rec(0.5), stopped = rms(1.2, 1.4);
        nout = 0, note(60, 100), rec(0.3), held = rms(0.1, 0.3), note(60, 0), rec(0.4), let = rms(0.5, 0.7);
        snprintf(d, sizeof d, "playing, before a note %.5f, after it %.3f; stopped %.5f; then a key held %.3f, let go %.5f", before, after, stopped, held, let);
        ok("LOOP: playing, it runs once a note has opened it, and stops with the transport; stopped, a key plays it while held",
           held > 0.05 && let < 0.002 && before < 1e-4 && after > 0.05 && stopped < 0.002, d);
    }
    hush();
    {   /* every warp makes sound */
        char bad[120] = "";
        int good = 0;
        set(EL_MACH, ELM_TRIG);
        for (i = 0; i < EL_NWARP; i++) {
            double r;
            w_set(1, DV_SOUND, EL_MODE, (float)i);
            nout = 0, rec(0.3);
            nout = 0, note(60, 100), rec(0.6), r = rms(0.2, 0.6), note(60, 0), rec(0.4);
            if (r > 0.01 && r < 1.5)
                good++;
            else
                snprintf(bad + strlen(bad), sizeof bad - strlen(bad), " %s %.4f", EL_PAR[EL_MODE].choices[i], r);
        }
        w_set(1, DV_SOUND, EL_MODE, 0);
        snprintf(d, sizeof d, "%d of %d sound%s%s", good, EL_NWARP, bad[0] ? "; not:" : "", bad);
        ok("each of the thirteen warps makes sound", good == EL_NWARP, d);
    }
    hush();
    {   /* values: level, pitch, the filter */
        double full, half, f, open, shut;
        note(60, 100), rec(0.4), full = rms(0.1, 0.4), note(60, 0), rec(0.3);
        set(EL_LEVEL, 40);
        nout = 0, note(60, 100), rec(0.4), half = rms(0.1, 0.4), note(60, 0), rec(0.3);
        set(EL_LEVEL, 78.74f), set(EL_PITCH, 12);
        nout = 0, note(60, 100), rec(0.4), f = hz(0.1, 0.4), open = rms(0.1, 0.4), note(60, 0), rec(0.3);
        set(EL_CUT, 60);
        nout = 0, note(60, 100), rec(0.4), shut = rms(0.2, 0.4), note(60, 0), rec(0.3);
        set(EL_CUT, 20000), set(EL_PITCH, 0);
        snprintf(d, sizeof d, "level 79: %.3f, 40: %.3f; pitch +12: %.1f Hz; cutoff open %.3f, at 60 Hz %.4f", full, half, f, open, shut);
        ok("LEVEL, PITCH and CUTOFF do what they say", half < full * 0.6 && half > full * 0.4 && fabs(f - 440) < 4 && shut < open * 0.2, d);
    }
    hush();
    {   /* a value past the thirty-second, undone and done again */
        fd_reply r;
        const fd_cmd k = { FC_PARAM_SET, 0, 0, 1, -1, DV_SOUND, -1, EL_M3, -1, 0, 0.6f };
        const float was = P.t[1].synth[EL_M3];
        float is, un;
        fd_cmd_apply(&k, 0, 0, &r), is = P.t[1].synth[EL_M3];
        K(FC_UNDO, -1, -1, -1, 0, 0, 0, 0), un = P.t[1].synth[EL_M3];
        K(FC_UNDO, -1, -1, -1, 1, 0, 0, 0);
        snprintf(d, sizeof d, "MACRO 3 (value %d): %.2f, set %.2f, undone %.2f, again %.2f", EL_M3, was, is, un, P.t[1].synth[EL_M3]);
        ok("a value past the thirty-second is set, undone and done again", fabsf(is - 0.6f) < 1e-4f && fabsf(P.t[1].synth[EL_M3] - 0.6f) < 1e-4f, d);
    }
    {   /* a step's lock is the track's value from its note to the next */
        double a, b;
        w_set(1, DV_SOUND, EL_MACH, ELM_TRIG);
        w_bpm(120);
        w_toggle(1, 0, 0, 60), w_toggle(1, 0, 4, 60);
        w_lock(1, 0, 4, EL_LEVEL, 0.2f);
        hush();
        rec(1.5), nout = 0;
        K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0), w_play(1);
        rec(1.0);
        w_play(0);
        a = rms(0.02, 0.1), b = rms(0.52, 0.6);
        snprintf(d, sizeof d, "step 1 %.3f, step 5 with LEVEL locked at 20: %.3f", a, b);
        ok("a step's lock on LEVEL is heard on its note", a > 0.05 && b < a * 0.45 && b > a * 0.1, d);
        w_toggle(1, 0, 0, 60), w_toggle(1, 0, 4, 60);
    }
    hush();
    {   /* the project file: the device, all its values, and nothing lost when it is read again */
        char *txt = w_save(), *copy = txt ? strdup(txt) : 0;
        float keep[EL_NP];
        int same = 1;
        set(EL_GSIZE, 120), set(EL_MODE, 3), w_set(1, DV_SOUND, EL_MOD0 + 3, 9);
        txt = w_save(), free(copy), copy = txt ? strdup(txt) : 0;
        memcpy(keep, P.t[1].synth, sizeof keep);
        w_new();
        if (copy) {
            const fd_cmd k = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            fd_reply r;
            fd_cmd_apply(&k, copy, (int)strlen(copy), &r);
        }
        for (i = 0; i < EL_NP; i++)
            same &= fabsf(P.t[1].synth[i] - keep[i]) < 1e-4f;
        snprintf(d, sizeof d, "the file names it: %s; read again: engine %d, WARP %d, MOD 2 SRC %d", copy && strstr(copy, "\"type\":27") ? "yes" : "no", P.t[1].engine,
                 (int)P.t[1].synth[EL_MODE], (int)P.t[1].synth[EL_MOD0 + 3]);
        ok("a project keeps ELASTICAT and its 115 values", copy && strstr(copy, "\"type\":27") && P.t[1].engine == EN_ELASTI && same, d);
        free(copy);
    }
    {   /* Elasticat's effect machines as effects (elasti_fx.c): each on a track that holds a note of SUB's */
        static float DRY[44100];
        int bad = 0, quiet = 0, same = 0, mixbad = 0, longn = 0, k2, st0, st1, st2;
        char who[120] = "", whomix[120] = "";
        double dry;
        for (k2 = -1; k2 < ECF_N; k2++) {
            const fd_devtype *y = k2 < 0 ? 0 : r_type_ins(IN_ECF + k2);
            double wet, diff = 0, zero = 0, mixed;
            long j;
            w_new();
            for (i = 0; i < FD_NT; i++)
                w_set(i, DV_MIX, MX_S1, 0), w_set(i, DV_MIX, MX_S2, 0);
            if (k2 >= 0) {
                if (!y || y->type != DT_ECF + k2 || strlen(y->dev->name) > 9) { bad++; continue; }
                for (i = 0; i < y->dev->npar; i++)
                    longn += strlen(y->dev->par[i].label) > 9;
                w_insadd(1, -1, IN_ECF + k2);
                if (k2 == 10) w_set(1, DV_INS1, 1, 0);          /* DJ EQ is flat until a band is moved: MID all the way down */
                if (k2 == 16) w_set(1, DV_INS1, 0, 1);          /* LIMIT lets a quiet sound by until GAIN pushes it */
            }
            nout = 0;
            rec(0.3);                                           /* its memory comes from another thread's hands, and the machine fades in */
            note(48, 100);
            nout = 0;
            rec(1.0);
            if (k2 < 0) { memcpy(DRY, OUT, sizeof DRY); dry = rms(0.2, 1.0); continue; }
            wet = rms(0.2, 1.0);
            for (j = 8820; j < 44100; j++) {
                if (!(OUT[j] == OUT[j]) || fabsf(OUT[j]) > 4) zero = 1e9;
                diff += (double)(OUT[j] - DRY[j]) * (OUT[j] - DRY[j]);
            }
            diff = sqrt(diff / (44100 - 8820));
            if (zero > 0 || wet < dry * 0.02) quiet++, snprintf(who + strlen(who), sizeof who - strlen(who), " %s(%.3f)", y->dev->name, wet);
            else if (diff < dry * 0.02) same++, snprintf(who + strlen(who), sizeof who - strlen(who), " %s=dry", y->dev->name);
            note(48, 0);
            w_set(1, DV_INS1, y->dev->npar - 1, 0);             /* MIX at nothing: the sound as it came */
            rec(0.6);
            note(48, 100);
            nout = 0;
            rec(1.0);
            mixed = rms(0.2, 1.0);
            if (fabs(mixed - dry) > dry * 0.08) mixbad++, snprintf(whomix + strlen(whomix), sizeof whomix - strlen(whomix), " %s(%.3f)", y->dev->name, mixed);
        }
        snprintf(d, sizeof d, "%d of 17 missing or misnamed, %d labels too long for the Move", bad, longn);
        ok("Elasticat's seventeen effect machines are effects in the list, each named in nine letters or fewer", !bad && !longn, d);
        snprintf(d, sizeof d, "dry %.3f; silent or not a number:%s%s; no different from dry:%s", dry, quiet ? "" : " none", quiet ? who : "", same ? who : " none");
        ok("each makes sound of the sound it is given, and changes it", !quiet && !same, d);
        snprintf(d, sizeof d, "not the dry level:%s", mixbad ? whomix : " none");
        ok("with MIX at nothing each gives back the sound as it came", !mixbad, d);
        w_new();
        st0 = x_states();
        for (k2 = 0; k2 < 4; k2++)
            w_insadd(1, -1, IN_ECF + 4 * k2);
        rec(0.5);
        st1 = x_states();
        for (k2 = 3; k2 >= 0; k2--)
            K(FC_INSERT_SET, 1, -1, -1, k2, 0, 0, 0);
        rec(0.3);
        st2 = x_states();
        snprintf(d, sizeof d, "large states: %d before, %d with four of them, %d after, %d still waited for", st0, st1, st2, x_waiting());
        ok("four in one chain each get their memory, and give it back when they go", st1 == st0 + 4 && st2 == st0 && !x_waiting(), d);
        {
            char *txt, *copy;
            float keep;
            w_new();
            w_insadd(2, -1, IN_ECF + 12);
            w_set(2, DV_INS1, 2, 0.75f);
            keep = P.t[2].insp[0][2];
            txt = w_save(), copy = txt ? strdup(txt) : 0;
            w_new();
            if (copy) {
                const fd_cmd kk = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
                fd_reply r;
                fd_cmd_apply(&kk, copy, (int)strlen(copy), &r);
            }
            snprintf(d, sizeof d, "the file names it: %s; read again: kind %d, WOW %.2f (was %.2f)", copy && strstr(copy, "\"type\":92") ? "yes" : "no", P.t[2].ins[0], P.t[2].insp[0][2], keep);
            ok("a project keeps one of them and its values", copy && strstr(copy, "\"type\":92") && P.t[2].ins[0] == IN_ECF + 12 && fabsf(P.t[2].insp[0][2] - keep) < 1e-4f && fabsf(keep - 0.75f) < 1e-4f, d);
            free(copy);
        }
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
