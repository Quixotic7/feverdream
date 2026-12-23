/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* A project's folder, on a host that has files (docs/M0-AUDIT.md 21). A project is one folder that holds everything
 * which is the project's own: project.json, and sounds/, the sounds that have no source of their own to point at.
 *
 * The rule for a sound (the project's owner's, 29 November 2026): a sound loaded from a file stays a pointer to that
 * file where it is. Only a sound with no original (one sent up from a page, and in time one recorded, resampled or
 * changed) is stored with the project. What the project says of a sound is a reference, in a pad's or a place's path:
 *   builtin:N       one of the engine's own starter sounds
 *   /some/file.wav  a file somewhere else: the original, pointed at, never copied
 *   proj:NAME.wav   a file in this project's sounds/ folder
 *   page:NAME       held by a page only (the browser's engine, which has no files)
 *
 * This file is the host's part (core.h, fd_host_file and the two beside it). It is built into hosts that have a file
 * system (the Move, the desk host) and left out of the page's WebAssembly, where the core's own do-nothing versions
 * stand. None of this is called by the thread that makes the sound. */
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "cmd.h"
#include "core.h"
#include "multi.h"

static char g_pdir[400];

void so_set_dir(const char *dir)
{
    char p[440];
    snprintf(g_pdir, sizeof g_pdir, "%s", dir ? dir : "");
    if (!g_pdir[0])
        return;
    mkdir(g_pdir, 0755);
    snprintf(p, sizeof p, "%s/sounds", g_pdir);
    mkdir(p, 0755);
}
const char *so_dir(void) { return g_pdir; }

/* a file's name inside sounds/: no folders, no way up */
static int plain(const char *name) { return name[0] && name[0] != '.' && !strchr(name, '/') && !strchr(name, '\\') && strlen(name) < 64; }

int fd_host_file(const char *ref, char *out, int cap)
{
    if (!ref || !ref[0] || !strncmp(ref, "builtin:", 8) || !strncmp(ref, "page:", 5) || !strncmp(ref, "drum:", 5))
        return 0;
    if (!strncmp(ref, "proj:", 5)) {
        if (!g_pdir[0] || !plain(ref + 5))
            return 0;
        snprintf(out, (size_t)cap, "%s/sounds/%s", g_pdir, ref + 5);
        return 1;
    }
    snprintf(out, (size_t)cap, "%s", ref);
    return 1;
}

/* a file copied, whole, under a temporary name first. 0: it could not be */
static int copy_file(const char *from, const char *to)
{
    char tmp[520], buf[16384];
    FILE *a = fopen(from, "rb"), *b;
    size_t n;
    int ok = 1;
    if (!a)
        return 0;
    snprintf(tmp, sizeof tmp, "%s.tmp", to);
    if (!(b = fopen(tmp, "wb"))) {
        fclose(a);
        return 0;
    }
    while ((n = fread(buf, 1, sizeof buf, a)) > 0)
        ok &= fwrite(buf, 1, n, b) == n;
    ok &= !ferror(a);
    fclose(a);
    ok &= fclose(b) == 0;
    if (!ok || rename(tmp, to) != 0) {
        unlink(tmp);
        return 0;
    }
    return 1;
}
/* A kit kept in the library takes the sounds it would otherwise lose with it (docs/M0-AUDIT.md 44): one the project
 * stores (proj:NAME) is copied into the kit's own sounds/ folder. 1: it is there now */
int so_copy_out(const char *ref, const char *todir)
{
    char from[500], to[500];
    struct stat st;
    if (!ref || strncmp(ref, "proj:", 5) || !g_pdir[0] || !plain(ref + 5))
        return 0;
    snprintf(from, sizeof from, "%s/sounds/%s", g_pdir, ref + 5);
    mkdir(todir, 0755);
    snprintf(to, sizeof to, "%s/%s", todir, ref + 5);
    return stat(to, &st) == 0 || copy_file(from, to);
}
int so_copy_file(const char *from, const char *to) { return copy_file(from, to); }
/* every sound of one folder that another has not got, copied there. A stored sound is named for what it holds, so one
 * of that name there is that sound. How many came */
int so_copy_wavs(const char *fromdir, const char *todir)
{
    DIR *d = opendir(fromdir);
    struct dirent *e;
    int n = 0;
    if (!d)
        return 0;
    while ((e = readdir(d))) {
        char from[500], to[500];
        struct stat st;
        const char *dot = strrchr(e->d_name, '.');
        if (!plain(e->d_name) || !dot || strcmp(dot, ".wav"))
            continue;
        snprintf(from, sizeof from, "%.400s/%.63s", fromdir, e->d_name);
        snprintf(to, sizeof to, "%.400s/%.63s", todir, e->d_name);
        if (stat(to, &st) != 0 && copy_file(from, to))
            n++;
    }
    closedir(d);
    return n;
}
/* .. only those a project's text names */
int so_copy_named(const char *fromdir, const char *todir, const char *text)
{
    DIR *d = text ? opendir(fromdir) : 0;
    struct dirent *e;
    int n = 0;
    if (!d)
        return 0;
    while ((e = readdir(d))) {
        char from[500], to[500], ref[80];
        struct stat st;
        if (!plain(e->d_name))
            continue;
        snprintf(ref, sizeof ref, "proj:%.63s", e->d_name);
        if (!strstr(text, ref))
            continue;
        snprintf(from, sizeof from, "%.400s/%.63s", fromdir, e->d_name);
        snprintf(to, sizeof to, "%.400s/%.63s", todir, e->d_name);
        if (stat(to, &st) != 0 && copy_file(from, to))
            n++;
    }
    closedir(d);
    return n;
}
/* .. and a kit put into a project brings them: into the open project's sounds/ */
int so_copy_in(const char *fromdir)
{
    char to[480];
    if (!g_pdir[0])
        return 0;
    snprintf(to, sizeof to, "%.400s/sounds", g_pdir);
    return so_copy_wavs(fromdir, to);
}

static void w32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }

