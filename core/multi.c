#define _GNU_SOURCE
/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* MULTI, the multisample player (docs/M0-AUDIT.md 101).
 *
 * An instrument is a list of regions: each a recording, the keys and strengths it answers to, and how it is played
 * (its root key, tuning, level, loop, envelope, filter). It is read from an SFZ file or a DecentSampler preset. The
 * subset of SFZ read here is the one such libraries are made of: the header levels and what they hand down, key and
 * velocity ranges, round robin, random choice, key switches, release triggers, groups that silence each other, loops,
 * the level envelope and a filter. What is not read is passed over, and the instrument plays without it.
 *
 * Memory and the disk. The first MU_HEAD frames of every recording are kept, as 16-bit numbers; a recording no longer
 * than that is kept whole, and so is one that loops, up to its loop's end. A voice that plays past what is kept reads
 * on from a ring that mu_service fills from the file, on a thread that may take its time. The thread that makes the
 * sound opens nothing, reads nothing and takes no memory: it claims a ring with one atomic step and is given frames.
 * A voice the disk has not kept up with is silent for those frames and counted (mu_starved).
 *
 * Where there is no disk (the page), a host hands every recording over whole (mu_begin .. mu_commit), up to
 * MU_PAGE_BYTES.
 *
 * This is Feverdream's own player. It reads the libraries the Schwung Multisampler module reads, and takes that
 * module's way of laying libraries out in folders; none of its code is here. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "core.h"
#include "glide.h"
#include "device.h"
#include "multi.h"

#ifndef FD_NO_FS
#include <dirent.h>
#include <sys/stat.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_OGG
#define DRFLAC_API static
#define DRFLAC_PRIVATE static
#include "third_party/dr_flac.h"
#pragma GCC diagnostic pop
#endif

/* ------------------------------------------------------------------ an instrument */
enum { F_NONE, F_S8, F_U8, F_S16, F_S24, F_S32, F_F32, F_FLAC };
typedef struct {
    char file[420];             /* where it is on the disk; where there is none, its name as the text has it */
    uint32_t frames, rate, nhead, data_off;
    uint8_t ch, fmt, big, blk, filech;  /* channels kept (1 or 2); its numbers' kind; most significant byte first; bytes a frame, channels in the file */
    uint8_t hasloop, ok;
    uint32_t ls, le;            /* the loop the file itself names */
    uint32_t need;              /* frames that must be kept: past a loop's end */
    int16_t *head;
} mu_smp;

enum { LOOP_UNSET, LOOP_NONE, LOOP_ONCE, LOOP_CONT, LOOP_SUS };
typedef struct {
    int16_t smp;
    uint8_t lokey, hikey, lovel, hivel, root, loop, trig, seqlen, seqpos, fil, swlast, dead;
    uint16_t group, offby;
    int16_t zone;               /* ZONES: the track's zone it is (fd_zone=), whose numbers it is read with at each note; -1 none */
    float tune, transp, keytrack, gain, pan, veltrack, lorand, hirand;
    uint32_t off, end, ls, le;  /* end: one past the last frame played; 0: the recording's own */
    float att, hold, dec, sus, rel;
    float cut, res;
    char sample[200];           /* while it is read: the recording's name */
} mu_reg;

typedef struct mu_inst {
    int nreg, nsmp;
    mu_reg *reg;
    mu_smp *smp;
    uint8_t swdef, swlo, swhi;
    uint8_t plays[128];
    mu_info info;
    struct mu_inst *next;       /* among those waiting to be freed */
} mu_inst;

static mu_inst *MI[FD_NT];              /* each track's, as the thread that makes the sound sees it */
static uint32_t MIGEN[FD_NT];           /* counted up each time it becomes another */
static mu_inst *BLD[FD_NT];             /* one being put together */
static mu_info INFO[FD_NT];
static uint32_t g_tick, g_starved;
static uint8_t g_keys[FD_NT][16];
static int g_nvoice[FD_NT];
static int g_zlast[FD_NT];              /* ZONES: one more than the zone that last began to sound */
static unsigned g_zcount[FD_NT];        /* ZONES: how many times a zone has begun to sound, so the same one again is seen */
static uint64_t g_zmask[FD_NT];         /* .. and the zones sounding now, a bit each */

#define MU_RING 32768           /* frames a ring holds; a power of two */
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static void inst_free(mu_inst *in)
{
    int i;
    if (!in)
        return;
    for (i = 0; i < in->nsmp; i++)
        free(in->smp[i].head);
    free(in->smp), free(in->reg), free(in);
}

/* ------------------------------------------------------------------ the text: SFZ
 * The text is first made one piece: comments out, each #include put in where it stands, each $NAME a #define gave
 * replaced. Then it is read as headers and opcodes. A value runs to the next opcode, the next header or the line's
 * end, so a recording's name may have spaces in it. */
typedef struct { char *b; size_t n, cap; int bad; } sbuf;
static void sb_put(sbuf *s, const char *p, size_t n)
{
    if (s->n + n + 1 > s->cap) {
        char *nb = realloc(s->b, s->cap = (s->n + n + 1) * 2 + 256);
        if (!nb) { s->bad = 1; return; }
        s->b = nb;
    }
    memcpy(s->b + s->n, p, n), s->n += n, s->b[s->n] = 0;
}
typedef struct { char name[40], val[120]; } mu_def;
typedef struct { mu_def d[64]; int n; char *(*inc)(const char *rel, void *ctx); void *ctx; int depth; } mu_pre;

static void pre_line(sbuf *o, mu_pre *pp, const char *p, size_t n)
{
    size_t i = 0;
    while (i < n) {
        if (p[i] == '$') {
            int k, best = -1;
            size_t bl = 0;
            for (k = 0; k < pp->n; k++) {
                const size_t l = strlen(pp->d[k].name);
                if (l > bl && i + l <= n && !strncmp(p + i, pp->d[k].name, l))
                    best = k, bl = l;
            }
            if (best >= 0) {
                sb_put(o, pp->d[best].val, strlen(pp->d[best].val)), i += bl;
                continue;
            }
        }
        sb_put(o, p + i, 1), i++;
    }
    sb_put(o, "\n", 1);
}
static void pre(sbuf *o, mu_pre *pp, const char *text)
{
    const char *p = text;
    while (*p) {
        const char *e = strchr(p, '\n'), *c, *q;
        size_t n = e ? (size_t)(e - p) : strlen(p);
        for (c = p; c + 1 < p + n; c++)                 /* a comment: to the line's end */
            if (c[0] == '/' && c[1] == '/') { n = (size_t)(c - p); break; }
        while (n && (p[n - 1] == '\r' || p[n - 1] == ' ' || p[n - 1] == '\t'))
            n--;
        for (q = p; q < p + n && (*q == ' ' || *q == '\t'); q++)
            ;
        if (p + n - q > 9 && !strncmp(q, "#include", 8)) {
            const char *a = memchr(q, '"', (size_t)(p + n - q)), *b = a ? memchr(a + 1, '"', (size_t)(p + n - a - 1)) : 0;
            if (a && b && b - a - 1 < 300 && pp->inc && pp->depth < 8) {
                char rel[304], *t;
                size_t k;
                memcpy(rel, a + 1, (size_t)(b - a - 1)), rel[b - a - 1] = 0;
                for (k = 0; rel[k]; k++)
                    if (rel[k] == '\\') rel[k] = '/';
                if ((t = pp->inc(rel, pp->ctx))) {
                    pp->depth++, pre(o, pp, t), pp->depth--;
                    free(t);
                }
            }
        } else if (p + n - q > 8 && !strncmp(q, "#define", 7)) {
            char nm[40], val[120];
            if (pp->n < 64 && sscanf(q + 7, " %39s %119s", nm, val) == 2 && nm[0] == '$' && (size_t)(q + 7 - p) < n) {
                int k;
                for (k = 0; k < pp->n && strcmp(pp->d[k].name, nm); k++)
                    ;
                snprintf(pp->d[k].name, sizeof pp->d[k].name, "%s", nm), snprintf(pp->d[k].val, sizeof pp->d[k].val, "%s", val);
                if (k == pp->n)
                    pp->n++;
            }
        } else if (n)
            pre_line(o, pp, p, n);
        if (!e)
            break;
        p = e + 1;
    }
}

/* a key: a number, or a name (c4 is 60) */
static int key_of(const char *s, int def)
{
    static const int8_t base[7] = { 9, 11, 0, 2, 4, 5, 7 };
    int k, c = tolower((unsigned char)s[0]);
    if (isdigit((unsigned char)s[0]) || (s[0] == '-' && isdigit((unsigned char)s[1])))
        return atoi(s);
    if (c < 'a' || c > 'g')
        return def;
    k = base[c - 'a'], s++;
    if (*s == '#') k++, s++;
    else if (*s == 'b' || *s == 'B') k--, s++;
    if (!isdigit((unsigned char)*s) && *s != '-')
        return def;
    return k + (atoi(s) + 1) * 12;
}
static uint8_t key7(int k) { return (uint8_t)(k < 0 ? 0 : k > 127 ? 127 : k); }
static float db_gain(float db) { return powf(10.0f, clampf(db, -144, 24) / 20.0f); }

static void reg_init(mu_reg *r)
{
    memset(r, 0, sizeof *r);
    r->smp = -1, r->hikey = 127, r->lovel = 0, r->hivel = 127, r->root = 60, r->seqlen = 1, r->seqpos = 1, r->swlast = 255;
    r->keytrack = 100, r->gain = 1, r->veltrack = 1, r->hirand = 1, r->sus = 1, r->rel = 0.001f, r->att = 0, r->zone = -1;
}

typedef struct { mu_reg lvl[4], cur; int have, depth; char defpath[160]; int note_off, oct_off; uint8_t swdef, swlo, swhi; mu_inst *in; int over; } mu_parse;

