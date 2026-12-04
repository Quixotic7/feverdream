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
 * third send becomes a chorus on that track (migrate_returns). */
/* FD_NO_FS: built where there are no files (the page's WebAssembly): the folder, the sample list and the autosave are
 * left out. The project as text in memory (st_to_text, st_from_text) is in every build: it is what a client is sent. */
#ifndef FD_NO_FS
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cmd.h"
#include "core.h"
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
static void write_dev(FILE *f, const fd_inst *in, const char *path, int preset, const fd_track *k)
{
    static const char *const ROLE[] = { "seq", "src", "pad", "ins", "mix", "fx", "strip", "layer" };
    const fd_dev *d = in->ty->dev;
    int j, first = 1;
    fprintf(f, "{\"id\":%u,\"role\":\"%s\",\"at\":%d,\"type\":%d,\"ver\":%d,\"on\":%d", (unsigned)in->id, ROLE[in->role], in->at,
            in->ty->type, in->ty->version, in->on);
    if (r_uid(in->ty))                                  /* a device from outside: its number is this run's only; this is what it is called */
        fprintf(f, ",\"uid\":\"%s\"", r_uid(in->ty));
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
static void write_head(FILE *f, const fd_project *p)
{
    fd_inst in[4];
    const int n = r_list((fd_project *)p, -1, in, 4);
    int i;
    fprintf(f, "\"feverdream\":3,\"name\":");
    wstr(f, p->name);
    if (p->col)
        fprintf(f, ",\"col\":%d", p->col & 15);
    fprintf(f, ",\"bpm\":%.2f,\"master\":%.4f,\"root\":%d,\"scale\":%d,\"metro\":%d,\"speech\":%d,\"trk\":%d,\"loopa\":%d,\"loopn\":%d,\"nextid\":%u,\n\"devices\":[", (double)p->bpm,
            (double)p->master, p->root, p->scale, p->metro, p->speech, p->trk, p->loop_a, p->loop_n, (unsigned)p->next_id);
    for (i = 0; i < n; i++) {
        fprintf(f, "%s\n", i ? "," : "");
        write_dev(f, &in[i], 0, -1, 0);
    }
    write_attic(f, p, 255);
    fprintf(f, "],\n\"scenes\":[");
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
static void write_maps(FILE *f, const fd_project *p, int t, int kit)
{
    const fd_track *k = &p->t[t];
    int i, any = 0, first = 1;
    if (k->type == TY_KIT) {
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
            if (!r_find((fd_project *)p, t, m->inst, &in) || (in.role != RL_PAD && in.role != RL_STRIP && in.role != RL_INS && in.role != RL_LAY))
                continue;
            fprintf(f, "%s[%d,%d,", first ? "" : ",", in.role == RL_PAD ? 0 : in.role == RL_STRIP ? 1 : in.role == RL_LAY ? 3 : 2, in.at);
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
    const int n = r_list((fd_project *)p, t, in, FD_NINST);
    int i;
    fprintf(f, "\"type\":%d,\"name\":", k->type);
    wstr(f, k->name);
    if (k->dname[0]) {                                  /* (a file without it is as it always was) */
        fprintf(f, ",\"dname\":");
        wstr(f, k->dname);
    }
    if (k->ssrc)                                        /* (a track that follows the project's scale writes nothing: older files stay as they were) */
        fprintf(f, ",\"ssrc\":%d,\"sroot\":%d,\"sscale\":%d", k->ssrc, k->sroot, k->sscale);
    fprintf(f, ",\"layout\":%d,\"oct\":%d,\"mute\":%d,\"solo\":%d,\"pad\":%d,\"clip\":%d,\"dev\":%d,\"out\":%d,\"evto\":%d,", k->layout, k->oct, k->mute, k->solo, k->pad_sel, k->clip_sel, k->dev_sel,
            k->out_to, k->ev_to);
    if (k->pmute || k->psolo)                           /* a kit's pads muted and soloed, a bit a pad: a file without them is as it always was */
        fprintf(f, "\"pmute\":%u,\"psolo\":%u,", (unsigned)k->pmute, (unsigned)k->psolo);
    if (k->lay_sel)                                     /* which of the chosen pad's layers is shown, when not its first */
        fprintf(f, "\"laysel\":%d,", k->lay_sel);
    write_maps(f, p, t, 0);
    if (k->mo || k->mi || k->ain)                       /* its routes to and from outside, where it has any: a file without them is as it always was */
        fprintf(f, "\"mo\":%d,\"mi\":%d,\"ain\":%d,", k->mo, k->mi, k->ain);
    if (k->type == TY_AUDIO || (k->type == TY_SYNTH && k->engine == EN_ELASTI)) {      /* an audio track's sixteen sounds, by place: its clips name them so. An ELASTICAT's sixteen too (docs/M0-AUDIT.md 110) */
        fprintf(f, "\"sounds\":[");
        for (i = 0; i < 16; i++)
            fprintf(f, "%s", i ? "," : ""), wstr(f, k->slot[i].path);
        fprintf(f, "],");
    }
    fprintf(f, "\"arr\":[");                           /* the arrangement: bar, bars, clip for each item */
    for (i = 0; i < k->na; i++)
        fprintf(f, "%s%d,%d,%d", i ? "," : "", k->arr[i].bar, k->arr[i].len, k->arr[i].clip);
    fprintf(f, "],\"deftrig\":[%d,%d,%d,%d,%d,%d],\"deflen\":%d,\n\"devices\":[", k->deftrig.chance, k->deftrig.cond,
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
                for (i = 0; i < q->nn; i++)
                    fprintf(f, "%s[%d,%d,%d,%d,%d]", i ? "," : "", q->n[i].step, q->n[i].micro, q->n[i].pitch, q->n[i].vel, q->n[i].len);
                fprintf(f, "],\"trigs\":[");
                for (s = 0; s < FD_NS; s++) {
                    const fd_trig *g = &q->t[s];
                    if (g->chance == 100 && !g->cond && g->ratch == 1 && !g->func && g->amt == 1 && !g->flags)
                        continue;
                    fprintf(f, "%s[%d,%d,%d,%d,%d,%d,%d]", n++ ? "," : "", s, g->chance, g->cond, g->ratch, g->func, g->amt, g->flags);
                }
                fprintf(f, "],\"locks\":[");
                for (i = 0; i < q->nl; i++)
                    fprintf(f, "%s[%d,%u,%d,%.4f]", i ? "," : "", q->l[i].step, (unsigned)q->l[i].inst, q->l[i].param, (double)q->l[i].v);
                fprintf(f, "]}");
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
        for (c = 0; c < FD_NC; c++)
            if (p->t[t].clip[c].used) {
                fprintf(f, "%s\n", first ? "" : ",");
                write_clip(f, &p->t[t].clip[c], c);
                first = 0;
            }
        fprintf(f, "]}");
    }
    fprintf(f, "]}\n");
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
        for (t = 0, any = 0; t < FD_NT; t++)
            if ((d->arr & (1u << t)) && !(d->track & (1u << t))) {
                int i;
                fprintf(f, "%s{\"t\":%d,\"arr\":[", any++ ? "," : ",\n\"arrs\":[", t);
                for (i = 0; i < p->t[t].na; i++)
                    fprintf(f, "%s%d,%d,%d", i ? "," : "", p->t[t].arr[i].bar, p->t[t].arr[i].len, p->t[t].arr[i].clip);
                fprintf(f, "]}");
            }
        if (any)
            fprintf(f, "]");
        for (t = 0, any = 0; t < FD_NT; t++)
            for (c = 0; c < FD_NC; c++)
                if (d->clip[t] & (1u << c)) {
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
    if (g_file_ok)
        rename(path, bak);                              /* the one before, if it is known to be whole: a spoiled file is not put over a good one */
    if (rename(tmp, path) != 0)
        return 0;
    g_file_ok = 1;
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
 * own, or one of its further layers'); else the effect at that place. From malloc. 0: there is nothing there to save */
char *st_preset_text(const fd_project *p, int t, int place, int pad, const char *name, size_t *n)
{
    const fd_track *k = &p->t[t];
    fd_inst in[FD_NINST];
    const int cnt = r_list((fd_project *)p, t, in, FD_NINST);
    char *b = 0;
    FILE *f;
    int i;
    for (i = 0; i < cnt; i++) {
        const fd_inst *q = &in[i];
        if (place >= 0 ? q->role == RL_INS && q->at == place : k->type == TY_KIT ? (q->role == RL_PAD || q->role == RL_LAY) && q->at == pad : q->role == RL_SRC && k->type != TY_AUDIO)
            break;
    }
    if (i == cnt || !(f = open_memstream(&b, n)))
        return 0;
    fprintf(f, "{\"feverdream-preset\":1,\"name\":");
    wstr(f, name);
    fprintf(f, ",\"device\":");
    if (in[i].role == RL_LAY)                           /* (a layer's device kept by itself is a pad's device: it goes on any pad, or as any pad's layer) */
        in[i].role = RL_PAD, in[i].at = 0;
    write_dev(f, &in[i], in[i].role == RL_PAD ? k->slot[k->type == TY_KIT ? pad & (FD_NSLOT - 1) : 0].path : in[i].role == RL_SRC && (k->type == TY_SAMPLER || (k->type == TY_SYNTH && k->engine == EN_ELASTI)) ? k->slot[0].path : 0,
              in[i].role == RL_SRC && k->type == TY_SYNTH ? k->preset : -1, 0);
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
/* A kit's text: kit track t's pads with their layers, each pad's routing and the track's effects. 0: it is no kit track */
char *st_kit_text(const fd_project *p, int t, const char *name, size_t *n)
{
    const fd_track *k = &p->t[t];
    fd_inst in[FD_NINST];
    const int cnt = r_list((fd_project *)p, t, in, FD_NINST);
    char *b = 0;
    FILE *f;
    int i, first = 1;
    if (k->type != TY_KIT || !(f = open_memstream(&b, n)))
        return 0;
    fprintf(f, "{\"feverdream-kit\":1,\"name\":");
    wstr(f, name);
    fprintf(f, ",\"devices\":[");
    for (i = 0; i < cnt; i++) {
        const fd_inst *q = &in[i];
        if (q->role != RL_PAD && q->role != RL_STRIP && q->role != RL_INS && q->role != RL_LAY)
            continue;
        fprintf(f, "%s\n", first ? "" : ","), first = 0;
        write_dev(f, q, q->role == RL_PAD || q->role == RL_LAY ? k->slot[q->at].path : 0, -1, k);
    }
    fprintf(f, "],");
    write_maps(f, p, t, 1);                             /* its macros, and what they and its pads' own sources reach */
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
static void read_values(const jn *d, const fd_devtype *ty, float *out, int cap)
{
    const jn *c;
    for (c = jget(d, "p") ? jget(d, "p")->child : 0; c; c = c->next) {
        const int id = c->klen > 0 && c->klen < 4 ? atoi(c->key) : -1;
        const fd_param *q = id >= 0 ? dev_param(ty->dev, id) : 0;
        float v = (float)c->num;
        if (!q || id >= cap || c->type != 'n' || !(v == v))
            continue;
        if (q->kind == K_CONT)
            v = v < 0 ? 0 : v > 1 ? 1 : v;
        else
            v = v < q->min ? q->min : v > q->max ? q->max : v;
        out[id] = v;
    }
    if ((ty->type == DT_SAMPLER || ty->type == DT_PADSMP) && cap >= SM_NP && jnum(d, "ver", 1) < 4)
        m_sampler_old(out, (int)jnum(d, "ver", 1));     /* a sampler as an earlier version wrote it (docs/M0-AUDIT.md 69, 70, 72): it sounds as it did */
}

/* a list of devices into track t (or, with t under 0, into the project: its returns and master) */
static void read_maps(const jn *tk, fd_track *k, int kit);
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
        if (!k) {
            if (!strcmp(role, "fx") && ty->category == CAT_FX && g_fmt >= 3 && (at == 0 || at == 1) && ty->kind > IN_NONE) {
                /* a chain's kind of effect on a return (core.h, ret_ins): its own device, with its own row of values */
                p->ret_ins[at] = (uint8_t)ty->kind, p->id_fx[at] = id;
                memset(p->retp[at], 0, sizeof p->retp[at]);
                dev_defaults(ty->dev, p->retp[at], FD_INSP);
                read_values(d, ty, p->retp[at], FD_INSP);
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
            } else if ((at == 0 || at == 1) && ty->kind <= 2 && (at == 0 || p->ret[0] != ty->kind || p->ret_ins[0])) {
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
                if (ty->kind == EN_MULTI || ty->kind == EN_ELASTI)  /* the instrument (or the sound an ELASTICAT reads) it plays: a file's name, where a sampler's sound is named */
                    jstr(d, "path", k->slot[0].path, sizeof k->slot[0].path);
            } else if (k->type == TY_AUDIO && ty->type == DT_LOOP) {
                read_values(d, ty, k->synth, LP_NP);
            } else if (k->type == TY_SAMPLER && ty->type == DT_SAMPLER) {
                jstr(d, "path", k->slot[0].path, sizeof k->slot[0].path);
                read_values(d, ty, k->slot[0].p, SM_NP);
            } else if (!(k->type == TY_KIT && ty->type == DT_KIT))
                continue;                               /* not an instrument this kind of track holds */
            k->id_src = id;
            k->off = (uint8_t)(on ? k->off & ~OFF_SOUND : k->off | OFF_SOUND);
        } else if (((!strcmp(role, "pad") && at >= 0 && at < FD_NPAD) || (!strcmp(role, "layer") && at >= FD_NPAD && at < FD_NSLOT)) && ty->category == CAT_PAD && k->type == TY_KIT) {
            fd_slot *s = &k->slot[at];
            double lv[6], after;
            if (at >= FD_NPAD) {                        /* a pad's further layer (docs/M0-AUDIT.md 82): the next of that pad's, in the file's order. One with no pad to go to, or no room there, is left out */
                const int pad = (int)jnum(d, "pad", -1), n = pad >= 0 && pad < FD_NPAD ? m_lay_n(k, pad) : FD_NLAY;
                if (n >= FD_NLAY || m_slot_pad(k, at) >= 0)
                    continue;
                m_pad_clear(s);
                k->lay[pad][n - 1] = (uint8_t)at, s->of = (uint8_t)(pad + 1);
            }
            s->src = (uint8_t)(ty->type == DT_DRUM ? SRC_DRUM : SRC_SAMPLE), s->id = id;
            jstr(d, "path", s->path, sizeof s->path);
            read_values(d, ty, s->src == SRC_DRUM ? s->d : s->p, s->src == SRC_DRUM ? DR_NP : SM_NP);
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
            m_insert_set(k, at, ty->kind);              /* its kind's first values, then the file's over them */
            read_values(d, ty, k->insp[at], FD_INSP);
            k->id_ins[at] = id;
            k->off = (uint8_t)(on ? k->off & ~(OFF_INS << at) : k->off | (OFF_INS << at));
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
        for (c = 0; c < FD_NC; c++) {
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
                k->insp[at][0] = p->fx[FX_CH_RATE], k->insp[at][1] = p->fx[FX_CH_DEPTH], k->insp[at][2] = mix > 1 ? 1 : mix;
        }
        for (i = 0; i < FD_NT && k->out_to; i++)        /* a route that would close a loop is dropped */
            if (m_route_why(p, FD_PORT(t, PT_AU_OUT), FD_PORT(k->out_to - 1, PT_AU_IN))) {
                k->out_to = 0;
                break;
            }
    }
}

/* text: a project file's contents ended with a 0, from malloc; it is freed here. 0: not a project, and p is untouched */
static int parse(fd_project *p, char *text, long sz)
{
    const jn *root, *tk, *x, *y;
    double v[40];
    int t = 0, i, n, fmt;
    g_cap = (int)(sz / 2) + 64, g_np = 0;
    if (!(g_pool = malloc(sizeof(jn) * (size_t)g_cap))) {
        free(text);
        return 0;
    }
    g_p = text;
    root = jval();
    fmt = root && root->type == '{' ? (int)jnum(root, "feverdream", 0) : 0;
    if (fmt < 1 || fmt > 3) {
        free(g_pool), free(text);
        return 0;
    }
    g_lost = 0, g_top = 0, g_fmt = fmt, g_notes = 0;
    memset(g_s3, 0, sizeof g_s3);
    m_project_init(p);
    memset(p->id_fx, 0, sizeof p->id_fx);                /* the file's own ids, or new ones when all is read */
    p->next_id = (uint32_t)jnum(root, "nextid", 1);
    jstr(root, "name", p->name, sizeof p->name);
    p->bpm = (float)jnum(root, "bpm", 120), p->master = (float)jnum(root, "master", 0.8);
    p->root = (uint8_t)jnum(root, "root", 0) % 12, p->scale = (uint8_t)jnum(root, "scale", 1) % FD_NSCALE;
    p->metro = (uint8_t)jnum(root, "metro", 0), p->speech = (uint8_t)jnum(root, "speech", 0) % 3;
    p->trk = (uint8_t)jnum(root, "trk", 0) % FD_NT;
    p->col = (uint8_t)jnum(root, "col", 0) & 15;
    p->loop_a = (uint16_t)jnum(root, "loopa", 0), p->loop_n = (uint16_t)jnum(root, "loopn", 0);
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
    if (p->bpm < 40 || p->bpm > 240)
        p->bpm = 120;
    for (tk = jget(root, "tracks") ? jget(root, "tracks")->child : 0; tk && t < FD_NT; tk = tk->next, t++) {
        fd_track *k = &p->t[t];
        m_track_init(k, t, (int)jnum(tk, "type", k->type) % TY_N);
        for (i = 0; i < FD_NC; i++)
            k->clip[i].used = 0;
        jstr(tk, "name", k->name, sizeof k->name);
        jstr(tk, "dname", k->dname, sizeof k->dname);
        k->layout = (uint8_t)jnum(tk, "layout", 0) % LY_N, k->oct = (int8_t)jnum(tk, "oct", 1);
        k->ssrc = (uint8_t)jnum(tk, "ssrc", 0) % SS_N, k->sroot = (uint8_t)jnum(tk, "sroot", 0) % 12, k->sscale = (uint8_t)jnum(tk, "sscale", 0) % FD_NSCALE;
        if (fmt == 1) {
            k->level = (float)jnum(tk, "level", 0.72), k->pan = (float)jnum(tk, "pan", 0.5);
            k->send[0] = (float)jnum(tk, "send1", 0), k->send[1] = (float)jnum(tk, "send2", 0), g_s3[t] = (float)jnum(tk, "send3", 0);
        }
        k->mute = (uint8_t)jnum(tk, "mute", 0), k->solo = (uint8_t)jnum(tk, "solo", 0);
        k->pmute = (uint32_t)jnum(tk, "pmute", 0), k->psolo = (uint32_t)jnum(tk, "psolo", 0);
        read_maps(tk, k, 0);
        if (k->type == TY_AUDIO || (k->type == TY_SYNTH && k->engine == EN_ELASTI)) {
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
        i = (int)jnum(tk, "out", 0), k->out_to = (uint8_t)(i > 0 && i <= FD_NT && i - 1 != t ? i : 0);
        i = (int)jnum(tk, "evto", 0), k->ev_to = (uint8_t)(i > 0 && i <= FD_NT && i - 1 != t ? i : 0);
        i = (int)jnum(tk, "mo", 0), k->mo = (uint8_t)(i >= 1 && i <= 16 && k->type != TY_AUDIO ? i : 0);
        i = (int)jnum(tk, "mi", 0), k->mi = (uint8_t)(i >= 1 && i <= 17 && k->type != TY_AUDIO ? i : 0);
        i = (int)jnum(tk, "ain", 0), k->ain = (uint8_t)(i >= 1 && i <= 3 ? i : 0);
        k->pad_sel = (uint8_t)jnum(tk, "pad", 0) & (FD_NPAD - 1), k->clip_sel = (uint8_t)jnum(tk, "clip", 0) % FD_NC;
        k->lay_sel = (uint8_t)jnum(tk, "laysel", 0) % FD_NLAY;     /* (m_lay_fix, once the devices are read, keeps it among the layers the pad has) */
        k->dev_sel = (uint8_t)jnum(tk, "dev", 1) % 7;
        k->deflen = (uint16_t)jnum(tk, "deflen", FD_SUB);
        if (jarr(jget(tk, "deftrig"), v, 6) == 6)
            k->deftrig.chance = (uint8_t)v[0], k->deftrig.cond = (uint8_t)v[1], k->deftrig.ratch = (uint8_t)v[2],
            k->deftrig.func = (uint8_t)v[3], k->deftrig.amt = (int8_t)v[4], k->deftrig.flags = (uint8_t)v[5];
        if (fmt == 1) {
        k->engine = (uint8_t)jnum(tk, "engine", EN_SUB) % EN_N, k->preset = (uint8_t)jnum(tk, "preset", k->preset);
        n = jarr(jget(tk, "ins"), v, FD_NINS);          /* two in an older project */
        for (i = 0; i < n && i < FD_NINS; i++)
            k->ins[i] = (uint8_t)v[i] % 6;              /* the six kinds format 1 knew */
        n = jarr(jget(tk, "insp"), v, FD_NINS * 4);     /* four values an effect, as format 1 wrote them */
        for (i = 0; i < n; i++)
            k->insp[i / 4][i % 4] = (float)v[i];
        k->off = (uint8_t)jnum(tk, "off", 0);
        k->seq = (uint8_t)jnum(tk, "seq", k->seq) % SQ_N;
        } else
            read_devices(p, t, jget(tk, "devices")), m_lay_fix(k);
        m_insert_pack(k);
        {
            double av[FD_NARR * 3];
            const int an = jarr(jget(tk, "arr"), av, FD_NARR * 3);
            int ai;
            k->na = 0;
            for (ai = 0; ai + 2 < an; ai += 3)
                m_arr_put(k, (int)av[ai], (int)av[ai + 1], (int)av[ai + 2]);
        }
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
            if (ci < 0 || ci >= FD_NC)
                continue;
            c = &k->clip[ci];
            m_clip_init(c);
            jstr(x, "name", c->name, sizeof c->name);
            c->used = 1;
            c->speed = (uint8_t)jnum(x, "speed", 5) & 7, c->feel = (uint8_t)jnum(x, "feel", 0) & 1;
            c->dir = (uint8_t)jnum(x, "dir", 0) % DIR_N;
            c->pages = (uint16_t)jnum(x, "pages", 1), c->la = (uint16_t)jnum(x, "la", 0), c->len = (uint16_t)jnum(x, "len", 16);
            if (c->la >= FD_NPAGE) c->la = 0;
            if (c->len < 1 || c->len > (FD_NPAGE - c->la) * 16) c->len = 16;
            if (c->pages < 1 || c->pages > FD_NPAGE) c->pages = 1;
            m_clip_fit(c);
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
                double av[3];
                if (jarr(jget(x, "au"), av, 3) == 3) {
                    c->au = (uint8_t)(av[0] < 0 || av[0] > 16 ? 0 : av[0]);
                    c->as = (float)(av[1] < 0 ? 0 : av[1] > 0.999 ? 0.999 : av[1]);
                    c->ae = (float)(av[2] <= c->as ? 1 : av[2] > 1 ? 1 : av[2]);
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
                    q->step = (uint8_t)v[0], q->micro = (int8_t)v[1], q->pitch = (uint8_t)v[2] & 127;
                    q->vel = (uint8_t)v[3], q->len = (uint16_t)(v[4] < 1 ? 1 : v[4]);
                }
            for (y = jget(x, "trigs") ? jget(x, "trigs")->child : 0; y; y = y->next)
                if (jarr(y, v, 7) == 7 && v[0] >= 0 && v[0] < FD_NS) {
                    fd_trig *g = &c->t[(int)v[0]];
                    g->chance = (uint8_t)v[1], g->cond = (uint8_t)v[2] % FD_NCOND, g->ratch = (uint8_t)(v[3] < 1 ? 1 : v[3]);
                    g->func = (uint8_t)v[4] % FN_N, g->amt = (int8_t)v[5], g->flags = (uint8_t)v[6];
                }
            for (y = jget(x, "locks") ? jget(x, "locks")->child : 0; y; y = y->next) {
                const int ln = jarr(y, v, 4), pi = fmt == 1 ? 1 : 2;     /* format 1: step, parameter, value */
                if (ln == (fmt == 1 ? 3 : 4) && c->nl < FD_NL && v[0] >= 0 && v[0] < FD_NS && v[pi] >= 0 && v[pi] < FD_NSYNV) {
                    c->l[c->nl].step = (uint8_t)v[0], c->l[c->nl].param = (uint8_t)v[pi], c->l[c->nl].v = (float)v[pi + 1];
                    c->l[c->nl].inst = fmt == 1 || v[1] < 0 ? 0 : (uint32_t)v[1];
                    c->nl++;
                }
            }
        }
        if (!k->clip[k->clip_sel].used)
            k->clip[k->clip_sel].used = 1;
    }
    {                                                   /* no id is ever given twice: the next one is past every one the file holds */
        fd_inst in[FD_NINST];
        uint32_t top = g_top;
        for (t = -1; t < FD_NT; t++)
            for (n = r_list(p, t, in, FD_NINST), i = 0; i < n; i++)
                top = in[i].id > top ? in[i].id : top;
        if (p->next_id <= top)
            p->next_id = top + 1;
    }
    if (fmt < 3)
        migrate_returns(p);
    else {                                              /* a hand-made file: no loops, and the returns hold different things */
        memset(g_s3, 0, sizeof g_s3);
        migrate_returns(p);
        if (p->ret[0] == p->ret[1] && (p->ret_ins[0] || p->ret_ins[1])) {       /* one holds a chain's kind of effect: its number among the three only has to differ */
            const int b = p->ret_ins[1] ? 1 : 0;
            p->ret[b] = (uint8_t)((p->ret[1 - b] + 1) % 3);
        } else if (p->ret[0] == p->ret[1])
            p->ret[1] = (uint8_t)((p->ret[0] + 1) % 3), p->id_fx[1] = 0;
    }
    m_ids_fix(p);
    if (fmt == 1)
        migrate_v1(p);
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
    else if (!((ty->category == CAT_INSTRUMENT && ty->kind >= 0) || ty->category == CAT_FX || ty->category == CAT_RETURN || ty->category == CAT_PAD || ty->type == DT_SAMPLER))
        snprintf(why, (size_t)cap, "Presets are for synths, pads and effects: not for %.14s", ty->dev->name);
    else {
        memset(vals, 0, sizeof(float) * FD_NSYNV);
        dev_defaults(ty->dev, vals, FD_NSYNV);                /* what the preset does not say stays as a new one has it */
        read_values(d, ty, vals, FD_NSYNV);
        if (path && pathcap > 0) {                      /* a pad's or a sampler's names the sound it plays */
            path[0] = 0;
            jstr(d, "path", path, (size_t)pathcap);
        }
        *preset = (int)jnum(d, "preset", 0), *type = ty, ok = 1;
    }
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
static void read_maps(const jn *tk, fd_track *k, int kit)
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
        m->inst = kit ? FD_MAP_PLACE | ((uint32_t)q[0] & 3u) << 8 | ((uint32_t)q[1] & 255u) : (uint32_t)q[0];
        m->param = (uint8_t)q[o], m->layer = (uint8_t)q[o + 1], m->src = (uint8_t)q[o + 2], m->flags = (uint8_t)((int)q[o + 3] & (MF_OFF | MF_BI));
        m->a = (float)(q[o + 4] < -1 ? -1 : q[o + 4] > 1 ? 1 : q[o + 4]), m->b = (float)(q[o + 5] < 0 ? 0 : q[o + 5] > 1 ? 1 : q[o + 5]);
        k->nmap++;
    }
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
    g_lost = 0, g_top = 0, g_fmt = 3, g_notes = 0;
    read_devices(p, 0, list), m_lay_fix(&p->t[0]);
    read_maps(root, &p->t[0], 1);
    p->nattic = 0;
    m_insert_pack(&p->t[0]);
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
        return g_file_ok = 1, g_from = 0, 1;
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
int st_project_colour(const char *name)
{
    char p[600], head[700];
    const char *q;
    FILE *f;
    size_t n;
    if (!g_dir[0] || !name || !st_project_named(name))
        return 0;
    if (!strcmp(name, g_open))
        return P.col & 15;
    snprintf(p, sizeof p, "%s/projects/%.40s/project.json", g_dir, name);
    if (!(f = fopen(p, "r")))
        return 0;
    n = fread(head, 1, sizeof head - 1, f), head[n] = 0;
    fclose(f);
    return (q = strstr(head, "\"col\":")) ? atoi(q + 6) & 15 : 0;
}
int st_project_list(char names[][160], int max)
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
            if (stat(p, &st) != 0 && strcmp(e->d_name, g_open))
                continue;
            snprintf(names[n++], 160, "%.40s", e->d_name);
        }
        closedir(d);
    }
    for (i = 0; i < n; i++)
        open |= !strcmp(names[i], g_open);
    if (!open && n < max)
        snprintf(names[n++], 160, "%s", g_open);
    qsort(names, (size_t)n, 160, cmp_nocase);
    return n;
}
/* a folder no project has yet: BASE_1, BASE_2, and so on */
int st_project_free(const char *base, char *out, int cap)
{
    char p[600];
    struct stat st;
    int i;
    for (i = 1; g_dir[0] && i < 1000; i++) {
        snprintf(out, (size_t)cap, "%.20s_%d", base, i);
        snprintf(p, sizeof p, "%s/projects/%s", g_dir, out);
        if (st_project_named(out) && stat(p, &st) != 0)
            return 1;
    }
    return 0;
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
    g_file_ok = whole;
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
char *st_project_text(const char *name, size_t *n)
{
    char p[600], *b;
    FILE *f;
    long sz;
    if (!g_dir[0] || !st_project_named(name))
        return 0;
    snprintf(p, sizeof p, "%s/projects/%s/project.json", g_dir, name);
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
/* a project forgotten: its file, the one before it, its stored sounds and its folder. Never the open one */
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
    snprintf(p, sizeof p, "%s/project.json", dir), unlink(p);
    snprintf(p, sizeof p, "%s/project.json.bak", dir), unlink(p);
    snprintf(p, sizeof p, "%s/project.json.tmp", dir), unlink(p);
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
        text = st_kit_text(p, 0, name, out_n);
    }
    free(p);
    if (left_out)
        *left_out = left;
    return text;
}
