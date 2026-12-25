/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the values under a sounding note (docs/M0-AUDIT.md 811). What moves a value is heard as if its knob had been turned to the same places: a lane of
 * the arrangement, the hand's wheels and pressure, a modulator, on every value of every instrument, of a sampler and of a kit's pads, for a note that is held
 * and for one struck meanwhile. The knob turned by PARAM_SET, 32 frames at a time, is what each is compared with. And what stands over what: a step's lock,
 * then a clip's own lane, then the arrangement's lane, then the knob; the modulators, the hand and the macros on top of the last two. No sound card.
 *
 *   fd-valuetest DIR [part]     DIR: an empty folder, to write MULTI's and ZONES' sound into */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "device.h"
#include "evil.h"
#include "june.h"
#include "elasti.h"
#include "multi.h"
#include "quartet.h"
#include "scenes.h"
#include "strum.h"
#include "tone.h"
#include "waves.h"

static int failed;
static char d[900];
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static int CP(int op, int t, int pad, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, FD_CF_CONT, 0, (int16_t)t, -1, -1, (int16_t)pad, a, b, dd, v };
    fd_reply r;
    return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000;
}
#define C(op, t, a, b, dd, v) CP(op, t, -1, a, b, dd, v)
#define CC(op, t, c, a, b, dd, v) K(op, t, c, -1, a, b, dd, v)

/* ------------------------------------------------ what is listened to: the sum of both sides, and that no number of it is none */
#define NOUT (44100 * 6)
static float OUT[NOUT], A1[NOUT], A2[NOUT], A3[NOUT];
static long nout, nbad;
static void (*g_each)(void);                            /* called before every 32 frames */
static void rec(double seconds)
{
    long n = (long)(seconds * FD_SR / 32 + 0.5);
    int k;
    while (n-- > 0 && nout + 32 <= NOUT) {
        const float *o;
        mu_service();
        if (g_each)
            g_each();
        o = w_render(32);
        for (k = 0; k < 32; k++) {
            const float v = o[k] + o[128 + k];
            nbad += !(fabsf(v) < 100);
            OUT[nout++] = v;
        }
    }
}
static double apart_at(const float *a, const float *b, double from, double to)     /* the most two recordings differ by, between two times */
{
    double m = 0;
    long i;
    for (i = (long)(from * FD_SR); i < (long)(to * FD_SR) && i < nout; i++)
        m = fabs((double)a[i] - b[i]) > m ? fabs((double)a[i] - b[i]) : m;
    return m;
}
static double apart(const float *a, const float *b) { return apart_at(a, b, 0, 1e4); }
static double power(const float *a, double from, double to)
{
    double s = 0;
    long i, n = 0;
    for (i = (long)(from * FD_SR); i < (long)(to * FD_SR) && i < nout; i++, n++)
        s += (double)a[i] * a[i];
    return n ? sqrt(s / (double)n) : 0;
}
#define KEEP(x) memcpy(x, OUT, sizeof x)

/* ------------------------------------------------ the instruments: the engine's own by their number, then a sampler and two kinds of pad */
enum { SAMPLER = -1, PAD = -2, DRUM = -3 };
static const char *DIR;
static const char *name_of(int e) { return e == SAMPLER ? "SAMPLER" : e == PAD ? "KIT PAD" : e == DRUM ? "DRUM SYNTH" : FD_ENGINE_NAME[e]; }
static float saw(long i)                                /* middle C, its overtones to the top: a filter, a level and a pitch are all heard on it */
{
    double v = 0;
    int h;
    for (h = 1; h * 261.6256 < 15000; h++)
        v += sin(2 * M_PI * 261.6256 * h * (double)i / FD_SR) / h * 0.3;
    return (float)v;
}
#define SECS 3
static float SAW[FD_SR * SECS];
static void wav(const char *path)
{
    const int n = FD_SR * SECS, bytes = n * 2;
    uint8_t h[44] = "RIFF....WAVEfmt ";
    FILE *f = fopen(path, "wb");
    int i;
    if (!f)
        return;
#define W32(p, v) ((p)[0] = (uint8_t)(v), (p)[1] = (uint8_t)((v) >> 8), (p)[2] = (uint8_t)((v) >> 16), (p)[3] = (uint8_t)((v) >> 24))
    W32(h + 4, 36 + bytes), W32(h + 16, 16), h[20] = 1, h[22] = 1, W32(h + 24, FD_SR), W32(h + 28, FD_SR * 2), h[32] = 2, h[34] = 16;
    memcpy(h + 36, "data", 4), W32(h + 40, bytes);
    fwrite(h, 1, 44, f);
    for (i = 0; i < n; i++) {
        const int16_t v = (int16_t)(SAW[i] * 32000);
        fputc(v & 255, f), fputc((v >> 8) & 255, f);
    }
    fclose(f);
}
static void sound(int place)
{
    static char blob[24 + 4 * FD_SR * SECS];
    const fd_cmd k = { FC_PAD_SAMPLE, 0, 0, 0, -1, -1, -1, place, 0, 0, 0 };
    fd_reply r;
    snprintf(blob, 24, "SAW");
    memcpy(blob + 24, SAW, sizeof SAW);
    fd_cmd_apply(&k, blob, (int)sizeof blob, &r);
}
static uint32_t inst_of(int e) { return e == PAD || e == DRUM ? P.t[0].slot[0].id : P.t[0].id_src; }
static int key_of(int e) { return e == PAD || e == DRUM ? 36 : 60; }
static void put(uint32_t inst, int id, float v) { K(FC_PARAM_SET, 0, -1, -1, id, -1, (int)inst, v); }
/* what each is made to sound like, and the value most of the checks turn: how bright it is, or how loud */
typedef struct { int e, id; float lo, hi; struct { int id; float v; } set[6]; } main_t;
static const main_t MAIN[] = {
    { EN_SUB, SY_CUT, 0.3f, 0.7f, { { SY_ENV, 0.5f }, { SY_AS, 1 }, { SY_FS, 1 } } },
    { EN_FM, FM_INDEX, 0.1f, 0.5f, { { FM_IENV, 0 }, { FM_AS, 1 } } },
    { EN_PLUCK, PL_DAMP, 0.2f, 0.6f, { { PL_DECAY, 1 } } },
    { EN_MULTI, MU_CUT, 0.4f, 0.8f, { { MU_REL, 0.3f } } },
    { EN_TONE, 34, 0.4f, 0.8f, { { 15, 90 }, { 19, 60 }, { 44, 127 } } },
    { EN_ELASTI, EL_CUT, 0.4f, 0.8f, { { EL_LEVEL, 0.8f } } },
    { EN_ZONES, MU_CUT, 0.4f, 0.8f, { { MU_REL, 0.3f } } },
    { EN_JUNE, JU_FREQ, 0.35f, 0.75f, { { JU_CHORUS, 0 }, { JU_PWMBY, JU_BY_MAN } } },
    { EN_QUARTET, QT_CUT, 0.3f, 0.7f, { { QT_AS, 1 } } },
    { EN_WAVES, 29, 0.4f, 0.8f, { { 44, 1 } } },
    { EN_STRUM, ST_DAMP, 0.2f, 0.8f, { { ST_DECAY, 1 } } },
    { EN_EVIL, EV_LEVEL, 0.2f, 0.6f, { { EV_ENV(0, 2), 15 } } },
    { EN_BRACKISH, BK_WATER, 0.3f, 0.7f, { { BK_RING, 0.9f } } },
    { SAMPLER, SM_CUT, 0.4f, 0.8f, { { SM_MODE, 1 }, { SM_FILT, 1 } } },
    { PAD, SM_CUT, 0.4f, 0.8f, { { SM_MODE, 1 }, { SM_FILT, 1 } } },
    { DRUM, DR_LEVEL, 0.2f, 0.6f, { { DR_DECAY, 1 } } },
};
#define NMAIN (int)(sizeof MAIN / sizeof MAIN[0])
static const main_t *main_of(int e) { int i; for (i = 0; i < NMAIN; i++) if (MAIN[i].e == e) return &MAIN[i]; return 0; }
static int g_on;                                        /* setup makes its project in the engine as it stands, not in one begun again */
static void setup(int e)
{
    const main_t *m = main_of(e);
    char p[700], s[900];
    int i;
    g_each = 0;
    srand(1);
    if (!g_on)
        w_init();
    w_new(), w_bpm(240), w_master(0.3f), nout = 0;
    C(FC_LAUNCH_AT, -1, 2, 0, 0, 0);
    snprintf(p, sizeof p, "%s/saw.wav", DIR);
    if (e == SAMPLER)
        C(FC_TRACK_TYPE, 0, TY_SAMPLER, 0, 0, 0), sound(0);
    else if (e == PAD || e == DRUM)
        C(FC_TRACK_TYPE, 0, TY_KIT, 0, 0, 0), C(FC_PAD_SOURCE, 0, 0, e == DRUM ? SRC_DRUM : SRC_SAMPLE, 0, 0);
    else
        C(FC_TRACK_TYPE, 0, TY_SYNTH, 0, 0, 0), C(FC_ENGINE, 0, e, 0, 0, 0);
    if (e == PAD || e == EN_ELASTI)
        sound(0);
    if (e == EN_MULTI) {
        const fd_cmd k = { FC_PAD_FILE, 0, 0, 0, -1, -1, -1, 0, 0, 0, 0 };
        fd_reply r;
        FILE *f;
        snprintf(s, sizeof s, "%s/saw.sfz", DIR);
        if ((f = fopen(s, "w")))
            fputs("<region> sample=saw.wav lokey=0 hikey=127 pitch_keycenter=60\n", f), fclose(f);
        fd_cmd_apply(&k, s, (int)strlen(s), &r);
        mu_follow();
    }
    if (e == EN_ZONES) {
        const fd_cmd k = { FC_ZONE, 0, 0, 0, -1, -1, -1, 1, 0, 127, 0 };
        fd_reply r;
        fd_cmd_apply(&k, p, (int)strlen(p), &r);
        C(FC_ZONE, 0, 0, 0, ZF_ROOT, 60);
        mu_follow(), rec(0.05), mu_follow();
    }
    for (i = 0; m && i < 6 && (m->set[i].id || m->set[i].v != 0); i++)
        put(inst_of(e), m->set[i].id, m->set[i].v);
    rec(0.1), nout = 0;
}

