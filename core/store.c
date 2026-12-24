/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
#define _GNU_SOURCE
/* The project on disk: one plain JSON file, project.json, in the data folder (docs/ARCHITECTURE.md 5). Written under
 * a temporary name and moved into place.
 *
 * Format 2 ("feverdream":2, docs/M0-AUDIT.md 14). A track's devices are a list, each with its instance id, where it
 * sits (role and place), its type and that type's version, whether it is on, and its values by parameter id: an id
 * missing from a file takes its default, one this version does not know is dropped. A device whose type this
 * version does not know is kept as the text it was read as and written back unchanged (the attic). A lock is
 * [step, instance id, parameter id, value].
 * Format 1 kept a track's devices as fixed fields and a lock as [step, parameter, value]; it is still read, and
 * turned into format 2 on the way in (migrate_v1).
 * Format 3 ("feverdream":3, docs/M0-AUDIT.md 17) has two returns, each holding one effect, where formats 1 and 2 had
 * three fixed ones; a track has two sends, and says where its sound and its notes go ("out", "evto"). An older file's
 * third send becomes a chorus on that track (migrate_returns).
 * Format 4 ("feverdream":4) is format 3 whose DELAY, REVERB and CHORUS are DRY/WET ("dw":1, docs/M0-AUDIT.md 233): read
 * as 3. A build from before it refuses the file, and so cannot write it back as one to be brought over again.
 * Format 5 ("feverdream":5, docs/ARRANGER-STRIPS-SPEC.md, docs/M0-AUDIT.md 515) is format 4 with the strips' timelines: return A's, return B's and the
 * master's items, lanes and their view, in "stl" ({"items", "aview", "alane"} each, as a track's), and their own clips in "sclips" at places 16 to
 * 79, as a track's. A format 4 file is read as before, its strips with empty timelines. A timeline's lanes are "alanes", "alfold" and "apts"
 * (516); which tracks and strips follow their arrangement, "afol" (517: a format 4 file, every one); knob moves into the lanes, "rlanes" (518).
 * Format 6 ("feverdream":6, docs/BETA19-SPEC.md 4, docs/M0-AUDIT.md 531) is format 5 whose clips' loops may start on any step: a clip's "lo", the
 * loop's step on its first page, written only when not 0. A format 5 file reads as lo 0 and plays as before. A build from before it refuses the file. */
/* FD_NO_FS: built where there are no files (the page's WebAssembly): the folder, the sample list and the autosave are
 * left out. The project as text in memory (st_to_text, st_from_text) is in every build: it is what a client is sent. */
#ifndef FD_NO_FS
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "badrec.h"
#include "cmd.h"
#include "core.h"
#include "elasti_fx.h"
#include "quartet.h"
#include "tone.h"

#ifndef FD_NO_FS
static char g_dir[260];
static uint32_t g_dirty_at;
static int g_dirty;

static char g_open[64] = "default";                     /* the open project's folder under projects/ */
const char *st_project_name(void) { return g_open; }
/* a project's folder is named with letters, figures, the underscore and the dash and nothing else: no way up or out */
int st_project_named(const char *name)
{
    int i;
    if (!name || !name[0] || strlen(name) > 40)
        return 0;
    for (i = 0; name[i]; i++)
        if (!((name[i] >= 'A' && name[i] <= 'Z') || (name[i] >= 'a' && name[i] <= 'z') || (name[i] >= '0' && name[i] <= '9') || name[i] == '_' || name[i] == '-'))
            return 0;
    return 1;
}

void st_set_dir(const char *dir)
{
    char p[340];
    snprintf(g_dir, sizeof g_dir, "%s", dir ? dir : "");
    if (!g_dir[0])
        return;
    mkdir(g_dir, 0755);
    snprintf(p, sizeof p, "%s/samples", g_dir);         /* sounds to choose from: sources, pointed at, shared by every project */
    mkdir(p, 0755);
    /* The project is a folder of its own, holding everything that is only its: project.json and sounds/
     * (core/sounds.c). A list of projects is a folder each beside it (docs/M0-AUDIT.md 45). The one that was open
     * is named in projects/.open; without that file, or with its folder gone, it is "default". */
    snprintf(p, sizeof p, "%s/projects", g_dir);
    mkdir(p, 0755);
    {
        char name[64] = "";
        struct stat st;
        FILE *f;
        snprintf(p, sizeof p, "%s/projects/.open", g_dir);
        if ((f = fopen(p, "r"))) {
            if (fgets(name, sizeof name, f))
                name[strcspn(name, "\r\n")] = 0;
            fclose(f);
        }
        snprintf(p, sizeof p, "%s/projects/%s", g_dir, name);
        if (!st_project_named(name) || stat(p, &st) != 0 || !S_ISDIR(st.st_mode))
            snprintf(name, sizeof name, "default");
        snprintf(g_open, sizeof g_open, "%s", name);
    }
    snprintf(p, sizeof p, "%s/projects/%s", g_dir, g_open);
    so_set_dir(p);
}

void st_mark(void)
{
    g_dirty = 1;
    if (!fd_cmd_busy()) {                               /* changed past the command layer: clients take it all again */
        m_ids_fix(&P);                                  /* and a device it made has no id yet */
        fd_touch_all();
    }
}

int st_dirty(uint32_t now)                              /* 1: save now. Three seconds after the last change */
{
    if (g_dirty == 1)
        g_dirty = 2, g_dirty_at = now;
    if (g_dirty == 2 && now - g_dirty_at >= 3000u) {
        g_dirty = 0;
        return 1;
    }
    return 0;
}

#endif

/* ------------------------------------------------------------------ writing */
static int g_midi_old;          /* the file being read is from before MIDI From and Monitor for notes (no "midi": 2) */
static void wstr(FILE *f, const char *s)
{
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\')
            fputc('\\', f);
        if ((unsigned char)*s >= 32)
            fputc(*s, f);
    }
    fputc('"', f);
}

/* one device: {"id":..,"role":..,"at":..,"type":..,"ver":..,"on":..,"p":{"<parameter id>":value,..}}
 * k: the track it is on, for a kit's pad or a pad's further layer (docs/M0-AUDIT.md 82), else 0. A layer says whose it
 * is ("pad"); its place among the pad's layers is its place in the file. A pad's device or a layer says its own
 * layer values ("lay": level, the range's two ends, chance, muted, soloed) when they are not a new one's, so a file
 * of a kit without layers is as it always was */
/* ZONES' zones (docs/DEVICES-PLAN.md 4), each after a comma: "zones":[{"path":..,"z":[its fifteen numbers]},..],
 * "groups":[[trigger, xfade, release fade],.. eight] */
static void write_zones(FILE *f, const fd_track *k)
{
    int i, j;
    fprintf(f, ",\"zones\":[");
    for (i = 0; i < k->nzone && i < FD_NZONE; i++) {
        fprintf(f, "%s{\"path\":", i ? "," : "");
        wstr(f, k->slot[i].path);
        fprintf(f, ",\"z\":[");
        for (j = 0; j < ZF_N; j++)
            fprintf(f, j >= ZF_START ? "%s%.7g" : "%s%.4g", j ? "," : "", (double)k->zone[i][j]);       /* (START, END and the loop to the frame of a 6 s sound) */
        fprintf(f, "]}");
    }
    fprintf(f, "],\"groups\":[");
    for (i = 0; i < FD_NZGRP; i++)
        fprintf(f, "%s[%d,%.4f,%.4f]", i ? "," : "", (int)k->zgrp[i][ZG_TRIG], (double)k->zgrp[i][ZG_XFADE], (double)k->zgrp[i][ZG_RFADE]);
    fprintf(f, "],\"zsel\":%d", k->zsel);
}
/* QUARTET's sequences (docs/DEVICES-PLAN.md 9.12), after a comma, where it has any: "qseq":[twelve strings], each its
 * steps as hex, six bytes a step (four notes, velocity, meta: core.h's fd_qstep) */
static void write_qseq(FILE *f, const fd_track *k)
{
    static const char HX[] = "0123456789abcdef";
    int i, j, any = 0;
    for (i = 0; i < FD_QSEQ; i++)
        any |= k->qlen[i] > 0;
    if (!any)
        return;
    fprintf(f, ",\"qseq\":[");
    for (i = 0; i < FD_QSEQ; i++) {
        const uint8_t *b = (const uint8_t *)k->qs[i];
        const int n = (k->qlen[i] > FD_QSTEP ? FD_QSTEP : k->qlen[i]) * (int)sizeof(fd_qstep);
        fprintf(f, "%s\"", i ? "," : "");
        for (j = 0; j < n; j++)
            fputc(HX[b[j] >> 4], f), fputc(HX[b[j] & 15], f);
        fputc('"', f);
    }
    fputc(']', f);
}
static void write_dev(FILE *f, const fd_inst *in, const char *path, int preset, const fd_track *k)
{
    static const char *const ROLE[] = { "seq", "src", "pad", "ins", "mix", "fx", "strip", "layer", "midi", "mod", "sfx", "smix", "smod" };
    const fd_dev *d = in->ty->dev;
    int j, first = 1;
    fprintf(f, "{\"id\":%u,\"role\":\"%s\",\"at\":%d,\"type\":%d,\"ver\":%u,\"on\":%d", (unsigned)in->id, ROLE[in->role], in->at,
            in->ty->type, (unsigned)r_ver(in->ty), in->on);     /* (one from outside: the version it says it is, device.h) */
    if (r_uid(in->ty)) {                                /* a device from outside: its number is this run's only; this is what it is called */
        fprintf(f, ",\"uid\":\"%s\",\"name\":", r_uid(in->ty));
        wstr(f, d->name);                               /* (and its name, for the label a project opened without it shows: st_missing) */
    }
    if (preset >= 0)
        fprintf(f, ",\"preset\":%d", preset);
    if (path) {
        fprintf(f, ",\"path\":");
        wstr(f, path);
    }
    if (k && (in->role == RL_PAD || in->role == RL_LAY)) {
        const float *l = k->slot[in->at & (FD_NSLOT - 1)].lay;
        if (in->role == RL_LAY)
            fprintf(f, ",\"pad\":%d", m_slot_pad(k, in->at));
        if (l[LA_LEVEL] != FD_LAY_UNITY || l[LA_LO] != 0 || l[LA_HI] != 1 || l[LA_CHANCE] != 1 || l[LA_MUTE] != 0 || l[LA_SOLO] != 0)
            fprintf(f, ",\"lay\":[%.4f,%.4f,%.4f,%.4f,%d,%d]", (double)l[LA_LEVEL], (double)l[LA_LO], (double)l[LA_HI], (double)l[LA_CHANCE], l[LA_MUTE] > 0.5f, l[LA_SOLO] > 0.5f);
        if (l[LA_AFTER] > 0)                            /* (a value of its own in the file: an older build reads the six and passes this over) */
            fprintf(f, ",\"after\":%.4f", (double)l[LA_AFTER]);
    }
    if (in->p && d->npar) {
        fprintf(f, ",\"p\":{");
        for (j = 0; j < d->npar; j++)
            if (d->par[j].id < in->np)
                fprintf(f, "%s\"%d\":%.4f", first ? "" : ",", d->par[j].id, (double)in->p[d->par[j].id]), first = 0;
        fprintf(f, "}");
    }
    if (k && in->role == RL_SRC && k->type == TY_SYNTH && k->engine == EN_ZONES)
        write_zones(f, k);
    if (k && in->role == RL_SRC && k->type == TY_SYNTH && k->engine == EN_QUARTET)
        write_qseq(f, k);
    if (in->blob && in->ty->blob) {                     /* a MIDI effect's numbers beside its values (docs/DEVICES-PLAN.md 1.1.2), to the last that is not 0 */
        int last = -1;
        for (j = 0; j < in->ty->blob && j < FD_MBLOB; j++)
            if (in->blob[j])
                last = j;
        fprintf(f, ",\"blob\":[");
        for (j = 0; j <= last; j++)
            fprintf(f, "%s%d", j ? "," : "", in->blob[j]);
        fprintf(f, "]");
    }
    fprintf(f, "}");
}
/* what was kept of a track's devices this version does not know (t 255: the project's), each after a comma */
static void write_attic(FILE *f, const fd_project *p, int t)
{
    int at = 0;
    while (at + 3 <= p->nattic) {
        const int who = (uint8_t)p->attic[at], len = (uint8_t)p->attic[at + 1] | (uint8_t)p->attic[at + 2] << 8;
        if (at + 3 + len > p->nattic)
            break;
        if (who == t) {
            fputc(',', f), fputc('\n', f);
            fwrite(p->attic + at + 3, 1, (size_t)len, f);
        }
        at += 3 + len;
    }
}

/* the project's own values: everything before its tracks, without the braces */
static void write_clip(FILE *f, const fd_clip *q, int c);
/* a shape's eight values in their order (core.h, SH_*): START and END in semitones, a decimal where they have one */
static void write_shape(FILE *f, const fd_shape *s)
{
    float v[SH_N];
    int i;
    m_sh_read(s, v);
    for (i = 0; i < SH_N; i++)
        fprintf(f, (i == SH_START || i == SH_END) && (i == SH_START ? s->a : s->b) % 10 ? "%s%.1f" : "%s%.0f", i ? "," : "", (double)v[i]);
}
static void write_maps(FILE *f, const fd_project *p, int t, int kit);
/* a timeline's items, its lanes and whether they are folded, each ending in a comma; then its lanes' points, if any, ending in a comma: a track's,
 * or a strip's (515). Its lanes (516): device id (0: the mixer), value id, shown, height; a point: sixteenth, lane, value */
static void write_pts(FILE *f, const fd_tline *k)
{
    int i;
    fprintf(f, "\"alanes\":[");
    for (i = 0; i < k->nal; i++)
        fprintf(f, "%s%u,%d,%d,%d", i ? "," : "", (unsigned)k->al[i].inst, k->al[i].param, k->al[i].show, k->al[i].h);
    fprintf(f, "],\"alfold\":%d,", k->alfold);
    if (k->ah)                                          /* its row's height, where it is not small (550): an older engine passes over it */
        fprintf(f, "\"ah\":%d,", k->ah);
    fprintf(f, "\"apts\":[");
    for (i = 0; i < k->napt; i++)
        fprintf(f, "%s%d,%d,%.4f", i ? "," : "", k->apt[i].pos, k->apt[i].lane, (double)k->apt[i].v);
    fprintf(f, "]");
}
static void write_tl(FILE *f, const fd_tline *k)
{
    int i;
    fprintf(f, "\"items\":[");                         /* the arrangement: sixteenth, sixteenths, clip, sixteenths into the clip, for each item */
    for (i = 0; i < k->na; i++)
        fprintf(f, "%s%u,%d,%d,%d", i ? "," : "", (unsigned)k->arr[i].at, k->arr[i].len, k->arr[i].clip, k->arr[i].off);
    fprintf(f, "],");
    write_pts(f, k);
    fprintf(f, ",");
}
static int tl_blank(const fd_tline *k) { return !k->na && !k->napt && !k->nal && !k->alfold && !k->ah; }      /* nothing on it, no lane, unfolded, its row small */
static void write_head(FILE *f, const fd_project *p)
{
    fd_inst in[FD_NPINST];                              /* the returns' first places, the master, the strips' further places (227) and their modulators (285) */
    const int n = r_list((fd_project *)p, -1, in, FD_NPINST);
    int i;
    fprintf(f, "\"feverdream\":6,\"name\":");
    wstr(f, p->name);
    if (p->col)
        fprintf(f, ",\"col\":%d", p->col & 15);
    fprintf(f, ",\"midi\":2,\"ctlch\":%d", p->ctlch ? p->ctlch : 16);     /* (MIDI From and Monitor for notes, as Live's: a file without it is read as before) */
    fprintf(f, ",\"bpm\":%.2f,\"master\":%.4f,\"root\":%d,\"scale\":%d,\"metro\":%d,\"launch\":%d,\"agrid\":[%d,%d],\"arm\":%d,\"speech\":%d,\"trk\":%d,\"loop\":[%u,%u],\"nextid\":%u,\n\"devices\":[", (double)p->bpm,
            (double)p->master, p->root, p->scale, p->metro, p->launch, p->agrid, p->azoom, p->arm, p->speech, p->trk, (unsigned)p->loop_a, (unsigned)p->loop_n, (unsigned)p->next_id);
    for (i = 0; i < n; i++) {
        fprintf(f, "%s\n", i ? "," : "");
        write_dev(f, &in[i], 0, -1, 0);
    }
    write_attic(f, p, 255);
    fprintf(f, "]");
    if (p->rlv[0] != 0.8f || p->rlv[1] != 0.8f || p->rpn[0] != 0.5f || p->rpn[1] != 0.5f || p->rmute || p->rnone)     /* the returns' level, pan, mute, an empty first place (docs/M0-AUDIT.md 227): a file without it is at unity */
        fprintf(f, ",\n\"strips\":[%.4f,%.4f,%.4f,%.4f,%d,%d]", (double)p->rlv[0], (double)p->rlv[1], (double)p->rpn[0], (double)p->rpn[1], p->rmute & 3, p->rnone & 3);
    fprintf(f, ",\n\"dw\":1,\"afol\":%d,\"rlanes\":%d", p->afol & FD_AFOL_ALL, p->rlanes != 0);
    if (p->tsec)                                        /* TIME in seconds (610): a file without it reads in bars and beats */
        fprintf(f, ",\"tsec\":1");     /* (rlanes: knob moves into the lanes, 518) */     /* (which follow their arrangement, a bit each, 8 + s a strip: 517) */                      /* DELAY, REVERB and CHORUS's DRY/WET, the returns' places alike: brought over (233) */
    {   /* the strips' clips, where any was edited or chosen (docs/M0-AUDIT.md 230); in the head, so a change of them reaches a page's copy (237): a project without them writes the same file as before */
        int s2, any = 0, c;
        for (s2 = 0; s2 < 3; s2++)
            for (c = 0; c < FD_NCA; c++)                /* (its timeline's own clips too, 16 to 79: 515) */
                any |= p->sclip[s2][c].used || p->ssel[s2];
        if (any) {
            fprintf(f, ",\n\"sclips\":[");
            for (s2 = 0; s2 < 3; s2++) {
                int first = 1;
                fprintf(f, "%s[", s2 ? "," : "");
                for (c = 0; c < FD_NCA; c++)
                    if (p->sclip[s2][c].used) {
                        fprintf(f, "%s\n", first ? "" : ",");
                        write_clip(f, &p->sclip[s2][c], c);
                        first = 0;
                    }
                fprintf(f, "]");
            }
            fprintf(f, "],\n\"ssel\":[%d,%d,%d]", p->ssel[0], p->ssel[1], p->ssel[2]);
        }
    }
    if (!tl_blank(&p->stl[0]) || !tl_blank(&p->stl[1]) || !tl_blank(&p->stl[2])) {     /* the strips' timelines, as a track's (515): where any has something */
        int s2;
        fprintf(f, ",\n\"stl\":[");
        for (s2 = 0; s2 < 3; s2++) {
            fprintf(f, "%s{", s2 ? "," : "");
            write_tl(f, &p->stl[s2]);
            fprintf(f, "\"s\":%d}", s2);
        }
        fprintf(f, "]");
    }
    {   /* the strips' macros and mappings (part 37; 248), where any strip has a mapping, a macro moved or named: a project without them writes the same file as before */
        int s2, i2, any = 0;
        for (s2 = 0; s2 < 3; s2++) {
            const fd_mm *m = &p->sxm[s2];
            any |= m->nmap > 0 || m->nmac != 8;
            for (i2 = 0; i2 < FD_NMAC; i2++)
                any |= m->mac[i2] != 0 || m->macname[i2][0];
        }
        if (any) {
            fprintf(f, ",\n\"smm\":[");
            for (s2 = 0; s2 < 3; s2++) {
                fprintf(f, "%s{", s2 ? "," : "");
                write_maps(f, p, FD_NT + s2, 0);
                fprintf(f, "\"s\":%d}", s2);
            }
            fprintf(f, "]");
        }
    }
    fprintf(f, ",\n\"scenes\":[");
    for (i = 0; i < FD_NC; i++) {
        fprintf(f, "%s", i ? "," : "");
        wstr(f, p->scene[i]);
    }
    fprintf(f, "]");
}

/* A kit's macros and a track's mappings (docs/M0-AUDIT.md 80), each ending in a comma: how many macros, where each
 * stands, their names where any has one; and a mapping as seven numbers: its device's id, the value, the layer, the
 * source, its flags, and its two numbers. A file without them is as it always was. In a kit's own text (kit) a
 * mapping names its device by where it sits instead, since a kit loaded is new devices: eight numbers, the first two
 * what it is (0 a pad's device, 1 its routing, 2 an effect) and its place */
/* kit: 0 a project's track; 1 a kit with the track's effects (a chain); 2 a kit alone, whose maps into effects stay behind */
static void write_maps(FILE *f, const fd_project *p, int t, int kit)     /* t: a track, or FD_NT + s a strip (248) */
{
    const fd_mm *k = m_mm((fd_project *)p, t);
    int i, any = 0, first = 1;
    if (t >= FD_NT || p->t[t].type != TY_EMPTY) {       /* every track's macros (docs/DEVICES-PLAN.md 1.3), and a strip's */
        fprintf(f, "\"nmac\":%d,\"mac\":[", k->nmac);
        for (i = 0; i < k->nmac && i < FD_NMAC; i++)
            fprintf(f, "%s%.4f", i ? "," : "", (double)k->mac[i]), any |= k->macname[i][0];
        fprintf(f, "],");
        if (any) {
            fprintf(f, "\"macn\":[");
            for (i = 0; i < k->nmac && i < FD_NMAC; i++)
                fprintf(f, "%s", i ? "," : ""), wstr(f, k->macname[i]);
            fprintf(f, "],");
        }
    }
    if (!k->nmap)
        return;
    fprintf(f, "\"maps\":[");
    for (i = 0; i < k->nmap; i++) {
        const fd_map *m = &k->map[i];
        if (kit) {
            fd_inst in;
            const int rack = kit == 1 || kit == 3;      /* a rack (docs/DEVICES-PLAN.md 1.3) holds its MIDI effects, modulators and mix: what they move and what moves them goes along */
            if (m->layer == ML_MOD && !rack)            /* a modulator's: a kit's text holds no modulators for it to name */
                continue;
            if (!r_find((fd_project *)p, t, m->inst, &in) || (in.role != RL_PAD && in.role != RL_STRIP && in.role != RL_INS && in.role != RL_LAY && in.role != RL_SRC
                                                              && (!rack || (in.role != RL_MFX && in.role != RL_MOD && in.role != RL_MIX))) || (kit == 2 && in.role == RL_INS)
                || (kit == 3 && in.role != RL_INS && in.role != RL_MOD))
                continue;                               /* (a synth's chain: 0 is its instrument, docs/M0-AUDIT.md 139; an effects rack: what reaches its effects and modulators, 281) */
            fprintf(f, "%s[%d,%d,", first ? "" : ",", in.role == RL_PAD || in.role == RL_SRC ? 0 : in.role == RL_STRIP ? 1 : in.role == RL_LAY ? 3 : in.role == RL_MFX ? 4 : in.role == RL_MOD ? 5 : in.role == RL_MIX ? 6 : 2,
                    in.role == RL_SRC || in.role == RL_MIX ? 0 : in.at);
        } else
            fprintf(f, "%s[%u,", first ? "" : ",", (unsigned)m->inst);
        fprintf(f, "%d,%d,%d,%d,%.4f,%.4f]", m->param, m->layer, m->src, m->flags, (double)m->a, (double)m->b), first = 0;
    }
    fprintf(f, "],");
}

