/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* How long the sound is kept waiting (docs/M0-AUDIT.md 159). The app as the Move runs it, with its two threads: one
 * makes a block of sound every 2.9 ms and times each, the other is the Move's controls. Two things are asked of it
 * that are heavy, and neither may hold a block up:
 *
 *   - the Move's own controls make a long sound anew (Shift + Step 13, NORMALIZE): the copy, the loudest point, the
 *     file written. This was done under the lock the sound is made under;
 *   - a page beside the Move asks for a device's picture (SPECTRUM, at its largest block): the transform was worked
 *     out by the sound's thread, between two blocks. It is the asker's work now, and no command is applied while it
 *     is done; then the two together, with the Move's own side changing the very device the picture is of.
 *
 *     fd-locktest DATA_DIR        (a folder named lockdata...: all in it is deleted, before and after)
 *
 * The times are this machine's: the Move's are several times longer. A block held up for more than 20 ms here fails. */
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "cmd.h"
#include "core.h"
#include "cross.h"
#include "fd.h"
#include "view.h"
#include "ctl.h"

static volatile int g_stop;
static volatile unsigned g_worst;                       /* the longest one block took, in microseconds, since last set to 0 */
static int g_fail;
static char g_said[16384];

static unsigned us_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (unsigned)(t.tv_sec * 1000000u + t.tv_nsec / 1000u);
}
static void *audio(void *arg)
{
    int16_t blk[256];
    (void)arg;
    while (!g_stop) {
        const unsigned a = us_now();
        unsigned d;
        fd_audio(blk, 128);
        d = us_now() - a;
        if (d > g_worst)
            g_worst = d;
        if (d < 2900)
            usleep(2900 - d);
    }
    return 0;
}
static uint8_t g_screen[1024];
static unsigned g_screen_at;
static int g_screen_on;
static int lit(void)
{
    int i, n = 0;
    for (i = 0; i < 1024; i++)
        n += __builtin_popcount(g_screen[i]);
    return n;
}
static void ui(unsigned ms)                             /* the Move's control thread, for that long */
{
    const unsigned end = us_now() + ms * 1000u;
    char w[200];
    while ((int)(end - us_now()) > 0) {
        fd_ui_step(us_now() / 1000u);
        if (g_screen_on && us_now() - g_screen_at > 33000u)     /* the Move's screen, thirty times a second, by this thread as on the Move */
            g_screen_at = us_now(), fd_frame(g_screen, us_now() / 1000u);
        while (fd_say_take(w, sizeof w))
            if (strlen(g_said) + strlen(w) + 2 < sizeof g_said)
                strcat(g_said, w), strcat(g_said, "\n");
        usleep(1000);
    }
}
static void midi(int status, int d1, int d2)
{
    const uint8_t p[4] = { (uint8_t)(status >> 4), (uint8_t)status, (uint8_t)d1, (uint8_t)d2 };
    fd_midi_in(p);
}
/* A folder or a file read while the lock the sound is made under is held (docs/M0-AUDIT.md 483, 484). While g_dirwatch
 * is on, each opendir here, and each fopen of a project's project.json for reading, asks another thread to take that
 * lock (fd_describe takes it) and waits up to 300 ms for it: had this thread held it, the other could not. The folder
 * or the file is then opened as it would have been */
static volatile int g_dirwatch, g_dirheld, g_dirfree, g_files, g_takers;
static void *dir_taker(void *arg)
{
    char d[1100];
    volatile int *took = arg;
    fd_describe(d, sizeof d);
    *took = 1;
    __atomic_fetch_sub(&g_takers, 1, __ATOMIC_ACQ_REL);
    return 0;
}
static void lock_check(void)
{
    static volatile int took[64];
    static int nt;
    volatile int *t = &took[nt++ & 63];
    pthread_t th;
    unsigned waited = 0;
    *t = 0;
    __atomic_fetch_add(&g_takers, 1, __ATOMIC_ACQ_REL);
    pthread_create(&th, 0, dir_taker, (void *)t);
    pthread_detach(th);                                 /* (it ends once the lock is given back: the case waits for that, after) */
    while (!*t && waited < 300000u)
        usleep(1000), waited += 1000u;
    if (*t)
        g_dirfree++;
    else
        g_dirheld++;
}
static void takers_done(void)                           /* every taker done: the lock is free again */
{
    for (int w = 0; __atomic_load_n(&g_takers, __ATOMIC_ACQUIRE) && w < 5000; w++)
        usleep(1000);
}
DIR *opendir(const char *name)
{
    const int fd = open(name, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR *d;
    if (g_dirwatch)
        lock_check();
    if (fd < 0)
        return 0;
    if (!(d = fdopendir(fd)))
        close(fd);
    return d;
}
FILE *fopen(const char *path, const char *mode)
{
    static FILE *(*real)(const char *, const char *);
    const size_t n = strlen(path);
    if (!real)
        real = (FILE * (*)(const char *, const char *))dlsym(RTLD_NEXT, "fopen");
    if (g_dirwatch && mode[0] == 'r' && strstr(path, "/projects/") && n > 13 && !strcmp(path + n - 13, "/project.json"))
        g_files++, lock_check();
    return real(path, mode);
}
/* the host's log, as the lock meter writes to it (docs/M0-AUDIT.md 482): its lines kept here */
static char g_log[4096];
void fd_host_log(const char *line)
{
    if (strlen(g_log) + strlen(line) + 2 < sizeof g_log)
        strcat(g_log, line), strcat(g_log, "\n");
}
static unsigned field(const char *line, const char *name)       /* "draw=" in "lock step=.. draw=..": its number */
{
    const char *p = strstr(line, name);
    return p ? (unsigned)strtoul(p + strlen(name), 0, 10) : 0xFFFFFFFFu;
}
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s  %s\n", pass ? "ok  " : "FAIL", name, detail);
    if (!pass)
        g_fail++;
}
static void sweep(const char *dir, int depth)           /* what an earlier run left in this run's folder: taken away, so every run starts from nothing */
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char p[1024];
    if (!d)
        return;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (unlink(p) != 0 && depth < 6)
            sweep(p, depth + 1), rmdir(p);
    }
    closedir(d);
}
static int page_cmd(fd_job *j, int op, int t, int a, int b, int d, float v, const void *blob, int nblob)    /* as a page's command comes: prepared here, applied between two blocks */
{
    memset(j, 0, sizeof *j);
    j->kind = XJ_CMD;
    j->cmd.op = (uint16_t)op, j->cmd.t = (int16_t)t, j->cmd.c = -1, j->cmd.dv = -1, j->cmd.pad = -1, j->cmd.a = a, j->cmd.b = b, j->cmd.d = d, j->cmd.v = v;
    j->blob = blob, j->nblob = nblob;
    fd_cmd_prepare(&j->cmd, blob, nblob, &j->prep);
    if (!fd_post(j) || !fd_wait(j, 5000))
        return 0;
    fd_cmd_finish(&j->prep);
    return j->ok;
}

