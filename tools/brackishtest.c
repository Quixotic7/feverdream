/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of BRACKISH (docs/M0-AUDIT.md 750 on): eight tanks of water. Through the engine as the page plays it: the
 * device, every value's words against the approved mockup's (tests/brackish-words.mjs), its name, its pads, its notes,
 * its two pictures, INST_ACT, ON HIT belonging to its own steps, the project file. No sound card.
 *
 *   fd-brackishtest --cases DIR    every DIR/<name>.txt (tests/brackish/ref.mjs cases DIR) played on the class itself, into DIR/<name>.f32
 *   fd-brackishtest --same DIR     the same, set beside the DIR/<name>.f32 there are: the build with -DBK_PLAIN against the other
 *   fd-brackishtest --riff DIR     each preset over the mockup's RIFF, four bars and three seconds after STOP, into DIR/<number>-<NAME>.wav. Nothing is heard
 *   fd-brackishtest [DIR]      DIR: words.txt (tests/brackish-words.mjs), throws.txt and hash.txt (tests/brackish/ref.mjs), as make brackish-test makes them */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "scenes.h"
#include "device.h"
#include "brackish.h"

static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static char why[80], d[900];
static int full(int op, int flags, int t, int c, int dv, int a, int b, int dd, float v, const void *blob, int nb)
{
    const fd_cmd k = { (uint16_t)op, (uint16_t)flags, 0, (int16_t)t, (int16_t)c, (int16_t)dv, -1, a, b, dd, v };
    fd_reply r;
    const int done = fd_cmd_apply(&k, blob, nb, &r);
    snprintf(why, sizeof why, "%s", r.err);
    return done ? r.result : -1000;
}
#define C(op, t, c, a, b, dd, v) full(op, 0, t, c, -1, a, b, dd, v, 0, 0)
static void roll(double seconds) { long i, n = (long)(seconds * FD_SR / 128 + 0.5); for (i = 0; i < n; i++) w_render(128); }
#define T 1
static fd_track *k(void) { return &P.t[T]; }
static const fd_dev *dev(void) { return r_type(DT_BRACKISH)->dev; }
static const char *title(void) { static char s[32]; bk_title(T, 0, s, sizeof s); return s; }