static void reg_commit(mu_parse *z)
{
    mu_inst *in = z->in;
    mu_reg *r;
    if (!z->have)
        return;
    z->have = 0;
    if (!z->cur.sample[0] || z->cur.dead || z->cur.sample[0] == '*')    /* no recording: a generator, or nothing; it makes no sound here */
        return;
    if (in->nreg >= MU_NREG) { z->over++; return; }
    r = &in->reg[in->nreg++];
    *r = z->cur;
    {
        const int sh = z->note_off + 12 * z->oct_off;
        if (sh) r->lokey = key7(r->lokey + sh), r->hikey = key7(r->hikey + sh), r->root = key7(r->root + sh);
    }
}
static void opcode(mu_parse *z, mu_reg *r, int control, const char *k, const char *v)
{
    const float f = (float)atof(v);
    if (control) {
        if (!strcmp(k, "default_path")) {
            size_t i;
            snprintf(z->defpath, sizeof z->defpath, "%s", v);
            for (i = 0; z->defpath[i]; i++)
                if (z->defpath[i] == '\\') z->defpath[i] = '/';
        } else if (!strcmp(k, "note_offset")) z->note_off = atoi(v);
        else if (!strcmp(k, "octave_offset")) z->oct_off = atoi(v);
        return;
    }
    if (!strcmp(k, "sample") || !strcmp(k, "fd_sample")) {
        size_t i;
        snprintf(r->sample, sizeof r->sample, "%s%s", z->defpath, v);
        for (i = 0; r->sample[i]; i++)
            if (r->sample[i] == '\\') r->sample[i] = '/';
    } else if (!strcmp(k, "key")) r->lokey = r->hikey = r->root = key7(key_of(v, 60));
    else if (!strcmp(k, "lokey")) r->lokey = key7(key_of(v, 0));
    else if (!strcmp(k, "hikey")) { const int h = key_of(v, 127); if (h < 0) r->dead = 1; else r->hikey = key7(h); }
    else if (!strcmp(k, "pitch_keycenter")) r->root = key7(key_of(v, 60));
    else if (!strcmp(k, "lovel")) r->lovel = key7(atoi(v));
    else if (!strcmp(k, "hivel")) r->hivel = key7(atoi(v));
    else if (!strcmp(k, "tune") || !strcmp(k, "pitch")) r->tune = f;          /* cents */
    else if (!strcmp(k, "transpose")) r->transp = f;
    else if (!strcmp(k, "pitch_keytrack")) r->keytrack = f;
    else if (!strcmp(k, "volume")) r->gain = db_gain(f);
    else if (!strcmp(k, "pan")) r->pan = clampf(f / 100.0f, -1, 1);
    else if (!strcmp(k, "amp_veltrack")) r->veltrack = clampf(f / 100.0f, 0, 1);
    else if (!strcmp(k, "lorand")) r->lorand = f;
    else if (!strcmp(k, "hirand")) r->hirand = f;
    else if (!strcmp(k, "offset")) r->off = (uint32_t)(f < 0 ? 0 : f);
    else if (!strcmp(k, "end")) { if (f < 0) r->dead = 1; else r->end = (uint32_t)f + 1; }
    else if (!strcmp(k, "loop_start") || !strcmp(k, "loopstart")) r->ls = (uint32_t)(f < 0 ? 0 : f);
    else if (!strcmp(k, "loop_end") || !strcmp(k, "loopend")) r->le = (uint32_t)(f < 0 ? 0 : f) + 1;
    else if (!strcmp(k, "loop_mode") || !strcmp(k, "loopmode"))
        r->loop = !strcmp(v, "one_shot") ? LOOP_ONCE : !strcmp(v, "loop_continuous") ? LOOP_CONT : !strcmp(v, "loop_sustain") ? LOOP_SUS : LOOP_NONE;
    else if (!strcmp(k, "trigger")) r->trig = !strcmp(v, "release") || !strcmp(v, "release_key");
    else if (!strcmp(k, "seq_length")) r->seqlen = (uint8_t)(atoi(v) < 1 ? 1 : atoi(v) > 255 ? 255 : atoi(v));
    else if (!strcmp(k, "seq_position")) r->seqpos = (uint8_t)(atoi(v) < 1 ? 1 : atoi(v) > 255 ? 255 : atoi(v));
    else if (!strcmp(k, "group")) r->group = (uint16_t)atoi(v);
    else if (!strcmp(k, "off_by")) r->offby = (uint16_t)atoi(v);
    else if (!strcmp(k, "ampeg_attack")) r->att = clampf(f, 0, 100);
    else if (!strcmp(k, "ampeg_hold")) r->hold = clampf(f, 0, 100);
    else if (!strcmp(k, "ampeg_decay")) r->dec = clampf(f, 0, 100);
    else if (!strcmp(k, "ampeg_sustain")) r->sus = clampf(f / 100.0f, 0, 1);
    else if (!strcmp(k, "ampeg_release")) r->rel = clampf(f, 0.001f, 100);
    else if (!strcmp(k, "cutoff")) r->cut = clampf(f, 20, 20000);
    else if (!strcmp(k, "resonance")) r->res = clampf(f, 0, 40);
    else if (!strcmp(k, "fil_type")) r->fil = !strncmp(v, "hpf", 3) ? 1 : !strncmp(v, "bpf", 3) ? 2 : 0;
    else if (!strcmp(k, "fd_zone")) r->zone = (int16_t)(atoi(v) < 0 || atoi(v) >= FD_NZONE ? -1 : atoi(v));
    else if (!strcmp(k, "sw_last")) r->swlast = key7(key_of(v, 0));
    else if (!strcmp(k, "sw_default")) z->swdef = key7(key_of(v, 0));
    else if (!strcmp(k, "sw_lokey")) z->swlo = key7(key_of(v, 0));
    else if (!strcmp(k, "sw_hikey")) z->swhi = key7(key_of(v, 0));
}
static int is_op(const char *p)                         /* at p: a word and then '=' */
{
    const char *q = p;
    if (!isalpha((unsigned char)*q) && *q != '_')
        return 0;
    while (isalnum((unsigned char)*q) || *q == '_')
        q++;
    return *q == '=';
}
static void parse_sfz(mu_parse *z, const char *t)
{
    const char *p = t;
    int level = 0, control = 0;                         /* 0 global, 1 master, 2 group, 3 a region; before any header, opcodes are the global's */
    mu_reg *into = &z->lvl[0];
    while (*p) {
        if (isspace((unsigned char)*p)) { p++; continue; }
        if (*p == '<') {
            const char *e = strchr(p, '>');
            char h[16];
            if (!e)
                break;
            snprintf(h, sizeof h, "%.*s", (int)(e - p - 1 > 15 ? 15 : e - p - 1), p + 1);
            p = e + 1;
            reg_commit(z);
            control = 0;
            if (!strcmp(h, "region")) z->cur = z->lvl[2], z->have = 1, into = &z->cur, level = 3;
            else if (!strcmp(h, "group")) z->lvl[2] = z->lvl[1], into = &z->lvl[2], level = 2;
            else if (!strcmp(h, "master")) z->lvl[1] = z->lvl[0], z->lvl[2] = z->lvl[1], into = &z->lvl[1], level = 1;
            else if (!strcmp(h, "global")) { reg_init(&z->lvl[0]); z->lvl[1] = z->lvl[2] = z->lvl[0], into = &z->lvl[0], level = 0; }
            else if (!strcmp(h, "control")) control = 1, into = &z->lvl[3];
            else into = &z->lvl[3], control = 2;        /* <curve>, <effect>, <midi>, <sample>: passed over */
            continue;
        }
        if (is_op(p)) {
            char k[40], v[240];
            const char *eq = strchr(p, '='), *s = eq + 1, *e = s;
            size_t n;
            snprintf(k, sizeof k, "%.*s", (int)(eq - p > 39 ? 39 : eq - p), p);
            const int own = !strcmp(k, "fd_sample");
            while (*e && *e != '\n' && (*e != '<' || own)) {      /* to the next opcode, the next header, the line's end; ZONES' own */
                if ((*e == ' ' || *e == '\t') && is_op(e + 1) && !own)    /* (fd_sample=) to the line's end, so a */
                    break;                              /* name may hold " vel=" (review C7) */
                e++;
            }
            n = (size_t)(e - s);
            while (n && isspace((unsigned char)s[n - 1]))
                n--;
            snprintf(v, sizeof v, "%.*s", (int)(n > 239 ? 239 : n), s);
            if (control != 2)
                opcode(z, into, control, k, v);
            if (level < 2 && !control)                  /* what a level is given, the levels under it have too */
                z->lvl[2] = level == 0 ? (z->lvl[1] = z->lvl[0]) : z->lvl[1];
            p = e;
            continue;
        }
        while (*p && !isspace((unsigned char)*p) && *p != '<')
            p++;
    }
    reg_commit(z);
}

/* ------------------------------------------------------------------ the text: a DecentSampler preset
 * XML. What is read: <groups>, each <group> and each <sample>, and of their attributes the ones that say which
 * recording, which keys and strengths, tuning, level, loop, round robin, release trigger and the level envelope. A
 * sample's own word wins over its group's, and that over the <groups>'. The preset's effects, its knobs and its
 * picture are passed over. */
typedef struct { char k[24], v[200]; } mu_attr;
static int xml_attrs(const char *p, const char *e, mu_attr *a, int max)
{
    int n = 0;
    while (p < e && n < max) {
        const char *ks, *ke;
        char q;
        while (p < e && !isalpha((unsigned char)*p))
            p++;
        ks = p;
        while (p < e && (isalnum((unsigned char)*p) || *p == '_' || *p == '-' || *p == ':'))
            p++;
        ke = p;
        while (p < e && isspace((unsigned char)*p))
            p++;
        if (p >= e || *p != '=')
            continue;
        p++;
        while (p < e && isspace((unsigned char)*p))
            p++;
        if (p >= e || (*p != '"' && *p != '\''))
            continue;
        q = *p++;
        snprintf(a[n].k, sizeof a[n].k, "%.*s", (int)(ke - ks > 23 ? 23 : ke - ks), ks);
        {
            const char *vs = p;
            while (p < e && *p != q)
                p++;
            snprintf(a[n].v, sizeof a[n].v, "%.*s", (int)(p - vs > 199 ? 199 : p - vs), vs);
        }
        if (p < e)
            p++;
        n++;
    }
    return n;
}
static void ds_apply(mu_reg *r, const mu_attr *a, int n, int is_sample)
{
    int i;
    for (i = 0; i < n; i++) {
        const char *k = a[i].k, *v = a[i].v;
        const float f = (float)atof(v);
        if (!strcmp(k, "path") && is_sample) {
            size_t j;
            snprintf(r->sample, sizeof r->sample, "%s", v);
            for (j = 0; r->sample[j]; j++)
                if (r->sample[j] == '\\') r->sample[j] = '/';
        } else if (!strcmp(k, "rootNote")) r->root = key7(key_of(v, 60));
        else if (!strcmp(k, "loNote")) r->lokey = key7(key_of(v, 0));
        else if (!strcmp(k, "hiNote")) r->hikey = key7(key_of(v, 127));
        else if (!strcmp(k, "loVel")) r->lovel = key7(atoi(v));
        else if (!strcmp(k, "hiVel")) r->hivel = key7(atoi(v));
        else if (!strcmp(k, "start")) r->off = (uint32_t)(f < 0 ? 0 : f);
        else if (!strcmp(k, "end")) r->end = f > 0 ? (uint32_t)f + 1 : 0;
        else if (!strcmp(k, "tuning")) r->tune = f * 100.0f;         /* semitones */
        else if (!strcmp(k, "volume")) r->gain = strstr(v, "dB") || strstr(v, "db") ? db_gain(f) : clampf(f, 0, 16);
        else if (!strcmp(k, "pan")) r->pan = clampf(f / 100.0f, -1, 1);
        else if (!strcmp(k, "ampVelTrack")) r->veltrack = clampf(f, 0, 1);
        else if (!strcmp(k, "attack")) r->att = clampf(f, 0, 100);
        else if (!strcmp(k, "decay")) r->dec = clampf(f, 0, 100);
        else if (!strcmp(k, "sustain")) r->sus = clampf(f, 0, 1);
        else if (!strcmp(k, "release")) r->rel = clampf(f, 0.001f, 100);
        else if (!strcmp(k, "loopEnabled")) r->loop = !strcmp(v, "true") || !strcmp(v, "1") ? LOOP_CONT : LOOP_NONE;
        else if (!strcmp(k, "loopStart")) r->ls = (uint32_t)(f < 0 ? 0 : f);
        else if (!strcmp(k, "loopEnd")) r->le = (uint32_t)(f < 0 ? 0 : f) + 1;
        else if (!strcmp(k, "trigger")) r->trig = !strcmp(v, "release");
        else if (!strcmp(k, "seqLength")) r->seqlen = (uint8_t)(atoi(v) < 1 ? 1 : atoi(v) > 255 ? 255 : atoi(v));
        else if (!strcmp(k, "seqPosition")) r->seqpos = (uint8_t)(atoi(v) < 1 ? 1 : atoi(v) > 255 ? 255 : atoi(v));
        else if (!strcmp(k, "silencedByTags") || !strcmp(k, "silencingMode") || !strcmp(k, "tags"))
            ;                                           /* choke by tag: not read */
    }
}
static void parse_ds(mu_parse *z, const char *t)
{
    mu_attr a[40];
    mu_reg top, grp;
    const char *p = t;
    int ngrp = 0;
    reg_init(&top);
    top.loop = LOOP_NONE;                               /* a preset's recording loops only where it says so */
    top.rel = 0.3f;                                     /* DecentSampler's own starting envelope */
    grp = top;
    while ((p = strchr(p, '<'))) {
        const char *e = strchr(p, '>');
        int n;
        if (!e)
            break;
        if (!strncmp(p, "<!--", 4)) {
            const char *c = strstr(p, "-->");
            if (!c)
                break;
            p = c + 3;
            continue;
        }
        if (!strncmp(p, "<groups", 7) && !isalnum((unsigned char)p[7])) {
            n = xml_attrs(p + 7, e, a, 40);
            ds_apply(&top, a, n, 0), grp = top;
        } else if (!strncmp(p, "<group", 6) && !isalnum((unsigned char)p[6])) {
            n = xml_attrs(p + 6, e, a, 40);
            grp = top, ds_apply(&grp, a, n, 0);
            grp.group = (uint16_t)++ngrp;
        } else if (!strncmp(p, "<sample", 7) && !isalnum((unsigned char)p[7])) {
            int i, seqmode = 0;
            n = xml_attrs(p + 7, e, a, 40);
            z->cur = grp, z->cur.group = 0;
            ds_apply(&z->cur, a, n, 1);
            for (i = 0; i < n; i++)
                seqmode |= !strcmp(a[i].k, "seqMode") && strcmp(a[i].v, "round_robin") && strcmp(a[i].v, "always") ? 2 : 0;
            if (seqmode)                                /* random and true_random: one of them a note, by chance */
                z->cur.lorand = (float)(z->cur.seqpos - 1) / (float)z->cur.seqlen, z->cur.hirand = (float)z->cur.seqpos / (float)z->cur.seqlen, z->cur.seqlen = 1, z->cur.seqpos = 1;
            z->have = 1;
            reg_commit(z);
        }
        p = e + 1;
    }
}

