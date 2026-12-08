/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The recorded-render check (docs/M0-AUDIT.md, M0b). It plays each scene of tools/scenes.h through the engine and
 * compares what came out with a recording kept in tests/golden, so a change that was meant to leave the sound alone
 * can be shown to have left it alone.
 *
 * The recording is not the audio (half a minute of it is megabytes) but its outline: for every 2048 frames, the
 * level of each side, the peak, and how often the signal crossed zero. A changed gain, filter, envelope or note
 * timing moves these; a changed sound that keeps all four in every window would pass, which is the price of a
 * recording small enough to keep in the repository.
 *
 *   fd-golden check DIR        every scene against DIR/<scene>.ref; exit 1 if any differs
 *   fd-golden write DIR        record every scene into DIR
 *   fd-golden wav DIR          every scene as DIR/<scene>.wav, to listen to
 *   fd-golden check1|write1|wav1 SCENE FILE      one scene, in this process (what the three above run) */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

#define WIN 2048
typedef struct { float l, r, peak; int zc; } win_t;

/* plays a scene, filling its outline; with a file, also writes the audio as 16-bit stereo */
static int play(const fd_scene *sc, win_t *out, int cap, FILE *wav)
{
    const long total = (long)(sc->seconds * FD_SR), mid = (long)(sc->mid_at * FD_SR);
    long done = 0;
    int n = 0, fill = 0, did_mid = 0;
    double sl = 0, sr = 0;
    float pk = 0, last = 0;
    int zc = 0;
    w_init();
    sc->start();
    while (done < total) {
        const float *o;
        int i;
        if (sc->mid && !did_mid && done >= mid)
            sc->mid(), did_mid = 1;
        o = w_render(128);
        for (i = 0; i < 128; i++) {
            const float a = o[i], b = o[128 + i], m = a + b;
            sl += (double)a * a, sr += (double)b * b;
            if (fabsf(a) > pk) pk = fabsf(a);
            if (fabsf(b) > pk) pk = fabsf(b);
            if ((m > 0) != (last > 0) && m != 0)
                zc++;
            if (m != 0)
                last = m;
            if (wav) {
                const int16_t s[2] = { (int16_t)lrintf(a * 32767.0f), (int16_t)lrintf(b * 32767.0f) };
                fwrite(s, 2, 2, wav);
            }
            if (++fill == WIN) {
                if (n < cap)
                    out[n].l = (float)sqrt(sl / WIN), out[n].r = (float)sqrt(sr / WIN), out[n].peak = pk, out[n].zc = zc;
                n++, fill = 0, sl = sr = 0, pk = 0, zc = 0;
            }
        }
        done += 128;
    }
    return n < cap ? n : cap;
}

static void wav_head(FILE *f, long frames)
{
    const uint32_t bytes = (uint32_t)(frames * 4), h[11] = { 0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16,
        0x00020001, FD_SR, FD_SR * 4, 0x00100004, 0x61746164, bytes };
    fwrite(h, 4, 11, f);
}

/* how far two levels are apart, as a share of the larger; levels under a thousandth are measured against a thousandth */
static float apart(float a, float b)
{
    const float m = fabsf(a) > fabsf(b) ? fabsf(a) : fabsf(b);
    return fabsf(a - b) / (m > 1e-3f ? m : 1e-3f);
}
#define TOL 5e-4f               /* a twentieth of a percent: an unoptimised build of the same code differs by far less */

