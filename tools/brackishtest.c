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
 *   fd-brackishtest --export FILE  a song with three of them, from a new engine, as a WAV file: made twice it is the same file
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

/* ---- in a song (docs/M0-AUDIT.md 755): what steps throw, when, and what each thing that happens does to it and to what swims */
static const float *pic(int slot, int n) { static const float none[BK_VIEW_ALL + 1]; const float *v = x_fx_view(T, slot, n); return v ? v + 1 : none; }
static int over(void) { return (int)pic(BK_SLOT, 0)[BKV_THROWN]; }                  /* something thrown is heard */
static int side(void) { return (int)pic(BK_SLOT, 0)[BKV_SIDE] - 1; }
static int nudges(void) { return (int)pic(BK_SLOT, 0)[BKV_NUDGES]; }
static int did(void) { return (int)pic(BK_SLOT, 0)[BKV_DID]; }
static float fear(void) { const float *v = pic(BK_SLOT_ALL, 0); float f = 0; int i, q; for (i = 0; i < BK_NT; i++) for (q = 0; q < 2; q++) f = fmaxf(f, v[i * BK_VTANK + BKT_FISH + 13 * q + 3]); return f; }
static float walked(void) { const float *v = pic(BK_SLOT_ALL, 0); float n = 0; int i, q; for (i = 0; i < BK_NT; i++) for (q = 0; q < 2; q++) n += v[i * BK_VTANK + BKT_FISH + 13 * q + 10]; return n; }      /* a tardigrade's steps are counted */
static int drawn(double quarter) { return (int)floor(bk_hash(7 + 101 * T, 1 + (int)floor(quarter * 8 + 0.27), 71, 0) * BK_SIDES); }       /* the side a DICE there throws */
#define BAR (4 * 60 / 120.0)
static void put(int c, int step, int pitch, int steps) { C(FC_NOTE_PUT, T, c, step, pitch, 110, (float)(steps * 24)); }
/* a WATER BEAR, its values its own under what is thrown: clip 1 throws at its first step and nudges at its ninth; clip 2 throws nothing, and has its first note on its third beat */
static void swim(void)
{
    int i;
    w_new(), w_bpm(120), w_engine(T, EN_BRACKISH, 14);
    C(FC_LAUNCH_AT, -1, -1, 0, 0, 0, 0);
    for (i = 0; i < 4; i++)
        put(0, 4 * i, 60 + 3 * i, 3), w_lock(T, 0, 4 * i, BK_CREATURE, 8), w_lock(T, 0, 4 * i, BK_COUNT, 2), w_lock(T, 0, 4 * i, BK_NERVES, 0.85f);     /* (whatever the dice say, two of them swim) */
    w_lock(T, 0, 0, BK_ONHIT, BKA_DICE), w_lock(T, 0, 8, BK_ONHIT, BKA_NUDGE);
    put(1, 8, 62, 3), put(1, 12, 65, 3);
    k()->sblob[0] = k()->sblob[1] = 0;
}
static void swims(double bars) { swim(), C(FC_LAUNCH, T, 0, 1, 0, 0, 0), w_play(1), roll(bars * BAR); }
static void t_song(void)
{
    static const struct { const char *what; int swim; } ROW[] = {       /* swim: 0 begins again, 1 carries on and is calm, 2 carries on, 3 calm (another sound: its creature may be another) */
        { "Play", 0 }, { "Play from the top while playing", 0 }, { "Stop", 1 }, { "a clip launched", 1 }, { "a scene launched", 1 }, { "FOLLOW", 1 }, { "an item on the timeline begins", 1 },
        { "the timeline's loop comes round", 1 }, { "one of its 17 presets", 3 }, { "the project's undo of the track", 3 }, { "a preset from the library", 2 }, { "another instrument, and back", 0 }, { "another project", 0 },
        { "NUDGE by hand", 2 }, { "DICE by hand", 2 }, { "UNDO by hand", 2 }, { "KEEP by hand", 2 } };
    char bad[500] = "";
    int i, n = 0, wrong = 0;
    size_t len;
    char *txt;
    for (i = 0; i < (int)(sizeof ROW / sizeof ROW[0]); i++) {
        float w0, w1, f, own[BK_NP];
        int t0, t1, keeps = 1;
        const int line = i == 6 || i == 7;
        if (!line)
            swims(1.7);
        else {                                          /* clip 1 for two bars, then clip 2 for two; or clip 1 looped, its loop longer than the clip */
            swim(), C(FC_ARR_PUT, T, -1, 0, 2, 0, 0), C(FC_ARR_PUT, T, -1, 2, 2, 1, 0);
            if (i == 7)                                 /* (clip 2, which throws at its first note, on the third beat: what the loop's start does is seen before it) */
                C(FC_ARR_PUT, T, -1, 0, 2, 1, 0), w_lock(T, 1, 8, BK_ONHIT, BKA_NUDGE), C(FC_ARR_LOOP, -1, -1, 0, 2, 0, 0);
            w_arrmode(1), w_play(1), roll(1.97 * BAR);
        }
        memcpy(own, k()->synth, sizeof own);
        t0 = over(), w0 = walked(), f = fear();
        keeps = t0 && w0 > 0 && f > 0;
        switch (i) {
        case 0: w_play(0), roll(0.1), w_play(1); break;
        case 1: w_play(2); break;
        case 2: w_play(0); break;
        case 3: C(FC_LAUNCH, T, 1, 1, 0, 0, 0); break;
        case 4: w_scene(1); break;
        case 5: k()->clip[0].fol = CF_NEXT, k()->clip[0].after = 2, roll(0.3 * BAR); break;
        case 6: case 7: roll(0.03 * BAR); break;
        case 8: w_engine(T, EN_BRACKISH, 3); break;
        case 9: {
            w_engine(T, EN_BRACKISH, 3), w_engine(T, EN_BRACKISH, 14), roll(1 * BAR);
            keeps &= over();
            C(FC_UNDO, -1, -1, 0, 0, 0, 0);
            break;
        }
        case 10: {
            static const char PRE[] = "{\"feverdream-preset\":1,\"name\":\"POND\",\"device\":{\"type\":45,\"ver\":1,\"p\":{\"0\":0.7000,\"24\":8,\"25\":2,\"26\":0.85}}}";
            keeps &= full(FC_PRESET_LOAD, 0, T, -1, -1, 0, 0, 0, 0, PRE, (int)sizeof PRE - 1) != -1000;
            break;
        }
        case 11: w_engine(T, EN_FM, 0), roll(0.01), w_engine(T, EN_BRACKISH, 14); break;
        case 12: txt = st_to_text(&P, &len), keeps &= full(FC_PROJECT_LOAD, 0, -1, -1, -1, 0, 0, 0, 0, txt, (int)len) != -1000, free(txt); break;
        case 13: case 14: keeps &= C(FC_INST_ACT, T, -1, i - 12, 77, 0, 0) >= 0; break;
        case 15: w_set(T, DV_SOUND, BK_RUB, 0.31f), roll(0.01), keeps &= over() && C(FC_INST_ACT, T, -1, BKA_UNDO, 0, 0, 0) == 1 && !memcmp(own, k()->synth, sizeof own); break;
        case 16: keeps &= C(FC_INST_ACT, T, -1, BKA_KEEP, 0, 0, 0) == 1 && memcmp(own, k()->synth, sizeof own); break;
        }
        roll(i == 0 || i == 1 ? 0.004 : 0.02);
        if (i < 2) {                                    /* (its first step throws at once: that is the throw, and the only one) */
            keeps &= did() > 0 && side() == drawn(0) && nudges() == 0, t1 = 0;
        } else
            t1 = over();
        w1 = walked(), f = fear();
        if (ROW[i].swim == 0) keeps &= w0 > 40 && w1 <= 32;           /* (sixteen of them, each at its first step or its second) */
        if (ROW[i].swim == 1 || ROW[i].swim == 2) keeps &= w1 >= w0 - 16;      /* (a step half done is given up) */
        if (ROW[i].swim == 1 || ROW[i].swim == 3) keeps &= f == 0;
        if (ROW[i].swim == 2) keeps &= f > 0;
        if (i < 8 && i != 9) keeps &= !memcmp(own, k()->synth, sizeof own);
        n++;
        if (t1 || !keeps)
            wrong++, snprintf(bad + strlen(bad), sizeof bad - strlen(bad), "; %s: thrown %d then %d, walked %.1f then %.1f, frightened %.2f, side %d", ROW[i].what, t0, t1, (double)w0, (double)w1, (double)f, side());
    }
    snprintf(d, sizeof d, "%d things that happen, %d do something else%s", n, wrong, bad);
    ok("what a step threw is gone, and what swims begins again, is calm or swims on, as each thing says", !wrong, d);
}
/* a clip's loop in the session, a chord, a ripple, the three rows; the same throw again */
static void t_throws(void)
{
    int a[8], b[8], i, q, all = 1, other = 0, same = 1, stays = 1, w0, w1, n0, own, depth[6];
    float was[BK_NP];
    /* each pass throws anew, and the same again from Play */
    swim(), memcpy(was, k()->synth, sizeof was), C(FC_LAUNCH, T, 0, 1, 0, 0, 0);
    for (q = 0; q < 2; q++) {
        w_play(1);
        for (i = 0; i < 6; i++)
            roll((i ? 1 : 0.4) * BAR), (q ? b : a)[i] = side();
        w_play(0), roll(q ? 0.1 : 7);
    }
    for (i = 0; i < 6; i++)
        same &= a[i] == b[i], all &= a[i] == drawn(4 * i), other += i && a[i] != a[i - 1];
    snprintf(d, sizeof d, "bars 1 to 6 throw %d %d %d %d %d %d; played again %s; the mockup's numbers %s", a[0], a[1], a[2], a[3], a[4], a[5], same ? "the same" : "OTHERS", all ? "yes" : "NO");
    ok("in the session each pass of a clip throws anew, and Play again throws the same in the same order", same && all && other == 5, d);
    /* the loop comes round: it stays, and the next lies on top. Creatures carry on */
    swim(), w_lock(T, 0, 0, BK_ONHIT, BKA_NUDGE), C(FC_PARAM_UNLOCK, T, 0, BK_ONHIT, 8, (int)k()->id_src, 0), C(FC_LAUNCH, T, 0, 1, 0, 0, 0), w_play(1);
    for (i = 0; i < 4; i++)
        roll((i ? 1 : 0.4) * BAR), depth[i] = nudges(), stays &= over() && depth[i] == i + 1;
    w0 = (int)walked(), roll(1 * BAR), w1 = (int)walked(), stays &= w1 > w0;
    w_lock(T, 0, 0, BK_ONHIT, BKA_UNDO);
    for (i = 0; i < 6; i++)
        roll(1 * BAR), a[i] = nudges(), stays &= a[i] == (4 - i > 0 ? 4 - i : 0);
    stays &= !over();
    snprintf(d, sizeof d, "a NUDGE a bar: %d %d %d %d thrown; then an UNDO a bar: %d %d %d %d %d %d", depth[0], depth[1], depth[2], depth[3], a[0], a[1], a[2], a[3], a[4], a[5]);
    ok("a clip's loop comes round and what is thrown stays: the next lies on it, UNDO takes one off, no further than the player's own", stays, d);
    /* once for a chord; a ripple's notes never; the three rows by their own step alone; a step with locks and no note */
    swim(), w_set(T, DV_SOUND, BK_ONHIT, BKA_NUDGE), w_set(T, DV_SOUND, BK_RIPPLE, 5);
    for (i = 0; i < 16; i++)
        C(FC_STEP_CLEAR, T, 0, i, 0, 0, 0);
    put(0, 0, 60, 2), put(0, 0, 64, 2), put(0, 0, 67, 2), n0 = did(), C(FC_LAUNCH, T, 0, 1, 0, 0, 0), w_play(1), roll(0.9 * BAR), a[0] = did() - n0;
    w_play(0), roll(0.1);
    C(FC_STEP_CLEAR, T, 0, 0, 0, 0, 0), put(0, 0, 2, 2), put(0, 4, 10, 2), put(0, 8, 18, 2), n0 = did(), w_play(1), roll(0.9 * BAR), a[1] = did() - n0, w_play(0), roll(0.1);
    for (i = 0; i < 3; i++)
        w_lock(T, 0, 4 * i, BK_ONHIT, BKA_DICE);
    n0 = did(), w_play(1), roll(0.9 * BAR), a[2] = did() - n0, w_play(0), roll(0.1);
    for (i = 0; i < 3; i++)
        C(FC_STEP_CLEAR, T, 0, 4 * i, 0, 0, 0);
    w_lock(T, 0, 4, BK_ONHIT, BKA_DICE), n0 = did(), w_play(1), roll(0.9 * BAR), a[3] = did() - n0, a[4] = over() && side() == drawn(1), w_play(0), roll(0.1);
    own = 1, was[BK_ONHIT] = BKA_NUDGE, was[BK_RIPPLE] = 5;
    for (i = 0; i < BK_NP; i++)
        own &= k()->synth[i] == was[i];
    snprintf(d, sizeof d, "three notes at once with RIPPLE five deep: %d; SHAKE, FEED and DROP with ON HIT in the hand: %d, on their steps: %d; a step with only a lock: %d, %s; the player's 33 values %s", a[0], a[1], a[2], a[3], a[4] ? "its side" : "ANOTHER SIDE", own ? "as they were" : "CHANGED");
    ok("a chord throws once, a ripple never, the three rows and a step with no note by their own lock", a[0] == 1 && a[1] == 0 && a[2] == 3 && a[3] == 1 && a[4] && own, d);
    /* a value turned while something thrown is heard: that counts at once, also where the player had it there already (760) */
    swim(), C(FC_LAUNCH, T, 0, 1, 0, 0, 0), w_play(1), roll(0.4 * BAR), all = same = over(), n0 = 0;
    for (i = 0; i < BK_NP; i++) {
        const float mine = k()->synth[i], thrown = pic(BK_SLOT, 0)[BKV_VAL + i];
        if (i == BK_ONHIT || thrown == mine)
            continue;
        n0++, all &= bk_heard(T, i) == thrown, w_set(T, DV_SOUND, i, mine), roll(0.01), same &= pic(BK_SLOT, 0)[BKV_VAL + i] == mine && bk_heard(T, i) == mine;
    }
    w_set(T, DV_SOUND, BK_WATER, 0.123f), all &= bk_heard(T, BK_WATER) == 0.123f, roll(0.01), all &= over() && bk_heard(T, BK_WATER) == 0.123f, w_play(0), roll(0.1);
    snprintf(d, sizeof d, "%d values were other than the player's; each turned to the player's own place is heard there: %s; read before the next block, a turn is where it was put: %s", n0, same ? "yes" : "NO", all ? "yes" : "NO");
    ok("a value turned lies over what was thrown, also one turned to where the player had it", n0 > 9 && same && all, d);
}
/* on the timeline the place decides */
static void t_line(void)
{
    int a[10], b[4], c[6], i, all = 1, same = 1, na[10];
    swim(), C(FC_ARR_PUT, T, -1, 0, 10, 0, 0), w_arrmode(1), w_play(1);
    for (i = 0; i < 10; i++)
        roll((i ? 1 : 0.8) * BAR), a[i] = side(), na[i] = nudges(), all &= a[i] == drawn(4 * i) && na[i] == 1;
    w_play(0), roll(0.5), w_arrseek(6), w_play(1);
    for (i = 0; i < 4; i++)
        roll((i ? 1 : 0.8) * BAR), b[i] = side(), same &= b[i] == a[6 + i];
    w_play(0), roll(0.5), w_arrseek(3), w_arrloop(3, 2), w_play(1);
    for (i = 0; i < 6; i++)
        roll((i ? 1 : 0.8) * BAR), c[i] = side(), same &= c[i] == a[3 + i % 2];
    w_play(0);
    snprintf(d, sizeof d, "bars 1 to 10: %d %d %d %d %d %d %d %d %d %d; begun at bar 7: %d %d %d %d; bars 4 and 5 looped: %d %d %d %d %d %d", a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], b[0], b[1], b[2], b[3], c[0], c[1], c[2], c[3], c[4], c[5]);
    ok("on the timeline a bar throws the same wherever Play began, and on each pass of a loop", all && same, d);
}
/* where a step's ON HIT is kept: a copied clip, another BRACKISH, a track with none, a file */
static float lock_of(int t, int c, int step, int id) { const fd_clip *q = &P.t[t].clip[c]; int i; for (i = 0; i < q->nl; i++) if (q->l[i].step == step && q->l[i].param == id && q->l[i].inst == P.t[t].id_src) return q->l[i].v; return -1; }
static void t_kept(void)
{
    char *txt;
    size_t len;
    int i, r[3], good = 1, left, file, one;
    swim(), w_engine(2, EN_BRACKISH, 2), w_engine(5, EN_FM, 0);
    w_lock(T, 0, 12, BK_ONHIT, BKA_UNDO), w_lock(T, 0, 12, BK_SHAPE, 0.25f);
    w_lock(T, 0, 8, BK_ONHIT, BKA_DICE), one = lock_of(T, 0, 8, BK_ONHIT) == BKA_DICE, w_lock(T, 0, 8, BK_ONHIT, BKA_NUDGE);
    r[0] = C(FC_CLIP_COPY, T, 0, T, 2, 0, 0);
    { const fd_cmd k2 = { FC_CLIP_COPY, 0, 0, T, 0, -1, -1, 2, 1, 0, 0 }; fd_reply q; fd_cmd_apply(&k2, 0, 0, &q), r[1] = q.result; }
    { const fd_cmd k2 = { FC_CLIP_COPY, 0, 0, T, 0, -1, -1, 5, 1, 0, 0 }; fd_reply q; fd_cmd_apply(&k2, 0, 0, &q), r[2] = q.result; }
    left = P.t[5].clip[1].nl;
    txt = st_to_text(&P, &len), file = full(FC_PROJECT_LOAD, 0, -1, -1, -1, 0, 0, 0, 0, txt, (int)len) != -1000, free(txt);
    for (i = 0; i < 2; i++)
        good &= lock_of(i ? 2 : T, i ? 1 : 2, 0, BK_ONHIT) == BKA_DICE && lock_of(i ? 2 : T, i ? 1 : 2, 8, BK_ONHIT) == BKA_NUDGE && lock_of(i ? 2 : T, i ? 1 : 2, 12, BK_ONHIT) == BKA_UNDO && lock_of(i ? 2 : T, i ? 1 : 2, 12, BK_SHAPE) == 0.25f;
    snprintf(d, sizeof d, "after a save and a load, on its track and on another BRACKISH: %s; onto a track with an FM: %d kept, %d counted as left out", good ? "DICE, NUDGE, UNDO and the SHAPE beside" : "NOT THE SAME", left, r[2]);
    ok("a step's ON HIT is a lock like any other: one of the three, saved, copied, and left out where there is no BRACKISH", one && file && good && !left && r[2] == 16 && r[0] != -1000, d);
}
/* the same song, the same bits: a project opened and played, and opened and played again; and stopped until silent and played again, and once more. (A scene launched
 * with the clock standing starts otherwise than Play that takes its clips up again, with any instrument: so each is compared with its like. t_bits compares a BRACKISH
 * played again with a new one) */
