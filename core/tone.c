/* SPDX-License-Identifier: MPL-2.0 */
/* FM TONE (docs/M0-AUDIT.md 102). FIZZ's voice and its voice pool are in third_party/fmtone as FIZZ has them; here
 * they are given this engine's notes, values and locks, and their sound is put into this engine's floats.
 *
 * The values. FM TONE's patch is 115 whole numbers, each with its own range. Here each is one of this engine's values
 * with the same number: a few-worded one is a choice, a counted one a whole number (with FIZZ's word where it has one:
 * INF, NOTE, a ratio), and one FIZZ counts in hundredths is a continuous value kept 0..1 across its range. The tables
 * are made once from the engine's own (tn_setup), so they cannot drift from it.
 *
 * The voices. A track has a pool of eight, as FIZZ's unit has in all. The pool does what it does in FIZZ: the same
 * note struck again, stealing with a fade, MONO and legato, unison, portamento. A step's locks are the note's own
 * values: a knob turned while it sounds passes them by. Sound is made 32 frames at a time, FIZZ's control block. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "device.h"
#include "tone.h"
#include "third_party/fmtone/voice/pool.h"

_Static_assert(TN_NP == QD_QUAD_NP && TN_BLOB == QD_QUAD_BLOB, "tone.h counts what quad_voice.h has");
_Static_assert(TN_NP <= FD_NINSTV, "an instrument's values");

#define TN_GAIN (0.6f / 32768.0f)       /* a voice at FIZZ's full scale is near 24000: about -7 dB here */

static int16_t TN_MIN[TN_NP], TN_MAX[TN_NP], TN_DEF[TN_NP];
static uint8_t TN_CONT[TN_NP];          /* kept 0..1 across its range */
fd_param TN_PAR[TN_NP];                /* devices.c describes the device with these */
static char TN_LABEL[TN_NP][12], TN_NAME[TN_NP][28];
static char *TN_WORDS;                  /* every word a value shows, one after another */
static const char **TN_LIST;            /* .. and where each value's begin: by (value - its least) */
static const char *const *TN_AT[TN_NP];
static int g_setup;

int tn_raw(int id, float v)
{
    int x;
    if (id < 0 || id >= TN_NP)
        return 0;
    x = TN_CONT[id] ? (int)lroundf((float)TN_MIN[id] + v * (float)(TN_MAX[id] - TN_MIN[id])) : (int)lroundf(v);
    return x < TN_MIN[id] ? TN_MIN[id] : x > TN_MAX[id] ? TN_MAX[id] : x;
}
static float tn_kept(int id, int raw)
{
    return TN_CONT[id] ? (float)(raw - TN_MIN[id]) / (float)(TN_MAX[id] - TN_MIN[id]) : (float)raw;
}

static int plain(const char *t, int v)
{
    char c[16];
    snprintf(c, sizeof c, "%d", v);
    return !strcmp(t, c) || (t[0] == '+' && v > 0 && !strcmp(t + 1, c));
}

/* what a value is called: on a knob, as FIZZ's page has it (an LFO's knobs do not each say which LFO: their page does);
 * aloud, in full, since a spoken value has no page around it */