/* ------------------------------------------------ the notes, the arrangement and its lanes. A step is 62.5 ms, 0.0625 s */
#define ST 0.0625
static void note(int step, int key, int vel, float len) { CC(FC_NOTE_PUT, 0, 0, step, key, vel, len * 24); }
static void clip(int len) { CC(FC_CLIP_LEN, 0, 0, len, 0, 0, 0); }
static void two_notes(int e)                            /* one held for eight steps, one struck on the fifth */
{
    clip(8), note(0, key_of(e), 100, 8);
    if (e != PAD && e != DRUM)
        note(4, key_of(e) + 7, 100, 4);
    else
        note(6, key_of(e), 100, 2);
}
static fd_tline TL;                                     /* the line a value goes along: the arrangement's lane has it, or the knob is turned along it by the same sum */
static int TLJ;
static void line(float v0, float v1, int jump)
{
    memset(&TL, 0, sizeof TL);
    TL.napt = 2, TL.apt[0].pos = 0, TL.apt[0].v = v0, TL.apt[1].pos = (uint16_t)(jump ? 4 : 8), TL.apt[1].v = v1, TLJ = jump;
}
static float along(void)
{
    float ap = 0;
    int has;
    q_arr_pos(&ap);
    return m_apt_value(&TL, 0, ap, TLJ, &has);
}
static int lane_on(int h, uint32_t inst, int param)     /* that line, as a lane on the timeline of track or strip h */
{
    const int l = C(FC_ARR_ALANE, h, 0, param, (int)inst, 0);
    if (l < 0)
        return -1;
    CP(FC_ARR_LANE, h, l, 0, 0, 0, TL.apt[0].v), CP(FC_ARR_LANE, h, l, 0, 0, TL.apt[1].pos, TL.apt[1].v);
    return l;
}
static uint32_t F_inst;
static int F_id;
static void turning(void) { put(F_inst, F_id, along()); }
static void turn(uint32_t inst, int id) { F_inst = inst, F_id = id, g_each = turning; }
static void arrange(void) { C(FC_ARR_LAY, 0, 0, 8, 0, 0), C(FC_ARR_BACK, -1, 0, 0, 0, 0), C(FC_ARR_SEEK, -1, 0, 0, 0, 0), w_play(1), nout = 0; }
static void session(void) { K(FC_LAUNCH, 0, 0, -1, 1, 0, 0, 0), w_play(1), nout = 0; }
static void lock(uint32_t inst, int id, int step, float v) { CC(FC_PARAM_SET, 0, 0, id, step, (int)inst, v); }
static void mode(uint32_t inst, int id, int m) { CC(FC_LANE_MODE, 0, 0, id, m, (int)inst, 0); }
static int map(uint32_t inst, int id, int layer, int src, float a) { return C(FC_MAP, 0, id, layer + 16 * src, (int)inst, a) != -1000; }
static void lfo(uint32_t inst, int id, float a) { C(FC_MOD, 0, 1, -1, MO_LFO, 0), put(P.t[0].id_mod[0], 1, 0.6f), map(inst, id, ML_MOD, 0, a); }

/* ------------------------------------------------ every value: a lane of the arrangement, and the hand's pressure, each against the knob turned */
enum { STILL, KNOB, LANE, PRESS, KPRESS, NHOW };
#define PBASE 0.25f
#define PBY 0.5f
static float g_press;
static void pressing(void) { float ap = 0; q_arr_pos(&ap), g_press = ap / 8, md_expr_set(0, XS_PRESS, g_press); }
static void pressed_knob(void) { float v; pressing(), v = PBASE + PBY * g_press, put(F_inst, F_id, v); }
static void bar(int e, int id, int how)
{
    uint32_t inst;
    setup(e), inst = inst_of(e), two_notes(e);
    put(inst, id, how == PRESS || how == KPRESS ? PBASE : TL.apt[0].v);
    if (how == LANE)
        lane_on(0, inst, id);
    if (how == PRESS)
        map(inst, id, ML_EXP, XS_PRESS, PBY);
    rec(0.02), arrange();
    F_inst = inst, F_id = id;
    g_each = how == KNOB ? turning : how == PRESS ? pressing : how == KPRESS ? pressed_knob : 0;
    rec(8 * ST - 0.01);
    g_each = 0;
}
static void every(int e, int what)                      /* what: LANE or PRESS */
{
    const int want = what, knob = what == LANE ? KNOB : KPRESS;
    int k, npar, hit = 0, off = 0, first = -1, chance = 0, none = 0;
    double worst = 0;
    char n[200];
    line(0, 0, 0);
    setup(e), npar = dev_of(0, DV_SOUND)->npar;
    for (k = 0; k < npar; k++) {
        const fd_param *q = &dev_of(0, DV_SOUND)->par[k];
        const int id = q->id, cont = q->kind == K_CONT;
        double moved, by;
        setup(e);
        if (what == LANE ? !m_lane_param(&P, 0, inst_of(e), id) : m_map_why(&P, 0, inst_of(e), id, ML_EXP, XS_PRESS) != 0) {
            none++;
            continue;
        }
        line(cont ? 0.25f : q->min, cont ? 0.75f : q->max, !cont);
        bar(e, id, knob), KEEP(A1);
        bar(e, id, STILL), moved = apart(A1, OUT);
        if (moved < 1e-4)
            continue;                                   /* (nothing hears it as these are made) */
        bar(e, id, knob);
        if (apart(A1, OUT) != 0) {                      /* (its noise goes on from where the last one left it: no two are the same) */
            chance++;
            continue;
        }
        bar(e, id, want), by = apart(A1, OUT), hit++;
        worst = by / moved > worst ? by / moved : worst;
        if (by > 0.001 * moved)
            off++, first = first < 0 ? id : first;
    }
    snprintf(n, sizeof n, what == LANE ? "%s: a lane of the arrangement on each of its values is its knob turned, for the note held and the one struck" : "%s: pressure mapped to each of its values is its knob turned as far, for the note held and the one struck", name_of(e));
    snprintf(d, sizeof d, "%d of %d are heard; %d not the same (the first %d; apart by %.2g of what turning it does at the most), %d are noise", hit, npar - none, off, first, worst, chance);
    ok(n, hit && !off, d);
}

/* ------------------------------------------------ one value of each: what moves it together, and what stands over what */
static double M;                                        /* how far apart low and high are: what every check of that instrument is measured by */
#define EASED 0.15                                       /* (a value that eases from where its knob stood is there by now: the knob it is compared with stood there all along) */
static double AGAIN;                                    /* when the second note is struck. A value that is a note's own begins where it is, one the track has is still on its way there (JUNE smooths its values
                                                         * over 15 ms): the two are the same once the note has settled, and settled() asks from a tenth of a second on */