/* ------------------------------------------------------------------ an instrument put together */
static mu_inst *inst_new(const char *name)
{
    mu_inst *in = calloc(1, sizeof *in);
    if (!in)
        return 0;
    in->reg = calloc(MU_NREG, sizeof(mu_reg)), in->smp = calloc(MU_NSMP, sizeof(mu_smp));
    if (!in->reg || !in->smp) {
        inst_free(in);
        return 0;
    }
    snprintf(in->info.name, sizeof in->info.name, "%s", name ? name : "");
    return in;
}
/* the text read into regions, and the recordings they name listed once each. 0, and why */
static mu_inst *inst_read(const char *name, const char *text, int kind, char *(*inc)(const char *, void *), void *ctx, char *why, int cap)
{
    mu_inst *in = inst_new(name);
    mu_parse *z = calloc(1, sizeof *z);
    int i, j;
    if (!in || !z) {
        snprintf(why, (size_t)cap, "There is no memory for it");
        inst_free(in), free(z);
        return 0;
    }
    z->in = in, z->swdef = 255, z->swlo = 255;
    for (i = 0; i < 4; i++)
        reg_init(&z->lvl[i]);
    if (kind == 1)
        parse_ds(z, text);
    else {
        sbuf o = { 0, 0, 0, 0 };
        mu_pre *pp = calloc(1, sizeof *pp);
        if (pp) {
            pp->inc = inc, pp->ctx = ctx;
            pre(&o, pp, text);
            if (o.b && !o.bad)
                parse_sfz(z, o.b);
        }
        free(o.b), free(pp);
    }
    in->swdef = z->swdef, in->swlo = z->swlo, in->swhi = z->swhi;
    for (i = 0; i < in->nreg; i++) {                    /* each recording once */
        mu_reg *r = &in->reg[i];
        for (j = 0; j < in->nsmp && strcmp(in->smp[j].file, r->sample); j++)
            ;
        if (j == in->nsmp) {
            if (in->nsmp >= MU_NSMP) { r->dead = 1; z->over++; continue; }
            snprintf(in->smp[in->nsmp++].file, sizeof in->smp[0].file, "%s", r->sample);
        }
        r->smp = (int16_t)j;
        if (r->lokey > r->hikey || r->lovel > r->hivel)
            r->dead = 1;
    }
    free(z);
    if (!in->nreg) {
        snprintf(why, (size_t)cap, kind == 1 ? "That preset names no recordings" : "That file has no regions with a recording");
        inst_free(in);
        return 0;
    }
    in->info.nreg = in->nreg, in->info.nsmp = in->nsmp;
    return in;
}
/* once the recordings are known: each region made to fit its recording, and what the keys play */
static void inst_settle(mu_inst *in)
{
    int i, k;
    in->info.lokey = 127, in->info.hikey = 0, in->info.streamed = in->info.missing = 0, in->info.bytes = 0;
    for (i = 0; i < in->nsmp; i++) {
        const mu_smp *s = &in->smp[i];
        in->info.missing += !s->ok;
        in->info.streamed += s->ok && s->nhead < s->frames;
        in->info.bytes += (long)s->nhead * s->ch * 2;
    }
    for (i = 0; i < in->nreg; i++) {
        mu_reg *r = &in->reg[i];
        const mu_smp *s = &in->smp[r->smp];
        if (r->dead || !s->ok || s->frames < 2) { r->dead = 1; continue; }
        if (!r->end || r->end > s->frames) r->end = s->frames;
        if (r->off >= r->end) r->off = 0;
        if (r->loop == LOOP_UNSET)                        /* SFZ: a recording that names a loop is looped, unless the region says otherwise */
            r->loop = s->hasloop ? LOOP_CONT : LOOP_NONE;
        if (r->loop == LOOP_CONT || r->loop == LOOP_SUS) {
            if (!r->le && s->hasloop) r->ls = r->ls ? r->ls : s->ls, r->le = s->le;
            if (!r->le) r->le = r->end;
            if (r->le > r->end) r->le = r->end;
            if (r->ls + 8 >= r->le || r->le > s->nhead)  /* no room to loop in, or its loop is not all in memory: played once through */
                r->loop = LOOP_NONE;
        }
        if (r->trig == 0)
            for (k = r->lokey; k <= r->hikey; k++)
                in->plays[k] = 1;
        if (r->lokey < in->info.lokey) in->info.lokey = r->lokey;
        if (r->hikey > in->info.hikey) in->info.hikey = r->hikey;
    }
    in->info.state = MU_READY;
}
/* the instrument becomes the track's; the one before is handed back to be freed by whoever may */
static mu_inst *inst_swap(int t, mu_inst *in)
{
    mu_inst *old;
    app_lock();
    old = MI[t], MI[t] = in, MIGEN[t]++;
    {
        const unsigned serial = INFO[t].serial + (in != 0);
        if (in) INFO[t] = in->info;
        else memset(&INFO[t], 0, sizeof INFO[t]);
        INFO[t].serial = serial;
    }
    app_unlock();
    return old;
}

const mu_info *mu_about(int t) { return &INFO[t & (FD_NT - 1)]; }
int mu_key_plays(int t, int key) { const mu_inst *in = MI[t & (FD_NT - 1)]; return in && key >= 0 && key < 128 && in->plays[key]; }
int mu_sounding(int t, uint8_t keys[16]) { t &= FD_NT - 1; if (keys) memcpy(keys, g_keys[t], 16); return g_nvoice[t]; }
int mu_starved(void) { return (int)g_starved; }
int mu_zone_last(int t) { return g_zlast[t & (FD_NT - 1)] - 1; }
unsigned mu_zone_count(int t) { return g_zcount[t & (FD_NT - 1)]; }
uint64_t mu_zone_sounding(int t) { return g_zmask[t & (FD_NT - 1)]; }
void mu_tick(void) { g_tick++; }
int mu_is_file(const char *name)
{
    const char *dot = strrchr(name, '.');
    return dot && (!strcasecmp(dot, ".sfz") || !strcasecmp(dot, ".dspreset")) && !strstr(name, ".converted.");
}

/* ------------------------------------------------------------------ rings fed from the disk
 * A ring belongs to one voice at a time. The voice's side (the thread that makes the sound): claim it, say which
 * recording and from which frame, count `want` up; read frames below `w`; move `r` up as it goes; let go. The
 * service's side: where `want` is not what it last served, begin afresh from that frame and then say so in `have`;
 * keep the ring full. A voice reads only while `have` is its own number, so frames of another claim are never heard. */
#ifndef FD_NO_FS
#define MU_NSTR 32
typedef struct {
    uint32_t claim, want, have, w, r, eof, stamp;
    mu_inst *in;
    int smp;
    uint32_t from;
    uint32_t mine, filepos;     /* the service's own */
    FILE *f;
    drflac *fl;
    int16_t ring[MU_RING * 2];
} mu_stream;
static mu_stream ST[MU_NSTR];
#define LD(x) __atomic_load_n(&(x), __ATOMIC_ACQUIRE)
#define SET(x, v) __atomic_store_n(&(x), (v), __ATOMIC_RELEASE)

