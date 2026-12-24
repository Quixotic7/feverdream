/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of FM TONE (docs/M0-AUDIT.md 102): FIZZ's voice as an instrument of this engine. It is put on a track by the
 * commands the page sends, played through the engine's own calls, and what comes out is measured. No sound card.
 *
 *   fd-tonetest */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "device.h"
#include "tone.h"
#include "third_party/fmtone/voice/quad/quad_voice.h"

extern fd_param TN_PAR[TN_NP];
static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
/* a command that is a step of undo; blob: what it carries */
static int U(int op, int t, int c, int dv, int a, int b, float v, const char *blob, fd_reply *r)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, (int16_t)dv, -1, a, b, 0, v };
    fd_reply mine;
    return fd_cmd_apply(&k, blob, blob ? (int)strlen(blob) : 0, r ? r : &mine);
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
static float peakof(const float *b, double a, double z)
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR);
    float p = 0;
    for (i = ia < 0 ? 0 : ia; i < ib && i < nout; i++)
        if (fabsf(b[i]) > p)
            p = fabsf(b[i]);
    return p;
}
static float peak(double a, double z) { return peakof(OUT, a, z); }
static double rms(double a, double z)
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR), n = 0;
    double s = 0;
    for (i = ia < 0 ? 0 : ia; i < ib && i < nout; i++, n++)
        s += (double)OUT[i] * OUT[i];
    return n ? sqrt(s / (double)n) : 0;
}
static double hz(double a, double z)        /* the tone between two times, from where it crosses nothing going up */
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
static double apart(double a, double z)     /* how far the left and the right are from each other, against how loud they are */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(z * FD_SR);
    double d = 0, s = 0;
    for (i = ia; i < ib && i < nout; i++)
        d += fabs((double)OUT[i] - OUTR[i]), s += fabs((double)OUT[i]) + fabs((double)OUTR[i]);
    return s > 0 ? d / s : 0;
}
static void note(int key, int vel) { K(FC_PAD, 1, -1, -1, key, vel, 0, 0); }
static void hush(void)
{
    int i;
    K(FC_PLAY, -1, -1, -1, 0, 0, 0, 0);
    for (i = 0; i < 6; i++)
        nout = 0, rec(0.5);
    nout = 0;
}
static void sound(int preset) { w_engine(1, EN_TONE, preset); nout = 0, rec(0.02), nout = 0; }
static void set(int id, int raw)            /* a value, as FIZZ counts it */
{
    const fd_param *p = &TN_PAR[id];
    w_set(1, DV_SOUND, id, p->kind == K_CONT ? ((float)raw / 100 - p->min) / (p->max - p->min) : (float)raw);
}

/* a chord of eight notes through COMB+ on a state of its own, by the instrument's own calls; the state is then left as it is, its voices sounding: that
 * is how a track lets go of one. (It is kept, for a state given back may not be read: a check that reads one says so by a wrong sound, not by a crash) */
enum { FRAMES = 32 * 300 };
static void *gone[16];
static int ngone;
static void comb_chord(float *out)
{
    static const float REST[FD_NEACH];
    static float v[FD_NSYNV], l[32], r[32];
    fd_inctx x = { .rate = FD_SR, .bpm = 120, .v = v, .nbend = REST, .npress = REST };
    void *st = gone[ngone++] = calloc(1, E_TONE.state_size);
    int i, k;
    tn_preset(0, v);
    v[QD_QP_FTYPE] = QD_QF_COMBP, v[QD_QP_RESO] = 0.7f, v[QD_QP_ESUS] = 100;
    for (i = 0; i < 8; i++) {
        const fd_noteon n = { .pitch = 45 + 3 * i, .vel = 100 };
        E_TONE.note_on(st, &x, &n);
    }
    for (i = 0; i < FRAMES; i += 32) {
        memset(l, 0, sizeof l), memset(r, 0, sizeof r);
        E_TONE.render(st, &x, l, r, 32);
        for (k = 0; k < 32; k++)
            out[i + k] = l[k];
    }
}