/* ---- the device: its values each on a page once, labels a Move row holds, its presets inside their limits */
static void t_device(void)
{
    const fd_devtype *ty = r_type(DT_BRACKISH);
    int seen[BK_NP] = { 0 }, once = 1, lab = 1, lock = 1, in = 1, i, j, n = 0;
    float v[BK_NP];
    for (i = 0; i < ty->dev->npage; i++)
        for (j = 0; j < ty->dev->page[i].n; j++)
            seen[ty->dev->page[i].ids[j]]++, n++;
    for (i = 0; i < BK_NP; i++) {
        const fd_param *p = &ty->dev->par[i];
        once &= seen[i] == 1, lab &= strlen(p->label) <= 10 && p->id == i, lock &= !!(p->flags & PF_LOCK);
    }
    for (j = 0; j < m_preset_n(EN_BRACKISH); j++)
        for (bk_preset(j, v), i = 0; i < BK_NP; i++)
            in &= v[i] >= ty->dev->par[i].min && v[i] <= (ty->dev->par[i].kind == K_CONT ? 1 : ty->dev->par[i].max);
    snprintf(d, sizeof d, "%d values, %d on %d pages, %d presets from %s to %s, %d numbers kept beside; an instrument %s, in a kit %s", ty->dev->npar, n, ty->dev->npage, m_preset_n(EN_BRACKISH),
             m_preset_name(EN_BRACKISH, 0), m_preset_name(EN_BRACKISH, 17 - 1), ty->blob, ty->category == CAT_INSTRUMENT ? "yes" : "NO", r_padable(EN_BRACKISH) ? "YES" : "no");
    ok("its 33 values each on a page once, every one a step can lock, 17 presets", ty->dev->npar == BK_NP && n == BK_NP && ty->dev->npage == 5 && once && lab && lock && in && m_preset_n(EN_BRACKISH) == 17 && ty->blob == BK_BLOB && ty->category == CAT_INSTRUMENT && !r_padable(EN_BRACKISH), d);
}
static const char *g_dir;
static FILE *from(const char *name) { char p[600]; snprintf(p, sizeof p, "%s/%s", g_dir, name); return fopen(p, "r"); }
/* ---- every value's words, against the approved mockup's */
static void t_words(void)
{
    FILE *f = from("words.txt");
    char line[120], num[24], unit[12], say[64], got[40], bad[200] = "", low[64];
    int n = 0, wrong = 0, spoken = 0, i, j;
    while (f && fgets(line, sizeof line, f) && line[0] != '-') {
        char *bar = strchr(line, '|');
        const int id = atoi(line);
        const float v = (float)atof(strchr(line, ' ') + 1);
        const fd_param *p = &dev()->par[id];
        bar[strcspn(bar, "\r\n")] = 0;
        par_text(p, v, num, unit, say);
        snprintf(got, sizeof got, "%s%s", num, unit);      /* (a unit is drawn after its number, a space or none between, as every device's) */
        if (strcmp(got, bar + 1) && !wrong++)
            snprintf(bad, sizeof bad, "; %s at %g says %s, not %s", p->label, (double)v, got, bar + 1);
        n++;
        /* .. and said: the name, a colon, and words, never letters in a row */
        for (i = 0; say[i] && i < 63; i++)
            low[i] = say[i];
        low[i] = 0;
        j = strncmp(low, p->name, strlen(p->name)) || low[strlen(p->name)] != ':';
        for (i = (int)strlen(p->name) + 1; !j && low[i]; i++)
            j = low[i] >= 'A' && low[i] <= 'Z' && !(bar[1] >= '1' && bar[1] <= '9');       /* ("1/16T" is said as every device says it) */
        if (j && !spoken++)
            snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "; %s at %g is said as %s", p->label, (double)v, say);
    }
    if (f)
        fclose(f);
    snprintf(d, sizeof d, "%d places tried, %d wrong, %d said badly%s", n, wrong, spoken, bad);
    ok("every value says what the approved mockup says", n > 19000 && !wrong && !spoken, d);
    {
        static const struct { int id; float v; const char *say; } S[] = { { BK_SHAPE, 0.27f, "Shape: bowl, a little more" }, { BK_SHAPE, 0, "Shape: tube" }, { BK_EARX, 0.385f, "Ear Across: left 23" }, { BK_RIPPLE, 3, "Ripple: up 3 tanks" },
            { BK_RIPPLE, -1, "Ripple: down 1 tank" }, { BK_HEAT, 0.5f, "Heat: room" }, { BK_CREATURE, 1, 0 }, { BK_SPEED, 1, "Speed: one half" }, { BK_ONHIT, 2, "On Hit: dice" }, { BK_OCTAVE, 0, "Octave: 0" } };
        int bad2 = 0;
        d[0] = 0;
        for (i = 0; i < (int)(sizeof S / sizeof S[0]); i++) {
            par_text(&dev()->par[S[i].id], S[i].v, num, unit, say);
            snprintf(d + strlen(d), sizeof d - strlen(d), "%s%s", i ? ", " : "", say);
            bad2 += S[i].say && strcasecmp(say, S[i].say) != 0;
        }
        ok("and is said as words", !bad2, d);
    }
}
/* ---- its dice: the hash, the 1,024 sides and as many nudges are the approved ones */
static int row(char *s, float *want, float *got)       /* 33 values of a line, seven decimals each: how many of them are others */
{
    int i, wrong = 0;
    char *p = s;
    for (i = 0; i < BK_NP; i++) {
        want[i] = (float)strtod(p, &p);
        wrong += i != BK_ONHIT && fabs((double)want[i] - (double)got[i]) > 1.3e-7;
    }
    return wrong;
}
static void t_dice(void)
{
    FILE *f = from("hash.txt");
    char line[800];
    int n = 0, wrong = 0, a, b, c, e, at = 0, nd = 0, nn = 0, bad = 0, first = -1;
    double want;
    while (f && fscanf(f, "%d %d %d %d %lf", &a, &b, &c, &e, &want) == 5)
        n++, wrong += bk_hash(a, b, c, e) * 4294967296.0 != want;
    if (f)
        fclose(f);
    f = from("throws.txt");
    while (f && fgets(line, sizeof line, f)) {
        float v[BK_NP], w[BK_NP];
        int k, moved, x;
        if (line[0] == 'd' && sscanf(line, "d %d %n", &k, &at) == 1) {
            v[BK_ONHIT] = 2, bk_throw(k, v), x = row(line + at, w, v) || v[BK_ONHIT] != 2, nd++;
        } else if (sscanf(line, "n %d %d %n", &k, &moved, &at) == 2) {
            v[BK_ONHIT] = 3, bk_throw(k / 977, v), x = bk_nudge(v, k) != moved || row(line + at, w, v) || v[BK_ONHIT] != 3, nn++;
        } else
            continue;
        if (x && !bad++)
            first = k;
    }
    if (f)
        fclose(f);
    snprintf(d, sizeof d, "%d hashes, %d wrong; %d sides and %d nudges, %d wrong (the first %d)", n, wrong, nd, nn, bad, first);
    ok("its hash, its dice and its nudges are the approved ones", n == 4000 && !wrong && nd == 1024 && nn == 1024 && !bad, d);
}
/* ---- kept by the project, copied, given back by UNDO */
static void t_file(void)
{
    float v[BK_NP], got[BK_NP];
    char *a, *b;
    size_t na, nb;
    int i, same, copied, twice, lay;
    w_new(), w_engine(T, EN_BRACKISH, 3);
    for (i = 0; i < BK_NP; i++) {
        const fd_param *p = &dev()->par[i];
        v[i] = p->kind == K_CONT ? 0.03f + 0.029f * (float)i : p->min + (float)((i * 3 + 1) % (int)(p->max - p->min + 1));
        w_set(T, DV_SOUND, i, v[i]);
    }
    k()->sblob[BKB_SIDE] = 418, k()->sblob[BKB_NUDGES] = 2;
    w_lock(T, 0, 4, BK_ONHIT, 2), w_lock(T, 0, 4, BK_SHAPE, 0.9f);
    a = st_to_text(&P, &na);
    C(FC_TRACK_COPY, 3, -1, T, 0, 0, 0);
    copied = P.t[3].engine == EN_BRACKISH && !memcmp(P.t[3].synth, k()->synth, sizeof(float) * BK_NP) && P.t[3].sblob[0] == 418 && P.t[3].layout == LY_TANKS && P.t[3].clip[0].nl == 2;
    w_new();
    i = full(FC_PROJECT_LOAD, 0, -1, -1, -1, 0, 0, 0, 0, a, (int)na);
    memcpy(got, k()->synth, sizeof got);
    same = 1;
    for (i = 0; i < BK_NP; i++)
        same &= fabsf(got[i] - v[i]) < 1e-5f;
    lay = k()->layout;
    b = st_to_text(&P, &nb);
    twice = na == nb && !memcmp(a, b, na);
    snprintf(d, sizeof d, "33 values %s, its side of the dice %d and nudges %d, layout %s, %d locks; written again %s; a copy of the track %s", same ? "the same" : "CHANGED", k()->sblob[0], k()->sblob[1], FD_LAYOUT_NAME[lay], k()->clip[0].nl,
             twice ? "the same file" : "ANOTHER FILE", copied ? "has it all" : "DIFFERS");
    ok("a project keeps it, and a track copied has all of it", same && k()->engine == EN_BRACKISH && k()->sblob[0] == 418 && k()->sblob[1] == 2 && lay == LY_TANKS && k()->clip[0].nl == 2 && twice && copied, d);
    free(a), free(b);
}
/* ---- its name (docs/M0-AUDIT.md 751) */
static void t_name(void)
{
    char a[6][32];
    int blob[2];
    w_new(), w_engine(T, EN_BRACKISH, 2);
    snprintf(a[0], 32, "%s", title());
    k()->sblob[0] = 418, snprintf(a[1], 32, "%s", title());
    k()->sblob[1] = 2, snprintf(a[2], 32, "%s", title());
    full(FC_DEVICE_NAME, 0, T, -1, -1, 0, 0, 0, 0, "MURKY", 5);
    snprintf(a[3], 32, "%s", title());
    blob[0] = k()->sblob[0], blob[1] = k()->sblob[1];
    k()->sblob[1] = 1, snprintf(a[4], 32, "%s", title());
    k()->sblob[0] = 9, w_engine(T, EN_BRACKISH, 5), snprintf(a[5], 32, "%s", title());
    snprintf(d, sizeof d, "%s; %s; %s; named %s (its numbers then %d %d); nudged %s; another preset %s", a[0], a[1], a[2], a[3], blob[0], blob[1], a[4], a[5]);
    ok("its name: the preset's, the dice's side, the nudges, or the player's own", !strcmp(a[0], bk_preset_name(2)) && !strcmp(a[1], "DICE 417") && !strcmp(a[2], "DICE 417 +2") && !strcmp(a[3], "MURKY") && !blob[0] && !blob[1] && !strcmp(a[4], "MURKY +1") && !strcmp(a[5], bk_preset_name(5)), d);
    {   /* a preset of the player's own: its name, no throw */
        static const char PRE[] = "{\"feverdream-preset\":1,\"name\":\"POND\",\"device\":{\"type\":45,\"ver\":1,\"p\":{\"0\":0.7000},\"blob\":[7,3]}}";
        const int r = full(FC_PRESET_LOAD, 0, T, -1, -1, 0, 0, 0, 0, PRE, (int)sizeof PRE - 1);
        snprintf(d, sizeof d, "loaded with %d%s%s; it is called %s, its numbers %d %d", r, why[0] ? ": " : "", why, title(), k()->sblob[0], k()->sblob[1]);
        ok("a preset loaded brings its own name and no throw", r != -1000 && !strcmp(title(), "POND") && !k()->sblob[0] && !k()->sblob[1], d);
    }
}
/* ---- its pads come with it and go with it */
static void t_layout(void)
{
    int a, b, c, e, strum, back, other;
    w_new();
    a = k()->layout;
    w_engine(T, EN_BRACKISH, 0), b = k()->layout;
    w_engine(T, EN_STRUM, 0), strum = k()->layout;
    w_engine(T, EN_BRACKISH, 0), back = k()->layout;
    w_engine(T, EN_FM, 0), c = k()->layout;
    k()->layout = LY_CHROM, w_engine(T, EN_JUNE, 0), other = k()->layout;
    w_engine(T, EN_BRACKISH, 0), k()->layout = LY_KEYS, w_engine(T, EN_BRACKISH, 4), e = k()->layout;
    snprintf(d, sizeof d, "%s, with BRACKISH %s, with STRUM %s, BRACKISH again %s, FM %s; ISO CHROM through another instrument: %s; 2 OCTAVES chosen on BRACKISH through another preset: %s", FD_LAYOUT_NAME[a], FD_LAYOUT_NAME[b], FD_LAYOUT_NAME[strum],
             FD_LAYOUT_NAME[back], FD_LAYOUT_NAME[c], FD_LAYOUT_NAME[other], FD_LAYOUT_NAME[e]);
    ok("TANKS comes with BRACKISH and goes with it, as STRUM's do", b == LY_TANKS && strum == LY_STRUM && back == LY_TANKS && c == LY_INKEY && other == LY_CHROM && e == LY_KEYS, d);
}
/* ---- the pictures: how many numbers, and nothing for another instrument */
static void t_views(void)
{
    const float *v;
    int n0, n1, n2, none, i, bad = 0, home[8];
    w_new(), w_engine(T, EN_BRACKISH, 0), roll(0.1);
    v = x_fx_view(T, BK_SLOT, 0), n0 = v ? (int)v[0] : -1;
    for (i = 0; v && i < BK_NT; i++)
        home[i] = (int)v[1 + BKV_TANKS + i * BK_VBRIEF];
    for (i = 0; v && i < n0; i++)
        bad += !isfinite(v[1 + i]);
    for (i = 0; v && i < BK_NP; i++)
        bad += v[1 + BKV_VAL + i] != k()->synth[i];
    v = x_fx_view(T, BK_SLOT, 5), n1 = v ? (int)v[1 + BKV_FRONT] : -1;
    v = x_fx_view(T, BK_SLOT_ALL, 0), n2 = v ? (int)v[0] : -1;
    w_engine(T, EN_FM, 0), roll(0.1);
    none = !x_fx_view(T, BK_SLOT, 0) && !x_fx_view(T, BK_SLOT_ALL, 0) && !x_fx_view(-1, BK_SLOT, 0) && !x_fx_view(FD_NT, BK_SLOT, 0);
    snprintf(d, sizeof d, "%d and %d numbers, tank %d in front when asked, %d not as they should be; the tanks' notes %d %d %d .. %d; another instrument %s", n0, n2, n1 + 1, bad, home[0], home[1], home[2], home[7], none ? "has none" : "ANSWERS");
    ok("its two pictures: 449 numbers and 1072, for a BRACKISH alone", n0 == 449 && n2 == 1072 && n1 == 4 && !bad && none && home[0] == 60 && home[7] == 60 + m_t_scale_pitch(k(), 7), d);
}
/* ---- INST_ACT, in words on anything else */
static void t_act(void)
{
    char a[80], b[80], c[80], e[80];
    int r;
    w_new(), w_engine(T, EN_BRACKISH, 0);
    r = C(FC_INST_ACT, T, -1, 9, 0, 0, 0), snprintf(a, sizeof a, "%s", why);
    r = r == -1000 && C(FC_INST_ACT, T, -1, 0, 0, 0, 0) == -1000;
    r &= C(FC_INST_ACT, T, -1, BKA_DICE, 1024, 0, 0) == -1000, snprintf(b, sizeof b, "%s", why);
    r &= C(FC_INST_ACT, T, -1, BKA_NUDGE, 1000000, 0, 0) == -1000, snprintf(c, sizeof c, "%s", why);
    w_engine(T, EN_FM, 0);
    r &= C(FC_INST_ACT, T, -1, BKA_DICE, 1, 0, 0) == -1000, snprintf(e, sizeof e, "%s", why);
    C(FC_TRACK_TYPE, T, -1, TY_KIT, 0, 0, 0), r &= C(FC_INST_ACT, T, -1, BKA_DICE, 1, 0, 0) == -1000;
    snprintf(d, sizeof d, "%s. %s. %s. On FM: %s", a, b, c, e);
    ok("INST_ACT refuses what it cannot do, in words", r && a[0] && b[0] && c[0] && e[0], d);
}
/* ---- ON HIT belongs to its own steps */
static void t_onhit(void)
{
    char a[80], b[80], c[80], *txt;
    uint32_t me;
    int mode, r, lane, other, rec, held, i, n;
    size_t len;
    w_new(), w_engine(T, EN_BRACKISH, 0);
    w_toggle(T, 0, 0, 60);
    me = k()->id_src;
    w_lock(T, 0, 0, BK_ONHIT, 2), w_lock(T, 0, 0, BK_SPEED, 3);
    r = C(FC_LANE_MODE, T, 0, BK_ONHIT, LANE_HOLD, (int)me, 0) == -1000, snprintf(a, sizeof a, "%s", why);
    r &= C(FC_LANE_MODE, T, 0, BK_ONHIT, LANE_TRIG, (int)me, 0) != -1000;
    other = C(FC_LANE_MODE, T, 0, BK_SPEED, LANE_HOLD, (int)me, 0) != -1000;
    r &= C(FC_ARR_ALANE, T, -1, 0, BK_ONHIT, (int)me, 0) == -1000, snprintf(b, sizeof b, "%s", why);
    other &= C(FC_ARR_ALANE, T, -1, 0, BK_SPEED, (int)me, 0) != -1000;
    snprintf(c, sizeof c, "%s", m_map_why(&P, T, me, BK_ONHIT, 2, 0) ? m_map_why(&P, T, me, BK_ONHIT, 2, 0) : "TAKEN");
    other &= !m_map_why(&P, T, me, BK_SPEED, 2, 0);
    r &= C(FC_MAP, T, -1, BK_ONHIT, 2, (int)me, 0.5f) == -1000;
    /* turned while Record is on: the step's own still, where SPEED's lane holds */
    C(FC_LANE_MODE, T, 0, BK_SPEED, LANE_TRIG, (int)me, 0);
    C(FC_RECORD, -1, -1, 1, 0, 0, 0), C(FC_LAUNCH, T, 0, 1, 0, 0, 0), w_play(1), roll(0.3);
    n = k()->clip[0].nl;
    full(FC_PARAM_SET, 0, T, -1, DV_SOUND, BK_ONHIT, -1, (int)me, 1, 0, 0), full(FC_PARAM_SET, 0, T, -1, DV_SOUND, BK_SPEED, -1, (int)me, 4, 0, 0), roll(0.3);
    rec = k()->clip[0].nl - n;
    held = m_lmode_get(&k()->clip[0], me, BK_SPEED), mode = m_lmode_get(&k()->clip[0], me, BK_ONHIT);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0), w_play(0), roll(0.1);
    /* a file that has such a lane all the same */
    m_lmode_set(&k()->clip[0], me, BK_ONHIT, LANE_HOLD);
    txt = st_to_text(&P, &len);
    i = full(FC_PROJECT_LOAD, 0, -1, -1, -1, 0, 0, 0, 0, txt, (int)len) != -1000;
    lane = m_lmode_get(&k()->clip[0], k()->id_src, BK_ONHIT);
    free(txt);
    snprintf(d, sizeof d, "LANE_MODE: %s. The timeline: %s. A macro: %s. SPEED is taken by all three: %s. Turned while recording: %d written, ON HIT's lane %d and SPEED's %d (0 is TRIG); a file with such a lane opens with %d", a, b, c, other ? "yes" : "NO", rec, mode, held, lane);
    ok("ON HIT works on its own steps only", r && other && rec >= 2 && mode == LANE_TRIG && held == LANE_HOLD && i && lane == LANE_TRIG && !strcmp(a, "ON HIT works on its own steps only") && !strcmp(c, a), d);
}