static int str_claim(mu_inst *in, int smp, uint32_t from, uint32_t *seq)
{
    int i;
    for (i = 0; i < MU_NSTR; i++) {
        uint32_t no = 0;
        if (__atomic_compare_exchange_n(&ST[i].claim, &no, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
            ST[i].in = in, ST[i].smp = smp, ST[i].from = from, ST[i].stamp = g_tick;
            SET(ST[i].r, 0);
            *seq = LD(ST[i].want) + 1;
            SET(ST[i].want, *seq);
            return i + 1;
        }
    }
    return 0;
}
static void str_free(int h, uint32_t seq)
{
    if (h > 0 && LD(ST[h - 1].want) == seq)
        SET(ST[h - 1].claim, 0);
}
#else
#define str_free(h, seq) ((void)(h), (void)(seq))
#endif

/* ------------------------------------------------------------------ the voices */
typedef struct {
    uint8_t on, held, stage, key, once, loops, fil, starve, cont, zn, dying;   /* dying: taken for another note, fading out (review C6) */
    int16_t reg;
    int str;
    uint32_t seq, age, hold, end, ls, le;
    double pos, inc, inc0;      /* inc0: its own, before a ZONES voice's glide and LFO, and before the most a stream keeps up with */
    float goff;                 /* ZONES: semitones still to glide */
    int ch;                     /* the place its note's own bend is at (core.h, md_ch: 807); 0 none */
    float env, gl, gr, att, dec, sus, rel, cut, q;
    float z1l, z2l, z1r, z2r;
    uint32_t hid;               /* its note's number (core.h, md_nid); no note's: a sound that starts as a key is let go */
    uint32_t lm;                /* what its note locked, or a lane or the hand since */
    float lv[ZN_NP];
    float at[MU_NP], lev0, glk; /* LEVEL, TUNE, CUTOFF and RESONANCE as it has them now; the LEVEL its gains were made with, and how far it has moved since */
} mu_voice;
typedef struct {
    int t1;                     /* one more than its track */
    uint32_t gen, age, rng;
    uint8_t sw, swset;
    uint8_t count[128], vel[128];
    uint8_t zdown[16];                                  /* ZONES: keys down; each group's round robin and cycle, the presses' */
    uint16_t zrr[2][FD_NZGRP], zcy[2][FD_NZGRP];        /* apart from the release zones' (review C2), each held under the count it turns in */
    int16_t zlast[2][FD_NZGRP];
    int64_t zbar[2][FD_NZGRP];
    uint32_t clock, zat[128];   /* frames made; when each key went down */
    float lph, lastsemi;        /* ZONES: its LFO's phase; the last note's pitch, glided from */
    uint8_t havelast;
    mu_voice v[MU_NV];
} mu_state;

void mu_bind(void *state, int t) { ((mu_state *)state)->t1 = t + 1; }
static void voice_end(mu_voice *v)
{
    str_free(v->str, v->seq);
    v->on = 0, v->str = 0;
}
void mu_unbind(void *state)
{
    mu_state *s = state;
    int k;
    for (k = 0; k < MU_NV; k++)
        if (s->v[k].on)
            voice_end(&s->v[k]);
}
/* the track's instrument as this state may use it: 0 when there is none; and when it has become another, every voice
 * of the one before is ended first */
static mu_inst *inst_of(mu_state *s)
{
    const int t = s->t1 - 1;
    if (t < 0 || t >= FD_NT)
        return 0;
    if (s->gen != MIGEN[t]) {
        mu_unbind(s);
        memset(s->count, 0, sizeof s->count);
        s->gen = MIGEN[t], s->swset = 0;
    }
    return MI[t];
}
static float val(const fd_inctx *x, const fd_noteon *n, int i) { return n && (n->lockmask >> i) & 1u ? n->lockv[i] : x->v[i]; }
static float coef(float secs) { return secs <= 0.0005f ? 1.0f : 1.0f - expf(-1.0f / (secs * (float)FD_SR)); }
static float frand(mu_state *s) { s->rng = s->rng * 1664525u + 1013904223u; return (float)(s->rng >> 8) / 16777216.0f; }

/* ZONES (docs/DEVICES-PLAN.md 4): the track whose zones this state plays, plus one; 0 when it plays a MULTI's file */
static int zones_of(const mu_state *s)
{
    const int t = s->t1 - 1;
    return t >= 0 && t < FD_NT && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_ZONES ? t + 1 : 0;
}
/* a region as its zone has it now: keys, strengths, root, tune, level, pan, where it starts and ends, its loop and
 * WHEN are read from the track at each note, so a change is heard at the next one with nothing read again */
static const mu_reg *zone_reg(const mu_inst *in, int i, int t1, mu_reg *o)
{
    const mu_reg *r = &in->reg[i];
    const fd_track *k;
    const float *z;
    const mu_smp *sm;
    float fr;
    if (!t1 || r->zone < 0)
        return r;
    k = &P.t[t1 - 1];
    *o = *r;
    if (r->dead || r->zone >= k->nzone) {
        o->dead = 1;
        return o;
    }
    z = k->zone[r->zone], sm = &in->smp[r->smp], fr = (float)sm->frames;
    o->lokey = key7((int)z[ZF_LO]), o->hikey = key7((int)z[ZF_HI]), o->root = key7((int)z[ZF_ROOT]);
    o->lovel = key7((int)z[ZF_VLO]), o->hivel = key7((int)z[ZF_VHI]);
    o->trig = z[ZF_WHEN] >= 0.5f, o->group = o->offby = 0, o->seqlen = o->seqpos = 1, o->lorand = 0, o->hirand = 1, o->swlast = 255;
    o->tune = z[ZF_TUNE] * 100.0f, o->transp = 0, o->keytrack = 100, o->gain = db_gain(z[ZF_LEVEL]), o->pan = clampf(z[ZF_PAN], -1, 1);
    o->off = (uint32_t)(clampf(z[ZF_START], 0, 1) * fr), o->end = (uint32_t)(clampf(z[ZF_END], 0, 1) * fr);
    if (o->end > sm->frames) o->end = sm->frames;
    if (o->off + 64 > sm->frames)                       /* START and END stay 64 frames apart, as Live's markers keep apart (review C7): */
        o->off = sm->frames > 64 ? sm->frames - 64 : 0; /* .. an END before START or close behind it is 64 frames past it */
    if (o->end < o->off + 64)
        o->end = o->off + 64 > sm->frames ? sm->frames : o->off + 64;
    o->loop = z[ZF_LOOP] >= 0.5f && !o->trig ? LOOP_CONT : LOOP_NONE;     /* (a zone ON RELEASE plays once through: no key is held to end a loop, second reader 147) */
    if (o->loop == LOOP_CONT) {
        o->ls = (uint32_t)(clampf(z[ZF_LS], 0, 1) * fr), o->le = (uint32_t)(clampf(z[ZF_LE], 0, 1) * fr);
        if (o->le > o->end) o->le = o->end;             /* (a loop to the very end takes in its last frame) */
        if (o->ls + 8 >= o->le || o->le > sm->nhead)  /* no room to loop in, or its loop not all in memory: once through */
            o->loop = LOOP_NONE;
    }
    if (o->lokey > o->hikey || o->lovel > o->hivel)
        o->dead = 1;
    return o;
}
static float zsecs(float v, float lo, float hi) { return lo * powf(hi / lo, clampf(v, 0, 1)); }     /* a CV_EXP value, in seconds */

static void fil_set(mu_voice *v, const mu_reg *r, float cut, float reso)      /* a region's filter with the device's CUTOFF and RESONANCE */
{
    const float dc = clampf(cut, 0, 1), devhz = dc >= 0.995f ? 0 : 60.0f * powf(20000.0f / 60.0f, dc);
    float hz = r->cut;
    int kind = r->cut > 0 ? r->fil : 0;
    if (devhz > 0 && (hz <= 0 || (kind == 0 && devhz < hz)))           /* the device's own closes a low-pass further, and is the filter where the region has none */
        hz = devhz, kind = 0;
    if (hz > 0) {
        const float res = clampf(reso, 0, 1);
        if (!v->fil)
            v->z1l = v->z2l = v->z1r = v->z2r = 0;
        v->fil = (uint8_t)(1 + kind);
        v->cut = tanf((float)M_PI * clampf(hz, 20, (float)FD_SR * 0.45f) / (float)FD_SR);
        v->q = 1.0f / (0.707f * db_gain(r->res) * (1.0f + 5.0f * res * res));
    } else
        v->fil = 0;
}
static void voice_start(mu_state *s, mu_inst *in, const fd_inctx *x, const fd_noteon *n, int ri, const mu_reg *r, int key, int vel, float gmul)
{
    const mu_smp *sm = &in->smp[r->smp];
    const int limit = (int)clampf(val(x, n, MU_VOICES), 1, MU_NV);
    mu_voice *v = 0;
    int k, live = 0;
    float g, velg, pan, semis, relk;
    if (r->group || r->offby)                           /* a region silences the voices that say its group does */
        for (k = 0; k < MU_NV; k++)
            if (s->v[k].on && r->group && in->reg[s->v[k].reg].offby == r->group && s->v[k].reg != ri)
                s->v[k].stage = 3, s->v[k].held = 0, s->v[k].rel = coef(0.006f);
    for (k = 0; k < MU_NV; k++)
        live += s->v[k].on && !s->v[k].dying;
    for (k = 0; k < MU_NV && live < limit; k++)
        if (!s->v[k].on) { v = &s->v[k]; break; }
    if (!v) {                                           /* none free: the oldest one let go already, or else the oldest. It fades out */
        mu_voice *o = 0;                                /* in a few milliseconds beside the new one, where there is a slot for that (review C6: a click) */
        for (k = 0; k < MU_NV; k++)
            if (s->v[k].on && !s->v[k].dying && (!o || (s->v[k].stage == 3) > (o->stage == 3) || ((s->v[k].stage == 3) == (o->stage == 3) && s->v[k].age < o->age)))
                o = &s->v[k];
        for (k = 0; k < MU_NV && o; k++)
            if (!s->v[k].on) { v = &s->v[k]; break; }
        if (v)
            o->dying = 1, o->held = 0, o->stage = 3, o->rel = coef(0.004f);
        else {                                          /* no slot spare: the oldest, dying or not, is cut */
            for (k = 0; k < MU_NV; k++)
                if (s->v[k].on && (!v || s->v[k].dying > v->dying || (s->v[k].dying == v->dying && s->v[k].age < v->age)))
                    v = &s->v[k];
            if (!v)
                return;
            voice_end(v);
        }
    }
    memset(v, 0, sizeof *v);
    v->on = 1, v->held = 1, v->key = (uint8_t)key, v->reg = (int16_t)ri, v->age = ++s->age, v->ch = n ? n->chan : md_each_of(s->t1 - 1, key), v->hid = n ? md_nid : ~0u;
    v->once = r->loop == LOOP_ONCE || r->trig;
    v->loops = r->loop == LOOP_CONT || r->loop == LOOP_SUS;
    v->lm = n ? n->lockmask & ((1u << ZN_NP) - 1) : 0;
    for (k = 0; k < ZN_NP; k++)
        if (v->lm >> k & 1u)
            v->lv[k] = n->lockv[k];
    for (k = 0; k < MU_NP; k++)
        v->at[k] = val(x, n, k);
    v->lev0 = v->at[MU_LEVEL] < 0.001f ? 0.001f : v->at[MU_LEVEL], v->glk = v->at[MU_LEVEL] < 0.001f ? 0 : 1;
    v->pos = r->off;
    semis = (float)(key - r->root) * r->keytrack / 100.0f + r->tune / 100.0f + r->transp + val(x, n, MU_TUNE);
    v->inc = v->inc0 = (double)sm->rate / (double)FD_SR * pow(2.0, (double)semis / 12.0);
    if (v->inc > 16) v->inc = 16;
    velg = (float)vel / 127.0f, velg *= velg;
    {
        const float vt = r->veltrack * clampf(val(x, n, MU_VEL), 0, 1);
        velg = 1.0f - vt + vt * velg;
    }
    g = r->gain * velg * powf(clampf(v->lev0, 0, 1) / 0.8f, 2.0f) * 0.7f * gmul;
    pan = r->pan;
    if (sm->ch == 2)
        v->gl = g * (pan > 0 ? 1 - pan : 1), v->gr = g * (pan < 0 ? 1 + pan : 1);
    else
        v->gl = g * cosf((pan + 1) * 0.25f * (float)M_PI) * 1.4142f, v->gr = g * sinf((pan + 1) * 0.25f * (float)M_PI) * 1.4142f;
    {
        const float a = val(x, n, MU_ATT), att = r->att + a * a * 2.0f;
        v->att = att <= 0.0005f ? 1.0f : 1.0f / (att * (float)FD_SR);
    }
    v->hold = (uint32_t)(r->hold * (float)FD_SR);
    v->dec = coef(r->dec / 4.0f), v->sus = r->sus;
    relk = powf(10.0f, 2.0f * clampf(val(x, n, MU_REL), 0, 1) - 1.0f);
    v->rel = coef(r->rel * relk / 4.0f);
    fil_set(v, r, v->at[MU_CUT], v->at[MU_RES]);
    v->end = r->end, v->ls = r->ls, v->le = r->le, v->cont = r->loop == LOOP_CONT;
    if (r->zone >= 0 && zones_of(s)) {                 /* ZONES: its own envelope; the filter, glide and LFO are set at each block */
        const float pitch = (float)key + r->tune / 100.0f;
        v->zn = 1;
        v->att = 1.0f / (zsecs(val(x, n, MU_ATT), 0.001f, 2.0f) * (float)FD_SR), v->hold = 0;
        v->dec = coef(zsecs(val(x, n, ZN_DEC), 0.005f, 10.0f) / 4.0f), v->sus = clampf(val(x, n, ZN_SUS), 0, 1);
        v->rel = coef(zsecs(val(x, n, MU_REL), 0.005f, 10.0f) / 4.0f);
        v->fil = 0;
        v->goff = s->havelast && val(x, n, ZN_GLIDE) > 0.02f ? s->lastsemi - pitch : 0;
        s->lastsemi = pitch, s->havelast = 1;
    }
#ifndef FD_NO_FS
    if (r->end > sm->nhead && !(v->loops && r->le <= sm->nhead))        /* it will play past what is kept: a ring, asked for now */
        v->str = str_claim(in, r->smp, sm->nhead, &v->seq);
#endif
    if (!v->str && v->end > sm->nhead)                  /* no ring to be had: it plays what is kept, and fades there */
        v->end = sm->nhead;
}

/* how loud a ZONES region plays that note: 0 when it does not. xw: the velocity across which neighbours blend */
static float zone_fit(const mu_reg *r, int key, int vel, float xw)
{
    const float lo = r->lovel, hi = r->hivel;
    float g = 1;
    if (r->dead || key < r->lokey || key > r->hikey)
        return 0;
    if (xw < 1)
        return vel >= r->lovel && vel <= r->hivel;
    if (lo > 1 && (float)vel < lo + xw / 2)
        g = clampf(((float)vel - (lo - xw / 2)) / xw, 0, 1);
    if (hi < 127 && (float)vel > hi - xw / 2)
        g *= clampf((hi + xw / 2 - (float)vel) / xw, 0, 1);
    return g;
}
/* a ZONES key: in each group, the zones that fit it chosen by the group's TRIGGER (docs/DEVICES-PLAN.md 4). release:
 * the zones that sound when it comes up, after held seconds */
/* is a region's sound the one its zone names now? (a slash either way). Until the sounds are read again after a zone
 * is taken out or given another sound, a region whose zone has moved on is silent (review C7: it played the old one) */
static int same_name(const char *a, const char *b)
{
    for (; *a && *b; a++, b++)
        if (*a != *b && !((*a == '/' || *a == '\\') && (*b == '/' || *b == '\\')))
            return 0;
    return *a == *b;
}
static void zones_play(mu_state *s, mu_inst *in, const fd_inctx *x, const fd_noteon *n, int key, int vel, int release, float held)
{
    const fd_track *k = &P.t[s->t1 - 1];
    const int64_t bar = (Q.tick - q_grid0()) / (16 * FD_STEP);
    const int rl = release ? 1 : 0;
    mu_reg tmp;
    int g, i, j;
    for (g = 0; g < FD_NZGRP; g++) {
        const int trig = (int)clampf(k->zgrp[g][ZG_TRIG] + 0.5f, 0, ZT_N - 1);
        const float xw = trig == ZT_VEL ? clampf(k->zgrp[g][ZG_XFADE], 0, 1) * 64.0f : 0;
        float cg[FD_NZONE], fade = 1;
        int16_t cand[FD_NZONE];
        int nc = 0;
        if (release && k->zgrp[g][ZG_RFADE] > 0.001f)  /* RELEASE FADE: the longer it was held, the softer, to nothing */
            fade = clampf(1.0f - held / k->zgrp[g][ZG_RFADE], 0, 1);
        if (fade <= 0)
            continue;
        for (i = 0; i < in->nreg && nc < FD_NZONE; i++) {
            const mu_reg *r = &in->reg[i];
            float f;
            if (r->zone < 0 || r->zone >= k->nzone || (int)k->zone[r->zone][ZF_GRP] != g || !same_name(r->sample, k->slot[r->zone].path))
                continue;
            r = zone_reg(in, i, s->t1, &tmp);
            if (r->trig != release || (f = zone_fit(r, key, vel, xw)) <= 0)
                continue;
            cand[nc] = (int16_t)i, cg[nc++] = f;
        }
        if (!nc)
            continue;
        if (trig == ZT_STACK || trig == ZT_VEL) {
            for (j = 0; j < nc; j++)
                voice_start(s, in, x, n, cand[j], zone_reg(in, cand[j], s->t1, &tmp), key, vel, cg[j] * fade);
            g_zlast[s->t1 - 1] = in->reg[cand[nc - 1]].zone + 1, g_zcount[s->t1 - 1]++;
            continue;
        }
        if (trig == ZT_RAND) {                          /* any, never the one before when there is another */
            int was = -1;
            for (j = 0; j < nc; j++)
                if (cand[j] == s->zlast[rl][g] - 1) was = j;
            j = was < 0 || nc < 2 ? (int)(frand(s) * (float)nc) : (was + 1 + (int)(frand(s) * (float)(nc - 1))) % nc;
        } else if (trig == ZT_CYCLE) {                  /* the next, and the first again when a bar starts */
            if (s->zbar[rl][g] != bar)
                s->zbar[rl][g] = bar, s->zcy[rl][g] = 0;
            j = s->zcy[rl][g] % nc, s->zcy[rl][g] = (uint16_t)(j + 1);
        } else
            j = s->zrr[rl][g] % nc, s->zrr[rl][g] = (uint16_t)(j + 1);       /* (held under nc: a count that wrapped repeated one) */
        j = j < 0 ? 0 : j >= nc ? nc - 1 : j;
        s->zlast[rl][g] = (int16_t)(cand[j] + 1);
        g_zlast[s->t1 - 1] = in->reg[cand[j]].zone + 1, g_zcount[s->t1 - 1]++;
        voice_start(s, in, x, n, cand[j], zone_reg(in, cand[j], s->t1, &tmp), key, vel, cg[j] * fade);
    }
}
static void mu_on(void *state, const fd_inctx *x, const fd_noteon *n)
{
    mu_state *s = state;
    mu_inst *in = inst_of(s);
    const int key = n->pitch & 127;
    float rnd;
    int i, cnt;
    if (!in)
        return;
    if (zones_of(s)) {
        s->zdown[key >> 3] |= (uint8_t)(1u << (key & 7)), s->zat[key] = s->clock, s->vel[key] = (uint8_t)n->vel;
        zones_play(s, in, x, n, key, n->vel, 0, 0);
        return;
    }
    if (!s->swset)
        s->sw = in->swdef, s->swset = 1;
    if (in->swlo != 255 && key >= in->swlo && key <= in->swhi)
        s->sw = (uint8_t)key;
    cnt = s->count[key]++;
    s->vel[key] = (uint8_t)n->vel;
    rnd = frand(s);
    for (i = 0; i < in->nreg; i++) {
        const mu_reg *r = &in->reg[i];
        if (r->dead || r->trig || key < r->lokey || key > r->hikey || n->vel < r->lovel || n->vel > r->hivel)
            continue;
        if (r->seqlen > 1 && cnt % r->seqlen + 1 != r->seqpos)
            continue;
        if (rnd < r->lorand || (rnd >= r->hirand && r->hirand < 1))
            continue;
        if (r->swlast != 255 && r->swlast != s->sw)
            continue;
        voice_start(s, in, x, n, i, r, key, n->vel, 1);
    }
}
static void mu_off(void *state, const fd_inctx *x, int pitch)
{
    mu_state *s = state;
    mu_inst *in = inst_of(s);
    const int key = pitch & 127;
    int k, had = 0;
    if (!in)
        return;
    for (k = 0; k < MU_NV; k++)
        if (s->v[k].on && s->v[k].key == key && s->v[k].held && !s->v[k].once)
            s->v[k].held = 0, s->v[k].stage = 3, had = 1;
    if (zones_of(s)) {                                  /* ZONES: its release zones, whenever the key was down */
        if (s->zdown[key >> 3] >> (key & 7) & 1) {
            s->zdown[key >> 3] &= (uint8_t)~(1u << (key & 7));
            zones_play(s, in, x, 0, key, s->vel[key], 1, (float)(s->clock - s->zat[key]) / (float)FD_SR);
        }
        return;
    }
    if (had)                                            /* the regions that sound when a key is let go */
        for (k = 0; k < in->nreg; k++) {
            const mu_reg *r = &in->reg[k];
            if (!r->dead && r->trig && key >= r->lokey && key <= r->hikey && s->vel[key] >= r->lovel && s->vel[key] <= r->hivel)
                voice_start(s, in, x, 0, k, r, key, s->vel[key], 1);
        }
}
/* the note struck at that key still sounds, its key held (dsp.c d_held: 809) */
int mu_held(const void *state, int key)
{
    const mu_state *s = state;
    int k;
    for (k = 0; k < MU_NV; k++)
        if (s->v[k].on && s->v[k].held && !s->v[k].dying && s->v[k].key == key && (s->v[k].stage == 0 || s->v[k].env > 0.001f))
            return 1;
    return 0;
}
static void mu_all_off(void *state)
{
    mu_state *s = state;
    int k;
    for (k = 0; k < MU_NV; k++)
        if (s->v[k].on)
            s->v[k].held = 0, s->v[k].stage = 3, s->v[k].once = 0;
}

/* a step's lock, a lane, or what is one note's own: the voices it is for have it till it is given back (md_free) */
static void mu_lock(void *state, uint32_t mask, const float *lv)
{
    mu_state *s = state;
    int k, i;
    for (k = 0; k < MU_NV; k++)
        if (s->v[k].on && !s->v[k].dying && md_lk(s->v[k].key, s->v[k].ch, s->v[k].hid))
            for (i = 0; i < ZN_NP; i++)
                if (mask >> i & 1u) {
                    if (md_free(lv[i])) s->v[k].lm &= ~(1u << i);
                    else s->v[k].lm |= 1u << i, s->v[k].lv[i] = lv[i];
                }
}
#define ZV(i) (v->lm >> (i) & 1u ? v->lv[i] : x->v[i])     /* a value as voice v has it: its note's lock, else the track's */
#define GK(g) expf(-(float)n * 4.0f / (zsecs(g, 0.001f, 2.0f) * (float)FD_SR))     /* most of the way there in GLIDE's time */
static int mu_render(void *state, const fd_inctx *x, float *l, float *r, int n)
{
    mu_state *s = state;
    mu_inst *in = inst_of(s);
    const int t = s->t1 - 1;
    uint8_t keys[16];
    uint64_t zm = 0;
    int k, i, live = 0;
    const int zt = zones_of(s);
    float lfo = 0, fenv = 0, lpitch = 0, lfilt = 0, devhz = 0, gk = 1;
    const float res0 = clampf(x->v[MU_RES], 0, 1);
    const double tm0 = exp2((double)md_st[0] / 12.0), tmd = (exp2((double)md_st[1] / 12.0) - tm0) / (double)n;      /* the bend (794): 1 and 0 with none */
    memset(keys, 0, sizeof keys);
    s->clock += (uint32_t)n;
    if (!in) {
        if (t >= 0 && t < FD_NT)
            memset(g_keys[t], 0, 16), g_nvoice[t] = 0;
        return 0;
    }
    if (zt) {                                           /* ZONES: its LFO, and what its values make of the filter and glide this block */
        s->lph += zsecs(x->v[ZN_LRATE], 0.1f, 20.0f) * (float)n / (float)FD_SR;
        s->lph -= (float)(int)s->lph;
        lfo = sinf(2.0f * (float)M_PI * s->lph);
        fenv = (clampf(x->v[ZN_FENV], 0, 1) - 0.5f) * 2.0f * 6.0f;     /* up to six octaves either way, at the top of the envelope */
        lpitch = clampf(x->v[ZN_LPITCH], 0, 1) * 2.0f * lfo;          /* up to two semitones */
        lfilt = clampf(x->v[ZN_LFILT], 0, 1) * 3.0f * lfo;            /* up to three octaves */
        devhz = 60.0f * powf(20000.0f / 60.0f, clampf(x->v[MU_CUT], 0, 1));
        gk = GK(x->v[ZN_GLIDE]);
    }
    for (k = 0; k < MU_NV; k++) {
        mu_voice *v = &s->v[k];
        const mu_reg *rg;
        const mu_smp *sm;
        const int16_t *hd, *ring = 0;
        uint32_t nh, from = 0, w = 0, end, ls, le;
        int two, ok = 0;
        if (!v->on)
            continue;
        rg = &in->reg[v->reg], sm = &in->smp[rg->smp];
        hd = sm->head, nh = sm->nhead, two = sm->ch == 2, ls = v->ls, le = v->le;
        const float lev = clampf(ZV(MU_LEVEL), 0, 1), tune = ZV(MU_TUNE), g1 = lev == v->at[MU_LEVEL] ? v->glk : (lev / v->lev0) * (lev / v->lev0), dg = (g1 - v->glk) / (float)n;
        v->at[MU_LEVEL] = lev;
        if (tune != v->at[MU_TUNE]) {
            const double by = exp2((double)(tune - v->at[MU_TUNE]) / 12.0);
            v->inc0 *= by, v->inc = v->inc0 < 16 ? v->inc0 : 16, v->at[MU_TUNE] = tune;      /* (from its own: one held at the most comes back to where it was) */
        }
        if (!(v->zn && zt) && (ZV(MU_CUT) != v->at[MU_CUT] || ZV(MU_RES) != v->at[MU_RES]))
            v->at[MU_CUT] = ZV(MU_CUT), v->at[MU_RES] = ZV(MU_RES), fil_set(v, rg, v->at[MU_CUT], v->at[MU_RES]);
        if (v->zn && zt) {
            const int own = (v->lm & (1u << MU_CUT | 1u << MU_RES | 1u << ZN_FENV | 1u << ZN_LPITCH | 1u << ZN_LFILT)) != 0;      /* (its note's locks: its own filter and LFO) */
            const float vres = clampf(ZV(MU_RES), 0, 1);
            const float hz = !own ? devhz * exp2f(fenv * v->env + lfilt) : 60.0f * powf(20000.0f / 60.0f, clampf(ZV(MU_CUT), 0, 1)) * exp2f((clampf(ZV(ZN_FENV), 0, 1) - 0.5f) * 12.0f * v->env + clampf(ZV(ZN_LFILT), 0, 1) * 3.0f * lfo);
            const float q = !own ? 1.0f / (0.707f * (1.0f + 5.0f * res0 * res0)) : 1.0f / (0.707f * (1.0f + 5.0f * vres * vres));
            v->inc = v->inc0 * pow(2.0, (double)(v->goff + (own ? clampf(ZV(ZN_LPITCH), 0, 1) * 2.0f * lfo : lpitch)) / 12.0);
            if (v->inc > 16) v->inc = 16;
            v->goff = fabsf(v->goff) < 0.001f ? 0 : v->goff * (v->lm >> ZN_GLIDE & 1u ? GK(v->lv[ZN_GLIDE]) : gk);
            if (hz < 19000.0f) {
                if (!v->fil)
                    v->z1l = v->z2l = v->z1r = v->z2r = 0;
                v->fil = 1, v->cut = tanf((float)M_PI * clampf(hz, 20, (float)FD_SR * 0.45f) / (float)FD_SR), v->q = q;
            } else
                v->fil = 0;
        }
#ifndef FD_NO_FS
        if (v->str) {
            mu_stream *q = &ST[v->str - 1];
            if (LD(q->want) != v->seq) {                /* the ring was taken back: there is nothing more to read */
                v->str = 0;
                if (v->pos + 256 < (double)nh) v->end = nh;
                else v->on = 0;
            }
            else {
                q->stamp = g_tick;
                if (LD(q->have) == v->seq)
                    ring = q->ring, from = q->from, w = LD(q->w), ok = 1;
            }
        }
#endif
        (void)ok;
        end = v->end;
        const double bm0 = v->ch ? exp2((double)md_b0(v->ch) / 12.0) : tm0, bmd = v->ch ? (exp2((double)md_b1(v->ch) / 12.0) - bm0) / (double)n : tmd;     /* (its note's own with it: 807) */
        double bm = bm0;
        for (i = 0; i < n && v->on; i++, bm += bmd) {
            const int wrap = v->loops && (v->held || v->cont);
            uint32_t j = (uint32_t)v->pos, a[4];
            const float f = (float)(v->pos - (double)j);
            float xl[4], xr[4], ol, orr, c0, c1, c2, c3;
            int m, miss = 0;
            if (j + 1 >= end && !(wrap && j < le)) {    /* its end (a loop that ends at the last frame wraps there: review C3) */
                v->on = 0;
                break;
            }
            a[0] = j ? j - 1 : 0, a[1] = j, a[2] = j + 1, a[3] = j + 2;
            for (m = 0; m < 4; m++) {
                uint32_t q = a[m];
                if (wrap && q >= le)                    /* past the loop's end is its start again, however short the loop (review C7) */
                    q = ls + (q - ls) % (le - ls);
                if (q >= end)
                    xl[m] = xr[m] = 0;
                else if (q < nh)
                    xl[m] = hd[two ? q * 2 : q], xr[m] = two ? hd[q * 2 + 1] : xl[m];
                else if (ring && q - from < w) {
                    const uint32_t at = (q - from) & (MU_RING - 1);
                    xl[m] = ring[two ? at * 2 : at], xr[m] = two ? ring[at * 2 + 1] : xl[m];
                } else
                    xl[m] = xr[m] = 0, miss = 1;
            }
            if (miss) {                                 /* the disk has not kept up: it waits where it is, silent */
                if (!v->starve)
                    g_starved++;
                if (++v->starve > 250 || !v->str)
                    v->on = 0;
                break;
            }
            c0 = xl[1], c1 = 0.5f * (xl[2] - xl[0]), c2 = xl[0] - 2.5f * xl[1] + 2.0f * xl[2] - 0.5f * xl[3], c3 = 0.5f * (xl[3] - xl[0]) + 1.5f * (xl[1] - xl[2]);
            ol = ((c3 * f + c2) * f + c1) * f + c0;
            if (two) {
                c0 = xr[1], c1 = 0.5f * (xr[2] - xr[0]), c2 = xr[0] - 2.5f * xr[1] + 2.0f * xr[2] - 0.5f * xr[3], c3 = 0.5f * (xr[3] - xr[0]) + 1.5f * (xr[1] - xr[2]);
                orr = ((c3 * f + c2) * f + c1) * f + c0;
            } else
                orr = ol;
            ol *= 1.0f / 32768.0f, orr *= 1.0f / 32768.0f;
            if (v->fil) {                               /* a state variable filter: low, high or band */
                const float g = v->cut, kq = v->q, d = 1.0f / (1.0f + g * (g + kq));
                float hp, bp, lp;
                hp = (ol - (g + kq) * v->z1l - v->z2l) * d, bp = g * hp + v->z1l, lp = g * bp + v->z2l;
                v->z1l = g * hp + bp, v->z2l = g * bp + lp;
                ol = v->fil == 2 ? hp : v->fil == 3 ? bp : lp;
                hp = (orr - (g + kq) * v->z1r - v->z2r) * d, bp = g * hp + v->z1r, lp = g * bp + v->z2r;
                v->z1r = g * hp + bp, v->z2r = g * bp + lp;
                orr = v->fil == 2 ? hp : v->fil == 3 ? bp : lp;
            }
            switch (v->stage) {                         /* the level's envelope */
            case 0:
                v->env += v->att;
                if (v->env >= 1) v->env = 1, v->stage = v->hold ? 1 : 2;
                break;
            case 1:
                if (!--v->hold) v->stage = 2;
                break;
            case 2:
                v->env += (v->sus - v->env) * v->dec;
                break;
            default:
                v->env -= v->env * v->rel;
                if (v->env < 0.0002f) v->on = 0;
                break;
            }
            if (!v->on)
                break;
            {
                float e = v->env;
                const double left = (double)end - v->pos;
                if (!v->loops && left < 64.0 * v->inc)  /* a recording cut off while it still sounds: its last frames faded */
                    e *= (float)(left / (64.0 * v->inc));
                e *= v->glk, v->glk += dg;          /* (LEVEL goes to where it stands across the block) */
                l[i] += ol * v->gl * e, r[i] += orr * v->gr * e;
            }
            v->pos += v->inc * bm < 16 ? v->inc * bm : 16;      /* (16: the most a stream keeps up with, as inc's own) */
            if (wrap && v->pos >= (double)le)
                v->pos = (double)ls + fmod(v->pos - (double)ls, (double)(le - ls));
            v->starve = 0;
        }
        v->glk = g1;
        if (!v->on) {
            voice_end(v);
            continue;
        }
#ifndef FD_NO_FS
        if (v->str && ring) {                           /* what it has read may be written over */
            const uint32_t j = (uint32_t)v->pos;
            if (j > from + 2)
                SET(ST[v->str - 1].r, j - from - 2);
        }
#endif
        if (v->dying)                                   /* (a voice fading out for another: not one of the track's voices now) */
            continue;
        keys[v->key >> 3] |= (uint8_t)(1u << (v->key & 7));
        if (v->zn && rg->zone >= 0)
            zm |= (uint64_t)1 << (rg->zone & 63);
        live++;
    }
    gl_said(t, keys);                                   /* (a note that glided is lit where it is: 809) */
    memcpy(g_keys[t], keys, 16), g_nvoice[t] = live, g_zmask[t] = zm;
    return live;
}
static int mu_peek(const void *state, const fd_inctx *x, int what, float *out)
{
    const mu_state *s = state;
    const mu_voice *best = 0;
    int k;
    for (k = 0; k < MU_NV; k++)
        if (s->v[k].on && (!best || s->v[k].age > best->age))
            best = &s->v[k];
    if (what == 0) {
        const int id = (int)*out;
        if (id < 0 || id >= (zones_of(s) ? (int)ZN_NP : (int)MU_NP))
            return 0;
        *out = best && (best->lm >> id & 1u) ? best->lv[id] : x->v[id];
        return 1;
    }
    if (!best || what >= 3)                             /* (its filter's cutoff is not read back yet: what 3 and 4 give none) */
        return -1;
    *out = best->env;
    return best->stage == 3 ? 3 : best->stage >= 1 ? 1 : 0;
}
const fd_inclass E_MULTI = { DT_MULTI, sizeof(mu_state), mu_on, mu_off, mu_all_off, mu_render, mu_lock, mu_peek, 0 };

/* ------------------------------------------------------------------ a host that hands the recordings over */
static void mu_retire(mu_inst *in);
int mu_begin(int t, const char *name, const char *text, int kind, char *why, int cap)
{
    mu_inst *in;
    t &= FD_NT - 1;
    inst_free(BLD[t]), BLD[t] = 0;
    if (!(in = inst_read(name, text, kind, 0, 0, why, cap)))
        return -1;
    BLD[t] = in;
    return in->nsmp;
}
const char *mu_want(int t, int i)
{
    const mu_inst *in = BLD[t & (FD_NT - 1)];
    return in && i >= 0 && i < in->nsmp ? in->smp[i].file : 0;
}
int mu_put(int t, int i, const float *l, const float *r, int frames, int rate)
{
    mu_inst *in = BLD[t & (FD_NT - 1)];
    mu_smp *s;
    long have = 0;
    int k;
    if (!in || i < 0 || i >= in->nsmp || frames < 2 || !l || rate < 1000)
        return 0;
    for (k = 0; k < in->nsmp; k++)
        have += (long)in->smp[k].nhead * in->smp[k].ch * 2;
    s = &in->smp[i];
    if (s->head || have + (long)frames * (r ? 4 : 2) > MU_PAGE_BYTES)
        return 0;
    if (!(s->head = calloc(((size_t)frames + 4) * (r ? 2 : 1), sizeof(int16_t))))
        return 0;
    for (k = 0; k < frames; k++) {
        const float a = clampf(l[k], -1, 1) * 32767.0f;
        if (r)
            s->head[k * 2] = (int16_t)a, s->head[k * 2 + 1] = (int16_t)(clampf(r[k], -1, 1) * 32767.0f);
        else
            s->head[k] = (int16_t)a;
    }
    s->frames = s->nhead = (uint32_t)frames, s->rate = (uint32_t)rate, s->ch = r ? 2 : 1, s->ok = 1;
    return 1;
}
int mu_commit(int t)
{
    mu_inst *in, *old;
    t &= FD_NT - 1;
    if (!(in = BLD[t]))
        return 0;
    BLD[t] = 0;
    inst_settle(in);
    old = inst_swap(t, in);
    mu_retire(old);
    return 1;
}

/* ------------------------------------------------------------------ ZONES' instrument
 * A ZONES track's instrument is made from its zones' sounds alone: a region a zone, named by the track's place of the
 * same number, and tied to its zone (fd_zone=) so its numbers are read from the track at each note. So it is read
 * again only when a sound changes: the mark below names them all. */
unsigned mu_zones_sig(int t)
{
    const fd_track *k = &P.t[t & (FD_NT - 1)];
    unsigned h = 2166136261u ^ k->nzone;
    int i;
    const char *p;
    for (i = 0; i < k->nzone && i < FD_NZONE; i++) {
        for (p = k->slot[i].path; *p; p++)
            h = (h ^ (unsigned char)*p) * 16777619u;
        h = (h ^ 0xffu) * 16777619u;
    }
    return h;
}
int mu_zones_text(int t, char *out, int cap)
{
    const fd_track *k = &P.t[t & (FD_NT - 1)];
    int i, n = 0, any = 0;
    if (cap > 0)
        out[0] = 0;
    for (i = 0; i < k->nzone && i < FD_NZONE && n < cap; i++) {
        const char *p = k->slot[i].path;
        if (!p[0] || !strncmp(p, "builtin:", 8) || strchr(p, '<') || strchr(p, '\n'))
            continue;
        n += snprintf(out + n, (size_t)(cap - n), "<region> fd_zone=%d fd_sample=%s\n", i, p);
        any++;
    }
    if (n >= cap && cap > 0)
        out[cap - 1] = 0;
    return any;
}

/* a MULTI's region i as a ZONES zone (ZONE a 6): its numbers, and its sound's name as its text has it. 0: none */
int mu_region(int t, int i, float *z, char *name, int cap)
{
    const mu_inst *in = MI[t & (FD_NT - 1)];
    const mu_reg *r;
    const mu_smp *sm;
    float fr;
    if (!in || i < 0 || i >= in->nreg)
        return 0;
    r = &in->reg[i], sm = &in->smp[r->smp];
    fr = sm->frames > 1 ? (float)sm->frames : 0;
    m_zone_default(z, r->lokey, r->hikey, r->root);
    z[ZF_VLO] = r->lovel < 1 ? 1 : r->lovel, z[ZF_VHI] = r->hivel < 1 ? 1 : r->hivel;
    z[ZF_WHEN] = r->trig ? 1 : 0;
    z[ZF_LOOP] = r->loop == LOOP_CONT || r->loop == LOOP_SUS;
    z[ZF_TUNE] = m_zone_clamp(ZF_TUNE, r->tune / 100.0f + r->transp);
    z[ZF_LEVEL] = m_zone_clamp(ZF_LEVEL, r->gain > 0 ? 20.0f * log10f(r->gain) : -60);
    z[ZF_PAN] = m_zone_clamp(ZF_PAN, r->pan);
    if (fr > 0) {
        z[ZF_START] = clampf((float)r->off / fr, 0, 1), z[ZF_END] = r->end ? clampf((float)r->end / fr, 0, 1) : 1;
        if (r->le > r->ls) z[ZF_LS] = clampf((float)r->ls / fr, 0, 1), z[ZF_LE] = clampf((float)r->le / fr, 0, 1);
    }
#ifndef FD_NO_FS
    if (sm->ok && sm->file[0] == '/' && strlen(sm->file) < (size_t)cap) {     /* the file the sound was found in (a library may name it in other capitals, or folders up: find_ci): ZONES reads exactly that */
        snprintf(name, (size_t)cap, "%s", sm->file);
        return r->seqlen > 1 ? 2 : r->lorand > 0 || r->hirand < 1 ? 3 : 1;
    }
#endif
    snprintf(name, (size_t)cap, "%s", r->sample);
    return r->seqlen > 1 ? 2 : r->lorand > 0 || r->hirand < 1 ? 3 : 1;
}

/* ------------------------------------------------------------------ hosts with files */
#ifdef FD_NO_FS
static void mu_retire(mu_inst *in) { inst_free(in); }   /* one thread, and no ring holds it */
void mu_drop(int t) { inst_free(inst_swap(t & (FD_NT - 1), 0)); }
void mu_ask(int t, const char *path) { (void)t, (void)path; }
int mu_service(void) { return 0; }
int mu_load(int t, const char *path) { (void)t, (void)path; return 0; }
void mu_follow(void) {}
#else
static mu_inst *g_retired;
static char ASK[FD_NT][420];
static uint32_t ASKN[FD_NT], ASKD[FD_NT];

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3]; }