static int settled(const float *a, double share)
{
    const double by = fmax(apart_at(a, OUT, EASED, AGAIN), apart_at(a, OUT, AGAIN + 0.1, 1e4));
    snprintf(d, sizeof d, "apart by %.4g; low from high %.4g", by, M);
    return by <= share * M && M > 1e-3;
}
static int near_(const float *a, double share, double from) { const double by = apart_at(a, OUT, from, 1e4); snprintf(d, sizeof d, "apart by %.4g; low from high %.4g", by, M); return by <= share * M && M > 1e-3; }
#define VBY (0.012f * 100 / 127)                        /* what that adds: the notes are struck at 100 */
static float g_wheel, g_from;
static void wheeling(void) { float ap = 0; q_arr_pos(&ap), g_wheel = ap / 8, md_expr_set(0, XS_WHEEL, g_wheel); }
static void wheeled_knob(void) { wheeling(), put(F_inst, F_id, g_from + 0.4f * g_wheel); }     /* the knob as far as the wheel would take it */
#define MBY 0.2f                                        /* a macro that moves the value by so much from where its knob stood when it was mapped, turned through all of its way */
static int F_h;                                         /* whose macro */
static void macroing(void) { float ap = 0; q_arr_pos(&ap), C(FC_MACRO, F_h, 0, 0, 0, ap / 8); }
static void macroed_knob(void) { float ap = 0; q_arr_pos(&ap), put(F_inst, F_id, g_from + MBY * ap / 8); }
static void over(int e)
{
    const main_t *m = main_of(e);
    const int id = m->id, key = key_of(e);
    const float lo = m->lo, hi = m->hi, mid = (lo + hi) / 2;
    const char *const w = name_of(e);
    uint32_t in;
    char n[200];
#define START(v) (setup(e), in = inst_of(e), two_notes(e), put(in, id, v), F_inst = in, F_id = id)
#define RUN() (rec(0.02), arrange(), rec(8 * ST - 0.01), g_each = 0)
#define SAY(...) snprintf(n, sizeof n, __VA_ARGS__)
    AGAIN = (e == PAD || e == DRUM ? 6 : 4) * ST;
    /* what the knob does by itself, at rest and turned halfway along */
    START(hi), RUN(), KEEP(A1), START(lo), RUN(), KEEP(A2), M = apart(A1, OUT);
    if (e == EN_PLUCK)
        M = apart_at(A1, A2, 0.1, 0.4);
    /* the order: step, clip's lane, timeline's lane, knob */
    line(mid, mid, 0);
    START(lo), lane_on(0, in, id), lock(in, id, 0, hi), lock(in, id, e == PAD || e == DRUM ? 6 : 4, hi), RUN();
    SAY("%s: a step's lock is over the arrangement's lane", w), ok(n, near_(A1, 0.01, EASED), d);
    START(lo), lane_on(0, in, id), lock(in, id, 0, hi), mode(in, id, LANE_HOLD), RUN();
    SAY("%s: a clip's own lane is over the arrangement's", w), ok(n, near_(A1, 0.01, EASED), d);
    line(hi, hi, 0);
    START(lo), lane_on(0, in, id), RUN();
    SAY("%s: the arrangement's lane is over the knob", w), ok(n, near_(A1, 0.001, EASED), d);
    /* what is mapped goes on moving on top of the arrangement's lane, and not on a clip's */
    if (m_map_why(&P, 0, in, id, ML_EXP, XS_WHEEL))
        return;
    line(lo, lo, 0);
    START(lo), lfo(in, id, 0.3f), RUN(), KEEP(A3);
    START(hi), lfo(in, id, 0.3f), lane_on(0, in, id), RUN();
    SAY("%s: an LFO goes on moving a value a lane of the arrangement holds, as it moves its knob", w), ok(n, near_(A3, 0.001, EASED) && apart(A3, A2) > 0.02 * M, d);
    START(lo), lfo(in, id, 0.3f), lock(in, id, 0, hi), mode(in, id, LANE_HOLD), RUN();
    SAY("%s: a clip's own lane is over an LFO", w), ok(n, near_(A1, 0.01, EASED), d);
    START(hi), map(in, id, ML_EXP, XS_WHEEL, 0.4f), lane_on(0, in, id), rec(0.02), arrange(), g_each = wheeling, rec(8 * ST - 0.01), KEEP(A3);
    START(lo), g_from = lo, rec(0.02), arrange(), g_each = wheeled_knob, rec(8 * ST - 0.01), g_each = 0;
    SAY("%s: the mod wheel goes on moving a value a lane of the arrangement holds, for a note held too", w), ok(n, near_(A3, 0.001, EASED), d);
    md_expr_set(0, XS_WHEEL, 0);
    line(mid, mid, 0), START(lo), map(in, id, ML_MAC, 0, MBY), lane_on(0, in, id), rec(0.02), arrange(), F_h = 0, g_each = macroing, rec(8 * ST - 0.01), KEEP(A3);
    START(mid), g_from = mid, rec(0.02), arrange(), g_each = macroed_knob, rec(8 * ST - 0.01), g_each = 0;
    SAY("%s: a macro moves a value a lane of the arrangement holds as far as it moves its knob, for a note held too", w), ok(n, near_(A3, 0.001, EASED), d);
    line(lo, lo, 0);
    /* velocity mapped with next to nothing: the LFO, the knob and a lane are heard under the note all the same, as if the knob stood that little higher */
    if (e != EN_BRACKISH) {                             /* (a tank struck keeps what the strike gave it until it is struck again: it knows no held note) */
    START(lo + VBY), lfo(in, id, 0.3f), RUN(), KEEP(A3);
    START(lo), lfo(in, id, 0.3f), map(in, id, ML_EXP, XS_VEL, 0.012f), RUN();
    SAY("%s: with velocity mapped to the same value, however little, an LFO goes on moving it", w), ok(n, settled(A3, 0.01) && apart(A3, A2) > 0.02 * M, d);
    line(lo + VBY, hi + VBY, 0), START(lo + VBY), rec(0.02), arrange(), turn(in, id), rec(8 * ST - 0.01), KEEP(A3);
    line(lo, hi, 0), START(lo), map(in, id, ML_EXP, XS_VEL, 0.012f), rec(0.02), arrange(), turn(in, id), rec(8 * ST - 0.01), g_each = 0;
    SAY("%s: .. and its knob turned under the note is heard", w), ok(n, settled(A3, 0.001) && apart(A3, A2) > 0.02 * M, d);
    }
    /* a lane that lets go under a held note: the knob is heard again. The note is struck on the first step, held at `mid` on the second alone, the knob turned after */
    {
        const int kind = m->id;
        START(lo), clip(8), CC(FC_NOTE_DEL, 0, 0, 4, key + 7, 0, 0), CC(FC_NOTE_DEL, 0, 0, 6, key, 0, 0);
        put(in, kind, lo), rec(0.02), arrange(), rec(4 * ST), put(in, kind, hi), rec(4 * ST - 0.01), KEEP(A3);
        START(lo), CC(FC_NOTE_DEL, 0, 0, 4, key + 7, 0, 0), CC(FC_NOTE_DEL, 0, 0, 6, key, 0, 0);
        lock(in, id, 1, mid), mode(in, id, LANE_STEP), rec(0.02), arrange(), rec(4 * ST), put(in, id, hi), rec(4 * ST - 0.01);
        SAY("%s: a lane that has let go under a held note leaves it to the knob", w);
        snprintf(d, sizeof d, "in the last eighth of a second %.4f loud, with no lane %.4f, the knob left alone %.4f", power(OUT, 6 * ST, 7.8 * ST), power(A3, 6 * ST, 7.8 * ST), power(A2, 6 * ST, 7.8 * ST));
        ok(n, apart_at(OUT, A3, 6 * ST, 7.8 * ST) < 0.35 * M || fabs(power(OUT, 6 * ST, 7.8 * ST) / power(A3, 6 * ST, 7.8 * ST) - 1) < 0.05, d);
    }
    /* a note that is of no step: a pad struck by hand while a lane of the playing clip, or of the arrangement, holds the value */
    if (e == EN_BRACKISH)
        return;
    {
        static const char *const HOW[2] = { "a clip's own lane", "the arrangement's lane" };
        int h;
        START(hi), CC(FC_NOTE_DEL, 0, 0, -1, -1, 0, 0), clip(8), rec(0.02), session(), rec(3.3 * ST), C(FC_PAD, 0, key, 100, 0, 0), rec(3 * ST), KEEP(A3);
        for (h = 0; h < 2; h++) {
            START(lo), CC(FC_NOTE_DEL, 0, 0, -1, -1, 0, 0), clip(8);
            line(hi, hi, 0);
            if (h) lane_on(0, in, id); else lock(in, id, 0, hi), mode(in, id, LANE_HOLD);
            rec(0.02);
            if (h) arrange(); else session();
            rec(3.3 * ST), C(FC_PAD, 0, key, 100, 0, 0), rec(3 * ST);
            SAY("%s: a pad struck by hand begins where %s holds the value, not at the knob", w, HOW[h]), ok(n, near_(A3, 0.001, 0), d);
        }
    }
#undef START
#undef RUN
}

