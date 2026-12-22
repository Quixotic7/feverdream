/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of BRACKISH (docs/M0-AUDIT.md 750 on): eight tanks of water. Through the engine as the page plays it: the
 * device, every value's words against the approved mockup's (tests/brackish-words.mjs), its name, its pads, its notes,
 * its two pictures, INST_ACT, ON HIT belonging to its own steps, the project file. No sound card.
 *
 *   fd-brackishtest --cases DIR    every DIR/<name>.txt (tests/brackish/ref.mjs cases DIR) played on the class itself, into DIR/<name>.f32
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
/* ---- the approved cases, played on the class itself (docs/BRACKISH-SPEC.md 2.1): blocks of 128, left and right in turn, before the track's trim */
static int case_play(const char *dir, const char *name, int block)
{
    char p[700], line[600], *w;
    FILE *f, *g;
    static float v[FD_NINSTV], l[1024], r[1024];
    void *z = calloc(1, E_BRACKISH.state_size);
    long frames = 0, at = 0, next = -1;
    double bpm = 120;
    int playing = 0, i, n = 0;
    float press = 0;
    snprintf(p, sizeof p, "%s/%s.txt", dir, name);
    if (!(f = fopen(p, "r")))
        return 0;
    snprintf(p, sizeof p, "%s/%s.f32", dir, name);
    if (!(g = fopen(p, "wb"))) {
        fclose(f);
        return 0;
    }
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
    bk_bind(z, 0);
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
                fwrite(o, sizeof(float), 2, g);
            }
        }
        at += n;
    }
    bk_unbind(z), free(z), fclose(f), fclose(g);
    return 1;
}
static int cases(const char *dir)
{
    char p[700], line[100];
    FILE *f;
    int n = 0;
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
        if (!case_play(dir, line, 128))
            return printf("FAIL %s: not played\n", line), 1;
    }
    fclose(f);
    printf("%d cases played; its state is %u bytes\n", n, (unsigned)E_BRACKISH.state_size);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 2 && !strcmp(argv[1], "--cases"))
        return cases(argv[2]);
    w_init(), w_new(), w_master(0.8f);
    w_engine(T, EN_BRACKISH, 0);
    t_device();
    if (argc > 1)
        g_dir = argv[1], t_words(), t_dice();
    t_file(), t_name(), t_layout(), t_views(), t_act(), t_onhit();
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