/* dir and a name under it as the text has it, found on a disk that tells capitals from small letters though the text
 * may not: each part is looked for as written, and failing that by any spelling of its letters */
static int find_ci(const char *dir, const char *rel, char *out, int cap)
{
    char cur[420], part[200];
    const char *p = rel;
    struct stat sb;
    snprintf(cur, sizeof cur, "%s", dir);
    while (*p) {
        const size_t n = strcspn(p, "/");
        char next[420];
        if (n >= sizeof part)
            return 0;
        memcpy(part, p, n), part[n] = 0;
        p += n;
        while (*p == '/')
            p++;
        if (!n || !strcmp(part, "."))
            continue;
        if (strlen(cur) + n + 2 > sizeof next)
            return 0;
        snprintf(next, sizeof next, "%s/%s", cur, part);
        if (stat(next, &sb) != 0 && strcmp(part, "..")) {
            DIR *d = opendir(cur);
            struct dirent *e;
            int got = 0;
            while (d && (e = readdir(d)))
                if (!strcasecmp(e->d_name, part) && strlen(cur) + strlen(e->d_name) + 2 <= sizeof next) {
                    snprintf(next, sizeof next, "%s/%s", cur, e->d_name), got = 1;
                    break;
                }
            if (d)
                closedir(d);
            if (!got)
                return 0;
        }
        snprintf(cur, sizeof cur, "%s", next);
    }
    if (stat(cur, &sb) != 0 || !S_ISREG(sb.st_mode) || (int)strlen(cur) >= cap)
        return 0;
    snprintf(out, (size_t)cap, "%s", cur);
    return 1;
}