static int one(const char *mode, const char *name, const char *path)
{
    static win_t now[4096], was[4096];
    const fd_scene *sc = scene_named(name);
    FILE *f;
    int n, i, bad = 0, nw = 0;
    float loud = 0, worst = 0;
    if (!sc) {
        fprintf(stderr, "fd-golden: no scene called %s\n", name);
        return 2;
    }
    if (!strcmp(mode, "wav1")) {
        if (!(f = fopen(path, "wb")))
            return perror(path), 2;
        wav_head(f, (long)(sc->seconds * FD_SR) / 128 * 128 + 128);
        play(sc, now, 4096, f);
        fclose(f);
        printf("  %-12s written to %s\n", name, path);
        return 0;
    }
    n = play(sc, now, 4096, 0);
    for (i = 0; i < n; i++)
        if (now[i].peak > loud)
            loud = now[i].peak;
    if (!strcmp(mode, "write1")) {
        if (!(f = fopen(path, "w")))
            return perror(path), 2;
        fprintf(f, "# fd-golden 1 scene=%s rate=%d window=%d windows=%d: left level, right level, peak, zero crossings\n",
                name, FD_SR, WIN, n);
        for (i = 0; i < n; i++)
            fprintf(f, "%.7f %.7f %.7f %d\n", (double)now[i].l, (double)now[i].r, (double)now[i].peak, now[i].zc);
        fclose(f);
        printf("  %-12s recorded: %d windows, loudest peak %.3f\n", name, n, (double)loud);
        return loud > 0.01f ? 0 : (fprintf(stderr, "fd-golden: %s is silent; not a useful recording\n", name), 2);
    }
    if (!(f = fopen(path, "r"))) {
        fprintf(stderr, "fd-golden: no recording at %s (make golden-update records one)\n", path);
        return 2;
    }
    {
        char line[256];
        while (fgets(line, sizeof line, f) && nw < 4096)
            if (line[0] != '#' && sscanf(line, "%f %f %f %d", &was[nw].l, &was[nw].r, &was[nw].peak, &was[nw].zc) == 4)
                nw++;
        fclose(f);
    }
    if (nw != n) {
        printf("  %-12s DIFFERS: %d windows now, %d recorded\n", name, n, nw);
        return 1;
    }
    for (i = 0; i < n; i++) {
        /* crossings are only compared where there is sound: below a ten-thousandth they are the last bits of a tail */
        const int dz = abs(now[i].zc - was[i].zc), quiet = now[i].peak < 1e-4f && was[i].peak < 1e-4f;
        const int zok = quiet || dz <= 3 + (was[i].zc + now[i].zc) * 3 / 200;
        const float d1 = apart(now[i].l, was[i].l), d2 = apart(now[i].r, was[i].r), d3 = apart(now[i].peak, was[i].peak);
        const float d = d1 > d2 ? (d1 > d3 ? d1 : d3) : (d2 > d3 ? d2 : d3);
        if (d > worst)
            worst = d;
        if (d <= TOL && zok)
            continue;
        if (bad++ < 4)
            printf("  %-12s at %6.2f s: level %.5f %.5f peak %.5f crossings %d; recorded %.5f %.5f %.5f %d\n", name,
                   (double)i * WIN / FD_SR, (double)now[i].l, (double)now[i].r, (double)now[i].peak, now[i].zc,
                   (double)was[i].l, (double)was[i].r, (double)was[i].peak, was[i].zc);
    }
    if (bad)
        printf("  %-12s DIFFERS in %d of %d windows; furthest level %.3f%% off\n", name, bad, n, (double)worst * 100);
    else
        printf("  %-12s as recorded (%d windows, loudest peak %.3f, furthest level %.4f%% off)\n", name, n, (double)loud, (double)worst * 100);
    return bad ? 1 : 0;
}

int main(int argc, char **argv)
{
    int i, worst = 0;
    if (argc == 4 && (!strcmp(argv[1], "check1") || !strcmp(argv[1], "write1") || !strcmp(argv[1], "wav1")))
        return one(argv[1], argv[2], argv[3]);
    if (argc != 3 || (strcmp(argv[1], "check") && strcmp(argv[1], "write") && strcmp(argv[1], "wav"))) {
        fprintf(stderr, "usage: fd-golden check|write|wav DIR\n");
        return 2;
    }
    for (i = 0; i < FD_NSCENES; i++) {                  /* a scene a process: a fresh engine each time */
        char cmd[1024];
        int rc;
        snprintf(cmd, sizeof cmd, "'%s' %s1 %s '%s/%s.%s'", argv[0], argv[1], FD_SCENES[i].name, argv[2],
                 FD_SCENES[i].name, !strcmp(argv[1], "wav") ? "wav" : "ref");
        fflush(stdout);
        rc = system(cmd);
        rc = rc == -1 ? 2 : (rc >> 8) & 0xFF;
        if (rc > worst)
            worst = rc;
    }
    if (!strcmp(argv[1], "check"))
        printf(worst ? "golden: FAILED\n" : "golden: the sound is as recorded\n");
    return worst;
}