/* A sound with no source of its own is stored in the project: one channel, 32-bit float, 44.1 kHz. Its file is named
 * for what it is called and for what it holds, so the same sound kept twice is one file and two different sounds of
 * one name are two. ref: what the project is to call it. 0: it could not be written, and nothing is left behind. */
int fd_host_keep(const char *name, const float *pcm, int frames, char *ref, int cap) { return fd_host_keep2(name, pcm, 0, frames, ref, cap); }
/* (pcmr: its right channel, or 0: the file is then of two channels, frame by frame) */
int fd_host_keep2(const char *name, const float *pcm, const float *pcmr, int frames, char *ref, int cap)
{
    const uint32_t nch = pcmr ? 2 : 1;
    char file[64], path[520], tmp[540];
    uint8_t h[44];
    uint32_t fp = 2166136261u;
    const uint8_t *b = (const uint8_t *)pcm;
    struct stat st;
    FILE *f;
    size_t i, k = 0;
    if (!g_pdir[0] || !pcm || frames < 2)
        return 0;
    for (i = 0; i < sizeof(float) * (size_t)frames; i++)
        fp = (fp ^ b[i]) * 16777619u;
    for (i = 0; pcmr && i < sizeof(float) * (size_t)frames; i++)
        fp = (fp ^ ((const uint8_t *)pcmr)[i]) * 16777619u;
    for (i = 0; name && name[i] && k < 23; i++)
        file[k++] = isalnum((unsigned char)name[i]) || name[i] == '-' ? name[i] : '_';
    if (!k)
        file[k++] = 'S';
    snprintf(file + k, sizeof file - k, "-%08x.wav", (unsigned)fp);
    snprintf(path, sizeof path, "%s/sounds/%s", g_pdir, file);
    snprintf(ref, (size_t)cap, "proj:%s", file);
    if (stat(path, &st) == 0 && (size_t)st.st_size == 44 + sizeof(float) * (size_t)frames * nch)
        return 1;                                       /* it is there already */
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!(f = fopen(tmp, "wb")))
        return 0;
    memcpy(h, "RIFF", 4), w32(h + 4, 36 + 4 * nch * (uint32_t)frames), memcpy(h + 8, "WAVEfmt ", 8), w32(h + 16, 16);
    h[20] = 3, h[21] = 0, h[22] = (uint8_t)nch, h[23] = 0;      /* float, one channel or two */
    w32(h + 24, FD_SR), w32(h + 28, FD_SR * 4 * nch), h[32] = (uint8_t)(4 * nch), h[33] = 0, h[34] = 32, h[35] = 0;
    memcpy(h + 36, "data", 4), w32(h + 40, 4 * nch * (uint32_t)frames);
    k = fwrite(h, 1, 44, f) == 44;
    if (k && !pcmr)
        k = fwrite(pcm, sizeof(float), (size_t)frames, f) == (size_t)frames;
    for (i = 0; k && pcmr && i < (size_t)frames; i++)
        k = fwrite(pcm + i, sizeof(float), 1, f) == 1 && fwrite(pcmr + i, sizeof(float), 1, f) == 1;
    if (!k) {
        fclose(f);
        unlink(tmp);
        return 0;
    }
    if (fclose(f) != 0 || rename(tmp, path) != 0) {
        unlink(tmp);
        return 0;
    }
    return 1;
}

