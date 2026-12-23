/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The app: the core's parts tied together and kept apart across the two threads (docs/ARCHITECTURE.md 3).
 * For now one mutex with priority inheritance; see core.h. Files are only ever touched outside it. */
#include <dirent.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cmd.h"
#include "cross.h"
#include "ctl.h"
#include "fd.h"
#include "fm1.h"
#include "multi.h"

#define RING 1024u
typedef struct { uint8_t p[RING][4]; volatile uint32_t head, tail; } ring_t;
static ring_t g_in, g_led;
static pthread_mutex_t g_mu;
/* what each light was last sent: a colour of the surface's own palette (0..127), or 0x1000000 + an exact colour as
 * red, green and blue (led_rgb) */
static uint32_t g_lnote[128], g_lcc[128];
static fd_project g_shadow;
static gfx g_scr;
static uint8_t g_prev[1024];
static int g_have_prev;

static int ring_push(ring_t *r, const uint8_t p[4])
{
    const uint32_t h = r->head, n = (h + 1) % RING;
    if (n == __atomic_load_n(&r->tail, __ATOMIC_ACQUIRE))
        return 0;
    memcpy(r->p[h], p, 4);
    __atomic_store_n(&r->head, n, __ATOMIC_RELEASE);
    return 1;
}

static int ring_pop(ring_t *r, uint8_t p[4])
{
    const uint32_t t = r->tail;
    if (t == __atomic_load_n(&r->head, __ATOMIC_ACQUIRE))
        return 0;
    memcpy(p, r->p[t], 4);
    __atomic_store_n(&r->tail, (t + 1) % RING, __ATOMIC_RELEASE);
    return 1;
}

static void lk_take(void);
static void lk_give(void);
/* the lock, taken and given back: by the control thread, a hold of the lock meter's "other" kind unless it is inside one
 * already timed (below, docs/M0-AUDIT.md 482). Never the audio thread's way to it */
void app_lock(void) { pthread_mutex_lock(&g_mu); lk_take(); }
void app_unlock(void) { lk_give(); pthread_mutex_unlock(&g_mu); }

void led_reset(void)
{
    memset(g_lnote, 0xFF, sizeof g_lnote);
    memset(g_lcc, 0xFF, sizeof g_lcc);
}

void led_send(int is_cc, int n, int colour)
{
    uint32_t *cache = is_cc ? g_lcc : g_lnote;
    const uint8_t p[4] = { (uint8_t)(is_cc ? 0x0B : 0x09), (uint8_t)(is_cc ? 0xB0 : 0x90), (uint8_t)n, (uint8_t)colour };
    if (n < 0 || n > 127 || cache[n] == (uint8_t)colour)
        return;
    if (ring_push(&g_led, p))
        cache[n] = (uint8_t)colour;
}
/* An exact colour for a light, each of red, green and blue 0..255, where the palette's nearest is not near enough: a
 * pad at rest a third as bright as when it sounds (docs/M0-AUDIT.md 48). The surface's own message for it,
 * F0 00 21 1D 01 01 3B <0 a note's light, 0x10 a controller's> <number> <red, green and blue, each its low seven bits
 * then its high bit> F7, as RemoteFM1 for Move sends it: sixteen bytes, six packets. Queued whole or not at all, and
 * asked for again at the next frame if there was no room */
void led_rgb(int is_cc, int n, int r, int g, int b)
{
    uint32_t *cache = is_cc ? g_lcc : g_lnote;
    const uint32_t v = 0x1000000u | (uint32_t)(r & 255) << 16 | (uint32_t)(g & 255) << 8 | (uint32_t)(b & 255);
    const uint8_t s[16] = { 0xF0, 0x00, 0x21, 0x1D, 0x01, 0x01, 0x3B, (uint8_t)(is_cc ? 0x10 : 0x00), (uint8_t)n, (uint8_t)(r & 0x7F), (uint8_t)((r & 255) >> 7),
                            (uint8_t)(g & 0x7F), (uint8_t)((g & 255) >> 7), (uint8_t)(b & 0x7F), (uint8_t)((b & 255) >> 7), 0xF7 };
    const uint32_t room = (__atomic_load_n(&g_led.tail, __ATOMIC_ACQUIRE) + RING - g_led.head - 1u) % RING;
    int i;
    if (n < 0 || n > 127 || cache[n] == v || room < 6u)
        return;
    for (i = 0; i < 5; i++) {
        const uint8_t p[4] = { 0x04, s[i * 3], s[i * 3 + 1], s[i * 3 + 2] };
        ring_push(&g_led, p);
    }
    {
        const uint8_t p[4] = { 0x05, 0xF7, 0, 0 };
        ring_push(&g_led, p);
    }
    cache[n] = v;
}

int fd_led(int is_cc, int n) { return (int)(is_cc ? g_lcc[n & 127] : g_lnote[n & 127]); }

static int load_slot(int t, int s)                      /* 0: its file could not be read */
{
    char path[160];
    int zones;
    app_lock();
    memcpy(path, P.t[t].slot[s].path, sizeof path);
    zones = P.t[t].type == TY_SYNTH && P.t[t].engine == EN_ZONES;
    app_unlock();
    if ((s == 0 && mu_is_file(path)) || zones)          /* a MULTI's instrument is named there, or a ZONES track's zones' sounds: multi.c reads them */
        return 1;
    if (!path[0] && (P.t[t].type == TY_KIT || P.t[t].type == TY_EMPTY || P.t[t].type == TY_SYNTH)) {       /* (a synth track names a sound only for an ELASTICAT: docs/M0-AUDIT.md 103) */            /* a kit's pad that holds nothing: no sound, and nothing missing */
        d_sample_none(t, s);
        return 1;
    }
    if (!strncmp(path, "builtin:", 8)) {                /* one of the built-in sounds, by its number */
        d_sample_builtin(t, s, atoi(path + 8));
        return 1;
    }
    if (!d_sample_load(t, s, path)) {                   /* a file that is gone: the pad's own sound instead .. */
        d_sample_builtin(t, s, P.t[t].type == TY_KIT ? s & 15 : 16);
        app_lock();                                     /* .. and the project goes on naming the missing one, and says it is missing */
        memcpy(P.t[t].slot[s].path, path, sizeof path);
        d_sample_missing(t, s, path[0] && P.t[t].slot[s].src == SRC_SAMPLE);
        app_unlock();
        return 0;
    }
    return 1;
}

/* The Move's own controls change the project by commands, as a page does (docs/M0-AUDIT.md 33). ctl.c sends them
 * from inside fd_ui_step, which holds the lock the sound is made under, so the change is made at once and nothing
 * else is changing the project meanwhile. What a command leaves to be let go of waits until the lock is given back:
 * memory is never freed, nor a file touched, while the sound waits.
 *
 * Nor is a sound copied, made anew or written to its file while it waits (docs/M0-AUDIT.md 159: NORMALIZE of a
 * minute of sound kept the blocks waiting 125 ms on a desk computer, forty blocks and more). A command whose
 * preparing does such work (fd_cmd_heavy) is prepared with the lock given back, and the sound goes on meanwhile. The
 * project still stands as the controls left it: a page's commands, which the sound's thread applies between two
 * blocks, wait until this one has been (fd_cross_hold). */
int d_trash_hold(void);                                 /* core/dsp.c: while held, nothing an effect or a sound gave back is freed */
void d_trash_release(void);
static void pics_wait(void)                             /* with the lock not held: until no page's pictures are being worked out (a third of a second at the most: core/cross.c) */
{
    const struct timespec nap = { 0, 100000 };
    int i;
    for (i = 0; i < 10000 && fd_cross_pics(); i++)
        nanosleep(&nap, 0);
}
/* The lock, taken to apply a command that did not come through fd_ctl_cmd: not while those pictures are worked out */
static void cmd_lock(void)
{
    app_lock();
    while (fd_cross_pics()) {
        fd_cross_hold(1);
        app_unlock();
        pics_wait();
        app_lock();
        fd_cross_hold(-1);
    }
}
/* The lock meter (docs/M0-AUDIT.md 482): how long the control thread holds g_mu, in four kinds (fd_ui_step's, fd_frame's,
 * fd_fm1's, and every other taking: app_lock's), each hold timed with CLOCK_MONOTONIC from its taking to its giving back. A hold given back in the middle (a heavy command, a page's
 * pictures) is two holds. Kept: the longest of each kind in the current second, the last whole second's, and the
 * longest since launch; and the audio blocks that came late, a second at a time, from the host's own count (the audio
 * thread does nothing for this but count them, as it did). All of it is the control thread's: nothing here is
 * touched by another */