static int page_cmdc(fd_job *j, int op, int t, int c, int a, int b, int d, float v)       /* .. with a clip named */
{
    memset(j, 0, sizeof *j);
    j->kind = XJ_CMD;
    j->cmd.op = (uint16_t)op, j->cmd.t = (int16_t)t, j->cmd.c = (int16_t)c, j->cmd.dv = -1, j->cmd.pad = -1, j->cmd.a = a, j->cmd.b = b, j->cmd.d = d, j->cmd.v = v;
    fd_cmd_prepare(&j->cmd, 0, 0, &j->prep);
    if (!fd_post(j) || !fd_wait(j, 5000))
        return 0;
    fd_cmd_finish(&j->prep);
    return j->ok;
}
static int count_of(const char *hay, const char *needle)
{
    int n = 0;
    for (const char *p = strstr(hay, needle); p; p = strstr(p + 1, needle))
        n++;
    return n;
}
static void press_note(int n) { midi(0x90, n, 100), ui(40), midi(0x80, n, 0), ui(60); }

int d_trash_hold(void);
void d_trash_release(void);
static volatile int g_srv_stop;
static int g_slot, g_sv_pics, g_sv_sent, g_sv_ok, g_sv_lost;
static void *server(void *arg)                          /* as plat/net/serve.c's thread: the pictures asked for and worked out here, and a page's commands between */
{
    static fd_job j, c;
    static uint8_t out[70000];
    int i;
    (void)arg;
    x_view_asker(1);
    for (i = 0; !g_srv_stop; i++) {
        memset(&j, 0, sizeof j);
        j.kind = XJ_TELE, j.t = 0, j.c = 0, j.out = out, j.cap = (int)sizeof out, j.nfx = 1, j.fxs[0] = g_slot, j.fxn[0] = 160;
        if (!fd_post(&j) || !fd_wait(&j, 2000)) {
            g_sv_lost++;
            break;
        }
        if (j.held) {
            int32_t h[3] = { 0, 0, 0 };
            const int safe = d_trash_hold();
            if (w_tele_fx(j.t, safe ? j.nfx : 0, j.fxs, j.fxn, j.out + j.n, j.cap - j.n) >= 12)
                memcpy(h, j.out + j.n, 12);
            if (safe)
                d_trash_release();
            g_sv_pics += h[0] == 1 && h[2] > 0;
            fd_cross_pics_done(&j);
        }
        if (i % 3 == 0) {                               /* an effect put on the next track, then taken off, and so on */
            g_sv_sent++;
            g_sv_ok += page_cmd(&c, FC_INSERT_SET, 1, 0, (i / 3) & 1 ? 0 : IN_DRIVE, 0, 0, 0, 0);
        }
        usleep(2000);
    }
    return 0;
}