extern const fd_inclass E_BRACKISH;
/* ------------------------------------------------------------------ the instrument by itself: played as the engine plays it, its sound kept */
typedef struct { long at; int what, a, b; uint32_t w[2]; float lv[BK_NP]; } ev;        /* what: 1 a note, 0 let go, 2 a step's locks without a note */
typedef struct { void *z; float v[FD_NINSTV]; double bpm; long at; int playing; } rig;
static rig *rig_new(void) { rig *g = calloc(1, sizeof *g); g->z = calloc(1, E_BRACKISH.state_size), g->bpm = 120, bk_bind(g->z, 0), bk_preset(0, g->v); return g; }
static void rig_free(rig *g) { bk_unbind(g->z), free(g->z), free(g); }
static fd_inctx rig_x(const rig *g) { const fd_inctx x = { FD_SR, (float)g->bpm, g->playing ? (double)g->at / FD_SR * g->bpm / 60 : 0, g->v, { 0, 0 }, g->playing, 0 }; return x; }
static void rig_on(rig *g, int pitch, int vel, const uint32_t *w, const float *lv)
{
    static const float none[FD_NINSTV];
    const uint32_t lw[FD_NINSTV / 32] = { w ? w[0] : 0, w ? w[1] : 0 };
    const fd_noteon n = { pitch, vel, 0, lw[0], lv ? lv : none, lw };
    const fd_inctx x = rig_x(g);
    E_BRACKISH.note_on(g->z, &x, &n);
}
static void rig_off(rig *g, int pitch) { const fd_inctx x = rig_x(g); E_BRACKISH.note_off(g->z, &x, pitch); }
static void rig_stop(rig *g) { E_BRACKISH.all_off(g->z), g->playing = 0, g->at = 0; }
static void rig_play(rig *g, float *o, long n, int block, const ev *e, int ne)         /* n frames into o (left and right in turn), in blocks of so many, cut where something is played */
{
    long end = g->at + n, stop;
    int i = 0, k;
    float l[512], r[512];
    while (i < ne && e[i].at < g->at)
        i++;
    for (; g->at < end; g->at = stop) {
        for (; i < ne && e[i].at <= g->at; i++) {
            float lv[FD_NINSTV] = { 0 };
            memcpy(lv, e[i].lv, sizeof e[i].lv);
            if (e[i].what == 1)
                rig_on(g, e[i].a, e[i].b, e[i].w, lv);
            else if (!e[i].what)
                rig_off(g, e[i].a);
            else {
                const uint32_t lw[FD_NINSTV / 32] = { e[i].w[0], e[i].w[1] };
                E_BRACKISH.lockw(g->z, lw, lv);
            }
        }
        stop = g->at + block > end ? end : g->at + block;
        if (i < ne && e[i].at < stop)
            stop = e[i].at;
        k = (int)(stop - g->at), memset(l, 0, sizeof l), memset(r, 0, sizeof r);
        {
            const fd_inctx x = rig_x(g);
            E_BRACKISH.render(g->z, &x, l, r, k);
        }
        while (o && k--)
            o[2 * (g->at + k - (end - n))] = l[k], o[2 * (g->at + k - (end - n)) + 1] = r[k];
    }
}
#define LOCK(e, id, x) ((e).w[(id) >> 5] |= 1u << ((id) & 31), (e).lv[id] = (float)(x))
static int song(ev *e)                                  /* three seconds with everything in them: notes, a chord, locks with a note and without, the three rows, every ON HIT */
{
    int n = 0;
    memset(e, 0, 40 * sizeof *e);
#define EV(t, w, p, vel) (e[n].at = (t), e[n].what = (w), e[n].a = (p), e[n].b = (vel), n++)
    EV(0, 1, 60, 110), EV(5512, 1, 67, 90), EV(8000, 0, 60, 0), LOCK(e[n], BK_ONHIT, BKA_DICE), EV(11025, 1, 64, 120), LOCK(e[n], BK_WATER, 0.9), LOCK(e[n], BK_MOTION, 6), EV(16537, 1, 62, 100);
    EV(20000, 0, 67, 0), EV(22050, 1, 3, 100), LOCK(e[n], BK_ONHIT, BKA_NUDGE), LOCK(e[n], BK_CRACK, 0.5), EV(27562, 2, 0, 0), EV(30000, 1, 61, 80), LOCK(e[n], BK_RIPPLE, 4), LOCK(e[n], BK_RTIME, 1), EV(33075, 1, 69, 127);
    EV(38587, 0, 3, 0), EV(38587, 1, 11, 90), EV(44100, 1, 20, 100), LOCK(e[n], BK_ONHIT, BKA_UNDO), EV(49612, 1, 72, 100), EV(55125, 0, 20, 0), LOCK(e[n], BK_HEAT, 1), EV(55125, 2, 0, 0), EV(60001, 0, 64, 0), EV(60001, 0, 62, 0);
    LOCK(e[n], BK_ONHIT, BKA_DICE), LOCK(e[n], BK_LEVEL, 0.9), EV(66150, 1, 57, 115), EV(77175, 1, 60, 70), LOCK(e[n], BK_ONHIT, BKA_KEEP), EV(88200, 2, 0, 0), EV(99225, 1, 65, 100), EV(110250, 0, 65, 0), EV(110250, 0, 69, 0);
#undef EV
    return n;
}
#define SONG 132300
static void t_bits(void)
{
    static const int BLOCK[4] = { 128, 32, 37, 512 };
    static float A[2 * SONG], B[2 * SONG];
    static ev e[40];
    char d[600], bad[400] = "", again[400] = "";
    const int ne = song(e);
    int p, b, nb = 0, na = 0, loud = 0;
    long i;
    for (p = 0; p < 17; p++) {
        rig *g = 0;
        for (b = 0; b < 4; b++) {
            if (g)
                rig_free(g);
            g = rig_new(), bk_preset(p, g->v), g->playing = 1, rig_play(g, b ? B : A, SONG, BLOCK[b], e, ne);
            if (b && memcmp(A, B, sizeof A))
                nb++, snprintf(bad + strlen(bad), sizeof bad - strlen(bad), " %s in blocks of %d;", m_preset_name(EN_BRACKISH, p), BLOCK[b]);
        }
        for (i = 0; i < 2 * SONG; i++)
            if (fabsf(A[i]) > 0.02f) {
                loud++;
                break;
            }
        rig_stop(g);                                    /* and stopped, left until it makes no sound at all, and played again */
        for (b = 0; b < 40; b++) {
            rig_play(g, B, 44100, 128, 0, 0);
            for (i = 0; i < 2 * 44100 && B[i] == 0; i++)
                ;
            if (i == 2 * 44100)
                break;
        }
        g->playing = 1, g->at = 0, rig_play(g, B, SONG, 128, e, ne);
        if (b == 40 || memcmp(A, B, sizeof A))
            na++, snprintf(again + strlen(again), sizeof again - strlen(again), " %s%s;", m_preset_name(EN_BRACKISH, p), b == 40 ? " never silent" : "");
        rig_free(g);
    }
    snprintf(d, sizeof d, "17 presets, three seconds of notes, locks, the three rows and ON HIT; %d heard; %d different%s", loud, nb, bad);
    ok("the same bits in blocks of 32, 37, 128 and 512", !nb && loud == 17, d);
    snprintf(d, sizeof d, "17 presets, %d different%s", na, again);
    ok("stopped until silent and played again, the same bits as a new one", !na, d);
}
static double cents(const float *x, double f)           /* how far from f a single ring is, by how its place in its wave moves in half a second */
{
    double ph[2], c, s;
    int i, k;
    for (k = 0; k < 2; k++) {
        const long at = 13230 + k * 22050;
        for (i = 0, c = s = 0; i < 32768; i++) {
            const double w = 0.5 - 0.5 * cos(2 * M_PI * (i + 0.5) / 32768), a = 2 * M_PI * f * (double)(at + i) / FD_SR;
            c += w * x[at + i] * cos(a), s -= w * x[at + i] * sin(a);
        }
        ph[k] = atan2(s, c);
    }
    c = ph[1] - ph[0], c -= 2 * M_PI * floor(c / (2 * M_PI) + 0.5);
    return 1200 * log2(1 + c / (2 * M_PI * 0.5) / f);
}
static void t_tune(void)                                /* the first mode's two rings, taken apart again by where each stands left and right */
{
    static const double SPLIT[5] = { 0.0007, 0.0014, 0.0009, 0.0003, 0.0022 };
    static float o[2 * 88200], a[88200], b[88200];
    double worst = 0;
    char d[300], at[100] = "";
    int s, m, q, w, n, i, tried = 0;
    for (s = 0; s < 3; s++) for (m = 0; m < 5; m++) for (q = 0; q < 4; q++) for (w = 0; w < 3; w++) for (n = 0; n < 2; n++) {
        const int note = n ? 72 : 48;
        const double f = 440 * pow(2, (note - 69) / 12.0), pa = (0.5 + 0.32 + 0.12) * M_PI / 2, pb = (0.5 + 0.12 - 0.32) * M_PI / 2, det = cos(pa) * sin(pb) - sin(pa) * cos(pb);
        double ca, cb;
        rig *g = rig_new();
        g->v[BK_SHAPE] = (float[]){ 0, 0.4f, 1 }[s], g->v[BK_MATERIAL] = (float)m, g->v[BK_LIQUID] = (float)q, g->v[BK_WATER] = (float[]){ 0, 0.5f, 1 }[w], g->v[BK_RING] = 1, g->v[BK_LEVEL] = 0.3f, g->v[BK_HEAT] = 0.5f, g->v[BK_SPREAD] = 1, g->v[BK_EARX] = 1;
        g->v[BK_CRACK] = g->v[BK_RUB] = g->v[BK_RAIN] = g->v[BK_SLOSH] = g->v[BK_SPLASH] = g->v[BK_MOTION] = g->v[BK_RIPPLE] = g->v[BK_CREATURE] = g->v[BK_FOCUS] = 0, g->v[BK_TILT] = 0.5f, g->v[BK_OCTAVE] = 0;
        rig_on(g, note, 100, 0, 0), rig_play(g, o, 88200, 128, 0, 0), rig_free(g);
        for (i = 0; i < 88200; i++)
            a[i] = (float)((o[2 * i] * sin(pb) - o[2 * i + 1] * cos(pb)) / det), b[i] = (float)((o[2 * i + 1] * cos(pa) - o[2 * i] * sin(pa)) / det);
        ca = fabs(cents(a, f * (1 + SPLIT[m]))), cb = fabs(cents(b, f * (1 - SPLIT[m]))), ca = cb > ca ? cb : ca, tried++;
        if (!(ca <= worst))
            worst = ca, snprintf(at, sizeof at, "shape %d, material %d, liquid %d, water %d, note %d", s, m, q, w, note);
    }
    snprintf(d, sizeof d, "%d tanks, the furthest off %.3f cents (%s)", tried, worst, at);
    ok("its first mode is the note, within half a cent", tried == 360 && worst <= 0.5, d);
}
static void t_stop(void)                                /* every preset and 200 throws, each also frozen: six seconds after STOP, nothing */
{
    static float o[2 * 11025];
    char d[400], who[60] = "";
    int c, i, bad = 0, kept = 0;
    double worst = 0;
    for (c = 0; c < 2 * 217; c++) {
        rig *g = rig_new();
        double p = 0;
        const int k = c / 2;
        if (k < 17)
            bk_preset(k, g->v);
        else
            bk_throw((k - 17) * 5 + 3, g->v);
        if (c & 1)
            g->v[BK_HEAT] = 0;
        g->playing = 1, rig_on(g, 60, 120, 0, 0), rig_on(g, 64, 120, 0, 0), rig_on(g, 72, 120, 0, 0), rig_play(g, 0, 66150, 512, 0, 0);
        rig_stop(g), rig_play(g, 0, 6 * 44100, 512, 0, 0), rig_play(g, o, 11025, 512, 0, 0);
        for (i = 0; i < 2 * 11025; i++)
            p = fabs(o[i]) > p ? fabs(o[i]) : p;
        {
            float l[64] = { 0 }, r[64] = { 0 };
            const fd_inctx x = rig_x(g);
            kept += E_BRACKISH.render(g->z, &x, l, r, 64) != 0;
        }
        if (p > worst)
            worst = p, snprintf(who, sizeof who, "%s %d%s", k < 17 ? "preset" : "throw", k < 17 ? k : (k - 17) * 5 + 3, c & 1 ? ", frozen" : "");
        bad += p > 0.001;
        rig_free(g);
    }
    snprintf(d, sizeof d, "17 presets and 200 throws, as they are and frozen: the loudest %.1f dB (%s), %d over -60; %d with a tank still counted as sounding", 20 * log10(worst + 1e-9), who, bad, kept);
    ok("six seconds after STOP there is nothing to hear", !bad && !kept, d);
}
static uint32_t g_r = 1;
static double any(void) { g_r = g_r * 1664525u + 1013904223u; return (double)(g_r >> 8) / 16777216.0; }
static void t_random(uint32_t from, const char *name)                              /* ten minutes of anything at all. A click is a corner at the edge of a tick or of what was played, far sharper than any in the 64 on each side of it */
{
    enum { MIN = 60 * 44100 };
    static float o[2 * MIN + 512];
    rig *g = rig_new();
    char d[400], first[120] = "";
    int m, held[8] = { 0 }, i, k, clicks = 0, broken = 0;
    double peak = 0, sharp = 0;
    long q;
    g_r = from, g->playing = 1, memset(o, 0, 256 * sizeof(float));
    for (m = 0; m < 10; m++) {
        for (q = 0; q < MIN;) {
            const long n = 64 * (1 + (long)(any() * 200));
            const double w = any();
            float lv[FD_NINSTV] = { 0 };
            uint32_t lw[2] = { 0, 0 };
            for (i = 0; i < 4 && any() < 0.4; i++)
                k = (int)(any() * BK_NP) % BK_NP, lw[k >> 5] |= 1u << (k & 31), lv[k] = dev_param(dev_engine(EN_BRACKISH), k)->min + (float)any() * (dev_param(dev_engine(EN_BRACKISH), k)->max - dev_param(dev_engine(EN_BRACKISH), k)->min), lv[k] = k == BK_SHAPE || (k > BK_MATERIAL && k < BK_LIQUID) || (k > BK_LIQUID && k < BK_MOTION) || k == BK_FORCE || k == BK_TILT || k == BK_NERVES || k == BK_SPREAD || k == BK_LEVEL ? lv[k] : roundf(lv[k]);
            i = (int)(any() * 8);
            if (w < 0.45) {
                if (held[i])
                    rig_off(g, held[i]);
                rig_on(g, held[i] = 36 + (int)(any() * 49), 1 + (int)(any() * 127), lw, lv);
            } else if (w < 0.7 && held[i])
                rig_off(g, held[i]), held[i] = 0;
            else if (w < 0.76)
                rig_on(g, (int)(any() * 24), 1 + (int)(any() * 127), lw, lv);
            else if (w < 0.80)
                rig_off(g, (int)(any() * 24));
            else if (w < 0.84) {
                const uint32_t all[FD_NINSTV / 32] = { lw[0], lw[1] };
                E_BRACKISH.lockw(g->z, all, lv);
            } else if (w < 0.94) {
                for (k = 0; k < BK_NP; k++)
                    if (lw[k >> 5] >> (k & 31) & 1)
                        g->v[k] = lv[k];
            } else if (w < 0.96)
                bk_preset((int)(any() * 17), g->v);
            else if (w < 0.98)
                bk_throw((int)(any() * BK_SIDES), g->v);
            else if (w < 0.985) {
                rig_stop(g), memset(held, 0, sizeof held);
                g->playing = any() < 0.7;
            }
            {
                const long n2 = n < MIN - q ? n : MIN - q;
                rig_play(g, o + 2 * q + 256, n2, 128, 0, 0), q += n2;
            }
        }
        for (q = 128; q < 2 * MIN + 256; q++) {
            const double a = fabs(o[q]);
            broken += !(a < 1e9), peak = a > peak ? a : peak;
        }
        for (q = 128 + 128; q + 256 < 2 * MIN; q += 128)        /* (every tick's edge: all that is played or turned falls on one) */
            for (k = 0; k < 2; k++) {
                const float *x = o + q + k;
                double edge = 0, near = 0;
                for (i = -1; i <= 1; i++)
                    edge = fmax(edge, fabs((double)x[2 * i] - 2.0 * x[2 * i - 2] + x[2 * i - 4]));
                for (i = -60; i < 60; i++)
                    if (i < -3 || i > 3)
                        near = fmax(near, fabs((double)x[2 * i] - 2.0 * x[2 * i - 2] + x[2 * i - 4]));
                if (edge > 0.0015 + 4 * near) {
                    if (!clicks++)
                        snprintf(first, sizeof first, "; the first %.4f where %.4f is its own, at %.2f s", edge, near, m * 60 + (double)(q - 256) / 88200);
                    sharp = fmax(sharp, edge / (near + 1e-9));
                }
            }
        memcpy(o, o + 2 * MIN, 256 * sizeof(float));
    }
    rig_free(g);
    snprintf(d, sizeof d, "%d broken numbers, the peak %.3f, %d clicks%s", broken, peak, clicks, first);
    ok(name, !broken && peak <= 1 && !clicks, d);
}
static void t_size(void)
{
    char d[100];
    snprintf(d, sizeof d, "%u bytes", (unsigned)E_BRACKISH.state_size);
    ok("its state is under 64 KB", E_BRACKISH.state_size <= 65536, d);
}