int main(void)
{
    char d[400];
    fd_reply r;
    int i, bad;

    w_init();
    w_new();
    w_master(0.5f);
    sound(0);
    {
        fd_inst q;
        const int found = r_find(&P, 1, P.t[1].id_src, &q);
        snprintf(d, sizeof d, "track 2: type %d engine %d, device %s with %d values on %d pages", P.t[1].type, P.t[1].engine, found ? q.ty->dev->name : "none", found ? q.ty->dev->npar : 0, found ? q.ty->dev->npage : 0);
        ok("FM TONE is an instrument a synth track can hold, with every one of its 115 values", P.t[1].type == TY_SYNTH && P.t[1].engine == EN_TONE && found && q.ty->type == DT_TONE && q.ty->dev->npar == TN_NP && TN_NP == 115, d);
    }

    /* ---- the tables against the engine's own */
    for (i = 0, bad = 0; i < TN_NP; i++) {
        int16_t mn, mx, df;
        const fd_param *p = &TN_PAR[i];
        qd_quad_value_range(i, &mn, &mx, &df);
        if (p->id != i || !p->name || !p->name[0] || !p->label || !p->label[0] || strlen(p->label) > 9)
            bad++, printf("     value %d: its name\n", i);
        else if (p->kind == K_CONT ? fabs(p->min * 100 - mn) > 0.01 || fabs(p->max * 100 - mx) > 0.01 || tn_raw(i, p->def) != df : (int)p->min != mn || (int)p->max != mx || (int)p->def != df)
            bad++, printf("     value %d (%s): its range\n", i, p->label);
        else if (tn_raw(i, 0) != (p->kind == K_CONT ? mn : mn > 0 ? mn : 0) || tn_raw(i, p->kind == K_CONT ? 1.0f : 1e9f) != mx)
            bad++, printf("     value %d (%s): its ends\n", i, p->label);
        else if (!!(p->flags & PF_LOCK) != !!qd_quad_lockable(i))
            bad++, printf("     value %d (%s): whether a step can hold it\n", i, p->label);
    }
    ok("every value has a name, a label of nine letters at the most, the engine's own range and start", !bad, "");
    {
        fd_inst q;
        int seen[TN_NP] = { 0 }, pg, k, twice = 0, none = 0;
        r_find(&P, 1, P.t[1].id_src, &q);
        for (pg = 0; pg < q.ty->dev->npage; pg++)
            for (k = 0; k < q.ty->dev->page[pg].n; k++) {
                const int id = q.ty->dev->page[pg].ids[k];
                if (id < TN_NP)
                    twice += seen[id]++;
            }
        for (i = 0; i < TN_NP; i++)
            none += !seen[i];
        snprintf(d, sizeof d, "%d on no page, %d on two", none, twice);
        ok("every value is on a page of knobs, once", !none && !twice, d);
    }

    /* ---- it sounds */
    note(69, 100), rec(0.4), note(69, 0), rec(1.0);
    snprintf(d, sizeof d, "%.1f Hz, peak %.3f held, %.5f a second after", hz(0.1, 0.4), (double)peak(0.1, 0.4), (double)peak(1.3, 1.4));
    ok("the first sound plays the A above middle C at 440 Hz, and ends when the key is let go", fabs(hz(0.1, 0.4) - 440) < 3 && peak(0.1, 0.4) > 0.03f && peak(0.1, 0.4) < 0.9f && peak(1.3, 1.4) < 0.001f, d);
    hush();
    note(81, 100), rec(0.3), note(81, 0);
    snprintf(d, sizeof d, "%.1f Hz", hz(0.1, 0.3));
    ok("an octave up the keys is an octave up", fabs(hz(0.1, 0.3) - 880) < 6, d);
    hush();
    {
        float soft, loud;
        note(69, 30), rec(0.3), note(69, 0), soft = peak(0.1, 0.3), hush();
        note(69, 127), rec(0.3), note(69, 0), loud = peak(0.1, 0.3), hush();
        snprintf(d, sizeof d, "soft %.3f, hard %.3f", (double)soft, (double)loud);
        ok("a harder note is louder", loud > soft * 1.2f, d);
    }
    {
        char all[6000] = "";
        int quiet = 0, hot = 0, n = 0;
        for (i = 0; i < tn_preset_n(); i++) {
            float pk;
            sound(i);
            note(57, 110), note(64, 110), note(69, 110), rec(0.6);
            pk = peak(0, 0.6);
            if (pk < 0.02f)                             /* a pad that comes in slowly: three seconds more of it held */
                rec(3.0), pk = peak(0, 3.0);
            note(57, 0), note(64, 0), note(69, 0);
            quiet += pk < 0.02f, hot += pk > 1.2f;
            n += snprintf(all + n, sizeof all - (size_t)n, "%s%s %.2f", i ? ", " : "", tn_preset_name(i), (double)pk);
            hush();
        }
        printf("     three notes of each, peak: %s\n", all);
        snprintf(d, sizeof d, "%d sounds, %d silent, %d far too loud", tn_preset_n(), quiet, hot);
        ok("every factory sound of FIZZ's is here and sounds", tn_preset_n() == 17 + 93 && !quiet && !hot, d);
    }

    /* ---- a value turned while a note sounds */
    sound(0);
    note(69, 100), rec(0.3);
    set(QD_QP_LEVEL, 20);
    rec(0.3);
    snprintf(d, sizeof d, "rms %.4f, then %.4f", rms(0.1, 0.3), rms(0.4, 0.6));
    ok("LEVEL turned down while a note sounds is heard on that note", rms(0.4, 0.6) < rms(0.1, 0.3) * 0.5 && rms(0.4, 0.6) > 0, d);
    note(69, 0), hush();
    sound(0);
    {
        char b[12], t[40], un[40], sp[120];
        fd_inst q;
        int two = -1;
        for (i = (int)TN_PAR[QD_QP_RC].min; i <= (int)TN_PAR[QD_QP_RC].max; i++)
            if (!strcmp(qd_quad_value_text(QD_QP_RC, i, b), "2.00"))
                two = i;
        set(QD_QP_RC, two);
        note(69, 100), rec(0.3), note(69, 0);
        r_find(&P, 1, P.t[1].id_src, &q);
        par_text(&TN_PAR[QD_QP_RC], dev_get(1, DV_SOUND, QD_QP_RC), t, un, sp);
        snprintf(d, sizeof d, "%.1f Hz with RATIO C at \"%s\"", hz(0.1, 0.3), t);
        ok("a value with FIZZ's words shows them: RATIO C at 2.00 is an octave up", two >= 0 && fabs(hz(0.1, 0.3) - 880) < 6 && !strcmp(t, "2.00"), d);
        hush();
        set(QD_QP_HARM, -1234), set(QD_QP_FREQ, 6600);
        par_text(&TN_PAR[QD_QP_HARM], dev_get(1, DV_SOUND, QD_QP_HARM), t, un, sp);
        snprintf(d, sizeof d, "HARM kept as %.4f, shown \"%s\", to the engine %d; FREQ %d", (double)dev_get(1, DV_SOUND, QD_QP_HARM), t, tn_raw(QD_QP_HARM, dev_get(1, DV_SOUND, QD_QP_HARM)), tn_raw(QD_QP_FREQ, dev_get(1, DV_SOUND, QD_QP_FREQ)));
        ok("a value FIZZ counts in hundredths is kept across its range and reaches the engine exactly", tn_raw(QD_QP_HARM, dev_get(1, DV_SOUND, QD_QP_HARM)) == -1234 && tn_raw(QD_QP_FREQ, dev_get(1, DV_SOUND, QD_QP_FREQ)) == 6600 && !strcmp(t, "-12.34"), d);
    }

    /* ---- undo, and the project file */
    U(FC_ENGINE, 1, -1, -1, EN_TONE, 3, 0, 0, &r);
    {
        const float was = P.t[1].synth[QD_QP_ESUS], wasm = P.t[1].synth[QD_QP_MOD0 + 2];
        float got, back;
        char *sv;
        float keep[TN_NP];
        U(FC_PARAM_SET, 1, -1, DV_SOUND, QD_QP_ESUS, -1, 33, 0, &r);
        got = P.t[1].synth[QD_QP_ESUS];
        K(FC_UNDO, -1, -1, -1, 0, 0, 0, 0);            /* (a knob's turn is no step by itself: this takes the instrument's change back, with it) */
        back = P.t[1].synth[QD_QP_ESUS];
        K(FC_UNDO, -1, -1, -1, 1, 0, 0, 0);
        snprintf(d, sizeof d, "it was %.0f, set to %.0f; after undo %.0f, after redo %.0f", (double)was, (double)got, (double)back, (double)P.t[1].synth[QD_QP_ESUS]);
        ok("a value past the thirty-second is set, and undo and redo carry it", was == 100 && got == 33 && back != 33 && P.t[1].synth[QD_QP_ESUS] == 33, d);
        U(FC_PARAM_SET, 1, -1, DV_SOUND, QD_QP_MOD0 + 2, -1, 0.75f, 0, &r);
        U(FC_PARAM_SET, 1, -1, DV_SOUND, QD_QP_USPR, -1, 99, 0, &r);
        memcpy(keep, P.t[1].synth, sizeof keep);
        sv = w_save();
        sv = sv ? strdup(sv) : 0;
        w_new();
        {
            const fd_cmd k = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            const int lo = sv && fd_cmd_apply(&k, sv, (int)strlen(sv), &r);
            for (i = 0, bad = 0; i < TN_NP; i++)
                bad += fabsf(P.t[1].synth[i] - keep[i]) > 0.0002f;
            snprintf(d, sizeof d, "%s, engine %d, %d values differ; the hundred and first was %.2f and is %.2f", lo ? "read" : "refused", P.t[1].engine, bad, (double)wasm, (double)P.t[1].synth[QD_QP_MOD0 + 2]);
            ok("the project file keeps all 115 values", lo && P.t[1].engine == EN_TONE && !bad && P.t[1].synth[QD_QP_USPR] == 99, d);
        }
        free(sv);
    }

    /* ---- a step's locks, on values past the thirty-second */
    w_new(), w_master(0.5f), sound(0);
    set(QD_QP_EREL, 20);
    w_toggle(1, 0, 0, 69), w_toggle(1, 0, 4, 69), w_toggle(1, 0, 8, 69);
    w_lock(1, 0, 4, QD_QP_LEVEL, 30);
    w_lock(1, 0, 8, QD_QP_RC, 4);                       /* (2.00) */
    rec(1.5), nout = 0;                                 /* (a note put in while stopped is heard: those have ended) */
    K(FC_LAUNCH, 1, 0, -1, 0, 0, 0, 0), w_play(1);
    rec(2.0);
    snprintf(d, sizeof d, "step 1: %.0f Hz rms %.4f; step 5: %.0f Hz rms %.4f; step 9: %.0f Hz rms %.4f", hz(0.02, 0.11), rms(0.02, 0.11), hz(0.52, 0.61), rms(0.52, 0.61), hz(1.02, 1.11), rms(1.02, 1.11));
    ok("a step's lock is that note's own value: LEVEL (the 47th value) on one step, RATIO C on another", fabs(hz(0.02, 0.11) - 440) < 12 && rms(0.52, 0.61) < rms(0.02, 0.11) * 0.5 && rms(0.52, 0.61) > 0 && fabs(hz(1.02, 1.11) - 880) < 24 && rms(1.02, 1.11) > rms(0.52, 0.61) * 1.5, d);
    {
        char *sv = w_save();
        ok("and the project file writes it", sv && strstr(sv, ",46,30") != 0, "");
    }
    hush();

    /* ---- the pool: one voice, and many */
    w_new(), w_master(0.5f), sound(0);
    set(QD_QP_VMODE, 1);
    note(69, 100), rec(0.2), note(81, 100), rec(0.3);
    snprintf(d, sizeof d, "%.1f Hz, then %.1f Hz", hz(0.05, 0.2), hz(0.3, 0.5));
    ok("VOICE at MONO: a second key takes the one voice", fabs(hz(0.05, 0.2) - 440) < 4 && fabs(hz(0.3, 0.5) - 880) < 8, d);
    note(81, 0), note(69, 0), hush();
    sound(0);
    {
        double one, wide;
        note(69, 100), rec(0.4), note(69, 0), one = apart(0.1, 0.4), hush();
        set(QD_QP_UNI, TN_PAR[QD_QP_UNI].max > 3 ? 3 : (int)TN_PAR[QD_QP_UNI].max), set(QD_QP_UDET, 40), set(QD_QP_USPR, 100);
        note(69, 100), rec(0.4), note(69, 0), wide = apart(0.1, 0.4);
        snprintf(d, sizeof d, "left and right apart by %.3f with one voice, %.3f in unison; peak %.3f", one, wide, (double)peak(0.1, 0.4));
        ok("UNISON with SPREAD puts its voices across the left and the right", one < 0.001 && wide > 0.05 && peak(0.1, 0.4) < 1.0f, d);
        hush();
    }
    /* ---- the comb's lines (FILTER at COMB+): eight chords of eight notes let go of while they sound (another instrument on the track: nothing asks their
     * states again, and their memory is given back). The next chord has its lines as the first one had */
    {
        static float first[FRAMES], now[FRAMES];
        int same = 0, k;
        double loud = 0;
        for (i = 0; i < 9; i++)
            comb_chord(i ? now : first);
        for (k = 0; k < FRAMES; k++)
            same += first[k] == now[k], loud += (double)now[k] * now[k];
        snprintf(d, sizeof d, "%d of %d frames the same, rms %.4f", same, FRAMES, sqrt(loud / FRAMES));
        ok("FILTER at COMB+: a ninth chord sounds as the first did, after eight of them were let go in the middle of their notes", same == FRAMES && loud > 0, d);
    }
    sound(0);
    for (i = 0; i < 12; i++)
        note(48 + i * 2, 100);
    rec(0.5);
    snprintf(d, sizeof d, "peak %.3f with twelve keys down", (double)peak(0.1, 0.5));
    ok("more keys than voices: the oldest give way, and nothing breaks", peak(0.1, 0.5) > 0.05f && peak(0.1, 0.5) < 2.0f, d);
    w_play(0);
    K(FC_PLAY, -1, -1, -1, 0, 0, 0, 0);
    for (i = 0; i < 12; i++)
        note(48 + i * 2, 0);
    hush();

    /* ---- a sound of FIZZ's, as its own pages write the file */
    {
        static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        float v[FD_NSYNV], back[FD_NSYNV];
        uint8_t blob[TN_BLOB + 2] = { 0 };
        char text[600], b64[200];
        int n = 0, good, wrong;
        tn_preset(5, v);
        v[QD_QP_ESUS] = 77, v[QD_QP_UNI] = 2;
        tn_to_blob(v, blob);
        ok("a sound packed as FIZZ packs it reads back as it was", tn_from_blob(blob, TN_BLOB, back) && !memcmp(v, back, sizeof(float) * TN_NP), "");
        for (i = 0; i < TN_BLOB; i += 3) {
            const uint32_t w = ((uint32_t)blob[i] << 16) | ((uint32_t)blob[i + 1] << 8) | blob[i + 2];
            b64[n++] = B64[w >> 18], b64[n++] = B64[(w >> 12) & 63], b64[n++] = i + 1 < TN_BLOB ? B64[(w >> 6) & 63] : '=', b64[n++] = i + 2 < TN_BLOB ? B64[w & 63] : '=';
        }
        b64[n] = 0;
        snprintf(text, sizeof text, "{\n \"format\": \"fizz-sound\",\n \"version\": 1,\n \"name\": \"GLASS TWO\",\n \"tags\": [\"PAD\"],\n \"patch\": {\n  \"blob\": \"%s\",\n  \"blobVersion\": 6\n }\n}\n", b64);
        w_new(), sound(0);
        good = U(FC_PRESET_LOAD, 1, -1, -1, -1, 0, 0, text, &r);
        for (i = 0, bad = 0; i < TN_NP; i++)
            bad += P.t[1].synth[i] != v[i];
        snprintf(d, sizeof d, "%s%s; %d values differ; the track's device is called \"%s\"", good ? "taken" : "refused: ", good ? "" : r.err, bad, P.t[1].dname);
        ok("a .fizzsnd file loads as a preset of FM TONE's, under its name", good && !bad && !strcmp(P.t[1].dname, "GLASS TWO"), d);
        K(FC_UNDO, -1, -1, -1, 0, 0, 0, 0);
        ok("and loading it is a step of undo", P.t[1].synth[QD_QP_ESUS] != 77, "");
        w_engine(1, EN_SUB, 0);
        good = U(FC_PRESET_LOAD, 1, -1, -1, -1, 0, 0, text, &r);
        ok("on a track with another synth it brings FM TONE with it", good && P.t[1].engine == EN_TONE && P.t[1].synth[QD_QP_ESUS] == 77, "");
        wrong = U(FC_PRESET_LOAD, 1, -1, -1, -1, 0, 0, "{\"format\":\"fizz-sound\",\"name\":\"X\",\"patch\":{\"blob\":\"AAAA\",\"blobVersion\":6}}", &r);
        snprintf(d, sizeof d, "it says: %s", r.err);
        ok("a file with no patch in it is refused, with words", !wrong && r.err[0], d);
    }

    printf(failed ? "\n%d FAILED\n" : "\nall passed\n", failed);
    return failed ? 1 : 0;
}
