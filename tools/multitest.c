/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of MULTI, the multisample player (docs/M0-AUDIT.md 101). A small library is written into a folder: tones as
 * WAV files, an SFZ file over them and a DecentSampler preset; one recording is a FLAC file kept with the checks.
 * The instrument is read as a host with files reads it, played through the engine's own calls, and what comes out is
 * measured. No sound card.
 *
 *   fd-multitest DIR FLAC     DIR: an empty folder to write the library into. FLAC: tests/multi/tone660.flac */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "multi.h"
#include "scenes.h"

#define PI 3.14159265358979
static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static int cmdb(int op, int t, int a, int b, const char *blob, fd_reply *r)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, -1, -1, -1, a, b, 0, 0 };
    fd_reply mine;
    return fd_cmd_apply(&k, blob, blob ? (int)strlen(blob) : 0, r ? r : &mine);
}
char *w_save(void);
static int zc(int a, int b, int d, float v, const char *blob)   /* ZONE on track 2 (docs/DEVICES-PLAN.md 4) */
{
    const fd_cmd k = { FC_ZONE, 0, 0, 1, -1, -1, -1, a, b, d, v };
    fd_reply r;
    fd_cmd_apply(&k, blob, blob ? (int)strlen(blob) : 0, &r);
    return r.result;
}
static fd_project g_back;

/* a tone as a 16-bit WAV file; loop: with a smpl chunk naming that loop */
static void wav(const char *dir, const char *name, double hz, double secs, int rate, int ch, int ls, int le)
{
    char path[600];
    const int n = (int)(secs * rate), bytes = n * ch * 2;
    uint8_t h[44] = "RIFF....WAVEfmt ";
    FILE *f;
    int i, c;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    if (!(f = fopen(path, "wb")))
        return;
#define W32(p, v) ((p)[0] = (uint8_t)(v), (p)[1] = (uint8_t)((v) >> 8), (p)[2] = (uint8_t)((v) >> 16), (p)[3] = (uint8_t)((v) >> 24))
    W32(h + 4, 36 + bytes + (le ? 68 : 0)), W32(h + 16, 16), h[20] = 1, h[22] = (uint8_t)ch, W32(h + 24, rate), W32(h + 28, rate * ch * 2), h[32] = (uint8_t)(ch * 2), h[34] = 16;
    memcpy(h + 36, "data", 4), W32(h + 40, bytes);
    fwrite(h, 1, 44, f);
    for (i = 0; i < n; i++)
        for (c = 0; c < ch; c++) {
            const int16_t v = (int16_t)(12000.0 * sin(2 * PI * hz * i / rate));
            fputc(v & 255, f), fputc((v >> 8) & 255, f);
        }
    if (le) {
        uint8_t s[68];
        memset(s, 0, sizeof s);
        memcpy(s, "smpl", 4), W32(s + 4, 60), W32(s + 8 + 28, 1), W32(s + 8 + 44, ls), W32(s + 8 + 48, le - 1);
        fwrite(s, 1, 68, f);
    }
    fclose(f);
}
static void text(const char *dir, const char *name, const char *t)
{
    char path[600];
    FILE *f;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    if ((f = fopen(path, "w")))
        fputs(t, f), fclose(f);
}