/* ------------------------------------------------ what no note carries: a track's effects and mixer, the returns' and the master's effects and MIX */
typedef struct { const char *name; int h, kind, dv, id, lane; float lo, hi; } place_t;      /* h: the track or strip whose timeline it is; lane: the mixer's value by ARR_LANE's number, -1 a device's */
static const place_t PLACES[] = {
    { "a track's effect", 0, IN_FILTER, DV_INS1, 0, -1, 0.3f, 0.7f },
    { "a track's level", 0, 0, DV_MIX, MX_LEVEL, MX_LEVEL, 0.3f, 0.7f },
    { "a track's pan", 0, 0, DV_MIX, MX_PAN, MX_PAN, 0.2f, 0.6f },
    { "a track's send", 0, 0, DV_MIX, MX_S1, MX_S1, 0.2f, 0.9f },
    { "a return's effect", FD_NT, IN_FILTER, DV_SFX(0, 1), 0, -1, 0.3f, 0.7f },
    { "a return's first effect", FD_NT, 0, DV_RETA, 0, -1, 0.3f, 0.7f },
    { "a return's level", FD_NT, 0, DV_SMIX0, 0, MX_LEVEL, 0.2f, 0.7f },
    { "a return's pan", FD_NT, 0, DV_SMIX0, 1, MX_PAN, 0.2f, 0.6f },
    { "the master's effect", FD_NT + 2, IN_FILTER, DV_SFX(2, 0), 0, -1, 0.3f, 0.7f },
};
static const place_t *Q0;
static uint32_t pl_inst(const place_t *q)               /* its device's id */
{
    fd_inst list[96];
    int i, n = r_list(&P, q->h < FD_NT ? q->h : -1, list, 96);
    if (q->dv == DV_MIX)
        return P.t[0].id_mix;
    if (DV_SMIX_S(q->dv) >= 0)
        return SX_MIX_INST(DV_SMIX_S(q->dv));
    for (i = 0; i < n; i++)
        if (r_dv(&list[i]) == q->dv)
            return list[i].id;
    return 0;
}
static float SEND = 0.9f;
static void pl_make(const place_t *q, int e, float v)
{
    setup(e), clip(8), note(0, key_of(e), 100, 8), Q0 = q;
    if (q->h >= FD_NT)
        C(FC_RETURN_SET, -1, 0, 16 + IN_CRUSH, 0, 0);
    if (q->dv == DV_INS1)
        C(FC_INSERT_ADD, 0, -1, q->kind, 0, 0);
    else if (q->kind)
        C(FC_STRIP_FX, -1, q->h - FD_NT, 0, q->kind, 0);
    if (q->h == FD_NT || q->id == MX_S1)
        K(FC_PARAM_SET, 0, -1, DV_MIX, MX_S1, -1, 0, SEND);
    K(FC_PARAM_SET, 0, -1, q->dv, q->id, -1, 0, v);
}
static void pl_put(float v) { K(FC_PARAM_SET, 0, -1, Q0->dv, Q0->id, -1, 0, v); }
static void pl_turning(void) { pl_put(along()); }
static void pl_lfo(const place_t *q, float a) { C(FC_MOD, q->h, 1, -1, MO_LFO, 0), C(FC_MAP, q->h, q->id, ML_MOD, (int)pl_inst(q), a); }
static int pl_lane(const place_t *q) { return q->lane >= 0 ? (CP(FC_ARR_LANE, q->h, -1, 0, q->lane, 0, TL.apt[0].v), CP(FC_ARR_LANE, q->h, -1, 0, q->lane, TL.apt[1].pos, TL.apt[1].v)) : lane_on(q->h, pl_inst(q), q->id); }
static void places(int e)
{
    int i;
    char n[220];
#define GO() (rec(0.1), arrange(), rec(8 * ST - 0.01), g_each = 0)
    for (i = 0; i < (int)(sizeof PLACES / sizeof PLACES[0]); i++) {
        const place_t *q = &PLACES[i];
        const float lo = q->lo, hi = q->hi;
        pl_make(q, e, hi), GO(), KEEP(A1), pl_make(q, e, lo), GO(), KEEP(A2), M = apart_at(A1, OUT, EASED, 1e4);
        line(lo, hi, 0), pl_make(q, e, lo), g_each = pl_turning, GO(), KEEP(A3);
        pl_make(q, e, lo), pl_lane(q), GO();
        SAY("%s, %s: a lane of the arrangement is its knob turned", name_of(e), q->name), ok(n, near_(A3, 0.01, EASED), d);
        line(lo, lo, 0), pl_make(q, e, lo), pl_lfo(q, 0.3f), GO(), KEEP(A3);
        pl_make(q, e, hi), pl_lfo(q, 0.3f), pl_lane(q), GO();
        SAY("%s, %s: an LFO goes on moving it over the arrangement's lane, as over its knob", name_of(e), q->name), ok(n, near_(A3, 0.01, EASED) && apart(A3, A2) > 0.02 * M, d);
        /* a macro moves it from where the lane has it, as far as it moves its knob */
        line(lo, lo, 0), pl_make(q, e, lo + MBY), GO(), KEEP(A3);
        pl_make(q, e, hi - MBY), C(FC_MAP, q->h, q->id, ML_MAC, (int)pl_inst(q), MBY), C(FC_MACRO, q->h, 0, 0, 0, 1), pl_lane(q), GO();
        SAY("%s, %s: a macro moves it over the arrangement's lane as far as it moves its knob", name_of(e), q->name), ok(n, near_(A3, 0.01, EASED) && apart(A3, A2) > 0.1 * M, d);
        /* .. and its knob touched, not turned, while knob moves go into the lanes: the macro's to turn, so nothing of it is written, and the lane is as it was (815) */
        {
            static fd_tline was;
            const fd_tline *const tl = m_tl(&P, q->h);
            int k;
            line(lo, lo, 0), pl_make(q, e, hi - MBY), C(FC_MAP, q->h, q->id, ML_MAC, (int)pl_inst(q), MBY), C(FC_MACRO, q->h, 0, 0, 0, 1), pl_lane(q), rec(0.1), arrange(), rec(ST);
            was = *tl, C(FC_REC_LANES, -1, 1, 0, 0, 0), C(FC_RECORD, -1, 1, 0, 0, 0);
            for (k = 0; k < 2; k++)
                K(FC_LANE_TOUCH, 0, -1, q->dv, !k, q->id, 0, 0), rec(3 * ST);
            C(FC_RECORD, -1, 0, 0, 0, 0), snprintf(d, sizeof d, "%d points, then %d, the last %.3f", was.napt, tl->napt, tl->apt[tl->napt - 1].v);
            SAY("%s, %s: .. its knob touched with Record on leaves the lane as it was", name_of(e), q->name), ok(n, was.napt == 2 && !memcmp(&was, tl, sizeof was), d);
        }
        /* a clip's own lane of it stands over both */
        line((lo + hi) / 2, (lo + hi) / 2, 0), pl_make(q, e, lo), pl_lfo(q, 0.3f), pl_lane(q);
        if (q->h >= FD_NT) {
            const int s = q->h - FD_NT;
            const fd_cmd k = { FC_SLOCK, FD_CF_CONT, 0, -1, -1, (int16_t)q->dv, -1, s, 0, q->id, hi };
            fd_reply r;
            C(FC_SCLIP, -1, s, 3, 8, 0), fd_cmd_apply(&k, 0, 0, &r);
            CC(FC_LANE_MODE, q->h, 0, q->id, LANE_HOLD, (int)pl_inst(q), 0), C(FC_ARR_LAY, q->h, 0, 8, 0, 0);
        } else
            lock(pl_inst(q), q->id, 0, hi), mode(pl_inst(q), q->id, LANE_HOLD);
        GO();
        SAY("%s, %s: a clip's own lane is over the arrangement's, and over an LFO", name_of(e), q->name), ok(n, near_(A1, 0.01, EASED), d);
        if (q->h < FD_NT && q->lane < 0) {              /* the hand, on an effect of the track */
            line(lo, lo, 0), pl_make(q, e, hi), pl_lane(q), C(FC_MAP, 0, q->id, ML_EXP + 16 * XS_WHEEL, (int)pl_inst(q), 0.4f), g_each = wheeling, GO(), KEEP(A3);
            line(lo, lo + 0.4f, 0), pl_make(q, e, lo), md_expr_set(0, XS_WHEEL, 0), g_each = pl_turning, GO();
            SAY("%s, %s: the mod wheel goes on moving it over the arrangement's lane", name_of(e), q->name), ok(n, near_(A3, 0.01, EASED) && apart(A3, A2) > 0.1 * M, d);
        }
    }
    md_expr_set(0, XS_WHEEL, 0);
#undef GO
}