/* ---- the approved cases, played on the class itself (docs/BRACKISH-SPEC.md 2.1): blocks of 128, left and right in turn, before the track's trim */
static int case_play(const char *dir, const char *name, int block, int same)      /* same 1: not written, but compared with what is there. 0: not played, or not the same */
{
    char p[700], line[600], *w;
    FILE *f, *g, *see;
    static float v[FD_NINSTV], l[1024], r[1024], pic[BK_VIEW + BK_VIEW_ALL];
    void *z = calloc(1, E_BRACKISH.state_size);
    long frames = 0, at = 0, next = -1;
    double bpm = 120;
    int playing = 0, i, n = 0, right = 1;
    float press = 0;
    snprintf(p, sizeof p, "%s/%s.txt", dir, name);
    if (!(f = fopen(p, "r")))
        return 0;
    snprintf(p, sizeof p, "%s/%s.f32", dir, name);
    if (!(g = fopen(p, same ? "rb" : "wb"))) {
        fclose(f);
        return 0;
    }
    snprintf(p, sizeof p, "%s/%s.see", dir, name), see = same ? 0 : fopen(p, "wb");       /* four times a second, all that is seen: the picture with tank 1 in front, then 2 .., and all eight */
    memset(v, 0, sizeof v);
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "frames ", 7)) frames = atol(line + 7);
        else if (!strncmp(line, "bpm ", 4)) bpm = atof(line + 4);
        else if (!strncmp(line, "playing ", 8)) playing = atoi(line + 8);
        else if (!strncmp(line, "values ", 7)) {
            for (w = line + 7, i = 0; i < BK_NP; i++)
                v[i] = strtof(w, &w);
            break;
        }
    }
    bk_bind(z, 0), P.t[0].type = TY_SYNTH, P.t[0].engine = EN_BRACKISH;
    line[0] = 0;
    if (fgets(line, sizeof line, f) && line[0] != 'e')
        next = atol(line);
    while (at < frames) {
        const fd_inctx x = { FD_SR, (float)bpm, playing ? at / 44100.0 * bpm / 60 : 0, v, { 0, 0 }, playing, press };
        while (next >= 0 && next <= at) {
            char what[8] = "";
            float lv[FD_NINSTV] = { 0 };
            uint32_t lw[FD_NINSTV / 32] = { 0 };
            int used = 0, a = 0, b = 0, c = 0;
            fd_inctx y = x;
            y.press = press;
            sscanf(line, "%*d %7s%n", what, &used), w = line + used;
            if (!strcmp(what, "on")) a = (int)strtol(w, &w, 10), b = (int)strtol(w, &w, 10), c = (int)strtol(w, &w, 10);
            while ((!strcmp(what, "on") || !strcmp(what, "lock")) && sscanf(w, " %d=%n", &i, &used) == 1 && i >= 0 && i < BK_NP)
                w += used, lv[i] = strtof(w, &w), lw[i >> 5] |= 1u << (i & 31);
            if (!strcmp(what, "on")) {
                const fd_noteon q = { a, b, 0, lw[0], lv, lw };
                if (c)
                    bk_place_at(0, c);
                E_BRACKISH.note_on(z, &y, &q);
            } else if (!strcmp(what, "off")) E_BRACKISH.note_off(z, &y, atoi(w));
            else if (!strcmp(what, "lock")) E_BRACKISH.lockw(z, lw, lv);
            else if (!strcmp(what, "set")) i = (int)strtol(w, &w, 10), v[i] = strtof(w, 0);
            else if (!strcmp(what, "press")) press = strtof(w, 0);
            next = fgets(line, sizeof line, f) && line[0] != 'e' ? atol(line) : -1;
        }
        {
            fd_inctx y = x;
            n = frames - at < block ? (int)(frames - at) : block, y.press = press;
            memset(l, 0, sizeof l), memset(r, 0, sizeof r);
            E_BRACKISH.render(z, &y, l, r, n);
            for (i = 0; i < n; i++) {
                const float o[2] = { l[i], r[i] };
                float was[2];
                if (same)
                    right &= fread(was, sizeof(float), 2, g) == 2 && !memcmp(was, o, sizeof o);
                else
                    fwrite(o, sizeof(float), 2, g);
            }
        }
        at += n;
        if (see && at % (block * 86) == 0 && bk_view(0, 1 + (int)(at / (block * 86)) % BK_NT, pic) && bk_view_all(0, pic + BK_VIEW))
            fwrite(pic, sizeof pic, 1, see);
    }
    if (see)
        fclose(see);
    bk_unbind(z), free(z), fclose(f), fclose(g);
    return right;
}
static int cases(const char *dir, int same)
{
    char p[700], line[100];
    FILE *f;
    int n = 0, bad = 0;
    w_init(), w_new();
    P.root = 0, P.scale = 0, P.t[0].oct = 0, P.t[0].ssrc = 0;
    for (n = 0; n < 200 && !(m_t_scale_pitch(&P.t[0], 1) == 2 && m_t_scale_pitch(&P.t[0], 2) == 4 && m_t_scale_pitch(&P.t[0], 3) == 5 && m_t_scale_pitch(&P.t[0], 6) == 11); n++)
        P.scale = (uint8_t)n;
    if (n == 200)
        return printf("FAIL no major scale\n"), 1;
    snprintf(p, sizeof p, "%s/list.txt", dir);
    if (!(f = fopen(p, "r")))
        return printf("FAIL no %s\n", p), 1;
    for (n = 0; fgets(line, sizeof line, f); n++) {
        line[strcspn(line, "\r\n")] = 0;
        if (!case_play(dir, line, 128, same))
            bad++, printf("FAIL %s: %s\n", line, same ? "not the same bits" : "not played");
    }
    fclose(f);
    if (same)
        printf("%s its sound worked out one by one, as the browser does, is the same bits as four at a time  %d cases, %d different\n", bad || !n ? "FAIL" : "ok  ", n, bad);
    return bad || !n;
}