#define NOUT (44100 * 8)
static float OUT[NOUT], OUTR[NOUT];
static long nout;
static void rec(double seconds, int serve)
{
    long blocks = (long)(seconds * FD_SR / 128 + 0.5), i;
    int k;
    for (i = 0; i < blocks && nout + 128 <= NOUT; i++) {
        const float *o;
        if (serve)
            mu_service();
        o = w_render(128);
        for (k = 0; k < 128; k++)
            OUT[nout] = o[k], OUTR[nout++] = o[128 + k];
    }
}
static float peak(double a, double b)
{
    long i, ia = (long)(a * FD_SR), ib = (long)(b * FD_SR);
    float p = 0;
    for (i = ia < 0 ? 0 : ia; i < ib && i < nout; i++)
        if (fabsf(OUT[i]) > p)
            p = fabsf(OUT[i]);
    return p;
}
static float peakr(double a, double b)
{
    long i, ia = (long)(a * FD_SR), ib = (long)(b * FD_SR);
    float p = 0;
    for (i = ia < 0 ? 0 : ia; i < ib && i < nout; i++)
        if (fabsf(OUTR[i]) > p)
            p = fabsf(OUTR[i]);
    return p;
}
static double hz(double a, double b)        /* the tone between two times, from where it crosses nothing going up: the first such place to the last */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(b * FD_SR), n = 0;
    double first = 0, last = 0;
    for (i = ia + 1; i < ib && i < nout; i++)
        if (OUT[i - 1] < 0 && OUT[i] >= 0) {
            const double at = (double)(i - 1) + (double)(-OUT[i - 1] / (OUT[i] - OUT[i - 1]));
            if (!n++)
                first = at;
            last = at;
        }
    return n > 1 ? (double)(n - 1) * FD_SR / (last - first) : 0;
}
static double gap(double a, double b)       /* the longest stretch of silence between two times, in seconds */
{
    long i, ia = (long)(a * FD_SR), ib = (long)(b * FD_SR), run = 0, best = 0;
    for (i = ia; i < ib && i < nout; i++) {
        run = fabsf(OUT[i]) < 0.0005f ? run + 1 : 0;
        if (run > best)
            best = run;
    }
    return (double)best / FD_SR;
}
static void note(int key, int vel) { K(FC_PAD, 1, -1, -1, key, vel, 0, 0); }
static void hush(void)
{
    K(FC_PLAY, -1, -1, -1, 0, 0, 0, 0);
    nout = 0;
    rec(0.05, 1);
    nout = 0;
}
static void fresh(void) { int i; for (i = 0; i < 3; i++) rec(0.4, 1); nout = 0; }        /* what rang on has ended */

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : 0, *flac = argc > 2 ? argv[2] : 0;
    char sub[600], path[700], d[300];
    const mu_info *in;
    fd_reply r;
    if (!dir || !flac) {
        fprintf(stderr, "fd-multitest DIR FLAC\n");
        return 2;
    }
    snprintf(sub, sizeof sub, "%s/Samples", dir);
    mkdir(dir, 0755), mkdir(sub, 0755);
    wav(sub, "a440.wav", 440, 0.5, 44100, 1, 0, 0);
    wav(sub, "soft300.wav", 300, 0.5, 44100, 1, 0, 0);
    wav(sub, "rr500.wav", 500, 0.3, 44100, 1, 0, 0);
    wav(sub, "rr700.wav", 700, 0.3, 44100, 1, 0, 0);
    wav(sub, "long220.wav", 220, 4.0, 44100, 2, 0, 0);
    wav(sub, "loop330.wav", 330, 0.2, 22050, 1, 441, 3969);     /* at half the engine's rate: 330 Hz as it is, when played at its own speed */
    wav(sub, "rel900.wav", 900, 0.2, 44100, 1, 0, 0);
    wav(sub, "hat1000.wav", 1000, 1.0, 44100, 1, 0, 0);
    wav(sub, "hat1500.wav", 1500, 0.3, 44100, 1, 0, 0);
    {
        char cp[1400];
        snprintf(cp, sizeof cp, "cp '%s' '%s/tone660.flac'", flac, sub);
        if (system(cp) != 0)
            fprintf(stderr, "the FLAC file could not be copied\n");
    }
    text(dir, "inc.sfz", "<region> sample=rel900.wav key=30 trigger=release\n");
    text(dir, "test.sfz",
         "// a library for the checks\n"
         "#define $ROOT 69\n"
         "<control> default_path=Samples/\n"
         "<global> ampeg_release=0.05\n"
         "<group> lokey=60 hikey=84 pitch_keycenter=$ROOT\n"
         "<region> sample=A440.WAV lovel=64 hivel=127\n"
         "<region> sample=soft300.wav lovel=1 hivel=63 pitch_keycenter=69\n"
         "<group> key=40 seq_length=2\n"
         "<region> sample=rr500.wav seq_position=1 <region> sample=rr700.wav seq_position=2\n"
         "<group>\n"
         "<region> sample=long220.wav key=45 pan=-100\n"
         "<region> sample=tone660.flac key=50\n"
         "<region> sample=loop330.wav key=52 loop_mode=loop_continuous\n"
         "<region> sample=loop330.wav key=53 loop_mode=no_loop\n"
         "<region> sample=a440.wav key=30 volume=-6 // a key with a release sample\n"
         "#include \"inc.sfz\"\n"
         "<group> group=1 off_by=1 loop_mode=one_shot\n"
         "<region> sample=hat1000.wav key=36\n"
         "<region> sample=hat1500.wav key=37\n"
         "<region> sample=gone.wav key=38\n");
    text(dir, "test.dspreset",
         "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<DecentSampler minVersion=\"1.0.0\">\n <!-- <sample path=\"no.wav\"/> -->\n"
         " <groups attack=\"0.0\" release=\"0.05\" volume=\"-3dB\">\n  <group tuning=\"12\">\n"
         "   <sample path=\"Samples/a440.wav\" rootNote=\"69\" loNote=\"60\" hiNote=\"72\"/>\n  </group>\n"
         "  <group seqMode=\"round_robin\" seqLength=\"2\">\n"
         "   <sample path=\"Samples/rr500.wav\" rootNote=\"40\" loNote=\"40\" hiNote=\"40\" seqPosition=\"1\"/>\n"
         "   <sample path=\"Samples/rr700.wav\" rootNote=\"40\" loNote=\"40\" hiNote=\"40\" seqPosition=\"2\"/>\n  </group>\n </groups>\n</DecentSampler>\n");

    w_init();
    w_new();
    {
        const fd_cmd k = { FC_ENGINE, 0, 0, 1, -1, -1, -1, EN_MULTI, 0, 0, 0 };
        if (!fd_cmd_apply(&k, 0, 0, &r))
            printf("     (the instrument was refused: %s)\n", r.err);
    }
    rec(0.1, 1);
    {
        fd_inst q;
        const int found = r_find(&P, 1, P.t[1].id_src, &q);
        snprintf(d, sizeof d, "track 2: type %d engine %d, device %s", P.t[1].type, P.t[1].engine, found ? q.ty->dev->name : "none");
        ok("MULTI is an instrument a synth track can hold, and a device like any other", P.t[1].type == TY_SYNTH && P.t[1].engine == EN_MULTI && found && q.ty->type == DT_MULTI && q.ty->dev->npar == MU_NP, d);
    }
    note(69, 100), rec(0.2, 1), note(69, 0);
    ok("with no instrument it is silent", peak(0, 0.2) == 0, "");

    /* ---- the command that names its instrument */
    snprintf(path, sizeof path, "%s/test.sfz", dir);
    {
        const int bad = cmdb(FC_PAD_FILE, 1, 0, 0, "Samples/a440.wav", &r);
        const int good = cmdb(FC_PAD_FILE, 1, 0, 0, path, &r);
        const char *sv = w_save();
        snprintf(d, sizeof d, "a .wav %s; the track names %.40s.., called %s", bad ? "taken" : "refused", P.t[1].slot[0].path, P.t[1].dname);
        ok("its instrument is named by a command, which takes an .sfz or a .dspreset and nothing else", !bad && good && !strcmp(P.t[1].slot[0].path, path) && !strcmp(P.t[1].dname, "test"), d);
        ok("the project file keeps the name", sv && strstr(sv, "test.sfz") != 0, "");
        K(FC_UNDO, -1, -1, -1, 0, 0, 0, 0);
        snprintf(d, sizeof d, "after undo it names \"%s\"", P.t[1].slot[0].path);
        ok("naming it is a step of undo", !mu_is_file(P.t[1].slot[0].path), d);
        K(FC_UNDO, -1, -1, -1, 1, 0, 0, 0);
    }

    /* ---- read from the disk */
    {
        const int got = mu_load(1, path);
        in = mu_about(1);
        snprintf(d, sizeof d, "%d regions, %d recordings, %d missing, %d read as they play, %ld bytes, keys %d to %d", in->nreg, in->nsmp, in->missing, in->streamed, in->bytes, in->lokey, in->hikey);
        ok("an SFZ file is read: its regions, its recordings found whatever their capitals, the one that is not there counted", got && in->state == MU_READY && in->nreg == 13 && in->nsmp == 12 && in->missing == 1, d);
        ok("the recordings longer than what is kept are marked to be read as they play", in->streamed == 3 && in->bytes < 2L * 1024 * 1024, d);
        ok("it knows which keys play", mu_key_plays(1, 60) && mu_key_plays(1, 84) && !mu_key_plays(1, 85) && !mu_key_plays(1, 38) && mu_key_plays(1, 40), "");
    }
    nout = 0;
    note(69, 100), rec(0.3, 1), note(69, 0), rec(0.3, 1);
    snprintf(d, sizeof d, "%.0f Hz, peak %.3f, then %.4f", hz(0.05, 0.25), (double)peak(0.05, 0.25), (double)peak(0.5, 0.6));
    ok("a key plays its region at the pitch its root gives, and ends when let go", fabs(hz(0.05, 0.25) - 440) < 6 && peak(0.05, 0.25) > 0.05f && peak(0.5, 0.6) < 0.002f, d);
    fresh();
    note(81, 100), rec(0.2, 1), note(81, 0);
    snprintf(d, sizeof d, "%.0f Hz", hz(0.05, 0.2));
    ok("an octave up the keys is an octave up", fabs(hz(0.05, 0.2) - 880) < 10, d);
    fresh();
    note(69, 40), rec(0.2, 1), note(69, 0);
    snprintf(d, sizeof d, "%.0f Hz", hz(0.05, 0.2));
    ok("a soft note plays the soft layer", fabs(hz(0.05, 0.2) - 300) < 6, d);
    fresh();
    {
        double a, b, c;
        note(40, 100), rec(0.15, 1), note(40, 0), a = hz(0.03, 0.13), fresh();
        note(40, 100), rec(0.15, 1), note(40, 0), b = hz(0.03, 0.13), fresh();
        note(40, 100), rec(0.15, 1), note(40, 0), c = hz(0.03, 0.13), fresh();
        snprintf(d, sizeof d, "%.0f, %.0f, %.0f Hz", a, b, c);
        ok("round robin: the recordings take turns", fabs(a - 500) < 8 && fabs(b - 700) < 8 && fabs(c - 500) < 8, d);
    }

    /* ---- past what is kept: from the disk */
    {
        const int before = mu_starved();
        note(45, 100), rec(3.5, 1), note(45, 0);
        snprintf(d, sizeof d, "%.0f Hz at 3 s, longest silence %.4f s, left %.3f right %.3f, starved %d times", hz(2.9, 3.4), gap(0.05, 3.5), (double)peak(2.9, 3.4), (double)peakr(2.9, 3.4), mu_starved() - before);
        ok("a recording longer than what is kept plays on from the disk without a gap", fabs(hz(2.9, 3.4) - 220) < 4 && gap(0.05, 3.5) < 0.003 && mu_starved() == before, d);
        ok("panned hard left it is in the left alone", peak(2.9, 3.4) > 0.05f && peakr(2.9, 3.4) < 0.001f, d);
        fresh();
        note(45, 100), rec(2.0, 0), note(45, 0);
        snprintf(d, sizeof d, "peak %.3f in the first half second, %.4f after 1.5 s, starved %d times", (double)peak(0.1, 0.5), (double)peak(1.5, 2.0), mu_starved() - before);
        ok("with nobody reading the disk it plays what is kept, falls silent and says so; nothing waits", peak(0.1, 0.5) > 0.05f && peak(1.5, 2.0) < 0.001f && mu_starved() > before, d);
        fresh();
    }
    note(50, 100), rec(1.8, 1), note(50, 0);
    snprintf(d, sizeof d, "%.0f Hz at 0.3 s, %.0f Hz at 1.5 s, longest silence %.4f s", hz(0.1, 0.5), hz(1.3, 1.7), gap(0.05, 1.8));
    ok("a FLAC recording at another rate plays at its own pitch, and on from the disk", fabs(hz(0.1, 0.5) - 660) < 6 && fabs(hz(1.3, 1.7) - 660) < 6 && gap(0.05, 1.8) < 0.003, d);
    fresh();

    /* ---- loops, release samples, groups */
    note(52, 100), rec(1.0, 1);
    snprintf(d, sizeof d, "%.0f Hz and peak %.3f at 0.8 s", hz(0.6, 0.95), (double)peak(0.6, 0.95));
    ok("a looped region sounds for as long as its key is held", fabs(hz(0.6, 0.95) - 330) < 6 && peak(0.6, 0.95) > 0.05f, d);
    note(52, 0), rec(0.4, 1);
    ok("and ends when it is let go", peak(1.3, 1.4) < 0.002f, "");
    fresh();
    note(53, 100), rec(0.5, 1), note(53, 0);
    snprintf(d, sizeof d, "peak %.4f at 0.4 s", (double)peak(0.35, 0.5));
    ok("the same recording where the region says no loop plays once", peak(0.05, 0.15) > 0.05f && peak(0.35, 0.5) < 0.002f, d);
    fresh();
    note(30, 100), rec(0.2, 1), note(30, 0), rec(0.15, 1);
    snprintf(d, sizeof d, "%.0f Hz held, %.0f Hz after", hz(0.05, 0.2), hz(0.22, 0.33));
    ok("a release region, brought in by #include, sounds when the key is let go", fabs(hz(0.05, 0.2) - 440) < 8 && fabs(hz(0.22, 0.33) - 900) < 40, d);
    fresh();
    note(36, 100), rec(0.1, 1), note(36, 0), note(37, 100), rec(0.2, 1), note(37, 0);
    snprintf(d, sizeof d, "%.0f Hz before, %.0f Hz after", hz(0.02, 0.1), hz(0.15, 0.3));
    ok("a group silences the group it names, and a one-shot plays on after its key is let go", fabs(hz(0.02, 0.1) - 1000) < 30 && fabs(hz(0.15, 0.3) - 1500) < 30, d);
    fresh();

    /* ---- its values */
    w_set(1, DV_SOUND, MU_TUNE, 12);
    note(69, 100), rec(0.2, 1), note(69, 0);
    snprintf(d, sizeof d, "%.0f Hz", hz(0.05, 0.2));
    ok("TUNE moves every region", fabs(hz(0.05, 0.2) - 880) < 10, d);
    w_set(1, DV_SOUND, MU_TUNE, 0);
    fresh();
    {
        float loud, quiet;
        note(69, 100), rec(0.2, 1), note(69, 0), loud = peak(0.05, 0.2), fresh();
        w_set(1, DV_SOUND, MU_LEVEL, 0.4f);
        note(69, 100), rec(0.2, 1), note(69, 0), quiet = peak(0.05, 0.2), fresh();
        w_set(1, DV_SOUND, MU_LEVEL, 0.8f);
        snprintf(d, sizeof d, "%.3f, then %.3f", (double)loud, (double)quiet);
        ok("LEVEL is its level", quiet > 0.01f && quiet < loud * 0.4f, d);
        w_set(1, DV_SOUND, MU_CUT, 0.1f);
        note(81, 100), rec(0.2, 1), note(81, 0), quiet = peak(0.05, 0.2), fresh();
        w_set(1, DV_SOUND, MU_CUT, 1.0f);
        snprintf(d, sizeof d, "880 Hz at %.3f through a filter at about 107 Hz", (double)quiet);
        ok("CUTOFF closes a low-pass over it", quiet < loud * 0.1f, d);
    }

    /* ---- a DecentSampler preset */
    snprintf(path, sizeof path, "%s/test.dspreset", dir);
    {
        const int got = mu_load(1, path);
        double a, b;
        in = mu_about(1);
        note(69, 100), rec(0.2, 1), note(69, 0), a = hz(0.05, 0.2), fresh();
        note(40, 100), rec(0.15, 1), note(40, 0), fresh();
        note(40, 100), rec(0.15, 1), note(40, 0), b = hz(0.03, 0.13), fresh();
        snprintf(d, sizeof d, "%d regions; key 69 at %.0f Hz; the second strike of key 40 at %.0f Hz", in->nreg, a, b);
        ok("a DecentSampler preset is read: its groups, what they hand down, tuning in semitones, round robin", got && in->nreg == 3 && fabs(a - 880) < 10 && fabs(b - 700) < 8, d);
    }
    {
        int i, live;
        uint8_t keys[16];
        note(60, 100), note(64, 100), note(67, 100), rec(0.05, 1);
        live = mu_sounding(1, keys);
        snprintf(path, sizeof path, "%s/test.sfz", dir);
        mu_load(1, path);                               /* another instrument while three notes sound */
        rec(0.3, 1);
        for (i = 0; i < 400; i++)
            mu_service();
        snprintf(d, sizeof d, "%d voices and key 64 %s before; %d after", live, keys[8] & 1 ? "shown" : "not shown", mu_sounding(1, 0));
        ok("the keys that sound can be asked for, and another instrument read while notes sound ends them cleanly", live == 3 && (keys[8] & 1) && mu_sounding(1, 0) == 0, d);
        note(60, 0), note(64, 0), note(67, 0);
    }

    /* ---- handed over whole, as the page does */
    {
        static float tone[22050];
        char why[96] = "";
        int i, n;
        for (i = 0; i < 22050; i++)
            tone[i] = 0.4f * (float)sin(2 * PI * 550 * i / 44100.0);
        n = mu_begin(1, "PAGE", "<region> sample=x/one.wav key=69 <region> sample=two.wav key=70", 0, why, sizeof why);
        snprintf(d, sizeof d, "%d recordings wanted, the first \"%s\"; %s", n, n > 0 ? mu_want(1, 0) : "", why);
        ok("a host without files is told which recordings the text names", n == 2 && !strcmp(mu_want(1, 0), "x/one.wav"), d);
        mu_put(1, 0, tone, 0, 22050, 44100);
        mu_commit(1);
        in = mu_about(1);
        fresh();
        note(69, 100), rec(0.2, 1), note(69, 0);
        snprintf(d, sizeof d, "%.0f Hz, %d missing, key 70 %s", hz(0.05, 0.2), in->missing, mu_key_plays(1, 70) ? "plays" : "plays nothing");
        ok("and plays what it was handed; a recording never handed over is counted missing and its key plays nothing", fabs(hz(0.05, 0.2) - 550) < 6 && in->missing == 1 && !mu_key_plays(1, 70), d);
        n = mu_begin(1, "BAD", "this is not an instrument", 0, why, sizeof why);
        ok("text with no regions is refused, with the reason", n == -1 && why[0], why);
    }
    hush();

    /* ---- ZONES, the multisampler built by hand (docs/DEVICES-PLAN.md 4): the same voices, its zones in the track */
    {
        char a440[700], s300[700], r500[700], r700[700], r900[700];
        const mu_info *zi;
        unsigned serial;
        float loud, quiet;
        double hs2;
        int z0, a, b, c2, same, n2;
        snprintf(a440, sizeof a440, "%s/a440.wav", sub), snprintf(s300, sizeof s300, "%s/soft300.wav", sub);
        snprintf(r500, sizeof r500, "%s/rr500.wav", sub), snprintf(r700, sizeof r700, "%s/rr700.wav", sub), snprintf(r900, sizeof r900, "%s/rel900.wav", sub);
        K(FC_ENGINE, 1, -1, -1, EN_ZONES, 0, 0, 0);
        mu_follow(), rec(0.1, 1);
        {
            fd_inst q;
            const int found = r_find(&P, 1, P.t[1].id_src, &q);
            note(69, 100), rec(0.2, 1), note(69, 0);
            snprintf(d, sizeof d, "engine %d, device %s with %d values; %d zones; peak %.4f", P.t[1].engine, found ? q.ty->dev->name : "none", found ? q.ty->dev->npar : 0, P.t[1].nzone, (double)peak(FD_OUT_LATE / (double)FD_SR, 0.2));
            ok("ZONES is an instrument of its own, with its fifteen values; with no zones it is silent", P.t[1].engine == EN_ZONES && found && q.ty->type == DT_ZONES && q.ty->dev->npar == ZN_NP && !P.t[1].nzone && peak(FD_OUT_LATE / (double)FD_SR, 0.2) == 0, d);     /* (from FD_OUT_LATE on: the instrument before, cut by the change, still has its last frames in the master's look-ahead) */
        }
        z0 = zc(1, 60, 71, 0, a440);
        zc(0, z0, ZF_ROOT, 69, 0);
        mu_follow(), rec(0.1, 1), fresh();
        zi = mu_about(1);
        note(69, 100), rec(0.3, 1), note(69, 0), rec(0.3, 1);
        snprintf(d, sizeof d, "zone %d over keys %d to %d, the track names %.30s..; %d region; %.0f Hz, then %.4f", z0, (int)P.t[1].zone[0][ZF_LO], (int)P.t[1].zone[0][ZF_HI], P.t[1].slot[0].path, zi->nreg, hz(0.05, 0.25), (double)peak(0.5, 0.6));
        ok("a zone is a sound on keys: added by a command, named in the track's place, read, and played at its root", z0 == 0 && zi->state == MU_READY && zi->nreg == 1 && !strcmp(P.t[1].slot[0].path, a440) && fabs(hz(0.05, 0.25) - 440) < 6 && peak(0.5, 0.6) < 0.002f, d);
        fresh();
        note(72, 100), rec(0.2, 1), note(72, 0);
        ok("a key outside every zone plays nothing", peak(0, 0.2) == 0, "");
        serial = mu_about(1)->serial;
        zc(0, 0, ZF_ROOT, 57, 0);
        mu_follow(), rec(0.05, 1), fresh();
        note(69, 100), rec(0.2, 1), note(69, 0);
        snprintf(d, sizeof d, "ROOT A3: %.0f Hz; read again: %s", hz(0.05, 0.2), mu_about(1)->serial != serial ? "yes" : "no");
        ok("a zone's numbers are read at each note: its ROOT changed is heard at the next one, with nothing read again", fabs(hz(0.05, 0.2) - 880) < 10 && mu_about(1)->serial == serial, d);
        zc(0, 0, ZF_ROOT, 69, 0), fresh();
        note(69, 100), rec(0.2, 1), note(69, 0), loud = peak(0.05, 0.2), fresh();
        zc(0, 0, ZF_LEVEL, -20, 0);
        note(69, 100), rec(0.2, 1), note(69, 0), quiet = peak(0.05, 0.2), fresh();
        zc(0, 0, ZF_LEVEL, 0, 0);
        snprintf(d, sizeof d, "%.3f, then at -20 dB %.3f", (double)loud, (double)quiet);
        ok("a zone's LEVEL is in decibels", quiet > loud * 0.08f && quiet < loud * 0.12f, d);
        /* round robin, in a group of its own */
        a = zc(1, 40, 40, 0, r500), b = zc(1, 40, 40, 0, r700);
        zc(0, a, ZF_GRP, 1, 0), zc(0, b, ZF_GRP, 1, 0), zc(0, a, ZF_ROOT, 40, 0), zc(0, b, ZF_ROOT, 40, 0);
        zc(3, 1, ZG_TRIG, ZT_RR, 0);
        mu_follow(), rec(0.1, 1), fresh();
        {
            double h[3];
            int i;
            for (i = 0; i < 3; i++) { note(40, 100), rec(0.15, 1), note(40, 0), h[i] = hz(0.03, 0.12), fresh(); }
            snprintf(d, sizeof d, "%.0f, %.0f, %.0f Hz", h[0], h[1], h[2]);
            ok("a group whose TRIGGER is ROUND ROBIN plays its zones in turn", fabs(h[0] - 500) < 8 && fabs(h[1] - 700) < 8 && fabs(h[2] - 500) < 8, d);
            zc(3, 1, ZG_TRIG, ZT_STACK, 0);
            note(40, 100), rec(0.1, 1);
            n2 = mu_sounding(1, 0);
            note(40, 0), fresh();
            snprintf(d, sizeof d, "%d voices", n2);
            ok("STACK plays them together", n2 == 2, d);
            zc(3, 1, ZG_TRIG, ZT_RAND, 0);
            for (i = same = 0, c2 = -1; i < 8; i++) {
                int now2;
                note(40, 100), rec(0.1, 1), note(40, 0), now2 = mu_zone_last(1), fresh();
                same += now2 == c2, c2 = now2;
            }
            snprintf(d, sizeof d, "the same twice running %d times in 8", same);
            ok("RANDOM never plays the same zone twice running", !same, d);
        }
        /* velocity layers, blended */
        a = zc(1, 50, 50, 0, a440), b = zc(1, 50, 50, 0, s300);
        zc(0, a, ZF_GRP, 2, 0), zc(0, b, ZF_GRP, 2, 0), zc(0, a, ZF_ROOT, 50, 0), zc(0, b, ZF_ROOT, 50, 0);
        zc(0, a, ZF_VLO, 64, 0), zc(0, b, ZF_VHI, 63, 0);
        zc(3, 2, ZG_TRIG, ZT_VEL, 0);
        mu_follow(), rec(0.1, 1), fresh();
        {
            double hs, hl;
            int nmid;
            note(50, 30), rec(0.15, 1), note(50, 0), hs = hz(0.03, 0.12), fresh();
            note(50, 110), rec(0.15, 1), note(50, 0), hl = hz(0.03, 0.12), fresh();
            zc(3, 2, ZG_XFADE, 0.5f, 0);
            note(50, 64), rec(0.05, 1), nmid = mu_sounding(1, 0), note(50, 0), fresh();
            snprintf(d, sizeof d, "soft %.0f Hz, hard %.0f Hz; at 64 with XFADE 50 %%: %d voices", hs, hl, nmid);
            ok("VELOCITY plays the zone whose range holds the note, and XFADE blends neighbours", fabs(hs - 300) < 6 && fabs(hl - 440) < 6 && nmid == 2, d);
        }
        /* a release zone, softer the longer the key was held */
        c2 = zc(1, 30, 30, 0, r900);
        zc(0, c2, ZF_ROOT, 30, 0), zc(0, c2, ZF_WHEN, 1, 0), zc(0, c2, ZF_GRP, 3, 0), zc(3, 3, ZG_RFADE, 1.0f, 0);
        mu_follow(), rec(0.1, 1), fresh();
        note(30, 100), rec(0.1, 1), note(30, 0), rec(0.2, 1), loud = peak(0.12, 0.25), hs2 = hz(0.11, 0.28), fresh();
        note(30, 100), rec(1.2, 1), note(30, 0), rec(0.2, 1), quiet = peak(1.22, 1.35);
        snprintf(d, sizeof d, "%.0f Hz at %.3f after a short press; held past its fade: %.4f", hs2, (double)loud, (double)quiet);
        fresh();
        ok("a zone ON RELEASE plays when the key comes up, and not at all once held past its group's RELEASE FADE", loud > 0.05f && quiet < 0.001f && fabs(hs2 - 900) < 40, d);
        {   /* LOOP: with its points as a new zone has them (the whole sound) a held press loops; a zone ON RELEASE plays once through (second reader 147) */
            float held, after, rel;
            zc(0, c2, ZF_LOOP, 1, 0), zc(0, c2, ZF_WHEN, 0, 0), zc(3, 3, ZG_RFADE, 0, 0), fresh();
            note(30, 100), rec(1.0, 1), note(30, 0), rec(0.5, 1), held = peak(0.5, 0.9), after = peak(1.3, 1.5);
            zc(0, c2, ZF_WHEN, 1, 0), zc(0, c2, ZF_LE, 0.9f, 0), fresh();
            note(30, 100), rec(0.1, 1), note(30, 0), rec(3.0, 1), rel = peak(2.6, 3.1);
            snprintf(d, sizeof d, "a held press with LOOP on: %.4f while held, %.4f after; ON RELEASE with LOOP on, 2.5 s later: %.4f", (double)held, (double)after, (double)rel);
            ok("LOOP loops a held zone with its points as they come, stops when it is let go, and a release zone with LOOP plays once through", held > 0.05f && after < 0.001f && rel < 0.001f, d);
            zc(0, c2, ZF_LE, 1.0f, 0), zc(0, c2, ZF_LOOP, 0, 0), zc(3, 3, ZG_RFADE, 1.0f, 0), fresh();
        }
        /* glide */
        w_set(1, DV_SOUND, ZN_GLIDE, 0.7f);
        note(60, 100), rec(0.1, 1), note(60, 0), nout = 0;
        note(69, 100), rec(0.5, 1), note(69, 0);
        snprintf(d, sizeof d, "%.0f Hz at first, %.0f Hz later", hz(0.0, 0.03), hz(0.35, 0.5));
        ok("GLIDE slides from the note before", hz(0.0, 0.03) < 400 && fabs(hz(0.35, 0.5) - 440) < 6, d);
        w_set(1, DV_SOUND, ZN_GLIDE, 0), fresh();
        /* the project keeps them; undo */
        {
            size_t n3;
            char *t2 = st_to_text(&P, &n3);
            const int had = P.t[1].nzone;
            st_from_text(&g_back, t2, n3);
            snprintf(d, sizeof d, "%d zones; read back %d, zone 6 WHEN %d GROUP %d, its sound %.20s.., group 4's RELEASE FADE %.1f, group 2's TRIGGER %d", had, g_back.t[1].nzone, (int)g_back.t[1].zone[c2][ZF_WHEN], (int)g_back.t[1].zone[c2][ZF_GRP],
                     g_back.t[1].slot[c2].path, (double)g_back.t[1].zgrp[3][ZG_RFADE], (int)g_back.t[1].zgrp[2][ZG_TRIG]);
            ok("the project file keeps the zones, their sounds and their groups", g_back.t[1].engine == EN_ZONES && g_back.t[1].nzone == had && g_back.t[1].zone[c2][ZF_WHEN] == 1 && g_back.t[1].zone[c2][ZF_GRP] == 3
               && !strcmp(g_back.t[1].slot[c2].path, r900) && g_back.t[1].zgrp[3][ZG_RFADE] == 1.0f && g_back.t[1].zgrp[2][ZG_TRIG] == ZT_VEL && !memcmp(g_back.t[1].zone, P.t[1].zone, sizeof P.t[1].zone), d);
            free(t2);
            {   /* a preset (and so a rack, and a copy pasted) carries the zones: onto another synth track (second reader 147) */
                size_t n4;
                char nm4[16] = "Z", *t4;
                fd_reply r4;
                int ts = 0;
                while (ts < FD_NT && (ts == 1 || P.t[ts].type != TY_SYNTH))   /* another synth track */
                    ts++;
                zc(0, 1, ZF_START, 0.1234567f, 0);
                t4 = st_preset_text(&P, 1, -1, 0, nm4, &n4);
                {
                    const fd_cmd k4 = { FC_PRESET_LOAD, 0, 0, (int16_t)ts, -1, -1, -1, -1, 0, 0, 0 };
                    char *t5;
                    fd_cmd_apply(&k4, t4, t4 ? (int)n4 : 0, &r4);
                    t5 = st_to_text(&P, &n3);
                    st_from_text(&g_back, t5, n3);
                    free(t5);
                }
                snprintf(d, sizeof d, "track %d (type %d, %s): engine %d, %d zones of %d, zone 2's sound %.20s..; START read back %.7f", ts + 1, P.t[ts].type, r4.err, P.t[ts].engine, P.t[ts].nzone, had, P.t[ts].slot[1].path, (double)g_back.t[1].zone[1][ZF_START]);
                ok("a ZONES preset carries its zones, their sounds and groups, and the project keeps a sound's points to the frame", t4 && P.t[ts].engine == EN_ZONES && P.t[ts].nzone == had && !strcmp(P.t[ts].slot[1].path, P.t[1].slot[1].path)
                   && !memcmp(P.t[ts].zone, P.t[1].zone, sizeof P.t[1].zone) && !memcmp(P.t[ts].zgrp, P.t[1].zgrp, sizeof P.t[1].zgrp) && fabsf(g_back.t[1].zone[1][ZF_START] - 0.1234567f) < 1e-6f, d);
                free(t4);
                K(FC_ENGINE, ts, -1, -1, EN_SUB, 0, 0, 0);
            }
            zc(5, 2, 0, 0, 0);                          /* the third chosen, then the first taken out: the same one stays chosen */
            zc(2, 0, 0, 0, 0);
            n2 = P.t[1].nzone;
            snprintf(d, sizeof d, "chosen %d after the first went (it was the third)", P.t[1].zsel);
            ok("taking out a zone below the chosen one keeps the same zone chosen", P.t[1].zsel == 1, d);
            K(FC_UNDO, -1, -1, -1, 0, 0, 0, 0);
            snprintf(d, sizeof d, "%d zones, %d after the first was taken out, %d after undo; zone 1's sound %.20s..", had, n2, P.t[1].nzone, P.t[1].slot[0].path);
            ok("a zone taken out moves the later ones down, and undo brings it back", n2 == had - 1 && P.t[1].nzone == had && !strcmp(P.t[1].slot[0].path, a440), d);
        }
        {   /* CLEAN UNUSED SOUNDS keeps every zone's sound, past the sixteenth too (review: it reset the first sixteen) */
            int i2, kept = 0, have;
            while (P.t[1].nzone < 18)
                zc(1, 40 + P.t[1].nzone % 20, 40 + P.t[1].nzone % 20, 0, a440);
            have = P.t[1].nzone;
            K(FC_SOUNDS_CLEAN, -1, -1, -1, 0, 0, 0, 0);
            for (i2 = 0; i2 < have; i2++)
                kept += strncmp(P.t[1].slot[i2].path, "builtin:", 8) != 0;
            snprintf(d, sizeof d, "%d zones, %d kept their sounds; zone 1 %.30s, zone 18 %.30s", have, kept, P.t[1].slot[0].path, P.t[1].slot[have - 1].path);
            ok("CLEAN UNUSED SOUNDS keeps a ZONES track's sounds, all of them", have >= 18 && kept == have, d);
        }
        /* a MULTI opened as ZONES */
        K(FC_ENGINE, 1, -1, -1, EN_MULTI, 0, 0, 0);
        snprintf(path, sizeof path, "%s/test.sfz", dir);
        cmdb(FC_PAD_FILE, 1, 0, 0, path, &r);
        mu_load(1, path);
        a = zc(6, 0, 0, 0, 0);
        snprintf(d, sizeof d, "%d zones, engine %d; zone 1 keys %d to %d root %d vel %d to %d, its sound %.60s", a, P.t[1].engine, (int)P.t[1].zone[0][ZF_LO], (int)P.t[1].zone[0][ZF_HI], (int)P.t[1].zone[0][ZF_ROOT], (int)P.t[1].zone[0][ZF_VLO], (int)P.t[1].zone[0][ZF_VHI], P.t[1].slot[0].path);
        ok("a MULTI is opened as ZONES: each region a zone, its sound beside the instrument's file", a == 13 && P.t[1].engine == EN_ZONES && P.t[1].zone[0][ZF_LO] == 60 && P.t[1].zone[0][ZF_HI] == 84 && P.t[1].zone[0][ZF_ROOT] == 69 && P.t[1].zone[0][ZF_VLO] == 64 && strcasestr(P.t[1].slot[0].path, "Samples/A440.WAV"), d);     /* (the file found, in whatever capitals the disk has it: 485) */
        mu_follow(), rec(0.1, 1), fresh();
        note(69, 100), rec(0.2, 1), note(69, 0);
        snprintf(d, sizeof d, "%.0f Hz", hz(0.05, 0.2));
        ok("and plays as it did", fabs(hz(0.05, 0.2) - 440) < 6, d);
        hush();
    }
    {   /* the Move holds a zone's sound whole as the page does, so a loop that ends past six seconds loops here too
         * (review C4: it played once through) */
        char p1[600];
        int zz;
        wav(sub, "long7.wav", 440, 7.0, 44100, 1, 0, 0);
        snprintf(p1, sizeof p1, "%s/long7.wav", sub);
        K(FC_ENGINE, 1, -1, -1, EN_SUB, 0, 0, 0), K(FC_ENGINE, 1, -1, -1, EN_ZONES, 0, 0, 0);
        zz = zc(1, 60, 60, 0, p1);
        zc(0, zz, ZF_LOOP, 1, 0), zc(0, zz, ZF_LS, 0.5f, 0), zc(0, zz, ZF_LE, 6.5f / 7.0f, 0);
        mu_follow(), rec(0.15, 1), fresh();
        note(60, 100), rec(7.6, 1);
        snprintf(d, sizeof d, "held 7.6 s: peak 7.2-7.6 s %.3f; %d of its sounds read from the disk as it plays", (double)peak(7.2, 7.6), mu_about(1)->streamed);
        ok("a zone's loop that ends past six seconds loops on the Move, as in the page", peak(7.2, 7.6) > 0.1f, d);
        note(60, 0), hush(), fresh();
    }
    {   /* a zone's loop to its sound's very end takes in the last frame; a loop shorter than a step of a note played high
         * keeps sounding; an END close behind START plays 64 frames, not the whole sound (review C3, C7) */
        char p1[600];
        float step = 0, own = 0, tiny, full;
        long i2, last = 0;
        int zz;
        snprintf(p1, sizeof p1, "%s/a440.wav", sub);
        K(FC_ENGINE, 1, -1, -1, EN_SUB, 0, 0, 0), K(FC_ENGINE, 1, -1, -1, EN_ZONES, 0, 0, 0);
        zz = zc(1, 60, 72, 0, p1);
        zc(0, zz, ZF_LOOP, 1, 0);
        mu_follow(), rec(0.15, 1), fresh();
        note(60, 100), rec(2.0, 1), note(60, 0);
        for (i2 = (long)(0.05 * FD_SR); i2 < (long)(0.4 * FD_SR); i2++)
            own = fmaxf(own, fabsf(OUT[i2] - OUT[i2 - 1]));
        for (i2 = (long)(0.4 * FD_SR); i2 < (long)(1.9 * FD_SR) && i2 < nout; i2++)
            step = fmaxf(step, fabsf(OUT[i2] - OUT[i2 - 1]));
        full = peak(0.05, 0.4);                         /* (the sound's own level: the master puts out what it is given, docs/DEVICES-PLAN.md 7.5) */
        fresh();
        zc(0, zz, ZF_LS, 0.5f, 0), zc(0, zz, ZF_LE, 0.5f + 12.0f / 22050.0f, 0), zc(0, zz, ZF_ROOT, 24, 0);
        note(72, 100), rec(1.0, 1), tiny = peak(0.6, 1.0), note(72, 0), fresh();
        zc(0, zz, ZF_ROOT, 60, 0), zc(0, zz, ZF_LOOP, 0, 0), zc(0, zz, ZF_START, 0, 0), zc(0, zz, ZF_END, 0.001f, 0);
        note(60, 100), rec(1.0, 1), note(60, 0);
        for (i2 = 0; i2 < nout; i2++)
            if (fabsf(OUT[i2]) > 0.001f) last = i2;
        snprintf(d, sizeof d, "the biggest step where it loops %.4f (the tone's own %.4f); a 12-frame loop 4 octaves up, late peak %.3f (the sound's own %.3f); END 22 frames past START sounds %.4f s",
                 (double)step, (double)own, (double)tiny, (double)full, (double)last / FD_SR);
        ok("a loop to the sound's end takes in its last frame, a tiny loop played high goes on, and END close behind START is short", step < own * 1.3f && tiny > full * 0.25f && last < (long)(0.01 * FD_SR), d);
        hush(), fresh();
    }
    {   /* a release zone in a group keeps its own turn: the presses' ROUND ROBIN, RANDOM and CYCLE go on as if it were not
         * there, and a round robin never repeats when its count would pass 255 (review C2) */
        char p1[600], p2[600];
        int i2, z, last = -1, rr = 0, rnd = 0, cy = 0, c3;
        snprintf(p1, sizeof p1, "%s/a440.wav", sub), snprintf(p2, sizeof p2, "%s/soft300.wav", sub);
        K(FC_ENGINE, 1, -1, -1, EN_SUB, 0, 0, 0), K(FC_ENGINE, 1, -1, -1, EN_ZONES, 0, 0, 0);
        zc(1, 40, 40, 0, p1), zc(1, 40, 40, 0, p2), c3 = zc(1, 40, 40, 0, p1);
        zc(0, c3, ZF_WHEN, 1, 0), zc(3, 0, ZG_TRIG, ZT_RR, 0);
        mu_follow(), rec(0.15, 1), nout = 0;
        for (i2 = 0; i2 < 300; i2++, nout = 0) {
            note(40, 100), rec(0.006, 1), z = mu_zone_last(1), note(40, 0), rec(0.006, 1);
            rr += z == last || z == c3, last = z;
        }
        zc(3, 0, ZG_TRIG, ZT_RAND, 0), last = -1;
        for (i2 = 0; i2 < 40; i2++, nout = 0) {
            note(40, 100), rec(0.006, 1), z = mu_zone_last(1), note(40, 0), rec(0.006, 1);
            rnd += z == last, last = z;
        }
        zc(3, 0, ZG_TRIG, ZT_CYCLE, 0), last = -1;
        for (i2 = 0; i2 < 20; i2++, nout = 0) {          /* (well inside a bar: no new start) */
            note(40, 100), rec(0.006, 1), z = mu_zone_last(1), note(40, 0), rec(0.006, 1);
            cy += z == last, last = z;
        }
        snprintf(d, sizeof d, "ROUND ROBIN: %d of 300 presses repeated or took the release zone; RANDOM: %d of 40 the same twice; CYCLE: %d of 20", rr, rnd, cy);
        ok("a release zone keeps its own turn: a group's ROUND ROBIN, RANDOM and CYCLE take turns over the presses' zones only", rr == 0 && rnd == 0 && cy == 0, d);
        hush(), fresh();
    }
    {   /* the smaller ZONES faults (review C7): a sound whose name holds " vel=" plays; a zone taken out leaves no sound
         * behind on the key the next one now has; a range read from a file the wrong way round is put in order; a
         * name too long to keep is refused, not cut */
        char p1[600], p2[600], longp[200], *txt, *at;
        const fd_cmd kl = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        float pk1, pk2;
        int i2, refused, lo, hi;
        wav(sub, "odd name vel=3.wav", 440, 0.5, 44100, 1, 0, 0);
        snprintf(p1, sizeof p1, "%s/odd name vel=3.wav", sub), snprintf(p2, sizeof p2, "%s/soft300.wav", sub);
        K(FC_ENGINE, 1, -1, -1, EN_SUB, 0, 0, 0), K(FC_ENGINE, 1, -1, -1, EN_ZONES, 0, 0, 0);
        snprintf(longp, sizeof longp, "%s/a440.wav", sub);
        zc(1, 40, 40, 0, longp), zc(1, 41, 41, 0, p2), zc(1, 42, 42, 0, p1);
        mu_follow(), rec(0.15, 1), fresh();
        note(42, 100), rec(0.1, 1), pk1 = peak(0, 0.1), note(42, 0), fresh();
        zc(2, 0, 0, 0, 0);                              /* zone 1 out: zone 2 (key 41) is the first now; before the sounds are read again */
        note(41, 100), rec(0.1, 0), pk2 = hz(0.01, 0.1), note(41, 0), fresh();
        for (i2 = 0; i2 < 170; i2++)
            longp[i2] = i2 == 0 ? '/' : (char)('a' + i2 % 26);
        longp[170] = 0;
        refused = zc(1, 61, 61, 0, longp) < 0;
        zc(0, 0, ZF_LO, 50, 0), zc(0, 0, ZF_HI, 52, 0);
        txt = w_save(), lo = hi = -1;
        if (txt && (at = strstr(txt, "\"z\":[50,52"))) {
            memcpy(at, "\"z\":[52,50", 10);
            fd_reply r2;
            fd_cmd_apply(&kl, (const uint8_t *)txt, (int)strlen(txt), &r2);
            lo = (int)P.t[1].zone[0][ZF_LO], hi = (int)P.t[1].zone[0][ZF_HI];
        }
        snprintf(d, sizeof d, "\" vel=\" sound's peak %.3f; key 41 before the sounds were read again: %.0f Hz (its own is 300 Hz, 0 is silent); 170 letters: %s; LOW 52 HIGH 50 read as %d to %d",
                 (double)pk1, pk2, refused ? "refused" : "taken", lo, hi);
        ok("ZONES: a name with \" vel=\" plays, a zone taken out leaves no sound behind, a range is read in order, a name too long is refused",
           pk1 > 0.1f && (pk2 == 0 || fabs(pk2 - 300) < 10) && refused && lo == 50 && hi == 52, d);
        hush(), fresh();
    }
    {   /* VOICES 1 with GLIDE: the second key takes the voice without a click, the first fading out beside it (review C6) */
        char p1[600];
        float own = 0, at = 0;
        long i2;
        int zz;
        snprintf(p1, sizeof p1, "%s/a440.wav", sub);
        K(FC_ENGINE, 1, -1, -1, EN_SUB, 0, 0, 0), K(FC_ENGINE, 1, -1, -1, EN_ZONES, 0, 0, 0);
        zz = zc(1, 36, 96, 0, p1);
        zc(0, zz, ZF_ROOT, 60, 0), zc(0, zz, ZF_LOOP, 1, 0);
        w_set(1, DV_SOUND, MU_VOICES, 1), w_set(1, DV_SOUND, ZN_GLIDE, 0.6f);
        mu_follow(), rec(0.15, 1), fresh();
        note(60, 100), rec(0.3, 1), note(64, 100), rec(0.2, 1);
        for (i2 = (long)(0.1 * FD_SR); i2 < (long)(0.29 * FD_SR); i2++)
            own = fmaxf(own, fabsf(OUT[i2] - OUT[i2 - 1]));
        for (i2 = (long)(0.29 * FD_SR); i2 < (long)(0.33 * FD_SR) && i2 < nout; i2++)
            at = fmaxf(at, fabsf(OUT[i2] - OUT[i2 - 1]));
        snprintf(d, sizeof d, "the biggest step as the second key takes the voice %.4f (the tone's own %.4f); %d voice(s) sounding", (double)at, (double)own, mu_sounding(1, 0));
        ok("VOICES 1 with GLIDE: a second key takes the voice without a click", at < own * 2.5f && mu_sounding(1, 0) == 1, d);
        note(60, 0), note(64, 0), hush(), fresh();
        w_set(1, DV_SOUND, MU_VOICES, 8), w_set(1, DV_SOUND, ZN_GLIDE, 0);
    }
    {   /* OPEN AS ZONES sounds as the MULTI did: its LEVEL and the values ZONES shares are kept, and a round robin's
         * regions take their turns (review C5: LEVEL went back to 80 %, and both regions sounded at once) */
        char p1[600];
        float lv;
        int got, n1, n2, z1, z2;
        text(sub, "rr.sfz", "<group> key=40 seq_length=2\n<region> sample=a440.wav seq_position=1\n<region> sample=soft300.wav seq_position=2\n");
        snprintf(p1, sizeof p1, "%s/rr.sfz", sub);
        K(FC_ENGINE, 1, -1, -1, EN_SUB, 0, 0, 0), K(FC_ENGINE, 1, -1, -1, EN_MULTI, 0, 0, 0);
        cmdb(FC_PAD_FILE, 1, 0, 0, p1, &r);
        mu_load(1, p1);
        mu_follow(), rec(0.1, 1);
        w_set(1, DV_SOUND, MU_LEVEL, 0.4f);
        got = zc(6, 0, 0, 0, 0), lv = P.t[1].synth[MU_LEVEL];
        mu_follow(), rec(0.15, 1), fresh();
        note(40, 100), rec(0.05, 1), n1 = mu_sounding(1, 0), z1 = mu_zone_last(1), note(40, 0), fresh();
        note(40, 100), rec(0.05, 1), n2 = mu_sounding(1, 0), z2 = mu_zone_last(1), note(40, 0), fresh();
        snprintf(d, sizeof d, "%d zones; LEVEL %.2f (was 0.40); a press sounds %d then %d voice(s), zones %d then %d", got, (double)lv, n1, n2, z1 + 1, z2 + 1);
        ok("OPEN AS ZONES keeps the MULTI's LEVEL, and its round robin takes turns", got == 2 && fabsf(lv - 0.4f) < 1e-4f && n1 == 1 && n2 == 1 && z1 != z2, d);
        hush();
    }
    {   /* an ELASTICAT made ZONES, and that undone: its sounds come back, every place's (review C1: only the first did) */
        int i2, back = 0;
        snprintf(path, sizeof path, "%s/a440.wav", sub);
        K(FC_ENGINE, 1, -1, -1, EN_ELASTI, 0, 0, 0);
        for (i2 = 0; i2 < 4; i2++)
            cmdb(FC_PAD_FILE, 1, i2, 0, path, &r);
        K(FC_ENGINE, 1, -1, -1, EN_ZONES, 0, 0, 0);
        K(FC_UNDO, -1, -1, -1, 0, 0, 0, 0);
        for (i2 = 0; i2 < 4; i2++)
            back += !strcmp(P.t[1].slot[i2].path, path);
        snprintf(d, sizeof d, "engine %d after undo, %d of 4 places have their sound; place 2 \"%.30s\"", P.t[1].engine, back, P.t[1].slot[1].path);
        ok("an ELASTICAT made ZONES and undone has every place's sound back", P.t[1].engine == EN_ELASTI && back == 4, d);
    }
    K(FC_ENGINE, 1, -1, -1, EN_SUB, 0, 0, 0);
    mu_follow();
    rec(0.1, 1);
    note(69, 100), rec(0.1, 1), note(69, 0);
    ok("another instrument put on the track plays in its place", peak(0.0, 0.2) > 0.01f, "");
    printf(failed ? "\n%d FAILED\n" : "\nall passed\n", failed);
    return failed != 0;
}
