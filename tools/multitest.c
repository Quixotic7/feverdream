/* SPDX-License-Identifier: MPL-2.0 */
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
    K(FC_ENGINE, 1, -1, -1, EN_SUB, 0, 0, 0);
    rec(0.1, 1);
    note(69, 100), rec(0.1, 1), note(69, 0);
    ok("another instrument put on the track plays in its place", peak(0.0, 0.2) > 0.01f, "");
    printf(failed ? "\n%d FAILED\n" : "\nall passed\n", failed);
    return failed != 0;
}