enum { LKM_STEP, LKM_DRAW, LKM_FM1, LKM_OTHER, LKM_N };
static unsigned g_lk_now[LKM_N], g_lk_last[LKM_N], g_lk_max[LKM_N];
static unsigned g_lk_late_total, g_lk_late_seen, g_lk_late_last;
static uint32_t g_lk_sec;
static int g_lk_kind = -1;
static uint64_t g_lk_t0;
static unsigned g_lk_wait_us;                           /* for the checks: the next screen drawn holds the lock this much longer */
static char g_lk_logged[2][128];
static uint32_t g_lk_log_at;
static int g_lk_log_started;
static pthread_t g_lk_ctl;                              /* the control thread: the one fd_init runs on */
static int g_lk_ctl_set, g_lk_nest;                     /* .. and how deep app_lock is taken again inside a hold already timed */
static uint64_t lk_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}
static void lk_begin(int kind) { g_lk_kind = kind, g_lk_t0 = lk_us(); }       /* just after the lock is taken */
static int lk_end(void)                                 /* just before it is given back: the kind that was timed, or -1 */
{
    const int k = g_lk_kind;
    if (k >= 0) {
        const uint64_t d = lk_us() - g_lk_t0;
        const unsigned us = d > 0xFFFFFFFFu ? 0xFFFFFFFFu : (unsigned)d;
        if (us > g_lk_now[k])
            g_lk_now[k] = us;
        if (us > g_lk_max[k])
            g_lk_max[k] = us;
        g_lk_kind = -1;
    }
    return k;
}
static void lk_second(uint32_t now_ms)                  /* at each fd_ui_step, before its hold: a second that has ended becomes the last whole second */
{
    const uint32_t sec = now_ms / 1000u;
    if (sec == g_lk_sec)
        return;
    memcpy(g_lk_last, g_lk_now, sizeof g_lk_last), memset(g_lk_now, 0, sizeof g_lk_now);
    g_lk_late_last = g_lk_late_total - g_lk_late_seen, g_lk_late_seen = g_lk_late_total;
    g_lk_sec = sec;
}
static int lk_mine(void) { return g_lk_ctl_set && pthread_equal(pthread_self(), g_lk_ctl); }
static void lk_take(void)                               /* app_lock, the lock just taken */
{
    if (!lk_mine())
        return;
    if (g_lk_kind >= 0)
        g_lk_nest++;
    else
        lk_begin(LKM_OTHER);
}
static void lk_give(void)                               /* app_unlock, the lock about to be given back */
{
    if (!lk_mine())
        return;
    if (g_lk_nest)
        g_lk_nest--;
    else
        lk_end();
}
void fd_lock_late(unsigned total) { g_lk_late_total = total; }
void fd_lock_lines(char *lock, int lcap, char *lockmax, int mcap)
{
    if (lock && lcap > 0)
        snprintf(lock, (size_t)lcap, "lock step=%u draw=%u fm1=%u other=%u late=%u", g_lk_last[LKM_STEP], g_lk_last[LKM_DRAW], g_lk_last[LKM_FM1], g_lk_last[LKM_OTHER], g_lk_late_last);
    if (lockmax && mcap > 0)
        snprintf(lockmax, (size_t)mcap, "lockmax step=%u draw=%u fm1=%u other=%u", g_lk_max[LKM_STEP], g_lk_max[LKM_DRAW], g_lk_max[LKM_FM1], g_lk_max[LKM_OTHER]);
}
void fd_test_draw_wait(unsigned us) { g_lk_wait_us = us; }
static void lk_log(uint32_t now_ms)                     /* once a minute, outside the lock: the two lines, when any value changed since they were last written */
{
    char l[2][128];
    if (!g_lk_log_started)
        g_lk_log_started = 1, g_lk_log_at = now_ms;
    if (now_ms - g_lk_log_at < 60000u)
        return;
    g_lk_log_at = now_ms;
    fd_lock_lines(l[0], sizeof l[0], l[1], sizeof l[1]);
    if (!strcmp(l[0], g_lk_logged[0]) && !strcmp(l[1], g_lk_logged[1]))
        return;
    memcpy(g_lk_logged, l, sizeof l);
    fd_host_log(l[0]);
    fd_host_log(l[1]);
}
#define NDONE 8
static fd_prep g_done[NDONE];
static int g_ndone;
static int g_in_step;                                   /* fd_ui_step holds the lock, once */
int fd_ctl_cmd(const fd_cmd *k, const void *blob, int nblob, fd_reply *r)
{
    fd_prep p;
    int ok;
    const int heavy = fd_cmd_heavy(k);
    if (g_in_step && (heavy || (fd_cross_pics() && !fd_cmd_plays(k)))) {     /* (a note, the clock, a value turned: at once, they change no device) */
        const int kind = lk_end();                      /* (the lock given back: the hold timed so far is one hold) */
        fd_cross_hold(1);
        pthread_mutex_unlock(&g_mu);
        if (heavy)
            fd_cmd_prepare(k, blob, nblob, &p);
        pics_wait();                                    /* (.. and a page's pictures, being worked out from the devices as they stand, are done first: core/cross.h) */
        pthread_mutex_lock(&g_mu);
        if (kind >= 0)
            lk_begin(kind);
        fd_cross_hold(-1);
        if (!heavy)
            fd_cmd_prepare(k, blob, nblob, &p);
    } else
        fd_cmd_prepare(k, blob, nblob, &p);
    ok = fd_cmd_apply2(k, blob, nblob, &p, r);
    if (p.names || p.proj || p.pcm || p.nlp || p.nbr) {
        if (g_ndone < NDONE)
            g_done[g_ndone++] = p;
        else
            fd_cmd_finish(&p);
    }
    return ok;
}
static void load_track(int t)
{
    int s;
    for (s = 0; s < FD_NSLOT; s++)                      /* a kit's pads and their further layers (a place that is nobody's names nothing, and is given no sound) */
        if (s < FD_NPAD || P.t[t].type == TY_KIT)
            load_slot(t, s);
}
/* one place's sound is to be read again (a preset was put on a pad): a bit a place, set where the sound is made and
 * taken by the control thread at its next step */
static uint64_t g_want[FD_NT];
static uint64_t g_reading[FD_NT];                       /* asked for and not read yet: AUDIO_LAY waits for it (565) */
int fd_host_slot_waiting(int t, int slot) { return (int)((__atomic_load_n(&g_want[t & (FD_NT - 1)], __ATOMIC_ACQUIRE) | __atomic_load_n(&g_reading[t & (FD_NT - 1)], __ATOMIC_ACQUIRE)) >> (slot & (FD_NSLOT - 1)) & 1); }
void fd_host_slot_sound(int t, int slot) { __atomic_fetch_or(&g_want[t & (FD_NT - 1)], (uint64_t)1 << (slot & (FD_NSLOT - 1)), __ATOMIC_RELEASE); }

/* A command replaced the whole project (cmd.h). It runs under the lock, where no file may be read: the tracks start
 * from rest now, and the control thread puts a sound on every pad at its next step. */
static volatile int g_reload;
void fd_host_sounds(void)
{
    int t;
    for (t = 0; t < FD_NT; t++)
        Q.tr[t].clip = -1, Q.tr[t].queued = -1;
    q_sx_home();                                        /* (the strips: the project's chosen clips, review 7) */
    g_reload = 1;
}

void fd_host_track_sounds(int t) { C.load_all = t + 1; }   /* a kit was put on a track: the control thread reads its pads' sounds at its next step */

/* MULTI's instruments are read, and its voices fed from the disk, by a thread of their own where the host starts one
 * (the Move); else by the control thread at each step (the simulator, where a check must find the same thing each time) */
static int g_mu_thread;
static void *mu_main(void *arg)
{
    (void)arg;
    for (;;)
        if (!mu_service()) {
            const struct timespec ts = { 0, 3000000 };
            nanosleep(&ts, 0);
        }
    return 0;
}
void fd_multi_thread(void)
{
    pthread_t th;
    if (!g_mu_thread && pthread_create(&th, 0, mu_main, 0) == 0)
        g_mu_thread = 1, pthread_detach(th);
}
static int g_more_kept = -1;                            /* .. and its further settings (docs/M0-AUDIT.md 99) */
static int g_pads_kept = -1;                            /* .. and how the pads answer the hand, as kept */
static int g_speech_kept = -1;                          /* the speech mode as the host's settings file has it; -1: not kept yet */
void fd_init(const char *data_dir)
{
    pthread_mutexattr_t a;
    int t;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT);
    /* The same thread may take it again. A command is applied under the lock (plat/net/serve.c), and some commands
     * call what takes the lock for itself (a sound put into a pad: d_sample_set, d_sample_builtin). With a plain
     * mutex that second taking never returned, and the audio thread waited on it for ever: found on the Move on
     * 29 November 2026, the first time a sound was sent up from a page. */
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&g_mu, &a);
    g_lk_ctl = pthread_self(), g_lk_ctl_set = 1;      /* (the lock meter: the control thread is the one that starts the app) */
    st_set_dir(data_dir);
    if (data_dir && data_dir[0]) {                      /* devices from outside: every library in the data folder's devices/, before the project is read */
        char dir[400];
        snprintf(dir, sizeof dir, "%s/devices", data_dir);
        fd_devices_load(dir, fd_host_log);
    }
    m_project_init(&P);
    if (st_load(&g_shadow)) {
        P = g_shadow;
        if (st_loaded_from() == 0)                      /* its own file, read whole: kept as it is now, before anything is saved over it (docs/M0-AUDIT.md 607) */
            st_project_keep_opened();
    }
    {   /* How the host speaks is its own setting. Until it has been kept once, it is what the project's file says, as it
         * always was, and that is kept at the first step: so a person's mode comes across from before this */
        const int mode = st_setting_speech();
        if (mode >= 0)
            P.speech = (uint8_t)mode, g_speech_kept = mode;
    }
    if (rm_park(&P))                                    /* a project made where there was more room: its dearest effects are switched off, and stay in it */
        fd_host_log("project: more than the Move can play at once, so effects were switched off until it fits");
    if (st_loaded_from() == 1)                          /* the power went mid-save, or the file was spoiled: said, not hidden */
        fd_host_log("project: its file would not open, so the one kept from the save before it was opened");
    d_init();
    q_init();
    c_init();
    {
        const int pads = st_setting_pads();             /* how the pads answer the hand is the host's own too (docs/M0-AUDIT.md 89) */
        if (pads >= 0)
            c_padfn_set(pads);
        g_pads_kept = c_padfn_pack();
        c_more_set(st_setting_more());
        g_more_kept = c_more_pack();
    }
    {   /* what the engine plays is always kept, the last 35 seconds of it, for Grab (docs/DESIGN.md 10): eight bars at 64
         * beats a minute and faster, with the part of a bar played since the last bar line, which a grab leaves out
         * (docs/M0-AUDIT.md 130: 31 seconds held eight bars for certain only from about 70) */
        const int frames = FD_SR * 35;
        float *ring = calloc((size_t)frames * 2, sizeof(float));
        rc_ring(ring, ring ? frames : 0);
    }
    led_reset();
    for (t = 0; t < FD_NT; t++) {
        Q.tr[t].clip = (int8_t)(P.t[t].clip[P.t[t].clip_sel].used ? P.t[t].clip_sel : -1);
        load_track(t);
    }
    q_sx_home();                                        /* (each strip its saved chosen clip, review 7) */
    C.load_all = 0;
    x_settle();                                         /* before the sound starts: every effect of the saved project has its state */
}