/* The files in sounds/ that none of those names is: deleted. Returns how many. Only files are looked at, and only in
 * that one folder: nothing the project merely points at is ever touched. A sound the project's safety copy names
 * (project.json.opened, proj:NAME) is kept too, so that the copy opens with its sounds (docs/M0-AUDIT.md 607) */
int fd_host_clean(char (*names)[64], int n)
{
    char dir[440], path[720], *kept = 0;
    struct dirent *e;
    DIR *d;
    FILE *f;
    int gone = 0, i;
    if (!g_pdir[0])
        return 0;
    snprintf(path, sizeof path, "%s/project.json.opened", g_pdir);
    if ((f = fopen(path, "rb"))) {
        long sz;
        fseek(f, 0, SEEK_END), sz = ftell(f), fseek(f, 0, SEEK_SET);
        if (sz > 0 && sz < (64L << 20) && (kept = malloc((size_t)sz + 1)))
            kept[fread(kept, 1, (size_t)sz, f)] = 0;
        fclose(f);
    }
    snprintf(dir, sizeof dir, "%s/sounds", g_pdir);
    if (!(d = opendir(dir))) {
        free(kept);
        return 0;
    }
    while ((e = readdir(d))) {
        char ref[80];
        if (!plain(e->d_name))
            continue;
        for (i = 0; i < n; i++)
            if (!strcmp(names[i], e->d_name))
                break;
        if (i < n)
            continue;
        snprintf(ref, sizeof ref, "proj:%.63s\"", e->d_name);       /* (the whole name, to its closing quote) */
        if (kept && strstr(kept, ref))
            continue;
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (unlink(path) == 0)
            gone++;
    }
    closedir(d);
    free(kept);
    return gone;
}

/* ------------------------------------------------------------------ the sample libraries a host has
 * (docs/M0-AUDIT.md 58). Two places, each a folder of folders and sound files, read only: 0 the person's own (on the
 * Move its User Library's Samples), 1 the Move's factory sounds. A host elsewhere names them by FD_SAMPLES and
 * FD_CORELIB, or has none. A page is given listings and the files themselves, for hearing one before it is loaded;
 * nothing here writes, and nothing outside the two folders is ever named: a path asked for is taken apart, its parts
 * checked, and what it comes to on the disk must lie inside the place. */