/* a recording's file looked into: what it holds and where its frames begin. 0: not a file this reads */
static int smp_open(mu_smp *s)
{
    FILE *f = fopen(s->file, "rb");
    uint8_t h[12], ck[8], b[64];
    int ok = 0;
    if (!f)
        return 0;
    s->filech = 0;
    if (fread(h, 1, 12, f) != 12)
        ;
    else if (!memcmp(h, "fLaC", 4)) {
        drflac *fl;
        fclose(f), f = 0;
        if ((fl = drflac_open_file(s->file, 0))) {
            s->frames = fl->totalPCMFrameCount > 0x7fffffffu ? 0x7fffffffu : (uint32_t)fl->totalPCMFrameCount;
            s->rate = fl->sampleRate, s->filech = fl->channels, s->fmt = F_FLAC;
            ok = s->frames >= 2 && s->filech >= 1 && s->filech <= 2;
            drflac_close(fl);
        }
    } else if (!memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4)) {
        int tag = 0, bits = 0, have = 0;
        while (fread(ck, 1, 8, f) == 8) {
            const uint32_t sz = le32(ck + 4);
            if (!memcmp(ck, "fmt ", 4)) {
                const size_t n = sz < 40 ? sz : 40;
                if (fread(b, 1, n, f) != n)
                    break;
                tag = b[0] | b[1] << 8, s->filech = (uint8_t)(b[2] | b[3] << 8), s->rate = le32(b + 4), bits = b[14] | b[15] << 8;
                if (tag == 0xFFFE && n >= 26)
                    tag = b[24] | b[25] << 8;
                fseek(f, (long)(sz - n) + (long)(sz & 1), SEEK_CUR);
                have = 1;
            } else if (!memcmp(ck, "data", 4) && have) {
                s->blk = (uint8_t)(s->filech * (bits / 8));
                s->fmt = tag == 3 && bits == 32 ? F_F32 : tag != 1 ? F_NONE : bits == 8 ? F_U8 : bits == 16 ? F_S16 : bits == 24 ? F_S24 : bits == 32 ? F_S32 : F_NONE;
                s->data_off = (uint32_t)ftell(f);
                s->frames = s->blk ? sz / s->blk : 0;
                ok = s->fmt != F_NONE && s->frames >= 2;
                fseek(f, (long)sz + (long)(sz & 1), SEEK_CUR);
            } else if (!memcmp(ck, "smpl", 4) && sz >= 36 + 24) {       /* the loop a recording names for itself */
                uint8_t sm[60];
                if (fread(sm, 1, 60, f) != 60)
                    break;
                if (le32(sm + 28) >= 1)
                    s->hasloop = 1, s->ls = le32(sm + 44), s->le = le32(sm + 48) + 1;
                fseek(f, (long)(sz - 60) + (long)(sz & 1), SEEK_CUR);
            } else
                fseek(f, (long)sz + (long)(sz & 1), SEEK_CUR);
        }
    } else if (!memcmp(h, "FORM", 4) && (!memcmp(h + 8, "AIFF", 4) || !memcmp(h + 8, "AIFC", 4))) {
        int bits = 0, have = 0;
        s->big = 1;
        while (fread(ck, 1, 8, f) == 8) {
            const uint32_t sz = be32(ck + 4);
            if (!memcmp(ck, "COMM", 4)) {
                const size_t n = sz < 30 ? sz : 30;
                if (fread(b, 1, n, f) != n || n < 18)
                    break;
                s->filech = (uint8_t)(b[0] << 8 | b[1]), bits = b[6] << 8 | b[7];
                {                                       /* its rate, an 80-bit number: whole rates only */
                    const int ex = ((b[8] & 0x7f) << 8 | b[9]) - 16383;
                    const uint32_t man = be32(b + 10);
                    s->rate = ex >= 0 && ex < 32 ? man >> (31 - ex) : 0;
                }
                if (n >= 22 && !memcmp(b + 18, "sowt", 4))
                    s->big = 0;
                else if (n >= 22 && memcmp(b + 18, "NONE", 4) && h[11] == 'C')
                    bits = 0;                           /* packed some other way: not read */
                fseek(f, (long)(sz - n) + (long)(sz & 1), SEEK_CUR);
                have = 1;
            } else if (!memcmp(ck, "SSND", 4) && have) {
                if (fread(b, 1, 8, f) != 8)
                    break;
                s->blk = (uint8_t)(s->filech * (bits / 8));
                s->fmt = bits == 8 ? F_S8 : bits == 16 ? F_S16 : bits == 24 ? F_S24 : bits == 32 ? F_S32 : F_NONE;
                s->data_off = (uint32_t)ftell(f) + be32(b);
                s->frames = s->blk ? (sz - 8) / s->blk : 0;
                ok = s->fmt != F_NONE && s->frames >= 2;
                fseek(f, (long)(sz - 8) + (long)(sz & 1), SEEK_CUR);
            } else
                fseek(f, (long)sz + (long)(sz & 1), SEEK_CUR);
        }
    }
    if (f)
        fclose(f);
    if (ok && (s->rate < 1000 || s->filech < 1 || s->filech > 8))
        ok = 0;
    s->ch = s->filech >= 2 ? 2 : 1;
    return ok;
}
/* n frames from where the file stands, as 16-bit numbers, one channel or two side by side. Returns how many came */
static uint32_t pcm_read(const mu_smp *s, FILE *f, int16_t *out, uint32_t n)
{
    uint8_t raw[4096];
    const int bps = s->blk / s->filech;
    uint32_t got = 0;
    while (got < n) {
        const uint32_t ask = (n - got) < sizeof raw / s->blk ? (n - got) : (uint32_t)(sizeof raw / s->blk);
        const uint32_t k = (uint32_t)fread(raw, s->blk, ask, f);
        uint32_t i;
        int c;
        for (i = 0; i < k; i++)
            for (c = 0; c < s->ch; c++) {
                const uint8_t *q = raw + i * s->blk + c * bps;
                int32_t v;
                if (s->fmt == F_U8) v = ((int32_t)q[0] - 128) << 8;
                else if (s->fmt == F_S8) v = (int32_t)(int8_t)q[0] << 8;
                else if (s->fmt == F_S16) v = s->big ? (int16_t)(q[0] << 8 | q[1]) : (int16_t)(q[0] | q[1] << 8);
                else if (s->fmt == F_S24) v = s->big ? (int16_t)(q[0] << 8 | q[1]) : (int16_t)(q[1] | q[2] << 8);
                else if (s->fmt == F_S32) v = s->big ? (int16_t)(q[0] << 8 | q[1]) : (int16_t)(q[2] | q[3] << 8);
                else {
                    float x;
                    memcpy(&x, q, 4);
                    v = (int32_t)(clampf(x, -1, 1) * 32767.0f);
                }
                out[(got + i) * s->ch + c] = (int16_t)v;
            }
        got += k;
        if (k < ask)
            break;
    }
    return got;
}
/* the frames that are kept, read. 0: it could not be */
static int smp_head(mu_smp *s)
{
    uint32_t want = s->frames <= MU_HEAD + 4096 ? s->frames : MU_HEAD, got = 0;
    if (s->need > want)
        want = s->need + 8 > s->frames ? s->frames : s->need + 8;
    if (!(s->head = calloc(((size_t)want + 4) * s->ch, sizeof(int16_t))))
        return 0;
    if (s->fmt == F_FLAC) {
        drflac *fl = drflac_open_file(s->file, 0);
        if (fl) {
            got = (uint32_t)drflac_read_pcm_frames_s16(fl, want, s->head);
            drflac_close(fl);
        }
    } else {
        FILE *f = fopen(s->file, "rb");
        if (f) {
            if (fseek(f, (long)s->data_off, SEEK_SET) == 0)
                got = pcm_read(s, f, s->head, want);
            fclose(f);
        }
    }
    if (got < 2)
        return 0;
    if (got < want)
        s->frames = got;
    s->nhead = got;
    return 1;
}