/* a track without its clips, without the braces */
static void write_track(FILE *f, const fd_project *p, int t)
{
    const fd_track *k = &p->t[t];
    fd_inst in[FD_NINST];
    const int n = r_list((fd_project *)p, t, in, FD_NINST), radio = k->type == TY_SYNTH && k->engine == EN_BADREC;
    int i, kept = 0;
    fprintf(f, "\"type\":%d,\"name\":", k->type);
    wstr(f, k->name);
    if (m_track_colour_of(k, t) != t)                   /* its colour, where it is not its number's (548): a file without it is as it always was, and an older engine passes over it */
        fprintf(f, ",\"col\":%d", m_track_colour_of(k, t));
    if (k->dname[0]) {                                  /* (a file without it is as it always was) */
        fprintf(f, ",\"dname\":");
        wstr(f, k->dname);
    }
    if (k->ssrc)                                        /* (a track that follows the project's scale writes nothing: older files stay as they were) */
        fprintf(f, ",\"ssrc\":%d,\"sroot\":%d,\"sscale\":%d", k->ssrc, k->sroot, k->sscale);
    fprintf(f, ",\"layout\":%d,\"oct\":%d,\"mute\":%d,\"solo\":%d,\"pad\":%d,\"clip\":%d,\"dev\":%d,\"out\":%d,\"evto\":%d,", k->layout, k->oct, k->mute, k->solo, k->pad_sel, k->clip_sel, k->dev_sel,
            k->nomst ? m_route_first(k->outs) : 0, m_route_first(k->evs));    /* (the first of each, for files read by an older engine) */
    if (k->bend || k->brange != 2)                      /* its pads' bend column and how far it bends, where they are not as a new track has them (793) */
        fprintf(f, "\"bend\":%d,\"brange\":%d,", k->bend, k->brange);
    if (k->outs || k->evs)                              /* where its sound and notes go, a bit a track (docs/M0-AUDIT.md 136) */
        fprintf(f, "\"outs\":%u,\"nomst\":%d,\"evs\":%u,", (unsigned)k->outs, k->nomst, (unsigned)k->evs);
    if (k->pmute || k->psolo)                           /* a kit's pads muted and soloed, a bit a pad: a file without them is as it always was */
        fprintf(f, "\"pmute\":%u,\"psolo\":%u,", (unsigned)k->pmute, (unsigned)k->psolo);
    if (k->lay_sel)                                     /* which of the chosen pad's layers is shown, when not its first */
        fprintf(f, "\"laysel\":%d,", k->lay_sel);
    write_maps(f, p, t, 0);
    if (k->mo || k->mi || k->ain)                       /* its routes to and from outside, where it has any: a file without them is as it always was */
        fprintf(f, "\"mo\":%d,\"mi\":%d,\"ain\":%d,", k->mo, k->mi, k->ain);
    if (k->mfrom[0])                                    /* MIDI From's source and MIDI To's device, by name, where one is chosen */
        fprintf(f, "\"mfrom\":"), wstr(f, k->mfrom), fprintf(f, ",");
    if (k->mto[0])
        fprintf(f, "\"mto\":"), wstr(f, k->mto), fprintf(f, ",");
    if (k->afrom || k->mon)                             /* where its own input comes from and when it is heard (docs/M0-AUDIT.md 126) */
        fprintf(f, "\"afrom\":%d,\"mon\":%d,", k->afrom, k->mon);
    if (radio)                                          /* a BAD RECEPTION's kept sounds, where a station plays one (docs/M0-AUDIT.md 808): the others' places name nothing */
        for (i = 0; i < RX_NS; i++)
            kept |= k->sblob[RXB_KEPT + i] != 0;
    if (k->type == TY_AUDIO || kept || (k->type == TY_SYNTH && (k->engine == EN_ELASTI || k->engine == EN_WAVES))) {      /* an audio track's sixteen sounds, by place: its clips name them so. An ELASTICAT's sixteen too (docs/M0-AUDIT.md 110), and a WAVES' (its sounds made tables) */
        fprintf(f, "\"sounds\":[");
        for (i = 0; i < 16; i++)
            fprintf(f, "%s", i ? "," : ""), wstr(f, radio && (i >= RX_NS || !k->sblob[RXB_KEPT + i]) ? "" : k->slot[i].path);
        fprintf(f, "],");
        if (k->type == TY_SYNTH) {                      /* an ELASTICAT's slices moved by hand, where any is (docs/M0-AUDIT.md 116) */
            int any = 0;
            for (i = 0; i < FD_NCUT; i++)
                any |= k->cut[i] > 0;
            if (any) {
                fprintf(f, "\"cuts\":[");
                for (i = 0; i < FD_NCUT; i++)
                    fprintf(f, "%s%.5g", i ? "," : "", (double)k->cut[i]);
                fprintf(f, "],");
            }
        }
    }
    write_tl(f, &k->tl);
    if (m_sh_any(&k->defshape))
        fprintf(f, "\"defshape\":["), write_shape(f, &k->defshape), fprintf(f, "],");
    fprintf(f, "\"deftrig\":[%d,%d,%d,%d,%d,%d],\"deflen\":%d,\n\"devices\":[", k->deftrig.chance, k->deftrig.cond,
            k->deftrig.ratch, k->deftrig.func, k->deftrig.amt, k->deftrig.flags, k->deflen);
    for (i = 0; i < n; i++) {
        const fd_inst *q = &in[i];
        fprintf(f, "%s\n", i ? "," : "");
        write_dev(f, q, q->role == RL_PAD || q->role == RL_LAY ? k->slot[q->at].path : q->role == RL_SRC && (k->type == TY_SAMPLER || (k->type == TY_SYNTH && (k->engine == EN_MULTI || k->engine == EN_ELASTI))) ? k->slot[0].path : 0,
                  q->role == RL_SRC && k->type == TY_SYNTH ? k->preset : -1, k);
    }
    write_attic(f, p, t);
    fprintf(f, "]");
}

/* a clip, whole, with its place c */
static void write_clip(FILE *f, const fd_clip *q, int c)
{
    int i;
    {
        {
            {
                int s, n = 0;
                fprintf(f, "{\"name\":");
                wstr(f, q->name);
                fprintf(f, "%s\"i\":%d,\"speed\":%d,\"feel\":%d,\"dir\":%d,\"pages\":%d,\"la\":%d,\"len\":%d,", ",",
                        c, q->speed, q->feel, q->dir, q->pages, q->la, q->len);
                if (q->lo)                              /* the loop's step on its first page: written only when not 0 (format 6, 531) */
                    fprintf(f, "\"lo\":%d,", q->lo);
                fprintf(f, "\"mode\":%d,\"lat\":%d,\"fol\":%d,\"after\":%d,", q->mode, q->lat, q->fol, q->after);
                if (c >= FD_NC)                         /* an own clip: the session clip it was made from, 255 none (500) */
                    fprintf(f, "\"src\":%d,", q->src);      /* how it launches: always written, since a file without it is read as TOGGLE */
                for (i = 0; i < FD_NLANE; i++)
                    if (q->lane[i].len || q->lane[i].speed || q->lane[i].dir)
                        break;
                if (i < FD_NLANE) {                     /* a kit's lanes, when any goes its own way: length, rate, direction each */
                    fprintf(f, "\"lanes\":[");
                    for (i = 0; i < FD_NLANE; i++)
                        fprintf(f, "%s%d,%d,%d", i ? "," : "", q->lane[i].len, q->lane[i].speed, q->lane[i].dir);
                    fprintf(f, "],");
                }
                if (q->au)                              /* what an audio track plays of it: the sound's place and one, and the stretch */
                    fprintf(f, "\"au\":[%d,%.6g,%.6g],", q->au, (double)q->as, (double)q->ae);
                if (q->lpon) {                          /* LOOP's values of its own (574); a build before this one plays it by the track's */
                    fprintf(f, "\"lp\":[");
                    for (i = 0; i < LP_NP; i++)
                        fprintf(f, "%s%.6g", i ? "," : "", (double)q->lp[i]);
                    fprintf(f, "],");
                }
                if (q->tn || q->tseed) {                /* what TUMBLE plays of it: its seed, then the notes in the polygon */
                    fprintf(f, "\"tum\":[%d", q->tseed);
                    for (i = 0; i < q->tn; i++)
                        fprintf(f, ",%d", q->tp[i]);
                    fprintf(f, "],");
                }
                if (q->nf) {                            /* its live functions: kind, off, amount each */
                    fprintf(f, "\"fns\":[");
                    for (i = 0; i < q->nf; i++)
                        fprintf(f, "%s%d,%d,%d", i ? "," : "", q->fn[i].kind, q->fn[i].off, q->fn[i].amt);
                    fprintf(f, "],");
                }
                fprintf(f, "\"notes\":[");
                for (i = 0; i < q->nn; i++) {
                    fprintf(f, "%s[%d,%d,%d,%d,%d", i ? "," : "", q->n[i].step, q->n[i].micro, q->n[i].pitch, q->n[i].vel, q->n[i].len);
                    const fd_shape sh = m_shape_of(&q->n[i]);
                    if (m_sh_any(&sh) || q->n[i].nch != 100 - q->t[q->n[i].step].chance || q->n[i].cond != q->t[q->n[i].step].cond || q->n[i].nrt != q->t[q->n[i].step].ratch - 1)      /* its own chance, condition and ratchet (a kit's pad's under LANES), where they are not its step's: a note read without them takes its step's */
                        fprintf(f, ",%d,%d,%d", NOTE_CHANCE(&q->n[i]), q->n[i].cond, NOTE_RATCH(&q->n[i]));
                    if (m_sh_any(&sh))                  /* its shape after all eight of its own, so a version before 809 reads the note as it is and plays it plain */
                        fprintf(f, ","), write_shape(f, &sh);
                    fprintf(f, "]");
                }
                fprintf(f, "],\"trigs\":[");
                for (s = 0; s < FD_NS; s++) {
                    const fd_trig *g = &q->t[s];
                    if (g->chance == 100 && !g->cond && g->ratch == 1 && !g->func && g->amt == 1 && !g->flags)
                        continue;
                    fprintf(f, "%s[%d,%d,%d,%d,%d,%d,%d]", n++ ? "," : "", s, g->chance, g->cond, g->ratch, g->func, g->amt, g->flags);
                }
                for (s = 0, n = 0; s < FD_NS; s++) {    /* the ghost steps' own values: step, velocity, length, offset (0: none) */
                    const fd_trig *g = &q->t[s];
                    if (g->gvel || g->glen || g->gmicro)
                        fprintf(f, "%s[%d,%d,%d,%d]", n++ ? "," : "],\"ghosts\":[", s, g->gvel, g->glen, g->gmicro);
                }
                fprintf(f, "],\"locks\":[");
                for (i = 0; i < q->nl; i++)
                    fprintf(f, "%s[%d,%u,%d,%.4f]", i ? "," : "", q->l[i].step, (unsigned)q->l[i].inst, q->l[i].param, (double)q->l[i].v);
                fprintf(f, "]");
                if (q->nlm) {                           /* its lanes that play by themselves: device, value, way (core.h, LANE_*) */
                    fprintf(f, ",\"lmodes\":[");
                    for (i = 0; i < q->nlm && i < FD_NLM; i++)
                        fprintf(f, "%s[%u,%d,%d]", i ? "," : "", (unsigned)q->lm[i].inst, q->lm[i].param, q->lm[i].mode);
                    fprintf(f, "]");
                }
                fprintf(f, "}");
            }
        }
    }
}

static void write_json(FILE *f, const fd_project *p)
{
    int t, c;
    fprintf(f, "{");
    write_head(f, p);
    fprintf(f, ",\n\"tracks\":[");
    for (t = 0; t < FD_NT; t++) {
        int first = 1;
        fprintf(f, "%s\n{", t ? "," : "");
        write_track(f, p, t);
        fprintf(f, ",\n\"clips\":[");
        for (c = 0; c < FD_NCA; c++)
            if (p->t[t].clip[c].used) {
                fprintf(f, "%s\n", first ? "" : ",");
                write_clip(f, &p->t[t].clip[c], c);
                first = 0;
            }
        fprintf(f, "]}");
    }
    fprintf(f, "]");
    fprintf(f, "}\n");
}

/* What changed, as text for a client that holds the project already (cmd.h's fd_dirty): the pieces named, each whole,
 * in the file's own form. "project" is the project's own values; a track comes without its clips; a clip that is no
 * longer used comes as gone. With all set there are no pieces: the client is to take the whole project again. */
char *st_delta_text(const fd_project *p, const fd_dirty *d, uint32_t rev, size_t *n)
{
    char *b = 0;
    FILE *f = open_memstream(&b, n);
    int t, c, any;
    if (!f)
        return 0;
    fprintf(f, "{\"delta\":1,\"rev\":%u", (unsigned)rev);
    if (d->all)
        fprintf(f, ",\"all\":1");
    else {
        if (d->project) {
            fprintf(f, ",\n\"project\":{");
            write_head(f, p);
            fprintf(f, "}");
        }
        for (t = 0, any = 0; t < FD_NT; t++)
            if (d->track & (1u << t)) {
                fprintf(f, "%s\n{\"t\":%d,", any++ ? "," : ",\n\"tracks\":[", t);
                write_track(f, p, t);
                fprintf(f, "}");
            }
        if (any)
            fprintf(f, "]");
        for (t = 0, any = 0; t < FD_NT + 3; t++)       /* (a strip's at t FD_NT + s: 515) */
            if ((d->arr & (1u << t)) && !(t < FD_NT && (d->track & (1u << t)))) {
                const fd_tline *k = t < FD_NT ? &p->t[t].tl : &p->stl[t - FD_NT];
                int i;
                fprintf(f, "%s{\"t\":%d,\"items\":[", any++ ? "," : ",\n\"arrs\":[", t);
                for (i = 0; i < k->na; i++)
                    fprintf(f, "%s%u,%d,%d,%d", i ? "," : "", (unsigned)k->arr[i].at, k->arr[i].len, k->arr[i].clip, k->arr[i].off);
                fprintf(f, "],");
                write_pts(f, k);                        /* (its lanes, folded or not, and their points: 516) */
                fprintf(f, "}");
            }
        if (any)
            fprintf(f, "]");
        for (t = 0, any = 0; t < FD_NT; t++)
            for (c = 0; c < FD_NCA; c++)
                if (FD_DIRTY_HAS(*d, t, c)) {
                    fprintf(f, "%s\n{\"t\":%d,\"clip\":", any++ ? "," : ",\n\"clips\":[", t);
                    if (p->t[t].clip[c].used)
                        write_clip(f, &p->t[t].clip[c], c);
                    else
                        fprintf(f, "{\"i\":%d,\"gone\":1}", c);
                    fprintf(f, "}");
                }
        if (any)
            fprintf(f, "]");
    }
    fprintf(f, "}\n");
    if (fclose(f) != 0) {
        free(b);
        return 0;
    }
    return b;
}

#ifndef FD_NO_FS
/* The project to its file, so that losing power at any moment leaves a project that opens (docs/M0-AUDIT.md 32).
 * It is written beside the file and made to reach the disk before anything is renamed; the file that was there is
 * kept as project.json.bak, and only then does the new one take its name. Whatever the moment, one of the two is
 * whole: st_load reads the file, and the one before it if the file is missing or will not parse. */
#define FD_FORMAT 6                     /* what write_json writes */
static int g_text_fmt, g_file_fmt;      /* the format of the project last read; of the file the open project came from, 0: not known, or this build's own */
static int g_file_ok;                   /* the project's own file is whole: it was read, or written, in this run */
int st_save(const fd_project *p)
{
    char path[440], tmp[448], bak[448];
    FILE *f;
    int dir;
    if (!g_dir[0])
        return 0;
    snprintf(path, sizeof path, "%s/project.json", so_dir());
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    snprintf(bak, sizeof bak, "%s.bak", path);
    if (!(f = fopen(tmp, "w")))
        return 0;
    write_json(f, p);
    if (fflush(f) != 0 || fsync(fileno(f)) != 0) {      /* on the disk, not only handed to the system */
        fclose(f);
        return 0;
    }
    if (fclose(f) != 0)
        return 0;
    if (g_file_ok && g_file_fmt > 0 && g_file_fmt < FD_FORMAT) {       /* made by an earlier version: that file is kept, once, for going back to it (599) */
        char old[470];
        snprintf(old, sizeof old, "%s.format%d", path, g_file_fmt);
        if (access(old, F_OK) != 0 && link(path, old) == 0)
            fd_host_log("project: the file as the earlier version left it is kept beside it, as project.json.format and its number");
    }
    if (g_file_ok)
        rename(path, bak);                              /* the one before, if it is known to be whole: a spoiled file is not put over a good one */
    else if (access(path, F_OK) == 0) {                 /* a file that would not open, spoiled or made by a later version: put aside under a name of its own, not written over (596) */
        char aside[460];
        int i;
        for (i = 1; i < 100; i++) {
            snprintf(aside, sizeof aside, "%s.unread%d", path, i);
            if (access(aside, F_OK) != 0)
                break;
        }
        if (rename(path, aside) == 0)
            fd_host_log("project: the file that would not open is kept beside it, as project.json.unread");
    }
    if (rename(tmp, path) != 0)
        return 0;
    g_file_ok = 1, g_file_fmt = FD_FORMAT;
    if ((dir = open(so_dir(), O_RDONLY)) >= 0) {        /* and the two new names with it */
        fsync(dir);
        close(dir);
    }
    return 1;
}
#endif
/* the project as the text of its file, from malloc; n: its length */
char *st_to_text(const fd_project *p, size_t *n)
{
    char *b = 0;
    FILE *f = open_memstream(&b, n);
    if (!f)
        return 0;
    write_json(f, p);
    if (fclose(f) != 0) {
        free(b);
        return 0;
    }
    return b;
}

/* A preset's text (docs/M0-AUDIT.md 28): one device of track t, written as the project's file writes it, under a
 * name. place under 0: the track's instrument (a synth's, a sampler's, or on a kit the device in place `pad`: a pad's
 * own, or one of its further layers'); else the effect at that place, or FD_PLACE_MFX more: the MIDI effect at that place. From malloc. 0: there is nothing there to save */
char *st_preset_text(const fd_project *p, int t, int place, int pad, const char *name, size_t *n)
{
    const fd_track *k = &p->t[t < FD_NT ? t : 0];        /* (t FD_NT + s: a strip's effect at that place, as a track's effect is: 264) */
    fd_inst in[FD_NINST];
    const int cnt = r_list((fd_project *)p, t, in, FD_NINST);
    char *b = 0;
    FILE *f;
    int i;
    if (t >= FD_NT) {
        for (i = 0; i < cnt && !((in[i].role == RL_FX || in[i].role == RL_SFX) && place-- == 0); i++)
            ;
        if (i == cnt || !(f = open_memstream(&b, n)))
            return 0;
        fprintf(f, "{\"feverdream-preset\":1,\"dw\":1,\"name\":");
        wstr(f, name);
        fprintf(f, ",\"device\":");
        in[i].role = RL_INS, in[i].at = 0;              /* (an effect is the same device on a track or a strip: written as a track's) */
        write_dev(f, &in[i], 0, -1, 0);
        fprintf(f, "}");
        if (fclose(f) != 0) {
            free(b);
            return 0;
        }
        return b;
    }
    for (i = 0; i < cnt; i++) {
        const fd_inst *q = &in[i];
        if (place >= FD_PLACE_MOD ? q->role == RL_MOD && q->at == place - FD_PLACE_MOD : place >= FD_PLACE_MFX ? q->role == RL_MFX && q->at == place - FD_PLACE_MFX : place >= 0 ? q->role == RL_INS && q->at == place : k->type == TY_KIT ? (q->role == RL_PAD || q->role == RL_LAY) && q->at == pad : q->role == RL_SRC && k->type != TY_AUDIO)
            break;
    }
    if (i == cnt || !(f = open_memstream(&b, n)))
        return 0;
    fprintf(f, "{\"feverdream-preset\":1,\"dw\":1,\"name\":");     /* (dw: MIX is DRY/WET, 233) */
    wstr(f, name);
    fprintf(f, ",\"device\":");
    if (in[i].role == RL_LAY)                           /* (a layer's device kept by itself is a pad's device: it goes on any pad, or as any pad's layer) */
        in[i].role = RL_PAD, in[i].at = 0;
    write_dev(f, &in[i], in[i].role == RL_PAD ? k->slot[k->type == TY_KIT ? pad & (FD_NSLOT - 1) : 0].path : in[i].role == RL_SRC && (k->type == TY_SAMPLER || (k->type == TY_SYNTH && k->engine == EN_ELASTI)) ? k->slot[0].path : 0,
              in[i].role == RL_SRC && k->type == TY_SYNTH ? k->preset : -1, 0);
    if (in[i].role == RL_SRC && k->type == TY_SYNTH && k->engine == EN_ZONES)  /* ZONES': its zones, so a preset, a rack and a copy carry them (second reader 147) */
        write_zones(f, k);
    if (in[i].role == RL_SRC && k->type == TY_SYNTH && k->engine == EN_QUARTET)        /* QUARTET's sequences: "in the preset and the rack" (9.12) */
        write_qseq(f, k);
    if (in[i].role == RL_SRC && k->type == TY_SYNTH && k->engine == EN_ELASTI) {       /* an ELASTICAT's: all sixteen of its sounds, by place (docs/M0-AUDIT.md 111) */
        int s2;
        fprintf(f, ",\"pool\":[");
        for (s2 = 0; s2 < 16; s2++)
            fprintf(f, "%s", s2 ? "," : ""), wstr(f, k->slot[s2].path);
        fprintf(f, "]");
    }
    fprintf(f, "}");
    if (fclose(f) != 0) {
        free(b);
        return 0;
    }
    return b;
}
/* An effect's factory preset (devices.c, ECHO's CAT DELAY) as a preset's text, the same as one saved: FC_PRESET_LOAD
 * reads it as it reads a file */
char *st_fx_preset_text(int kind, int i, size_t *n)
{
    const fd_devtype *ty = r_type_ins(kind);
    float v[FD_INSP];
    fd_inst in;
    char *b = 0;
    FILE *f;
    if (!ty || !dev_fx_preset(kind, i, v, FD_INSP) || !(f = open_memstream(&b, n)))
        return 0;
    memset(&in, 0, sizeof in);
    in.ty = ty, in.role = RL_INS, in.on = 1, in.p = v, in.np = FD_INSP;
    fprintf(f, "{\"feverdream-preset\":1,\"dw\":1,\"name\":");     /* (dw: MIX is DRY/WET, 233) */
    wstr(f, dev_fx_preset_name(kind, i));
    fprintf(f, ",\"device\":");
    write_dev(f, &in, 0, -1, 0);
    fprintf(f, "}");
    if (fclose(f) != 0) {
        free(b);
        return 0;
    }
    return b;
}
/* A synth's chain (docs/M0-AUDIT.md 139): its instrument's preset, with the track's effects after it and what reaches
 * either, marked "chain". An engine that knows no chains reads it as the instrument's preset. 0: nothing to save */
static char *synth_chain_text(const fd_project *p, int t, const char *name, size_t *n)
{
    fd_inst in[FD_NINST];
    const int cnt = r_list((fd_project *)p, t, in, FD_NINST);
    size_t n0 = 0;
    char *head = st_preset_text(p, t, -1, 0, name, &n0), *b = 0;
    FILE *f;
    int i, first = 1;
    if (!head || n0 < 2 || head[n0 - 1] != '}' || !(f = open_memstream(&b, n))) {
        free(head);
        return 0;
    }
    fwrite(head, 1, n0 - 1, f);                         /* the preset as it is, without its closing brace */
    free(head);
    fprintf(f, ",\"chain\":1,\"rack\":1,\"devices\":[");          /* a rack: the chain with its MIDI effects, modulators and macros (docs/DEVICES-PLAN.md 1.3) */
    for (i = 0; i < cnt; i++)
        if (in[i].role == RL_INS || in[i].role == RL_MFX || in[i].role == RL_MOD) {
            fprintf(f, "%s\n", first ? "" : ","), first = 0;
            write_dev(f, &in[i], 0, -1, 0);
        }
    fprintf(f, "],");
    write_maps(f, p, t, 1);
    fprintf(f, "\"end\":1}");
    if (fclose(f) != 0) {
        free(b);
        return 0;
    }
    return b;
}
/* A kit's text: kit track t's pads with their layers and each pad's routing; with chain, the track's effects as well,
 * marked "chain" (docs/M0-AUDIT.md 138: a kit is the drum rack alone, as Live's is; a chain is the rack and what comes
 * after it). On a synth track, with chain, the synth's chain (139). 0: it is neither */
/* An effects rack (docs/M0-AUDIT.md 281): a track's rack's text, "chain":1,"rack":1, with no instrument and the mark "effects":1. It
 * holds the effects of track or strip t, in order, with their values, data and switches, and its macros, modulators and what
 * reaches its effects and modulators: never its instrument, MIDI effects or mix. A strip's is written as a track's */
/* A return's or the master's effects rack is written as a track of its effects alone, in a scratch project of its own (a
 * project is ten megabytes: making one took 12 to 25 ms on the Move, four to nine blocks). The host makes it ready before it
 * takes the lock (st_fx_rack_prep), copies the strip into it under the lock (st_fx_rack_take: a few kilobytes), and writes the
 * text after (st_fx_rack_from), so the sound never waits on it (BETA-18-REVIEW B4, 294) */
fd_project *st_fx_rack_prep(void)
{
    fd_project *tmp = malloc(sizeof *tmp);
    if (tmp) {
        m_project_init(tmp);
        m_track_init(&tmp->t[0], 0, TY_SYNTH);
    }
    return tmp;
}
void st_fx_rack_take(fd_project *tmp, const fd_project *p, int s) { m_sx_as_track((fd_project *)p, s % 3, &tmp->t[0]); }
static char *rack_text_of(const fd_project *q, int tt, const char *name, size_t *n);
char *st_fx_rack_from(fd_project *tmp, const char *name, size_t *n)
{
    char *b = tmp ? rack_text_of(tmp, 0, name, n) : 0;
    free(tmp);
    return b;
}
static char *fx_rack_text(const fd_project *p, int t, const char *name, size_t *n)
{
    fd_project *tmp;
    if (t < FD_NT)
        return rack_text_of(p, t, name, n);
    if (t >= FD_NT + 3 || !(tmp = st_fx_rack_prep()))   /* a return or the master: as a track of its effects alone */
        return 0;
    st_fx_rack_take(tmp, p, t - FD_NT);
    return st_fx_rack_from(tmp, name, n);
}
static char *rack_text_of(const fd_project *q, int tt, const char *name, size_t *n)
{
    fd_inst in[FD_NINST];
    char *b = 0;
    FILE *f;
    int i, cnt, first = 1;
    cnt = r_list((fd_project *)q, tt, in, FD_NINST);
    for (i = 0; i < cnt && in[i].role != RL_INS; i++)
        ;
    if (i == cnt || !(f = open_memstream(&b, n)))       /* (no effect: nothing to keep) */
        return 0;
    fprintf(f, "{\"feverdream-kit\":1,\"dw\":1,\"chain\":1,\"rack\":1,\"effects\":1,\"name\":");
    wstr(f, name);
    fprintf(f, ",\"devices\":[");
    for (i = 0; i < cnt; i++)
        if (in[i].role == RL_INS || in[i].role == RL_MOD) {
            fprintf(f, "%s\n", first ? "" : ","), first = 0;
            write_dev(f, &in[i], 0, -1, &q->t[tt]);
        }
    fprintf(f, "],");
    write_maps(f, q, tt, 3);
    fprintf(f, "\"end\":1}");
    if (fclose(f) != 0) {
        free(b);
        return 0;
    }
    return b;
}
char *st_kit_text(const fd_project *p, int t, const char *name, size_t *n, int chain)
{
    if (chain == 3)                                     /* 3: an effects rack, of a track or a strip (281) */
        return fx_rack_text(p, t, name, n);
    const fd_track *k = &p->t[t];
    fd_inst in[FD_NINST];
    const int cnt = r_list((fd_project *)p, t, in, FD_NINST);
    char *b = 0;
    FILE *f;
    int i, first = 1;
    if (k->type == TY_SYNTH && chain)
        return synth_chain_text(p, t, name, n);
    if (k->type != TY_KIT || !(f = open_memstream(&b, n)))
        return 0;
    fprintf(f, "{\"feverdream-kit\":1,\"dw\":1,%s\"name\":", chain ? "\"chain\":1,\"rack\":1," : "");     /* (dw: 233) */     /* (a chain is a rack since docs/DEVICES-PLAN.md 1.3) */
    wstr(f, name);
    fprintf(f, ",\"devices\":[");
    for (i = 0; i < cnt; i++) {
        const fd_inst *q = &in[i];
        if (q->role != RL_PAD && q->role != RL_STRIP && ((q->role != RL_INS && q->role != RL_MFX && q->role != RL_MOD) || !chain) && q->role != RL_LAY)
            continue;
        fprintf(f, "%s\n", first ? "" : ","), first = 0;
        write_dev(f, q, q->role == RL_PAD || q->role == RL_LAY ? k->slot[q->at].path : 0, -1, k);
    }
    fprintf(f, "],");
    write_maps(f, p, t, chain ? 1 : 2);                 /* its macros, and what they and its pads' own sources reach */
    fprintf(f, "\"end\":1}");
    if (fclose(f) != 0) {
        free(b);
        return 0;
    }
    return b;
}