/* ------------------------------------------------ a kit's pad: its PITCH, and where it goes */
static uint32_t strip_id(void) { return P.t[0].slot[0].sid; }
static void morph(int id)                        /* for MORPH: a second layer, another drum, and the pad's hits shared out by it */
{
    if (id != PS_MORPH)
        return;
    C(FC_PAD_SOURCE, 0, 64, SRC_DRUM, 2, 0);
    put(strip_id(), PS_MODE, PM_MORPH);
}
static void pads(int e)
{
    char n[220];
    int i;
    int id = PS_PITCH;
#define PADS(v) (setup(e), two_notes(e), morph(id), put(strip_id(), id, v), F_inst = strip_id(), F_id = id)
#define RUN() (rec(0.02), arrange(), rec(8 * ST - 0.01), g_each = 0)
    for (i = 0; i < 2; i++) {
        const char *const w = i ? "MORPH" : "PITCH";
        const float lo = i ? 0 : -12, hi = i ? 1 : 7;
        id = i ? PS_MORPH : PS_PITCH;
        PADS(hi), RUN(), KEEP(A1), PADS(lo), RUN(), KEEP(A2), M = apart(A1, OUT);
        line(lo, hi, !i), PADS(lo), g_each = turning, RUN(), KEEP(A3);
        PADS(hi), lane_on(0, strip_id(), id), RUN();
        SAY("%s: a lane of the arrangement on the pad's %s is its knob turned", name_of(e), w), ok(n, near_(A3, 0.001, 0) && apart(A3, A2) > 0.02 * M, d);
        line(lo, lo, !i), PADS(lo), lane_on(0, strip_id(), id), lock(strip_id(), id, 0, hi), lock(strip_id(), id, 6, hi), RUN();
        SAY("%s: a step's lock on the pad's %s is over the arrangement's lane", name_of(e), w), ok(n, near_(A1, 0.001, 0), d);
        PADS(lo), lane_on(0, strip_id(), id), lock(strip_id(), id, 0, hi), mode(strip_id(), id, LANE_HOLD), RUN();
        SAY("%s: a clip's own lane on the pad's %s is over the arrangement's", name_of(e), w), ok(n, near_(A1, 0.001, 0), d);
    }
    id = PS_PITCH;
    /* twelve semitones down is twelve, by the knob, by a lock and by a lane: the device's own pitch says so. (A whole number below nothing was kept one too high, and a lane's
     * point below nothing as nothing: 811) */
    {
        const int own = e == DRUM ? DR_PITCH : SM_TUNE;
        PADS(0), put(inst_of(e), own, e == DRUM ? P.t[0].slot[0].d[DR_PITCH] - 12 : 0.25f), RUN(), KEEP(A1), PADS(0), RUN(), KEEP(A2), M = apart(A1, OUT);
        PADS(-12), RUN(), SAY("%s: PITCH turned to -12 is twelve semitones down", name_of(e)), ok(n, near_(A1, 0.001, 0), d);
        PADS(0), lock(strip_id(), PS_PITCH, 0, -12), lock(strip_id(), PS_PITCH, 6, -12), RUN(), SAY("%s: .. and by a lock on the step", name_of(e)), ok(n, near_(A1, 0.001, 0), d);
        line(-12, -12, 1), PADS(0), lane_on(0, strip_id(), PS_PITCH), RUN(), SAY("%s: .. and by a lane of the arrangement", name_of(e)), ok(n, near_(A1, 0.001, 0), d);
    }
#undef PADS
}

/* ------------------------------------------------ the notes themselves: two at once, one after another on the same key, and what ends it all */
static void notes(int e)
{
    const main_t *m = main_of(e);
    const int id = m->id, key = key_of(e), kit = e == PAD || e == DRUM, one = e == EN_STRUM || e == EN_BRACKISH;
    const float lo = m->lo, hi = m->hi;
    uint32_t in;
    char n[220];
    int i;
#define START(v) (setup(e), in = inst_of(e), clip(8), put(in, id, v), F_inst = in, F_id = id)
    START(hi), note(0, key, 100, 8), RUN(), KEEP(A1), START(lo), note(0, key, 100, 8), RUN(), KEEP(A2), M = apart(A1, OUT);
    /* a ramp so slow that no stretch of it is a step: the note held hears it all the same */
    line(lo, lo + 0.1f, 0);
    START(lo), note(0, key, 100, 8), rec(0.02), arrange(), turn(in, id), rec(8 * ST - 0.01), g_each = 0, KEEP(A3);
    START(lo), note(0, key, 100, 8), lane_on(0, in, id), RUN();
    SAY("%s: a slow ramp moves a held note", name_of(e)), ok(n, near_(A3, 0.001, EASED) && apart(A3, A2) > 0.02 * M, d);
    /* a step's lock with no note on it is taken by what sounds */
    START(lo), note(0, key, 100, 8), rec(0.02), arrange(), rec(2 * ST), put(in, id, hi), rec(6 * ST - 0.01), KEEP(A3);
    START(lo), note(0, key, 100, 8), lock(in, id, 2, hi), RUN();
    snprintf(d, sizeof d, "from the knob turned there %.4g, from no lock %.4g; low from high %.4g", apart_at(A3, OUT, 2 * ST + EASED, 8 * ST), apart_at(A3, A2, 2 * ST + 0.01, 8 * ST), M);
    SAY("%s: a lock on a step with no note is taken by the note that sounds", name_of(e)), ok(n, apart_at(A3, OUT, 2 * ST + EASED, 8 * ST) < 0.05 * M && apart_at(A3, A2, 2 * ST + 0.01, 8 * ST) > 0.02 * M, d);
    if (!m_map_why(&P, 0, in, id, ML_EXP, XS_PRESS)) {
        /* a step's own lock stands over the hand */
        START(hi), note(0, key, 100, 8), rec(0.02), arrange(), g_each = pressing, rec(8 * ST - 0.01), g_each = 0, KEEP(A3);      /* (what an instrument does with pressure by itself, JUNE's lever, it does in both) */
        START(lo), note(0, key, 100, 8), lock(in, id, 0, hi), map(in, id, ML_EXP, XS_PRESS, 0.3f), rec(0.02), arrange(), g_each = pressing, rec(8 * ST - 0.01), g_each = 0;
        SAY("%s: a step's lock is over the hand's pressure, all through the note", name_of(e)), ok(n, near_(A3, 0.01, EASED), d);
        md_expr_set(0, XS_PRESS, 0);
    }
    /* stopped, a value is its knob's again, whatever the lanes left */
    if (!one) {
        START(lo), clip(8), rec(0.02), arrange(), rec(4 * ST), w_play(0), rec(0.1), nout = 0, C(FC_PAD, 0, key, 100, 0, 0), rec(0.3), KEEP(A3);
        line(hi, hi, 0), START(lo), lane_on(0, in, id), rec(0.02), arrange(), rec(4 * ST), w_play(0), rec(0.1), nout = 0, C(FC_PAD, 0, key, 100, 0, 0), rec(0.3);
        SAY("%s: with the clock stopped a value is where its knob stands", name_of(e)), ok(n, near_(A3, 0.001, 0), d);
    }
    if (kit || e == SAMPLER || m_map_why(&P, 0, in, id, ML_EXP, XS_VEL))
        return;
    /* two notes at once, a soft and a hard one, velocity mapped and an LFO on the same value: each keeps its own, so the pair is the sum of the two alone. (Where the instrument
     * adds its voices up and nothing after them bends the sum) */
    if (e == EN_SUB || e == EN_WAVES || e == EN_FM || e == EN_TONE || e == EN_MULTI) {
        int how;
        for (how = 0; how < 2; how++) {                 /* together; and one after the other on one key, the first still dying away */
            static const int WHO[3] = { 1, 2, 3 };
            for (i = 0; i < 3; i++) {
                long j;
                START(lo);
                if (how && (e == EN_SUB || e == EN_WAVES))
                    put(in, e == EN_SUB ? SY_AR : WV_E1R, 0.6f);
                map(in, id, ML_EXP, XS_VEL, 0.3f), lfo(in, id, 0.15f);
                if (WHO[i] & 1) note(0, key, 30, how ? 3 : 8);
                if (WHO[i] & 2) note(how ? 4 : 0, how ? key : key + 7, 127, how ? 3 : 8);
                RUN();
                if (i == 0) KEEP(A1);
                if (i == 1) for (j = 0; j < nout; j++) A3[j] = A1[j] + OUT[j];
            }
            SAY(how ? "%s: a key struck again while its last note dies away: the last keeps its own values" : "%s: two notes at once, soft and hard, each with its own values under an LFO", name_of(e)), ok(n, near_(A3, how && e == EN_TONE ? 0.06 : 0.01, 0), d);      /* (FM TONE's last note stands still from there on: it knows a note by its key) */
        }
    }
#undef START
}

