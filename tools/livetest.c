/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Every picture moves with its value (docs/DEVICES-PLAN.md 7.2): on every device a track can hold (each instrument, a
 * kit pad's sound of each kind, each effect, each MIDI effect, each modulator, the mix), every value that turns
 * smoothly, followed by an LFO in the track's first modulator slot, is drawn moving: the number the Move's pictures
 * and knob lights read (d_live_at) and the one the page's are drawn from (where the knob stands, with what d_now_view
 * says is added or put in its place now, as web/js/main.js reads it) both change from one of the page's frames to the
 * next (eleven blocks), with no note held and the clock stopped. A value the engine will not let a modulator follow
 * is listed by name. make live-test; -v lists every value */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

static int verbose, failed;
static int C(int op, int t, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, FD_CF_CONT, 0, (int16_t)t, -1, -1, -1, a, b, dd, v };
    fd_reply r;
    return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000;
}

/* the page's number: where the knob stands, with what is added or put in its place now. Only what is worked out afresh
 * (1024) is read: the clock is stopped */
static float page_val(int t, uint32_t inst, int id, float stored)
{
    static uint32_t w[FD_NOWV];
    const int n = d_now_view(t, w);
    float put = NAN, off = 0, over = 0;
    int i;
    for (i = 0; i < n; i++) {
        const uint32_t pa = w[2 + 3 * i];
        float v;
        if (w[1 + 3 * i] != inst || (int)(pa & 255) != id || !(pa & 1024))
            continue;
        memcpy(&v, &w[3 + 3 * i], 4);
        if (pa & 512) over += v;
        else if (pa & 256) off += v;
        else put = v;
    }
    put = (isnan(put) ? stored + off : put) + over;
    return put < 0 ? 0 : put > 1 ? 1 : put;             /* (held in its range, as the page holds it) */
}

/* a new project with a synth on track 1 (an instrument of kind en, or the sub synth), or a kit; an LFO in the first slot, free and quick */
static void fresh(int type, int en)
{
    w_init(), w_new(), w_bpm(120);
    C(FC_TRACK_TYPE, 0, type, 0, 0, 0);
    if (type == TY_SYNTH)
        C(FC_ENGINE, 0, en, 0, 0, 0);
    C(FC_MOD, 0, 0, 0, MO_LFO, 0);
    w_set(0, DV_MOD1, 1, 0);                            /* SYNC off: in Hz, whatever the clock does */
    w_set(0, DV_MOD1, 2, 0.7f);                         /* a few cycles a second */
    w_set(0, DV_MOD1, 5, 1.0f);                         /* its whole DEPTH */
}

static char g_names[8192];
/* every smoothly turning value of the device at dv, followed by the LFO: how many did not move, in either view */
static int each(const char *what, int dv, uint32_t inst)
{
    const fd_dev *d = dev_of(0, dv);
    int i, bad = 0, n = 0, refused = 0;
    if (!d || !inst) {
        printf("FAIL %s: not put on the track\n", what);
        failed++;
        return 1;
    }
    for (i = 0; i < d->npar; i++) {
        const fd_param *p = &d->par[i];
        float m0 = 0, p0 = 0;
        int f, mv = 0, pv = 0, r;
        if (p->kind != K_CONT)
            continue;
        K(FC_PARAM_SET, 0, -1, -1, p->id, -1, (int)inst, 0.5f);     /* (from the middle: its swing is not held at an end) */
        r = C(FC_MAP, 0, p->id, ML_MOD + 16 * 0, (int)inst, 0.4f);
        if (r < 0) {                                    /* (a value no modulator may follow: said by the engine) */
            refused++;
            snprintf(g_names + strlen(g_names), sizeof g_names - strlen(g_names), "%s %s; ", what, p->label);
            continue;
        }
        n++;
        for (f = 0; f < 16; f++) {
            float m, pg;
            int b;
            for (b = 0; b < 11; b++)
                w_render(128);
            m = d_live_at(0, dv, p->id), pg = page_val(0, inst, p->id, dev_get(0, dv, p->id));
            if (f && fabsf(m - m0) > 1e-5f) mv++;
            if (f && fabsf(pg - p0) > 1e-5f) pv++;
            m0 = m, p0 = pg;
        }
        C(FC_MAP, 0, p->id, ML_MOD + 16 * 0, (int)inst, 0);      /* (let go: the next value is followed alone) */
        if (mv < 10 || pv < 10) {
            bad++;
            printf("     %s %s: the Move's moved %d of 15 frames, the page's %d\n", what, p->name, mv, pv);
        } else if (verbose)
            printf("     %s %s: %d / %d\n", what, p->name, mv, pv);
    }
    printf("%s %s: %d values followed by a modulator, %d not drawn moving%s\n", bad ? "FAIL" : "ok  ", what, n, bad, refused ? " (and some no modulator may follow: listed at the end)" : "");
    failed += bad != 0;
    return bad;
}

int main(int argc, char **argv)
{
    int i, s;
    verbose = argc > 1 && !strcmp(argv[1], "-v");
    for (i = 0; i < r_type_n(); i++) {
        const fd_devtype *y = r_type_at(i);
        char what[64];
        if (!y->dev)
            continue;
        snprintf(what, sizeof what, "%s", y->dev->name);
        if (y->category == CAT_INSTRUMENT && y->kind >= 0) {
            fresh(TY_SYNTH, y->kind);
            if (P.t[0].engine != y->kind)
                continue;                               /* (one not installed here) */
            each(what, DV_SOUND, P.t[0].id_src);
        } else if (y->category == CAT_PAD) {            /* a kit's first pad, holding a sound of this kind */
            fresh(TY_KIT, 0);
            w_padsrc(0, 0, y->type == DT_DRUM ? SRC_DRUM : SRC_SAMPLE, 0);
            P.t[0].pad_sel = 0;
            each(what, DV_SOUND, m_src_inst(&P.t[0], m_cur_slot(&P.t[0])));
        } else if (y->category == CAT_FX) {
            fresh(TY_SYNTH, EN_SUB);
            w_insadd(0, -1, y->kind);
            each(what, DV_INS1, P.t[0].id_ins[0]);
        } else if (y->category == CAT_MIDI) {
            fresh(TY_SYNTH, EN_SUB);
            C(FC_MIDI_FX, 0, 1, -1, y->kind, 0);
            each(what, DV_MFX1, P.t[0].id_mfx[0]);
        } else if (y->category == CAT_MOD) {            /* in the second slot, the LFO before it */
            fresh(TY_SYNTH, EN_SUB);
            for (s = 1; s < MO_N; s++)
                if (dev_mod(s) == y->dev)
                    C(FC_MOD, 0, 0, 1, s, 0);
            each(what, DV_MOD1 + 1, P.t[0].id_mod[1]);
        } else if (y->category == CAT_MIX) {
            fresh(TY_SYNTH, EN_SUB);
            each("MIX", DV_MIX, P.t[0].id_mix);
        }
    }
    if (g_names[0])
        printf("     no modulator may follow: %s\n", g_names);
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