/* ------------------------------------------------------------------ reading: a small JSON tree */
typedef struct jn { char type; const char *key; int klen; const char *str; int slen; double num; struct jn *child, *next; const char *raw; int rawlen; } jn;
static jn *g_pool;
static int g_np, g_cap;
static const char *g_p;

static jn *jnew(void) { return g_np < g_cap ? &g_pool[g_np++] : 0; }
static void ws(void) { while (*g_p == ' ' || *g_p == '\n' || *g_p == '\r' || *g_p == '\t') g_p++; }

static jn *jval(void)
{
    jn *n = jnew(), *last = 0;
    if (!n)
        return 0;
    memset(n, 0, sizeof *n);
    ws();
    n->raw = g_p;
    if (*g_p == '{' || *g_p == '[') {
        const char close = *g_p == '{' ? '}' : ']';
        n->type = *g_p++;
        for (;;) {
            jn *c;
            const char *key = 0;
            int klen = 0;
            ws();
            if (*g_p == close) { g_p++; break; }
            if (*g_p == ',') { g_p++; continue; }
            if (!*g_p)
                return 0;
            if (n->type == '{') {
                if (*g_p != '"')
                    return 0;
                key = ++g_p;
                while (*g_p && *g_p != '"') g_p++;
                klen = (int)(g_p - key);
                if (*g_p) g_p++;
                ws();
                if (*g_p == ':') g_p++;
            }
            if (!(c = jval()))
                return 0;
            c->key = key, c->klen = klen;
            if (last) last->next = c;
            else n->child = c;
            last = c;
        }
    } else if (*g_p == '"') {
        n->type = 's';
        n->str = ++g_p;
        while (*g_p && *g_p != '"') {
            if (*g_p == '\\' && g_p[1]) g_p++;
            g_p++;
        }
        n->slen = (int)(g_p - n->str);
        if (*g_p) g_p++;
    } else {
        char *end;
        n->type = 'n';
        n->num = strtod(g_p, &end);
        if (end == g_p) {                               /* true, false, null */
            while (*g_p >= 'a' && *g_p <= 'z') g_p++;
        } else
            g_p = end;
    }
    n->rawlen = (int)(g_p - n->raw);
    return n;
}

static const jn *jget(const jn *o, const char *key)
{
    const jn *c;
    const int l = (int)strlen(key);
    for (c = o ? o->child : 0; c; c = c->next)
        if (c->klen == l && !strncmp(c->key, key, (size_t)l))
            return c;
    return 0;
}

static double jnum(const jn *o, const char *key, double def)
{
    const jn *c = jget(o, key);
    return c && c->type == 'n' ? c->num : def;
}

static void jstr(const jn *o, const char *key, char *out, int cap)
{
    const jn *c = jget(o, key);
    int i, k = 0;
    if (!c || c->type != 's')
        return;
    for (i = 0; i < c->slen && k < cap - 1; i++) {
        if (c->str[i] == '\\' && i + 1 < c->slen)
            i++;
        out[k++] = c->str[i];
    }
    out[k] = 0;
}

static int jarr(const jn *a, double *out, int max)
{
    const jn *c;
    int n = 0;
    for (c = a ? a->child : 0; c && n < max; c = c->next)
        out[n++] = c->num;
    return n;
}

/* a shape's eight values from element c on: what is out of range is brought in, what is no number is as a plain note has it (809) */
static void read_shape(const jn *c, fd_shape *s)
{
    int i;
    memset(s, 0, sizeof *s);
    for (i = 0; i < SH_N && c; i++, c = c->next)
        m_sh_set(s, i, c->type == 'n' && __builtin_isfinite(c->num) ? (float)(c->num < -1e6 ? -1e6 : c->num > 1e6 ? 1e6 : c->num) : M_SHAPE_PLAIN[i]);
}

/* QUARTET's sequences read back (write_qseq): 1 where d has them; k's are all emptied first either way */
static int read_qseq(const jn *d, fd_track *k)
{
    const jn *a = jget(d, "qseq"), *c;
    int i = 0;
    memset(k->qlen, 0, sizeof k->qlen), memset(k->qs, 0, sizeof k->qs), k->qfresh = 0;
    if (!a || a->type != '[')
        return 0;
    for (c = a->child; c && i < FD_QSEQ; c = c->next, i++) {
        uint8_t *b = (uint8_t *)k->qs[i];
        const char *hx = c->type == 's' ? c->str : "";
        const int len = c->type == 's' ? c->slen : 0;
        int n = 0, j;
        for (j = 0; j + 1 < len && n < (int)(FD_QSTEP * sizeof(fd_qstep)); j += 2) {
            const int h = hx[j] <= '9' ? hx[j] - '0' : (hx[j] | 32) - 'a' + 10, l = hx[j + 1] <= '9' ? hx[j + 1] - '0' : (hx[j + 1] | 32) - 'a' + 10;
            if (h < 0 || h > 15 || l < 0 || l > 15)
                break;
            b[n++] = (uint8_t)(h << 4 | l);
        }
        k->qlen[i] = (uint16_t)(n / (int)sizeof(fd_qstep));
        for (j = 0; j < k->qlen[i]; j++) {              /* (a step read is held to what a step may be) */
            fd_qstep *s = &k->qs[i][j];
            int q;
            for (q = 0; q < 4; q++)
                s->n[q] = s->n[q] > 127 ? 127 : s->n[q];
            s->vel = s->vel < 1 ? 1 : s->vel > 127 ? 127 : s->vel;
        }
    }
    return 1;
}
/* ZONES' zones read back (write_zones) into a track that is ZONES already */
static void read_zones(const jn *d, fd_track *k)
{
    const jn *a = jget(d, "zones"), *g = jget(d, "groups"), *c;
    double v[ZF_N];
    int i = 0, j, n;
    for (c = a && a->type == '[' ? a->child : 0; c && i < FD_NZONE; c = c->next) {
        if (c->type != '{')
            continue;
        m_zone_default(k->zone[i], 60, 60, 60);
        n = jarr(jget(c, "z"), v, ZF_N);
        for (j = 0; j < n; j++)
            k->zone[i][j] = m_zone_clamp(j, (float)v[j]);
        if (k->zone[i][ZF_LO] > k->zone[i][ZF_HI]) {    /* a range read with its ends the wrong way round: put in order, as ZONE keeps them (review C7) */
            const float w = k->zone[i][ZF_LO];
            k->zone[i][ZF_LO] = k->zone[i][ZF_HI], k->zone[i][ZF_HI] = w;
        }
        if (k->zone[i][ZF_VLO] > k->zone[i][ZF_VHI]) {
            const float w = k->zone[i][ZF_VLO];
            k->zone[i][ZF_VLO] = k->zone[i][ZF_VHI], k->zone[i][ZF_VHI] = w;
        }
        memset(&k->slot[i], 0, sizeof k->slot[i]);
        jstr(c, "path", k->slot[i].path, sizeof k->slot[i].path);
        i++;
    }
    k->nzone = (uint8_t)i;
    for (c = g && g->type == '[' ? g->child : 0, i = 0; c && i < FD_NZGRP; c = c->next, i++) {
        n = jarr(c, v, ZG_N);
        k->zgrp[i][ZG_TRIG] = n > 0 && v[0] >= 0 && v[0] < ZT_N ? (float)(int)v[0] : 0;
        k->zgrp[i][ZG_XFADE] = n > 1 && v[1] > 0 ? (float)(v[1] > 1 ? 1 : v[1]) : 0;
        k->zgrp[i][ZG_RFADE] = n > 2 && v[2] > 0 ? (float)(v[2] > 10 ? 10 : v[2]) : 0;
    }
    j = (int)jnum(d, "zsel", 0);
    k->zsel = (uint8_t)(j < 0 || j >= k->nzone ? 0 : j);
}
static uint32_t g_top;                                  /* the highest device id the read has met, known kind or not */
static int g_fmt, g_notes;                              /* the format of the file being read; what was changed on the way in (st_notes) */
static float g_s3[FD_NT];                               /* an older file's sends to its third return, a track each */
int st_notes(void) { return g_notes; }
static int g_lost;                                      /* devices of unknown kinds the last read had no room to keep */
int st_lost(void) { return g_lost; }

static void attic_add(fd_project *p, int t, const jn *d)
{
    const int len = d->rawlen;
    if (len < 2 || len > 2000 || p->nattic + 3 + len > FD_ATTIC) {
        g_lost++;
        return;
    }
    p->attic[p->nattic] = (char)t, p->attic[p->nattic + 1] = (char)(len & 255), p->attic[p->nattic + 2] = (char)(len >> 8);
    memcpy(p->attic + p->nattic + 3, d->raw, (size_t)len);
    p->nattic = (uint16_t)(p->nattic + 3 + len);
}

/* a device's values from its "p": each by its parameter's id, kept inside what that parameter can be */
/* a SCOPE from before 10.12 (version 1: TIME, SYNC, BEAT, GAIN, CHANNEL, TRIGGER, LEVEL, FREEZE, XY): its values to
 * the twelve, XY on as KIND XY, BEAT as TIME's part of a beat when SYNC was on. TIME's other setting (the ms one, when
 * SYNC was on) is left here for the block, read after */
static float g_sc_ms = -1;
static void sc_old(float *out)
{
    static const uint8_t DIV[9] = { 0, 0, 1, 3, 5, 6, 7, 7, 7 };       /* 1/64 .. 4 BARS onto 1/32 .. 1 BAR */
    float o[9];
    memcpy(o, out, sizeof o);
    for (int i = 0; i < 9; i++)                         /* (each held to what it could be then) */
        o[i] = i == 2 ? (o[i] < 0 ? 0 : o[i] > 8 ? 8 : o[i]) : i == 4 ? (o[i] < 0 ? 0 : o[i] > 5 ? 5 : o[i]) : i == 5 ? (o[i] < 0 ? 0 : o[i] > 3 ? 3 : o[i]) : (o[i] < 0 ? 0 : o[i] > 1 ? 1 : o[i]);
    out[SC_SYNC] = o[1], out[SC_GAIN] = o[3], out[SC_CHAN] = o[4], out[SC_TRIG] = o[5], out[SC_LEVEL] = o[6], out[SC_FREEZE] = o[7];
    out[SC_KIND] = o[8] > 0.5f ? 1 : 0;
    out[SC_SPEED] = dev_param(dev_insert(IN_SCOPE), SC_SPEED)->def;        /* (where XY was read) */
    g_sc_ms = o[1] > 0.5f ? o[0] : -1;
    out[SC_TIME] = o[1] > 0.5f ? ((float)DIV[(int)(o[2] + 0.5f) % 9] + 0.5f) / 7.99f : o[0];
}
/* an Elasticat effect from before the controls the review of the effects added (docs/mockups/fx/NOTES.md), version
 * 1: what changed its meaning is moved so that it sounds as it did. BLACKHOLE's GRAVITY went up into the range above
 * its new short end; PHASER's STAGES, 1 to 8 then, are 2, 4, 6, 8 now (1, 2 are 2; 3, 4 are 4; ..); RINGS' FREQ runs
 * out to 8 kHz now where it stopped at 2, and keeps its Hz */
static float ecf_old(int k, int id, float v)
{
    if (k == 6 && id == 1)
        return ECF_GRAV_SHORT + (1 - ECF_GRAV_SHORT) * (v < 0 ? 0 : v > 1 ? 1 : v);
    if (k == 9 && id == 3)
        return (float)(int)((v < 0 ? 0 : v + 0.5f) * 0.5f);
    if (k == 5 && id == 4) {                            /* ECHO's TONE: 300 Hz to 18 kHz then, 220 Hz (from 0.001) to 18 kHz now, as CAT DELAY's: the same Hz */
        const float hz = 300.0f * __builtin_powf(60.0f, v < 0 ? 0 : v > 1 ? 1 : v);      /* (math.h is not here: its jn is this file's) */
        return v >= 1 ? 1 : 0.001f + 0.999f * __builtin_logf(hz / 220.0f) / __builtin_logf(18000.0f / 220.0f);
    }
    if (k == 15 && id == 1) {                           /* FREQ: -1..1 around the middle, 1 Hz to the top along a curve */
        const float m = (v < 0 ? 0 : v > 1 ? 1 : v) * 2 - 1, a = m < 0 ? -m : m;
        if (a <= 0.001f)
            return v;
        return ((0.001f + (a - 0.001f) * 0.84574786f) * (m < 0 ? -1 : 1) + 1) * 0.5f;      /* (log 2000 / log 8000) */
    }
    return v;
}
/* a value of a version 1 device of type `type` whose meaning moved since, as it is read now: the same setting. The
 * device's own values are moved by this as they are read, and so are a step's lock, a lane's and a macro's ends on
 * them (moved_refs), so that an old project plays what it played */
static float moved_val(int type, int id, float v)
{
    static const uint8_t GRATE1[6] = { 1, 3, 5, 6, 7, 8 };     /* PULSE GATE's RATE as version 1 had it (1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32), in the list with the dotted ones */
    if (type == DT_GATE && id == 0)                     /* an old PULSE GATE's RATE: the same length, where it is in the longer list */
        return GRATE1[(int)(v + 0.5f) < 0 ? 0 : (int)(v + 0.5f) > 5 ? 5 : (int)(v + 0.5f)];
    if (type >= DT_ECF && type < DT_ECF + ECF_N)
        return ecf_old(type - DT_ECF, id, v);
    return v;
}
static int moved_any(int type)                          /* a version 1 device of this type has a value whose meaning moved */
{
    return type == DT_GATE || type == DT_ECF + 5 || type == DT_ECF + 6 || type == DT_ECF + 9 || type == DT_ECF + 15;
}
static void read_values(const jn *d, const fd_devtype *ty, float *out, int cap)
{
    const int scold = ty->type == DT_SCOPE && cap >= SC_N && jnum(d, "ver", 1) < 2;
    const int v1 = jnum(d, "ver", 1) < 2;
    const int ecf = ty->type >= DT_ECF && ty->type < DT_ECF + ECF_N && jnum(d, "ver", 1) < 2 ? ty->type - DT_ECF : -1;
    int mixed = 0;
    const jn *c;
    if (ty->type == DT_REVERB_INS && v1 && cap >= RVB_NP) {        /* a REVERB from before its rooms: CLASSIC, and what the file leaves out as it came then (780) */
        out[RVB_SIZE] = 0.5f, out[RVB_DECAY] = 0.6f, out[RVB_DAMP] = 0.5f, out[RVB_PRE] = 0.1f, out[RVB_WET] = 0.125f;
        m_reverb_old(out);
    }
    for (c = jget(d, "p") ? jget(d, "p")->child : 0; c; c = c->next) {
        const int id = c->klen > 0 && c->klen < 4 ? atoi(c->key) : -1;
        const fd_param *q = id >= 0 ? dev_param(ty->dev, id) : 0;
        float v = (float)c->num;
        if (!q || id >= cap || c->type != 'n' || !(v == v))
            continue;
        if (ty->type == DT_CHORD && id == 1 && v > 35.5f && jnum(d, "ver", 1) < 2) {
            out[0] = 2, out[1] = 0;                     /* an old CHORD's CUSTOM: MANUAL, its own mode now (docs/HARMONOSCOPE.md) */
            continue;
        }
        if (ty->type == DT_CHORD && id == 0 && out[0] > 1.5f)
            continue;                                   /* (MANUAL already: its CUSTOM came first) */
        if (scold && id < 9) {                          /* an old SCOPE's: as written, sc_old puts each where it belongs */
            out[id] = v;
            continue;
        }
        if (v1)
            v = moved_val(ty->type, id, v), mixed |= ecf == 9 && id == 5;
        if (q->kind == K_CONT)
            v = v < 0 ? 0 : v > 1 ? 1 : v;
        else
            v = v < q->min ? q->min : v > q->max ? q->max : v;
        out[id] = v;
    }
    if (ty->type == DT_QUARTET && cap >= QT_NP && jnum(d, "ver", 1) < 2)
        qt_old(out);                                    /* a QUARTET from before the panel (docs/DEVICES-PLAN.md 9.17): it sounds as it did */
    if (ty->type == DT_QUARTET && cap >= QT_NP && jnum(d, "ver", 1) < 3)
        qt_lfo_old(out);                                /* .. and from before the instrument's six LFO shapes (7 December 2026) */
    g_sc_ms = -1;
    if (scold)
        sc_old(out);
    if (ty->type == DT_PLUCK && cap > PL_VTONE && jnum(d, "ver", 1) < 2)
        out[PL_WIDTH] = 0, out[PL_VTONE] = 0;           /* a PLUCK from before WIDTH and V>TONE: both strings in the middle, a hard key only louder, as it was */
    if (ty->type == DT_SCALE && cap > 4 && jnum(d, "ver", 1) < 2)
        out[4] = 1;                                     /* a SCALE from before the nearest note: PULL DOWN, so it plays as it did (docs/reviews/DECISIONS.md) */
    if (ty->type == DT_GRIII && cap > 10 && jnum(d, "ver", 1) < 2)
        out[10] = 1;                                    /* a GRIII from before MAPS: EUCLID, so it plays as it did (docs/DEVICES-PLAN.md 11.15) */
    if ((ty->type == DT_SAMPLER || ty->type == DT_PADSMP) && cap >= SM_NP && jnum(d, "ver", 1) < 4)
        m_sampler_old(out, (int)jnum(d, "ver", 1));     /* a sampler as an earlier version wrote it (docs/M0-AUDIT.md 69, 70, 72): it sounds as it did */
    if (ecf == 4 && cap > 9)
        out[9] = 0;                                     /* an old DESTROY: AUTO off, as loud as it was (a new one comes with it on) */
    if (ty->type == DT_DRIVE && v1 && cap > 5)
        out[5] = 0;                                     /* an old DRIVE: AUTO off, as loud as it was (a new one comes with it on: docs/mockups/fx/NOTES.md) */
    if (ecf == 13 && cap > 7)
        out[7] = 0;                                     /* an old CASSETTE: its hiss ALWAYS, as it was (a new one: GATE) */
    if (ecf == 9 && cap > 5 && !mixed)
        out[5] = 0.5f;                                  /* an old PHASER that kept no MIX: the 50 % it came with then (100 % now) */
    if (ty->type == DT_CHORUS_INS && v1 && cap > 6)     /* an old CHORUS: one copy a side, nothing fed back, no TONE, a quarter turn between the sides, as it was */
        out[3] = 1, out[4] = 0, out[5] = 1, out[6] = 0.5f;
    if (ty->type == DT_CHORUS && v1 && cap >= FX_NP)    /* .. and the return's */
        out[FX_CH_VOICE] = 1, out[FX_CH_FDBK] = 0, out[FX_CH_TONE] = 1, out[FX_CH_WIDTH] = 0.5f;
}

/* ------------------------------------------------------------------ the effects retired after the review
 * (docs/mockups/fx/NOTES.md). An old project's CAT DELAY opens as ECHO, CAT COMP as COMP, CAT LOFI as LOFI, CAT CHOR
 * as CHORUS and TREMOLO as MOTION, each set to sound as it did, or as near as the two allow (tools/fxctltest.c measures
 * how near). Its id stays, so that a step's lock, a lane and a mapping on one of its values follow to the value that is
 * its equal; one with none (CAT LOFI's MIX) is let go */
static int retired_into(int kind)
{
    return kind == IN_ECF + 0 ? IN_ECF + 5 : kind == IN_ECF + 3 ? IN_COMP : kind == IN_ECF + 2 ? IN_LOFI : kind == IN_ECF + 7 ? IN_CHORUS : kind == IN_TREM ? IN_ECF + 14 : 0;
}
static float u01(float v) { return v < 0 || !(v == v) ? 0 : v > 1 ? 1 : v; }
static float ec_linexp(float x, float lo, float hi)    /* Elasticat's curve from 0.001 to 1, as its effects read their values */
{
    return !(x > 0.001f) ? lo : x >= 1 ? hi : lo * __builtin_powf(hi / lo, (x - 0.001f) / 0.999f);
}
/* one of the old kind's values (by id, as kept) as the new kind's: its id there into *to (-1: none), and the value.
 * ret: it is on a return, where an Elasticat effect gave only what it made of the sound */
static float retire_val(int kind, int id, float v, int ret, int *to)
{
    const float u = u01(v), hp = 1.5707963f;
    *to = -1;
    if (kind == IN_ECF + 0) {                           /* CAT DELAY: TIME, FEEDBACK, TONE, MIX are ECHO's 0, 2, 4, 6, read the same way */
        static const int8_t T[4] = { 0, 2, 4, 6 };
        *to = id >= 0 && id < 4 ? T[id] : -1;
        return v;
    }
    if (kind == IN_ECF + 3) {                           /* CAT COMP into COMP */
        switch (id) {
        case 0: *to = 0; return __builtin_logf((0.02f + 0.98f * u) / 0.004f) / __builtin_logf(250.0f);      /* the same threshold */
        case 1: {                                       /* the same ratio, to the nearest whole one */
            const float r = 1.0f / ec_linexp(u, 1.0f, 0.05f);
            *to = 1;
            return r < 1 ? 1 : r > 20 ? 20 : (float)(int)(r + 0.5f);
        }
        case 2: case 3: {                               /* ATTACK and RELEASE: Elasticat's time is to 1 % (40 dB), COMP's its time constant, 4.6 times less */
            const float sec = id == 2 ? ec_linexp(u, 0.0005f, 0.1f) : ec_linexp(u, 0.02f, 0.8f), ms = 1000.0f * sec / 4.6051702f;
            *to = id == 2 ? 4 : 2;
            return id == 2 ? u01(__builtin_logf(ms / 0.1f) / __builtin_logf(1000.0f)) : u01(__builtin_logf(ms / 20.0f) / __builtin_logf(50.0f));
        }
        case 4: *to = 3; return __builtin_logf(1 + 3 * u) / __builtin_logf(16.0f);     /* MAKEUP: 0 to 12 dB, the same gain */
        case 5: {                                       /* MIX: Elasticat's crossfade at equal power, COMP's a straight blend: the same share of each */
            const float gw = __builtin_sinf(hp * u), gd = __builtin_sinf(hp * (1 - u));
            *to = 6;
            return ret ? 1 : gw + gd > 0 ? gw / (gw + gd) : 0;
        }
        }
        return v;
    }
    if (kind == IN_ECF + 2) {                           /* CAT LOFI into LOFI: BITS to the nearest, RATE the same Hz; its MIX has nowhere to go (LOFI has none) */
        if (id == 0) {
            const int b = (int)(1 + 23 * u + 0.5f);
            *to = 0;
            return (float)(16 - b < 0 ? 0 : 16 - b > 15 ? 15 : 16 - b);
        }
        if (id == 1) {
            float hz = 1000.0f * __builtin_powf(48.0f, u);
            hz = hz < 500 ? 500 : hz > 24000 ? 24000 : hz;
            *to = 2;
            return u01(__builtin_logf(hz / FD_SR) / __builtin_logf(0.01f));
        }
        return v;
    }
    if (kind == IN_ECF + 7) {                           /* CAT CHOR into CHORUS */
        switch (id) {
        case 0: *to = 0; return u01(__builtin_logf(ec_linexp(u, 0.05f, 8) / 0.05f) / __builtin_logf(120.0f));     /* the same Hz, up to CHORUS's 6 */
        case 1: *to = 1; return u01(u * 0.012f * FD_SR / 300.0f);         /* the same swing (12 ms at the top), up to CHORUS's 6.8 ms */
        case 2: *to = 6; return u;                      /* WIDTH and TONE: read the same way */
        case 3: *to = 5; return u;
        case 4: {                                       /* MIX: the copies as loud against the sound (the sound itself stays whole, as CHORUS has it) */
            const float gw = __builtin_sinf(hp * u), gd = __builtin_sinf(hp * (1 - u));
            *to = 2;
            return ret ? 0.8f : gd <= 0 || gw >= gd ? 1 : __builtin_sqrtf(gw / gd);
        }
        }
        return v;
    }
    if (kind == IN_TREM) {                              /* TREMOLO into MOTION: RATE its FREE rate, DEPTH its TREMOLO, SPREAD its SPREAD, read the same way */
        static const int8_t T[3] = { 8, 2, 6 };
        *to = id >= 0 && id < 3 ? T[id] : -1;
        return v;
    }
    return v;
}
/* the old kind's values (out of a file) as the new kind's whole row, cap of them: the values it has no equal for set
 * so that they change nothing. Returns the new kind */