/* ------------------------------------------------ a multisample's held note: its knobs, turned under it (the other instruments' are fd-heldtest's) */
static void held(int e)
{
    static const struct { const char *w; int id; float lo, hi; } H[4] = { { "LEVEL", MU_LEVEL, 0.4f, 0.8f }, { "CUTOFF", MU_CUT, 0.4f, 0.8f }, { "RESONANCE", MU_RES, 0.1f, 0.8f }, { "TUNE", MU_TUNE, 0, 7 } };
    char n[220];
    int i, k;
    long j;
    for (i = 0; i < 4; i++) {
        const int id = H[i].id;
        uint32_t in;
        double step = 0, was = 0, now = 0, r0 = -1, loud;
#define HOLD(v) (setup(e), in = inst_of(e), put(in, MU_CUT, 0.5f), put(in, id, v), rec(0.05), nout = 0, C(FC_PAD, 0, 60, 100, 0, 0), rec(0.5))
        HOLD(H[i].lo), rec(1), KEEP(A2), HOLD(H[i].hi), rec(1), KEEP(A1), M = apart_at(A1, A2, 0.7, 1.4);
        HOLD(H[i].lo), put(in, id, H[i].hi), rec(1);
        if (id == MU_TUNE) {                            /* (its place in the sound is another by now: so its pitch, by how often the wave goes up through nothing) */
            for (j = (long)(0.7 * FD_SR), k = 0; j < (long)(1.4 * FD_SR); j++)
                was += A2[j] < 0 && A2[j + 1] >= 0, now += OUT[j] < 0 && OUT[j + 1] >= 0;
            SAY("%s: TUNE turned up seven semitones under a held note is heard in it", name_of(e)), snprintf(d, sizeof d, "%g times, then %g: %.3f", was, now, now / was), ok(n, fabs(now / was - pow(2, 7 / 12.0)) < 0.02, d);
            continue;
        }
        snprintf(d, sizeof d, "from the note struck with it so %.4g; low from high %.4g", apart_at(A1, OUT, 0.7, 1.4), M);
        SAY("%s: %s turned under a held note is heard in it, and it is then the note struck with it so", name_of(e), H[i].w), ok(n, M > 0.01 && apart_at(A1, OUT, 0.7, 1.4) < 0.01 * M, d);
        if (id != MU_LEVEL)
            continue;
        loud = 0.5 * power(A2, 0.3, 0.6);
        for (j = (long)(0.45 * FD_SR); j < (long)(0.6 * FD_SR); j++) {      /* how loud it is beside itself left alone, sample by sample */
            const double q = fabsf(A2[j]) > loud ? OUT[j] / A2[j] : r0;
            if (r0 > 0 && fabsf(A2[j - 1]) > loud && fabsf(A2[j]) > loud)
                step = fmax(step, fabs(q - r0));
            r0 = q;
        }
        snprintf(d, sizeof d, "%.4f at the most, of %.4f in all", step, r0 - 1);
        SAY("%s: .. and it goes there over a stretch of 32 frames, no step in it", name_of(e)), ok(n, r0 > 2 && step < 1.5 * (r0 - 1) / 32, d);
    }
#undef HOLD
}

/* ------------------------------------------------ what a lane held goes with its project, and with its instrument: the next has none of it. Two that differ in nothing but where the lane
 * was, let go of in the middle of a note: what is made after them is the same to the bit */
static void anew(int e)
{
    static const char *const HOW[2] = { "a new project after one", "the instrument taken away and another put there after one" };
    const main_t *m = main_of(e);
    char n[220];
    int how, h, i;
    for (how = 0; how < (e == EN_ZONES ? 1 : 2); how++)     /* (ZONES put there again has no sound of its own) */
        for (h = 0; h < 2; h++) {
            const int id = m->id;
            for (i = 0; i < 2; i++) {
                const float v = i ? m->hi : m->lo;
                uint32_t in;
                setup(e), in = inst_of(e), two_notes(e), put(in, id, m->lo);
                if (h) lock(in, id, 0, v), mode(in, id, LANE_HOLD); else line(v, v, 0), lane_on(0, in, id);
                rec(0.02);
                if (h) session(); else arrange();
                rec(3.3 * ST);
                if (how) {
                    if (e == SAMPLER) C(FC_TRACK_TYPE, 0, TY_SYNTH, 0, 0, 0), C(FC_TRACK_TYPE, 0, TY_SAMPLER, 0, 0, 0);
                    else if (e == PAD || e == DRUM) C(FC_PAD_SOURCE, 0, 0, e == DRUM ? SRC_SAMPLE : SRC_DRUM, 0, 0), rec(0.02), C(FC_PAD_SOURCE, 0, 0, e == DRUM ? SRC_DRUM : SRC_SAMPLE, 0, 0);
                    else C(FC_ENGINE, 0, e == EN_SUB ? EN_FM : EN_SUB, 0, 0, 0), rec(0.02), C(FC_ENGINE, 0, e, 0, 0, 0);
                    CC(FC_NOTE_DEL, 0, 0, -1, -1, 0, 0), rec(0.05), w_play(0), rec(2);        /* (a drum rings on when its pad is given another: until it is over) */
                } else {
                    w_play(0), g_on = 1, setup(e), g_on = 0;
                }
                put(inst_of(e), id, m->lo), rec(0.05), nout = 0, C(FC_PAD, 0, key_of(e), 100, 0, 0), rec(0.4);
                if (!i) KEEP(A1);
            }
            M = power(A1, 0, 0.4);
            SAY("%s: %s that had a lane of %s begins at its own knob", name_of(e), HOW[how], h ? "a clip" : "the arrangement"), snprintf(d, sizeof d, "apart by %.4g; it is %.4g loud", apart(A1, OUT), M);
            ok(n, M > 1e-4 && apart(A1, OUT) == 0, d);
        }
}