/* ---- each preset, to be listened to: over the mockup's clip RIFF (tests/brackish/values.js), at its 104 beats a minute */
static int riff(const char *dir)
{
    static const int8_t RIFF[9][4] = { { 0, 69, 1, 110 }, { 2, 72, 1, 84 }, { 3, 76, 1, 96 }, { 6, 74, 2, 104 }, { 8, 69, 1, 84 }, { 10, 67, 1, 100 }, { 11, 69, 1, 76 }, { 13, 64, 2, 108 }, { 15, 62, 1, 72 } };
    const double play = 4 * 4 * 60 / 104.0;
    const long stop = (long)(play * FD_SR / 128 + 0.5) * 128, all = stop + 3 * FD_SR / 128 * 128;
    int i, q;
    for (i = 0; i < m_preset_n(EN_BRACKISH); i++) {
        const uint32_t bytes = (uint32_t)(all * 4), h[11] = { 0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 0x00020001, FD_SR, FD_SR * 4, 0x00100004, 0x61746164, bytes };
        char p[700], *c;
        float peak = 0;
        long at;
        FILE *f;
        w_new(), w_bpm(104), w_engine(T, EN_BRACKISH, i);
        for (q = 0; q < 9; q++)
            C(FC_NOTE_PUT, T, 0, RIFF[q][0], RIFF[q][1], RIFF[q][3], (float)(RIFF[q][2] * 24));
        C(FC_LAUNCH, T, 0, 1, 0, 0, 0);
        snprintf(p, sizeof p, "%s/%02d-%s.wav", dir, i + 1, m_preset_name(EN_BRACKISH, i));
        for (c = strrchr(p, '/'); *c; c++)
            if (*c == ' ')
                *c = '-';
        if (!(f = fopen(p, "wb")))
            return perror(p), 1;
        fwrite(h, 4, 11, f), w_play(1);
        for (at = 0; at < all; at += 128) {
            const float *o;
            int16_t w[256];
            if (at == stop)
                w_play(0);
            o = w_render(128);
            for (q = 0; q < 256; q++)
                peak = fmaxf(peak, fabsf(o[q])), w[q] = (int16_t)lroundf(fmaxf(-1, fminf(1, o[q])) * 32767);
            fwrite(w, 2, 256, f);
        }
        fclose(f), printf("%-32s peak %.1f dB\n", strrchr(p, '/') + 1, 20 * log10(peak + 1e-9));
    }
    return 0;
}
int main(int argc, char **argv)
{
    if (argc > 2 && !strcmp(argv[1], "--riff"))
        return w_init(), riff(argv[2]);
    if (argc > 2 && (!strcmp(argv[1], "--cases") || !strcmp(argv[1], "--same")))
        return cases(argv[2], argv[1][2] == 's');
    w_init(), w_new(), w_master(0.8f);
    w_engine(T, EN_BRACKISH, 0);
    t_device();
    if (argc > 1)
        g_dir = argv[1], t_words(), t_dice();
    t_file(), t_name(), t_layout(), t_views(), t_act(), t_onhit();
    t_size(), t_tune(), t_bits(), t_stop();
    t_random(1, "ten minutes of any notes, values, locks and presets: no broken number, nothing over 1, no click"), t_random(1015568748, "ten minutes of others");
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