static void name_of(int i, char *label, char *name)
{
    static const char *const SAY[] = { "Algorithm", "Ratio C", "Ratio A", "Ratio B", "Harmonics", "Detune", "Feedback", "Mix", "Offset C", "Offset A", "Offset B1", "Offset B2",
        "A Attack", "A Decay", "A End", "A Level", "B Attack", "B Decay", "B End", "B Level", "A Delay", "A Trigger", "A Reset", "Phase Reset", "B Delay", "B Trigger", "B Reset",
        "Velocity", "A Key Track", "B1 Key Track", "Filter Attack", "Filter Decay", "Filter Sustain", "Filter Release", "Filter Frequency", "Resonance", "Filter Type", "Filter Depth",
        "Filter Delay", "Filter Key Track", "Base", "Width", "Amp Attack", "Amp Decay", "Amp Sustain", "Amp Release", "Level" };
    static const char *const LAB[] = { "ALGO", "RATIO C", "RATIO A", "RATIO B", "HARM", "DETUNE", "FEEDBACK", "MIX", "OFS C", "OFS A", "OFS B1", "OFS B2",
        "A ATK", "A DEC", "A END", "A LEV", "B ATK", "B DEC", "B END", "B LEV", "A DLY", "A TRIG", "A RESET", "PH RESET", "B DLY", "B TRIG", "B RESET",
        "VELOCITY", "A KEY", "B1 KEY", "F ATK", "F DEC", "F SUS", "F REL", "FREQ", "RESO", "F TYPE", "F DEPTH", "F DELAY", "F KTRK", "BASE", "WIDTH",
        "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "LEVEL" };
    static const char *const LFO_SAY[8] = { "Speed", "Multiplier", "Fade", "Destination", "Wave", "Phase", "Trigger", "Depth" };
    static const char *const LFO_LAB[8] = { "SPEED", "MULT", "FADE", "DEST", "WAVE", "PHASE", "TRIG", "DEPTH" };
    static const char *const EXT_SAY[] = { "Ratio B2", "B2 Key Track", "Drive", "Amp Mode", "Hold", "Portamento", "Glide Time", "Glide Slope", "Drive Route", "Filter Shape", "Filter Gain",
        "Base Width Route", "Bits", "Rate Reduction", "Crush Route" };
    static const char *const EXT_LAB[] = { "RATIO B2", "B2 KEY", "DRIVE", "AMP MODE", "HOLD", "PORTA", "GLIDE", "SLOPE", "DRV ROUTE", "F SHAPE", "F GAIN", "BW ROUTE", "BITS", "SRR", "CR ROUTE" };
    static const char *const MOD_SAY[3] = { "Source", "Destination", "Depth" }, *const MOD_LAB[3] = { "SRC", "DEST", "DEPTH" };
    static const char *const V_SAY[5] = { "Voice Mode", "Unison", "Unison Detune", "Unison Spread", "Priority" }, *const V_LAB[5] = { "VOICE", "UNISON", "UNI DET", "SPREAD", "PRIORITY" };
    if (i < QD_QP_LFO0)
        snprintf(label, 12, "%s", LAB[i]), snprintf(name, 28, "%s", SAY[i]);
    else if (i < QD_QP_RB2)
        snprintf(label, 12, "%s", LFO_LAB[(i - QD_QP_LFO0) % 8]), snprintf(name, 28, "L F O %d %s", (i - QD_QP_LFO0) / 8 + 1, LFO_SAY[(i - QD_QP_LFO0) % 8]);
    else if (i < QD_QP_MOD0)
        snprintf(label, 12, "%s", EXT_LAB[i - QD_QP_RB2]), snprintf(name, 28, "%s", EXT_SAY[i - QD_QP_RB2]);
    else if (i < QD_QP_VMODE)
        snprintf(label, 12, "%s %d", MOD_LAB[(i - QD_QP_MOD0) % 3], (i - QD_QP_MOD0) / 3 + 1), snprintf(name, 28, "Mod %d %s", (i - QD_QP_MOD0) / 3 + 1, MOD_SAY[(i - QD_QP_MOD0) % 3]);
    else
        snprintf(label, 12, "%s", V_LAB[i - QD_QP_VMODE]), snprintf(name, 28, "%s", V_SAY[i - QD_QP_VMODE]);
}

static uint8_t pic_of(int i)
{
    switch (i) {
    case QD_QP_FREQ: return PIC_CUTOFF;
    case QD_QP_RESO: return PIC_RES;
    case QD_QP_FDEPTH: return PIC_ENVAMT;
    case QD_QP_FKTRK: case QD_QP_AKEY: case QD_QP_B1KEY: case QD_QP_B2KEY: return PIC_KEYTRK;
    case QD_QP_FATK: return PIC_FA;
    case QD_QP_FDEC: return PIC_FD;
    case QD_QP_FSUS: return PIC_FS;
    case QD_QP_FREL: return PIC_FR;
    case QD_QP_EATK: case QD_QP_AATK: case QD_QP_BATK: return PIC_AA;
    case QD_QP_EDEC: case QD_QP_ADEC: case QD_QP_BDEC: return PIC_AD;
    case QD_QP_ESUS: return PIC_AS;
    case QD_QP_EREL: return PIC_AR;
    case QD_QP_DTUN: case QD_QP_UDET: return PIC_DETUNE;
    case QD_QP_MIX: return PIC_OSCMIX;
    case QD_QP_VEL: return PIC_VEL;
    case QD_QP_LEVEL: return PIC_LEVEL;
    case QD_QP_DRIVE: return PIC_DRIVE;
    case QD_QP_BITS: return PIC_BITS;
    case QD_QP_SRR: return PIC_REDUX;
    case QD_QP_PTIM: return PIC_GLIDE;
    case QD_QP_FTYPE: return PIC_FTYPE;
    case QD_QP_USPR: return PIC_PAN;
    default: break;
    }
    if (i >= QD_QP_LFO0 && i < QD_QP_RB2)
        return (i - QD_QP_LFO0) % 8 == QD_QL_SPEED ? PIC_LRATE : (i - QD_QP_LFO0) % 8 == QD_QL_WAVE ? PIC_LWAVE : PIC_BAR;
    return PIC_BAR;
}

void tn_setup(void)
{
    int i, v, nw = 0, nb = 0, pass;
    char b[12];
    if (g_setup)
        return;
    for (pass = 0; pass < 2; pass++) {                  /* counted, then written */
        int w = 0, at = 0;
        for (i = 0; i < TN_NP; i++) {
            int16_t mn = 0, mx = 0, df = 0;
            int odd = 0, n;
            qd_quad_value_range(i, &mn, &mx, &df);
            n = mx - mn + 1;
            for (v = mn; v <= mx && n <= 128; v++)
                odd += !plain(qd_quad_value_text(i, v, b), v);
            if (!pass) {
                TN_MIN[i] = mn, TN_MAX[i] = mx, TN_DEF[i] = df;
                TN_CONT[i] = n > 255;                   /* FIZZ's hundredths */
            }
            if (TN_CONT[i] || !odd)
                continue;
            for (v = mn; v <= mx; v++) {                /* its words; a counted value keeps only the ones that are not its number */
                const char *t = qd_quad_value_text(i, v, b);
                const int keep = odd == n || n <= 8 || !plain(t, v);
                if (pass) {
                    TN_LIST[at + v - mn] = keep ? TN_WORDS + w : 0;
                    if (keep)
                        strcpy(TN_WORDS + w, t);
                }
                w += keep ? (int)strlen(t) + 1 : 0;
            }
            if (pass)
                TN_AT[i] = TN_LIST + at;
            at += n;
        }
        if (!pass) {
            nw = w, nb = at;
            TN_WORDS = malloc((size_t)nw + 1), TN_LIST = calloc((size_t)nb + 1, sizeof *TN_LIST);
            if (!TN_WORDS || !TN_LIST)
                return;
        }
    }
    for (i = 0; i < TN_NP; i++) {
        fd_param *p = &TN_PAR[i];
        const int n = TN_MAX[i] - TN_MIN[i] + 1;
        name_of(i, TN_LABEL[i], TN_NAME[i]);
        p->id = (uint8_t)i, p->name = TN_NAME[i], p->label = TN_LABEL[i];
        p->picto = pic_of(i), p->flags = qd_quad_lockable(i) ? PF_LOCK : 0;
        if (TN_CONT[i]) {
            p->kind = K_CONT, p->min = (float)TN_MIN[i] / 100, p->max = (float)TN_MAX[i] / 100, p->def = tn_kept(i, TN_DEF[i]);
            p->curve = TN_MIN[i] < 0 ? CV_BI : CV_LIN, p->unit = U_HUND;
        } else {
            p->kind = TN_AT[i] && n <= 8 && TN_MIN[i] == 0 ? K_CHOICE : K_INT;
            p->min = TN_MIN[i], p->max = TN_MAX[i], p->def = TN_DEF[i], p->curve = CV_LIN, p->unit = U_NONE;
            p->choices = TN_AT[i];                      /* a whole number's: its words by (value - least), 0 where it is its number */
        }
    }
    g_setup = 1;
}

/* Its sounds: INIT and FIZZ's sixteen factory sounds, then the sounds of a FIZZ library (docs/M0-AUDIT.md 107) */
#include "tone_fizz.h"
#define TN_NPRE (QD_QUAD_NPRESET + FZ_N)
static int pre_at(int i) { return (i % TN_NPRE + TN_NPRE) % TN_NPRE; }
int tn_preset_n(void) { return TN_NPRE; }
const char *tn_preset_name(int i) { i = pre_at(i); return i < QD_QUAD_NPRESET ? qd_quad_preset_name(i) : FZ_SND[i - QD_QUAD_NPRESET].name; }
const char *tn_preset_tag(int i) { i = pre_at(i); return i < QD_QUAD_NPRESET ? "" : FZ_SND[i - QD_QUAD_NPRESET].tag; }
static void kept_of(const int16_t *p, float *v)
{
    int i;
    tn_setup();
    for (i = 0; i < TN_NP; i++)
        v[i] = tn_kept(i, p[i] < TN_MIN[i] ? TN_MIN[i] : p[i] > TN_MAX[i] ? TN_MAX[i] : p[i]);
}
static void patch_of(const float *v, int16_t *p)
{
    int i;
    for (i = 0; i < TN_NP; i++)
        p[i] = (int16_t)tn_raw(i, v[i]);
}
void tn_preset(int i, float *v)
{
    int16_t p[TN_NP];
    i = pre_at(i);
    if (i < QD_QUAD_NPRESET)
        qd_quad_preset_patch(i, p);
    else if (!qd_quad_unpack(FZ_SND[i - QD_QUAD_NPRESET].blob, QD_QUAD_BLOB, p))
        qd_quad_preset_patch(0, p);                     /* (never: the table is made from sounds that unpack) */
    kept_of(p, v);
}
int tn_from_blob(const uint8_t *b, int n, float *v)
{
    int16_t p[TN_NP];
    if ((n != QD_QUAD_BLOB && n != QD_QUAD_BLOB5) || !qd_quad_unpack(b, n, p) || qd_msnd_is(p))     /* (a MIDI track's sound is no sound of FM TONE's) */
        return 0;
    kept_of(p, v);
    return 1;
}
void tn_to_blob(const float *v, uint8_t *b)
{
    int16_t p[TN_NP];
    tn_setup();
    patch_of(v, p);
    qd_quad_pack(p, b);
}
void tn_algo(int a, uint8_t mod4[4], int *fb, int *outx, int *outy) { qd_quad_algo(a < 1 ? 1 : a > 8 ? 8 : a, mod4, fb, outx, outy); }

/* ------------------------------------------------------------------ the instrument */
typedef struct {
    uint8_t ready;
    uint8_t at;                         /* frames of the block already given out */
    qd_pool_t pool;
    qd_quad_owner_t owner;
    qd_dist_t dist[QD_POOL_MAX];
    uint32_t serial[QD_POOL_MAX];
    int16_t patch[TN_NP];               /* the track's sound as the engine counts it, at the last block */
    float l[QD_QUAD_CTL], r[QD_QUAD_CTL];
} tn_state;

static void ready(tn_state *s, const fd_inctx *x)
{
    if (s->ready)
        return;
    tn_setup();
    qd_pool_init(&s->pool, QD_POOL_MAX);
    qd_quad_owner_init(&s->owner);
    patch_of(x->v, s->patch);
    s->owner.quad_patch = s->patch;
    s->at = QD_QUAD_CTL;
    s->ready = 1;
}

static void tn_on(void *state, const fd_inctx *x, const fd_noteon *n)
{
    tn_state *s = state;
    int16_t p[TN_NP];
    qd_vattr_t at;
    int i, slot, held;
    ready(s, x);
    patch_of(x->v, p);
    memset(&at, 0, sizeof at);
    for (i = 0; i < TN_NP && n->lockw; i++)             /* the step's locks: this note's own values */
        if ((n->lockw[i >> 5] >> (i & 31)) & 1u)
            p[i] = (int16_t)tn_raw(i, n->lockv[i]), at.own[i >> 5] |= 1u << (i & 31);
    held = qd_pool_gated(&s->pool, 0);
    if (n->slide && held) {                             /* a slide: the note sounding moves, with no new attack */
        int best = -1;
        for (i = 0; i < s->pool.nvoice; i++)
            if (s->pool.v[i].q.active && s->pool.v[i].q.gate && !s->pool.v[i].pend && (best < 0 || s->pool.v[i].age > s->pool.v[best].age))
                best = i;
        if (best >= 0 && qd_pool_legato(&s->pool, best, n->pitch & 127, n->vel)) {
            qd_pool_glide_tie(&s->pool, &s->owner, n->pitch & 127);
            return;
        }
    }
    slot = qd_pool_note_on_at(&s->pool, 0, &s->owner, n->pitch & 127, n->vel < 1 ? 1 : n->vel > 127 ? 127 : n->vel, p, &at);
    if (slot >= 0)
        qd_pool_glide_note(&s->pool, slot, &s->owner, 0, 0, held);
}
static void tn_off(void *state, const fd_inctx *x, int pitch) { tn_state *s = state; (void)x; if (s->ready) qd_pool_note_off(&s->pool, 0, pitch & 127); }
static void tn_all_off(void *state) { tn_state *s = state; if (s->ready) qd_pool_release_all(&s->pool, 0); }

/* a step with locks and no note: the sounding notes take the values as their own */
static void tn_lockw(void *state, const uint32_t *bits, const float *lockv)
{
    tn_state *s = state;
    int i, k;
    if (!s->ready)
        return;
    for (i = 0; i < TN_NP; i++)
        if ((bits[i >> 5] >> (i & 31)) & 1u)
            for (k = 0; k < s->pool.nvoice; k++)
                if (qd_pool_used(&s->pool, k))
                    qd_pool_write(&s->pool, k, i, tn_raw(i, lockv[i]), 1);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void block(tn_state *s, const fd_inctx *x)
{
    int16_t now[TN_NP];
    int32_t vb[QD_QUAD_CTL];
    int i, k;
    patch_of(x->v, now);
    for (i = 0; i < TN_NP; i++)                         /* a value changed by hand: the sounding notes take it, where it is not their own */
        if (now[i] != s->patch[i]) {
            for (k = 0; k < s->pool.nvoice; k++)
                if (qd_pool_used(&s->pool, k) && !qd_pool_owns(&s->pool, k, i))
                    qd_pool_write(&s->pool, k, i, now[i], 0);
            s->patch[i] = now[i];
        }
    s->owner.bpm = (int16_t)clampi((int)lroundf(x->bpm), 20, 300);
    qd_pool_block_begin(&s->pool);
    qd_quad_owner_block(&s->owner);
    for (k = 0; k < s->pool.nvoice; k++)
        if (s->pool.v[k].q.active)
            qd_quad_voice_prepare(&s->pool.v[k].q);
    memset(s->l, 0, sizeof s->l), memset(s->r, 0, sizeof s->r);
    for (k = 0; k < s->pool.nvoice; k++) {
        qd_pool_voice_t *pv = &s->pool.v[k];
        const qd_quad_owner_t *o = pv->q.owner;
        int pan, dr;
        float gl, gr;
        if (!pv->q.active)
            continue;
        memset(vb, 0, sizeof vb);
        if (!qd_pool_render(&s->pool, k, vb))
            continue;
        if (s->serial[k] != pv->serial)                 /* a fresh note in this place: its drive from rest */
            s->serial[k] = pv->serial, memset(&s->dist[k], 0, sizeof s->dist[k]);
        dr = clampi(pv->q.patch[QD_QP_DRIVE] + (o ? o->quad_fx_off[0] : 0), 0, 127);
        if (!pv->q.patch[QD_QP_DRPRE])
            qd_quad_dist(&s->dist[k], dr, vb, QD_QUAD_CTL);
        pan = clampi((pv->u.panon ? pv->u.pan : 0) + (o ? o->quad_pan_off : 0), -64, 63);       /* a unison voice's place, and the LFOs' PAN */
        gl = (float)(4096 - (pan > 0 ? 64 * pan : 0)) * (TN_GAIN / 4096), gr = (float)(4096 + (pan < 0 ? 64 * pan : 0)) * (TN_GAIN / 4096);
        for (i = 0; i < QD_QUAD_CTL; i++)
            s->l[i] += (float)vb[i] * gl, s->r[i] += (float)vb[i] * gr;
    }
    qd_quad_owner_publish(&s->owner);
}

static int tn_render(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    tn_state *s = state;
    int i = 0;
    ready(s, x);
    if (!qd_pool_in_use(&s->pool) && s->at >= QD_QUAD_CTL) {      /* nothing sounds: the values are still followed, so the next note starts from them */
        patch_of(x->v, s->patch);
        return 0;
    }
    while (i < n) {
        if (s->at >= QD_QUAD_CTL)
            block(s, x), s->at = 0;
        for (; i < n && s->at < QD_QUAD_CTL; i++, s->at++)
            l[i] += s->l[s->at], r[i] += s->r[s->at];
    }
    return qd_pool_in_use(&s->pool);
}

const fd_inclass E_TONE = { DT_TONE, sizeof(tn_state), tn_on, tn_off, tn_all_off, tn_render, 0, 0, tn_lockw };