/* ------------------------------------------------ cases of one instrument each. Every one was written because the mend it asks after could be taken out and no other check here noticed */
static int id_of(const char *name) { const fd_dev *const v = dev_of(0, DV_SOUND); int j; for (j = 0; j < v->npar; j++) if (!strcmp(v->par[j].name, name)) return v->par[j].id; return -1; }
static void key_at(int key, int vel) { C(FC_PAD, 0, key, vel, 0, 0); }
static void own_locks(void)                             /* a step's lock with a value of the note's own on it too: the lock is the step's all through, and nothing of the note's is added */
{
    const int id = SY_CUT;
    int l;
    uint32_t in;
#define MAKE(v) (setup(EN_SUB), in = inst_of(EN_SUB), clip(8), note(0, 60, 100, 8), put(in, id, v))
#define RUN8() (rec(0.02), arrange(), rec(8 * ST - 0.01), g_each = 0)
    MAKE(0.2f), RUN8(), KEEP(A2), MAKE(0.2f), lock(in, id, 0, 0.7f), RUN8(), KEEP(A1), M = apart(A1, A2);
    MAKE(0.2f), lock(in, id, 0, 0.7f), map(in, id, ML_EXP, XS_VEL, 0.3f), RUN8();
    ok("SUB: a step's lock on a value velocity is mapped to as well is the lock, all through the note", near_(A1, 0.001, 0), d);
    for (l = 0; l < 2; l++) {
#define SET() (MAKE(0.3f), lock(in, id, 2, 0.8f), l ? lfo(in, id, 0.2f) : (void)0)
        SET(), RUN8(), KEEP(A1), SET(), map(in, id, ML_EXP, XS_VEL, 0.012f), RUN8();
        ok(l ? "SUB: .. and with an LFO there too" : "SUB: a lock on a step with no note is taken and kept by a held note that has a value of its own there", near_(A1, 0.05, 3 * ST + EASED), d);
    }
    /* velocity on every value it can be on, more than sixteen of them: each is where its knob would be, that little higher, and the LFO is heard on the last as on the first */
    for (l = 0; l < 2; l++) {
        const fd_dev *const v = (MAKE(0.4f), dev_of(0, DV_SOUND));
        const int lev = SY_LEVEL;
        int j, n = 0;
        put(in, lev, 0.4f);
        for (j = v->npar - 1; j >= 0; j--)              /* (LEVEL's is made last of all: past what there was room for) */
            if (v->par[j].kind == K_CONT && v->par[j].id != lev && !m_map_why(&P, 0, in, v->par[j].id, ML_EXP, XS_VEL)) {
                const int k = v->par[j].id;
                n++;
                if (l) map(in, k, ML_EXP, XS_VEL, 0.012f); else put(in, k, fmaxf(0, fminf(1, P.t[0].synth[k] + VBY)));
            }
        if (l) map(in, lev, ML_EXP, XS_VEL, 0.012f); else put(in, lev, 0.4f + VBY);
        lfo(in, lev, 0.4f), RUN8();
        if (!l) { KEEP(A1); continue; }
        M = apart(A1, A2), near_(A1, 1, EASED), snprintf(d + strlen(d), sizeof d - strlen(d), "; %d values", n + 1);
        ok("SUB: velocity mapped to more values than sixteen: an LFO goes on moving every one of them", n >= 17 && apart_at(A1, OUT, EASED, 1e4) < 0.05 * M, d);      /* (half of it, with room for sixteen) */
    }
#undef SET
#undef MAKE
}
static void own_master(void)                            /* the master's level turned while the session is written into the arrangement, a macro of the master's on it: played back as it was heard (815) */
{
    int k;
    for (k = 0; k < 2; k++) {
        setup(EN_SUB), clip(8), note(0, 60, 100, 8), C(FC_MASTER, -1, 0, 0, 0, 0.2f);
        if (k) C(FC_MAP, FD_NT + 2, 0, ML_MAC, (int)SX_MIX_INST(2), 0.4f), C(FC_MACRO, FD_NT + 2, 0, 0, 0, 0.5f);
        C(FC_ARR_MODE, -1, 0, 0, 0, 0), C(FC_ARR_SEEK, -1, 0, 0, 0, 0), C(FC_ARR_REC, -1, 1, 0, 0, 0), rec(0.02), session();
        C(FC_MASTER, -1, 0, 0, 0, 0.6f), rec(8 * ST - 0.01), C(FC_MASTER, -1, 0, 0, 0, 0.6f), rec(ST), KEEP(A1);
        C(FC_ARR_REC, -1, 0, 0, 0, 0), w_play(0), rec(1), C(FC_ARR_MODE, -1, 1, 0, 0, 0), C(FC_ARR_SEEK, -1, 0, 0, 0, 0), w_play(1), nout = 0, rec(8 * ST - 0.01);
        snprintf(d, sizeof d, "written with it %.4f loud, played back %.4f", power(A1, 3 * ST, 7.5 * ST), power(OUT, 3 * ST, 7.5 * ST));
        ok(k ? ".. and with a macro of the master's on it too" : "the master's level, turned while the session is written into the arrangement, is played back as it was heard", power(A1, 3 * ST, 7.5 * ST) > 0.01 && fabs(power(OUT, 3 * ST, 7.5 * ST) / power(A1, 3 * ST, 7.5 * ST) - 1) < 0.02, d);
    }
}
static void own_mute(void)                              /* a track's MUTE under a lane of the arrangement */
{
    double w[2];
    int l;
    for (l = 0; l < 2; l++) {
        setup(EN_SUB), clip(8), note(0, 60, 100, 8), line(0, 1, 1);
        if (l) lane_on(0, P.t[0].id_mix, MX_LMUTE);
        RUN8(), w[l] = power(OUT, 5 * ST, 7.8 * ST);
        if (!l) KEEP(A1);
    }
    snprintf(d, sizeof d, "%.4f loud, with the lane %.4f; before it %.4g apart", w[0], w[1], apart_at(A1, OUT, 0, 3.9 * ST));
    ok("a lane of the arrangement on a track's MUTE mutes it from there", w[0] > 0.005 && w[1] < 0.0001 && apart_at(A1, OUT, 0, 3.9 * ST) == 0, d);
}
static void own_voice(void)                             /* one voice for every key, LEVEL by velocity: a hard key let go over a soft one, or a soft one struck over a hard one, is that soft key's note */
{
    static const struct { int e, mode; const char *w, *m; } E[] = { { EN_WAVES, 1, "Mode", "MONO" }, { EN_WAVES, 2, "Mode", "LEGATO" }, { EN_EVIL, 1, "Voice Mode", "MONO" }, { EN_JUNE, 2, "Assign", "UNISON" } };
    char n[200];
    int z, l, k;
    for (z = 0; z < 4; z++)
        for (l = 0; l < 2; l++) {
            const int e = E[z].e;
            double w[4];
            for (k = 0; k < 4; k++) {
                uint32_t in;
                int lev;
                setup(e), in = inst_of(e), lev = id_of("Level");
                put(in, id_of(E[z].w), (float)E[z].mode), put(in, lev, 0.1f), map(in, lev, ML_EXP, XS_VEL, 0.8f);
                if (l) lfo(in, lev, 0.02f);
                rec(0.05), nout = 0;
                key_at(k == 0 || k == 3 ? 60 : k == 1 ? 60 : 67, k == 1 ? 127 : 20), rec(0.2);
                if (k == 0) key_at(67, 127), rec(0.2), key_at(67, 0), rec(0.4);      /* 0: back to the soft key; 3: that key alone */
                if (k == 1) key_at(67, 20), rec(0.6);                                 /* 1: a soft key over a hard one; 2: that key alone */
                if (k > 1) rec(0.6);
                w[k] = power(OUT, 0.6, 0.78);
            }
            SAY("%s, %s%s: a soft key has its own LEVEL, back on it and struck over a hard one", name_of(e), E[z].m, l ? ", with an LFO there" : "");
            snprintf(d, sizeof d, "back %.4f, alone %.4f; over %.4f, alone %.4f", w[0], w[3], w[1], w[2]);
            ok(n, w[3] > 1e-3 && w[0] < 2 * w[3] && fabs(w[1] / w[2] - 1) < 0.15, d);      /* (back, it still has the hard key's own accent, up to 1.7: the instrument's way, no value's. LEVEL left behind is eight times) */
        }
}
static void own_slide(void)                             /* a soft note slid to from a hard one (a step's SLIDE): the voice that goes on is the soft note's */
{
    static const int E[] = { EN_SUB, EN_WAVES, EN_JUNE, EN_EVIL };
    char n[200];
    int z, k, i;
    for (z = 0; z < 8; z++) {
        const int e = E[z / 2], l = z & 1;
        double w[2][5], most = 0;
        for (k = 0; k < 2; k++) {                       /* slid to from a hard one; from another soft one */
            uint32_t in;
            int lev;
            setup(e), in = inst_of(e), lev = e == EN_SUB ? SY_LEVEL : id_of("Level"), clip(8);
            put(in, lev, 0.15f), map(in, lev, ML_EXP, XS_VEL, 0.7f), l ? lfo(in, lev, 0.1f) : (void)0;
            note(0, 60, k ? 20 : 127, 6), note(4, 67, 20, 4), CC(FC_TRIG_SET, 0, 0, 4, 5, 1, 0), RUN8();
            for (i = 0; i < 5; i++)                     /* (LEVEL eases there in the first tenth of a second) */
                w[k][i] = power(OUT, 6 * ST + i * 0.02, 6 * ST + (i + 1) * 0.02);
        }
        for (i = 0; i < 5; i++)
            most = fmax(most, fabs(log2(fmax(1e-9, w[0][i]) / fmax(1e-9, w[1][i]))));
        SAY("%s%s: a soft note slid to from a hard one has its own LEVEL", name_of(e), l ? ", with an LFO there" : ""), snprintf(d, sizeof d, "%.4f, then %.4f loud; from a soft one %.4f, then %.4f; %.2f times at the most", w[0][0], w[0][4], w[1][0], w[1][4], pow(2, most)), ok(n, w[1][0] > 1e-4 && most < 1.3, d);      /* (it keeps the hard one's own accent, up to twice: as above. LEVEL left behind is six times and more) */
    }
}
static void stepped(void) { float ap = 0; q_arr_pos(&ap), put(F_inst, F_id, ap >= 2 && ap < 4 ? TL.apt[1].v : TL.apt[0].v); }
static void own_under(int e)                            /* a clip's lane that plays by itself, on its third and fourth step, under a hit that sounds: heard wherever the knob turned so is */
{
    char n[200], not[300] = "";
    int k, npar, heard = 0, by = 0;
    setup(e), npar = dev_of(0, DV_SOUND)->npar;
    for (k = 0; k < npar; k++) {
        const fd_param q = dev_of(0, DV_SOUND)->par[k];
        double m, a;
        int how;
        setup(e);
        if (!m_lane_param(&P, 0, inst_of(e), q.id))
            continue;
        line(q.kind == K_CONT ? 0.2f : q.min, q.kind == K_CONT ? 0.8f : q.max, 1);
        for (how = 0; how < 3; how++) {
            uint32_t in;
            setup(e), in = inst_of(e), clip(8), note(0, key_of(e), 100, 8), put(in, q.id, TL.apt[0].v), F_inst = in, F_id = q.id;
            if (how == 2) lock(in, q.id, 2, TL.apt[1].v), lock(in, q.id, 3, TL.apt[1].v), mode(in, q.id, LANE_STEP);
            rec(0.05), arrange(), g_each = how == 1 ? stepped : 0, rec(4 * ST), g_each = 0;
            if (how == 0) KEEP(A3);
            if (how == 1) KEEP(A1);
        }
        m = apart_at(A1, A3, 2.2 * ST, 4 * ST), a = apart_at(OUT, A3, 2.2 * ST, 4 * ST);
        if (m > 1e-3)
            heard++, by += a > 0.2 * m, a > 0.2 * m ? 0 : snprintf(not + strlen(not), sizeof not - strlen(not), " %s", q.name);
    }
    SAY("%s: a clip's own lane is heard under a hit that sounds, on every value its knob is", name_of(e)), snprintf(d, sizeof d, "%d of %d%s%s", by, heard, *not ? "; not" : "", not), ok(n, heard > 3 && by == heard, d);
}
static void own_strum(void)                             /* STRUM's DIRECTION and HAND are read by the hand, not by a string: locked on its step they are that chord's */
{
    static const int CH[4] = { 48, 52, 55, 60 };
    int k, how, i;
    for (k = 0; k < 2; k++) {
        const int id = k ? ST_HAND : ST_DIR;
        const float hi = k ? 9 : 1;
        for (how = 0; how < 3; how++) {
            uint32_t in;
            setup(EN_STRUM), in = inst_of(EN_STRUM), clip(8), put(in, ST_STIME, 0.6f), put(in, id, how == 1 ? hi : 0);
            for (i = 0; i < 4; i++) note(0, CH[i], 100, 8);
            if (how == 2) lock(in, id, 0, hi);
            RUN8();
            if (how == 0) KEEP(A2);
            if (how == 1) KEEP(A1), M = apart(A1, A2);
        }
        ok(k ? "STRUM: a step's lock on HAND is that chord's" : "STRUM: a step's lock on DIRECTION is that chord's", near_(A1, 0.001, 0), d);
    }
}
static void own_back(void)                              /* ELASTICAT: every value whose lane has let go under a held note is its knob's again */
{
    char left[300] = "";
    int npar, j, n = 0;
    setup(EN_ELASTI), npar = dev_of(0, DV_SOUND)->npar;
    for (j = 0; j < npar; j++) {
        const fd_param q = dev_of(0, DV_SOUND)->par[j];
        const float lo = q.kind == K_CONT ? 0.2f : q.min, hi = q.kind == K_CONT ? 0.8f : q.max;
        double w[3];
        int how;
        setup(EN_ELASTI);
        if (!m_lane_param(&P, 0, inst_of(EN_ELASTI), q.id))
            continue;
        for (how = 0; how < 3; how++) {
            const uint32_t in = (setup(EN_ELASTI), inst_of(EN_ELASTI));
            clip(16), note(0, 60, 100, 16), put(in, q.id, lo);
            if (how) lock(in, q.id, 2, hi), lock(in, q.id, 3, hi);
            if (how == 2) mode(in, q.id, LANE_STEP);
            rec(0.05), C(FC_ARR_LAY, 0, 0, 16, 0, 0), C(FC_ARR_BACK, -1, 0, 0, 0, 0), C(FC_ARR_SEEK, -1, 0, 0, 0, 0), w_play(1), nout = 0, rec(14 * ST), w[how] = power(OUT, 10 * ST, 14 * ST);
        }
        if (fabs(w[1] - w[0]) < 1e-3)
            continue;
        n++;
        if (fabs(w[2] - w[0]) > 0.3 * fabs(w[1] - w[0]))
            snprintf(left + strlen(left), sizeof left - strlen(left), " %s", q.name);
    }
    snprintf(d, sizeof d, "%d are heard in how loud it is%s%s", n, *left ? "; left where the lane had them:" : "", left), ok("ELASTICAT: every value a lane has let go of under a held note is its knob's again", n > 3 && !*left, d);
}
static void own(void)
{
    own_locks(), own_mute(), own_master(), own_voice(), own_slide(), own_under(DRUM), own_under(PAD), own_under(SAMPLER), own_strum(), own_back();
#undef RUN8
}