/* Saving reaches the disk before it is done (store.c), which can hold a thread up for a while: too long for the
 * thread that reads the pads. And copying the project to save it, a megabyte under the lock the sound's thread
 * takes every block, held that thread up for the better part of a millisecond (seen on the Move as its longest
 * blocks, docs/M0-AUDIT.md 32). A host with another thread that already keeps its own copy of the project (the
 * server's, brought across a little at a time) says so (fd_save_elsewhere) and has that thread call
 * fd_save_pending with its copy now and then: the control thread then only says that a save is due. Without one,
 * the control thread copies and saves itself, as the simulator does. */
static volatile int g_save_else, g_save_want;
static pthread_mutex_t g_smu = PTHREAD_MUTEX_INITIALIZER, g_wmu = PTHREAD_MUTEX_INITIALIZER;     /* the copy that waits; the file itself, which one thread writes at a time */
void fd_save_elsewhere(void) { g_save_else = 1; }
/* Another project has just been opened (proj_step below): the other thread's copy is still the project that was
 * left, and written now it would go into the folder of the one opened. Nothing is saved from a copy until that copy
 * is at least as new as the opening (g_hold_rev, the engine's revision after it). Both are set, and looked at, under
 * the lock the file is written under, so a save that was already waiting for that lock sees them too. */
static volatile int g_hold;
static volatile uint32_t g_hold_rev;
int fd_save_pending_at(const void *project, uint32_t rev)
{
    int saved = 0;
    if (!g_save_want || !project)
        return 0;
    pthread_mutex_lock(&g_wmu);
    if (g_hold && (int32_t)(rev - g_hold_rev) >= 0)
        g_hold = 0;
    if (!g_hold) {
        g_save_want = 0;                                /* a change after this asks again, three seconds on */
        st_save(project);
        saved = 1;
    }
    pthread_mutex_unlock(&g_wmu);
    return saved;
}
int fd_save_pending(const void *project) { return fd_save_pending_at(project, g_hold_rev - 1); }     /* (a host that does not say how new its copy is saves nothing after an opening) */

void fd_shutdown(void)
{
    pthread_mutex_lock(&g_wmu);
    pthread_mutex_lock(&g_smu);
    app_lock();
    g_shadow = P;
    app_unlock();
    g_save_want = 0;
    st_save(&g_shadow);                                 /* the last save is made here, whoever saves the rest: nothing is left waiting */
    pthread_mutex_unlock(&g_smu);
    pthread_mutex_unlock(&g_wmu);
}

void fd_midi_in(const uint8_t pkt[4]) { ring_push(&g_in, pkt); }

void fd_block_time(unsigned us) { rm_block(us, 2902); }
void fd_budget(int tenths) { rm_budget(tenths); }
void fd_jack(int which, int v) { rc_jack_set(which, v); }
void fd_res_line(char *out, int cap)
{
    const fd_res *q = rm_peek();
    snprintf(out, (size_t)cap, "p50=%.1f p99=%.1f w10=%.1f wever=%.1f over70=%u over100=%u win=%u vpk=%d mem=%.1f drop=%u cost=%d budget=%d", q->p50 * 100, q->p99 * 100, q->worst * 100,
             q->worst_ever * 100, (unsigned)q->over70, (unsigned)q->over100, (unsigned)q->windows, q->voices_peak, q->mem_mb, (unsigned)q->dropped, q->cost, q->budget);
}

/* the notes that go out as MIDI, as the four bytes of a USB-MIDI packet: the kind of message, then its three bytes.
 * The host sets the cable. Called by the thread that makes the sound, which is the only one that touches the queue */
int fd_midi_out_take(uint8_t out[][4], int max)
{
    fd_mev ev[32];
    int n, i;
    pthread_mutex_lock(&g_mu);                          /* the control thread puts a played note in the same queue, under this lock */
    n = q_midi_out_take(ev, max < 32 ? max : 32);
    pthread_mutex_unlock(&g_mu);
    for (i = 0; i < n; i++)
        out[i][0] = (uint8_t)(ev[i].st >> 4), out[i][1] = ev[i].st, out[i][2] = ev[i].d1, out[i][3] = ev[i].d2;
    return n;
}

void fd_midi_split(int on) { q_midi_split(on); }
int fd_midi_page_take(uint8_t out[][4], int max, int pages)
{
    fd_mev ev[32];
    int n, i;
    pthread_mutex_lock(&g_mu);
    q_midi_pages(pages);
    n = pages ? q_midi_page_take(ev, max < 32 ? max : 32) : 0;
    pthread_mutex_unlock(&g_mu);
    for (i = 0; i < n; i++)
        out[i][0] = (uint8_t)ev[i].t, out[i][1] = ev[i].st, out[i][2] = ev[i].d1, out[i][3] = ev[i].d2;
    return n;
}

/* the input for the block fd_audio is about to make: frames of both sides, as the converter gives them */
void fd_audio_in(const int16_t *stereo, int frames)
{
    static float il[128], ir[128];
    int i;
    if (frames > 128)
        frames = 128;
    for (i = 0; i < frames; i++)
        il[i] = (float)stereo[i * 2] / 32768.0f, ir[i] = (float)stereo[i * 2 + 1] / 32768.0f;
    for (; i < 128; i++)
        il[i] = ir[i] = 0;
    rc_input(il, ir);
}

void fd_audio(int16_t *stereo, int frames)
{
    float l[128], r[128];
    int i;
    if (frames > 128)
        frames = 128;
    /* The lock is between this thread and the Move's own control thread only (the pads, the screen, the lights).
     * That thread changes the project by commands too, made under this lock (fd_ctl_cmd), and reads it to draw. The
     * server never takes it: what it wants is done here, before the block, a bounded amount at a time (cross.h). */
    pthread_mutex_lock(&g_mu);
    fd_cross_run();
    q_process(l, r, frames);
    pthread_mutex_unlock(&g_mu);
    for (i = 0; i < frames; i++) {
        const float a = l[i] * 32767.0f, b = r[i] * 32767.0f;
        stereo[i * 2] = (int16_t)(a > 32767 ? 32767 : a < -32767 ? -32767 : a);
        stereo[i * 2 + 1] = (int16_t)(b > 32767 ? 32767 : b < -32767 ? -32767 : b);
    }
}

/* What is queued for the surface, as many as there is room for. A message of several packets (an exact colour, the
 * answer to the power button) goes in one transfer or waits for the next: it is not cut in two */
int fd_leds_take(uint8_t out[][4], int max)
{
    int n = 0;
    for (;;) {
        const uint32_t t = g_led.tail, h = __atomic_load_n(&g_led.head, __ATOMIC_ACQUIRE);
        int len = 1;
        if (t == h || n >= max)
            break;
        if ((g_led.p[t][0] & 0x0F) == 0x04 && g_led.p[t][1] == 0xF0) {         /* a long message begins: how many packets to its end */
            uint32_t q = t;
            while (q != h && (g_led.p[q][0] & 0x0F) == 0x04 && len < 12)
                q = (q + 1) % RING, len++;
            if (q == h)                                 /* (its end is not queued yet) */
                break;
        }
        if (n + len > max && n > 0)
            break;
        while (len-- > 0 && n < max && ring_pop(&g_led, out[n]))
            n++;
    }
    return n;
}

/* The power button is a SysEx from the surface, F0 00 21 1D 01 01 3A <bits> <battery> 00 F7, sent on every change;
 * bit 3 of <bits> is the button held. Every report must be answered with F0 00 21 1D 01 01 39 02 F7, as Move's own
 * software does, or the surface goes quiet (movy-host's finding, by way of EvilGenius for Move). A press opens
 * Setup, where Exit to Move is. <battery> is the battery in percent, sent as it changes, so not at a launch: until the
 * first one the host says what it was (fd_battery_was). The other bits are the cable's (docs/M0-AUDIT.md 801). Seen in
 * reports: 00 while the battery ran down, 21 while it charged, 22 plugged in and full. So bit 5 is the cable, and bit 0
 * with it charging. 02, 06 and 10 were seen too and are not understood: with no bit 5 nothing is said of a cable */
void c_power(void);
void c_power_cable(void);
static int g_battery = -1, g_battery_told, g_power, g_power_bits = -1;
int fd_battery(void) { return __atomic_load_n(&g_battery, __ATOMIC_RELAXED); }
void fd_battery_was(int percent)
{
    if (!g_battery_told && percent >= 0 && percent <= 100)
        __atomic_store_n(&g_battery, percent, __ATOMIC_RELAXED);
}
int fd_power(void) { return __atomic_load_n(&g_power, __ATOMIC_RELAXED); }
int fd_power_bits(void) { return __atomic_load_n(&g_power_bits, __ATOMIC_RELAXED); }
void fd_power_was(int how)
{
    if (fd_power_bits() < 0 && how >= 0 && how <= 2)
        __atomic_store_n(&g_power, how, __ATOMIC_RELAXED);
}
static void power_feed(const uint8_t p[4])
{
    static const int16_t WANT[4][4] = { { 0x04, 0xF0, 0x00, 0x21 }, { 0x04, 0x1D, 0x01, 0x01 }, { 0x04, 0x3A, -1, -1 },
                                        { 0x06, 0x00, 0xF7, -1 } };
    static const uint8_t ACK[3][4] = { { 0x04, 0xF0, 0x00, 0x21 }, { 0x04, 0x1D, 0x01, 0x01 }, { 0x07, 0x39, 0x02, 0xF7 } };
    static int stage;
    static uint8_t cmd[3], status;
    int i;
    for (i = 0; i < 4; i++) {
        const int got = i == 0 ? p[0] & 0x0F : p[i];
        if (WANT[stage][i] >= 0 && got != WANT[stage][i]) {
            stage = 0;
            return;
        }
    }
    if (stage == 2)
        memcpy(cmd, p + 1, 3);
    if (++stage < 4)
        return;
    stage = 0;
    for (i = 0; i < 3; i++)
        ring_push(&g_led, ACK[i]);
    if ((cmd[1] & 0x08) && !(status & 0x08))
        c_power();
    status = cmd[1];
    if (cmd[2] <= 100)
        g_battery_told = 1, __atomic_store_n(&g_battery, cmd[2], __ATOMIC_RELAXED);
    __atomic_store_n(&g_power_bits, cmd[1] & ~0x08, __ATOMIC_RELAXED);
    i = !(cmd[1] & 0x20) ? 0 : cmd[1] & 0x01 ? 2 : 1;
    if (i != fd_power()) {
        __atomic_store_n(&g_power, i, __ATOMIC_RELAXED);
        c_power_cable();
    }
}