static int retire_row(int kind, const float *old, float *out, int cap, int ret)
{
    const fd_dev *od = dev_insert(kind);
    const int nk = retired_into(kind);
    int i, to;
    memset(out, 0, sizeof(float) * (size_t)cap);
    dev_defaults(dev_insert(nk), out, cap);
    if (kind == IN_ECF + 0 && cap > 7)                  /* ECHO: OFFSET 0, STEREO, WOBBLE 0, FREEZE off */
        out[1] = 0.5f, out[3] = 0, out[5] = 0, out[7] = 0;
    if (kind == IN_ECF + 3 && cap > 8)                  /* COMP: a hard knee, no look-ahead, its own sound its key */
        out[5] = 0, out[7] = 0, out[8] = 0;
    if (kind == IN_ECF + 2 && cap > 7)                  /* LOFI: no DRIVE, no DROP, no MOD, no FREEZE */
        out[1] = 0, out[3] = 0, out[5] = 0, out[6] = 0;
    if (kind == IN_ECF + 7 && cap > 6)                  /* CHORUS: one copy a side, nothing fed back */
        out[3] = 1, out[4] = 0;
    if (kind == IN_TREM && cap > 8)                     /* MOTION: FREE, PAN 0, WIDTH as it is, SINE, all of it wet */
        out[0] = 0.5f, out[3] = 0, out[4] = 0, out[5] = 1, out[7] = 1;
    for (i = 0; i < od->npar; i++) {
        const int id = od->par[i].id;
        const float v = id < FD_INSP ? retire_val(kind, id, old[id], ret, &to) : 0;
        if (id < FD_INSP && to >= 0 && to < cap)
            out[to] = v;
    }
    return nk;
}
static int retire_read(const jn *d, const fd_devtype *ty, float *out, int cap, int ret)
{
    float old[FD_INSP];
    memset(old, 0, sizeof old);
    dev_defaults(ty->dev, old, FD_INSP);
    read_values(d, ty, old, FD_INSP);
    return retire_row(ty->kind, old, out, cap, ret);
}
/* the devices of retired kinds the file being read had: their ids, old kinds, and places, for retire_refs */
static struct { uint32_t id; uint8_t kind, at, ret; int8_t t; int16_t moved; } g_ret[FD_NT * FD_NINS + 2];     /* moved: not retired, a version 1 device of this type (moved_val) */
static int g_nret;
static void retire_note(uint32_t id, int kind, int t, int at, int ret)
{
    if (g_nret < (int)(sizeof g_ret / sizeof g_ret[0]))
        g_ret[g_nret].id = id, g_ret[g_nret].kind = (uint8_t)kind, g_ret[g_nret].at = (uint8_t)at, g_ret[g_nret].ret = (uint8_t)ret, g_ret[g_nret].moved = 0, g_ret[g_nret++].t = (int8_t)t;
}
static void moved_note(uint32_t id, const fd_devtype *ty, const jn *d, int t, int at)
{
    if (jnum(d, "ver", 1) < 2 && moved_any(ty->type) && g_nret < (int)(sizeof g_ret / sizeof g_ret[0]))
        g_ret[g_nret].id = id, g_ret[g_nret].kind = (uint8_t)ty->kind, g_ret[g_nret].at = (uint8_t)at, g_ret[g_nret].ret = 0, g_ret[g_nret].moved = (int16_t)ty->type, g_ret[g_nret++].t = (int8_t)t;
}
/* a version 1 device's locks and macro ends on a value whose meaning moved: as its own value is moved (moved_val).
 * A lane is its locks; a random, expression or modulator source's amount is a distance, and stays */
static void moved_refs(fd_project *p, int kit, int e)
{
    const int type = g_ret[e].moved;
    const fd_dev *dv = dev_insert(g_ret[e].kind);
    int t, c, i;
    for (t = 0; t < FD_NT; t++) {
        fd_track *k = &p->t[t];
        if (g_ret[e].t >= 0 && g_ret[e].t != t)
            continue;
        for (c = 0; c < FD_NCA && !kit; c++) {
            fd_clip *q = &k->clip[c];
            for (i = 0; i < q->nl && i < FD_NL; i++)
                if (q->l[i].inst == g_ret[e].id && g_ret[e].id)
                    q->l[i].v = moved_val(type, q->l[i].param, q->l[i].v);
        }
        for (i = 0; i < k->nmap; i++) {
            fd_map *m = &k->map[i];
            const int mine = kit ? (m->inst & FD_MAP_PLACE) && FD_MAP_WHAT(m->inst) == 2 && (int)(m->inst & 255u) == g_ret[e].at && t == 0 && g_ret[e].t >= 0
                                 : m->inst == g_ret[e].id && g_ret[e].id;
            const fd_param *q = mine && dv ? dev_param(dv, m->param) : 0;
            if (q && q->kind == K_CONT && m->layer == ML_MAC)
                m->a = moved_val(type, m->param, m->a), m->b = moved_val(type, m->param, m->b);
        }
    }
}
/* a lock, a lane or a mapping on one of their values follows to its equal, the lock's value as the device's is; what
 * has none is let go. kit: a kit's or a chain's own text, whose mappings name an effect by its place */
static void retire_refs(fd_project *p, int kit)
{
    int e, t, c, i, n, to;
    for (e = 0; e < g_nret; e++) {
        const int kind = g_ret[e].kind, nk = retired_into(kind);
        if (g_ret[e].moved) {
            moved_refs(p, kit, e);
            continue;
        }
        for (t = 0; t < FD_NT; t++) {
            fd_track *k = &p->t[t];
            if (g_ret[e].t >= 0 && g_ret[e].t != t)
                continue;
            for (c = 0; c < FD_NCA && !kit; c++) {
                fd_clip *q = &k->clip[c];
                for (i = 0, n = 0; i < q->nl && i < FD_NL; i++) {
                    fd_lock l = q->l[i];
                    if (l.inst == g_ret[e].id && g_ret[e].id) {
                        l.v = retire_val(kind, l.param, l.v, g_ret[e].ret, &to);
                        if (to < 0)
                            continue;
                        l.param = (uint8_t)to;
                    }
                    q->l[n++] = l;
                }
                q->nl = (uint16_t)n;
                for (i = 0, n = 0; i < q->nlm && i < FD_NLM; i++) {
                    fd_lmode m = q->lm[i];
                    if (m.inst == g_ret[e].id && g_ret[e].id) {
                        (void)retire_val(kind, m.param, 0, 0, &to);
                        if (to < 0)
                            continue;
                        m.param = (uint8_t)to;
                    }
                    q->lm[n++] = m;
                }
                q->nlm = (uint8_t)n;
            }
            for (i = 0, n = 0; i < k->nmap; i++) {      /* (only a smoothly turning value can be mapped: COMP's RATIO, a whole number now, cannot) */
                fd_map m = k->map[i];
                const int mine = kit ? (m.inst & FD_MAP_PLACE) && FD_MAP_WHAT(m.inst) == 2 && (int)(m.inst & 255u) == g_ret[e].at && t == 0 && g_ret[e].t >= 0
                                     : m.inst == g_ret[e].id && g_ret[e].id;
                if (mine) {
                    const fd_param *q;
                    (void)retire_val(kind, m.param, 0, 0, &to);
                    q = to >= 0 ? dev_param(dev_insert(nk), to) : 0;
                    if (!q || q->kind != K_CONT)
                        continue;
                    m.param = (uint8_t)to;
                }
                k->map[n++] = m;
            }
            k->nmap = (uint8_t)n;
        }
    }
    g_nret = 0;
}

/* a list of devices into track t (or, with t under 0, into the project: its returns and master) */
static void read_maps(const jn *tk, fd_mm *k, int kit);
static int read_blob(const jn *d, const fd_devtype *ty, int16_t *b);
static void read_devices(fd_project *p, int t, const jn *list)
{
    fd_track *k = t >= 0 ? &p->t[t] : 0;
    const jn *d;
    for (d = list ? list->child : 0; d; d = d->next) {
        char uid[40] = "";
        const fd_devtype *ty = (jstr(d, "uid", uid, sizeof uid), uid[0]) ? r_type_uid(uid) : jnum(d, "type", 0) < 1000 ? r_type((int)jnum(d, "type", 0)) : 0;     /* one from outside is found by what it is called, or not at all */
        const uint32_t id = (uint32_t)jnum(d, "id", 0);
        const int at = (int)jnum(d, "at", 0), on = jnum(d, "on", 1) != 0;
        char role[8] = "";
        if (d->type != '{')
            continue;
        g_top = id > g_top ? id : g_top;
        jstr(d, "role", role, sizeof role);
        if (!ty) {                                      /* a kind from a later version: kept as it is, played by nobody */
            attic_add(p, t < 0 ? 255 : t, d);
            continue;
        }
        if (!k && !strcmp(role, "smod") && ty->category == CAT_MOD && at >= 0 && at < 3 * FD_NMOD) {     /* a strip's modulator (part 37; 248), read as a track's */
            fd_mm *mm = &p->sxm[at / FD_NMOD];
            const int i = at % FD_NMOD;
            mm_mod_set(mm, i, ty->kind);
            read_values(d, ty, mm->modp[i], FD_INSP);
            mm->id_mod[i] = id;
            mm->modoff = (uint8_t)(on ? mm->modoff & ~(1u << i) : mm->modoff | (1u << i));
            continue;
        }
        if (!k) {
            if ((at == 0 || at == 1) && !strcmp(role, "fx") && !on)
                p->xoff = (uint16_t)(p->xoff | 1u << (at * 4));      /* a return's first place switched off (docs/M0-AUDIT.md 227) */
            if (!strcmp(role, "sfx") && ty->category == CAT_FX && ty->kind > IN_NONE && at >= 0 && at < 12 && at != 0 && at != 4) {
                /* a strip's further place (docs/M0-AUDIT.md 227): a return's second to fourth, the master's four */
                const int s = at / 4, i = at % 4;
                p->xk[s][i] = (uint8_t)ty->kind, p->xid[s][i] = id;
                memset(p->xp[s][i], 0, sizeof p->xp[s][i]);
                dev_defaults(ty->dev, p->xp[s][i], FD_INSP);
                read_values(d, ty, p->xp[s][i], FD_INSP);
                memset(p->xblob[s][i], 0, sizeof p->xblob[s][i]);
                x_blob_init(ty->kind, p->xblob[s][i]);  /* (its data beside its values, as a track's: EQ 8's bands, SCOPE's; 232) */
                read_blob(d, ty, p->xblob[s][i]);
                if (!on)
                    p->xoff = (uint16_t)(p->xoff | 1u << at);
                continue;
            }
            if (!strcmp(role, "fx") && ty->category == CAT_FX && g_fmt >= 3 && (at == 0 || at == 1) && ty->kind > IN_NONE) {
                /* a chain's kind of effect on a return (core.h, ret_ins): its own device, with its own row of values */
                p->ret_ins[at] = (uint8_t)ty->kind, p->id_fx[at] = id;
                memset(p->retp[at], 0, sizeof p->retp[at]);
                if (r_retired(ty->kind)) {              /* a kind retired after the review: as what replaced it */
                    p->ret_ins[at] = (uint8_t)retire_read(d, ty, p->retp[at], FD_INSP, 1);
                    retire_note(id, ty->kind, -1, at, 1);
                    continue;
                }
                dev_defaults(ty->dev, p->retp[at], FD_INSP);   /* (a value the file does not have, as a new one has it: one added since, at its neutral) */
                read_values(d, ty, p->retp[at], FD_INSP);
                memset(p->xblob[at][0], 0, sizeof p->xblob[at][0]);
                x_blob_init(ty->kind, p->xblob[at][0]);
                read_blob(d, ty, p->xblob[at][0]);
                moved_note(id, ty, d, -1, at);
                continue;
            }
            if (strcmp(role, "fx") || ty->category != CAT_RETURN)
                continue;
            if (g_fmt < 3) {                            /* three fixed returns and the master, in that order: the first two are A and B */
                if (at < 0 || at > 3 || ty->type != DT_DELAY + at)
                    continue;
                read_values(d, ty, p->fx, FX_NP);       /* the chorus's values too: its sends become choruses with them */
                if (at != 2)
                    p->id_fx[at] = id;
            } else if ((at == 0 || at == 1) && ty->kind <= 2) {     /* (both returns may hold the same kind since part 35: B's is not judged by A's, review 12) */
                p->ret[at] = (uint8_t)ty->kind, p->ret_ins[at] = 0, p->id_fx[at] = id;
                read_values(d, ty, p->fx, FX_NP);
            } else if (at == 3 && ty->type == DT_MASTER)
                p->id_fx[3] = id, read_values(d, ty, p->fx, FX_NP);
        } else if (!strcmp(role, "seq") && ty->category == CAT_SEQ) {
            k->seq = (uint8_t)(ty->kind == SQ_LANES && k->type != TY_KIT ? SQ_STEP : ty->kind % SQ_N), k->id_seq = id;
            if (k->seq == SQ_TUMBLE)
                read_values(d, ty, k->seqp, TB_NP);
            k->off = (uint8_t)(on ? k->off & ~OFF_SEQ : k->off | OFF_SEQ);
        } else if (!strcmp(role, "src") && ty->category == CAT_INSTRUMENT) {
            if (k->type == TY_SYNTH && ty->kind >= 0) {
                m_engine_set(k, ty->kind, (int)jnum(d, "preset", 0));
                read_values(d, ty, k->synth, FD_NSYNV);
                read_blob(d, ty, k->sblob);             /* (its numbers beside its values: STRUM's edited shapes) */
                if (ty->kind == EN_MULTI || ty->kind == EN_ELASTI)  /* the instrument (or the sound an ELASTICAT reads) it plays: a file's name, where a sampler's sound is named */
                    jstr(d, "path", k->slot[0].path, sizeof k->slot[0].path);
                if (ty->kind == EN_ZONES)
                    read_zones(d, k);
                if (ty->kind == EN_QUARTET)
                    read_qseq(d, k);
            } else if (k->type == TY_AUDIO && ty->type == DT_LOOP) {
                read_values(d, ty, k->synth, LP_NP);
            } else if (k->type == TY_SAMPLER && ty->type == DT_SAMPLER) {
                jstr(d, "path", k->slot[0].path, sizeof k->slot[0].path);
                read_values(d, ty, k->slot[0].p, SM_NP);
            } else if (!(k->type == TY_KIT && ty->type == DT_KIT))
                continue;                               /* not an instrument this kind of track holds */
            k->id_src = id;
            k->off = (uint8_t)(on ? k->off & ~OFF_SOUND : k->off | OFF_SOUND);
        } else if (((!strcmp(role, "pad") && at >= 0 && at < FD_NPAD) || (!strcmp(role, "layer") && at >= FD_NPAD && at < FD_NSLOT)) && k->type == TY_KIT
                   && (ty->category == CAT_PAD || (ty->category == CAT_INSTRUMENT && r_padable(ty->kind)))) {     /* (or an instrument from outside that may be a pad's sound: device.h, FD_DEV_PAD) */
            fd_slot *s = &k->slot[at];
            double lv[6], after;
            if (at >= FD_NPAD) {                        /* a pad's further layer (docs/M0-AUDIT.md 82): the next of that pad's, in the file's order. One with no pad to go to, or no room there, is left out */
                const int pad = (int)jnum(d, "pad", -1), n = pad >= 0 && pad < FD_NPAD ? m_lay_n(k, pad) : FD_NLAY;
                if (n >= FD_NLAY || m_slot_pad(k, at) >= 0)
                    continue;
                m_pad_clear(s);
                k->lay[pad][n - 1] = (uint8_t)at, s->of = (uint8_t)(pad + 1);
            }
            if (ty->category == CAT_INSTRUMENT) {
                m_pad_ext(s, ty->kind);                 /* its first values, then the file's over them */
                s->id = id;
                read_values(d, ty, s->x, FD_NSYNV);
            } else {
                s->src = (uint8_t)(ty->type == DT_DRUM ? SRC_DRUM : SRC_SAMPLE), s->id = id;
                jstr(d, "path", s->path, sizeof s->path);
                read_values(d, ty, s->src == SRC_DRUM ? s->d : s->p, s->src == SRC_DRUM ? DR_NP : SM_NP);
            }
            after = jnum(d, "after", 0);
            s->lay[LA_AFTER] = (float)(after < 0 || !(after == after) ? 0 : after > 1 ? 1 : after);
            if (jarr(jget(d, "lay"), lv, 6) == 6) {
                int j;
                for (j = 0; j < 6; j++)
                    s->lay[j] = (float)(lv[j] < 0 || !(lv[j] == lv[j]) ? 0 : lv[j] > 1 ? 1 : lv[j]);
            }
        } else if (!strcmp(role, "strip") && ty->type == DT_PADSTRIP && k->type == TY_KIT && at >= 0 && at < FD_NPAD) {
            k->slot[at].sid = id;
            read_values(d, ty, k->slot[at].strip, PS_NP);
        } else if (!strcmp(role, "ins") && ty->category == CAT_FX && at >= 0 && at < FD_NINS) {
            if (r_retired(ty->kind)) {                  /* a kind retired after the review: as what replaced it, set to sound as it did */
                float row[FD_INSP];
                const int nk = retire_read(d, ty, row, FD_INSP, 0);
                m_insert_set(k, at, nk);
                memcpy(k->insp[at], row, sizeof row);
                retire_note(id, ty->kind, t, at, 0);
            } else {
                m_insert_set(k, at, ty->kind);          /* its kind's first values, then the file's over them */
                read_values(d, ty, k->insp[at], FD_INSP);
                moved_note(id, ty, d, t, at);           /* (its locks and macros on a value whose meaning moved: as it is) */
            }
            read_blob(d, ty, k->iblob[at]);              /* (EQ 8's bands) */
            if (ty->type == DT_SCOPE && g_sc_ms >= 0)   /* an old SCOPE's TIME in ms, kept as its other setting (sc_old) */
                k->iblob[at][SCB_TIME2] = (int16_t)(g_sc_ms * 30000.0f + 0.5f);
            k->id_ins[at] = id;
            k->off = (uint8_t)(on ? k->off & ~(OFF_INS << at) : k->off | (OFF_INS << at));
        } else if (!strcmp(role, "midi") && ty->category == CAT_MIDI && at >= 0 && at < FD_NMFX && k->type != TY_AUDIO) {
            m_mfx_set(k, at, ty->kind);                 /* a MIDI effect (docs/DEVICES-PLAN.md 1.1): its kind's first values, then the file's */
            read_values(d, ty, k->mfxp[at], FD_INSP);
            read_blob(d, ty, k->mblob[at]);
            k->id_mfx[at] = id;
            k->moff = (uint8_t)(on ? k->moff & ~(1u << at) : k->moff | (1u << at));
        } else if (!strcmp(role, "mod") && ty->category == CAT_MOD && at >= 0 && at < FD_NMOD) {
            m_mod_set(k, at, ty->kind);                 /* a modulator (docs/DEVICES-PLAN.md 1.2): its kind's first values, then the file's */
            read_values(d, ty, k->modp[at], FD_INSP);
            k->id_mod[at] = id;
            k->modoff = (uint8_t)(on ? k->modoff & ~(1u << at) : k->modoff | (1u << at));
        } else if (!strcmp(role, "mix") && ty->type == DT_MIX) {
            const jn *third = g_fmt < 3 ? jget(jget(d, "p"), "4") : 0;       /* an older file's send to the third return */
            read_values(d, ty, &k->level, MX_NP);
            k->id_mix = id;
            if (third && third->type == 'n')
                g_s3[t] = (float)third->num;
        }
    }
}

/* Format 1's locks named a step and a parameter and nothing else. On a synth or a sampler they meant the track's
 * sound, and now say so. On a kit one lock fell on every pad sounding on its step, each reading the number as its own
 * kind's parameter: it becomes a lock for each of those pads that has such a parameter. One with no pad to go to is
 * kept, naming no device, which is how an unresolved lock is shown. */
static void migrate_v1(fd_project *p)
{
    static fd_lock out[FD_NL];
    int t, c, i, j, n;
    for (t = 0; t < FD_NT; t++) {
        fd_track *k = &p->t[t];
        for (c = 0; c < FD_NCA; c++) {
            fd_clip *q = &k->clip[c];
            if (!q->used || !q->nl)
                continue;
            if (k->type != TY_KIT) {
                for (i = 0; i < q->nl; i++)
                    q->l[i].inst = k->id_src;
                continue;
            }
            for (i = 0, n = 0; i < q->nl; i++) {
                uint16_t pads = 0;
                int any = 0, pad;
                for (j = 0; j < q->nn; j++)
                    if (q->n[j].step == q->l[i].step && q->n[j].pitch >= 36 && q->n[j].pitch < 52)
                        pads |= (uint16_t)(1u << (q->n[j].pitch - 36));
                for (pad = 0; pad < 16; pad++)
                    if (((pads >> pad) & 1u) && q->l[i].param < (k->slot[pad].src == SRC_DRUM ? DR_NP : SM_NP) && n < FD_NL)
                        out[n] = q->l[i], out[n++].inst = k->slot[pad].id, any = 1;
                if (!any && n < FD_NL)
                    out[n] = q->l[i], out[n++].inst = 0;
            }
            memset(q->l, 0, sizeof q->l);
            memcpy(q->l, out, sizeof(fd_lock) * (size_t)n);
            q->nl = (uint16_t)n;
        }
    }
}

/* Formats 1 and 2 had a third return, always the chorus. A track's send to it becomes a chorus of that track's own,
 * last in its chain, as loud as the send and the return's level made it: the same sound, since the chorus only adds
 * copies. A track with no room for another effect loses it, and so does a kit pad's own third send; the opener is told. */
static void migrate_returns(fd_project *p)
{
    int t, i;
    for (t = 0; t < FD_NT; t++) {
        fd_track *k = &p->t[t];
        if (g_s3[t] > 0.001f) {
            const float mix = g_s3[t] * p->fx[FX_CH_LEVEL] * 1.25f;
            const int at = m_insert_add(k, -1, IN_CHORUS);
            g_notes |= 4;
            if (at < 0)
                g_notes |= 8;
            else
                k->insp[at][0] = p->fx[FX_CH_RATE], k->insp[at][1] = p->fx[FX_CH_DEPTH], k->insp[at][2] = mix > 1 ? 1 : mix,
                k->insp[at][3] = 1, k->insp[at][4] = 0, k->insp[at][5] = 1, k->insp[at][6] = 0.5f;     /* (the chorus it was: one copy a side, no TONE) */
        }
        m_route_fix(k, t);
        for (i = 0; i < FD_NT; i++)                     /* a route that would close a loop is dropped */
            if ((k->outs >> i & 1) && m_route_why(p, FD_PORT(t, PT_AU_OUT), FD_PORT(i, PT_AU_IN)))
                k->outs &= (uint8_t)~(1u << i);
        for (i = 0; i < FD_NT; i++)                     /* notes only into an instrument */
            if ((k->evs >> i & 1) && (k->type == TY_AUDIO || p->t[i].type == TY_AUDIO))
                k->evs &= (uint8_t)~(1u << i);
        m_route_fix(k, t);
    }
}

/* text: a project file's contents ended with a 0, from malloc; it is freed here. 0: not a project, and p is untouched */
/* every step's lock held to what its value can be, as a value turned by hand is (review A3): a file written by hand,
 * or by another program, could lock a choice at ten million, and an engine reading a table by it would read past
 * its end. A lock whose device is gone is kept as it is: it plays nothing */
static void mute_locks_drop(fd_clip *q, uint32_t mix, int param)     /* a mute lock in an old file: dropped (the owner, 265: a mute is only an arranger lane) */
{
    int i, n = 0;
    for (i = 0; i < q->nl && i < FD_NL; i++)
        if (!(q->l[i].inst == mix && q->l[i].param == param))
            q->l[n++] = q->l[i];
    q->nl = (uint16_t)n;
}
static void locks_fix(fd_project *p)
{
    int t, c, i;
    for (t = 0; t < FD_NT; t++)
        for (c = 0; c < FD_NCA; c++)
            if (p->t[t].id_mix)
                mute_locks_drop(&p->t[t].clip[c], p->t[t].id_mix, MX_LMUTE);
    for (t = 0; t < 2; t++)
        for (c = 0; c < FD_NC; c++)
            mute_locks_drop(&p->sclip[t][c], SX_MIX_INST(t), 3);
    for (t = 0; t < FD_NT; t++)
        for (c = 0; c < FD_NCA; c++) {
            fd_clip *q = &p->t[t].clip[c];
            for (i = 0; i < q->nl && i < FD_NL; i++) {
                fd_lock *l = &q->l[i];
                fd_inst in;
                const fd_param *pr = l->inst && l->inst == p->t[t].id_mix && l->param == MX_BEND ? &M_BEND_LANE
                    : l->inst && r_find(p, t, l->inst, &in) && in.ty && in.ty->dev ? dev_param(in.ty->dev, l->param) : 0;
                float v = l->v;
                if (!pr) {
                    if (!(v == v) || v > 1e6f || v < -1e6f)
                        l->v = 0;
                    continue;
                }
                if (!(v == v))
                    v = pr->def;
                if (pr->kind == K_CONT)
                    v = v < 0 ? 0 : v > 1 ? 1 : v;
                else
                    v = v < pr->min ? pr->min : v > pr->max ? pr->max : v;
                l->v = v;
            }
        }
    for (t = 0; t < 3; t++)                             /* the strips' clips, as the tracks' (review 11): a lock on a value its device has not is left as a number */
        for (c = 0; c < FD_NC; c++) {
            fd_clip *q = &p->sclip[t][c];
            for (i = 0; i < q->nl && i < FD_NL; i++) {
                const fd_param *pr = m_sx_param(p, t, q->l[i].inst, q->l[i].param);
                if (pr)
                    q->l[i].v = m_lock_clamp(pr, q->l[i].v);
                else if (!(q->l[i].v == q->l[i].v) || q->l[i].v > 1e6f || q->l[i].v < -1e6f)
                    q->l[i].v = 0;
            }
        }
}
/* A mapping read from a file is held to what one made here may be (review B6): a source that is there, a device on
 * the track, a value that turns smoothly, no two of a kind on one value, no more than four modulators on one. What
 * fails is left out, as a mapping onto a device taken away is. */
/* .. and a lane that plays by itself of a value that works on its own steps only: a step's again (m_own_steps, 751) */
static void lmodes_fix(fd_project *p)
{
    int t, c, i;
    for (t = 0; t < FD_NT; t++)
        for (c = 0; c < FD_NCA; c++) {
            fd_clip *q = &p->t[t].clip[c];
            for (i = q->nlm - 1; i >= 0; i--)
                if (m_own_steps(p, t, q->lm[i].inst, q->lm[i].param))
                    m_lmode_set(q, q->lm[i].inst, q->lm[i].param, LANE_TRIG);
        }
}
static void maps_fix(fd_project *p)
{
    int t, i, j;
    for (t = 0; t < FD_NT; t++) {
        fd_track *k = &p->t[t];
        fd_map all[FD_NMAP];
        const int n = k->nmap < FD_NMAP ? k->nmap : FD_NMAP;
        memcpy(all, k->map, sizeof all[0] * (size_t)n);
        k->nmap = 0;
        for (i = 0; i < n; i++) {
            const fd_map *m = &all[i];
            j = m->layer == ML_MOD ? m_map_find_mod(k, m->inst, m->param, m->src) : m_map_find(k, m->inst, m->param, m->layer);
            if (j >= 0 || m_map_why(p, t, m->inst, m->param, m->layer, m->src))
                continue;
            k->map[k->nmap++] = *m;
        }
    }
}
/* A track copied by an earlier version kept its modulators' ids, the ones on the track it was copied from (review
 * B2): such a modulator gives its id up here, and its own track's mappings and locks follow it to the new one that
 * m_ids_fix gives */