/* the rings, each given what its voice will want next. Returns 1 if anything was read */
static int feed(void)
{
    int i, did = 0;
    for (i = 0; i < MU_NSTR; i++) {
        mu_stream *q = &ST[i];
        const uint32_t want = LD(q->want);
        const mu_smp *s;
        if (LD(q->claim) && g_tick - q->stamp > 3000 && q->mine == want)       /* its voice has not been made for a long while: taken back */
            SET(q->claim, 0);
        if (!LD(q->claim)) {                            /* let go: its file shut */
            if (q->f) fclose(q->f), q->f = 0;
            if (q->fl) drflac_close(q->fl), q->fl = 0;
            continue;
        }
        if (q->mine != want) {                          /* another claim: from its first frame */
            if (q->f) fclose(q->f), q->f = 0;
            if (q->fl) drflac_close(q->fl), q->fl = 0;
            q->mine = want;
            SET(q->w, 0), SET(q->eof, 0);
            s = &q->in->smp[q->smp];
            q->filepos = q->from;
            if (s->fmt == F_FLAC) {
                if ((q->fl = drflac_open_file(s->file, 0)) && !drflac_seek_to_pcm_frame(q->fl, q->from))
                    drflac_close(q->fl), q->fl = 0;
            } else if ((q->f = fopen(s->file, "rb")) && fseek(q->f, (long)s->data_off + (long)q->from * s->blk, SEEK_SET) != 0)
                fclose(q->f), q->f = 0;
            if (!q->f && !q->fl)
                SET(q->eof, 1);
            SET(q->have, want);
            did = 1;
        }
        s = &q->in->smp[q->smp];
        while (!LD(q->eof) && (q->f || q->fl)) {
            const uint32_t w = LD(q->w), r = LD(q->r), room = MU_RING - (w - r), at = w & (MU_RING - 1);
            uint32_t n = room < 2048 ? 0 : 2048, got;
            if (n > MU_RING - at)
                n = MU_RING - at;
            if (q->filepos + n > s->frames)
                n = s->frames - q->filepos;
            if (!n) {
                if (q->filepos >= s->frames)
                    SET(q->eof, 1);
                break;
            }
            got = q->fl ? (uint32_t)drflac_read_pcm_frames_s16(q->fl, n, q->ring + at * s->ch) : pcm_read(s, q->f, q->ring + at * s->ch, n);
            q->filepos += got;
            SET(q->w, w + got);
            did = 1;
            if (got < n) {
                SET(q->eof, 1);
                break;
            }
            if (LD(q->want) != want)
                break;
        }
    }
    return did;
}
static void mu_retire(mu_inst *in)
{
    if (in)
        in->next = g_retired, g_retired = in;
}
/* the instruments no longer any track's, freed once no ring reads them */
static void reap(void)
{
    mu_inst **pp = &g_retired;
    while (*pp) {
        mu_inst *in = *pp;
        int i, used = 0;
        for (i = 0; i < MU_NSTR; i++)
            used |= ST[i].in == in && (LD(ST[i].claim) || ST[i].f || ST[i].fl);
        if (used)
            pp = &in->next;
        else
            *pp = in->next, inst_free(in);
    }
}