static const char *lib_root(int place)
{
    static char root[4][400];
    static int got;
    if (!got) {
        const char *a = getenv("FD_SAMPLES"), *b = getenv("FD_CORELIB"), *k = getenv("FD_COREKITS");
        char *r;
        got = 1;
        if ((r = realpath(a && a[0] ? a : "/data/UserData/UserLibrary/Samples", 0)))
            snprintf(root[0], sizeof root[0], "%s", r), free(r);
        if ((r = realpath(b && b[0] ? b : "/data/CoreLibrary/Samples", 0)))
            snprintf(root[1], sizeof root[1], "%s", r), free(r);
        if ((r = realpath(k && k[0] ? k : "/data/CoreLibrary/Track Presets/Drums", 0)))       /* the third: the Move's own kits (section 64) */
            snprintf(root[2], sizeof root[2], "%s", r), free(r);
        {   /* the fourth: the libraries of the Schwung Multisampler module, where it is installed (docs/M0-AUDIT.md 101): read, never written */
            const char *m = getenv("FD_MULTILIB");
            if ((r = realpath(m && m[0] ? m : "/data/UserData/schwung/modules/sound_generators/sfz/instruments", 0)))
                snprintf(root[3], sizeof root[3], "%s", r), free(r);
        }
    }
    if (place == 4) {                                   /* the fifth: the projects, a folder each with its kept sounds in sounds/ (docs/M0-AUDIT.md 119): read, never written
                                                         * through here. It lies beside the open project's folder, so it is asked for each time */
        static char proj[400];
        char up[420], *r;
        proj[0] = 0;
        if (g_pdir[0]) {
            snprintf(up, sizeof up, "%s/..", g_pdir);
            if ((r = realpath(up, 0)))
                snprintf(proj, sizeof proj, "%s", r), free(r);
        }
        return proj[0] ? proj : 0;
    }
    return place >= 0 && place < 4 && root[place][0] ? root[place] : 0;
}
int so_lib_sound(const char *name)                      /* by its name, a sound file this engine reads */
{
    const char *dot = strrchr(name, '.');
    return dot && (!strcasecmp(dot, ".wav") || !strcasecmp(dot, ".aif") || !strcasecmp(dot, ".aiff") || !strcasecmp(dot, ".aifc"));
}
/* what a place lists besides its folders: the sound files this engine reads; in the place of the Move's kits, its kits */
static int lib_wants(int place, const char *name)
{
    const char *dot = strrchr(name, '.');
    return place == 2 ? dot && !strcasecmp(dot, ".json") : place == 3 ? mu_is_file(name) : so_lib_sound(name);
}
/* rel: folders and a name with '/' between, "" the place itself. 1: out is that path, and it lies inside the place */
int so_lib_path(int place, const char *rel, char *out, int cap)
{
    const char *root = lib_root(place), *p = rel ? rel : "";
    char full[1300], *real;
    size_t rn;
    int ok;
    if (!root || strlen(p) > 800 || p[0] == '/')
        return 0;
    while (*p) {                                        /* each part: not hidden, not "." or "..", nothing but a name */
        const size_t n = strcspn(p, "/");
        size_t k;
        if (n == 0 || p[0] == '.' || n > 255)
            return 0;
        for (k = 0; k < n; k++)
            if ((unsigned char)p[k] < 32 || p[k] == '\\')
                return 0;
        p += n;
        if (*p == '/')
            p++;
    }
    snprintf(full, sizeof full, "%s%s%s", root, rel && rel[0] ? "/" : "", rel ? rel : "");
    if (!(real = realpath(full, 0)))
        return 0;
    rn = strlen(root);
    ok = !strncmp(real, root, rn) && (real[rn] == 0 || real[rn] == '/') && (int)strlen(real) < cap;
    if (ok)
        snprintf(out, (size_t)cap, "%s", real);
    free(real);
    return ok;
}
/* ------------------------------------------------------------------ the person's own library written to
 * (docs/M0-AUDIT.md 88). Only place 0, the person's own samples: a folder made, a folder or a sound given another
 * name where it lies, a WAV file put in. Nothing is ever written over or taken away, and every path is the place's
 * own by so_lib_path, so nothing outside it can be named. 1: done. 0: it could not be. -1: that name is taken. */