/* What the controls asked of the projects (core/ctl.c, C.proj_ask; docs/M0-AUDIT.md 45). A project is a folder. To open
 * another: its file is read and made a project here, outside every lock, and nothing more happens unless it is one.
 * Then, with the file's lock held throughout, so that no other thread writes meanwhile: the project being left is
 * saved whole into its own folder; the host is pointed at the other folder; and the project is put in by a command
 * under the sound's lock. If the engine refuses it the host is pointed back. A new project is the same with the
 * engine's own empty one. A copy saves the open project and copies its folder; forgetting takes a folder away, never
 * the open one's. Nothing of this happens while a recording is under way or waiting to be put away. */
/* The demo, and a project's file a page sends, are projects of their own too: what is open is never written over by them (docs/M0-AUDIT.md 606) */
static struct { char *text; size_t n; int from; volatile int state; int result; char msg[96]; } g_pf;      /* the file a page sent: 1 asked, 2 opened, 3 not (msg: why; none: it is no project) */
static struct { unsigned seq; int ok, what; char msg[96]; } g_pj;     /* how the last thing asked of the projects went, for the page */
static void proj_step(void)
{
    const int what = C.proj_ask;
    char name[64], was[64], why[96] = "", from[540];
    char *text = 0;
    size_t n = 0;
    int ok = 0, notone = 0;
    if (!what)
        return;
    snprintf(name, sizeof name, "%s", C.proj_name), snprintf(was, sizeof was, "%s", st_project_name());
    if (what == PROJ_NEW || what == PROJ_COPY || what == PROJ_DEMO) {
        if (!st_project_free(what == PROJ_DEMO ? "DEMO" : "PROJECT", name, sizeof name))
            snprintf(why, sizeof why, "There is no room for another project");
    }
    if (what == PROJ_FILE && (!st_project_named(name) || st_project_exists(name))) {       /* the file's own name, if no project has it */
        char base[64];
        snprintf(base, sizeof base, "%s", st_project_named(name) ? name : "PROJECT");
        if (!st_project_free(base, name, sizeof name))
            snprintf(why, sizeof why, "There is no room for another project");
    }
    if (what == PROJ_SAFE) {                            /* a project's safety copy as one of its own, NIGHT_SAFE, then NIGHT_SAFE_1 (607) */
        char src[64];
        snprintf(src, sizeof src, "%s", name);
        if (!st_project_named(src) || !(text = st_project_opened_text(src, &n)))
            snprintf(why, sizeof why, "That project has no safety copy");
        else if (!st_project_dir(src, from, sizeof from - 8))
            snprintf(why, sizeof why, "That project has no safety copy");
        else {
            strcat(from, "/sounds");
            if (!st_project_safe_free(src, name, sizeof name))
                snprintf(why, sizeof why, "There is no room for another project");
        }
    }
    if (what == PROJ_INCR) {                            /* the next of its own name: NIGHT, NIGHT_1, NIGHT_2 */
        char base[64];
        int n = (int)strlen(was);
        snprintf(base, sizeof base, "%s", was);
        while (n > 0 && base[n - 1] >= '0' && base[n - 1] <= '9')
            n--;
        if (n > 1 && n < (int)strlen(was) && base[n - 1] == '_')
            base[n - 1] = 0;
        if (!st_project_free(base, name, sizeof name))
            snprintf(why, sizeof why, "There is no room for another project");
    }
    if ((what == PROJ_SAVEAS || what == PROJ_RENAME) && !why[0]) {
        if (!st_project_named(name))
            snprintf(why, sizeof why, "That is not a name a project can have");
        else if (!strcmp(name, was))
            snprintf(why, sizeof why, "It has that name already");
        else if (st_project_exists(name))
            snprintf(why, sizeof why, "Another project has that name");
    }
    if (what == PROJ_SAVE)
        snprintf(name, sizeof name, "%s", was);
    if (!why[0] && (what == PROJ_OPEN || what == PROJ_NEW || what == PROJ_DEMO || what == PROJ_FILE || what == PROJ_SAFE)) {
        const int reads = what == PROJ_OPEN || what == PROJ_FILE || what == PROJ_SAFE;
        fd_cmd k;
        fd_prep p;
        fd_reply r;
        memset(&k, 0, sizeof k), memset(&r, 0, sizeof r), memset(&p, 0, sizeof p);
        k.op = (uint16_t)(what == PROJ_NEW ? FC_PROJECT_NEW : what == PROJ_DEMO ? FC_PROJECT_DEMO : FC_PROJECT_LOAD), k.t = k.c = k.dv = k.pad = -1, k.a = what == PROJ_NEW;
        if (what == PROJ_FILE)
            text = g_pf.text, n = g_pf.n, g_pf.text = 0;
        if (what == PROJ_OPEN && !(text = st_project_text(name, &n)))
            snprintf(why, sizeof why, "That project's file could not be read");
        else {
            fd_cmd_prepare(&k, text, (int)n, &p);
            if (reads && !p.proj_ok)
                notone = 1, snprintf(why, sizeof why, "That is not a Feverdream project. Nothing changed");
            else {
                int busy;
                pthread_mutex_lock(&g_wmu);
                app_lock();
                busy = rc_get()->state != RC_IDLE;
                if (!busy)
                    g_shadow = P;
                app_unlock();
                if (busy)
                    snprintf(why, sizeof why, "A recording is under way: end it first");
                else if (!st_save(&g_shadow))
                    snprintf(why, sizeof why, "This project could not be saved, so it was not left");
                else {
                    g_save_want = 0;
                    if (g_save_else)
                        g_hold = 1, g_hold_rev = fd_rev() + 1;
                    if (what == PROJ_FILE)
                        snprintf(from, sizeof from, "%s/sounds", so_dir());
                    st_project_open(name, what == PROJ_OPEN);
                    if (what == PROJ_FILE || what == PROJ_SAFE) {       /* a file saved from the project being left names the sounds stored in it: they come too, before they are looked for.
                                                                           (A safety copy's: from the folder of the project it is the copy of) */
                        char to[540];
                        snprintf(to, sizeof to, "%s/sounds", so_dir());
                        so_copy_named(from, to, text);
                    }
                    cmd_lock();
                    ok = fd_cmd_apply2(&k, text, (int)n, &p, &r);
                    g_hold_rev = fd_rev();
                    if (ok && what == PROJ_FILE) {      /* (under this same hold: the page is told it is open before it is sent the project, plat/net/serve.c) */
                        fd_cross_made(g_pf.from);
                        g_pf.result = r.result;
                        __atomic_store_n(&g_pf.state, 2, __ATOMIC_RELEASE);
                    }
                    app_unlock();
                    if (!ok) {                          /* (the engine takes a project it has read; but if it did not, nothing has moved) */
                        st_project_open(was, 1);
                        if (what != PROJ_OPEN)
                            st_project_remove(name);    /* (the folder just made for it) */
                        g_hold = 0;
                        snprintf(why, sizeof why, "%s", r.err);
                    } else if (what == PROJ_OPEN)       /* its file as it was found, kept before the first save of this opening can write (still under the file's lock: 607) */
                        st_project_keep_opened();
                }
                pthread_mutex_unlock(&g_wmu);
            }
            fd_cmd_finish(&p);
        }
    } else if (!why[0] && (what == PROJ_SAVE || what == PROJ_INCR || what == PROJ_SAVEAS || what == PROJ_RENAME)) {
        /* saved now, under its own name; or kept under another, which is then the open one (docs/M0-AUDIT.md 92) */
        int busy;
        pthread_mutex_lock(&g_wmu);
        app_lock();
        busy = rc_get()->state != RC_IDLE;
        if (!busy)
            g_shadow = P;
        app_unlock();
        ok = !busy && st_save(&g_shadow);
        if (ok)
            g_save_want = 0;
        if (ok && what == PROJ_RENAME)
            ok = st_project_rename(name);
        else if (ok && what != PROJ_SAVE)
            ok = st_project_copy(name) && st_project_open(name, 1);
        pthread_mutex_unlock(&g_wmu);
        if (!ok)
            snprintf(why, sizeof why, busy ? "A recording is under way: end it first" : "It could not be written");
    } else if (!why[0] && what == PROJ_COPY) {
        int busy;
        pthread_mutex_lock(&g_wmu);
        app_lock();
        busy = rc_get()->state != RC_IDLE;
        if (!busy)
            g_shadow = P;
        app_unlock();
        ok = !busy && st_save(&g_shadow) && st_project_copy(name);
        pthread_mutex_unlock(&g_wmu);
        if (!ok)
            snprintf(why, sizeof why, busy ? "A recording is under way: end it first" : "The copy could not be written");
    } else if (!why[0]) {
        pthread_mutex_lock(&g_wmu);
        ok = st_project_remove(name);
        pthread_mutex_unlock(&g_wmu);
        if (!ok)
            snprintf(why, sizeof why, !strcmp(name, was) ? "The open project cannot be forgotten" : "It could not be taken away");
    }
    free(text);
    app_lock();
    if (what == PROJ_FILE) {
        free(g_pf.text), g_pf.text = 0;
        if (!ok) {
            snprintf(g_pf.msg, sizeof g_pf.msg, "%s", notone ? "" : why);
            __atomic_store_n(&g_pf.state, 3, __ATOMIC_RELEASE);
        }
    }
    C.proj_ask = PROJ_NONE;
    c_proj_done(what, ok, ok ? name : why);
    g_pj.ok = ok, g_pj.what = what, snprintf(g_pj.msg, sizeof g_pj.msg, "%s", ok ? name : why), g_pj.seq++;
    app_unlock();
}