/* ------------------------------------------------ whatever comes, in any order: every number that comes out is one (counted at the end) */
static uint32_t rn(uint32_t n) { static uint32_t s = 88172645u; s ^= s << 13, s ^= s >> 17, s ^= s << 5; return s % n; }
static void storm(int e, int turns)
{
    const main_t *m = main_of(e);
    const long bad = nbad;
    uint32_t in;
    char n[220];
    int i;
    setup(e);
    clip(16), arrange();
    for (i = 0; i < turns; i++) {
        const fd_dev *const dev = dev_of(0, DV_SOUND);  /* (an undo may have put back the one before) */
        const int id = rn(2) ? m->id : dev->par[rn((uint32_t)dev->npar)].id, key = key_of(e) == 36 ? 36 : 40 + (int)rn(40);
        const float v = (float)rn(1001) / 1000;
        in = inst_of(e);
        switch (rn(18)) {
        case 0: case 1: case 2: C(FC_PAD, 0, key, 1 + rn(127), 0, 0); break;
        case 3: C(FC_PAD, 0, key, 0, 0, 0); break;
        case 4: { int k; for (k = 0; k < 20; k++) C(FC_PAD, 0, e == PAD || e == DRUM ? 36 : 40 + k, 1 + rn(127), 0, 0); break; }      /* (more than are kept track of) */
        case 5: { int k; for (k = 0; k < 128; k++) C(FC_PAD, 0, k, 0, 0, 0); break; }
        case 6: note((int)rn(16), key, 1 + (int)rn(127), 1 + (float)rn(8)); break;
        case 7: CC(FC_NOTE_SHAPE, 0, 0, (int)rn(16), -1, 4, rn(2)); break;
        case 8: lock(in, id, (int)rn(16), v); break;
        case 9: mode(in, id, (int)rn(4)); break;
        case 10: line(v, (float)rn(1001) / 1000, (int)rn(2)), lane_on(0, in, id); break;
        case 11: map(in, id, (int)rn(2) ? ML_EXP : ML_RND, (int)rn(4), v * 2 - 1); break;
        case 12: lfo(in, id, v); break;
        case 13: md_expr_set(0, (int)rn(4), v); break;
        case 14: put(in, id, v); break;
        case 15: C(FC_ARR_SEEK, -1, rn(2), 0, 0, 0); break;
        case 16: w_play((int)rn(3) > 0); break;
        case 17:
            if (rn(6) == 0 && e >= 0 && e != EN_MULTI && e != EN_ZONES)      /* another instrument under the same notes, and back */
                C(FC_ENGINE, 0, rn(EN_N), 0, 0, 0), rec(0.02), C(FC_ENGINE, 0, e, 0, 0, 0);
            else if (rn(4) == 0)
                K(FC_UNDO, -1, -1, -1, 0, 0, 0, 0);
            break;
        }
        nout = 0, rec(0.004 * (1 + rn(8)));
    }
    md_expr_set(0, XS_WHEEL, 0), md_expr_set(0, XS_PRESS, 0), md_expr_set(0, XS_BEND, 0.5f);
    snprintf(d, sizeof d, "%d turns", turns), SAY("%s: notes, lanes, locks, hands and another instrument in any order leave no number that is none", name_of(e)), ok(n, nbad == bad, d);
}

int main(int argc, char **argv)
{
    const char *part = argc > 2 ? argv[2] : "";
    char p[700];
    long i;
    int e;
    if (argc < 2) {
        fprintf(stderr, "fd-valuetest DIR [part]\n");
        return 2;
    }
    DIR = argv[1];
    for (i = 0; i < FD_SR * SECS; i++)
        SAW[i] = saw(i);
    snprintf(p, sizeof p, "%s/saw.wav", DIR), wav(p);
    for (e = DRUM; e < EN_N; e++) {
        if (e == EN_BADREC)                             /* (a radio: its values are choices of the air, no held note's: 808) */
            continue;
        if (!*part || !strcmp(part, "lanes")) every(e, LANE);
        if (!*part || !strcmp(part, "press")) every(e, PRESS);
        if (!*part || !strcmp(part, "over")) over(e);
        if (!*part || !strcmp(part, "notes")) notes(e);
        if ((!*part || !strcmp(part, "notes")) && (e == EN_MULTI || e == EN_ZONES)) held(e);
        if ((!*part || !strcmp(part, "pads")) && (e == PAD || e == DRUM)) pads(e);
        if (!*part || !strcmp(part, "pads")) anew(e);
        if ((!*part || !strcmp(part, "places")) && (e == EN_SUB || e == PAD)) places(e);
        if (!*part || !strcmp(part, "storm")) storm(e, argc > 3 ? atoi(argv[3]) : 400);
    }
    if (!*part || !strcmp(part, "own")) own();
    snprintf(d, sizeof d, "%ld are not", nbad), ok("every number that came out in all of it is one, and a small one", !nbad, d);
    printf("%s\n", failed ? "FAILED" : "all passed");
    return failed != 0;
}
