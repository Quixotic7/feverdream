/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The engine behind a socket: see serve.h. Every message is binary and begins with a byte saying what it is.
 *
 *   from a client
 *     1  a command: the 32-byte record of core/cmd.h, then its blob if it has one. A message longer than net.h's NET_MSG_MAX is let go as it comes and
 *        answered by its seq, refused (725)
 *     2  what it is looking at: track and clip (two 16-bit numbers; two more are read past: an earlier protocol's)
 *     3  send me the whole project again
 *     4  the project as a file, please: the rest is a word saying why, given back with it
 *     5  open this project: a length byte and a word saying why, a length byte and the file's name, then its text. Where the
 *        host keeps projects it becomes one of its own, beside the open one, which is saved first; with the word "open", in the open one's place (606)
 *     6  let me hear what the host plays: a byte, 1 yes or 0 no; a byte, 1 the host plays on too; a byte, 1 its LISTEN was
 *        clicked just now (without it the host is not quiet, if it was launched or given its own sound back since the last
 *        click: docs/M0-AUDIT.md 213). Said again every second
 *        while it listens: a listener not heard from for six seconds is let go (docs/M0-AUDIT.md 59). A page says it
 *        from its player's report, which a hidden page still gets on time, so six seconds is five beats missed
 *     8  the effects' pictures on my screen: a count byte, then each one's slot (two bytes) and size (four), as the
 *        page's own engine is asked for them (core/fx.c x_fx_view). They come after what moves (132)
 *     9  the projects kept on the host, please (where the host keeps any: the Move): answered with 139
 *    10  do this to a project: a byte (core/ctl.h PROJ_OPEN .. PROJ_DEMO), then the project's name, or the new name for
 *        SAVE AS and RENAME. Answered with 139: the list, saying whether it was taken ("took": 1 yes, 0 the host is busy).
 *        PROJ_FORGET deletes a project for good, so it takes two (569): the first, 4, deletes nothing ("took" 2: say it
 *        again); then 132 (4 + 128) with the same name from the same page within ten minutes does it, once ("took" 3: no such
 *        first one)
 *    11  its FM-1 (plat/fm1/fm1pipe.h): a byte, 0 none here any more, 1 one here (said every two seconds: then a byte, 0 USB
 *        or 1 Bluetooth, and its port's name), 2 its bytes, in the Wi-Fi build's framing. Only where the host gives
 *        serve_host.fm1_in (the Move)
 *     7  leave: Feverdream closes and Move comes back, as Setup's EXIT does (the page's FILE > EXIT TO MOVE). Only
 *        where the host gives serve_host.leave (the Move); a desk host does nothing with it
 *
 *    13  I have been sent the project of this epoch (four bytes), and what I send from here on is meant for it: where another is open by then, a command
 *        is refused (code 9), but for notes and the clock. Until a page has said so its commands are done whatever is open. What a page opens or makes itself
 *        (5, or a command) needs no saying (605)
 *    12  these audio clips' sounds as peaks: two bytes a clip, its track and its number (0 to 79, the timeline's own from 16). Each is
 *        answered once with 143, in no promised order; one named again before its answer is answered once for both
 *
 *   to a client
 *     129  hello: a line of JSON (the host's name, the protocol's number, which launch of the host this is, the project's
 *          epoch, the lists of names the page needs)
 *     130  the whole project: its revision (four bytes), its epoch (four bytes: one more each time the project was
 *          replaced, core/cmd.h fd_epoch), then its file's text from byte 8
 *     131  what changed: a delta's text (core/store.c)
 *     132  what moves, about thirty times a second: see w_tele in core/view.c; then w_tele_fx's; then the four numbers of w_rtl, sixteen bytes at the very end
 *          (docs/M0-AUDIT.md 721). A page reads what is there by its length, so one older or newer than the host goes on without the end it does not know
 *          (the protocol's number is as it was)
 *     133  (sent by nothing since protocol 4: its number is not used again)
 *     134  the project as a file: a length byte and the word that asked for it, then the text
 *     135  a project was opened or not: 0, or 1 and the bits PROJECT_LOAD gives (core/cmd.def); then the word and the name as they came
 *     136  the catalog: every kind of device there is, as JSON (core/registry.c). Sent once, after hello
 *     139  the projects kept on the host, as a line of JSON (core/app.c fd_proj_page): the open one, every one, and how the
 *          last thing asked of them went
 *     141  stop listening: the player gave the host its own sound back (settings, SOUND OUT). Nothing more is sent until
 *          LISTEN is clicked again
 *     140  bytes for the page's FM-1 (11), in the Wi-Fi build's framing: to the page whose FM-1 plays the host
 *     142  a command's answer, to the client that sent it, done or refused: its seq (four bytes, as the command gave it),
 *          its code (two: core/cmd.h FD_OK, FD_E_*), its result (four, signed), the revision after it (four), then
 *          the words of a refusal to the end (empty when it was done). Every command (1) has exactly one
 *          A seq of 0 answers no command: the project asked for as a file (4) could not be read, code 5
 *     143  an audio clip's peaks (12): its track, its number, two bytes of padding, its sound's frames (four bytes; 0: it has no sound), then 128
 *          bytes, the loudest of each 128th of the whole sound, 0 to 255 (docs/M0-AUDIT.md 551)
 *     137  sound: the number of this piece (four bytes), its frames (two), 44100 (four), then that many frames of two
 *          16-bit channels, least significant byte first. Twenty milliseconds a piece, to those that asked (6)
 *
 * This thread never touches the engine and takes no lock the audio thread takes (core/cross.h). It keeps a copy of
 * the project of its own. A command goes across to the audio thread as a job; thirty times a second another job
 * brings what changed into the copy, and the text clients are sent is written from the copy, here. What moves is
 * filled in by the audio thread, a block of numbers a client. If the audio thread stops coming round, this thread
 * says so to its clients and goes on serving: it cannot be made to wait for ever. */
#define _GNU_SOURCE
#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "cmd.h"
#include "core.h"
#include "cross.h"
int d_trash_hold(void);                 /* core/dsp.c: while held, nothing an effect or a sound gave back is freed */
void d_trash_release(void);
#include "multi.h"
#include "net.h"
#include "serve.h"
#include "view.h"

#define PROTO 4                 /* 4: every command answered by 142, the epoch in the hello and in 130; no 133 (docs/M0-AUDIT.md 489) */
#define MAXC 12
#define TICK_MS 33
#define SLOW (512 * 1024)       /* a client this far behind is sent no telemetry until it catches up */

typedef struct { int on, fresh; uint32_t seen; int16_t t, c, wa, wb; int listen, spk; long heard; uint32_t lseq; int nfx, fxs[FD_TELE_FX], fxn[FD_TELE_FX], fxt; unsigned bends; } client;     /* bends: the tracks whose pitch it holds bent, a bit each (797) */     /* fxt: a strip the page has chosen, FD_PT_STRIP, or -1 (240) */     /* nfx..: the effects' pictures on its screen (8) */     /* listen: it hears the host's output; spk: and wants the host to go on playing; heard: when it last said so */
static client K[MAXC];
static struct { char name[64]; long until; } FORGET[MAXC];     /* a project a page asked to forget, and how long it may confirm it (message 10, 569) */
static long now_ms(void);
static serve_host H;
static pthread_t g_thread;
static volatile int g_run, g_nclients;
static fd_project g_copy;       /* this thread's own copy of the project: what clients are sent is written from it */
static uint32_t g_copyrev;      /* the revision it stands at */
static uint32_t g_copyepoch = 1;        /* .. and the project's epoch */
static int g_have;              /* it has been filled once */
static fd_job g_sync;           /* the job that brings what changed into it; one at a time */
static int g_syncing;

/* commands on their way across: each with the client that sent it, to be told if it was refused */
#define NCJ 64
typedef struct { fd_job j; int used, cl; uint8_t small[16384]; } cjob;    /* (a name, a file's path, or the list of what a command is for: every note of a clip with its shape is 13824 bytes (809), every item of the timeline 3520. It was 200, and a list of more
                                                           than 40 items or 22 notes was refused as none named: 723) */
static cjob CJ[NCJ];
static int g_cjn;               /* how many are out */

static void put(int cl, int type, const void *data, int n)
{
    const uint8_t h = (uint8_t)type;
    net_send(cl, &h, 1, data, n);
}

/* The clips' peaks asked for (12): a bit a clip a client, and the one being read, 32 columns a job and so a block, one job at a time: a long sound's
 * columns lie far apart in memory, and all 128 in one block took a third of it on the Move (docs/M0-AUDIT.md 160, 551) */
#define PK_PART 32
static uint8_t PKW[MAXC][FD_NT][(FD_NCA + 7) / 8];
static struct { fd_job j; int busy, cl, t, c, at, frames, again; uint8_t out[128]; } PK;
static void peaks_post(void)
{
    memset(&PK.j, 0, sizeof PK.j);
    PK.j.kind = XJ_PEAKS, PK.j.t = PK.t, PK.j.c = PK.c, PK.j.wa = PK.at, PK.j.cap = PK_PART, PK.j.out = PK.out;
    PK.busy = fd_post(&PK.j) ? 1 : 2;                   /* (2: no room just now, handed over the next time round) */
}
static void peaks_forget(int cl)
{
    memset(PKW[cl], 0, sizeof PKW[cl]);
    if (PK.busy && PK.cl == cl)
        PK.cl = -1;                                     /* (the job still out there is finished, and told to no one) */
}
static void peaks_pump(void)
{
    static int next;
    int i, t, c;
    if (PK.busy == 2) {
        peaks_post();
        return;
    }
    if (PK.busy) {
        if (!__atomic_load_n(&PK.j.done, __ATOMIC_ACQUIRE))
            return;
        if (PK.at && PK.j.n != PK.frames && PK.again < 4)      /* another sound came under it between two parts: from its start again */
            PK.at = 0, PK.again++;
        else
            PK.frames = PK.j.n, PK.at += PK_PART;
        if (PK.cl >= 0 && PK.at < 128) {
            peaks_post();
            return;
        }
        PK.busy = 0;
        if (PK.cl >= 0 && K[PK.cl].on) {
            uint8_t m[8 + 128] = { (uint8_t)PK.t, (uint8_t)PK.c };
            const uint32_t n = (uint32_t)PK.frames;
            memcpy(m + 4, &n, 4), memcpy(m + 8, PK.out, 128);
            put(PK.cl, 143, m, (int)sizeof m);
        }
    }
    for (i = 0; i < MAXC; i++) {                        /* the next one asked for, a client after another */
        const int cl = (next + i) % MAXC;
        if (!K[cl].on || net_backlog(cl) >= SLOW)
            continue;
        for (t = 0; t < FD_NT; t++)
            for (c = 0; c < FD_NCA; c++)
                if (PKW[cl][t][c / 8] >> (c % 8) & 1) {
                    PKW[cl][t][c / 8] &= (uint8_t)~(1u << (c % 8));
                    next = (cl + 1) % MAXC;
                    PK.cl = cl, PK.t = t, PK.c = c, PK.at = PK.again = PK.frames = 0;
                    peaks_post();
                    return;
                }
    }
}

/* the whole project to one client, as text, from this thread's copy */
static void whole(int cl)
{
    char *text;
    size_t n = 0;
    uint8_t head[9] = { 130 };
    const uint32_t rev = g_copyrev, epoch = g_copyepoch;
    if (!g_have)
        return;                                         /* the copy is still on its way: the client is sent it when it is here */
    memcpy(head + 1, &rev, 4), memcpy(head + 5, &epoch, 4);
    if ((text = st_to_text(&g_copy, &n)))
        net_send(cl, head, 9, (const uint8_t *)text, (int)n);
    free(text);
}

static int addstr(char *out, int at, int cap, const char *s)
{
    for (; *s && at < cap - 8; s++) {                   /* as a JSON string's inside: these are plain names */
        if (*s == '\n')
            out[at++] = '\\', out[at++] = 'n';
        else if (*s == '"' || *s == '\\')
            out[at++] = '\\', out[at++] = *s;
        else if ((unsigned char)*s >= 32)
            out[at++] = *s;
    }
    return at;
}
static unsigned g_launch;                               /* which launch of the host this is: a page that was listening knows a relaunch from a link lost for a moment */
static void hello(int cl)
{
    static char j[8192];
    int at;
    at = snprintf(j, sizeof j, "{\"feverdream\":1,\"proto\":%d,\"host\":\"%s\",\"rev\":%u,\"epoch\":%u,\"run\":%u,\"trignames\":\"", PROTO, H.name, (unsigned)g_copyrev,
                  (unsigned)g_copyepoch, g_launch);      /* the lists below are fixed tables: nothing of the engine's is read */
    at = addstr(j, at, sizeof j, w_trignames());
    at += snprintf(j + at, sizeof j - (size_t)at, "\",\"fninfo\":\"");
    at = addstr(j, at, sizeof j, w_fninfo());
    at += snprintf(j + at, sizeof j - (size_t)at, "\",\"keynames\":\"");
    at = addstr(j, at, sizeof j, w_keynames());
    at += snprintf(j + at, sizeof j - (size_t)at, "\",\"cmds\":\"");
    at = addstr(j, at, sizeof j, w_cmds());
    at += snprintf(j + at, sizeof j - (size_t)at, "\",\"projects\":%d}", H.proj != 0);      /* (whether the host keeps projects the page may open and save: 9, 10) */
    put(cl, 129, j, at);
    {                                                   /* the catalog is the same for the life of the engine: made once */
        static char *cat;
        static size_t ncat;
        if (!cat)
            cat = r_catalog(&ncat);
        if (cat)
            put(cl, 136, cat, (int)ncat);
    }
}

/* ------------------------------------------------------------------ across to the audio thread
 * Commands go across without waiting for each one: a gesture sends many, and a block comes round only every 2.9 ms.
 * reap() collects the ones that are done and answers each to the client that sent it (142). */
static void answer(int cl, uint32_t seq, int code, int32_t result, uint32_t rev, const char *words)
{
    uint8_t m[15] = { 142 };
    const uint16_t c16 = (uint16_t)code;
    if (cl < 0 || cl >= MAXC || !K[cl].on)
        return;
    memcpy(m + 1, &seq, 4), memcpy(m + 5, &c16, 2), memcpy(m + 7, &result, 4), memcpy(m + 11, &rev, 4);
    net_send(cl, m, 15, (const uint8_t *)(words ? words : ""), words ? (int)strlen(words) : 0);
}
static void reap(int wait_ms)
{
    int i;
    for (i = 0; i < NCJ && g_cjn; i++) {
        cjob *q = &CJ[i];
        if (!q->used || (!q->j.done && !(wait_ms && fd_wait(&q->j, wait_ms))))
            continue;
        answer(q->cl, q->j.cmd.seq, q->j.reply.code, q->j.reply.result, q->j.reply.rev, q->j.ok ? "" : q->j.reply.err);     /* done or refused: every one (489) */
        fd_cmd_finish(&q->j.prep);
        q->used = 0, g_cjn--;
    }
}
static void refuse_cl(int cl, uint32_t seq, const char *why) { answer(cl, seq, FD_E_NOT_ANSWERING, -1, g_copyrev, why); }     /* not queued: answered here (489) */
/* Are its numbers ones a command can have? Any program on the network can send any: a value that is none (it reached the sound, which stays silent from there on), a count so
 * large that it is another once multiplied by sixteen (BAKE never came back). a and b are places, counts and choices, far under this; d is a device's id too (723) */
#define NUM_MAX 0x7FFFFFF
static int numbers_ok(const fd_cmd *k)
{
    return isfinite(k->v) && fabsf(k->v) <= 1e9f && k->a >= -NUM_MAX && k->a <= NUM_MAX && k->b >= -NUM_MAX && k->b <= NUM_MAX;
}
/* a command from a client, on its way. What of it takes time or memory is done here first */
static void send_cmd(int cl, const fd_cmd *k, const uint8_t *blob, int nblob)
{
    cjob *q = 0;
    int i;
    if (!numbers_ok(k)) {
        answer(cl, k->seq, FD_E_REFUSED, -1, g_copyrev, "That is no number for this");
        return;
    }
    /* This host keeps its projects, and saves the open one by itself: a project put in its place would be written over its file. A page asks for a new one, the
     * demo or a file's as a project of its own (10, 5). One that does not know that (left open since before) is told so, and nothing is changed (606) */
    if (H.file && (k->op == FC_PROJECT_NEW || k->op == FC_PROJECT_DEMO || k->op == FC_PROJECT_LOAD) && !(k->flags & FD_CF_REPLACE)) {
        answer(cl, k->seq, FD_E_REFUSED, -1, g_copyrev, "Nothing was changed. Reload this page, then do that again");
        return;
    }
    if (g_cjn >= NCJ)
        reap(60);                                       /* all out: wait for the oldest to come back */
    for (i = 0; i < NCJ && !q; i++)
        if (!CJ[i].used)
            q = &CJ[i];
    if (!q) {
        refuse_cl(cl, k->seq, "The engine is not answering. Nothing was changed");
        return;
    }
    memset(&q->j, 0, sizeof q->j);
    q->j.kind = XJ_CMD, q->j.cmd = *k, q->cl = cl, q->j.from = cl + 1, q->j.seen = K[cl].seen;
    fd_cmd_prepare(k, blob, nblob, &q->j.prep);         /* a sound or a project is taken out of the message now: the message does not last */
    if (nblob > 0 && nblob <= (int)sizeof q->small) {   /* a name: kept beside the job until the job is done */
        memcpy(q->small, blob, (size_t)nblob);
        q->j.blob = q->small, q->j.nblob = nblob;
    }
    if (!fd_post(&q->j)) {
        fd_cmd_finish(&q->j.prep);
        refuse_cl(cl, k->seq, "The engine is not answering. Nothing was changed");
        return;
    }
    q->used = 1, g_cjn++;
    if (k->op == FC_EXPR && k->a == XS_BEND && k->t >= 0 && k->t < FD_NT)     /* (its places, and the let-go: a half, or b below 0: core/cmd.h) */
        K[cl].bends = k->b < 0 || (k->b == 0 && k->v == 0.5f) ? K[cl].bends & ~(1u << k->t) : K[cl].bends | 1u << k->t;
}
/* A page gone while it held a track's pitch bent (its window shut, its link lost) lets it go: a bend is never left hanging (797). A track after the other */
static unsigned g_unbend;
static void bends_settle(void)
{
    static fd_job j;
    static int out;
    int t;
    if (out && !j.done)
        return;
    for (out = 0, t = 0; t < FD_NT && !(g_unbend >> t & 1); t++) ;
    if (t >= FD_NT)
        return;
    memset(&j, 0, sizeof j);
    j.kind = XJ_CMD;
    j.cmd.op = FC_EXPR, j.cmd.flags = FD_CF_CONT, j.cmd.t = (int16_t)t, j.cmd.c = j.cmd.dv = j.cmd.pad = -1, j.cmd.a = XS_BEND, j.cmd.b = -1, j.cmd.v = 0.5f;
    if (fd_post(&j))
        g_unbend &= ~(1u << t), out = 1;
}
/* A recording that has ended waits to be put away (core/rec.c): its copy is made and stored here, on this thread,
 * and the command that hands it over crosses like any other. One at a time */
static void rec_settle(void)
{
    static fd_job j;
    static int out;
    if (out) {
        if (!j.done)
            return;
        fd_cmd_finish(&j.prep);
        out = 0;
    }
    if (!fd_rec_waiting() && !fd_bake_waiting())
        return;
    memset(&j, 0, sizeof j);
    j.kind = XJ_CMD;
    j.cmd.op = FC_AUDIO_REC, j.cmd.flags = FD_CF_CONT, j.cmd.t = j.cmd.c = 0, j.cmd.dv = j.cmd.pad = -1, j.cmd.a = 3;
    if (fd_bake_waiting())                              /* a pad baked is put away the same way (docs/M0-AUDIT.md 84) */
        j.cmd.op = FC_PAD_BAKE, j.cmd.c = -1, j.cmd.a = 0, j.cmd.b = 2;
    fd_cmd_prepare(&j.cmd, 0, 0, &j.prep);
    if (!fd_post(&j)) {
        fd_cmd_finish(&j.prep);
        return;
    }
    out = 1;
}
/* brings what changed into this thread's copy. Returns 1 when a copy has just come across (its job is in g_sync) */
static int sync_copy(int wait_ms)
{
    if (!g_syncing) {
        memset(&g_sync, 0, sizeof g_sync);
        g_sync.kind = XJ_SYNC, g_sync.into = &g_copy, g_sync.full = !g_have;
        if (!fd_post(&g_sync))
            return 0;
        g_syncing = 1;
    }
    if (!fd_wait(&g_sync, wait_ms))
        return 0;                                       /* still going over, or the audio thread is not coming round: try again next time */
    g_syncing = 0;
    g_copyrev = g_sync.rev, g_copyepoch = g_sync.epoch;
    if (g_sync.full)
        g_have = 1;
    return 1;
}

/* ------------------------------------------------------------------ what the server calls */
static void on_open(int cl)
{
    if (cl < 0 || cl >= MAXC)
        return;
    memset(&K[cl], 0, sizeof K[cl]);
    FORGET[cl].name[0] = 0;
    peaks_forget(cl);
    K[cl].on = 1, K[cl].fresh = 1;
    fd_cross_page_new(cl + 1);
    g_nclients++;
}
/* who listens, told to the tap: any listener, and whether any of them wants the host itself quiet */
static void listen_count(void)
{
    int i, n = 0, quiet = 0;
    for (i = 0; i < MAXC; i++)
        if (K[i].on && K[i].listen)
            n++, quiet |= !K[i].spk;
    fd_listen_set(n, quiet);
}
/* the sound that has gathered, a piece of twenty milliseconds at a time, to each listener that is keeping up. A
 * listener far behind is sent nothing until it has caught up; one not heard from for six seconds is let go, so a
 * page frozen in the background cannot leave the host silent for long. A page in the background that still runs says
 * it once a second from its player's report, which no browser slows (docs/DEVICES-PLAN.md 9.1). */
#define LISTEN_FRAMES 882
static void listen_pump(void)
{
    static uint8_t msg[10 + LISTEN_FRAMES * 4];
    const long now = now_ms();
    static int drops;
    int i, any = 0, gone = 0;
    if (fd_listen_drops() != drops) {                   /* MOVE chosen on the Move: every page stops (docs/M0-AUDIT.md 215) */
        drops = fd_listen_drops();
        for (i = 0; i < MAXC; i++)
            if (K[i].on && K[i].listen)
                K[i].listen = 0, gone = 1, put(i, 141, "", 0);
    }
    for (i = 0; i < MAXC; i++)
        if (K[i].on && K[i].listen) {
            if (now - K[i].heard > 6000)
                K[i].listen = 0, gone = 1;
            else
                any = 1;
        }
    if (gone)
        listen_count();
    while (any && fd_listen_read((int16_t *)(void *)(msg + 10), LISTEN_FRAMES)) {
        const uint16_t fr = LISTEN_FRAMES;
        const uint32_t rate = 44100;
        memcpy(msg + 4, &fr, 2), memcpy(msg + 6, &rate, 4);
        for (i = 0; i < MAXC; i++)
            if (K[i].on && K[i].listen && net_backlog(i) < 48 * 1024) {
                const uint32_t seq = K[i].lseq++;
                memcpy(msg, &seq, 4);
                put(i, 137, msg, (int)sizeof msg);
            }
    }
}
/* a project's file being made a project of its own by the host (5): the page that sent it is told when it is open, before it is sent the project */
static struct { int on, cl, hn; uint8_t head[1 + 1 + 1 + 255 + 1 + 255]; } FW;
static void on_close(int cl)
{
    if (cl >= 0 && cl < MAXC && K[cl].on) {
        const int was = K[cl].listen;
        K[cl].on = 0, K[cl].listen = 0, g_nclients--;
        g_unbend |= K[cl].bends, K[cl].bends = 0;
        peaks_forget(cl);
        if (FW.cl == cl)
            FW.cl = -1;
        if (H.fm1_in)
            H.fm1_in(cl, 0, -1);                        /* (its FM-1, if it had the host's, has gone with it) */
        if (was)
            listen_count();
    }
}
static void file_pump(void)
{
    char why[96] = "";
    int r, result = 0;
    if (!FW.on || !(r = H.file_done(&result, why, (int)sizeof why)))
        return;
    FW.on = 0;
    if (FW.cl < 0 || !K[FW.cl].on)
        return;
    FW.head[1] = (uint8_t)(r == 1 ? result & 255 : 0);
    net_send(FW.cl, FW.head, FW.hn, 0, 0);
    if (r != 1 && why[0])                               /* (none: it is no project, which the page says itself) */
        answer(FW.cl, 0, FD_E_REFUSED, -1, g_copyrev, why);
}
/* What sync_copy has just brought is told to every page. Whoever brings it tells it: what changed is said once by the engine, so a copy brought for a file asked for (4)
 * and told to nobody left every page without that change for good (docs/M0-AUDIT.md 722) */
static void changes_out(void)
{
    char *delta = 0;
    size_t dn = 0;
    int i, all;
    file_pump();                                        /* (between the copy and the sending of it) */
    if (!g_sync.any)
        return;
    all = g_sync.dirty.all;
    if (!all)
        delta = st_delta_text(&g_copy, &g_sync.dirty, g_sync.rev, &dn);      /* (its text is written here, from the copy) */
    for (i = 0; i < MAXC; i++)
        if (K[i].on && !K[i].fresh) {
            if (all)
                whole(i);
            else if (delta)
                put(i, 131, delta, (int)dn);
        }
    free(delta);
}
static void on_message(int cl, const uint8_t *d, int n)
{
    if (cl < 0 || cl >= MAXC || !K[cl].on || n < 1)
        return;
    switch (d[0]) {
    case 1:
        if (n >= 1 + (int)sizeof(fd_cmd)) {
            fd_cmd k;
            memcpy(&k, d + 1, sizeof k);
            send_cmd(cl, &k, n > 1 + (int)sizeof k ? d + 1 + sizeof k : 0, n - 1 - (int)sizeof k);
        }
        break;
    case 2:
        if (n >= 9) {
            int16_t v[4];
            memcpy(v, d + 1, 8);
            K[cl].t = (int16_t)(v[0] < 0 ? 0 : v[0] >= FD_NT ? FD_NT - 1 : v[0]);
            K[cl].c = (int16_t)(v[1] < 0 ? 0 : ((v[1] & 0xff) >= FD_NCA ? FD_NCA - 1 : v[1] & 0xff) | (v[1] & 0x1f00));     /* (the timeline's own clips too, 16 to 79: 573) */     /* (above the clip: which of an ELASTICAT's sounds the outline is of, w_tele) */
            K[cl].wa = v[2], K[cl].wb = v[3];           /* the stretch of the sample's outline it is looking at (a page that sends none: the whole) */
        }
        break;
    case 3:
        whole(cl);
        break;
    case 13:
        if (n >= 5)
            memcpy(&K[cl].seen, d + 1, 4);
        break;
    case 9:
    case 10: {
        static char j[16384];
        char nm[64];
        int k = 0, took = -1;
        uint8_t head[1] = { 139 };
        if (!H.proj)
            break;
        if (d[0] == 10 && n >= 2 && d[1]) {             /* (0 asks for nothing to be done: the list, as 9. It was asked of the host with no place to put it, and the host died: 723) */
            const int nn = n - 2 > 63 ? 63 : n - 2;
            memcpy(nm, d + 2, (size_t)nn), nm[nn] = 0;
            if (d[1] == 4) {                            /* PROJ_FORGET: nothing yet, the same again with 128 does it */
                snprintf(FORGET[cl].name, sizeof FORGET[cl].name, "%s", nm), FORGET[cl].until = now_ms() + 600000;
                took = 2;
            } else if (d[1] == 132) {
                const int sure = nm[0] && !strcmp(FORGET[cl].name, nm) && now_ms() < FORGET[cl].until;
                took = sure ? H.proj(4, nm, 0, 0) : 3;
                if (took != 0)                          /* (busy: it may be confirmed again) */
                    FORGET[cl].name[0] = 0;
            } else
                took = H.proj(d[1], nm, 0, 0);
        }
        k = H.proj(0, 0, j, (int)sizeof j - 16);
        if (k > 1 && took >= 0)                         /* (the list's own closing brace: whether this ask was taken, before it) */
            k += snprintf(j + k - 1, 16, ",\"took\":%d}", took) - 1;
        net_send(cl, head, 1, (const uint8_t *)j, k);
        break;
    }
    case 8: {
        int i, m = n > 1 ? d[1] : 0;
        const int past = 2 + m * 6, st = past < n ? (int8_t)d[past] : -1;      /* (the strip is after all it says it sent, not only those kept) */
        m = m > FD_TELE_FX ? FD_TELE_FX : m;
        for (i = 0; i < m && 2 + i * 6 + 6 <= n; i++) {
            int16_t s;
            int32_t z;
            memcpy(&s, d + 2 + i * 6, 2), memcpy(&z, d + 4 + i * 6, 4);
            K[cl].fxs[i] = s, K[cl].fxn[i] = z;
        }
        K[cl].nfx = i;
        K[cl].fxt = st >= FD_PT_STRIP(0) && st <= FD_PT_STRIP(2) ? st : -1;      /* (after them, a strip chosen in the page: its pictures and its locked values are its, 240) */
        break;
    }
    case 7:
        if (H.leave)
            H.leave();
        break;
    case 12: {                                          /* these clips' peaks, please */
        int i;
        for (i = 1; i + 1 < n; i += 2)
            if (d[i] < FD_NT && d[i + 1] < FD_NCA)
                PKW[cl][d[i]][d[i + 1] / 8] |= (uint8_t)(1u << (d[i + 1] % 8));
        break;
    }
    case 11:
        if (H.fm1_in)
            H.fm1_in(cl, d + 1, n - 1);
        break;
    case 6:
        if (n >= 3) {
            const int on = d[1] != 0, spk = d[2] != 0, changed = on != K[cl].listen || spk != K[cl].spk;
            if (on && !K[cl].listen)
                K[cl].lseq = 0;
            K[cl].listen = on, K[cl].spk = spk, K[cl].heard = now_ms();
            if (on && n >= 4 && d[3])
                fd_listen_click();
            if (changed)
                listen_count();
        }
        break;
    case 4: {
        uint8_t head[66] = { 134 };
        const int wn = n - 1 > 63 ? 63 : n - 1;
        char *text = 0;
        size_t tn = 0;
        head[1] = (uint8_t)wn;
        memcpy(head + 2, d + 1, (size_t)wn);
        reap(100);                                      /* what this client has just sent is in the file it asks for */
        if (sync_copy(300))
            changes_out();
        if (g_have && (text = st_to_text(&g_copy, &tn)))
            net_send(cl, head, 2 + wn, (const uint8_t *)text, (int)tn);
        else
            answer(cl, 0, FD_E_NOT_ANSWERING, -1, g_copyrev, "The engine is not answering. The project could not be read");     /* seq 0: it answers no command (a page gives none the id 0: 489) */
        free(text);
        break;
    }
    case 5: {
        const int wn = n > 1 ? d[1] : 0, nn = n > 2 + wn ? d[2 + wn] : 0, at = 3 + wn + nn;
        const fd_cmd k = { FC_PROJECT_LOAD, FD_CF_CONT, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        uint8_t head[1 + 1 + 1 + 255 + 1 + 255];
        static fd_job lj;                               /* one project opened at a time: this thread waits for it */
        int ok = 0, hn = 0;
        if (at > n)
            break;
        reap(100);
        if (H.file && !(wn == 4 && !memcmp(d + 2, "open", 4))) {        /* ("open": in the open one's place, as the checks on the Move put back what they found) */
            char file[256];
            memcpy(file, d + 3 + wn, (size_t)nn), file[nn] = 0;
            head[hn++] = 135, head[hn++] = 0;
            memcpy(head + hn, d + 1, (size_t)(1 + wn)), hn += 1 + wn;
            memcpy(head + hn, d + 2 + wn, (size_t)(1 + nn)), hn += 1 + nn;
            if (FW.on || !H.file(file, (const char *)d + at, n - at, cl + 1)) {
                net_send(cl, head, hn, 0, 0);
                answer(cl, 0, FD_E_REFUSED, -1, g_copyrev, "The Move is busy with a project. Try again in a moment");
                break;
            }
            FW.on = 1, FW.cl = cl, FW.hn = hn, memcpy(FW.head, head, (size_t)hn);
            break;
        }
        memset(&lj, 0, sizeof lj);
        lj.kind = XJ_CMD, lj.cmd = k, lj.from = cl + 1;
        fd_cmd_prepare(&k, d + at, n - at, &lj.prep);   /* the text is parsed here, into a project of its own */
        ok = fd_post(&lj) && fd_wait(&lj, 3000) && lj.ok;
        if (lj.done || !ok)
            fd_cmd_finish(&lj.prep);                    /* (a job still out there keeps what it was given: better a megabyte lost than freed under it) */
        head[hn++] = 135, head[hn++] = (uint8_t)(ok ? lj.reply.result & 255 : 0);      /* 1 opened, and the bits of core/cmd.def's PROJECT_LOAD */
        memcpy(head + hn, d + 1, (size_t)(1 + wn)), hn += 1 + wn;
        memcpy(head + hn, d + 2 + wn, (size_t)(1 + nn)), hn += 1 + nn;
        net_send(cl, head, hn, 0, 0);
        break;
    }
    default:
        break;
    }
}
/* a message longer than the server takes, let go as it came (725): a command is answered by its seq, a project's file by 135 with 0, and the page stays */
static void on_toobig(int cl, const uint8_t *d, int n)
{
    static const char WHY[] = "That is too long to send at once: four minutes of sound at the most";
    if (cl < 0 || cl >= MAXC || !K[cl].on || n < 1)
        return;
    if (d[0] == 1 && n >= 1 + 8) {
        uint32_t seq;
        memcpy(&seq, d + 5, 4);
        answer(cl, seq, FD_E_REFUSED, -1, g_copyrev, WHY);
    } else if (d[0] == 5) {
        const uint8_t no[4] = { 135, 0, 0, 0 };         /* (not opened; its word and name are not kept) */
        net_send(cl, no, 4, 0, 0);
        answer(cl, 0, FD_E_REFUSED, -1, g_copyrev, "That project's file is too large to send");
    }
}
__attribute__((weak)) int fd_host_faults(void) { return 0; }     /* a host that counts them supplies its own (tools/host.c) */
__attribute__((weak)) unsigned fd_host_worst(void) { return 0; }
static int on_about(char *out, int cap)
{
    uint32_t tapped, lost;
    int on, quiet, i, n = 0;
    fd_listen_stats(&tapped, &lost, &on, &quiet);
    for (i = 0; i < MAXC; i++)
        n += K[i].on && K[i].listen;
    /* waiting: a device's memory has not reached the audio thread yet. listen: pages hearing the host; quiet: the host silent for them;
     * heard and unheard: blocks of sound handed to them, and blocks they were too far behind to be handed */
    return snprintf(out, (size_t)cap, "{\"feverdream\":1,\"version\":\"%s\",\"commit\":\"%s\",\"proto\":%d,\"host\":\"%s\",\"faults\":%d,\"worst_us\":%u,\"waiting\":%d,\"states\":%d,\"listen\":%d,\"quiet\":%d,\"heard\":%u,\"unheard\":%u}\n",
                    fd_version(), fd_commit(), PROTO, H.name, fd_host_faults(), fd_host_worst(), x_waiting() | d_waiting(), x_states() + d_states(), n, on && quiet, tapped, lost);
}

/* thirty times a second: what changed to everyone, then what moves to each */
static void tick(void)
{
    static uint8_t buf[MAXC][65536];                    /* a client's telemetry: about 7 KB each, 10 with four MONITORs, 7 more for WAVES' picture, and the effects' (8) */
    static fd_job tj[MAXC];
    int i, last = -1;
    reap(0);
    if (H.midi) {                                       /* a track's notes for a device of a page's computer (MIDI To): to every page, at once; each page holds them a moment so the network's wobble does not show */
        uint8_t m[64][4], msg[1 + 64 * 4];
        int n, k2, any = 0;
        for (k2 = 0; k2 < MAXC; k2++)
            any |= K[k2].on && !K[k2].fresh;
        while ((n = H.midi(m, 64, any)) > 0)
            for (k2 = 0; k2 < MAXC; k2++)
                if (K[k2].on && !K[k2].fresh)
                    memcpy(msg, m, (size_t)n * 4), put(k2, 138, msg, n * 4);
    }
    if (sync_copy(g_have ? 20 : 250))
        changes_out();
    else
        file_pump();
    for (i = 0; i < MAXC; i++)
        if (K[i].on && K[i].fresh && g_have) {
            K[i].fresh = 0;
            hello(i);
            whole(i);
        }
    for (i = 0; i < MAXC; i++)                          /* a job the sound's thread came to too late to be sent, or whose client has gone: its pictures will not be worked out */
        if (tj[i].out && tj[i].done)
            fd_cross_pics_done(&tj[i]);
    for (i = 0; i < MAXC; i++)                          /* what moves: a job a client, all handed over, then waited for together */
        if (K[i].on && !K[i].fresh && net_backlog(i) < SLOW && (tj[i].done || !tj[i].out)) {
            memset(&tj[i], 0, sizeof tj[i]);
            tj[i].kind = XJ_TELE, tj[i].t = K[i].t, tj[i].c = K[i].c, tj[i].wa = K[i].wa, tj[i].wb = K[i].wb, tj[i].load = H.load ? H.load() : -1, tj[i].out = buf[i], tj[i].cap = (int)sizeof buf[i];
            tj[i].fxt = K[i].fxt, tj[i].nfx = K[i].nfx, memcpy(tj[i].fxs, K[i].fxs, sizeof tj[i].fxs), memcpy(tj[i].fxn, K[i].fxn, sizeof tj[i].fxn);
            if (fd_post(&tj[i]))
                last = i;
            else
                tj[i].out = 0;
        }
    if (last >= 0 && fd_wait(&tj[last], 20))
        for (i = 0; i < MAXC; i++)
            if (tj[i].out && tj[i].done && tj[i].held) {        /* the effects' pictures: worked out here, in this thread, never in the sound's (core/cross.h) */
                x_view_asker(1);
                if (K[i].on && tj[i].n > 0) {
                    const int safe = d_trash_hold();    /* (and nothing put by is freed meanwhile, whatever else goes wrong; not to be had: no pictures this time) */
                    tj[i].n += w_tele_fx(K[i].fxt >= FD_PT_STRIP(0) ? K[i].fxt : tj[i].t, safe ? tj[i].nfx : 0, tj[i].fxs, tj[i].fxn, tj[i].out + tj[i].n, tj[i].cap - tj[i].n);
                    if (safe)
                        d_trash_release();
                }
                fd_cross_pics_done(&tj[i]);
            }
    if (last >= 0 && tj[last].done)
        for (i = 0; i < MAXC; i++)
            if (K[i].on && tj[i].out && tj[i].done && tj[i].n) {
                if (tj[i].n + (int)sizeof tj[i].rtl <= tj[i].cap)       /* notes being recorded onto the timeline, last of all (721) */
                    memcpy(buf[i] + tj[i].n, tj[i].rtl, sizeof tj[i].rtl), tj[i].n += (int)sizeof tj[i].rtl;
                net_send(i, buf[i], tj[i].n, 0, 0);
                tj[i].n = 0;
            }
}

static long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static void *run(void *arg)
{
    long next = now_ms();
    (void)arg;
#ifdef __linux__
    {   /* on the Move the sound has core 3 to itself: this thread stays on the other three */
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(0, &set), CPU_SET(1, &set), CPU_SET(2, &set);
        sched_setaffinity(0, sizeof set, &set);
        pthread_setname_np(pthread_self(), "fd-serve");
    }
#endif
    while (g_run) {
        const long now = now_ms();
        if (now >= next) {
            tick();
            next = now + TICK_MS;
        }
        file_pump();
        net_poll((int)(next - now_ms() > 0 ? (next - now_ms() > 5 ? 5 : next - now_ms()) : 0));       /* never long asleep: refusals go back promptly */
        reap(0);
        if (H.fm1_out) {                                /* what the host has for a page's FM-1: on its way at once, not with the tick */
            static uint8_t fb[16384];
            int cl, k;
            while ((k = H.fm1_out(&cl, fb, (int)sizeof fb)) > 0)
                if (cl >= 0 && cl < MAXC && K[cl].on)
                    put(cl, 140, fb, k);
        }
        listen_pump();
        peaks_pump();
        x_provide();                                    /* a large effect's memory, made ready here for the audio thread to take: never made there */
        rec_settle();
        bends_settle();
        if (H.idle)
            H.idle(g_have ? &g_copy : 0, g_copyrev);
    }
    net_stop();
    return 0;
}

/* GET /sound/T/S: the file behind the sound in place S of track T, for a client that is bundling the project. Only a
 * sound the project names, only a file that this host can find for it, and only if it is a WAV file by its name and
 * by its first bytes: a project cannot be made to hand out any other file. */
/* GET /lib/P/folders and GET /libfile/P/folders/name (docs/M0-AUDIT.md 58): place P of the host's two sample
 * libraries (0, 1) or of the Move's own kits (2: listed, and one read as a kit by GET /lib/kit/2/folder/name; its
 * file is never handed out as it is), the rest of the path with its %XX undone. The listing of a folder; and a sound file itself, for a page to
 * play before it is loaded. so_lib_path keeps both inside the place. */
static int lib_ask(const char *path, const char *lead, int *place, char *rel, int cap)
{
    const size_t ln = strlen(lead);
    const char *p = path + ln;
    int n = 0;
    if (strncmp(path, lead, ln) || p[0] < '0' || p[0] > '4' || (p[1] != '/' && p[1] != 0))
        return 0;
    *place = p[0] - '0';
    for (p += p[1] ? 2 : 1; *p && n < cap - 1; p++) {
        if (*p == '%') {
            unsigned v;
            if (!isxdigit((unsigned char)p[1]) || !isxdigit((unsigned char)p[2]) || sscanf(p + 1, "%2x", &v) != 1 || v < 32)
                return 0;
            rel[n++] = (char)v, p += 2;
        } else
            rel[n++] = *p;
    }
    while (n > 0 && rel[n - 1] == '/')
        n--;
    rel[n] = 0;
    return *p == 0;
}
/* an instrument's own file, or a recording of the kind only an instrument names: handed out so that a page whose engine
 * is in the browser can put the instrument together there */
static int lib_inst_part(const char *rel)
{
    const char *dot = strrchr(rel, '.');
    return mu_is_file(rel) || (dot && (!strcasecmp(dot, ".flac") || !strcasecmp(dot, ".ogg")));
}
static char *on_made(const char *path)
{
    char rel[900];
    int place;
    if (!strcmp(path, "/report"))                       /* the newest SAVE REPORT made on the Move, for the page to hand over (docs/DEVICES-PLAN.md 8) */
        return st_report_newest();
    if (!strncmp(path, "/lib/kit/", 9)) {               /* one of the Move's own kits, as a kit of this engine's (docs/M0-AUDIT.md 64) */
        char name[40];
        return lib_ask(path, "/lib/kit/", &place, rel, (int)sizeof rel) && place == 2 ? so_movekit_read(rel, name, (int)sizeof name, 0, 0) : 0;
    }
    if (!strncmp(path, "/lib/inst/", 10))               /* MULTI's instruments (docs/M0-AUDIT.md 101): your own library (0) and the Multisampler module's (3) */
        return lib_ask(path, "/lib/inst/", &place, rel, (int)sizeof rel) && (place == 0 || place == 3) ? so_lib_list2(place, rel, 1) : 0;
    return lib_ask(path, "/lib/", &place, rel, (int)sizeof rel) && (place < 3 || place == 4) ? so_lib_list(place, rel) : 0;      /* (4: the projects' kept sounds, docs/M0-AUDIT.md 119) */
}
/* POST /libmk/0/folders/name: a folder made. POST /libmv/0/folders/name with the new name as the body: that folder or
 * sound renamed where it lies. POST /libput/0/folders/name.wav with a WAV file as the body: put there. Only place 0,
 * the person's own samples (docs/M0-AUDIT.md 88); nothing is written over, and nothing is taken away. */
static int on_post(const char *path, const uint8_t *body, size_t n, char *out, int cap)
{
    char rel[900], nm[128];
    int place = -1, did = 0;
    const char *lead = !strncmp(path, "/libmk/", 7) ? "/libmk/" : !strncmp(path, "/libmv/", 7) ? "/libmv/" : !strncmp(path, "/libput/", 8) ? "/libput/" : 0;
    if (!lead)
        return 0;
    if (!lib_ask(path, lead, &place, rel, (int)sizeof rel) || place != 0 || !rel[0]) {
        snprintf(out, (size_t)cap, "Only your own samples can be written to\n");
        return 400;
    }
    if (lead[4] == 'm' && lead[5] == 'k')
        did = so_lib_mkdir(rel);
    else if (lead[4] == 'm') {
        if (n < 1 || n >= sizeof nm || memchr(body, 0, n)) {
            snprintf(out, (size_t)cap, "That is not a name\n");
            return 400;
        }
        memcpy(nm, body, n), nm[n] = 0;
        did = so_lib_rename(rel, nm);
    } else
        did = so_lib_put(rel, body, n);
    snprintf(out, (size_t)cap, "%s\n", did > 0 ? "done" : did < 0 ? "There is one of that name already" : "That could not be done: the name, or the place, is not one that can be written");
    return did > 0 ? 200 : did < 0 ? 409 : 400;
}
static int on_file(const char *path, char *out, int cap)
{
    int t = -1, s = -1;
    uint8_t h[12];
    const char *dot;
    FILE *f;
    if (!strncmp(path, "/libfile/", 9)) {
        char rel[900];
        struct stat st;
        return lib_ask(path, "/libfile/", &t, rel, (int)sizeof rel) && (so_lib_sound(rel) || lib_inst_part(rel)) && so_lib_path(t, rel, out, cap) && stat(out, &st) == 0 && S_ISREG(st.st_mode);
    }
    if (!g_have || sscanf(path, "/sound/%d/%d", &t, &s) != 2 || t < 0 || t >= FD_NT || s < 0 || s >= FD_NSLOT)
        return 0;
    if (!fd_host_file(g_copy.t[t].slot[s].path, out, cap) || !(dot = strrchr(out, '.')) || !so_lib_sound(dot))
        return 0;
    if (!(f = fopen(out, "rb")))
        return 0;
    t = fread(h, 1, 12, f) == 12 && ((!memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4)) || (!memcmp(h, "FORM", 4) && !memcmp(h + 8, "AIF", 3)));     /* (an AIFF too: a render and a zip missed it, 579) */
    fclose(f);
    return t;
}

int serve_start(const serve_host *h, const char *addr, int port, const char *www)
{
    static const net_cb cb = { on_open, on_message, on_close, on_about, on_file, on_made, on_post, on_toobig };
    H = *h;
    g_launch = (unsigned)time(0) * 1000u + (unsigned)getpid() % 1000u;
    if (!net_start(addr, port, www, &cb))
        return 0;
    g_run = 1;
    if (pthread_create(&g_thread, 0, run, 0) != 0) {
        g_run = 0;
        net_stop();
        return 0;
    }
    return 1;
}
void serve_stop(void)
{
    if (!g_run)
        return;
    g_run = 0;
    pthread_join(g_thread, 0);
}
int serve_clients(void) { return g_nclients; }
