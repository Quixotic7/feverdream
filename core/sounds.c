/* SPDX-License-Identifier: MPL-2.0 */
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
#include <sys/stat.h>
#include <unistd.h>

#include "cmd.h"
#include "core.h"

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
int fd_host_keep(const char *name, const float *pcm, int frames, char *ref, int cap)
{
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
    for (i = 0; name && name[i] && k < 23; i++)
        file[k++] = isalnum((unsigned char)name[i]) || name[i] == '-' ? name[i] : '_';
    if (!k)
        file[k++] = 'S';
    snprintf(file + k, sizeof file - k, "-%08x.wav", (unsigned)fp);
    snprintf(path, sizeof path, "%s/sounds/%s", g_pdir, file);
    snprintf(ref, (size_t)cap, "proj:%s", file);
    if (stat(path, &st) == 0 && (size_t)st.st_size == 44 + sizeof(float) * (size_t)frames)
        return 1;                                       /* it is there already */
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!(f = fopen(tmp, "wb")))
        return 0;
    memcpy(h, "RIFF", 4), w32(h + 4, 36 + 4 * (uint32_t)frames), memcpy(h + 8, "WAVEfmt ", 8), w32(h + 16, 16);
    h[20] = 3, h[21] = 0, h[22] = 1, h[23] = 0;         /* float, one channel */
    w32(h + 24, FD_SR), w32(h + 28, FD_SR * 4), h[32] = 4, h[33] = 0, h[34] = 32, h[35] = 0;
    memcpy(h + 36, "data", 4), w32(h + 40, 4 * (uint32_t)frames);
    if (fwrite(h, 1, 44, f) != 44 || fwrite(pcm, sizeof(float), (size_t)frames, f) != (size_t)frames) {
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
 * that one folder: nothing the project merely points at is ever touched. */
int fd_host_clean(char (*names)[64], int n)
{
    char dir[440], path[720];
    struct dirent *e;
    DIR *d;
    int gone = 0, i;
    if (!g_pdir[0])
        return 0;
    snprintf(dir, sizeof dir, "%s/sounds", g_pdir);
    if (!(d = opendir(dir)))
        return 0;
    while ((e = readdir(d))) {
        if (!plain(e->d_name))
            continue;
        for (i = 0; i < n; i++)
            if (!strcmp(names[i], e->d_name))
                break;
        if (i < n)
            continue;
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (unlink(path) == 0)
            gone++;
    }
    closedir(d);
    return gone;
}