typedef struct { char dir[420]; } mu_incctx;
static char *read_text(const char *path, long max)
{
    FILE *f = fopen(path, "rb");
    char *b;
    long n;
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END), n = ftell(f), fseek(f, 0, SEEK_SET);
    if (n < 0 || n > max || !(b = malloc((size_t)n + 1))) {
        fclose(f);
        return 0;
    }
    n = (long)fread(b, 1, (size_t)n, f), b[n] = 0;
    fclose(f);
    return b;
}
static char *inc_file(const char *rel, void *ctx)
{
    char path[420];
    return find_ci(((mu_incctx *)ctx)->dir, rel, path, sizeof path) ? read_text(path, 4L << 20) : 0;
}

/* ZONES: the track's zones' sounds read, each where the project's places name it, kept whole while the instrument
 * holds no more than the page's engine does (MU_PAGE_BYTES), so a loop may be set anywhere in them, as in the page
 * (review C4); past that, each whole up to six seconds, the rest read from the disk as it plays */
static int zones_load(int t)
{
    enum { CAP = FD_NZONE * 200 };
    char *text = malloc(CAP), why[96] = "";
    mu_inst *in = 0;
    long have = 0;
    int i, any;
    if (!text)
        return 0;
    app_lock();
    any = mu_zones_text(t, text, CAP);
    app_unlock();
    snprintf(INFO[t].name, sizeof INFO[t].name, "ZONES");
    if (any)
        in = inst_read("ZONES", text, 0, 0, 0, why, sizeof why);
    free(text);
    if (!in) {                                          /* no zone has a sound: nothing to play, and nothing wrong */
        mu_retire(inst_swap(t, 0));
        return 1;
    }
    INFO[t].nreg = in->nreg, INFO[t].nsmp = in->nsmp;
    for (i = 0; i < in->nsmp; i++) {
        mu_smp *s = &in->smp[i];
        char rel[420];
        snprintf(rel, sizeof rel, "%s", s->file);
        s->need = FD_SR * 6;
        if (fd_host_file(rel, s->file, sizeof s->file) && smp_open(s)) {
            const long whole = (long)s->frames * s->ch * 2;
            if (have + whole <= MU_PAGE_BYTES)
                s->need = s->frames;
            s->ok = (uint8_t)smp_head(s);
            have += (long)s->nhead * s->ch * 2;
        }
        INFO[t].done = i + 1;
        if ((i & 7) == 7)
            feed();
    }
    inst_settle(in);
    mu_retire(inst_swap(t, in));
    return 1;
}
int mu_load(int t, const char *path)
{
    mu_incctx ic;
    mu_inst *in;
    char *text, name[40], why[96] = "", file[520];
    const char *base, *dot;
    int i, k;
    t &= FD_NT - 1;
    if (!path || !path[0]) {
        mu_retire(inst_swap(t, 0));
        return 1;
    }
    {
        const unsigned serial = INFO[t].serial;
        memset(&INFO[t], 0, sizeof INFO[t]);
        INFO[t].serial = serial;
    }
    INFO[t].state = MU_LOADING;
    base = strrchr(path, '/'), base = base ? base + 1 : path;
    dot = strrchr(base, '.');
    snprintf(name, sizeof name, "%.*s", (int)(dot ? dot - base : (long)strlen(base)), base);
    snprintf(INFO[t].name, sizeof INFO[t].name, "%s", name);
    if (!strncmp(path, "zones:", 6))
        return zones_load(t);
    if (!fd_host_file(path, file, sizeof file) || !(text = read_text(file, 8L << 20))) {
        INFO[t].state = MU_FAILED, INFO[t].serial++;
        snprintf(INFO[t].why, sizeof INFO[t].why, "The file %.40s could not be read", base);
        return 0;
    }
    snprintf(ic.dir, sizeof ic.dir, "%s", file);
    if (strrchr(ic.dir, '/')) *strrchr(ic.dir, '/') = 0;
    else snprintf(ic.dir, sizeof ic.dir, ".");
    in = inst_read(name, text, dot && !strcasecmp(dot, ".dspreset"), inc_file, &ic, why, sizeof why);
    free(text);
    if (!in) {
        INFO[t].state = MU_FAILED, INFO[t].serial++;
        snprintf(INFO[t].why, sizeof INFO[t].why, "%s", why);
        return 0;
    }
    INFO[t].nreg = in->nreg, INFO[t].nsmp = in->nsmp;
    for (i = 0; i < in->nreg; i++) {                    /* a loop must be in memory whole: how far each recording is kept */
        const mu_reg *r = &in->reg[i];
        mu_smp *s = &in->smp[r->smp];
        if (!r->dead && (r->loop == LOOP_CONT || r->loop == LOOP_SUS || r->loop == LOOP_UNSET) && r->le > s->need && r->le < (uint32_t)FD_SR * 60)
            s->need = r->le;
    }
    for (i = 0; i < in->nsmp; i++) {
        mu_smp *s = &in->smp[i];
        char rel[420], dir[420];
        int found = 0;
        snprintf(rel, sizeof rel, "%s", s->file);
        snprintf(dir, sizeof dir, "%s", ic.dir);
        for (k = 0; k < 3 && !found; k++) {             /* beside the instrument's file; failing that, from the folders above it */
            char *up;
            found = find_ci(dir, rel, s->file, sizeof s->file);
            if (!(up = strrchr(dir, '/')) || up == dir)
                break;
            *up = 0;
        }
        if (found && smp_open(s)) {
            if (s->hasloop && s->le > s->need && s->le < (uint32_t)FD_SR * 60)
                s->need = s->le;
            s->ok = (uint8_t)smp_head(s);
        }
        INFO[t].done = i + 1;
        if ((i & 7) == 7)
            feed();                                     /* the voices playing meanwhile are not left waiting */
    }
    inst_settle(in);
    if (in->info.missing >= in->nsmp) {
        INFO[t].state = MU_FAILED, INFO[t].serial++;
        snprintf(INFO[t].why, sizeof INFO[t].why, "None of its recordings could be found");
        inst_free(in);
        return 0;
    }
    mu_retire(inst_swap(t, in));
    return 1;
}
void mu_drop(int t) { mu_retire(inst_swap(t & (FD_NT - 1), 0)); }
/* What each track should hold is read off the project, so that whatever changed it (a command, undo, another project
 * opened, a track copied) is followed the same way: a MULTI's instrument is the file its track names; any other
 * track holds none. */
void mu_follow(void)
{
    static char has[FD_NT][sizeof P.t[0].slot[0].path];
    int t;
    for (t = 0; t < FD_NT; t++) {
        const fd_track *k = &P.t[t];
        const char *w = k->type == TY_SYNTH && k->engine == EN_MULTI && mu_is_file(k->slot[0].path) ? k->slot[0].path : "";
        char zs[24];
        if (k->type == TY_SYNTH && k->engine == EN_ZONES && k->nzone)  /* ZONES: its sounds, by their mark */
            snprintf(zs, sizeof zs, "zones:%08x", mu_zones_sig(t)), w = zs;
        if (strcmp(w, has[t])) {
            snprintf(has[t], sizeof has[t], "%s", w);
            mu_ask(t, w);
        }
    }
}
void mu_ask(int t, const char *path)
{
    t &= FD_NT - 1;
    snprintf(ASK[t], sizeof ASK[t], "%s", path ? path : "");
    INFO[t].state = path && path[0] ? MU_LOADING : MU_NONE;
    __atomic_add_fetch(&ASKN[t], 1, __ATOMIC_RELEASE);
}
int mu_service(void)
{
    int t, did = 0;
    for (t = 0; t < FD_NT; t++) {
        const uint32_t n = LD(ASKN[t]);
        if (n != ASKD[t]) {
            char path[420];
            snprintf(path, sizeof path, "%s", ASK[t]);
            if (LD(ASKN[t]) != n)                       /* it was asked again while this was read: next time round */
                continue;
            ASKD[t] = n;
            mu_load(t, path);
            did = 1;
        }
    }
    did |= feed();
    reap();
    return did;
}
#endif