/* The page's projects on the Move (the owner, 7 December 2026: name, save and open projects kept on the Move from the
 * page's browser). what 0: the list, as a line of JSON: the open one, every one, those with a safety copy ("safe"), and
 * how the last thing asked of them went. what 1 to 9: one of PROJ_OPEN .. PROJ_DEMO asked, as the Move's own PROJECTS
 * list asks it; or 11, PROJ_SAFE: a project's safety copy opened as a project of its own (607); name: the project's
 * folder, or the new name for SAVE AS and RENAME (a space becomes an underscore). The work is proj_step's,
 * on the app's thread. Returns the list's length (0 with no room for one); or 1 asked, 0 refused (something else is being done) */
static int js_add(char *out, int cap, int at, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static int js_add(char *out, int cap, int at, const char *fmt, ...)      /* never past cap: what does not fit is left out whole (723) */
{
    va_list ap;
    int k;
    if (at >= cap)
        return at;
    va_start(ap, fmt);
    k = vsnprintf(out + at, (size_t)(cap - at), fmt, ap);
    va_end(ap);
    if (k < 0 || k >= cap - at) {
        out[at] = 0;
        return at;
    }
    return at + k;
}
int fd_proj_page(int what, const char *name, char *out, int cap)
{
    if (what == 0) {
        char names[64][160], open_name[160];            /* (its own, not static: filled with the lock not held) */
        const int end = cap - 32;                       /* (the names stop short of the end, so what closes the line always fits) */
        int n, i, at, k;
        if (!out || cap < 64)
            return 0;
        out[0] = 0;
        app_lock();                                     /* only what the control thread changes is copied under the lock: the folder is read after,
                                                           with it given back, as the audio thread must never wait on a disk (docs/M0-AUDIT.md 483) */
        snprintf(open_name, sizeof open_name, "%s", st_project_name());
        at = js_add(out, end, 0, "{\"open\":\"%s\",\"seq\":%u,\"ok\":%d,\"what\":%d,\"busy\":%d,\"msg\":\"", open_name, g_pj.seq, g_pj.ok, g_pj.what, C.proj_ask != PROJ_NONE);
        for (i = 0; at && g_pj.msg[i]; i++)
            if (g_pj.msg[i] != '"' && g_pj.msg[i] != '\\' && (unsigned char)g_pj.msg[i] >= 32)
                at = js_add(out, end, at, "%c", g_pj.msg[i]);
        app_unlock();
        if (!at)
            return 0;
        n = st_project_list_of(names, 64, open_name);
        at = js_add(out, cap, at, "\",\"list\":[");
        for (i = k = 0; i < n; i++) {
            const int was = at;
            at = js_add(out, end, at, "%s\"%s\"", k ? "," : "", names[i]), k += at != was;
        }
        at = js_add(out, cap, at, "],\"safe\":[");      /* those of them that have a safety copy (607) */
        for (i = k = 0; i < n; i++)
            if (st_project_has_opened(names[i])) {
                const int was = at;
                at = js_add(out, end, at, "%s\"%s\"", k ? "," : "", names[i]), k += at != was;
            }
        return js_add(out, cap, at, "]}");
    }
    if (what < PROJ_OPEN || (what > PROJ_DEMO && what != PROJ_SAFE))
        return 0;
    {
        char nm[64];
        int i, ok = 0;
        for (i = 0; name && name[i] && i < 63; i++)
            nm[i] = name[i] == ' ' ? '_' : name[i];
        nm[i] = 0;
        app_lock();
        if (C.proj_ask == PROJ_NONE) {
            snprintf(C.proj_name, sizeof C.proj_name, "%s", what == PROJ_NEW || what == PROJ_DEMO || what == PROJ_COPY || what == PROJ_SAVE || what == PROJ_INCR ? "" : nm);
            C.proj_ask = what, ok = 1;
        }
        app_unlock();
        return ok;
    }
}

/* A project's file a page sends (FILE > OPEN A PROJECT FILE): a project of its own, named for the file, with the open
 * one saved first as any is that is left; never put in the open one's place, whose file the next save would write over
 * (the owner lost a song to that: docs/M0-AUDIT.md 606). from: the page, one more than its number. The server's thread
 * asks, and then looks for how it went: 0 still being done, 1 opened (result: PROJECT_LOAD's), 2 not (why; empty: it is
 * no project). 0 from fd_proj_file: something else is being done with the projects */
int fd_proj_file(const char *file, const char *text, int n, int from)
{
    char nm[64], *copy;
    int i, k = 0, ok = 0;
    const char *b = strrchr(file ? file : "", '/');
    for (b = b ? b + 1 : file ? file : "", i = 0; b[i] && b[i] != '.' && k < 40; i++)     /* its name without what follows the dot, as a project's is written */
        nm[k++] = (b[i] >= 'a' && b[i] <= 'z') ? (char)(b[i] - 32) : (b[i] >= 'A' && b[i] <= 'Z') || (b[i] >= '0' && b[i] <= '9') || b[i] == '-' ? b[i] : '_';
    nm[k] = 0;
    if (n < 0 || !(copy = malloc((size_t)n + 1)))
        return 0;
    memcpy(copy, text, (size_t)n), copy[n] = 0;
    app_lock();
    if (C.proj_ask == PROJ_NONE) {
        free(g_pf.text);
        g_pf.text = copy, g_pf.n = (size_t)n, g_pf.from = from, g_pf.state = 1, g_pf.result = 0, g_pf.msg[0] = 0, copy = 0;
        snprintf(C.proj_name, sizeof C.proj_name, "%s", nm);
        C.proj_ask = PROJ_FILE, ok = 1;
    }
    app_unlock();
    free(copy);
    return ok;
}
int fd_proj_file_done(int *result, char *why, int cap)
{
    const int s = __atomic_load_n(&g_pf.state, __ATOMIC_ACQUIRE);
    if (s < 2)
        return 0;
    *result = g_pf.result;
    snprintf(why, (size_t)cap, "%s", g_pf.msg);
    return s - 1;
}

/* The Move's own Projects list (core/ctl.c, ov_open): the projects folder, and each project's colour from its file, read
 * with the lock given back (docs/M0-AUDIT.md 484). It is asked for under the lock, from inside fd_ui_step's hold (or
 * fd_fm1's): the lock is given back as a heavy command gives it back (fd_ctl_cmd), with no page's command applied
 * meanwhile, and taken again before the list is handed over; so what came after in the same step is done after, as
 * before. Only the open project's name is read of the control thread's state, copied first */
int app_proj_list(char names[][160], uint8_t *cols, int max)
{
    static char got[NBROWSE][160];                      /* (the control thread's own) */
    static uint8_t col[NBROWSE];
    char open_name[160];
    const int give = g_in_step;
    int n, i, kind = -1;
    if (max > NBROWSE)
        max = NBROWSE;
    snprintf(open_name, sizeof open_name, "%s", st_project_name());
    if (give) {
        kind = lk_end();
        fd_cross_hold(1);
        pthread_mutex_unlock(&g_mu);
    }
    n = st_project_list_of(got, max, open_name);
    for (i = 0; i < n; i++)
        col[i] = (uint8_t)st_project_colour_file(got[i]);
    if (give) {
        pthread_mutex_lock(&g_mu);
        if (kind >= 0)
            lk_begin(kind);
        fd_cross_hold(-1);
    }
    memcpy(names, got, (size_t)n * sizeof got[0]);
    memcpy(cols, col, (size_t)n);
    return n;
}

/* SAVE REPORT (docs/DEVICES-PLAN.md 8): one file to attach to a report of a fault. What this build is, the open
 * project whole, as its own file has it, and the end of the host's log, in one JSON file in the data folder's
 * reports/. The project is copied under the lock and written out here, outside it, as a save is. */
static void json_str(FILE *f, const char *s, size_t n)
{
    size_t i;
    fputc('"', f);
    for (i = 0; i < n; i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\') fputc('\\', f), fputc(c, f);
        else if (c == '\n') fputs("\\n", f);
        else if (c < 32 || c == 127) fprintf(f, "\\u%04x", c);
        else if (c > 127) fputc('?', f);                  /* (the log's start may cut a letter in two: what is written stays JSON) */
        else fputc(c, f);
    }
    fputc('"', f);
}
static void report_step(void)
{
    enum { LOGMAX = 262144 };
    fd_project *cp;
    char *proj = 0, *text = 0, *log = 0, name[64] = "", made[32], pname[64];
    size_t pn = 0, tn = 0, ln = 0;
    const char *lp = fd_host_log_path();
    const time_t now = time(0);
    struct tm tm;
    int ok = 0;
    FILE *f;
    if (!C.rep_ask)
        return;
    if ((cp = malloc(sizeof *cp))) {
        app_lock();
        *cp = P;
        app_unlock();
        proj = st_to_text(cp, &pn);
        free(cp);
    }
    if (lp && (f = fopen(lp, "rb"))) {                  /* the log's end: the newest of it is what a fault left */
        long sz;
        fseek(f, 0, SEEK_END), sz = ftell(f);
        if (sz > LOGMAX)
            fseek(f, sz - LOGMAX, SEEK_SET), sz = LOGMAX;
        else
            fseek(f, 0, SEEK_SET);
        if (sz > 0 && (log = malloc((size_t)sz)))
            ln = fread(log, 1, (size_t)sz, f);
        fclose(f);
    }
    localtime_r(&now, &tm);
    strftime(made, sizeof made, "%Y-%m-%d %H:%M:%S", &tm);
    snprintf(pname, sizeof pname, "%s", st_project_name());
    if (proj && (f = open_memstream(&text, &tn))) {
        fprintf(f, "{\"feverdream-report\": 1,\n\"version\": \"%s\",\n\"commit\": \"%s\",\n\"made\": \"%s\",\n\"host\": \"%s\",\n",
                fd_version(), fd_commit(), made, lp ? "move" : "desk");
        fprintf(f, "\"lockmax\": {\"step\": %u, \"draw\": %u, \"fm1\": %u, \"other\": %u},\n\"project-name\": ",    /* the lock meter since launch, in microseconds (docs/M0-AUDIT.md 482) */
                g_lk_max[LKM_STEP], g_lk_max[LKM_DRAW], g_lk_max[LKM_FM1], g_lk_max[LKM_OTHER]);
        json_str(f, pname, strlen(pname));
        fputs(",\n\"project\": ", f);
        fwrite(proj, 1, pn, f);
        fputs(",\n\"log\": ", f);
        if (log) json_str(f, log, ln);
        else fputs("null", f);
        fputs("\n}\n", f);
        if (fclose(f) == 0)
            ok = st_report_write(text, tn, name, sizeof name);
    }
    free(proj), free(log), free(text);
    app_lock();
    C.rep_ask = 0;
    c_report_done(ok, name);
    app_unlock();
}

/* What the controls asked of the person's own presets and kits (core/ctl.c, C.lib_ask). Files are read and written
 * here, outside the lock the sound is made under, and so is a preset's or a kit's text read; only the project is
 * looked at, and the command given, under it. A kit takes the sounds the project stores for it along, and brings them
 * back into whatever project it is loaded in (docs/M0-AUDIT.md 44). */
static void lib_step(void)
{
    const int what = C.lib_ask, t = C.lib_t >= FD_NT && C.lib_t < FD_NT + 3 ? C.lib_t : C.lib_t & (FD_NT - 1), place = C.lib_place;     /* (FD_NT + s: a strip's effect, 264) */
    const int kit = what == LIB_SAVE_KIT || what == LIB_LOAD_KIT || what == LIB_FORGET_KIT;
    char sub[64], ksub[96], name[32], sdir[520], why[96] = "", refs[FD_NSLOT][64];
    char *text = 0;
    fd_project *rk = 0;                                 /* (a return's effects rack's scratch project: 294) */
    size_t n = 0;
    int ok = 0, nrefs = 0, i, code = 0;                 /* code: a refused command's (496) */
    if (!what)
        return;
    snprintf(sub, sizeof sub, "%s", C.lib_sub), snprintf(name, sizeof name, "%s", C.lib_name);
    const int fxr = kit && !strcmp(sub, "fx-chains");  /* an effects rack (281): of a track's or a strip's effects, in a folder of its own */
    const int chain = kit && (!strcmp(sub, "chains") || !strcmp(sub, "synth-chains") || fxr);      /* a kit with the track's effects, kept in a folder of its own (docs/M0-AUDIT.md 138); a synth's (139) */
    if (what == LIB_SAVE_PRESET || what == LIB_SAVE_KIT) {
        char base[24];
        snprintf(base, sizeof base, "%.23s", name);
        ok = st_lib_free(sub, kit, base, name, sizeof name);
        if (!ok)
            snprintf(why, sizeof why, "There is no room for another name");
    }
    snprintf(ksub, sizeof ksub, "%s/%.30s", chain ? sub : "kits", name);
    if (!st_lib_dir(ksub, sdir, (int)sizeof sdir - 8))
        sdir[0] = 0;
    strcat(sdir, "/sounds");
    switch (what) {
    case LIB_SAVE_PRESET:
    case LIB_SAVE_KIT:
        if (!ok)
            break;
        rk = kit && fxr && t >= FD_NT ? st_fx_rack_prep() : 0;     /* a return's effects rack: its scratch project made ready before the lock (BETA-18-REVIEW B4, 294) */
        app_lock();
        if (rk)
            st_fx_rack_take(rk, &P, t - FD_NT);          /* (the strip copied: a few kilobytes, under the lock) */
        else
            text = kit ? st_kit_text(&P, t, name, &n, fxr ? 3 : chain) : st_preset_text(&P, t, place, t < FD_NT ? m_cur_slot(&P.t[t]) : 0, name, &n);
        for (i = 0; i < FD_NSLOT && kit && !fxr; i++)   /* the sounds the project stores for this kit's pads and their layers */
            if (P.t[t].slot[i].src == SRC_SAMPLE && !strncmp(P.t[t].slot[i].path, "proj:", 5) && strlen(P.t[t].slot[i].path) < 64)
                snprintf(refs[nrefs++], 64, "%s", P.t[t].slot[i].path);
        app_unlock();
        if (rk)
            text = st_fx_rack_from(rk, name, &n), rk = 0;     /* (its text written after, the sound not waiting) */
        ok = text && st_lib_write(kit ? ksub : sub, kit ? "kit" : name, text, n);
        for (i = 0; i < nrefs && ok; i++)
            so_copy_out(refs[i], sdir);
        if (!ok)
            snprintf(why, sizeof why, text ? "It could not be written" : "There is nothing here to save");
        break;
    case LIB_LOAD_PRESET:
    case LIB_LOAD_KIT:
        if (kit && C.lib_rel[0]) {                      /* one of the Move's own kits: read from the Move's file, as a kit (docs/M0-AUDIT.md 64) */
            char rel[160], called[24];
            snprintf(rel, sizeof rel, "%s", C.lib_rel);
            text = so_movekit_read(rel, called, sizeof called, &n, 0);
        } else {
            if (kit)
                so_copy_in(sdir);
            text = st_lib_read(kit ? ksub : sub, kit ? "kit" : name, &n);
        }
        if (!text)
            snprintf(why, sizeof why, "Its file could not be read");
        else {
            fd_cmd k;
            fd_prep p;
            fd_reply r;
            memset(&k, 0, sizeof k), memset(&r, 0, sizeof r);
            const int synth = chain && !strcmp(sub, "synth-chains");        /* a synth's chain is its instrument's preset with more (docs/M0-AUDIT.md 139) */
            const int conv = chain && C.lib_conv != 0;                      /* .. and one of the other kind's makes the track that kind, asked first (docs/DEVICES-PLAN.md 7.4) */
            k.op = (uint16_t)(kit && !synth ? FC_KIT_LOAD : FC_PRESET_LOAD), k.t = (int16_t)t, k.c = -1, k.dv = -1, k.pad = -1, k.a = synth ? -1 : place, k.b = fxr ? 4 : chain | conv << 1;
            fd_cmd_prepare(&k, text, (int)n, &p);
            cmd_lock();
            ok = fd_cmd_apply2(&k, text, (int)n, &p, &r);
            app_unlock();
            fd_cmd_finish(&p);
            if (!ok)
                snprintf(why, sizeof why, "%s", r.err), code = r.code;
        }
        break;
    default:
        ok = st_lib_remove(kit ? (chain ? sub : "kits") : sub, name, kit);
        if (!ok)
            snprintf(why, sizeof why, "It could not be taken away");
        break;
    }
    free(text);
    app_lock();
    C.lib_ask = LIB_NONE;
    c_lib_done(what, ok, ok ? name : why, ok ? 0 : code);
    app_unlock();
}

/* A kit is heard from the kits' list before it is kept (docs/M0-AUDIT.md 99), and its pads answer once their files
 * are read. So the files of the kit the wheel is on, and of the one after it the way the wheel is going, are read
 * through here as soon as the wheel is on it, one file a step, so that the wheel is never kept waiting: when the kit
 * is put on the pads its files are in the system's memory already (docs/M0-AUDIT.md 100). Nothing is kept here, and
 * nothing of the project is touched. */
#define NWARM 96
static struct { int row, dir, n, at, stage; char file[NWARM][520]; } g_warm = { -1, 0, 0, 0, 0, { { 0 } } };
static void warm_list(int row)                          /* the files of the kit on that row of the list */
{
    const int fxr = C.lib_kit == 2 && C.lib_fxat >= 0 && row >= C.lib_fxat;     /* (an effects rack: its own folder, and no sounds, 281) */
    const int moves = C.lib_kit == 1 && row >= C.lib_mine, other = C.lib_kit == 2 && row >= C.lib_mine && !fxr;
    char name[48], rel[160], *text = 0;
    size_t n = 0;
    char sub[48];
    app_lock();
    snprintf(sub, sizeof sub, "%s", fxr ? "fx-chains" : other ? C.lib_osub : C.lib_sub);     /* kits, chains or a synth's chains (docs/M0-AUDIT.md 139); the other kind's racks (7.4) */
    c_ov_item(row, name, sizeof name);
    snprintf(rel, sizeof rel, "%s", moves ? C.browse[row % NBROWSE] : "");
    if (!moves)
        snprintf(name, sizeof name, "%.47s", C.browse[row % NBROWSE]);
    app_unlock();
    if (moves) {
        char called[24];
        fd_project *k = malloc(sizeof *k);
        int left = 0, i;
        text = so_movekit_read(rel, called, sizeof called, &n, 0);
        if (k && text && st_kit_parse(text, n, k, &left))
            for (i = 0; i < FD_NSLOT && g_warm.n < NWARM; i++)
                if (k->t[0].slot[i].path[0] && fd_host_file(k->t[0].slot[i].path, g_warm.file[g_warm.n], sizeof g_warm.file[0]))
                    g_warm.n++;
        free(k), free(text);
    } else {                                            /* one of the person's own: the sounds kept beside it */
        char ksub[96], sdir[400];
        snprintf(ksub, sizeof ksub, "%s/%.30s", sub, name);
        if (st_lib_dir(ksub, sdir, (int)sizeof sdir - 8)) {
            DIR *d;
            struct dirent *e;
            strcat(sdir, "/sounds");
            if ((d = opendir(sdir))) {
                while ((e = readdir(d)) && g_warm.n < NWARM)
                    if (e->d_name[0] != '.')
                        snprintf(g_warm.file[g_warm.n++], sizeof g_warm.file[0], "%s/%.100s", sdir, e->d_name);
                closedir(d);
            }
        }
    }
}
static void warm_step(void)
{
    static char buf[65536];
    const int open = C.ov == OV_LIB && C.lib_kit && !C.lib_ask;
    if (!open) {
        g_warm.row = -1, g_warm.n = g_warm.at = 0;
        return;
    }
    if (C.ov_sel != g_warm.row) {                       /* the wheel is on another kit: that one's, from its first file */
        g_warm.dir = g_warm.row < 0 || C.ov_sel > g_warm.row ? 1 : -1;
        g_warm.row = C.ov_sel, g_warm.n = g_warm.at = 0, g_warm.stage = 0;
        warm_list(g_warm.row);
        return;
    }
    if (g_warm.at < g_warm.n) {
        FILE *f = fopen(g_warm.file[g_warm.at++], "rb");
        if (f) {
            while (fread(buf, 1, sizeof buf, f) == sizeof buf)
                ;
            fclose(f);
        }
        return;
    }
    if (!g_warm.stage) {                                /* its own are read: the next one's, the way the wheel went */
        const int next = g_warm.row + g_warm.dir;
        g_warm.stage = 1, g_warm.n = g_warm.at = 0;
        if (next >= 0 && next < C.ov_n)
            warm_list(next);
    }
}

/* ------------------------------------------------------------------ the picture at launch (docs/M0-AUDIT.md 65)
 * The owner's animated logo: frames of the screen's own size, a bit a dot (tools/intro.py makes the file), shown one
 * after another from the first frame the host asks for. The engine, the lights and the voice run under it. The first
 * thing pressed, turned or touched closes it AND IS CONSUMED: it does nothing else, nor does what is done with the
 * controls until the picture is quite gone, nor the letting go of anything pressed meanwhile. Closing, by a control
 * or by running out, it dissolves into the screen under it the way the logo itself moves: its rows torn sideways,
 * further and further, and its dots thinned out in a dither, band by band. A file that is not there, or is no such
 * file, shows nothing. Everything here is the control thread's. */
#define INTRO_GONE_MS 800u                              /* how long the dissolving takes */
static uint8_t *g_intro;                                /* the frames, 1024 bytes each: 64 rows of 16, the leftmost dot the top bit */
static int g_intro_n, g_intro_ms, g_intro_on;           /* on: 1 waiting for the first frame to be asked for, 2 showing, 3 dissolving */
static uint32_t g_intro_t0, g_intro_d0;                 /* when it began, and when its dissolving did */
static uint8_t g_ate[2][16];                            /* the notes and the controllers pressed while it showed: their letting go is consumed too */
int fd_intro_file(const char *path)
{
    uint8_t h[16], *b = 0;
    FILE *f = fopen(path, "rb");
    int n = 0, ms = 0, ok = 0;
    if (!f)
        return 0;
    if (fread(h, 1, 16, f) == 16 && !memcmp(h, "FDINTRO1", 8) && (h[8] | h[9] << 8) == GW && (h[10] | h[11] << 8) == GH) {
        n = h[12] | h[13] << 8, ms = h[14] | h[15] << 8;
        ok = n > 0 && n <= 3000 && ms >= 10 && ms <= 1000 && (b = malloc((size_t)n * 1024)) && fread(b, 1024, (size_t)n, f) == (size_t)n;
    }
    fclose(f);
    if (!ok) {
        free(b);
        return 0;
    }
    app_lock();
    free(g_intro);
    g_intro = b, g_intro_n = n, g_intro_ms = ms, g_intro_on = 1;
    app_unlock();
    return n;
}
int fd_intro_showing(void) { return g_intro_on; }
/* A packet from the surface while the picture is there, or one that lets go of what was pressed while it was. 1: it is
 * consumed, and the controls never see it */
static int intro_eats(const uint8_t *p, uint32_t now)
{
    const int st = p[1] & 0xF0, n = p[2] & 127, k = st == 0xB0;
    const int down = (st == 0x90 || st == 0xB0) && p[3] > 0, up = st == 0x80 || ((st == 0x90 || st == 0xB0) && p[3] == 0);
    uint8_t *bit = &g_ate[k][n >> 3];
    const uint8_t m = (uint8_t)(1u << (n & 7));
    if (st < 0x80 || st > 0xE0 || st == 0xC0)           /* not a control's: the power button's own messages, and such */
        return 0;
    if (g_intro_on) {
        if (down) {
            *bit |= m;
            if (g_intro_on < 3) {                       /* the first: the picture closes */
                if (g_intro_on == 1)
                    g_intro_t0 = now;
                g_intro_on = 3, g_intro_d0 = now;
                say("Fever Dream");
            }
        } else if (up)
            *bit &= (uint8_t)~m;
        return 1;
    }
    if (st == 0xA0 || st == 0xD0)                       /* the pressure of a pad that was pressed under the picture */
        return st == 0xA0 && (g_ate[0][n >> 3] & m) != 0;
    if ((st != 0x80 && st != 0x90 && st != 0xB0) || !(*bit & m))
        return 0;
    *bit &= (uint8_t)~m;                                /* its letting go is consumed; pressed or turned again, it is itself again */
    return up;
}
static uint32_t intro_hash(uint32_t a)
{
    a ^= a >> 16, a *= 0x7feb352dU, a ^= a >> 15, a *= 0x846ca68bU, a ^= a >> 16;
    return a;
}
/* The frame for now onto the screen: whole while it shows; dissolving, over what the screen itself has drawn (s holds
 * that already). 0: nothing of the picture is left */
static int intro_draw(gfx *s, uint32_t now)
{
    static const uint8_t BAYER[8][8] = {
        { 0, 32, 8, 40, 2, 34, 10, 42 }, { 48, 16, 56, 24, 50, 18, 58, 26 }, { 12, 44, 4, 36, 14, 46, 6, 38 }, { 60, 28, 52, 20, 62, 30, 54, 22 },
        { 3, 35, 11, 43, 1, 33, 9, 41 }, { 51, 19, 59, 27, 49, 17, 57, 25 }, { 15, 47, 7, 39, 13, 45, 5, 37 }, { 63, 31, 55, 23, 61, 29, 53, 21 } };
    const uint8_t *fr;
    uint32_t f, gone;
    int x, y;
    if (g_intro_on == 1)
        g_intro_on = 2, g_intro_t0 = now;
    f = (now - g_intro_t0) / (uint32_t)g_intro_ms;
    if (f >= (uint32_t)g_intro_n) {                     /* run out: its last frame dissolves */
        f = (uint32_t)g_intro_n - 1;
        if (g_intro_on == 2)
            g_intro_on = 3, g_intro_d0 = now;
    }
    fr = g_intro + (size_t)f * 1024;
    if (g_intro_on == 2) {
        for (y = 0; y < GH; y++)
            for (x = 0; x < GW; x++)
                s->p[y][x] = (uint8_t)(fr[y * 16 + (x >> 3)] >> (7 - (x & 7)) & 1);
        return 1;
    }
    gone = now - g_intro_d0;
    if (gone >= INTRO_GONE_MS) {
        g_intro_on = 0;
        return 0;
    }
    {
        const float p = (float)gone / (float)INTRO_GONE_MS;
        const uint32_t beat = gone / 66u;               /* the tears jump every other frame, as the logo's own do */
        for (y = 0; y < GH; y++) {
            const uint32_t band = (uint32_t)y / 3u, r = intro_hash(band * 131u + beat * 7919u + 1u), when = intro_hash(band * 977u + 13u) & 255u;
            const int far = (r >> 8 & 3u) == 0;         /* one band in four is torn far, the rest a little */
            const int dx = (int)(((float)(int)(r & 255u) - 128.0f) / 128.0f * p * (far ? 48.0f : 10.0f));
            float q = p * 1.5f - (float)when / 255.0f * 0.5f;      /* the bands go at different moments, all of them by the end */
            int thr;
            q = q < 0 ? 0 : q > 1 ? 1 : q;
            thr = (int)(q * 64.0f + 0.5f);
            for (x = 0; x < GW; x++) {
                const int sx = x - dx;
                if (BAYER[y & 7][x & 7] < thr)          /* this dot of the picture is gone: the screen's own shows */
                    continue;
                s->p[y][x] = (uint8_t)(sx >= 0 && sx < GW ? fr[y * 16 + (sx >> 3)] >> (7 - (sx & 7)) & 1 : 0);
            }
        }
    }
    return 1;
}

static volatile int g_leave_ask;                        /* the page asked to leave (fd_leave_ask) */
int fd_ui_step(uint32_t now_ms)
{
    uint8_t p[4];
    lk_second(now_ms);
    pthread_mutex_lock(&g_mu);
    lk_begin(LKM_STEP);
    g_in_step = 1;
    x_view_freeze(1);                                   /* (a picture the controls read, SPECTRUM's marker: the one last worked out) */
    C.now = now_ms;
    while (ring_pop(&g_in, p)) {
        if ((p[0] >> 4) == 0 && ((p[0] & 0x0F) == 0x04 || (p[0] & 0x0F) == 0x06 || (p[0] & 0x0F) == 0x07))
            power_feed(p);
        if (intro_eats(p, now_ms))                      /* the picture at launch is there: what is done with the controls closes it, and is consumed */
            continue;
        c_midi(p);
    }
    c_tick(now_ms);
    mu_follow();
    x_view_freeze(0);
    g_in_step = 0;
    lk_end();
    pthread_mutex_unlock(&g_mu);
    lk_log(now_ms);
    if (!g_mu_thread)                                   /* a host with one thread to spare for it: MULTI's files are read here */
        mu_service();
    if (!g_intro_on && g_intro)                         /* its frames are let go of, outside the lock */
        free(g_intro), g_intro = 0;
    while (g_ndone)                                     /* what the controls' commands left: let go of here, outside the lock */
        fd_cmd_finish(&g_done[--g_ndone]);
    if (g_reload) {
        int t;
        g_reload = 0;
        for (t = 0; t < FD_NT; t++)
            load_track(t);
    }
    {
        int t, s;
        for (t = 0; t < FD_NT; t++) {
            const uint64_t w = __atomic_load_n(&g_want[t], __ATOMIC_ACQUIRE);
            __atomic_store_n(&g_reading[t], w, __ATOMIC_RELEASE);      /* (marked before it is taken: never neither) */
            __atomic_fetch_and(&g_want[t], ~w, __ATOMIC_ACQ_REL);
            for (s = 0; s < FD_NSLOT && w; s++)
                if (w >> s & 1 && !load_slot(t, s)) {   /* a sound a command named that cannot be read: said, here on the unit too */
                    app_lock();
                    snprintf(C.toast[0], sizeof C.toast[0], "CANNOT READ");
                    snprintf(C.toast[1], sizeof C.toast[1], "SAMPLE");
                    C.toast_until = now_ms + 1200u;
                    app_unlock();
                    say("Cannot read sample");
                }
            __atomic_store_n(&g_reading[t], 0, __ATOMIC_RELEASE);
        }
    }
    if (C.rec_ask) {                                    /* a recording asked for with the pads (core/ctl.c, Sampling Mode). Its memory,
                                                           a minute of it, is taken and made silent here, outside the lock the sound
                                                           is made under; only the command itself is given under it */
        fd_cmd k;
        fd_prep p;
        fd_reply r;
        int ok;
        memset(&k, 0, sizeof k), memset(&r, 0, sizeof r);
        k.op = FC_AUDIO_REC, k.flags = FD_CF_CONT, k.t = (int16_t)C.rec_t, k.c = (int16_t)C.rec_c, k.dv = -1, k.pad = (int16_t)C.rec_slot, k.a = 1, k.b = C.rec_ask - 1, k.v = (float)C.rec_rn;
        fd_cmd_prepare(&k, 0, 0, &p);
        cmd_lock();
        ok = fd_cmd_apply2(&k, 0, 0, &p, &r);
        C.rec_ask = 0;
        c_rec_asked(ok, r.err);
        app_unlock();
        fd_cmd_finish(&p);
    }
    if (C.grab_ask) {                                   /* a Grab asked for (docs/M0-AUDIT.md 99): the bars are copied out of the ring and stored here, outside the lock */
        fd_cmd k;
        fd_prep p;
        fd_reply r;
        int ok;
        memset(&k, 0, sizeof k), memset(&r, 0, sizeof r);
        k.op = FC_GRAB, k.t = (int16_t)C.grab_t, k.c = -1, k.dv = -1, k.pad = -1, k.a = C.grab_ask - 1, k.b = C.grab_bars;
        fd_cmd_prepare(&k, 0, 0, &p);
        cmd_lock();
        fd_cmd_undo_name("GRAB");
        ok = fd_cmd_apply2(&k, 0, 0, &p, &r);
        C.grab_ask = 0;
        c_grab_done(ok, r.result, r.err);
        app_unlock();
        fd_cmd_finish(&p);
    }
    lib_step();
    warm_step();
    proj_step();
    report_step();
    if (g_speech_kept != P.speech || g_pads_kept != c_padfn_pack() || g_more_kept != c_more_pack()) {                    /* how it speaks is the host's own and no project's (docs/M0-AUDIT.md 46): kept in a file of
                                                           its own when it changes, whoever changed it, here where files may be written */
        const int mode = P.speech;
        g_pads_kept = c_padfn_pack();
        g_more_kept = c_more_pack();
        st_settings_keep(mode, g_pads_kept, g_more_kept);            /* (a host with no data folder keeps nothing, and is not asked again each step) */
        g_speech_kept = mode;
    }
    if (!g_save_else && (fd_rec_waiting() || fd_bake_waiting())) {             /* with no server beside it (the simulator), a recording that has ended is put away here */
        app_lock();
        fd_rec_settle();
        app_unlock();
    }
    if (C.load_all) {
        const int t = C.load_all - 1;
        C.load_all = 0;
        if (t >= 0 && t < FD_NT)
            load_track(t);
    }
    d_trash_empty();                                    /* sounds that pads no longer hold: freed here, never where the sound is made */
    x_provide();                                        /* a large effect's state, ready for the next one made */
    if (st_dirty(now_ms)) {
        if (g_save_else)
            g_save_want = 1;                            /* another thread writes it, from its own copy: nothing is copied here */
        else {
            app_lock();
            g_shadow = P;
            app_unlock();
            pthread_mutex_lock(&g_wmu);
            st_save(&g_shadow);
            pthread_mutex_unlock(&g_wmu);
        }
    }
    return c_leave() ? c_leave() : g_leave_ask;
}
/* The FM-1 control surface (core/fm1.h): its events, then its screen and lights, all in one hold of the lock, as
 * fd_ui_step holds it. The host's link calls it from the control thread */
int fd_fm1(const fm1_ev *ev, int n, uint16_t *rgb565, uint8_t leds[FM1_NLED], int *play_green, uint32_t now_ms)
{
    int i;
    pthread_mutex_lock(&g_mu);
    lk_begin(LKM_FM1);
    g_in_step = 1;
    C.now = now_ms;
    for (i = 0; i < n; i++)
        fm1_event(&ev[i]);
    if (rgb565) {
        x_view_freeze(1);
        fm1_draw(0, now_ms);
        x_view_freeze(0);
    }
    if (leds)
        fm1_leds(leds, play_green);
    g_in_step = 0;
    lk_end();
    pthread_mutex_unlock(&g_mu);
    if (rgb565)                                         /* (the 240 x 240 copy outside the lock: the audio thread takes it each block) */
        fm1_expand(rgb565);
    return rgb565 != 0;
}
void fd_fm1_linked(int on)
{
    app_lock();
    fm1_linked(on);
    app_unlock();
}
int fd_fm1_wanted(void) { return fd_host_fm1; }
/* what came into the FM-1's MIDI jack (RemoteFM1's MIDI_IN: whole messages, each with its status byte): the notes and
 * controls as MIDI from outside, named FD_MIDI_FM1, so only a track that chose it hears them */
void fd_fm1_midi_in(const uint8_t *b, int n)
{
    int i = 0;
    app_lock();
    g_in_step = 1;
    while (i < n) {
        const int st = b[i], hi = st & 0xF0, len = st >= 0xF0 ? 1 : hi == 0xC0 || hi == 0xD0 ? 2 : 3;
        if (!(st & 0x80) || i + len > n) {
            i++;
            continue;
        }
        if (st < 0xF0) {
            fd_cmd k = { FC_MIDI_IN, 0, 0, (int16_t)C.trk, -1, -1, -1, st, len > 1 ? b[i + 1] : 0, len > 2 ? b[i + 2] : 0, 0 };
            fd_ctl_cmd(&k, FD_MIDI_FM1, (int)strlen(FD_MIDI_FM1), 0);
        }
        i += len;
    }
    g_in_step = 0;
    app_unlock();
}

/* The page's EXIT TO MOVE (plat/net/serve.c, message 7). The server's thread never touches the engine or the control
 * state: it only raises this, and the control thread's next step leaves as Setup's EXIT does (the project kept as
 * every leaving keeps it). */
void fd_leave_ask(void) { g_leave_ask = 1; }

int fd_frame(uint8_t packed[1024], uint32_t now_ms)
{
    int changed, prime;
    /* The pictures the screen showed last time (a SPECTRUM's transform, EQ 8's, a SCOPE's wave) are worked out afresh
     * first, with the lock given back: never while the sound waits (core/fx.c x_view_freeze, docs/M0-AUDIT.md 160).
     * Meanwhile no page's command is applied, the devices are the project's as it stands, and nothing given back is
     * freed, so no device is taken away under it. Where one of those does not hold, the last pictures stay a frame. */
    pthread_mutex_lock(&g_mu);
    lk_begin(LKM_DRAW);
    prime = x_view_wants() && x_plan_current();
    if (prime) {
        fd_cross_hold(1);
        lk_end();
        pthread_mutex_unlock(&g_mu);
        if (d_trash_hold())
            x_view_prime(), d_trash_release();
        pthread_mutex_lock(&g_mu);
        lk_begin(LKM_DRAW);
        fd_cross_hold(-1);
    }
    x_view_wants_clear();
    x_view_freeze(1);
    if (g_intro_on != 1 && g_intro_on != 2)
        ui_draw(&g_scr, now_ms);
    if (g_intro_on)                                     /* the picture at launch: whole, or dissolving over what was just drawn */
        intro_draw(&g_scr, now_ms);
    leds_update(now_ms);
    x_view_freeze(0);
    if (g_lk_wait_us) {                                 /* (for the checks: a draw that takes a known time) */
        const uint64_t until = lk_us() + g_lk_wait_us;
        g_lk_wait_us = 0;
        while (lk_us() < until)
            ;
    }
    lk_end();
    pthread_mutex_unlock(&g_mu);
    g_pack(&g_scr, packed);
    changed = !g_have_prev || memcmp(packed, g_prev, 1024) != 0;
    memcpy(g_prev, packed, 1024);
    g_have_prev = 1;
    return changed;
}

void fd_test_speech(int mode) { P.speech = (uint8_t)mode; }
/* for the checks: a command as another client would give it (a page beside the unit) */
int fd_test_cmd(int op, int t, int c, int a, int b)
{
    fd_cmd k;
    fd_reply r;
    int ok;
    memset(&k, 0, sizeof k);
    k.op = (uint16_t)op, k.t = (int16_t)t, k.c = (int16_t)c, k.dv = -1, k.pad = -1, k.a = a, k.b = b;
    cmd_lock();
    ok = fd_cmd_apply(&k, 0, 0, &r);
    app_unlock();
    return ok;
}

/* .. with every field, and a blob of text (the arranger's tests lay a named clip: M0-AUDIT 620) */
int fd_test_cmd2(int op, int t, int c, int a, int b, int d, float v, const char *blob)
{
    fd_cmd k;
    fd_reply r;
    int ok;
    memset(&k, 0, sizeof k);
    k.op = (uint16_t)op, k.t = (int16_t)t, k.c = (int16_t)c, k.dv = -1, k.pad = -1, k.a = a, k.b = b, k.d = d, k.v = v;
    cmd_lock();
    ok = fd_cmd_apply(&k, blob, blob ? (int)strlen(blob) : 0, &r);
    app_unlock();
    return ok;
}
int fd_test_sound(int t, int place, const char *path, int at)      /* path: a place given a file, as PAD_FILE; else that place laid on the timeline (AUDIO_LAY, 565): its result */
{
    fd_cmd k;
    fd_reply r;
    memset(&k, 0, sizeof k);
    k.op = (uint16_t)(path ? FC_PAD_FILE : FC_AUDIO_LAY), k.t = (int16_t)t, k.c = -1, k.dv = -1, k.pad = -1, k.a = path ? place : at, k.b = path ? 0 : place;
    cmd_lock();
    if (!fd_cmd_apply(&k, path, path ? (int)strlen(path) : 0, &r))
        r.result = -1;
    app_unlock();
    return r.result;
}
int fd_say_take(char *out, int cap) { return say_take(out, cap); }
int fd_speech_open(void) { return say_open(); }

void fd_describe(char *out, int cap)
{
    app_lock();
    c_describe(out, cap);
    app_unlock();
}
