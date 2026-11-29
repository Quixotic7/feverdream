#define _GNU_SOURCE
/* The project on disk: one plain JSON file, project.json, in the data folder (docs/ARCHITECTURE.md 5). Values are
 * kept by parameter id: an id missing from a file takes its default and an unknown one is ignored. Written under a
 * temporary name and moved into place. */
/* FD_NO_FS: built where there are no files (the page's WebAssembly): the folder, the sample list and the autosave are
 * left out. The project as text in memory (st_to_text, st_from_text) is in every build: it is what a client is sent. */
#ifndef FD_NO_FS
#include <dirent.h>
#include <sys/stat.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmd.h"
#include "core.h"

#ifndef FD_NO_FS
static char g_dir[300];
static uint32_t g_dirty_at;
static int g_dirty;

void st_set_dir(const char *dir)
{
    char p[340];
    snprintf(g_dir, sizeof g_dir, "%s", dir ? dir : "");
    if (!g_dir[0])
        return;
    mkdir(g_dir, 0755);
    snprintf(p, sizeof p, "%s/samples", g_dir);
    mkdir(p, 0755);
}

void st_mark(void)
{
    g_dirty = 1;
    if (!fd_cmd_busy())                                 /* changed past the command layer: clients take it all again */
        fd_touch_all();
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

/* the project's own values: everything before its tracks, without the braces */
static void write_head(FILE *f, const fd_project *p)
{
    int i;
    fprintf(f, "\"feverdream\":1,\"name\":");
    wstr(f, p->name);
    fprintf(f, ",\"bpm\":%.2f,\"master\":%.4f,\"root\":%d,\"scale\":%d,\"metro\":%d,\"speech\":%d,\"loopa\":%d,\"loopn\":%d,\"fx\":[", (double)p->bpm,
            (double)p->master, p->root, p->scale, p->metro, p->speech, p->loop_a, p->loop_n);
    for (i = 0; i < FX_NP; i++)
        fprintf(f, "%s%.4f", i ? "," : "", (double)p->fx[i]);
    fprintf(f, "],\n\"scenes\":[");
    for (i = 0; i < FD_NC; i++) {
        fprintf(f, "%s", i ? "," : "");
        wstr(f, p->scene[i]);
    }
    fprintf(f, "]");
}

/* a track without its clips, without the braces */
static void write_track(FILE *f, const fd_track *k)
{
    int i;
    {
        fprintf(f, "\"type\":%d,\"name\":", k->type);
        wstr(f, k->name);
        fprintf(f, ",\"layout\":%d,\"oct\":%d,\"level\":%.4f,\"pan\":%.4f,\"send1\":%.4f,\"send2\":%.4f,\"send3\":%.4f,\"mute\":%d,\"solo\":%d,\"pad\":%d,\"clip\":%d,", k->layout,
                k->oct, (double)k->level, (double)k->pan, (double)k->send[0], (double)k->send[1], (double)k->send[2], k->mute, k->solo, k->pad_sel, k->clip_sel);
        fprintf(f, "\"arr\":[");                       /* the arrangement: bar, bars, clip for each item */
        for (i = 0; i < k->na; i++)
            fprintf(f, "%s%d,%d,%d", i ? "," : "", k->arr[i].bar, k->arr[i].len, k->arr[i].clip);
        fprintf(f, "],");
        fprintf(f, "\"seq\":%d,", k->seq);
        fprintf(f, "\"engine\":%d,\"preset\":%d,\"off\":%d,\"ins\":[", k->engine, k->preset, k->off);
        for (i = 0; i < FD_NINS; i++)
            fprintf(f, "%s%d", i ? "," : "", k->ins[i]);
        fprintf(f, "],\"insp\":[");
        for (i = 0; i < FD_NINS * FD_INSP; i++)
            fprintf(f, "%s%.4f", i ? "," : "", (double)k->insp[i / FD_INSP][i % FD_INSP]);
        fprintf(f, "],");
        fprintf(f, "\"deftrig\":[%d,%d,%d,%d,%d,%d],\"deflen\":%d,\n\"synth\":[", k->deftrig.chance, k->deftrig.cond,
                k->deftrig.ratch, k->deftrig.func, k->deftrig.amt, k->deftrig.flags, k->deflen);
        for (i = 0; i < SY_NP; i++)
            fprintf(f, "%s%.4f", i ? "," : "", (double)k->synth[i]);
        fprintf(f, "],\n\"slots\":[");
        for (i = 0; i < 16; i++) {
            int j;
            fprintf(f, "%s{\"path\":", i ? "," : "");
            wstr(f, k->slot[i].path);
            fprintf(f, ",\"p\":[");
            for (j = 0; j < SM_NP; j++)
                fprintf(f, "%s%.4f", j ? "," : "", (double)k->slot[i].p[j]);
            fprintf(f, "],\"src\":%d,\"d\":[", k->slot[i].src);
            for (j = 0; j < DR_NP; j++)
                fprintf(f, "%s%.4f", j ? "," : "", (double)k->slot[i].d[j]);
            fprintf(f, "]}");
        }
        fprintf(f, "]");
    }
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
                    fprintf(f, "%s[%d,%d,%.4f]", i ? "," : "", q->l[i].step, q->l[i].param, (double)q->l[i].v);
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
        write_track(f, &p->t[t]);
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
                write_track(f, &p->t[t]);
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
int st_save(const fd_project *p)
{
    char path[340], tmp[348];
    FILE *f;
    if (!g_dir[0])
        return 0;
    snprintf(path, sizeof path, "%s/project.json", g_dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!(f = fopen(tmp, "w")))
        return 0;
    write_json(f, p);
    if (fclose(f) != 0)
        return 0;
    return rename(tmp, path) == 0;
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

/* ------------------------------------------------------------------ reading: a small JSON tree */
typedef struct jn { char type; const char *key; int klen; const char *str; int slen; double num; struct jn *child, *next; } jn;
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

/* text: a project file's contents ended with a 0, from malloc; it is freed here. 0: not a project, and p is untouched */
static int parse(fd_project *p, char *text, long sz)
{
    const jn *root, *tk, *x, *y;
    double v[40];
    int t = 0, i, n;
    g_cap = (int)(sz / 2) + 64, g_np = 0;
    if (!(g_pool = malloc(sizeof(jn) * (size_t)g_cap))) {
        free(text);
        return 0;
    }
    g_p = text;
    root = jval();
    if (!root || root->type != '{' || jnum(root, "feverdream", 0) != 1) {
        free(g_pool), free(text);
        return 0;
    }
    m_project_init(p);
    jstr(root, "name", p->name, sizeof p->name);
    p->bpm = (float)jnum(root, "bpm", 120), p->master = (float)jnum(root, "master", 0.8);
    p->root = (uint8_t)jnum(root, "root", 0) % 12, p->scale = (uint8_t)jnum(root, "scale", 1) % FD_NSCALE;
    p->metro = (uint8_t)jnum(root, "metro", 0), p->speech = (uint8_t)jnum(root, "speech", 0) % 3;
    p->loop_a = (uint16_t)jnum(root, "loopa", 0), p->loop_n = (uint16_t)jnum(root, "loopn", 0);
    for (x = jget(root, "scenes") ? jget(root, "scenes")->child : 0, i = 0; x && i < FD_NC; x = x->next, i++)
        if (x->type == 's') {
            int k;
            for (k = 0; k < x->slen && k < (int)sizeof p->scene[0] - 1; k++)
                p->scene[i][k] = x->str[k];
            p->scene[i][k] = 0;
        }
    {
        double fv[FX_NP];
        const int fn = jarr(jget(root, "fx"), fv, FX_NP);
        int fi;
        for (fi = 0; fi < fn; fi++)
            p->fx[fi] = (float)fv[fi];
    }
    if (p->bpm < 40 || p->bpm > 240)
        p->bpm = 120;
    for (tk = jget(root, "tracks") ? jget(root, "tracks")->child : 0; tk && t < FD_NT; tk = tk->next, t++) {
        fd_track *k = &p->t[t];
        m_track_init(k, t, (int)jnum(tk, "type", k->type) % TY_N);
        for (i = 0; i < FD_NC; i++)
            k->clip[i].used = 0;
        jstr(tk, "name", k->name, sizeof k->name);
        k->layout = (uint8_t)jnum(tk, "layout", 0) % LY_N, k->oct = (int8_t)jnum(tk, "oct", 1);
        k->level = (float)jnum(tk, "level", 0.72), k->pan = (float)jnum(tk, "pan", 0.5);
        k->send[0] = (float)jnum(tk, "send1", 0), k->send[1] = (float)jnum(tk, "send2", 0), k->send[2] = (float)jnum(tk, "send3", 0);
        k->mute = (uint8_t)jnum(tk, "mute", 0), k->solo = (uint8_t)jnum(tk, "solo", 0);
        k->pad_sel = (uint8_t)jnum(tk, "pad", 0) & 15, k->clip_sel = (uint8_t)jnum(tk, "clip", 0) % FD_NC;
        k->deflen = (uint16_t)jnum(tk, "deflen", FD_SUB);
        if (jarr(jget(tk, "deftrig"), v, 6) == 6)
            k->deftrig.chance = (uint8_t)v[0], k->deftrig.cond = (uint8_t)v[1], k->deftrig.ratch = (uint8_t)v[2],
            k->deftrig.func = (uint8_t)v[3], k->deftrig.amt = (int8_t)v[4], k->deftrig.flags = (uint8_t)v[5];
        k->engine = (uint8_t)jnum(tk, "engine", EN_SUB) % EN_N, k->preset = (uint8_t)jnum(tk, "preset", k->preset);
        n = jarr(jget(tk, "ins"), v, FD_NINS);          /* two in an older project */
        for (i = 0; i < n && i < FD_NINS; i++)
            k->ins[i] = (uint8_t)v[i] % IN_N;
        n = jarr(jget(tk, "insp"), v, FD_NINS * FD_INSP);
        for (i = 0; i < n; i++)
            k->insp[i / FD_INSP][i % FD_INSP] = (float)v[i];
        k->off = (uint8_t)jnum(tk, "off", 0);
        k->seq = (uint8_t)jnum(tk, "seq", k->seq) % SQ_N;
        m_insert_pack(k);
        {
            double av[FD_NARR * 3];
            const int an = jarr(jget(tk, "arr"), av, FD_NARR * 3);
            int ai;
            k->na = 0;
            for (ai = 0; ai + 2 < an; ai += 3)
                m_arr_put(k, (int)av[ai], (int)av[ai + 1], (int)av[ai + 2]);
        }
        n = jarr(jget(tk, "synth"), v, SY_NP);
        for (i = 0; i < n; i++)
            k->synth[i] = (float)v[i];
        for (x = jget(tk, "slots") ? jget(tk, "slots")->child : 0, i = 0; x && i < 16; x = x->next, i++) {
            int j;
            jstr(x, "path", k->slot[i].path, sizeof k->slot[i].path);
            n = jarr(jget(x, "p"), v, SM_NP);
            for (j = 0; j < n; j++)
                k->slot[i].p[j] = (float)v[j];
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
            for (y = jget(x, "locks") ? jget(x, "locks")->child : 0; y; y = y->next)
                if (jarr(y, v, 3) == 3 && c->nl < FD_NL && v[0] >= 0 && v[0] < FD_NS && v[1] >= 0 && v[1] < FD_NPAR) {
                    c->l[c->nl].step = (uint8_t)v[0], c->l[c->nl].param = (uint8_t)v[1], c->l[c->nl].v = (float)v[2];
                    c->nl++;
                }
        }
        if (!k->clip[k->clip_sel].used)
            k->clip[k->clip_sel].used = 1;
    }
    free(g_pool), free(text);
    g_pool = 0;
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
int st_load(fd_project *p)
{
    char path[340], *text;
    FILE *f;
    long sz;
    if (!g_dir[0])
        return 0;
    snprintf(path, sizeof path, "%s/project.json", g_dir);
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