static void mod_ids_fix(fd_project *p)
{
    int t, s, t2, s2, i, c;
    for (t = 1; t < FD_NT; t++)
        for (s = 0; s < FD_NMOD; s++) {
            fd_track *k = &p->t[t];
            const uint32_t id = k->id_mod[s];
            int dup = 0;
            for (t2 = 0; t2 < t && id && !dup; t2++)
                for (s2 = 0; s2 < FD_NMOD; s2++)
                    dup |= p->t[t2].id_mod[s2] == id;
            if (!dup)
                continue;
            k->id_mod[s] = p->next_id < 1 ? (p->next_id = 2, 1u) : p->next_id++;
            for (i = 0; i < k->nmap; i++)
                if (k->map[i].inst == id)
                    k->map[i].inst = k->id_mod[s];
            for (c = 0; c < FD_NCA; c++)
                for (i = 0; i < k->clip[c].nl; i++)
                    if (k->clip[c].l[i].inst == id)
                        k->clip[c].l[i].inst = k->id_mod[s];
        }
}
/* a clip as the file has it, a track's or a strip's (one reader for both: docs/M0-AUDIT.md 242) */
static void read_clip(const jn *x, fd_clip *c, int fmt)
{
    const jn *y;
    double v[16];
    m_clip_init(c);
    jstr(x, "name", c->name, sizeof c->name);
    c->used = 1;
    c->speed = (uint8_t)jnum(x, "speed", 5) & 7, c->feel = (uint8_t)jnum(x, "feel", 0) & 1;
    c->dir = (uint8_t)jnum(x, "dir", 0) % DIR_N;
    {                                           /* how it launches; a clip from before it: TOGGLE, what a press did then (docs/mockups/session/NOTES.md, answer 1) */
        const int mo = (int)jnum(x, "mode", CM_TOGGLE), la = (int)jnum(x, "lat", CL_PROJ), fo = (int)jnum(x, "fol", CF_NONE), af = (int)jnum(x, "after", 1);
        c->mode = (uint8_t)(mo >= 0 && mo < CM_N ? mo : CM_TOGGLE), c->lat = (uint8_t)(la >= 0 && la < CL_N ? la : CL_PROJ);
        c->fol = (uint8_t)(fo >= 0 && fo < CF_N ? fo : CF_NONE), c->after = (uint8_t)(af < 1 ? 1 : af > 64 ? 64 : af);
        {                                       /* the session clip an own clip was made from; 255 none (its session clip gone: 500) */
            const int sr = (int)jnum(x, "src", 0);
            c->src = (uint8_t)(sr == 255 ? 255 : (sr < 0 ? 0 : sr) % FD_NC);
        }
    }
    {                                           /* (its sound first: an audio clip's length is its stretch, kept whole, its loop's page brought down: 468) */
        double av[3];
        if (jarr(jget(x, "au"), av, 3) == 3) {
            c->au = (uint8_t)(av[0] < 0 || av[0] > 16 ? 0 : av[0]);
            c->as = (float)(av[1] < 0 ? 0 : av[1] > 0.999 ? 0.999 : av[1]);
            c->ae = (float)(av[2] <= c->as ? 1 : av[2] > FD_AE_MAX ? FD_AE_MAX : av[2]);
        }
    }
    {
        double lv[LP_NP];
        int i2;
        if (jarr(jget(x, "lp"), lv, LP_NP) == LP_NP) {
            for (i2 = 0; i2 < LP_NP; i2++) {
                const fd_param *q2 = dev_param(dev_loop(), i2);
                const double lo = q2->kind == K_CONT ? 0 : q2->min, hi = q2->kind == K_CONT ? 1 : q2->max;
                c->lp[i2] = (float)(!(lv[i2] == lv[i2]) ? lo : lv[i2] < lo ? lo : lv[i2] > hi ? hi : lv[i2]);
            }
            c->lpon = 1;
        }
    }
    c->pages = (uint16_t)jnum(x, "pages", 1), c->la = (uint16_t)jnum(x, "la", 0), c->len = (uint16_t)jnum(x, "len", 16);
    if (c->la >= FD_NPAGE) c->la = 0;
    c->lo = (uint8_t)(c->au ? 0 : jnum(x, "lo", 0) < 0 || jnum(x, "lo", 0) > 15 ? 0 : jnum(x, "lo", 0));     /* (format 6; a format 5 file's: 0, 531) */
    if (c->len < 1 || c->len > (c->au ? FD_NS : FD_NS - m_clip_start(c))) c->len = 16;     /* (a valid clip is within either way: only one past the bound reads otherwise) */
    if (c->pages < 1 || c->pages > FD_NPAGE) c->pages = 1;
    m_clip_bound(c);                            /* (the one guard: for an audio clip its loop's page comes down, 462) */
    {
        double lv[FD_NLANE * 3];
        const int ln = jarr(jget(x, "lanes"), lv, FD_NLANE * 3);
        int li;
        for (li = 0; li + 2 < ln; li += 3) {
            fd_lane *q = &c->lane[li / 3];
            q->len = (uint8_t)(lv[li] < 0 || lv[li] > FD_LANE_MAX ? 0 : lv[li]);
            q->speed = (uint8_t)(lv[li + 1] < 0 || lv[li + 1] > FD_NSPEED ? 0 : lv[li + 1]);
            q->dir = (uint8_t)(lv[li + 2] < 0 || lv[li + 2] > DIR_N ? 0 : lv[li + 2]);
        }
    }
    {
        double tv[1 + FD_NBALL];
        const int tc = jarr(jget(x, "tum"), tv, 1 + FD_NBALL);
        int ti;
        if (tc > 0)
            c->tseed = (uint16_t)(tv[0] < 0 ? 0 : tv[0] > 65535 ? 65535 : tv[0]);
        for (ti = 1; ti < tc; ti++)
            c->tp[c->tn++] = (uint8_t)tv[ti] & 127;
    }
    {
        double fv[FD_NFN * 3];
        const int fc = jarr(jget(x, "fns"), fv, FD_NFN * 3);
        int fi;
        for (fi = 0; fi + 2 < fc; fi += 3) {
            const int at = m_fn_add(c, (int)fv[fi]);
            if (at >= 0)
                c->fn[at].off = fv[fi + 1] != 0, m_fn_set(c, at, (int)fv[fi + 2]);
        }
    }
    for (y = jget(x, "notes") ? jget(x, "notes")->child : 0; y; y = y->next)
        if (jarr(y, v, 5) == 5 && c->nn < FD_NN && v[0] >= 0 && v[0] < FD_NS) {
            fd_note *q = &c->n[c->nn++];
            double w[8];
            q->step = (uint8_t)v[0], q->micro = (int8_t)v[1], q->pitch = (uint8_t)v[2] & 127;
            q->vel = (uint8_t)v[3], q->len = (uint16_t)(v[4] < 1 ? 1 : v[4]);
            if (jarr(y, w, 8) == 8) {               /* its own chance, condition and ratchet */
                const int ch = (int)w[5], rt = (int)w[7];
                q->nch = (uint8_t)(100 - (ch < 1 ? 1 : ch > 100 ? 100 : ch)), q->cond = (uint8_t)((int)w[6] % FD_NCOND), q->nrt = (uint8_t)((rt < 1 ? 1 : rt > 8 ? 8 : rt) - 1);
            } else
                q->nrt = 255;                       /* (none written: its step's, once the steps are read) */
            {
                const jn *e = y->child;
                fd_shape sh;
                int k8;
                for (k8 = 0; e && k8 < 8; k8++)
                    e = e->next;
                read_shape(e, &sh), m_shape_give(q, &sh);
            }
        }
    for (y = jget(x, "trigs") ? jget(x, "trigs")->child : 0; y; y = y->next)
        if (jarr(y, v, 7) == 7 && v[0] >= 0 && v[0] < FD_NS) {
            fd_trig *g = &c->t[(int)v[0]];
            g->chance = (uint8_t)v[1], g->cond = (uint8_t)v[2] % FD_NCOND, g->ratch = (uint8_t)(v[3] < 1 ? 1 : v[3]);
            g->func = (uint8_t)v[4] % FN_N, g->amt = (int8_t)v[5], g->flags = (uint8_t)v[6];
        }
    {                                           /* a note with no values of its own written takes its step's: an old project plays as it did */
        int ni;
        for (ni = 0; ni < c->nn; ni++)
            if (c->n[ni].nrt == 255) {
                const fd_trig *g = &c->t[c->n[ni].step];
                c->n[ni].nch = (uint8_t)(100 - g->chance), c->n[ni].cond = g->cond, c->n[ni].nrt = (uint8_t)(g->ratch - 1);
            }
        }
    for (y = jget(x, "ghosts") ? jget(x, "ghosts")->child : 0; y; y = y->next)
        if (jarr(y, v, 4) == 4 && v[0] >= 0 && v[0] < FD_NS) {
            fd_trig *g = &c->t[(int)v[0]];
            g->gvel = (uint8_t)(v[1] < 0 ? 0 : v[1] > 127 ? 127 : v[1]), g->glen = (uint16_t)(v[2] < 0 ? 0 : v[2] > FD_NS * FD_SUB ? FD_NS * FD_SUB : v[2]);
            g->gmicro = (int8_t)(v[3] < -23 ? -23 : v[3] > 23 ? 23 : v[3]);
        }
    for (y = jget(x, "locks") ? jget(x, "locks")->child : 0; y; y = y->next) {
        const int ln = jarr(y, v, 4), pi = fmt == 1 ? 1 : 2;     /* format 1: step, parameter, value */
        if (ln == (fmt == 1 ? 3 : 4) && c->nl < FD_NL && v[0] >= 0 && v[0] < FD_NS && v[pi] >= 0 && v[pi] < FD_NSYNV) {
            c->l[c->nl].step = (uint8_t)v[0], c->l[c->nl].param = (uint8_t)v[pi], c->l[c->nl].v = (float)v[pi + 1];
            c->l[c->nl].inst = fmt == 1 || v[1] < 0 ? 0 : (uint32_t)v[1];
            c->nl++;
        }
    }
    for (y = jget(x, "lmodes") ? jget(x, "lmodes")->child : 0; y; y = y->next)
        if (jarr(y, v, 3) == 3 && v[0] > 0 && v[1] >= 0 && v[1] < 256 && v[2] > 0 && v[2] < LANE_NWAY)
            m_lmode_set(c, (uint32_t)v[0], (int)v[1], (int)v[2]);
}
/* a timeline's items, lanes and their view, as write_tl writes them: a track's, or a strip's (515) */
static void read_tl(const jn *tk, fd_tline *k)
{
    const int ah = (int)jnum(tk, "ah", 0);
    k->ah = (uint16_t)(ah <= 0 ? 0 : ah < FD_ARH_MIN ? FD_ARH_MIN : ah > FD_ALH_MAX ? FD_ALH_MAX : ah);      /* (550) */
    {                                               /* the arrangement: in sixteenths; a file before, in bars */
        double av[FD_NARR * 4];
        int ai, an;
        k->na = 0;
        if (jget(tk, "items"))
            for (an = jarr(jget(tk, "items"), av, FD_NARR * 4), ai = 0; ai + 3 < an; ai += 4)
                m_arr_lay(k, (int)av[ai], (int)av[ai + 1], (int)av[ai + 2], (int)av[ai + 3]);
        else
            for (an = jarr(jget(tk, "arr"), av, FD_NARR * 3), ai = 0; ai + 2 < an; ai += 3)
                m_arr_put(k, (int)av[ai] * 16, (int)av[ai + 1] * 16, (int)av[ai + 2]);
    }
    if (jget(tk, "alanes")) {                           /* its lanes and their points (format 5, 516) */
        static double lv[FD_NAL * 4], pv[FD_NAPT * 3];
        const int ln = jarr(jget(tk, "alanes"), lv, FD_NAL * 4), pn = jarr(jget(tk, "apts"), pv, FD_NAPT * 3);
        int li, pi, w;
        k->nal = 0, k->napt = 0, k->alfold = (uint8_t)(jnum(tk, "alfold", 0) != 0);
        for (li = 0; li + 3 < ln; li += 4)
            if ((w = m_al_add(k, (uint32_t)lv[li], (int)lv[li + 1])) >= 0)
                k->al[w].show = (uint8_t)(lv[li + 2] != 0), k->al[w].h = (uint16_t)(lv[li + 3] < FD_ALH_MIN ? FD_ALH_MIN : lv[li + 3] > FD_ALH_MAX ? FD_ALH_MAX : lv[li + 3]);
        for (pi = 0; pi + 2 < pn; pi += 3)
            m_apt_set(k, (int)pv[pi], (int)pv[pi + 1], (float)pv[pi + 2]);
        return;
    }
    {   /* a file before (format 4): its mixer's five lanes, shown by a bit each, their heights, and points by the mixer's value: a lane each that
         * shows or has points, in the mixer's order */
        static double pv[512 * 3];
        double vv[7];
        const int pn = jarr(jget(tk, "alane"), pv, 512 * 3), view = jarr(jget(tk, "aview"), vv, 7) == 7;
        int pi, vi, has[MX_LMUTE + 1] = { 0 };
        k->nal = 0, k->napt = 0, k->alfold = (uint8_t)(view && vv[1] != 0);
        for (pi = 0; pi + 2 < pn; pi += 3)
            if ((int)pv[pi + 1] >= 0 && (int)pv[pi + 1] <= MX_LMUTE)
                has[(int)pv[pi + 1]] = 1;
        for (vi = 0; vi <= MX_LMUTE; vi++)
            if (has[vi] || (view && ((int)vv[0] >> vi & 1))) {
                const int w = m_al_add(k, 0, vi);
                k->al[w].show = (uint8_t)(view ? (int)vv[0] >> vi & 1 : 1);
                k->al[w].h = (uint16_t)(!view || vv[2 + vi] < 18 ? 18 : vv[2 + vi] > 72 ? 72 : vv[2 + vi]);
            }
        for (pi = 0; pi + 2 < pn; pi += 3)
            if ((int)pv[pi + 1] >= 0 && (int)pv[pi + 1] <= MX_LMUTE)
                m_apt_set(k, (int)pv[pi], m_al_find(k, 0, (int)pv[pi + 1]), (float)pv[pi + 2]);
    }
}
static int parse(fd_project *p, char *text, long sz)
{
    const jn *root, *tk, *x;
    double v[40];
    int t = 0, i, n, fmt, raw;
    g_cap = (int)(sz / 2) + 64, g_np = 0;
    if (!(g_pool = malloc(sizeof(jn) * (size_t)g_cap))) {
        free(text);
        return 0;
    }
    g_p = text;
    root = jval();
    fmt = root && root->type == '{' ? (int)jnum(root, "feverdream", 0) : 0;
#ifndef FD_NO_FS
    g_text_fmt = fmt;
#endif
    if (fmt < 1 || fmt > 6) {
        free(g_pool), free(text);
        return 0;
    }
    raw = fmt;
    if (fmt >= 4)                                       /* (5: format 4 with the strips' timelines, read where they are: 515; 6: format 5 with a loop's step, "lo", 531) */
                                                        /* (4: format 3 brought over to DRY/WET, review: a build before it refuses it, so cannot write it back
                                                           without the mark and have it brought over again) */
        fmt = 3;
    g_lost = 0, g_top = 0, g_fmt = fmt, g_notes = 0, g_nret = 0;
    memset(g_s3, 0, sizeof g_s3);
    m_project_init(p);
    p->ret_ins[0] = p->ret_ins[1] = 0, p->ret[0] = 0, p->ret[1] = 1;     /* (the returns as a file from before DRY/WET has them, until it says: 233) */
    memset(p->retp, 0, sizeof p->retp), memset(p->xblob, 0, sizeof p->xblob);
    p->rlv[0] = p->rlv[1] = 0.8f;
    memset(p->id_fx, 0, sizeof p->id_fx);                /* the file's own ids, or new ones when all is read */
    p->next_id = (uint32_t)jnum(root, "nextid", 1);
    jstr(root, "name", p->name, sizeof p->name);
    p->bpm = (float)jnum(root, "bpm", 120), p->master = (float)jnum(root, "master", 0.8);
    p->root = (uint8_t)jnum(root, "root", 0) % 12, p->scale = (uint8_t)jnum(root, "scale", 1) % FD_NSCALE;
    i = (int)jnum(root, "launch", LAT_BAR), p->launch = (uint8_t)(i >= 0 && i < LAT_N ? i : LAT_BAR);       /* (a file before it: NEXT BAR, as the page launched then) */
    {                                                   /* the arrange view's GRID and zoom; a file before them: BAR and the first zoom */
        double gz[2] = { 0, 1 };
        jarr(jget(root, "agrid"), gz, 2);
        p->agrid = (uint8_t)(gz[0] >= 0 && gz[0] <= 4 ? gz[0] : 0), p->azoom = (uint8_t)(gz[1] >= 0 && gz[1] <= 3 ? gz[1] : 1);
    }
    p->arm = (uint8_t)jnum(root, "arm", 0);           /* tracks armed as well; a file before them: none but the chosen track */
    p->metro = (uint8_t)jnum(root, "metro", 0), p->speech = (uint8_t)jnum(root, "speech", 0) % 3;
    g_midi_old = jnum(root, "midi", 0) < 2;
    i = (int)jnum(root, "ctlch", 16), p->ctlch = (uint8_t)(i >= 1 && i <= 16 ? i : 16);
    p->trk = (uint8_t)jnum(root, "trk", 0) % FD_NT;
    p->col = (uint8_t)jnum(root, "col", 0) & 15;
    {                                                   /* the loop, in sixteenths; a file before, in bars */
        double lv[2] = { 0, 0 };
        if (jarr(jget(root, "loop"), lv, 2) == 2)
            p->loop_a = (uint32_t)(lv[0] < 0 ? 0 : lv[0]), p->loop_n = (uint32_t)(lv[1] < 0 ? 0 : lv[1]);
        else
            p->loop_a = (uint32_t)jnum(root, "loopa", 0) * 16, p->loop_n = (uint32_t)jnum(root, "loopn", 0) * 16;
    }
    for (x = jget(root, "scenes") ? jget(root, "scenes")->child : 0, i = 0; x && i < FD_NC; x = x->next, i++)
        if (x->type == 's') {
            int k;
            for (k = 0; k < x->slen && k < (int)sizeof p->scene[0] - 1; k++)
                p->scene[i][k] = x->str[k];
            p->scene[i][k] = 0;
        }
    if (fmt == 1) {
        double fv[FX_NP];
        const int fn = jarr(jget(root, "fx"), fv, FX_NP);
        int fi;
        for (fi = 0; fi < fn; fi++)
            p->fx[fi] = (float)fv[fi];
    } else
        read_devices(p, -1, jget(root, "devices"));
    {   /* the returns' level, pan, mute and an empty first place (docs/M0-AUDIT.md 227); a file without them: at unity */
        double sv[6] = { 0.8, 0.8, 0.5, 0.5, 0, 0 };
        jarr(jget(root, "strips"), sv, 6);
        p->rlv[0] = (float)sv[0], p->rlv[1] = (float)sv[1], p->rpn[0] = (float)sv[2], p->rpn[1] = (float)sv[3];
        p->rmute = (uint8_t)((int)sv[4] & 3), p->rnone = (uint8_t)((int)sv[5] & 3);
        for (i = 0; i < 2; i++)                         /* (a return emptied has no further places: they are packed) */
            if (p->rnone >> i & 1)
                memset(p->xk[i], 0, sizeof p->xk[i]);
        {   /* packed: a place after an empty one is moved up */
            int s2, a2, b2;
            for (s2 = 0; s2 < 3; s2++)
                for (a2 = b2 = s2 < 2 ? 1 : 0; a2 < FD_NINS; a2++)
                    if (p->xk[s2][a2]) {
                        if (a2 != b2) {                 /* (its data beside its values and its off bit with it, review 12) */
                            const unsigned fa = 1u << (s2 * 4 + a2), fb = 1u << (s2 * 4 + b2);
                            p->xk[s2][b2] = p->xk[s2][a2], p->xid[s2][b2] = p->xid[s2][a2], memcpy(p->xp[s2][b2], p->xp[s2][a2], sizeof p->xp[s2][b2]), p->xk[s2][a2] = 0, p->xid[s2][a2] = 0;
                            memcpy(p->xblob[s2][b2], p->xblob[s2][a2], sizeof p->xblob[s2][b2]), memset(p->xblob[s2][a2], 0, sizeof p->xblob[s2][a2]);
                            p->xoff = (uint16_t)((p->xoff & ~(fa | fb)) | (p->xoff & fa ? fb : 0));
                        }
                        b2++;
                    }
        }
    }
    if (p->bpm < 40 || p->bpm > 240)
        p->bpm = 120;
    for (tk = jget(root, "tracks") ? jget(root, "tracks")->child : 0; tk && t < FD_NT; tk = tk->next, t++) {
        fd_track *k = &p->t[t];
        m_track_init(k, t, (int)jnum(tk, "type", k->type) % TY_N);
        for (i = 0; i < FD_NCA; i++)
            k->clip[i].used = 0;
        jstr(tk, "name", k->name, sizeof k->name);
        jstr(tk, "dname", k->dname, sizeof k->dname);
        i = (int)jnum(tk, "col", -1), k->col = (uint8_t)(i >= 0 && i < FD_NTCOL && i != t ? 1 + i : 0);      /* (548) */
        k->layout = (uint8_t)jnum(tk, "layout", 0) % LY_N, k->oct = (int8_t)jnum(tk, "oct", 1);
        k->bend = jnum(tk, "bend", 0) != 0, i = (int)jnum(tk, "brange", 2), k->brange = (uint8_t)(i < 1 ? 1 : i <= 12 ? i : FD_BEND_TOP);      /* (793) */
        k->ssrc = (uint8_t)jnum(tk, "ssrc", 0) % SS_N, k->sroot = (uint8_t)jnum(tk, "sroot", 0) % 12, k->sscale = (uint8_t)jnum(tk, "sscale", 0) % FD_NSCALE;
        if (fmt == 1) {
            k->level = (float)jnum(tk, "level", 0.72), k->pan = (float)jnum(tk, "pan", 0.5);
            k->send[0] = (float)jnum(tk, "send1", 0), k->send[1] = (float)jnum(tk, "send2", 0), g_s3[t] = (float)jnum(tk, "send3", 0);
        }
        k->mute = (uint8_t)jnum(tk, "mute", 0), k->solo = (uint8_t)jnum(tk, "solo", 0);
        k->pmute = (uint32_t)jnum(tk, "pmute", 0), k->psolo = (uint32_t)jnum(tk, "psolo", 0);
        read_maps(tk, &k->mm, 0);
        if (jnum(tk, "outs", -1) >= 0) {                /* where its sound and notes go, a bit a track (docs/M0-AUDIT.md 136) */
            k->outs = (uint8_t)jnum(tk, "outs", 0), k->nomst = jnum(tk, "nomst", 0) != 0, k->evs = (uint8_t)jnum(tk, "evs", 0);
        } else {                                        /* a file from before: one place each */
            i = (int)jnum(tk, "out", 0), k->outs = (uint8_t)(i > 0 && i <= FD_NT ? 1u << (i - 1) : 0), k->nomst = k->outs != 0;
            i = (int)jnum(tk, "evto", 0), k->evs = (uint8_t)(i > 0 && i <= FD_NT ? 1u << (i - 1) : 0);
        }
        m_route_fix(k, t);
        i = (int)jnum(tk, "mo", 0), k->mo = (uint8_t)(i >= 1 && i <= FD_MPE && k->type != TY_AUDIO ? i : 0);
        i = (int)jnum(tk, "mi", 0), k->mi = (uint8_t)(i >= 1 && i <= 16 && k->type != TY_AUDIO ? i : 0);
        jstr(tk, "mfrom", k->mfrom, sizeof k->mfrom), jstr(tk, "mto", k->mto, sizeof k->mto);
        i = (int)jnum(tk, "ain", 0), k->ain = (uint8_t)(i >= 1 && i <= 3 ? i : 0);
        i = (int)jnum(tk, "afrom", -1), k->afrom = (uint8_t)(i >= 0 && i <= AF_NONE && i != AF_TRACK + t ? i : k->ain ? k->ain - 1 : 0);
        i = (int)jnum(tk, "mon", -1), k->mon = (uint8_t)(i >= 0 && i <= MON_AUTO ? i : k->ain ? MON_IN : MON_OFF);     /* (an older file: the outside sound heard, or nothing) */
        if (g_midi_old && k->type != TY_AUDIO) {        /* a file from before MIDI From and Monitor (midi 2): it plays as it did */
            const int was = (int)jnum(tk, "mi", 0), heard = k->mon == MON_IN;
            if (was >= 1 && was <= 17) {                /* it listened always, to a channel or to every one: its monitor is IN now, with no sound let in that was not */
                k->mi = (uint8_t)(was <= 16 ? was : 0), k->mon = MON_IN;
                if (!heard)
                    k->afrom = AF_NONE;
            } else if (k->mon == MON_OFF)               /* it played while chosen: AUTO */
                k->mon = MON_AUTO;
        }
        k->ain = (uint8_t)(k->mon == MON_IN && k->afrom <= 2 ? k->afrom + 1 : 0);
        k->pad_sel = (uint8_t)jnum(tk, "pad", 0) & (FD_NPAD - 1), k->clip_sel = (uint8_t)jnum(tk, "clip", 0) % FD_NC;
        k->lay_sel = (uint8_t)jnum(tk, "laysel", 0) % FD_NLAY;     /* (m_lay_fix, once the devices are read, keeps it among the layers the pad has) */
        k->dev_sel = (uint8_t)jnum(tk, "dev", 1) % (FD_DEV_MACROS + 1);
        k->deflen = (uint16_t)jnum(tk, "deflen", FD_SUB);
        read_shape(jget(tk, "defshape") ? jget(tk, "defshape")->child : 0, &k->defshape);
        if (jarr(jget(tk, "deftrig"), v, 6) == 6)
            k->deftrig.chance = (uint8_t)v[0], k->deftrig.cond = (uint8_t)v[1], k->deftrig.ratch = (uint8_t)v[2],
            k->deftrig.func = (uint8_t)v[3], k->deftrig.amt = (int8_t)v[4], k->deftrig.flags = (uint8_t)v[5];
        if (fmt == 1) {
        k->engine = (uint8_t)jnum(tk, "engine", EN_SUB) % EN_N, k->preset = (uint8_t)jnum(tk, "preset", k->preset);
        n = jarr(jget(tk, "ins"), v, FD_NINS);          /* two in an older project */
        for (i = 0; i < n && i < FD_NINS; i++) {
            k->ins[i] = (uint8_t)v[i] % 6;              /* the six kinds format 1 knew */
            dev_defaults(dev_insert(k->ins[i]), k->insp[i], FD_INSP);     /* (the values after its four as a new one has them: COMP's MIX 100 % ..) */
            if (k->ins[i] == IN_DRIVE)
                k->insp[i][5] = 0;                      /* (.. but DRIVE's AUTO off, as it was: docs/mockups/fx/NOTES.md) */
        }
        n = jarr(jget(tk, "insp"), v, FD_NINS * 4);     /* four values an effect, as format 1 wrote them */
        for (i = 0; i < n; i++)
            k->insp[i / 4][i % 4] = (float)v[i];
        k->off = (uint8_t)jnum(tk, "off", 0);
        k->seq = (uint8_t)jnum(tk, "seq", k->seq) % SQ_N;
        } else
            read_devices(p, t, jget(tk, "devices")), m_lay_fix(k);
        m_insert_pack(k), m_mfx_pack(k), m_mod_pack(k);
        if (k->type == TY_SYNTH && k->engine == EN_ELASTI) {     /* an ELASTICAT's slices moved by hand (116): read once its instrument is, so it is
                                                           known to be one (they were read before it and lost: docs/M0-AUDIT.md 235) */
            const jn *cn = jget(tk, "cuts") ? jget(tk, "cuts")->child : 0;
            int ci;
            memset(k->cut, 0, sizeof k->cut);
            for (ci = 0; cn && ci < FD_NCUT; cn = cn->next, ci++)
                k->cut[ci] = cn->type == 'n' && cn->num > 0 && cn->num < 1 ? (float)cn->num : 0;
        }
        if (k->type == TY_AUDIO || (k->type == TY_SYNTH && (k->engine == EN_ELASTI || k->engine == EN_WAVES || k->engine == EN_BADREC))) {     /* (its sixteen sounds: read once its instrument is, so an ELASTICAT's or a WAVES' are kept: 235) */
            const jn *sn = jget(tk, "sounds") ? jget(tk, "sounds")->child : 0;
            int si, sk, sj;
            for (si = 0; sn && si < 16; sn = sn->next, si++)
                if (sn->type == 's') {
                    for (sj = 0, sk = 0; sj < sn->slen && sk < (int)sizeof k->slot[si].path - 1; sj++) {
                        if (sn->str[sj] == '\\' && sj + 1 < sn->slen)
                            sj++;
                        k->slot[si].path[sk++] = sn->str[sj];
                    }
                    k->slot[si].path[sk] = 0;
                }
        }
        read_tl(tk, &k->tl);
        n = fmt == 1 ? jarr(jget(tk, "synth"), v, SY_NP) : 0;
        for (i = 0; i < n; i++)
            k->synth[i] = (float)v[i];
        for (x = fmt == 1 && jget(tk, "slots") ? jget(tk, "slots")->child : 0, i = 0; x && i < 16; x = x->next, i++) {
            int j;
            jstr(x, "path", k->slot[i].path, sizeof k->slot[i].path);
            n = jarr(jget(x, "p"), v, SM_NP);
            for (j = 0; j < n; j++)
                k->slot[i].p[j] = (float)v[j];
            m_sampler_old(k->slot[i].p, 1);             /* (a file of the first format is older than the sampler's second version) */
            k->slot[i].src = (uint8_t)jnum(x, "src", SRC_SAMPLE) & 1;
            n = jarr(jget(x, "d"), v, DR_NP);
            for (j = 0; j < n; j++)
                k->slot[i].d[j] = (float)v[j];
        }
        for (x = jget(tk, "clips") ? jget(tk, "clips")->child : 0; x; x = x->next) {
            const int ci = (int)jnum(x, "i", -1);
            fd_clip *c;
            if (ci < 0 || ci >= FD_NCA)
                continue;
            c = &k->clip[ci];
            read_clip(x, c, fmt);
            if (k->type == TY_AUDIO && c->la == FD_NPAGE - 1 && c->lo == 15 && !c->nn)     /* an audio track's empty clip whose loop was set past step 255 before 641: on its
                                                           page, a page long. (That shape alone: a clip of notes whose track became an audio track keeps its loop) */
                c->lo = 0, c->len = 16, m_clip_bound(c);
        }
        if (!k->clip[k->clip_sel].used)
            k->clip[k->clip_sel].used = 1;
        m_own_drop(&k->tl, k->clip);                    /* an own clip no item plays is let go */
    }
    {   /* the strips' clips (docs/M0-AUDIT.md 230), read as a track's are: their steps and values too since part 37 (242) */
        const jn *sa = jget(root, "sclips"), *sx2, *x2;
        int s2;
        double ss[3] = { 0, 0, 0 };
        jarr(jget(root, "ssel"), ss, 3);
        for (s2 = 0; s2 < 3; s2++)
            p->ssel[s2] = (uint8_t)((int)ss[s2] >= 0 && (int)ss[s2] < FD_NCA ? (int)ss[s2] : 0);     /* (a timeline-only clip chosen to be edited: answer 17, 519) */
        for (sx2 = sa ? sa->child : 0, s2 = 0; sx2 && s2 < 3; sx2 = sx2->next, s2++)
            for (x2 = sx2->child; x2; x2 = x2->next) {
                const int ci = (int)jnum(x2, "i", -1);
                if (ci >= 0 && ci < FD_NCA)              /* (its timeline's own clips too, 16 to 79: 515) */
                    read_clip(x2, &p->sclip[s2][ci], 3);
            }
        for (sx2 = jget(root, "stl") ? jget(root, "stl")->child : 0; sx2; sx2 = sx2->next) {     /* the strips' timelines (format 5, 515): a format 4 file's are empty */
            const int s3 = (int)jnum(sx2, "s", -1);
            if (s3 >= 0 && s3 < 3)
                read_tl(sx2, &p->stl[s3]);
        }
        for (s2 = 0; s2 < 3; s2++)
            m_own_drop(&p->stl[s2], p->sclip[s2]);     /* an own clip no item plays is let go, as a track's */
        for (sx2 = jget(root, "smm") ? jget(root, "smm")->child : 0, s2 = 0; sx2 && s2 < 3; sx2 = sx2->next, s2++)
            read_maps(sx2, &p->sxm[s2], 0);           /* the strips' macros and mappings, as a track's (248); their modulators are among the project's devices */
    }
    m_lane_fix(p);                                      /* each lane's way of moving, from its value as the devices now are (516) */
    p->rlanes = (uint8_t)(jnum(root, "rlanes", 0) != 0);     /* (knob moves into the lanes, or the clips: 518) */
    p->tsec = (uint8_t)(jnum(root, "tsec", 0) != 0);   /* (TIME in seconds; a file from before, bars and beats: 610) */
    p->afol = raw >= 5 && jget(root, "afol") ? (uint16_t)((int)jnum(root, "afol", FD_AFOL_ALL) & FD_AFOL_ALL) : FD_AFOL_ALL;     /* which follow their arrangement, as
                                                           saved; a file before: every one (pure Live: answer 10, 517) */
    {                                                   /* no id is ever given twice: the next one is past every one the file holds */
        fd_inst in[FD_NINST];
        uint32_t top = g_top;
        for (t = -1; t < FD_NT; t++)
            for (n = r_list(p, t, in, FD_NINST), i = 0; i < n; i++)
                top = in[i].id > top ? in[i].id : top;
        if (p->next_id <= top)
            p->next_id = top + 1;
    }
    retire_refs(p, 0);                                  /* (a lock or a lane on a retired kind's value: on its equal now) */
    if (fmt < 3)
        migrate_returns(p);
    else {                                              /* a hand-made file: no loops, and the returns hold different things */
        memset(g_s3, 0, sizeof g_s3);
        migrate_returns(p);
        if (p->ret[0] == p->ret[1] && (p->rnone & 3)) {  /* one is empty: its number among the three only has to differ, and the other keeps its own (review 12) */
            const int b = p->rnone & 1 ? 0 : 1;
            p->ret[b] = (uint8_t)((p->ret[1 - b] + 1) % 3);
        } else if (p->ret[0] == p->ret[1] && (p->ret_ins[0] || p->ret_ins[1])) {       /* one holds a chain's kind of effect: its number among the three only has to differ */
            const int b = p->ret_ins[1] ? 1 : 0;
            p->ret[b] = (uint8_t)((p->ret[1 - b] + 1) % 3);
        } else if (p->ret[0] == p->ret[1])
            p->ret[1] = (uint8_t)((p->ret[0] + 1) % 3), p->id_fx[1] = 0;
    }
    mod_ids_fix(p);
    m_ids_fix(p);
    if (fmt == 1)
        migrate_v1(p);
    locks_fix(p);
    maps_fix(p);
    lmodes_fix(p);
    for (t = 0; t < 3; t++)                             /* (a strip's mapping onto a device it has not: let go, as a track's: 248) */
        m_map_prune(p, FD_NT + t);
    if (!jget(root, "dw"))                              /* a file from before DRY/WET: brought over once, to sound the same (docs/M0-AUDIT.md 233) */
        m_dw_convert(p);
    free(g_pool), free(text);
    g_pool = 0;
    return 1;
}