static uint64_t bits(double seconds) { uint64_t h = 1469598103934665603ull; long i, n = (long)(seconds * FD_SR / 128); int q; for (i = 0; i < n; i++) { const uint32_t *o = (const uint32_t *)(const void *)w_render(128); for (q = 0; q < 256; q++) h = (h ^ o[q]) * 1099511628211ull; } return h; }
static void t_again(void)
{
    uint64_t h[4];
    size_t len;
    char *txt;
    int i;
    scene_brackish(), w_play(0), C(FC_LAUNCH_AT, -1, -1, 0, 0, 0, 0), roll(0.1), txt = st_to_text(&P, &len);
    for (i = 0; i < 4; i++) {
        if (i < 2)
            full(FC_PROJECT_LOAD, 0, -1, -1, -1, 0, 0, 0, 0, txt, (int)len), w_scene(0);
        Q.frac = 0;                                     /* (what of a tick the clock carries over from before Play: with it every instrument's notes fall up to a tick elsewhere) */
        w_play(1), h[i] = bits(8), w_play(0), roll(12);
    }
    free(txt);
    snprintf(d, sizeof d, "eight seconds of three BRACKISHes with everything a step can do: opened and played, twice: %s; stopped until silent and played again, twice: %s", h[0] == h[1] ? "the same" : "DIFFERS", h[3] == h[2] ? "the same" : "DIFFERS");
    ok("a song with it plays the same bits twice", h[0] == h[1] && h[2] == h[3], d);
}
/* ---- by hand (docs/M0-AUDIT.md 756): DICE, NUDGE, UNDO, KEEP and the 60 steps UNDO has */
static int hand_does(int act, int b) { return C(FC_INST_ACT, T, -1, act, b, 0, 0); }
static int undos(void) { return (int)pic(BK_SLOT, 0)[BKV_UNDO]; }
static void turn_to(int id, float v) { w_set(T, DV_SOUND, id, v); }
static const float *tank(int i) { return pic(BK_SLOT_ALL, 0) + i * BK_VTANK; }
static int held_n(void) { int i, n = 0; for (i = 0; i < BK_NT; i++) n += tank(i)[BKT_HELD] > 0; return n; }
static float peak_in(double seconds) { float p = 0; long i, n = (long)(seconds * FD_SR / 128); int q; for (i = 0; i < n; i++) { const float *o = w_render(128); for (q = 0; q < 256; q++) p = fmaxf(p, fabsf(o[q])); } return p; }
typedef struct { float v[BK_NP]; int16_t b[2]; int preset; char name[12], said[24]; } was_t;
static was_t now_is(void) { was_t w; memset(&w, 0, sizeof w); memcpy(w.v, k()->synth, sizeof w.v), memcpy(w.b, k()->sblob, sizeof w.b), w.preset = k()->preset, snprintf(w.name, sizeof w.name, "%s", k()->dname), snprintf(w.said, sizeof w.said, "%s", title()); return w; }
static int is_it(const was_t *a) { const was_t b = now_is(); return !memcmp(a->v, b.v, sizeof b.v) && a->b[0] == b.b[0] && a->b[1] == b.b[1] && a->preset == b.preset && !strcmp(a->name, b.name) && !strcmp(a->said, b.said); }
static const char POND[] = "{\"feverdream-preset\":1,\"name\":\"POND\",\"device\":{\"type\":45,\"ver\":1,\"p\":{\"0\":0.7000,\"24\":3}}}";
static void t_hand(void)
{
    float v[BK_NP], was[BK_NP];
    int i, side, moved, zero, n0, good, odd = 0, any = 0, last = -1, keep0;
    char a[24], b[24], c[24], e[24];
    /* each does what 1.4 says */
    w_new(), w_engine(T, EN_BRACKISH, 6), w_set(T, DV_SOUND, BK_ONHIT, BKA_NUDGE), roll(0.05);
    side = hand_does(BKA_DICE, 417), bk_throw(417, v), v[BK_ONHIT] = BKA_NUDGE, good = side == 417 && !memcmp(v, k()->synth, sizeof v) && k()->sblob[0] == 418 && !k()->sblob[1], snprintf(a, sizeof a, "%s", title());
    zero = hand_does(BKA_DICE, 0), good &= zero == 0 && k()->sblob[0] == 1 && undos() == 2, snprintf(e, sizeof e, "%s", title()), hand_does(BKA_UNDO, 0);
    moved = hand_does(BKA_NUDGE, 88), i = bk_nudge(v, 88), good &= moved == i && moved > 0 && !memcmp(v, k()->synth, sizeof v) && k()->sblob[0] == 418 && k()->sblob[1] == 1, snprintf(b, sizeof b, "%s", title());
    keep0 = hand_does(BKA_KEEP, 0), good &= keep0 == 0 && undos() == 2;
    good &= hand_does(BKA_UNDO, 0) == 1 && k()->sblob[1] == 0 && hand_does(BKA_UNDO, 0) == 1 && k()->sblob[0] == 0 && hand_does(BKA_UNDO, 0) == 0 && k()->synth[BK_ONHIT] == BKA_NUDGE;
    snprintf(c, sizeof c, "%s", title());
    for (i = 0; i < 40; i++)
        roll(0.031), side = hand_does(BKA_DICE, -1), odd += side < 0 || side >= BK_SIDES, any += side != last, last = side;
    snprintf(d, sizeof d, "side 417 is %s, side 0 %s, nudge 88 moved %d: %s, twice back %s; forty sides it picked itself: %d the same as the one before, %d no side", a, e, moved, b, c, 40 - any, odd);
    ok("DICE, NUDGE and UNDO by hand: the mockup's numbers, ON HIT left as it is, nothing to do is 0", good && !odd && any >= 39 && !strcmp(a, "DICE 417") && !strcmp(e, "DICE 0") && !strcmp(b, "DICE 417 +1") && !strcmp(c, bk_preset_name(6)), d);
    /* KEEP, and NUDGE of what a step threw */
    swim(), C(FC_LAUNCH, T, 0, 1, 0, 0, 0), w_play(1), roll(0.4 * BAR);
    bk_throw(side = over() ? (int)pic(BK_SLOT, 0)[BKV_SIDE] - 1 : 0, v), v[BK_ONHIT] = k()->synth[BK_ONHIT], memcpy(was, k()->synth, sizeof was);
    good = over() && side == drawn(0) && hand_does(BKA_KEEP, 0) == 1 && !memcmp(v, k()->synth, sizeof v) && !over() && k()->sblob[0] == side + 1 && hand_does(BKA_KEEP, 0) == 0, snprintf(a, sizeof a, "%s", title());
    good &= hand_does(BKA_UNDO, 0) == 1 && !memcmp(was, k()->synth, sizeof was);
    roll(0.9 * BAR), n0 = over();
    bk_throw((int)pic(BK_SLOT, 0)[BKV_SIDE] - 1, v), v[BK_ONHIT] = k()->synth[BK_ONHIT], good &= n0 && nudges() == 0 && hand_does(BKA_NUDGE, 5) == bk_nudge(v, 5) && !memcmp(v, k()->synth, sizeof v) && k()->sblob[1] == 1 && !over(), snprintf(b, sizeof b, "%s", title());
    snprintf(d, sizeof d, "kept %s; the next throw nudged: %s", a, b);
    ok("KEEP makes what a step threw the player's own, and NUDGE goes on from it", good, d);
    /* a nudge on the player's own, named, kept: its name stays */
    swim(), full(FC_PRESET_LOAD, 0, T, -1, -1, 0, 0, 0, 0, POND, (int)sizeof POND - 1), w_lock(T, 0, 0, BK_ONHIT, BKA_NUDGE), C(FC_PARAM_UNLOCK, T, 0, BK_ONHIT, 8, (int)k()->id_src, 0), C(FC_LAUNCH, T, 0, 1, 0, 0, 0), w_play(1), roll(1.4 * BAR);
    bk_title(T, 1, a, sizeof a), good = hand_does(BKA_KEEP, 0) == 1, snprintf(b, sizeof b, "%s", title()), hand_does(BKA_DICE, 3), snprintf(c, sizeof c, "%s", title()), w_play(0);
    snprintf(d, sizeof d, "heard %s, kept %s, the dice then %s", a, b, c);
    ok("a named sound nudged and kept keeps its name", good && !strcmp(a, "POND +2") && !strcmp(b, a) && !strcmp(c, "DICE 3"), d);
}
/* no note is let go; what rings with no step's locks is the new sound at once */
static int plain(int side) { float v[BK_NP]; for (;; side++) { bk_throw(side %= BK_SIDES, v); if (v[BK_RIPPLE] == 0) return side; } }       /* the next side that ripples nothing: one tank struck is one tank */
static float since(void) { const float *v = pic(BK_SLOT, 0); return v[BKV_TANKS + BK_VBRIEF * (int)v[BKV_FRONT] + 4]; }
static void t_rings(void)
{
    float v[BK_NP], was = -1, p1, p2, p3, p4, p5;
    int h0, h1, h2, h3, h4, did0, nn, i, good = 1, again;
    swim(), w_set(T, DV_SOUND, BK_RIPPLE, 0), w_set(T, DV_SOUND, BK_SHAPE, 0.1f);
    C(FC_PAD, T, -1, 60, 100, 0, 0), C(FC_PAD, T, -1, 64, 100, 0, 0), roll(0.1), h0 = held_n();
    for (i = 0; i < BK_NT; i++)
        was = tank(i)[BKT_HELD] > 0 ? tank(i)[BKT_SHAPE] : was;
    hand_does(BKA_DICE, 88), bk_throw(88, v), roll(0.01), h1 = held_n();
    for (i = 0; i < BK_NT; i++)
        if (tank(i)[BKT_HELD] > 0)
            good &= fabsf(tank(i)[BKT_SHAPE] - v[BK_SHAPE]) < 1e-6f && fabsf(tank(i)[BKT_WATER] - v[BK_WATER]) < 1e-6f;
    snprintf(d, sizeof d, "two tanks held before %d, after %d; their shape %.2f, then %s", h0, h1, (double)was, good ? "the side's" : "ANOTHER");
    ok("the dice let no note go, and what rings rings on as the new sound", h0 == 2 && h1 == 2 && good && fabsf(was - 0.1f) < 1e-6f, d);
    /* the dice are heard: once, the tank struck last, 260 ms, with nothing playing and no tank held. No note */
    w_new(), w_engine(T, EN_BRACKISH, 0), w_set(T, DV_SOUND, BK_ONHIT, BKA_DICE), roll(0.1);
    C(FC_PAD, T, -1, 67, 90, 0, 0), roll(0.1), C(FC_PAD, T, -1, 67, 0, 0, 0), roll(7), did0 = did(), nn = k()->clip[0].nn;
    p1 = peak_in(0.05), hand_does(BKA_DICE, plain(88)), p2 = peak_in(0.1), h2 = held_n(), good = tank((int)pic(BK_SLOT, 0)[BKV_FRONT])[BKT_NOTE] == 67, roll(0.14), h3 = held_n(), roll(0.04), h4 = held_n();
    hand_does(BKA_DICE, plain(200)), roll(0.05), hand_does(BKA_DICE, plain(300)), roll(0.01), again = since() < 0.02f && held_n() == 1;     /* (thrown again before it was let go: struck again) */
    roll(7), hand_does(BKA_NUDGE, 4), p3 = peak_in(0.1), hand_does(BKA_UNDO, 0), p4 = peak_in(0.1);
    good &= did() == did0 && k()->clip[0].nn == nn;
    w_set(T, DV_SOUND, BK_ONHIT, BKA_OFF), C(FC_PAD, T, -1, 67, 100, 0, 0), roll(0.3), i = held_n(), hand_does(BKA_DICE, plain(400)), roll(0.01), p5 = since(), C(FC_PAD, T, -1, 67, 0, 0, 0);
    good &= p5 > 0.25f && i == 1;
    snprintf(d, sizeof d, "silent %.4f, then %.3f; tanks held %d, %d after 240 ms, %d after 280 ms; twice at once: %s; NUDGE %.4f and UNDO %.4f; with a tank held it was struck %.2f s ago; thrown by it %d, notes written %d", (double)p1, (double)p2, h2, h3, h4, again ? "struck again" : "NOT", (double)p3, (double)p4, (double)p5, did() - did0, k()->clip[0].nn - nn);
    ok("with the song stopped the dice are heard: the tank struck last, once, for 260 ms, and it is no note", good && again && p1 < 1e-4f && p2 > 0.01f && h2 == 1 && h3 == 1 && h4 == 0 && p3 < 1e-4f && p4 < 1e-4f, d);
    roll(7), w_play(1), roll(0.01), hand_does(BKA_DICE, 92), roll(0.05), i = held_n(), w_play(0);
    snprintf(d, sizeof d, "%d tanks struck", i);
    ok("and not while it plays", i == 0, d);
}
/* sixty steps back, to the bit; and the project's undo takes each back in one */
static void t_back(void)
{
    static was_t w[80];
    static const char *const KIND[] = { "DICE", "NUDGE", "a preset of its own", "a preset from the library", "a turn", "KEEP" };
    int i, n = 0, seen = 0, right = 0, counts = 1, ends, kinds[6] = { 0 }, one = 1, redo = 1;
    char bad[200] = "";
    swim(), C(FC_LAUNCH, T, 0, 1, 0, 0, 0), roll(0.05);
    for (i = 0; n < 70; i++) {
        const int what = i % 6;
        was_t before = now_is(), after;
        int did_it = 1;
        if (what == 0) hand_does(BKA_DICE, (i * 331 + 88) % BK_SIDES);
        else if (what == 1) hand_does(BKA_NUDGE, i * 7919);
        else if (what == 2) w_engine(T, EN_BRACKISH, i % 17);
        else if (what == 3) full(FC_PRESET_LOAD, 0, T, -1, -1, 0, 0, 0, 0, POND, (int)sizeof POND - 1);
        else if (what == 4) turn_to(BK_SHAPE, 0.011f * (float)i);
        else w_play(1), roll(0.1), before = now_is(), did_it = hand_does(BKA_KEEP, 0), w_play(0);
        if (!did_it) { snprintf(bad, sizeof bad, "; %s did nothing", KIND[what]); break; }
        roll(0.01), w[n++] = before, kinds[what]++;
        after = now_is();
        if (what != 4) { /* the project's undo, and its redo: each in one */
            C(FC_UNDO, -1, -1, 0, 0, 0, 0), one &= is_it(&before);
            if (!one && !bad[0]) { const was_t q = now_is(); snprintf(bad, sizeof bad, "; the project's undo of %s: %s, not %s", KIND[what], q.said, before.said); }
            C(FC_UNDO, -1, -1, 1, 0, 0, 0), redo &= is_it(&after);
        }
    }
    snprintf(d, sizeof d, "%d DICE, %d NUDGEs, %d and %d presets, %d turns, %d KEEPs: undone %s, redone %s%s", kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5], one ? "to the bit" : "NOT", redo ? "to the bit" : "NOT", bad);
    ok("the project's undo takes each back in one, its name too", one && redo && !bad[0], d);
    bad[0] = 0;
    /* its own: a sound met again in a row is passed over, so the steps are gone back through by what they are */
    for (i = n - 1; i >= 0 && undos() > 0; ) {
        const int left = undos();
        hand_does(BKA_UNDO, 0), counts &= undos() == left - 1, seen++;
        while (i >= 0 && !is_it(&w[i])) i--;
        right += i >= 0;
    }
    ends = hand_does(BKA_UNDO, 0);
    snprintf(d, sizeof d, "after %d changes %d steps back, %d of them one of the sounds before to the bit, in order; the count %s; one more: %d", n, seen, right, counts ? "goes down one at a time" : "IS WRONG", ends);
    ok("UNDO goes sixty steps back, to the bit", n >= 70 && seen == BK_NPAST && right == seen && counts && ends == 0, d);
}
static void t_turns(void)
{
    int a, b, c, e, f, g, h, i, copy, gone, other, moves;
    float was;
    uint32_t me;
    w_new(), w_engine(T, EN_BRACKISH, 0), w_toggle(T, 0, 0, 60), roll(1), me = k()->id_src;
    for (i = 1; i <= 20; i++) turn_to(BK_SHAPE, 0.3f + 0.01f * (float)i), roll(0.1);
    a = undos();                                        /* one */
    roll(0.7), turn_to(BK_SHAPE, 0.9f), b = undos();    /* two */
    for (i = 1; i <= 10; i++) turn_to(BK_SHAPE, 0.5f + 0.01f * (float)i), turn_to(BK_WATER, 0.5f + 0.01f * (float)i), roll(0.05);
    c = undos();                                        /* three: the water's; the shape's turn goes on */
    roll(1), turn_to(BK_WATER, k()->synth[BK_WATER]), turn_to(BK_ONHIT, BKA_DICE), turn_to(BK_ONHIT, BKA_OFF), e = undos();      /* neither is one */
    w_lock(T, 0, 0, BK_SHAPE, 0.2f), f = undos();       /* on a step: none */
    C(FC_LAUNCH, T, 0, 1, 0, 0, 0), C(FC_RECORD, -1, -1, 1, 0, 0, 0), w_play(1), roll(0.7), turn_to(BK_SHAPE, 0.33f), roll(0.7), turn_to(BK_SHAPE, 0.35f), C(FC_LOCK_REC_END, -1, -1, 0, 0, 0, 0), w_play(0);
    C(FC_ARR_PUT, T, -1, 0, 8, 0, 0), w_arrmode(1), P.rlanes = 1, w_play(1), roll(0.7), turn_to(BK_SHAPE, 0.37f), roll(0.7), C(FC_LOCK_REC_END, -1, -1, 0, 0, 0, 0), w_play(0), C(FC_RECORD, -1, -1, 0, 0, 0, 0), P.rlanes = 0, roll(0.1), g = undos();
    C(FC_MAP, T, -1, BK_SHAPE, 2, (int)me, 0.5f), C(FC_MACRO, T, -1, 0, 0, 0, 0.4f), roll(1), was = k()->synth[BK_SHAPE], C(FC_MACRO, T, -1, 0, 0, 0, 0.8f), roll(0.1), h = undos(), moves = k()->synth[BK_SHAPE] != was;
    w_new(), w_engine(T, EN_BRACKISH, 0), roll(0.1), hand_does(BKA_DICE, 1), hand_does(BKA_DICE, 2);
    C(FC_TRACK_COPY, 2, -1, T, 0, 0, 0), roll(0.1), copy = (int)(x_fx_view(2, BK_SLOT, 0) + 1)[BKV_UNDO] * 10 + undos();
    w_engine(T, EN_FM, 0), roll(0.1), C(FC_UNDO, -1, -1, 0, 0, 0, 0), roll(0.1), gone = k()->engine == EN_BRACKISH ? undos() : -1;
    { char *txt; size_t len; hand_does(BKA_DICE, 3), txt = st_to_text(&P, &len), other = undos() * 10, full(FC_PROJECT_LOAD, 0, -1, -1, -1, 0, 0, 0, 0, txt, (int)len), roll(0.1), other += undos(), free(txt); }
    snprintf(d, sizeof d, "twenty moves of one turn: %d; again after 700 ms: %d; two values turned together: %d; to where it is, and ON HIT: %d; on a step: %d; written into steps and into lanes: %d; by a macro: %d%s. A copy of the track has %d and leaves %d; after another instrument %d, another project %d", a, b, c, e, f, g, h, moves ? "" : " (IT MOVED NOTHING)", copy / 10, copy % 10, gone, other % 10);
    ok("a turn by hand is one step, and nothing else is", a == 1 && b == 2 && c == 3 && e == 3 && f == 3 && g == 3 && h == 3 && moves && copy == 2 && gone == 0 && other == 10, d);
}
static void wav_head(FILE *f, long frames) { const uint32_t bytes = (uint32_t)(frames * 4), h[11] = { 0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 0x00020001, FD_SR, FD_SR * 4, 0x00100004, 0x61746164, bytes }; fwrite(h, 4, 11, f); }
static float wav_block(FILE *f)                         /* 128 frames more of what is played, 16 bits; their peak */
{
    const float *o = w_render(128);
    int16_t w[256];
    float peak = 0;
    int q;
    for (q = 0; q < 256; q++)
        peak = fmaxf(peak, fabsf(o[q])), w[q] = (int16_t)lroundf(fmaxf(-1, fminf(1, o[q])) * 32767);
    fwrite(w, 2, 256, f);
    return peak;
}
static int export(const char *path)
{
    const long all = 20 * FD_SR / 128;
    FILE *f = fopen(path, "wb");
    long i;
    if (!f)
        return perror(path), 1;
    scene_brackish(), w_play(0), C(FC_ARR_PUT, 1, -1, 0, 4, 0, 0), C(FC_ARR_PUT, 2, -1, 1, 5, 0, 0), C(FC_ARR_PUT, 5, -1, 2, 5, 0, 0), w_arrmode(1), w_play(2);
    for (wav_head(f, all * 128), i = 0; i < all; i++)
        wav_block(f);
    fclose(f);
    return 0;
}
/* ---- each preset, to be listened to: over the mockup's clip RIFF (tests/brackish/values.js), at its 104 beats a minute */
static int riff(const char *dir)
{
    static const int8_t RIFF[9][4] = { { 0, 69, 1, 110 }, { 2, 72, 1, 84 }, { 3, 76, 1, 96 }, { 6, 74, 2, 104 }, { 8, 69, 1, 84 }, { 10, 67, 1, 100 }, { 11, 69, 1, 76 }, { 13, 64, 2, 108 }, { 15, 62, 1, 72 } };
    const double play = 4 * 4 * 60 / 104.0;
    const long stop = (long)(play * FD_SR / 128 + 0.5) * 128, all = stop + 3 * FD_SR / 128 * 128;
    int i, q;
    for (i = 0; i < m_preset_n(EN_BRACKISH); i++) {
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
        wav_head(f, all), w_play(1);
        for (at = 0; at < all; at += 128) {
            if (at == stop)
                w_play(0);
            peak = fmaxf(peak, wav_block(f));
        }
        fclose(f), printf("%-32s peak %.1f dB\n", strrchr(p, '/') + 1, 20 * log10(peak + 1e-9));
    }
    return 0;
}
int main(int argc, char **argv)
{
    if (argc > 2 && !strcmp(argv[1], "--export"))
        return w_init(), export(argv[2]);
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
    t_song(), t_throws(), t_line(), t_kept(), t_again();
    t_hand(), t_rings(), t_back(), t_turns();
    t_size(), t_tune(), t_bits(), t_stop();
    t_random(1, "ten minutes of any notes, values, locks and presets: no broken number, nothing over 1, no click"), t_random(1015568748, "ten minutes of others");
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