static int lib_name_ok(const char *nm)
{
    size_t k, n = strlen(nm);
    if (n < 1 || n > 100 || nm[0] == '.' || nm[0] == ' ' || nm[n - 1] == ' ' || nm[n - 1] == '.')
        return 0;
    for (k = 0; k < n; k++)
        if ((unsigned char)nm[k] < 32 || strchr("/\\:*?\"<>|", nm[k]))
            return 0;
    return 1;
}
/* rel as the folder it lies in (which must be there) and its own name: 1, and full is where it would be on the disk */
static int lib_new(const char *rel, char *full, int cap, const char **name)
{
    char parent[900], dir[1300];
    const char *sl = rel ? strrchr(rel, '/') : 0, *nm = sl ? sl + 1 : rel;
    if (!rel || strlen(rel) > 800 || !lib_name_ok(nm))
        return 0;
    snprintf(parent, sizeof parent, "%.*s", sl ? (int)(sl - rel) : 0, rel);
    if (!so_lib_path(0, parent, dir, (int)sizeof dir) || snprintf(full, (size_t)cap, "%s/%s", dir, nm) >= cap)
        return 0;
    if (name)
        *name = nm;
    return 1;
}
int so_lib_mkdir(const char *rel)
{
    char full[1500];
    struct stat st;
    if (!lib_new(rel, full, (int)sizeof full, 0))
        return 0;
    if (lstat(full, &st) == 0)
        return -1;
    return mkdir(full, 0755) == 0;
}
int so_lib_rename(const char *rel, const char *newname)
{
    char old[1300], to[1500], nm[160];
    const char *dot, *sl;
    struct stat st;
    if (!rel || !rel[0] || !newname || !so_lib_path(0, rel, old, (int)sizeof old) || lstat(old, &st) != 0 || !(S_ISREG(st.st_mode) || S_ISDIR(st.st_mode)))
        return 0;
    snprintf(nm, sizeof nm, "%.100s", newname);
    dot = strrchr(old, '.'), sl = strrchr(old, '/');
    if (S_ISREG(st.st_mode)) {                          /* a sound keeps the kind of file it is */
        if (!so_lib_sound(old) || !dot || dot < sl)
            return 0;
        if (!so_lib_sound(nm) || strcasecmp(strrchr(nm, '.'), dot))
            snprintf(nm + strlen(nm), sizeof nm - strlen(nm), "%s", dot);
    }
    if (!lib_name_ok(nm) || !sl || snprintf(to, sizeof to, "%.*s/%s", (int)(sl - old), old, nm) >= (int)sizeof to)
        return 0;
    if (lstat(to, &st) == 0)
        return -1;
    return rename(old, to) == 0;
}
int so_lib_put(const char *rel, const void *data, size_t n)
{
    char full[1500], tmp[1520];
    const char *nm, *dot;
    const uint8_t *b = data;
    struct stat st;
    FILE *f;
    if (!lib_new(rel, full, (int)sizeof full, &nm) || !(dot = strrchr(nm, '.')) || strcasecmp(dot, ".wav"))
        return 0;
    if (!b || n < 44 || n > 64u * 1024 * 1024 || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4))      /* a WAV file by its first bytes, and of a size a sampler would take */
        return 0;
    if (lstat(full, &st) == 0)
        return -1;
    snprintf(tmp, sizeof tmp, "%s.part", full);
    if (!(f = fopen(tmp, "wb")))
        return 0;
    if (fwrite(b, 1, n, f) != n || fclose(f) != 0) {
        remove(tmp);
        return 0;
    }
    if (rename(tmp, full) != 0) {
        remove(tmp);
        return 0;
    }
    return 1;
}
static int lib_cmp(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }
static void lib_json(char **o, size_t *n, size_t *cap, const char *s, int quote)
{
    const size_t need = strlen(s) * 6 + 4;
    if (*n + need > *cap) {
        char *g = realloc(*o, *cap = (*n + need) * 2);
        if (!g)
            return;
        *o = g;
    }
    if (!quote) {
        *n += (size_t)sprintf(*o + *n, "%s", s);
        return;
    }
    (*o)[(*n)++] = '"';
    for (; *s; s++) {
        const unsigned char ch = (unsigned char)*s;
        if (ch == '"' || ch == '\\') (*o)[(*n)++] = '\\', (*o)[(*n)++] = (char)ch;
        else if (ch < 32) *n += (size_t)sprintf(*o + *n, "\\u%04x", ch);
        else (*o)[(*n)++] = (char)ch;
    }
    (*o)[(*n)++] = '"', (*o)[*n] = 0;
}
/* a folder of a place as a line of JSON: {"place","path","dir":the folder on this host,"dirs":[names],"files":[names]}:
 * folders that are not hidden, and the sound files this engine reads; each by name, A to Z. malloc'd; 0: no such */