/* ------------------------------------------------------------------ presets and kits (docs/M0-AUDIT.md 28)
 * A preset is one device as a project file writes it, under a name; a kit is a kit track's pads, their routing and
 * its effects, the same way. Neither is part of a project. They are read here, by whoever asked (never by the thread
 * that makes the sound), into something a command can then put in place without reading anything. */
static const jn *jopen(const char *s, size_t n, char **keep)
{
    char *text = malloc(n + 1);
    *keep = text;
    if (!text)
        return 0;
    memcpy(text, s, n), text[n] = 0;
    g_cap = (int)(n / 2) + 64, g_np = 0;
    if (!(g_pool = malloc(sizeof(jn) * (size_t)g_cap)))
        return 0;
    g_p = text;
    return jval();
}
static void jdone(char *keep) { free(g_pool), g_pool = 0, free(keep); }
static const fd_devtype *type_named(const jn *d, char *uid, int cap)
{
    uid[0] = 0;
    jstr(d, "uid", uid, cap);
    return uid[0] ? r_type_uid(uid) : jnum(d, "type", 0) < 1000 ? r_type((int)jnum(d, "type", 0)) : 0;
}
/* A sound of FIZZ's (a .fizzsnd file: FIZZ's own text, with FM TONE's patch in it as FIZZ packs it, 96 or 128 bytes
 * in base64) is a preset of FM TONE's here (docs/M0-AUDIT.md 102). 1: it was one, and vals has its values */
static int fizz_sound(const jn *root, float *vals, char *why, int cap)
{
    char fmt[16], b64[200];
    uint8_t blob[TN_BLOB + 4];
    const jn *p = jget(root, "patch");
    int n = 0, bits = 0, have = 0, i;
    jstr(root, "format", fmt, sizeof fmt);
    if (strcmp(fmt, "fizz-sound"))
        return 0;
    b64[0] = 0;
    if (p && p->type == '{')
        jstr(p, "blob", b64, sizeof b64);
    for (i = 0; b64[i] && b64[i] != '='; i++) {
        const char c = b64[i];
        const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
        if (v < 0)
            continue;
        bits = (bits << 6) | v, have += 6;
        if (have >= 8 && n < (int)sizeof blob)
            blob[n++] = (uint8_t)(bits >> (have -= 8));
    }
    memset(vals, 0, sizeof(float) * FD_NSYNV);
    if (!tn_from_blob(blob, n, vals)) {
        snprintf(why, (size_t)cap, "That FIZZ sound holds no FM TONE patch");
        return -1;
    }
    return 1;
}
/* a device's numbers beside its values, where the file has them: 1, and b holds them (the rest 0); 0: the file says none */
static int read_blob(const jn *d, const fd_devtype *ty, int16_t *b)
{
    static double v[FD_MBLOB];
    const jn *a = jget(d, "blob");
    int n, j;
    if (!a || a->type != '[' || !ty->blob)
        return 0;
    n = jarr(a, v, ty->blob < FD_MBLOB ? ty->blob : FD_MBLOB);
    memset(b, 0, sizeof(int16_t) * FD_MBLOB);
    for (j = 0; j < n; j++)
        b[j] = (int16_t)(!(v[j] == v[j]) ? 0 : v[j] < -32768 ? -32768 : v[j] > 32767 ? 32767 : v[j]);
    if (ty->type == DT_EQ8 && jnum(d, "ver", 1) < 2) {  /* an EQ 8 from before the 24 dB cuts: each band's kind where it is in the longer list */
        static const int16_t KIND1[8] = { E8T_LC12, E8T_LC48, E8T_LSH, E8T_BELL, E8T_NOTCH, E8T_HSH, E8T_HC12, E8T_HC48 };
        for (j = 0; j < 16 && E8_B(j, E8_TYPE) < n; j++)
            b[E8_B(j, E8_TYPE)] = b[E8_B(j, E8_TYPE)] >= 0 && b[E8_B(j, E8_TYPE)] < 8 ? KIND1[b[E8_B(j, E8_TYPE)]] : E8T_BELL;
    }
    return 1;
}
int st_preset_blob(const char *text, size_t n, int16_t *b)
{
    char *keep, uid[40];
    const jn *root = jopen(text, n, &keep), *d = root && root->type == '{' ? jget(root, "device") : 0;
    const fd_devtype *ty = d && d->type == '{' ? type_named(d, uid, sizeof uid) : 0;
    const int ok = ty && read_blob(d, ty, b);
    jdone(keep);
    return ok;
}
int st_preset_parse(const char *text, size_t n, const void **type, float *vals, int *preset, char *path, int pathcap, char *why, int cap)
{
    char *keep, uid[40];
    const jn *root = jopen(text, n, &keep), *d = root && root->type == '{' && jnum(root, "feverdream-preset", 0) == 1 ? jget(root, "device") : 0;
    const fd_devtype *ty = d && d->type == '{' ? type_named(d, uid, sizeof uid) : 0;
    int ok = 0;
    why[0] = 0;
    if (root && root->type == '{' && !d && (ok = fizz_sound(root, vals, why, cap)) != 0) {
        if (ok > 0 && (ty = r_type(DT_TONE)) != 0) {
            if (path && pathcap > 0)
                path[0] = 0;
            *preset = 0, *type = ty;
        } else
            ok = 0;
        jdone(keep);
        return ok;
    }
    if (!d || d->type != '{')
        snprintf(why, (size_t)cap, "That is not a Feverdream preset");
    else if (!ty)
        snprintf(why, (size_t)cap, "That preset's device is not installed here: %.24s", uid[0] ? uid : "an unknown kind");
    else if (!((ty->category == CAT_INSTRUMENT && ty->kind >= 0) || ty->category == CAT_FX || ty->category == CAT_MIDI || ty->category == CAT_MOD || ty->category == CAT_RETURN || ty->category == CAT_PAD || ty->type == DT_SAMPLER))
        snprintf(why, (size_t)cap, "Presets are for synths, pads and effects: not for %.14s", ty->dev->name);
    else {
        memset(vals, 0, sizeof(float) * FD_NSYNV);
        if (ty->category == CAT_FX && r_retired(ty->kind)) {      /* a retired kind's preset: what replaced it, set to sound as it did */
            ty = r_type_ins(retire_read(d, ty, vals, FD_INSP, 0));
        } else {
            dev_defaults(ty->dev, vals, FD_NSYNV);                /* what the preset does not say stays as a new one has it */
            read_values(d, ty, vals, FD_NSYNV);
        }
        if (ty->category == CAT_FX && m_dw_param(ty->kind) >= 0 && !jget(root, "dw"))    /* a preset from before DRY/WET: its MIX, as DRY/WET with its balance (233) */
            vals[m_dw_param(ty->kind)] = m_dw_of_mix(ty->kind, vals[m_dw_param(ty->kind)]);
        if (path && pathcap > 0) {                      /* a pad's or a sampler's names the sound it plays */
            path[0] = 0;
            jstr(d, "path", path, (size_t)pathcap);
        }
        *preset = (int)jnum(d, "preset", 0), *type = ty, ok = 1;
    }
    jdone(keep);
    return ok;
}
/* the zones a ZONES preset holds, into k's zones, groups and places: 1 where the text has them, else 0 */
int st_preset_zones(const char *text, size_t n, void *track)
{
    fd_track *k = track;
    char *keep;
    const jn *root = jopen(text, n, &keep);
    const int ok = root && root->type == '{' && jget(root, "zones") != 0;      /* (beside the device, as an ELASTICAT's pool is) */
    if (ok)
        read_zones(root, k);
    jdone(keep);
    return ok;
}
/* the sequences a QUARTET preset holds, into k's: 1 where the text has them, else 0 (and k's emptied) */
int st_preset_qseq(const char *text, size_t n, void *track)
{
    char *keep;
    const jn *root = jopen(text, n, &keep);
    const int ok = root && root->type == '{' && read_qseq(root, track);     /* (beside the device, as ZONES' zones are) */
    jdone(keep);
    return ok;
}
/* the sixteen sounds an ELASTICAT's preset names, by place: 1 and pool filled where the text has them, else 0 */
int st_preset_pool(const char *text, size_t n, char (*pool)[160])
{
    char *keep;
    const jn *root = jopen(text, n, &keep), *a = root && root->type == '{' ? jget(root, "pool") : 0, *e;
    int i = 0, j, k2;
    if (!a || a->type != '[') {
        jdone(keep);
        return 0;
    }
    for (j = 0; j < 16; j++)
        pool[j][0] = 0;
    for (e = a->child; e && i < 16; e = e->next, i++)
        if (e->type == 's') {
            for (j = 0, k2 = 0; j < e->slen && k2 < 159; j++) {
                if (e->str[j] == '\\' && j + 1 < e->slen)
                    j++;
                pool[i][k2++] = e->str[j];
            }
            pool[i][k2] = 0;
        }
    jdone(keep);
    return 1;
}
void st_text_name(const char *text, size_t n, char *out, int cap)
{
    char *keep;
    const jn *root = jopen(text, n, &keep);
    out[0] = 0;
    if (root && root->type == '{')
        jstr(root, "name", out, cap);
    jdone(keep);
}

/* a kit's macros and a track's mappings, as write_maps wrote them. kit: a mapping names its device by place: kept
 * so (FD_MAP_PLACE, then what it is and where), for the command that loads the kit to turn into the device there */
static void read_maps(const jn *tk, fd_mm *k, int kit)     /* a track's, or a strip's (248) */
{
    double v[FD_NMAC];
    const jn *x;
    int i, n = (int)jnum(tk, "nmac", k->nmac);
    k->nmac = (uint8_t)(n < 2 || n > FD_NMAC ? 8 : n & ~1);
    n = jarr(jget(tk, "mac"), v, FD_NMAC);
    for (i = 0; i < n; i++)
        k->mac[i] = (float)(v[i] < 0 ? 0 : v[i] > 1 ? 1 : v[i]);
    for (x = jget(tk, "macn") ? jget(tk, "macn")->child : 0, i = 0; x && i < FD_NMAC; x = x->next, i++)
        if (x->type == 's') {
            int j;
            for (j = 0; j < x->slen && j < (int)sizeof k->macname[0] - 1; j++)
                k->macname[i][j] = x->str[j];
            k->macname[i][j] = 0;
        }
    k->nmap = 0;
    for (x = jget(tk, "maps") ? jget(tk, "maps")->child : 0; x && k->nmap < FD_NMAP; x = x->next) {
        double q[8];
        const int o = kit ? 2 : 1;                      /* (in a kit's own text, what a mapping's device is: 0 a pad's, 1 its routing, 2 an effect, 3 a pad's further layer, by its place) */
        fd_map *m = &k->map[k->nmap];
        if (jarr(x, q, 8) != o + 6 || q[0] < 0 || q[o] < 0 || q[o] > 255 || q[o + 1] < 0 || q[o + 1] >= ML_N || q[o + 2] < 0 || q[o + 2] > 63)
            continue;
        memset(m, 0, sizeof *m);
        m->inst = kit ? FD_MAP_PLACE | ((uint32_t)q[0] & 7u) << 8 | ((uint32_t)q[1] & 255u) : (uint32_t)q[0];
        m->param = (uint8_t)q[o], m->layer = (uint8_t)q[o + 1], m->src = (uint8_t)q[o + 2], m->flags = (uint8_t)((int)q[o + 3] & (MF_OFF | MF_BI));
        m->a = (float)(q[o + 4] < -1 ? -1 : q[o + 4] > 1 ? 1 : q[o + 4]), m->b = (float)(q[o + 5] < 0 ? 0 : q[o + 5] > 1 ? 1 : q[o + 5]);
        k->nmap++;
    }
}

/* A kit's, a chain's or a rack's devices packed from the front, as a track holds them (a device of a kind not
 * installed here leaves a gap where it stood), and its mappings, which name a device by place, follow them */
static void place_pack(fd_track *k)
{
    int wi[FD_NINS], wm[FD_NMFX], wo[FD_NMOD], i, n;
    for (i = 0, n = 0; i < FD_NINS; i++)
        wi[i] = k->ins[i] != IN_NONE ? n++ : -1;
    for (i = 0, n = 0; i < FD_NMFX; i++)
        wm[i] = k->mfx[i] != MZ_NONE ? n++ : -1;
    for (i = 0, n = 0; i < FD_NMOD; i++)
        wo[i] = k->mod[i] != MO_NONE ? n++ : -1;
    for (i = 0, n = 0; i < k->nmap; i++) {
        fd_map m = k->map[i];
        if (m.inst & FD_MAP_PLACE) {
            const int what = FD_MAP_WHAT(m.inst), at = (int)(m.inst & 255u);
            const int to = what == 2 ? (at < FD_NINS ? wi[at] : -1) : what == 4 ? (at < FD_NMFX ? wm[at] : -1) : what == 5 ? (at < FD_NMOD ? wo[at] : -1) : at;
            if (to < 0)
                continue;                               /* (what reached a device left out goes with it) */
            m.inst = (m.inst & ~255u) | (uint32_t)to;
        }
        k->map[n++] = m;
    }
    k->nmap = (uint8_t)n;
    m_insert_pack(k), m_mfx_pack(k), m_mod_pack(k);     /* (m_mod_pack carries a modulator's mappings by its slot) */
}

int st_text_rack(const char *text, size_t n)
{
    char *keep;
    const jn *root = jopen(text, n, &keep);
    const int r = root && root->type == '{' && jnum(root, "rack", 0) == 1;
    jdone(keep);
    return r;
}

int st_text_effects(const char *text, size_t n)          /* an effects rack's text (281): how many effects it holds, 0 for another text */
{
    char *keep;
    const jn *root = jopen(text, n, &keep), *list = root && root->type == '{' && jnum(root, "effects", 0) == 1 ? jget(root, "devices") : 0, *d;
    int k = 0;
    char role[16];
    for (d = list && list->type == '[' ? list->child : 0; d; d = d->next)
        if (d->type == '{') {
            role[0] = 0, jstr(d, "role", role, sizeof role);
            k += !strcmp(role, "ins");
        }
    jdone(keep);
    return list ? (k ? k : -1) : 0;
}

int st_kit_parse(const char *text, size_t n, fd_project *p, int *left_out)
{
    char *keep, uid[40];
    const jn *root = jopen(text, n, &keep), *list = root && root->type == '{' && jnum(root, "feverdream-kit", 0) == 1 ? jget(root, "devices") : 0, *d;
    int left = 0;
    if (!list) {
        jdone(keep);
        return 0;
    }
    m_project_init(p);
    m_track_init(&p->t[0], 0, TY_KIT);
    for (d = list->child; d; d = d->next)               /* its devices of kinds this engine has not: counted, and left out */
        left += d->type == '{' && !type_named(d, uid, sizeof uid);
    g_lost = 0, g_top = 0, g_fmt = 3, g_notes = 0, g_nret = 0;
    read_devices(p, 0, list), m_lay_fix(&p->t[0]);
    read_maps(root, &p->t[0].mm, 1);
    retire_refs(p, 1);
    if (!jget(root, "dw"))                          /* a kit or a chain from before DRY/WET: its delays, reverbs and choruses as DRY/WET (233) */
        m_dw_convert(p);
    p->nattic = 0;
    place_pack(&p->t[0]);
    *left_out = left;
    jdone(keep);
    return 1;
}

/* A synth's chain's effects and mappings (docs/M0-AUDIT.md 139), into p's first track, a synth: its instrument is the
 * preset's, read by st_preset_parse. 0: the text is no chain; left_out: its effects of kinds this engine has not */
int st_chain_parse(const char *text, size_t n, fd_project *p, int *left_out)
{
    char *keep, uid[40];
    const jn *root = jopen(text, n, &keep), *list = root && root->type == '{' && jnum(root, "feverdream-preset", 0) == 1 && jnum(root, "chain", 0) == 1 ? jget(root, "devices") : 0, *d;
    int left = 0;
    if (!list || list->type != '[') {
        jdone(keep);
        return 0;
    }
    m_project_init(p);
    m_track_init(&p->t[0], 0, TY_SYNTH);
    memset(p->t[0].ins, 0, sizeof p->t[0].ins);         /* (only what the chain holds) */
    for (d = list->child; d; d = d->next)
        left += d->type == '{' && !type_named(d, uid, sizeof uid);
    g_lost = 0, g_top = 0, g_fmt = 3, g_notes = 0, g_nret = 0;
    read_devices(p, 0, list);
    read_maps(root, &p->t[0].mm, 1);
    retire_refs(p, 1);
    if (!jget(root, "dw"))                          /* a kit or a chain from before DRY/WET: its delays, reverbs and choruses as DRY/WET (233) */
        m_dw_convert(p);
    p->nattic = 0;
    place_pack(&p->t[0]);
    *left_out = left;
    jdone(keep);
    return 1;
}

int st_from_text(fd_project *p, const char *s, size_t n)
{
    char *text;
    if (n < 2 || n > 64u * 1024u * 1024u || !(text = malloc(n + 1)))
        return 0;
    memcpy(text, s, n);
    text[n] = 0;
    return parse(p, text, (long)n);
}
/* ------------------------------------------------------------------ what a project's text names that is not loaded
 * A device of a kind this version does not know is kept in the attic as the text it was read as (attic_add). Its
 * place and what it is called are read back from that text here: the label a track or a pad shows in its place,
 * "NEEDS MYCELIUM (mycelium.engine v1)". The name is the file's "name" where it has one (an outside device's, written
 * since its version 1, write_dev), else its uid. */