int main(int argc, char **argv)
{
    static fd_job j;
    static uint8_t out[70000];
    const int secs = 60, frames = FD_SR * secs, nblob = 24 + 8 * frames;
    pthread_t th;
    char d[300], *blob;
    float *f;
    unsigned seed = (unsigned)time(0), w0 = 0, w1, w2, w3;
    int i, got, slot = -1;
    if (argc < 2) {
        fprintf(stderr, "usage: fd-locktest DATA_DIR\n");
        return 2;
    }
    {                                                   /* (only a folder named for this check is emptied) */
        const char *base = strrchr(argv[1], '/');
        base = base ? base + 1 : argv[1];
        if (strncmp(base, "lockdata", 8)) {
            fprintf(stderr, "fd-locktest: the folder must be named lockdata..., and all in it is deleted\n");
            return 2;
        }
        sweep(argv[1], 0);
    }
    fd_init(argv[1]);
    fd_test_speech(1);
    pthread_create(&th, 0, audio, 0);
    ui(300);

    /* a minute of quiet noise, of two channels, onto the kit's first pad: as a page sends it */
    blob = calloc(1, (size_t)nblob);
    snprintf(blob, 24, "LONG");
    f = (float *)(void *)(blob + 24);
    for (i = 0; i < 2 * frames; i++)
        seed = seed * 1664525u + 1013904223u, f[i] = ((float)(seed >> 8) / 8388608.0f - 1.0f) * 0.4f;
    g_worst = 0;
    got = page_cmd(&j, FC_PAD_SAMPLE, 0, 0, 0, 2, 0, blob, nblob);
    ui(200);
    w1 = g_worst;
    snprintf(d, sizeof d, "taken: %s; the longest block meanwhile %.1f ms", got ? "yes" : "NO", w1 / 1000.0);
    ok("a minute of sound from a page is taken in while the blocks keep their time", got && w1 < 20000, d);

    /* the Move's own controls: Shift + Step 13 (Tools for the chosen pad), the wheel to NORMALIZE, a press */
    g_said[0] = 0, g_worst = 0;
    midi(0xB0, CC_SHIFT, 127), ui(20);
    midi(0x90, 15 + 13, 100), ui(40), midi(0x80, 15 + 13, 0), ui(40);
    midi(0xB0, CC_SHIFT, 0), ui(20);
    midi(0xB0, 14, 3), ui(20);
    midi(0xB0, 3, 127), ui(30), midi(0xB0, 3, 0);
    ui(1500);
    w2 = g_worst;
    if (getenv("FD_LOCKTEST_SAID"))
        printf("%s", g_said);
    snprintf(d, sizeof d, "said: %s; the longest block meanwhile %.1f ms (a block is 2.9 ms)", strstr(g_said, "made as loud as it can be") ? "made as loud as it can be" : "NOT DONE", w2 / 1000.0);
    ok("the Move makes a minute of sound as loud as it can be, and no block waits for it", strstr(g_said, "made as loud as it can be") && w2 < 20000, d);

    /* a page shows a SPECTRUM at its largest block: the picture is asked for, block after block. The sound's thread
     * hands the job back held; this thread, as the server does, works the picture out, and until it says it is done
     * no command is applied */
    got = page_cmd(&j, FC_INSERT_ADD, 0, -1, IN_SPECTRUM, 0, 0, 0, 0);
    slot = j.reply.result;
    if (got && slot >= 0 && slot < FD_NINS) {
        const int id = (int)P.t[0].id_ins[slot];
        page_cmd(&j, FC_PARAM_SET, 0, 0, -1, id, 4.0f, 0, 0);       /* BLOCK: 16384 */
        page_cmd(&j, FC_PARAM_SET, 0, 2, -1, id, 0.0f, 0, 0);       /* REFRESH: as often as it goes */
    }
    ui(100);
    (void)fd_cross_worst();
    for (i = 0; got && i < 20; i++) {                   /* what the page is sent with no pictures asked for: what the sound's thread spends on that alone */
        memset(&j, 0, sizeof j);
        j.kind = XJ_TELE, j.t = 0, j.c = 0, j.out = out, j.cap = (int)sizeof out;
        if (fd_post(&j))
            fd_wait(&j, 1000);
        ui(5);
    }
    w0 = fd_cross_worst();
    g_worst = 0;
    x_view_asker(1);
    {
        static fd_job c;
        int held = 0, pics = 0, waited = 0, after = 0, k = 0;
        unsigned padms = 999;
        int padheld = 0;
        unsigned mine = 0;
        for (i = 0; got && i < 60; i++) {
            memset(&j, 0, sizeof j);
            j.kind = XJ_TELE, j.t = 0, j.c = 0, j.out = out, j.cap = (int)sizeof out, j.nfx = 1, j.fxs[0] = slot, j.fxn[0] = 160;
            if (!fd_post(&j) || !fd_wait(&j, 1000))
                break;
            held += j.held;
            if (j.held && i == 30) {                    /* a page's command sent now waits .. */
                memset(&c, 0, sizeof c);
                c.kind = XJ_CMD, c.cmd.op = FC_INSERT_ADD, c.cmd.t = 1, c.cmd.c = -1, c.cmd.dv = -1, c.cmd.pad = -1, c.cmd.a = -1, c.cmd.b = IN_DRIVE;
                fd_cmd_prepare(&c.cmd, 0, 0, &c.prep);
                k = fd_post(&c);
                waited = k && !fd_wait(&c, 40);
            }
            if (j.held && i == 40) {                    /* a pad struck on the Move while a picture is being worked out sounds at once */
                const unsigned a = us_now();
                midi(0x90, 68, 100), ui(3), midi(0x80, 68, 0), ui(3);
                padms = (us_now() - a) / 1000u;
                padheld = fd_cross_pics();
            }
            if (j.held) {
                const unsigned a = us_now();
                int32_t h[3] = { 0, 0, 0 };
                const int n = w_tele_fx(j.t, j.nfx, j.fxs, j.fxn, j.out + j.n, j.cap - j.n);
                if (us_now() - a > mine)
                    mine = us_now() - a;
                if (n >= 12)
                    memcpy(h, j.out + j.n, 12);
                pics += h[0] == 1 && h[2] > 6;
                fd_cross_pics_done(&j);
            }
            if (k && i == 30)                           /* .. and is applied once the picture is done */
                after = fd_wait(&c, 1000) && c.ok, fd_cmd_finish(&c.prep);
            ui(5);
        }
        w3 = fd_cross_worst();
        snprintf(d, sizeof d, "the effect put in: %s (place %d); of 60 asked, %d handed back to be worked out and %d pictures made (the longest took the asker %.2f ms); the sound's thread spent at most %.3f ms between two blocks (%.3f ms with no picture asked for), the longest block %.1f ms",
                 got ? "yes" : "NO", slot, held, pics, mine / 1000.0, w3 / 1000.0, w0 / 1000.0, g_worst / 1000.0);
        ok("a page's picture of a SPECTRUM is not worked out by the sound's thread", got && held == 60 && pics == 60, d);     /* (the figures are told, not judged: what is judged is that every one was handed back) */
        snprintf(d, sizeof d, "kept waiting while the picture was worked out: %s; applied after: %s", waited ? "yes" : "NO", after ? "yes" : "NO");
        ok("a command waits while a page's picture is worked out, and is applied when it is done", waited && after, d);
        snprintf(d, sizeof d, "a pad down and up with a picture still held (%s): %u ms of the controls' time", padheld ? "yes" : "NO", padms);
        ok("a pad struck on the Move is not kept waiting by a page's picture", padheld && padms < 50, d);
    }

    /* the two at once, for three seconds: a server's thread asks for the picture and sends commands, as fast as it can,
     * while the Move's own side changes the very device the picture is of (SPECTRUM, EQ 8, SPECTRUM ..) */
    {
        pthread_t sv;
        int n = 0, okn = 0;
        g_slot = slot, g_worst = 0;
        (void)fd_cross_worst();
        pthread_create(&sv, 0, server, 0);
        for (i = 0; i < 75; i++) {
            ui(40);
            n++, okn += fd_test_cmd(FC_INSERT_SET, 0, -1, slot, i & 1 ? IN_SPECTRUM : IN_EQ8);
        }
        g_srv_stop = 1;
        pthread_join(sv, 0);
        w3 = fd_cross_worst();
        snprintf(d, sizeof d, "%d of %d changes of the device made; %d pictures made, %d of %d of the page's commands applied, %d jobs lost; the sound's thread at most %.3f ms between two blocks, the longest block %.1f ms",
                 okn, n, g_sv_pics, g_sv_ok, g_sv_sent, g_sv_lost, w3 / 1000.0, g_worst / 1000.0);
        ok("pictures, a page's commands and the Move's own changes of the same device, all at once", okn == n && g_sv_pics > 50 && g_sv_ok == g_sv_sent && g_sv_sent > 20 && !g_sv_lost && g_worst < 20000, d);
    }

    /* the Move's own screen shows a SPECTRUM at its largest block, read as often as it goes (docs/M0-AUDIT.md 160): its
     * transform is worked out before the screen is drawn, with the lock given back. The picture is live all the same */
    {
        int quiet, loud;
        g_said[0] = 0, g_screen_on = 1;
        midi(0xB0, 51, 127), ui(30), midi(0xB0, 51, 0), ui(300);        /* Back: the Tools list, left open above, shut */
        midi(0xB0, 41, 127), ui(30), midi(0xB0, 41, 0), ui(1200);       /* track 3, a synth */
        midi(0xB0, 14, 1), ui(50);                                      /* the wheel: the + after the sound */
        midi(0xB0, 3, 127), ui(30), midi(0xB0, 3, 0), ui(50);           /* a press: the effects there are */
        midi(0xB0, 14, 26), ui(50);                                     /* SPECTRUM (five kinds retired after the review of the effects) */
        midi(0xB0, 3, 127), ui(30), midi(0xB0, 3, 0), ui(1300);
        midi(0xB0, 3, 127), ui(30), midi(0xB0, 3, 0), ui(600);          /* into it */
        midi(0xB0, 14, 1), ui(50);                                      /* its second page: BLOCK to 16384, REFRESH to 10 ms */
        midi(0xB0, 71, 6), ui(200), midi(0xB0, 71, 6), ui(200);
        midi(0xB0, 72, 88), ui(100), midi(0xB0, 72, 88), ui(100), midi(0xB0, 72, 88), ui(300);
        midi(0xB0, 14, 127), ui(1500);                                  /* its first page: the picture */
        if (getenv("FD_LOCKTEST_SAID"))
            printf("%s", g_said);
        quiet = lit();
        g_worst = 0;
        midi(0x90, 68, 110), midi(0x90, 75, 110), ui(1500);             /* two notes held: the picture moves */
        loud = lit();
        w3 = g_worst;
        midi(0x80, 68, 0), midi(0x80, 75, 0), ui(200);
        g_screen_on = 0;
        snprintf(d, sizeof d, "BLOCK at 16384: %s; the screen had %d dots lit with nothing playing, %d with two notes held; the longest block meanwhile %.1f ms",
                 strstr(g_said, "Block Size: 16384") ? "yes" : "NO", quiet, loud, w3 / 1000.0);
        ok("the Move's screen shows a live SPECTRUM, its transform worked out with the lock given back", strstr(g_said, "Block Size: 16384") && loud > quiet + 20 && w3 < 20000, d);
    }

    /* The Move never speaks or shows success for a command the engine refused (BETA-18-REVIEW-6, docs/M0-AUDIT.md 465). A page's REC_CLIP records into
     * track 2's clip 5, the Move's chosen clip; then on the Move: Loop held and its SPEED, DIRECTION and FEEL pads; a quick click on a step; a step
     * held and knob 1 turned three detents in one touch; a step copied from clip 1 before, then pasted. Each: the refusal said once, no word of
     * success, the clip and Copy's arming as they were. Then the same with no REC_CLIP: the words as before */
    {
        static const char BUSY[] = "That clip is being recorded. Edit it";
        static fd_job k;
        for (int rec = 1; rec >= 0; rec--) {
            char d465[700];
            int busy[5], succ[5], armed, speed0, dir0, feel0, nn0, nl0, pb, pp, armed_after, lock_said = 0, nl_knob = 0, nt1 = 0, nt2 = 0;
            g_screen_on = 0;
            page_cmdc(&k, FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0), ui(300);
            page_cmdc(&k, FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0);
            page_cmdc(&k, FC_NOTE_TOGGLE, 1, 0, 0, 60, 0, 0);
            page_cmdc(&k, FC_LAUNCH, 1, 0, 4, 0, 0, 0), ui(200);      /* clip 1 chosen: its step 1 copied by the Move */
            C.mode = MODE_NOTE, C.ov = 0, C.loop_latch = 0, C.trk = 1;
            midi(0xB0, CC_COPY, 127), ui(40), press_note(N_STEP0), midi(0xB0, CC_COPY, 0), ui(100);
            if (rec)
                page_cmdc(&k, FC_REC_CLIP, 1, 4, 0, 0, 0, 0);
            else
                page_cmdc(&k, FC_LAUNCH, 1, 4, 0, 0, 0, 0), page_cmdc(&k, FC_RECORD, -1, -1, 1, 0, 0, 0);
            ui(2600);                                   /* (its bar: it begins and records) */
            C.mode = MODE_NOTE, C.ov = 0, C.loop_latch = 0, C.trk = 1;
            speed0 = P.t[1].clip[4].speed, dir0 = P.t[1].clip[4].dir, feel0 = P.t[1].clip[4].feel, nn0 = P.t[1].clip[4].nn, nl0 = P.t[1].clip[4].nl;
            armed = C.cb_armed;
            /* (c) Copy armed from before: step 6 pasted, first */
            g_said[0] = 0, press_note(N_STEP0 + 5);
            pb = count_of(g_said, BUSY), pp = count_of(g_said, "pasted"), armed_after = C.cb_armed;
            C.cb_armed = 0;                             /* (Copy let go of here, so that the steps below are steps, not pastes) */
            /* (a) Loop held: SPEED (third row, pad 4), DIRECTION (top row, pad 2), FEEL (top row, pad 8) */
            g_said[0] = 0;
            midi(0xB0, CC_LOOP, 127), ui(40);
            press_note(N_PAD0 + 16 + 3);
            busy[0] = count_of(g_said, BUSY), succ[0] = count_of(g_said, "Speed:");
            g_said[0] = 0, press_note(N_PAD0 + 24 + 1);
            busy[1] = count_of(g_said, BUSY), succ[1] = count_of(g_said, "Direction:");
            g_said[0] = 0, press_note(N_PAD0 + 24 + 7);
            busy[2] = count_of(g_said, BUSY), succ[2] = count_of(g_said, "Feel:");
            midi(0xB0, CC_LOOP, 0), ui(100);
            /* (c) a quick click on step 3 */
            g_said[0] = 0, press_note(N_STEP0 + 2);
            busy[3] = count_of(g_said, BUSY), succ[3] = count_of(g_said, "Step 3 o");
            /* (b) step 2 held, knob 1 turned three detents in one touch */
            g_said[0] = 0;
            midi(0x90, N_STEP0 + 1, 100), ui(40), midi(0x90, N_KNOB_TOUCH0, 100), ui(20);
            for (int i = 0; i < 3; i++)
                midi(0xB0, CC_KNOB1, 1), ui(60);
            midi(0x80, N_KNOB_TOUCH0, 0), ui(20), midi(0x80, N_STEP0 + 1, 0), ui(100);
            busy[4] = count_of(g_said, BUSY), succ[4] = count_of(g_said, "NO ROOM") + count_of(g_said, "no room");
            lock_said = count_of(g_said, "Lock,"), nl_knob = P.t[1].clip[4].nl;
            /* .. and with no touch note (as a knob the FM-1 forwards through c_midi, or a test's cc): said once, and again after a second (470) */
            ui(1100);                                   /* (more than a second after the knob last said it) */
            g_said[0] = 0;
            midi(0x90, N_STEP0 + 1, 100), ui(40);
            for (int i = 0; i < 3; i++)
                midi(0xB0, CC_KNOB1, 1), ui(60);
            nt1 = count_of(g_said, BUSY);
            ui(1100), midi(0xB0, CC_KNOB1, 1), ui(60);
            nt2 = count_of(g_said, BUSY);
            midi(0x80, N_STEP0 + 1, 0), ui(100);
            {
                char pasted[200];
                snprintf(pasted, sizeof pasted, "paste: refusals %d, pasted %d, Copy armed before %d after %d", pb, pp, armed, armed_after);
                snprintf(d465, sizeof d465, "%s: SPEED refusals %d success %d; DIRECTION %d %d; FEEL %d %d; quick click %d %d; knob %d no-room %d, \"Lock,\" said %d, locks then %d; with no touch note %d, after a second %d; %s; the clip's speed %d (was %d), dir %d (%d), feel %d (%d), notes %d (%d), locks %d (%d)",
                         rec ? "recording" : "no REC_CLIP", busy[0], succ[0], busy[1], succ[1], busy[2], succ[2], busy[3], succ[3], busy[4], succ[4], lock_said, nl_knob, nt1, nt2, pasted,
                         P.t[1].clip[4].speed, speed0, P.t[1].clip[4].dir, dir0, P.t[1].clip[4].feel, feel0, P.t[1].clip[4].nn, nn0, P.t[1].clip[4].nl, nl0);
                if (rec)
                    ok("the Move says a refused command's refusal once and nothing of success; the clip and Copy's arming are as they were (465)",
                       busy[0] == 1 && !succ[0] && busy[1] == 1 && !succ[1] && busy[2] == 1 && !succ[2] && busy[3] == 1 && !succ[3] && busy[4] == 1 && !succ[4]
                       && pb == 1 && !pp && armed && armed_after && P.t[1].clip[4].speed == speed0 && P.t[1].clip[4].dir == dir0 && P.t[1].clip[4].feel == feel0
                       && P.t[1].clip[4].nl == nl0 && P.t[1].clip[4].nn == nn0 && nt1 == 1 && nt2 == 2, d465);
                else
                    ok("with no REC_CLIP the same gestures say what they did, as at 3d12b29 (465)",
                       !busy[0] && succ[0] == 1 && !busy[1] && succ[1] == 1 && !busy[2] && succ[2] == 1 && !busy[3] && succ[3] == 1 && !busy[4] && lock_said >= 1 && nl_knob > nl0
                       && !pb && pp == 1 && !armed_after, d465);
            }
            page_cmdc(&k, FC_RECORD, -1, -1, 0, 0, 0, 0), page_cmdc(&k, FC_PLAY, -1, -1, 0, 0, 0, 0), ui(100);
        }
        /* 470: the Move alone, no REC_CLIP: every other refusal as at 0b0cdfc. A knob whose value a macro holds, three detents: said three times; two
         * different refusals under one touch (macro 1's on track 2, then track 3 chosen, macro 2's): both said; a paste of two kit steps, one onto a
         * step holding all the notes it can: the other pasted, "pasted" said, Copy let go */
        {
            char d470[700];
            int m3, m1, m2, full_ref, full_past, full_arm, other_ok;
            page_cmdc(&k, FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0), ui(300);
            page_cmdc(&k, FC_TRACK_TYPE, 1, -1, 0, 0, 0, 0), page_cmdc(&k, FC_TRACK_TYPE, 2, -1, 0, 0, 0, 0);
            page_cmdc(&k, FC_MAP, 1, -1, SY_CUT, ML_MAC + 16 * 0, (int)P.t[1].id_src, 0.5f);
            page_cmdc(&k, FC_MAP, 2, -1, SY_CUT, ML_MAC + 16 * 1, (int)P.t[2].id_src, 0.5f);
            page_cmdc(&k, FC_TRACK_CHOOSE, -1, -1, 1, 0, 0, 0), ui(100);
            C.mode = MODE_NOTE, C.ov = 0, C.loop_latch = 0, C.trk = 1;
            g_said[0] = 0;
            midi(0x90, N_KNOB_TOUCH0, 100), ui(20);
            for (int i = 0; i < 3; i++)
                midi(0xB0, CC_KNOB1, 1), ui(60);
            m3 = count_of(g_said, "holds that value");
            g_said[0] = 0;
            midi(0xB0, CC_TRACK1 - 2, 127), ui(30), midi(0xB0, CC_TRACK1 - 2, 0), ui(60);      /* track 3 chosen, the knob still touched */
            C.mode = MODE_NOTE, C.ov = 0;
            midi(0xB0, CC_KNOB1, 1), ui(60);
            midi(0xB0, CC_TRACK1 - 1, 127), ui(30), midi(0xB0, CC_TRACK1 - 1, 0), ui(60);      /* back to track 2 */
            C.mode = MODE_NOTE, C.ov = 0;
            midi(0xB0, CC_KNOB1, 1), ui(60);
            midi(0x80, N_KNOB_TOUCH0, 0), ui(60);
            m1 = count_of(g_said, "Macro 1 holds"), m2 = count_of(g_said, "Macro 2 holds");
            /* the paste: a kit on track 2, its first pad on steps 1 and 2 of clip 1; step 6 holding all the notes it can */
            page_cmdc(&k, FC_TRACK_TYPE, 1, -1, 2, 0, 0, 0), ui(100);
            page_cmdc(&k, FC_NOTE_TOGGLE, 1, 0, 0, 36, 0, 0), page_cmdc(&k, FC_NOTE_TOGGLE, 1, 0, 1, 36, 0, 0);
            for (int i = 0; i < FD_CHORD; i++)
                page_cmdc(&k, FC_NOTE_TOGGLE, 1, 0, 5, 37 + i, 0, 0);
            page_cmdc(&k, FC_LAUNCH, 1, 0, 4, 0, 0, 0), ui(100);
            C.mode = MODE_NOTE, C.ov = 0, C.loop_latch = 0, C.trk = 1, P.t[1].pad_sel = 0;
            midi(0xB0, CC_COPY, 127), ui(40), midi(0x90, N_STEP0, 100), ui(40), midi(0x90, N_STEP0 + 1, 100), ui(40);
            midi(0x80, N_STEP0, 0), midi(0x80, N_STEP0 + 1, 0), ui(40), midi(0xB0, CC_COPY, 0), ui(100);
            g_said[0] = 0, press_note(N_STEP0 + 5);
            full_ref = count_of(g_said, "all the notes it can"), full_past = count_of(g_said, "pasted"), full_arm = C.cb_armed;
            other_ok = 0;
            for (int i = 0; i < P.t[1].clip[0].nn; i++)
                other_ok |= P.t[1].clip[0].n[i].step == 6 && P.t[1].clip[0].n[i].pitch == 36;
            snprintf(d470, sizeof d470, "a macro's knob, three detents: said %d; two refusals under one touch: macro 1's %d, macro 2's %d; a paste onto a full step: its refusal %d, \"pasted\" %d, "
                     "the other step pasted %d, Copy still armed %d", m3, m1, m2, full_ref, full_past, other_ok, full_arm);
            ok("with the Move alone every refusal that is not REC_BUSY is said and followed as at 0b0cdfc (470)", m3 == 3 && m1 >= 1 && m2 >= 1 && full_ref >= 1 && full_past == 1 && other_ok && !full_arm, d470);
        }
    }

    /* The Move's projects as a page asks for them (plat/net/serve.c message 139, fd_proj_page 0): the projects folder is
     * read with the lock the sound is made under not held, so another thread may take it meanwhile (docs/M0-AUDIT.md 483) */
    {
        static char js[20000];
        char d483[300];
        int n;
        {   /* projects beside the open one: three with their file, one folder with none, one with a name no project may have */
            static const char *const has[] = { "Beta_2", "alpha", "Gamma-1" }, *const bare[] = { "nofile", "bad name" };
            static const char *const body[] = { "{\"name\":\"Beta_2\"}\n", "{\"col\":3}\n", "{\"col\":5}\n" };   /* (colours for 484: alpha 3, Gamma-1 5, Beta_2 none) */
            char pth[600];
            FILE *pf;
            for (int q = 0; q < 3; q++) {
                snprintf(pth, sizeof pth, "%s/projects/%s", argv[1], has[q]), mkdir(pth, 0755);
                snprintf(pth, sizeof pth, "%s/projects/%s/project.json", argv[1], has[q]);
                if ((pf = fopen(pth, "w")))
                    fputs(body[q], pf), fclose(pf);
            }
            for (int q = 0; q < 2; q++)
                snprintf(pth, sizeof pth, "%s/projects/%s", argv[1], bare[q]), mkdir(pth, 0755);
        }
        g_dirheld = g_dirfree = 0, g_dirwatch = 1;
        n = fd_proj_page(0, 0, js, (int)sizeof js);
        g_dirwatch = 0;
        takers_done();
        if (getenv("FD_LOCKTEST_PROJ"))
            printf("%s\n", js);
        snprintf(d483, sizeof d483, "the folder read %d time(s) with the lock free, %d with it held; the answer %d bytes: %.80s",
                 g_dirfree, g_dirheld, n, js);
        ok("a page's list of the Move's projects is read from the disk with the lock not held (483)",
           g_dirfree >= 1 && !g_dirheld && n > 0 && !strncmp(js, "{\"open\":\"", 9)
           && strstr(js, "\"list\":[\"alpha\",\"Beta_2\",\"default\",\"Gamma-1\"],\"safe\":[]}"), d483);     /* (those with a safety copy after it: 607) */
    }

    {   /* .. and in no room, or little: nothing written past it, and what is given is whole (723) */
        static char js[20000];
        char whole[4000], d723[200];
        int cap, bad = 0, first = 0, k = fd_proj_page(0, 0, 0, 0) || fd_proj_page(0, 0, js, 0) || fd_proj_page(0, 0, 0, 500);
        const int full = fd_proj_page(0, 0, whole, (int)sizeof whole);
        for (cap = 1; cap < full + 80; cap++) {
            memset(js, 0x55, sizeof js);
            const int n = fd_proj_page(0, 0, js, cap);
            int over = 0;
            for (int q = cap; q < (int)sizeof js; q++)
                over |= js[q] != 0x55;
            bad += over || n >= cap || (n && (n < 2 || strcmp(js + n - 2, "]}") || (int)strlen(js) != n));
            first = !first && n ? cap : first;
        }
        snprintf(d723, sizeof d723, "asked with no room %d (0); the whole is %d bytes; %d of its shorter rooms wrong; the first line in %d", k, full, bad, first);
        ok("a page's list of the Move's projects asked for with no room, or with little, is never written past it and is whole (723)", !k && !bad && full > 80 && first > 0, d723);
    }

    /* The Move's own Projects list (Menu, LOAD): the projects folder and each project's colour are read with the lock
     * not held; the list, its order, the row it opens on and the colour under the wheel are as before (docs/M0-AUDIT.md 484) */
    {
        char d484[500];
        int open_ov, nb, sel, colg, cold, cola;
        char order[200] = "";
        C.mode = MODE_NOTE, C.ov = OV_PMENU, C.ov_sel = 6, C.ov_n = 9, C.ov_step = -1;
        P.col = 7;                                      /* (the open project's own colour: not what any file says) */
        ui(20);
        g_dirheld = g_dirfree = g_files = 0, g_dirwatch = 1;
        midi(0xB0, 3, 127), ui(30), midi(0xB0, 3, 0), ui(30);           /* a press on LOAD */
        open_ov = C.ov == OV_PROJ, nb = C.nbrowse, sel = C.ov_sel;
        for (int q = 0; q < nb && q < 8; q++)
            strcat(order, C.browse[q]), strcat(order, q + 1 < nb ? "," : "");
        midi(0xB0, 14, 1), ui(40), colg = C.ov_col;                     /* the wheel: Gamma-1 */
        midi(0xB0, 14, 127), ui(40), cold = C.ov_col;                   /* .. back: the open one, its colour the project's own */
        midi(0xB0, 14, 127), ui(40), midi(0xB0, 14, 127), ui(40), cola = C.ov_col;     /* .. alpha */
        g_dirwatch = 0;
        takers_done();
        snprintf(d484, sizeof d484, "the list open: %s, %d rows (%s), on row %d; the folder and the colour files read %d time(s) with the lock free, %d with it held (%d colour files); colours: Gamma-1 %d, the open one %d (its own %d), alpha %d",
                 open_ov ? "yes" : "NO", nb, order, sel, g_dirfree, g_dirheld, g_files, colg, cold, P.col & 15, cola);
        ok("the Move's Projects list is read from the disk with the lock not held, its rows and colours as before (484)",
           open_ov && nb == 4 && !strcmp(order, "alpha,Beta_2,default,Gamma-1") && sel == 2 && g_dirfree >= 1 && !g_dirheld && colg == 5 && cold == 7 && cola == 3, d484);
        midi(0xB0, 51, 127), ui(30), midi(0xB0, 51, 0), ui(100);       /* Back */
    }

    /* The lock meter (docs/M0-AUDIT.md 482): a screen drawn that holds the lock 8 ms longer than it would shows up in the
     * last whole second's draw= and in lockmax's; the second after it, drawn as usual, does not; the log has the two
     * lines once a minute, and only when a value changed. The clock the seconds are counted by is the one fd_ui_step is
     * given: here a later one, so that a minute passes at once */
    {
        enum { WAIT = 8000 };
        char l[96], m[96], d482[400];
        static uint8_t scr[1024];
        uint32_t t = (us_now() / 1000u / 1000u + 100u) * 1000u;   /* (the start of a second well after any the checks above used) */
        unsigned draw1, max1, draw2, step2, other2, late2, logged1, logged2, logged3;
        int same;
        fd_ui_step(t), fd_ui_step(t + 1000u);               /* (a whole second begun) */
        fd_test_draw_wait(WAIT), fd_frame(scr, t + 1100u);
        fd_ui_step(t + 1500u), fd_ui_step(t + 2000u);       /* .. and ended */
        fd_lock_lines(l, sizeof l, m, sizeof m);
        draw1 = field(l, " draw="), max1 = field(m, " draw=");
        fd_frame(scr, t + 2100u), fd_ui_step(t + 3000u);    /* a second with a screen drawn as usual */
        fd_lock_lines(l, sizeof l, 0, 0);
        draw2 = field(l, " draw="), step2 = field(l, "step="), other2 = field(l, " other="), late2 = field(l, " late=");
        g_log[0] = 0;
        fd_ui_step(t + 50000u), logged1 = (unsigned)count_of(g_log, "lock");               /* (under a minute since the first: nothing) */
        fd_ui_step(t + 62000u), logged2 = (unsigned)count_of(g_log, "lock");               /* a minute: the two lines */
        {   /* another minute: the lines again only if a value in them changed (the last second's holds are this machine's, so either may be) */
            char before[200], l3[96], m3[96];
            snprintf(before, sizeof before, "%s", g_log);
            fd_ui_step(t + 123000u), logged3 = (unsigned)count_of(g_log, "lock");
            fd_lock_lines(l3, sizeof l3, m3, sizeof m3);
            same = strstr(before, l3) && strstr(before, m3);
        }
        snprintf(d482, sizeof d482, "a draw held %u us longer: draw=%u that second, lockmax draw=%u; the next second draw=%u step=%u other=%u late=%u; the log's lock lines: %u, then %u, then %u (its values %s)",
                 (unsigned)WAIT, draw1, max1, draw2, step2, other2, late2, logged1, logged2, logged3, same ? "the same" : "changed");
        printf("     %s\n     %s\n", l, m);
        ok("the lock meter: a draw that takes a known time shows up in draw, for its second and since launch (482)",
           draw1 >= WAIT && draw1 < WAIT + 20000 && max1 >= draw1 && draw2 < WAIT && step2 != 0xFFFFFFFFu && other2 != 0xFFFFFFFFu && late2 == 0
           && field(m, " other=") != 0xFFFFFFFFu, d482);
        ok("the lock meter: the log has its two lines once a minute (482)", logged1 == 0 && logged2 == 2 && !strncmp(g_log, "lock step=", 10) && strstr(g_log, "\nlockmax step=") && logged3 == logged2 + (same ? 0u : 2u), d482);
    }

    g_stop = 1;
    pthread_join(th, 0);
    sweep(argv[1], 0);                                  /* (a minute of sound, twice: not left behind) */
    free(blob);
    printf(g_fail ? "%d FAILED\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