char *so_lib_list(int place, const char *rel) { return so_lib_list2(place, rel, 0); }
/* inst: the instruments MULTI reads in place of the sound files (docs/M0-AUDIT.md 101) */
char *so_lib_list2(int place, const char *rel, int inst)
{
    char dir[1300], *names[2][1000], *o;
    size_t n = 0, cap = 4096;
    int cnt[2] = { 0, 0 }, k, i;
    struct dirent *e;
    DIR *d;
    if (!so_lib_path(place, rel, dir, (int)sizeof dir) || !(d = opendir(dir)))
        return 0;
    while ((e = readdir(d))) {
        char p[1600];
        struct stat st;
        if (e->d_name[0] == '.' || strlen(e->d_name) > 255)
            continue;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (stat(p, &st) != 0)
            continue;
        k = S_ISDIR(st.st_mode) ? 0 : S_ISREG(st.st_mode) && (inst ? mu_is_file(e->d_name) : lib_wants(place, e->d_name)) ? 1 : -1;
        if (k >= 0 && cnt[k] < 1000)
            names[k][cnt[k]++] = strdup(e->d_name);
    }
    closedir(d);
    if (!(o = malloc(cap)))
        return 0;
    n = (size_t)sprintf(o, "{\"place\":%d,\"path\":", place);
    lib_json(&o, &n, &cap, rel ? rel : "", 1);
    lib_json(&o, &n, &cap, ",\"dir\":", 0);
    lib_json(&o, &n, &cap, dir, 1);
    for (k = 0; k < 2; k++) {
        qsort(names[k], (size_t)cnt[k], sizeof names[k][0], lib_cmp);
        lib_json(&o, &n, &cap, k ? ",\"files\":[" : ",\"dirs\":[", 0);
        for (i = 0; i < cnt[k]; i++) {
            if (i)
                lib_json(&o, &n, &cap, ",", 0);
            lib_json(&o, &n, &cap, names[k][i], 1);
            free(names[k][i]);
        }
        lib_json(&o, &n, &cap, "]", 0);
    }
    lib_json(&o, &n, &cap, "}", 0);
    return o;
}

/* .. and for a host's own controls (docs/M0-AUDIT.md 62): a folder of a place as rows, its folders first and then its
 * sound files, each A to Z. kind: 1 a folder, 2 a sound. How many rows there are, at most max */