static int raw_str(const char *s, int n, const char *key, char *out, int cap)
{
    char k[24];
    const char *e = s + n, *at;
    int kl = snprintf(k, sizeof k, "\"%s\":", key), o = 0;
    out[0] = 0;
    for (at = s; at + kl <= e && strncmp(at, k, (size_t)kl); at++)
        ;
    if (at + kl > e)
        return 0;
    for (at += kl; at < e && *at == ' '; at++)
        ;
    if (at < e && *at == '"')
        for (at++; at < e && *at != '"' && o < cap - 1; at++)
            out[o++] = *at == '\\' && at + 1 < e ? *++at : *at;
    else
        for (; at < e && (*at == '-' || (*at >= '0' && *at <= '9')) && o < cap - 1; at++)
            out[o++] = *at;
    out[o] = 0;
    return o > 0;
}
static void needs_text(const char *s, int n, char *out, int cap)
{
    char uid[40], name[40], ver[12], type[12];
    raw_str(s, n, "uid", uid, sizeof uid), raw_str(s, n, "name", name, sizeof name);
    raw_str(s, n, "ver", ver, sizeof ver), raw_str(s, n, "type", type, sizeof type);
    for (int i = 0; name[i]; i++)
        name[i] = (char)toupper((unsigned char)name[i]);
    if (uid[0])
        snprintf(out, (size_t)cap, "NEEDS %s (%s v%s)", name[0] ? name : uid, uid, ver[0] ? ver : "1");
    else
        snprintf(out, (size_t)cap, "NEEDS A DEVICE OF A LATER VERSION (type %s v%s)", type[0] ? type : "?", ver[0] ? ver : "1");
}
int st_missing(const fd_project *p, int t, const char *role, int at, char *out, int cap)
{
    int i = 0, n = 0;
    if (out && cap > 0)
        out[0] = 0;
    while (i + 3 <= p->nattic) {
        const int who = (uint8_t)p->attic[i], len = (uint8_t)p->attic[i + 1] | (uint8_t)p->attic[i + 2] << 8;
        const char *s = p->attic + i + 3;
        char r[8], a[8];
        if (i + 3 + len > p->nattic)
            break;
        raw_str(s, len, "role", r, sizeof r), raw_str(s, len, "at", a, sizeof a);
        if (who == (t < 0 ? 255 : t) && (!role || !strcmp(r, role)) && (at < 0 || atoi(a) == at)) {
            if (!n && out && cap > 0)
                needs_text(s, len, out, cap);
            n++;
        }
        i += 3 + len;
    }
    return n;
}

/* ------------------------------------------------------------------ a project checked (tools/check.c)
 * The text is read as the engine reads it, written back, and every value of the file looked for in what was
 * written: what is not there was left out (past a limit, or a place that does not exist), what differs was clamped or
 * changed on the way in. A key the file has and the writer leaves out is only a loss when its value is not nothing (0,
 * "", []: the writer leaves those out). Items of a list are found by what they are: a clip by "i", a device by its
 * role, place and kind; a list of lists (notes, trigs, locks, maps) as a bag, each found once; "items" in fours. A
 * trig as the engine's default is never written, so is never missing. */
typedef struct { char *buf; int len, cap, lines, lost, changed, unread; } ck_out;
static void ck_line(ck_out *o, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void ck_line(ck_out *o, const char *fmt, ...)
{
    va_list ap;
    int n;
    if (++o->lines > 400)
        return;
    if (o->len + 600 > o->cap) {
        char *b = realloc(o->buf, (size_t)(o->cap = o->cap * 2 + 4096));
        if (!b)
            return;
        o->buf = b;
    }
    va_start(ap, fmt);
    n = vsnprintf(o->buf + o->len, (size_t)(o->cap - o->len - 2), fmt, ap);
    va_end(ap);
    o->len += n < o->cap - o->len - 2 ? n : o->cap - o->len - 3;
    o->buf[o->len++] = '\n', o->buf[o->len] = 0;
}
static int ck_nothing(const jn *a)
{
    return (a->type == 'n' && a->num == 0) || (a->type == 's' && !a->slen) || ((a->type == '[' || a->type == '{') && !a->child);
}
static int ck_num_same(double a, double b) { const double d = a - b; return (d < 0 ? -d : d) <= 6e-5 + 1e-4 * (a < 0 ? -a : a); }
static int ck_same(const jn *a, const jn *b)
{
    const jn *x, *y;
    if (a->type != b->type)
        return 0;
    if (a->type == 'n')
        return ck_num_same(a->num, b->num);
    if (a->type == 's')
        return a->slen == b->slen && !memcmp(a->str, b->str, (size_t)a->slen);
    for (x = a->child, y = b->child; x && y; x = x->next, y = y->next)
        if (!ck_same(x, y))
            return 0;
    for (; x; x = x->next)                              /* (what the writer leaves off the end is nothing) */
        if (!ck_nothing(x))
            return 0;
    return 1;
}
static const char *ck_raw(const jn *a, char *b, int cap)
{
    int n = a->rawlen < cap - 4 ? a->rawlen : cap - 4, i, o = 0;
    for (i = 0; i < n; i++)
        b[o++] = a->raw[i] == '\n' ? ' ' : a->raw[i];
    if (n < a->rawlen)
        b[o++] = '.', b[o++] = '.', b[o++] = '.';
    b[o] = 0;
    return b;
}
static void ck_key(const jn *e, int by, char *k, int cap)        /* by 1: a clip's "i"; 2: a device's role, place and kind */
{
    char r[8] = "", u[40] = "";
    if (by == 1) {
        snprintf(k, (size_t)cap, "i=%g", jnum(e, "i", -1));
        return;
    }
    jstr(e, "role", r, sizeof r), jstr(e, "uid", u, sizeof u);
    if (u[0])
        snprintf(k, (size_t)cap, "%s %g %s", r, jnum(e, "at", 0), u);
    else
        snprintf(k, (size_t)cap, "%s %g type %g", r, jnum(e, "at", 0), jnum(e, "type", 0));
}
static int ck_trig_default(const jn *a)
{
    double v[8];
    return jarr(a, v, 8) == 7 && v[1] == 100 && !v[2] && v[3] == 1 && !v[4] && v[5] == 1 && !v[6];
}
static void ck_walk(ck_out *o, const jn *a, const jn *b, char *path, int plen, int top);
static void ck_list(ck_out *o, const jn *a, const jn *b, char *path, int plen)
{
    const jn *x, *y, *first = a->child;
    const int arr = plen >= 6 && !strcmp(path + plen - 6, ".items"), trigs = plen >= 6 && !strcmp(path + plen - 6, ".trigs");
    char raw[96];
    int nb = 0, i;
    for (y = b->child; y; y = y->next)
        nb++;
    if (!first)
        return;
    if (first->type == '{') {                           /* items found by what they are */
        const int by = jget(first, "i") ? 1 : jget(first, "role") ? 2 : 0;
        uint8_t *used = calloc((size_t)nb + 1, 1);
        for (x = a->child, i = 0; x; x = x->next, i++) {
            char k[64], kb[64];
            int j = 0, n;
            const jn *hit = 0;
            if (by)
                ck_key(x, by, k, sizeof k);
            else
                snprintf(k, sizeof k, "%d", i);
            for (y = b->child; y; y = y->next, j++) {
                if (used && used[j])
                    continue;
                if (by)
                    ck_key(y, by, kb, sizeof kb);
                if (by ? !strcmp(k, kb) : j == i) {
                    hit = y;
                    if (used) used[j] = 1;
                    break;
                }
            }
            n = snprintf(path + plen, (size_t)(255 - plen), "[%s]", k);
            if (!hit) {
                o->lost++;
                ck_line(o, "left out: %s  %s", path, ck_raw(x, raw, 80));
            } else
                ck_walk(o, x, hit, path, plen + (n < 255 - plen ? n : 0), 0);
            path[plen] = 0;
        }
        free(used);
        return;
    }
    if (first->type == '[' || arr) {                    /* a bag: each of the file's found once in what was written */
        int missed = 0, total = 0;
        const jn *ex = 0;
        uint8_t *used = calloc((size_t)nb + 1, 1);
        if (arr) {                                      /* (items is flat: sixteenth, sixteenths, clip, start in it; each four found in the four written) */
            int k;
            for (x = a->child; x; x = x->next)
                total++;
            total /= 4;
            for (x = a->child; x && x->next && x->next->next && x->next->next->next; x = x->next->next->next->next) {
                int found = 0;
                for (y = b->child, k = 0; y && y->next && y->next->next && y->next->next->next && !found; y = y->next->next->next->next, k++)
                    if (!(used && used[k]) && ck_num_same(x->num, y->num) && ck_num_same(x->next->num, y->next->num) && ck_num_same(x->next->next->num, y->next->next->num)
                        && ck_num_same(x->next->next->next->num, y->next->next->next->num))
                        found = 1, used ? used[k] = 1 : 0;
                if (!found && !missed++)
                    ex = x;
            }
            if (missed) {
                o->lost += missed;
                ck_line(o, "left out: %s: %d of %d items as written, the first at sixteenth %g (%g sixteenths, clip %g)", path, missed, total, ex->num, ex->next->num, ex->next->next->num);
            }
            free(used);
            return;
        }
        for (x = a->child; x; x = x->next) {
            int j = 0, found = 0;
            total++;
            if (trigs && ck_trig_default(x))
                continue;
            for (y = b->child; y && !found; y = y->next, j++)
                if (!(used && used[j]) && ck_same(x, y))
                    found = 1, used ? used[j] = 1 : 0;
            if (!found && !missed++)
                ex = x;
        }
        if (missed) {
            o->lost += missed;
            ck_line(o, "left out or changed: %s: %d of %d not kept as written, the first %s", path, missed, total, ck_raw(ex, raw, 80));
        }
        free(used);
        return;
    }
    for (x = a->child, y = b->child, i = 0; x; x = x->next, y = y ? y->next : 0, i++) {     /* numbers and words, by place */
        const int n = snprintf(path + plen, (size_t)(255 - plen), "[%d]", i);
        if (!y) {
            if (!ck_nothing(x))
                o->lost++, ck_line(o, "left out: %s  %s", path, ck_raw(x, raw, 80));
        } else
            ck_walk(o, x, y, path, plen + (n < 255 - plen ? n : 0), 0);
        path[plen] = 0;
    }
}
static void ck_walk(ck_out *o, const jn *a, const jn *b, char *path, int plen, int top)
{
    static const char *const SKIP[] = { "feverdream", "nextid", "midi", "end", 0 };      /* the project's own: the format and the next id move on by design */
    char ra[96], rb[96];
    const jn *x;
    if (a->type == '{' && b->type == '{') {
        for (x = a->child; x; x = x->next) {
            const jn *y;
            char key[48];
            int i, skip = 0, n;
            snprintf(key, sizeof key, "%.*s", x->klen < 47 ? x->klen : 47, x->key);
            for (i = 0; top && SKIP[i]; i++)
                skip |= !strcmp(key, SKIP[i]);
            if (skip)
                continue;
            y = jget(b, key);
            n = snprintf(path + plen, (size_t)(255 - plen), "%s%s", plen ? "." : "", key);
            if (!y && (!strcmp(key, "arr") || !strcmp(key, "loopa") || !strcmp(key, "loopn")) && jget(b, !strcmp(key, "arr") ? "items" : "loop")) {
                if (!strcmp(key, "arr")) {               /* a file from before the timeline went by sixteenths: its items in bars, read as sixteenths */
                    const jn *it = jget(b, "items"), *z;
                    int na = 0, nb = 0;
                    for (z = x->child; z; z = z->next)
                        na++;
                    for (z = it->child; z; z = z->next)
                        nb++;
                    if (nb / 4 < na / 3)
                        o->lost += na / 3 - nb / 4, ck_line(o, "left out: %s: %d of %d items as written (read in sixteenths)", path, na / 3 - nb / 4, na / 3);
                }
                path[plen] = 0;
                continue;
            }
            if (!y) {
                if (!ck_nothing(x))
                    o->unread++, ck_line(o, "not read: %s  %s", path, ck_raw(x, ra, 80));
            } else if (!strcmp(key, "ver") && x->type == 'n' && y->type == 'n' && y->num > x->num)
                ck_line(o, "note: %s: version %g in the file, read as version %g (brought up to date)", path, x->num, y->num);
            else
                ck_walk(o, x, y, path, plen + (n < 255 - plen ? n : 0), 0);
            path[plen] = 0;
        }
        return;
    }
    if (a->type == '[' && b->type == '[') {
        ck_list(o, a, b, path, plen);
        return;
    }
    if (!ck_same(a, b))
        o->changed++, ck_line(o, "changed: %s: %s in the file, %s kept", path, ck_raw(a, ra, 60), ck_raw(b, rb, 60));
}
/* the devices of a list that are not loaded here, each a line */
static int ck_missing(ck_out *o, const jn *list, const char *where)
{
    const jn *d;
    int n = 0;
    for (d = list ? list->child : 0; d; d = d->next) {
        char uid[40], role[8] = "", text[120];
        if (d->type != '{' || type_named(d, uid, sizeof uid))
            continue;
        jstr(d, "role", role, sizeof role);
        needs_text(d->raw, d->rawlen, text, sizeof text);
        ck_line(o, "missing device: %s, %s %g: %s. Kept as text and written back unchanged; it plays nothing here", where, role, jnum(d, "at", 0), text + 6);
        n++;
    }
    return n;
}
char *st_check(const char *s, size_t n, int *counts)
{
    ck_out o = { 0 };
    fd_project *p = malloc(sizeof *p);
    char *back = 0, *ta = 0, *tb = 0, path[256] = "";
    size_t nb = 0;
    const jn *ra, *rb, *t;
    int i, missing = 0;
    counts[0] = counts[1] = counts[2] = counts[3] = 0;
    o.buf = malloc((size_t)(o.cap = 8192)), o.buf[0] = 0;
    if (!p || !st_from_text(p, s, n)) {
        counts[3] = 1;
        ck_line(&o, "not a project: the text is not a Feverdream project.json this version reads");
        free(p);
        return o.buf;
    }
    back = st_to_text(p, &nb);
    ta = malloc(n + 1), tb = malloc(nb + 1);
    g_cap = (int)((n + nb) / 2) + 128, g_np = 0;
    g_pool = malloc(sizeof(jn) * (size_t)g_cap);
    if (!back || !ta || !tb || !g_pool) {
        counts[3] = 1;
        ck_line(&o, "out of memory");
        goto done;
    }
    memcpy(ta, s, n), ta[n] = 0, memcpy(tb, back, nb), tb[nb] = 0;
    g_p = ta, ra = jval();
    g_p = tb, rb = jval();
    if (!ra || !rb) {
        counts[3] = 1;
        ck_line(&o, "the file could not be read as JSON past some point");
        goto done;
    }
    missing += ck_missing(&o, jget(ra, "devices"), "the project");
    for (t = jget(ra, "tracks") ? jget(ra, "tracks")->child : 0, i = 0; t; t = t->next, i++) {
        char w[16];
        snprintf(w, sizeof w, "track %d", i + 1);
        missing += ck_missing(&o, jget(t, "devices"), w);
    }
    if (st_lost())
        ck_line(&o, "left out: %d device%s of kinds not loaded here, past the room kept for them (%d bytes)", st_lost(), st_lost() == 1 ? "" : "s", FD_ATTIC);
    if (st_notes() & 8)
        ck_line(&o, "left out: not all of an older file's sends to its third return could become choruses");
    ck_walk(&o, ra, rb, path, 0, 1);
    counts[0] = o.lost + o.unread + (st_notes() & 8 ? 1 : 0), counts[1] = o.changed, counts[2] = missing;
    if (o.lines > 400) {
        const int more = o.lines - 400;
        o.lines = 0;
        ck_line(&o, "(and %d lines more)", more);
    }
done:
    free(g_pool), g_pool = 0;
    free(ta), free(tb), free(back), free(p);
    return o.buf;
}

#ifndef FD_NO_FS
static int load_file(fd_project *p, const char *path);
/* which file the project came from at the last st_load: 0 its own, 1 the one kept from the save before (its own was
 * missing or would not parse), 2 the place it was kept before a project had a folder, -1 none */
static int g_from = -1;
int st_loaded_from(void) { return g_from; }
int st_load(fd_project *p)
{
    char path[448];
    g_from = -1;
    if (!g_dir[0])
        return 0;
    snprintf(path, sizeof path, "%s/project.json", so_dir());
    g_file_ok = 0;
    if (load_file(p, path))
        return g_file_ok = 1, g_file_fmt = g_text_fmt, g_from = 0, 1;
    snprintf(path, sizeof path, "%s/project.json.bak", so_dir());      /* the save before: the power went, or the file was spoiled */
    if (load_file(p, path))
        return g_from = 1, 1;
    snprintf(path, sizeof path, "%s/project.json", g_dir);              /* from before a project had a folder: read where it was, and left there */
    if (load_file(p, path))
        return g_from = 2, 1;
    return 0;
}
static int load_file(fd_project *p, const char *path)
{
    char *text;
    FILE *f;
    long sz;
    if (!(f = fopen(path, "rb")))
        return 0;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 2 || sz > 64 * 1024 * 1024 || !(text = malloc((size_t)sz + 1))) {
        fclose(f);
        return 0;
    }
    sz = (long)fread(text, 1, (size_t)sz, f);
    text[sz] = 0;
    fclose(f);
    return parse(p, text, sz);
}

/* ------------------------------------------------------------------ the samples to choose from */
static int cmp(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }
static int cmp_nocase(const void *a, const void *b) { const int c = strcasecmp((const char *)a, (const char *)b); return c ? c : strcmp((const char *)a, (const char *)b); }

static int scan(const char *dir, char names[][160], int n, int max, int depth)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    if (!d)
        return n;
    while ((e = readdir(d)) && n < max) {
        char p[400];
        struct stat st;
        const char *dot;
        if (e->d_name[0] == '.')
            continue;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (stat(p, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth < 4)
                n = scan(p, names, n, max, depth + 1);
            continue;
        }
        dot = strrchr(e->d_name, '.');
        if (dot && (!strcmp(dot, ".wav") || !strcmp(dot, ".WAV")) && strlen(p) < 160)
            snprintf(names[n++], 160, "%s", p);
    }
    closedir(d);
    return n;
}

/* ------------------------------------------------------------------ the person's own presets and kits, on this host's disk
 * (docs/M0-AUDIT.md 44). They belong to no project. A preset is <data>/presets/<DEVICE>/<NAME>.json: the preset's own
 * text, which a page takes in as it is. A kit is <data>/kits/<NAME>/kit.json, the kit's own text, with the sounds it
 * would otherwise lose in sounds/ beside it. In a file's name a space is an underscore; nothing but letters, figures,
 * the underscore and the dash is let into one, so no name leads out of its folder. */
static void lib_file(char *out, int cap, const char *name)
{
    int n = 0;
    for (; *name && n < cap - 1; name++) {
        const char c = *name;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')
            out[n++] = c;
        else if (c == ' ' || c == '_')
            out[n++] = '_';
    }
    out[n] = 0;
}
/* <data>/<sub>, every part of sub made a file's name; 0: there is no data folder */
int st_lib_dir(const char *sub, char *out, int cap)
{
    char part[48];
    int n;
    if (!g_dir[0])
        return 0;
    n = snprintf(out, (size_t)cap, "%s", g_dir);
    while (sub && *sub && n < cap - 50) {
        const char *sl = strchr(sub, '/');
        char raw[48];
        snprintf(raw, sizeof raw, "%.*s", (int)(sl ? sl - sub : (long)strlen(sub)), sub);
        lib_file(part, sizeof part, raw);
        if (part[0])
            n += snprintf(out + n, (size_t)(cap - n), "/%s", part);
        sub = sl ? sl + 1 : 0;
    }
    return 1;
}
static void lib_mkdirs(char *path)                      /* every folder on the way to it */
{
    char *p;
    for (p = path + 1; *p; p++)
        if (*p == '/') {
            *p = 0, mkdir(path, 0755), *p = '/';
        }
    mkdir(path, 0755);
}
/* what is in <data>/<sub>: its .json files (dirs 0) or its folders (dirs 1), by name without the ending, a space where
 * the file has an underscore, in order */
int st_lib_list(const char *sub, int dirs, char names[][160], int max)
{
    char dir[400], p[600];
    DIR *d;
    struct dirent *e;
    int n = 0, i;
    if (!st_lib_dir(sub, dir, sizeof dir) || !(d = opendir(dir)))
        return 0;
    while ((e = readdir(d)) && n < max) {
        struct stat st;
        const char *dot = strrchr(e->d_name, '.');
        if (e->d_name[0] == '.' || strlen(e->d_name) > 60)
            continue;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (stat(p, &st) != 0 || (dirs ? !S_ISDIR(st.st_mode) : !(S_ISREG(st.st_mode) && dot && (!strcmp(dot, ".json") || !strcmp(dot, ".fizzsnd")))))
            continue;                                   /* (a .fizzsnd: a sound of FIZZ's, which is a preset of FM TONE's) */
        snprintf(names[n], 160, "%.*s", dirs ? 60 : (int)(dot - e->d_name), e->d_name);
        for (i = 0; names[n][i]; i++)
            if (names[n][i] == '_')
                names[n][i] = ' ';
        n++;
    }
    closedir(d);
    qsort(names, (size_t)n, 160, cmp);
    return n;
}
/* a name nothing there has yet: BASE 1, BASE 2, and so on. 0: none of the first 999 is free */
int st_lib_free(const char *sub, int dirs, const char *base, char *out, int cap)
{
    char dir[400], p[600], f[48], b[24];
    struct stat st;
    int i;
    snprintf(b, sizeof b, "%.8s", base);
    if (!st_lib_dir(sub, dir, sizeof dir))
        return 0;
    for (i = 1; i < 1000; i++) {
        snprintf(out, (size_t)cap, "%s %d", b, i);
        lib_file(f, sizeof f, out);
        snprintf(p, sizeof p, "%s/%s%s", dir, f, dirs ? "" : ".json");
        if (stat(p, &st) != 0)
            return 1;
    }
    return 0;
}
int st_lib_write(const char *sub, const char *name, const char *text, size_t n)
{
    char dir[400], f[48], path[600], tmp[620];
    FILE *o;
    lib_file(f, sizeof f, name);
    if (!f[0] || !st_lib_dir(sub, dir, sizeof dir))
        return 0;
    lib_mkdirs(dir);
    snprintf(path, sizeof path, "%s/%s.json", dir, f);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!(o = fopen(tmp, "w")))
        return 0;
    if (fwrite(text, 1, n, o) != n || fflush(o) != 0 || fsync(fileno(o)) != 0) {
        fclose(o), unlink(tmp);
        return 0;
    }
    if (fclose(o) != 0 || rename(tmp, path) != 0) {
        unlink(tmp);
        return 0;
    }
    return 1;
}
char *st_lib_read(const char *sub, const char *name, size_t *n)
{
    char dir[400], f[48], path[600], *b;
    FILE *o;
    long sz;
    lib_file(f, sizeof f, name);
    if (!f[0] || !st_lib_dir(sub, dir, sizeof dir))
        return 0;
    snprintf(path, sizeof path, "%s/%s.json", dir, f);
    if (!(o = fopen(path, "r"))) {                      /* a sound of FIZZ's, under the name FIZZ's own pages gave its file */
        DIR *dd = opendir(dir);
        struct dirent *e;
        while (dd && !o && (e = readdir(dd))) {
            const char *dot = strrchr(e->d_name, '.');
            char stem[64], g[48];
            if (!dot || strcmp(dot, ".fizzsnd") || dot - e->d_name > 60)
                continue;
            snprintf(stem, sizeof stem, "%.*s", (int)(dot - e->d_name), e->d_name);
            lib_file(g, sizeof g, stem);
            if (!strcmp(g, f)) {
                snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
                o = fopen(path, "r");
            }
        }
        if (dd)
            closedir(dd);
    }
    if (!o)
        return 0;
    fseek(o, 0, SEEK_END), sz = ftell(o), fseek(o, 0, SEEK_SET);
    if (sz < 2 || sz > 4 * 1024 * 1024 || !(b = malloc((size_t)sz + 1))) {
        fclose(o);
        return 0;
    }
    *n = fread(b, 1, (size_t)sz, o), b[*n] = 0;
    fclose(o);
    return b;
}
/* one preset's file taken away; or with kit 1 a kit's folder: its text, the sounds beside it, and the folder */
int st_lib_remove(const char *sub, const char *name, int kit)
{
    char dir[400], f[48], path[600];
    lib_file(f, sizeof f, name);
    if (!f[0] || !st_lib_dir(sub, dir, sizeof dir))
        return 0;
    if (!kit) {
        snprintf(path, sizeof path, "%s/%s.json", dir, f);
        return unlink(path) == 0;
    }
    {
        char kd[460], sd[480];
        DIR *d;
        struct dirent *e;
        snprintf(kd, sizeof kd, "%s/%s", dir, f);
        snprintf(sd, sizeof sd, "%s/sounds", kd);
        if ((d = opendir(sd))) {
            while ((e = readdir(d))) {
                const char *dot = strrchr(e->d_name, '.');
                if (e->d_name[0] != '.' && dot && !strcmp(dot, ".wav") && strlen(e->d_name) < 64) {
                    snprintf(path, sizeof path, "%s/%s", sd, e->d_name);
                    unlink(path);
                }
            }
            closedir(d);
            rmdir(sd);
        }
        snprintf(path, sizeof path, "%s/kit.json", kd);
        unlink(path);
        return rmdir(kd) == 0;
    }
}

/* ------------------------------------------------------------------ the host's own settings (docs/M0-AUDIT.md 46)
 * What is the person's on this machine and no project's: how it speaks, and how the pads answer the hand. <data>/settings.json. -1: not kept yet */
static int setting_num(const char *key)
{
    char p[340], *text, *keep;
    const jn *root;
    FILE *f;
    long sz;
    int v = -1;
    if (!g_dir[0])
        return -1;
    snprintf(p, sizeof p, "%s/settings.json", g_dir);
    if (!(f = fopen(p, "r")))
        return -1;
    fseek(f, 0, SEEK_END), sz = ftell(f), fseek(f, 0, SEEK_SET);
    if (sz < 2 || sz > 65536 || !(text = malloc((size_t)sz + 1))) {
        fclose(f);
        return -1;
    }
    sz = (long)fread(text, 1, (size_t)sz, f), text[sz] = 0;
    fclose(f);
    if ((root = jopen(text, (size_t)sz, &keep)) && root->type == '{' && jnum(root, "feverdream-settings", 0) == 1)
        v = (int)jnum(root, key, -1);
    jdone(keep);
    free(text);
    return v;
}
int st_setting_speech(void)
{
    const int v = setting_num("speech");
    return v < 0 || v > 2 ? -1 : v;
}
/* how the pads answer the hand (docs/M0-AUDIT.md 89), as the controls pack it (c_padfn_pack); -1: not kept yet */
int st_setting_pads(void)
{
    const int v = setting_num("pads");
    return v < 0 || v > 4095 ? -1 : v;
}
/* the host's further settings (docs/M0-AUDIT.md 99), as the controls pack them (c_more_pack); -1: not kept yet */
int st_setting_more(void)
{
    const int v = setting_num("more");
    return v < 0 || v > 65535 ? -1 : v;
}
int st_settings_keep(int mode, int pads, int more)
{
    char p[340], tmp[360];
    FILE *f;
    int ok;
    if (!g_dir[0])
        return 0;
    snprintf(p, sizeof p, "%s/settings.json", g_dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    if (!(f = fopen(tmp, "w")))
        return 0;
    ok = fprintf(f, "{\"feverdream-settings\":1,\"speech\":%d,\"pads\":%d,\"more\":%d}\n", mode < 0 ? 0 : mode > 2 ? 2 : mode, pads & 4095, more & 65535) > 0 && fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (fclose(f) != 0 || !ok || rename(tmp, p) != 0) {
        unlink(tmp);
        return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ the projects (docs/M0-AUDIT.md 45)
 * A folder each under <data>/projects, holding project.json and sounds/. These read and write folders only; whoever
 * calls them sees that nothing is being saved meanwhile (core/app.c). */
/* the folders that hold a project, and the open one whether it has been saved yet or not, in order */
/* a project's colour (docs/M0-AUDIT.md 99), read from the head of its file: 0 when it has none or cannot be read */
int st_project_colour(const char *name) { return st_project_colour_kept(name, st_project_colour_file(name)); }
/* .. given the colour its file has, read before (the Move's Projects list reads every row's with the lock not held,
 * docs/M0-AUDIT.md 484): the open one's is the project's own, as it is now. Under the lock */
int st_project_colour_kept(const char *name, int file_col)
{
    if (!g_dir[0] || !name || !st_project_named(name))
        return 0;
    if (!strcmp(name, g_open))
        return P.col & 15;
    return file_col;
}
/* .. and what its file says, whatever project is open: reads the file and nothing the control thread changes, so any thread */
int st_project_colour_file(const char *name)
{
    char p[600], head[700];
    const char *q;
    FILE *f;
    size_t n;
    if (!g_dir[0] || !name || !st_project_named(name))
        return 0;
    snprintf(p, sizeof p, "%s/projects/%.40s/project.json", g_dir, name);
    if (!(f = fopen(p, "r")))
        return 0;
    n = fread(head, 1, sizeof head - 1, f), head[n] = 0;
    fclose(f);
    return (q = strstr(head, "\"col\":")) ? atoi(q + 6) & 15 : 0;
}
int st_project_list(char names[][160], int max) { return st_project_list_of(names, max, g_open); }
/* .. with the open project's name given: copied by whoever asks, under the lock, so that the folder is read with the
 * lock not held (docs/M0-AUDIT.md 483). The data folder is set once, at the start */
int st_project_list_of(char names[][160], int max, const char *open_name)
{
    char dir[340], p[600];
    DIR *d;
    struct dirent *e;
    int n = 0, i, open = 0;
    if (!g_dir[0])
        return 0;
    snprintf(dir, sizeof dir, "%s/projects", g_dir);
    if ((d = opendir(dir))) {
        while ((e = readdir(d)) && n < max - 1) {
            struct stat st;
            if (!st_project_named(e->d_name))
                continue;
            snprintf(p, sizeof p, "%s/%.40s/project.json", dir, e->d_name);     /* (a name a project can have is at most forty long) */
            if (stat(p, &st) != 0 && strcmp(e->d_name, open_name))
                continue;
            snprintf(names[n++], 160, "%.40s", e->d_name);
        }
        closedir(d);
    }
    for (i = 0; i < n; i++)
        open |= !strcmp(names[i], open_name);
    if (!open && n < max)
        snprintf(names[n++], 160, "%s", open_name);
    qsort(names, (size_t)n, 160, cmp_nocase);
    return n;
}
/* a folder no project has yet: BASE_1, BASE_2, and so on. The base is cut to 36, so that the longest name, 40, keeps
 * all but its last four with _999 (607; it was 20) */
int st_project_free(const char *base, char *out, int cap)
{
    char p[600];
    struct stat st;
    int i;
    for (i = 1; g_dir[0] && i < 1000; i++) {
        snprintf(out, (size_t)cap, "%.36s_%d", base, i);
        snprintf(p, sizeof p, "%s/projects/%s", g_dir, out);
        if (st_project_named(out) && stat(p, &st) != 0)
            return 1;
    }
    return 0;
}
/* a project's safety copy opened as one of its own: NAME_SAFE, else NAME_SAFE_1, _2 (docs/M0-AUDIT.md 607). NAME is cut
 * so that _SAFE is never cut: to 35 alone, to 31 numbered; and a _ or - the cut leaves at its end goes, so that it never
 * reads NAME__SAFE */
static void safe_base(const char *name, int keep, char *out, int cap)
{
    int n;
    snprintf(out, (size_t)cap, "%.*s", keep, name);
    n = (int)strlen(out);
    if (n < (int)strlen(name))
        while (n > 1 && (out[n - 1] == '_' || out[n - 1] == '-'))
            out[--n] = 0;
    snprintf(out + n, (size_t)(cap - n), "_SAFE");
}
int st_project_safe_free(const char *name, char *out, int cap)
{
    char base[64], p[600];
    struct stat st;
    int i;
    if (!g_dir[0])
        return 0;
    safe_base(name, 35, out, cap);
    snprintf(p, sizeof p, "%s/projects/%s", g_dir, out);
    if (st_project_named(out) && stat(p, &st) != 0)
        return 1;
    safe_base(name, 31, base, sizeof base);
    for (i = 1; i < 1000; i++) {
        snprintf(out, (size_t)cap, "%s_%d", base, i);
        snprintf(p, sizeof p, "%s/projects/%s", g_dir, out);
        if (st_project_named(out) && stat(p, &st) != 0)
            return 1;
    }
    return 0;
}
/* a project's folder, whether it is there or not; 0: no such name */
int st_project_dir(const char *name, char *out, int cap)
{
    if (!g_dir[0] || !st_project_named(name))
        return 0;
    return snprintf(out, (size_t)cap, "%s/projects/%s", g_dir, name) < cap;
}
/* The host is pointed at a project's folder, made if need be, and the folder is noted as the open one. whole: its file
 * is known to be a whole project (it has just been read), so the next save keeps it as the one before */
int st_project_open(const char *name, int whole)
{
    char p[600], tmp[620];
    FILE *f;
    if (!g_dir[0] || !st_project_named(name))
        return 0;
    snprintf(p, sizeof p, "%s/projects/%s", g_dir, name);
    so_set_dir(p);
    snprintf(g_open, sizeof g_open, "%s", name);
    g_file_ok = whole, g_file_fmt = whole ? g_text_fmt : 0;
    snprintf(p, sizeof p, "%s/projects/.open", g_dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    if ((f = fopen(tmp, "w"))) {
        const int ok = fprintf(f, "%s\n", name) > 0 && fflush(f) == 0 && fsync(fileno(f)) == 0;
        if (fclose(f) == 0 && ok)
            rename(tmp, p);
        else
            unlink(tmp);
    }
    return 1;
}
/* a project's file as text, from malloc; 0: there is none to read */
static char *project_text(const char *name, const char *file, size_t *n);
char *st_project_text(const char *name, size_t *n) { return project_text(name, "project.json", n); }
/* .. its safety copy's (project.json.opened, st_project_keep_opened) */
char *st_project_opened_text(const char *name, size_t *n) { return project_text(name, "project.json.opened", n); }
/* 1: that project has a safety copy */
int st_project_has_opened(const char *name)
{
    char p[600];
    if (!g_dir[0] || !st_project_named(name))
        return 0;
    snprintf(p, sizeof p, "%s/projects/%s/project.json.opened", g_dir, name);
    return access(p, F_OK) == 0;
}
static char *project_text(const char *name, const char *file, size_t *n)
{
    char p[600], *b;
    FILE *f;
    long sz;
    if (!g_dir[0] || !st_project_named(name))
        return 0;
    snprintf(p, sizeof p, "%s/projects/%s/%s", g_dir, name, file);
    if (!(f = fopen(p, "r")))
        return 0;
    fseek(f, 0, SEEK_END), sz = ftell(f), fseek(f, 0, SEEK_SET);
    if (sz < 2 || sz > 16 * 1024 * 1024 || !(b = malloc((size_t)sz + 1))) {
        fclose(f);
        return 0;
    }
    *n = fread(b, 1, (size_t)sz, f), b[*n] = 0;
    fclose(f);
    return b;
}
/* The safety copy (docs/M0-AUDIT.md 607): the open project's file as it is on the disk when it is opened, kept as
 * project.json.opened before the first save of that opening can write anything. Later saves never touch it (they write
 * beside the file and rename: the copy, a second name of the same file where the disk allows, keeps what it held); the
 * next opening of the project replaces it. Called only when the file has just been read whole: never from a file that
 * would not open, nor for a project with no file yet. Written as st_save writes, under a temporary name made to reach
 * the disk first. 1: it is kept */
int st_project_keep_opened(void)
{
    char path[440], tmp[460], keep[460];
    int ok = 0, dir;
    if (!g_dir[0] || !so_dir()[0])
        return 0;
    snprintf(path, sizeof path, "%s/project.json", so_dir());
    snprintf(tmp, sizeof tmp, "%s.opened.tmp", path);
    snprintf(keep, sizeof keep, "%s.opened", path);
    if (access(path, F_OK) != 0)
        return 0;
    unlink(tmp);
    if (link(path, tmp) == 0)                           /* (the file itself already reached the disk when it was saved) */
        ok = 1;
    else {                                              /* a disk with no second names: a copy */
        char buf[16384];
        FILE *a = fopen(path, "rb"), *b = a ? fopen(tmp, "wb") : 0;
        size_t n;
        ok = a && b;
        while (ok && (n = fread(buf, 1, sizeof buf, a)) > 0)
            ok = fwrite(buf, 1, n, b) == n;
        ok = ok && !ferror(a) && fflush(b) == 0 && fsync(fileno(b)) == 0;
        if (b && fclose(b) != 0)
            ok = 0;
        if (a)
            fclose(a);
    }
    if (!ok || rename(tmp, keep) != 0) {
        unlink(tmp);
        return 0;
    }
    if ((dir = open(so_dir(), O_RDONLY)) >= 0) {
        fsync(dir);
        close(dir);
    }
    return 1;
}
/* the open project's folder copied into a new one: its file and its stored sounds. It must have been saved first */
int st_project_copy(const char *to)
{
    char a[700], b[700];
    if (!g_dir[0] || !st_project_named(to) || !strcmp(to, g_open))
        return 0;
    snprintf(b, sizeof b, "%s/projects/%s", g_dir, to);
    if (mkdir(b, 0755) != 0)
        return 0;
    snprintf(a, sizeof a, "%s/project.json", so_dir());
    snprintf(b, sizeof b, "%s/projects/%s/project.json", g_dir, to);
    if (!so_copy_file(a, b))
        return 0;
    snprintf(a, sizeof a, "%s/sounds", so_dir());
    snprintf(b, sizeof b, "%s/projects/%s/sounds", g_dir, to);
    mkdir(b, 0755);
    so_copy_wavs(a, b);
    return 1;
}
/* the open project's folder given another name, and the host pointed at it. It must have been saved first */
int st_project_rename(const char *to)
{
    char a[700], b[700];
    struct stat st;
    if (!g_dir[0] || !st_project_named(to) || !strcmp(to, g_open))
        return 0;
    snprintf(a, sizeof a, "%s/projects/%s", g_dir, g_open);
    snprintf(b, sizeof b, "%s/projects/%s", g_dir, to);
    if (stat(b, &st) == 0 || rename(a, b) != 0)
        return 0;
    return st_project_open(to, 1);
}
/* 1: a project has that name already */
int st_project_exists(const char *name)
{
    char p[700];
    struct stat st;
    if (!g_dir[0] || !st_project_named(name))
        return 0;
    snprintf(p, sizeof p, "%s/projects/%s", g_dir, name);
    return stat(p, &st) == 0;
}
/* a project forgotten: its file, the one before it, its safety copy, its stored sounds and its folder. Never the open one */
int st_project_remove(const char *name)
{
    char dir[600], p[700];
    DIR *d;
    struct dirent *e;
    if (!g_dir[0] || !st_project_named(name) || !strcmp(name, g_open))
        return 0;
    snprintf(dir, sizeof dir, "%s/projects/%s", g_dir, name);
    snprintf(p, sizeof p, "%s/sounds", dir);
    if ((d = opendir(p))) {
        while ((e = readdir(d))) {
            const char *dot = strrchr(e->d_name, '.');
            if (e->d_name[0] != '.' && dot && !strcmp(dot, ".wav") && strlen(e->d_name) < 64) {
                snprintf(p, sizeof p, "%s/sounds/%s", dir, e->d_name);
                unlink(p);
            }
        }
        closedir(d);
        snprintf(p, sizeof p, "%s/sounds", dir);
        rmdir(p);
    }
    if ((d = opendir(dir))) {                           /* project.json and all that is kept beside it: .bak, .opened, .format3, .unread1 (with one left the folder stayed, and the project's name with it: 606) */
        while ((e = readdir(d)))
            if (!strncmp(e->d_name, "project.json", 12) && strlen(e->d_name) < 64)
                snprintf(p, sizeof p, "%s/%s", dir, e->d_name), unlink(p);
        closedir(d);
    }
    return rmdir(dir) == 0;
}

int st_list_samples(char names[][160], int max)
{
    char p[340];
    int n = 0;
    if (g_dir[0]) {
        snprintf(p, sizeof p, "%s/samples", g_dir);
        n = scan(p, names, n, max, 0);
    }
    n = scan("/data/UserData/UserLibrary/Samples", names, n, max, 0);
    qsort(names, (size_t)n, 160, cmp);
    return n;
}

/* SAVE REPORT's file (docs/DEVICES-PLAN.md 8): <data>/reports/REPORT-<date>-<time>.json, a new name each time, written
 * under a temporary name and moved into place as the project is. name: the file's name, for the words */
int st_report_write(const char *text, size_t n, char *name, int cap)
{
    char dir[300], path[400], tmp[410], stamp[32];
    const time_t now = time(0);
    struct tm tm;
    FILE *f;
    int i, ok;
    if (!g_dir[0] || !text)
        return 0;
    snprintf(dir, sizeof dir, "%s/reports", g_dir);
    mkdir(dir, 0755);
    localtime_r(&now, &tm);
    strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
    for (i = 0; i < 100; i++) {
        if (i) snprintf(name, (size_t)cap, "REPORT-%s-%d.json", stamp, i);
        else snprintf(name, (size_t)cap, "REPORT-%s.json", stamp);
        snprintf(path, sizeof path, "%s/%s", dir, name);
        if (access(path, F_OK) != 0)
            break;
    }
    if (i == 100)
        return 0;
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!(f = fopen(tmp, "w")))
        return 0;
    ok = fwrite(text, 1, n, f) == n;
    ok = fflush(f) == 0 && fsync(fileno(f)) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(tmp, path) != 0) {
        unlink(tmp);
        return 0;
    }
    return 1;
}
char *st_report_newest(void)
{
    char dir[300], best[96] = "", path[400], *text = 0;
    DIR *d;
    struct dirent *e;
    FILE *f;
    long sz;
    if (!g_dir[0])
        return 0;
    snprintf(dir, sizeof dir, "%s/reports", g_dir);
    if (!(d = opendir(dir)))
        return 0;
    while ((e = readdir(d))) {                          /* by the date and time in its name; a second in the same second after */
        const size_t n = strlen(e->d_name);
        int c;
        if (n >= sizeof best || n < 27 || strncmp(e->d_name, "REPORT-", 7) || strcmp(e->d_name + n - 5, ".json"))
            continue;
        c = best[0] ? strncmp(e->d_name, best, 22) : 1;
        if (c > 0 || (c == 0 && (n > strlen(best) || (n == strlen(best) && strcmp(e->d_name, best) > 0))))
            snprintf(best, sizeof best, "%s", e->d_name);
    }
    closedir(d);
    if (!best[0])
        return 0;
    snprintf(path, sizeof path, "%s/%s", dir, best);
    if (!(f = fopen(path, "rb")))
        return 0;
    fseek(f, 0, SEEK_END), sz = ftell(f), fseek(f, 0, SEEK_SET);
    if (sz > 0 && sz < (8L << 20) && (text = malloc((size_t)sz + 1)))
        text[fread(text, 1, (size_t)sz, f)] = 0;
    fclose(f);
    return text;
}
#else
int st_report_write(const char *text, size_t n, char *name, int cap) { (void)text, (void)n, (void)name, (void)cap; return 0; }     /* (no files here: the page hands its own report over) */
char *st_report_newest(void) { return 0; }
#endif

/* ------------------------------------------------------------------ the Move's own kits (docs/M0-AUDIT.md 64)
 * Move comes with kits of its own: each a file among its Track Presets, a drum rack of sixteen pads, a pad a sample of
 * its factory library with a few values. One is read here and written as a kit of this engine's, the way st_kit_text
 * writes one, so that it loads as any kit does (FC_KIT_LOAD) and nothing of the Move's is copied or changed: a pad
 * names the sample where it lies. What a pad of this engine has is taken over: the sample, where it starts and how
 * much of it plays, its tuning, its attack and its decay, whether it plays out or only while held, a lowpass filter's
 * or a high-pass filter's frequency and how much it rings, its place between left and right, how loud it is beside the
 * kit's other pads, and its choke group. What this engine has nothing for is left out: the pad's own effect (stretch,
 * punch, FM and the rest), a peak filter, what velocity does, and the rack's own effects and its reverb. */
extern double log(double), log10(double), pow(double, double);     /* (math.h itself has a function called jn, this file's name for a node) */
static int jtrue(const jn *o, const char *key)
{
    const jn *c = jget(o, key);
    return c && c->raw && c->raw[0] == 't';
}
static const jn *mk_rack(const jn *n, int depth)        /* the drum rack of a preset: itself, or a device in one of its chains */
{
    char kind[24] = "";
    const jn *ch, *c, *d, *dv, *got;
    if (!n || n->type != '{' || depth > 3)
        return 0;
    jstr(n, "kind", kind, sizeof kind);
    if (!strcmp(kind, "drumRack"))
        return n;
    ch = jget(n, "chains");
    for (c = ch ? ch->child : 0; c; c = c->next)
        for (dv = jget(c, "devices"), d = dv ? dv->child : 0; d; d = d->next)
            if ((got = mk_rack(d, depth + 1)))
                return got;
    return 0;
}
/* a value between lo and hi as the place it has on a knob that runs between them by ratio */
static float mk_exp(double v, double lo, double hi)
{
    v = v < lo ? lo : v > hi ? hi : v;
    return (float)(log(v / lo) / log(hi / lo));
}
static float mk_01(double v) { return (float)(v < 0 ? 0 : v > 1 ? 1 : v); }
/* "ableton:/packs/abl-core-library/Samples/Drums/Kick/Kick%20808.wav": what follows Samples/, its %XX undone */
static int mk_rel(const char *uri, char *rel, int cap)
{
    static const char LEAD[] = "ableton:/packs/abl-core-library/Samples/";
    const char *p = uri + sizeof LEAD - 1;
    int n = 0;
    if (strncmp(uri, LEAD, sizeof LEAD - 1))
        return 0;
    for (; *p && n < cap - 1; p++) {
        if (*p == '%') {
            unsigned v;
            if (!isxdigit((unsigned char)p[1]) || !isxdigit((unsigned char)p[2]) || sscanf(p + 1, "%2x", &v) != 1 || v < 32)
                return 0;
            rel[n++] = (char)v, p += 2;
        } else
            rel[n++] = *p;
    }
    rel[n] = 0;
    return n > 0 && !*p;
}
/* find: where a sample of the Move's library lies on this host, from its folders and name under Samples (1: out is
 * its path). left: the pads of it that could not be taken (no such sample here, or no pad of sixteen) */
char *st_movekit_text(const char *abl, size_t n, const char *name, int (*find)(const char *rel, char *out, int cap), size_t *out_n, int *left_out)
{
    char *keep, *text = 0;
    const jn *root = jopen(abl, n, &keep), *rack = mk_rack(root, 0), *chains = rack ? jget(rack, "chains") : 0, *c;
    fd_project *p = chains ? malloc(sizeof *p) : 0;
    double db[16], top = -1000;
    size_t none;
    int has[16] = { 0 }, i, left = 0, got = 0;
    if (!out_n)
        out_n = &none;
    if (!p) {
        jdone(keep);
        return 0;
    }
    m_project_init(p);
    m_track_init(&p->t[0], 0, TY_KIT);
    for (i = 0; i < FD_NPAD; i++)
        m_pad_clear(&p->t[0].slot[i]);
    for (c = chains->child; c; c = c->next) {
        const jn *zone = jget(c, "drumZoneSettings"), *devs = jget(c, "devices"), *d = devs ? devs->child : 0, *par = d ? jget(d, "parameters") : 0, *mix = jget(c, "mixer");
        const int pad = (int)jnum(zone, "receivingNote", -1) - 36;
        char kind[24] = "", uri[700] = "", rel[700], path[1300], word[24] = "";
        double v, dec;
        float fin;
        fd_slot *s;
        int gate, choke;
        if (!d)                                         /* a pad with nothing on it */
            continue;
        jstr(d, "kind", kind, sizeof kind);
        jstr(jget(d, "deviceData"), "sampleUri", uri, sizeof uri);
        if (pad < 0 || pad >= 16 || strcmp(kind, "drumCell") || !par || !mk_rel(uri, rel, sizeof rel) || !find(rel, path, (int)sizeof path)
            || strlen(path) >= sizeof s->path) {
            left++;
            continue;
        }
        s = &p->t[0].slot[pad];
        snprintf(s->path, sizeof s->path, "%s", path);
        s->p[SM_START] = mk_01(jnum(par, "Voice_PlaybackStart", 0));
        s->p[SM_END] = mk_01(s->p[SM_START] + jnum(par, "Voice_PlaybackLength", 1) * (1 - s->p[SM_START]));     /* its length is of what is left after the start */
        v = jnum(par, "Voice_Transpose", 0) + jnum(par, "Voice_Detune", 0);
        s->p[SM_TUNE] = mk_01((v + 24) / 48);
        v = jnum(par, "Voice_Envelope_Attack", 0) * 1000;
        s->p[SM_ATT] = v <= 1 ? 0 : mk_exp(v, 1, 20000);
        fin = v <= 1 ? 0 : mk_exp(v, 1, 4000);          /* (the same time on the fade in's knob, which ends at 4 s) */
        jstr(par, "Voice_Envelope_Mode", word, sizeof word);
        gate = !strcmp(word, "A-S-R");                  /* sounding while held; else it plays out: held a while, then falling away */
        dec = (jnum(par, "Voice_Envelope_Decay", 10) + (gate ? 0 : jnum(par, "Voice_Envelope_Hold", 0))) * 1000;
        s->p[SM_DEC] = dec >= 8000 ? 1 : mk_exp(dec, 5, 60000);
        /* Held: CLASSIC, at full while the note is down, falling away by its decay when let go. Played out with a decay:
         * CLASSIC too, with no sustain and a release as long as the decay, so that it falls away at the one rate whatever
         * the hand does. Played out whole: 1-SHOT, its attack its fade in */
        if (gate) s->p[SM_MODE] = 1, s->p[SM_SUS] = 1, s->p[SM_REL] = mk_exp(dec, 5, 60000);
        else if (dec < 8000) s->p[SM_MODE] = 1, s->p[SM_SUS] = 0, s->p[SM_REL] = s->p[SM_DEC];
        else s->p[SM_MODE] = 0, s->p[SM_FIN] = fin;
        word[0] = 0, jstr(par, "Voice_Filter_Type", word, sizeof word);
        v = jnum(par, "Voice_Filter_Frequency", 22000);
        s->p[SM_FILT] = (float)(!jtrue(par, "Voice_Filter_On") ? 0 : !strncmp(word, "Lowpass", 7) ? (v < 20000 ? 1 : 0) : !strcmp(word, "Highpass") ? (v > 40 ? 2 : 0) : 0);
        s->p[SM_CUT] = v >= 20000 ? 1 : mk_exp(v, 60, 20000);
        s->p[SM_RES] = s->p[SM_FILT] > 0 ? mk_01(jnum(par, "Voice_Filter_Resonance", 0)) : 0;
        s->p[SM_PAN] = mk_01((jnum(par, "Pan", 0) + jnum(mix, "pan", 0) + 1) / 2);
        v = jnum(par, "Voice_Gain", 1);
        db[pad] = jnum(par, "Volume", 0) + jnum(mix, "volume", 0) + 20 * log10(v < 0.001 ? 0.001 : v);
        has[pad] = 1, got++;
        if (db[pad] > top)
            top = db[pad];
        choke = (int)jnum(zone, "chokeGroup", 0);
        s->strip[PS_CHOKE] = (float)(choke < 0 ? 0 : choke > 8 ? 8 : choke);
    }
    for (i = 0; i < 16; i++)                            /* the loudest pad at nine tenths, the others as far under it as they were: a pad's level is squared */
        if (has[i]) {
            const double l = 0.9 * pow(10, (db[i] - top) / 40);
            p->t[0].slot[i].p[SM_LEVEL] = (float)(l < 0.05 ? 0.05 : l);
        }
    jdone(keep);
    if (got) {
        m_ids_fix(p);
        text = st_kit_text(p, 0, name, out_n, 0);
    }
    free(p);
    if (left_out)
        *left_out = left;
    return text;
}