static int dir_cmp(const void *a, const void *b) { return strcasecmp((const char *)a, (const char *)b); }
int so_lib_dir(int place, const char *rel, char names[][160], uint8_t *kind, int max) { return so_lib_dir2(place, rel, names, kind, max, 0); }
/* inst: the files listed are the instruments MULTI plays (.sfz, .dspreset), whatever the place */
int so_lib_dir2(int place, const char *rel, char names[][160], uint8_t *kind, int max, int inst)
{
    char dir[1300];
    struct dirent *e;
    int n = 0, nd, i;
    DIR *d;
    if (max < 1 || !so_lib_path(place, rel, dir, (int)sizeof dir))
        return 0;
    for (i = 0; i < 2; i++) {                           /* the folders, then the sounds */
        const int from = n;
        if (!(d = opendir(dir)))
            return n;
        while ((e = readdir(d)) && n < max) {
            char p[1600];
            struct stat st;
            if (e->d_name[0] == '.' || strlen(e->d_name) >= 160)
                continue;
            snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
            if (stat(p, &st) != 0 || (i == 0 ? !S_ISDIR(st.st_mode) : !(S_ISREG(st.st_mode) && (inst ? mu_is_file(e->d_name) : lib_wants(place, e->d_name)))))
                continue;
            snprintf(names[n], 160, "%s", e->d_name), kind[n++] = (uint8_t)(i + 1);
        }
        closedir(d);
        qsort(names[from], (size_t)(n - from), 160, dir_cmp);
    }
    (void)nd;
    return n;
}
/* where in a place a file is: 1 with its folder in rel and its own name in name, when path lies inside that place */
int so_lib_where(int place, const char *path, char *rel, int cap, char *name, int ncap)
{
    const char *root = lib_root(place), *in, *cut;
    size_t rn;
    if (!root || !path)
        return 0;
    rn = strlen(root);
    if (strncmp(path, root, rn) || path[rn] != '/')
        return 0;
    in = path + rn + 1, cut = strrchr(in, '/');
    snprintf(rel, (size_t)cap, "%.*s", cut ? (int)(cut - in) : 0, in);
    snprintf(name, (size_t)ncap, "%s", cut ? cut + 1 : in);
    return name[0] != 0;
}

/* One of the Move's own kits (docs/M0-AUDIT.md 64), read from its place among them and written as a kit of this
 * engine's (store.c, st_movekit_text): its pads name the samples of the Move's library where they lie on this host. */
/* rel: the kit's folder and file among the Move's kits ("Electronic/808 Kit.json"). name: what it is called here: its
 * file's name without the word Kit, in capitals. The text from malloc; 0: there is no such kit */
static int kit_find(const char *rel, char *out, int cap) { return so_lib_path(1, rel, out, cap); }
char *so_movekit_read(const char *rel, char *name, int ncap, size_t *out_n, int *left)
{
    char path[1300], base[64], *abl, *text;
    const char *dot = rel ? strrchr(rel, '.') : 0, *cut = rel ? strrchr(rel, '/') : 0;
    FILE *f;
    long sz;
    int i, k = 0;
    if (!dot || strcasecmp(dot, ".json") || !so_lib_path(2, rel, path, sizeof path) || !(f = fopen(path, "rb")))
        return 0;
    fseek(f, 0, SEEK_END), sz = ftell(f), fseek(f, 0, SEEK_SET);
    if (sz < 2 || sz > 1024 * 1024 || !(abl = malloc((size_t)sz + 1))) {
        fclose(f);
        return 0;
    }
    sz = (long)fread(abl, 1, (size_t)sz, f), abl[sz] = 0;
    fclose(f);
    snprintf(base, sizeof base, "%.*s", (int)(dot - (cut ? cut + 1 : rel)), cut ? cut + 1 : rel);
    for (i = 0; base[i] && k < ncap - 1; i++) {         /* "BADSISTA Kit 1": BADSISTA 1 */
        if (!strncasecmp(base + i, " Kit", 4) && (base[i + 4] == 0 || base[i + 4] == ' ')) {
            i += 3;
            continue;
        }
        name[k++] = (char)toupper((unsigned char)base[i]);
    }
    name[k] = 0;
    text = st_movekit_text(abl, (size_t)sz, name, kit_find, out_n, left);
    free(abl);
    return text;
}
