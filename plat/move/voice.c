/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The words, spoken: see voice.h. The shared memory's layout is Schwung's (tts_shm.h here restates it); the request
 * and the ring are handled as Schwung's shim side handles them (its src/host/tts_client.c). The whole is RemoteFM1's
 * announce.c, cut to what Feverdream needs. */
#define _GNU_SOURCE
#include "voice.h"

#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

#include "tts_shm.h"

#define DEF_SIDECAR "/data/UserData/schwung/schwung-tts"
#define DEF_SHM "/schwung-tts"
#define DEF_CONFIG "/data/UserData/schwung/config"
#define READY_MS 10000u        /* the sidecar's settings: this long at most */
#define MAX_WAIT_MS 1500u      /* words wait at most this long for a quiet moment */
#define EV_MAX 600
#define VAL_MAX 300

static tts_shm_t *g_shm;
static void (*g_log)(const char *line);
static int g_on;               /* the sidecar is running, or starting */
static int g_ready;            /* it has published its settings */
static pid_t g_pid = -1;
static uint32_t g_seen_state, g_start_ms, g_check_ms;
static tts_settings_t g_want;
static tts_settings_t g_user;  /* the player's settings from Schwung's shadow_config.json (1.9 and later), when it has them */
static int g_user_set;
static uint32_t g_count, g_count0;             /* speak_count: ours now, and as we found it */
static volatile uint32_t g_speak;              /* .. as the audio thread sees it */
static volatile int g_mix_on;                  /* the audio thread may read the ring */
static uint32_t g_debounce = 300;
static char g_ev[EV_MAX], g_val[VAL_MAX];      /* waiting: the events (joined), the value (the latest) */
static uint32_t g_first_ms, g_last_ms;
static uint32_t g_said;
static volatile uint32_t g_mixed;
static volatile int g_peak;
static int g_open;             /* words may be said now */
static volatile int g_hush;    /* speech closed: the audio thread drops the ring until the next utterance */
/* the sidecar's screen_reader_state.txt as it was: a request with "enabled" makes the sidecar save it as on (Schwung's
 * tts_engine_*.c, set_enabled), so it is put back once the sidecar has acted on the request, and again at the end */
static char g_state_path[512], g_state_was[16];
static int g_state_had, g_state_restore;

static void logf_(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void logf_(const char *fmt, ...)
{
    char line[900];
    va_list ap;
    if (!g_log)
        return;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    g_log(line);
}

static uint32_t mono_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u);
}

static int read_file(const char *path, char *buf, size_t cap)
{
    FILE *f = fopen(path, "r");
    size_t n;
    if (!f)
        return -1;
    n = fread(buf, 1, cap - 1, f);
    fclose(f);
    buf[n] = 0;
    return (int)n;
}

/* a key's value in a flat JSON file: its text after the colon (NULL: not there) */
static const char *jkey(const char *buf, const char *key)
{
    char k[64];
    const char *p;
    snprintf(k, sizeof k, "\"%s\"", key);
    if (!(p = strstr(buf, k)) || !(p = strchr(p + strlen(k), ':')))
        return NULL;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
        p++;
    return p;
}

/* Schwung 1.9's Global Settings > Screen Reader keeps the player's voice in shadow_config.json, beside config/. Its
 * engine, volume, speed and pitch are taken from there when it has them, and its Speak Delay. Whether Schwung's own
 * screen reader is on is not asked: Feverdream's Speech setting decides */
static void user_settings(const char *dir)
{
    char path[512], buf[8192];
    const char *v;
    snprintf(path, sizeof path, "%s/../shadow_config.json", dir);
    if (read_file(path, buf, sizeof buf) <= 0 || !jkey(buf, "screen_reader_enabled"))
        return;
    memset(&g_user, 0, sizeof g_user);
    g_user.enabled = 1;
    g_user.engine = (v = jkey(buf, "screen_reader_engine")) && !strncmp(v, "\"flite\"", 7) ? 1 : 0;
    g_user.volume = (v = jkey(buf, "screen_reader_volume")) ? atoi(v) : 70;
    g_user.speed = (v = jkey(buf, "screen_reader_speed")) ? (float)atof(v) : 1.0f;
    g_user.pitch = (v = jkey(buf, "screen_reader_pitch")) ? (float)atof(v) : 110.0f;
    if (g_user.volume < 0 || g_user.volume > 100)
        g_user.volume = 70;
    if ((v = jkey(buf, "tts_debounce_ms"))) {
        const int d = atoi(v);
        g_debounce = (uint32_t)(d < 0 ? 0 : d > 1000 ? 1000 : d);
    }
    g_user_set = 1;
}

int voice_start(const voice_cfg *cfg)
{
    const char *side = cfg && cfg->sidecar ? cfg->sidecar : DEF_SIDECAR;
    const char *name = cfg && cfg->shm ? cfg->shm : DEF_SHM;
    const char *dir = cfg && cfg->config_dir ? cfg->config_dir : DEF_CONFIG;
    char path[512], buf[2048];
    struct stat st;
    int fd;
    g_log = cfg ? cfg->log : 0;
    g_ready = g_user_set = g_state_restore = g_open = 0;        /* (started again in one program: from the beginning) */
    g_said = 0, g_mixed = 0, g_peak = 0, g_debounce = 300;
    g_ev[0] = g_val[0] = 0;
    snprintf(g_state_path, sizeof g_state_path, "%s/screen_reader_state.txt", dir);
    g_state_had = read_file(g_state_path, g_state_was, sizeof g_state_was) >= 0;
    user_settings(dir);
    snprintf(path, sizeof path, "%s/tts.json", dir);
    if (!g_user_set && read_file(path, buf, sizeof buf) > 0) {      /* the shim's own delay, where the newer file is not there */
        const char *p = strstr(buf, "\"debounce_ms\"");
        if (p && (p = strchr(p, ':'))) {
            const int v = atoi(p + 1);
            g_debounce = (uint32_t)(v < 0 ? 0 : v > 1000 ? 1000 : v);
        }
    }
    if (access(side, X_OK) != 0) {
        logf_("voice: no %s (Schwung's speech): nothing will be spoken", side);
        return 0;
    }
    fd = shm_open(name, O_CREAT | O_RDWR, 0666);
    if (fd < 0) {
        logf_("voice: %s: %s: nothing will be spoken", name, strerror(errno));
        return 0;
    }
    (void)fchmod(fd, 0666);                             /* (as Schwung makes its segments: either user opens it next time) */
    if (fstat(fd, &st) != 0 || ((size_t)st.st_size < sizeof(tts_shm_t) && ftruncate(fd, sizeof(tts_shm_t)) != 0)) {
        logf_("voice: %s: %s: nothing will be spoken", name, strerror(errno));
        close(fd);
        return 0;
    }
    g_shm = mmap(NULL, sizeof(tts_shm_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (g_shm == MAP_FAILED) {
        g_shm = NULL;
        logf_("voice: %s: mmap: %s: nothing will be spoken", name, strerror(errno));
        return 0;
    }
    g_shm->version = TTS_SHM_VERSION;
    __atomic_store_n(&g_shm->magic, TTS_SHM_MAGIC, __ATOMIC_RELEASE);
    g_seen_state = __atomic_load_n(&g_shm->state_seq, __ATOMIC_ACQUIRE);
    {   /* the sidecar, our child: a session of its own, the default signals, our stderr (the log) */
        posix_spawnattr_t at;
        posix_spawn_file_actions_t fa;
        sigset_t none, def;
        char *argv[] = { (char *)"schwung-tts", NULL };
        int rc;
        sigemptyset(&none);
        sigemptyset(&def);
        sigaddset(&def, SIGPIPE);
        sigaddset(&def, SIGTERM);
        sigaddset(&def, SIGINT);
        posix_spawnattr_init(&at);
        posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
        posix_spawnattr_setsigmask(&at, &none);
        posix_spawnattr_setsigdefault(&at, &def);
        posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
        rc = posix_spawn(&g_pid, side, &fa, &at, argv, environ);
        posix_spawn_file_actions_destroy(&fa);
        posix_spawnattr_destroy(&at);
        if (rc != 0) {
            logf_("voice: %s: %s: nothing will be spoken", side, strerror(rc));
            munmap(g_shm, sizeof(tts_shm_t));
            g_shm = NULL;
            g_pid = -1;
            return 0;
        }
    }
#ifdef __linux__
    {   /* the sound has core 3 to itself: the sidecar, which works hard for a moment at each utterance, stays off it */
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(0, &set), CPU_SET(1, &set), CPU_SET(2, &set);
        (void)sched_setaffinity(g_pid, sizeof set, &set);
    }
#endif
    g_on = 1;
    g_start_ms = g_check_ms = mono_ms();
    logf_("voice: %s started (pid %d), %s, words wait %u ms", side, (int)g_pid, name, g_debounce);
    return 1;
}

/* the state file as it was before the sidecar saved it as on (it saves it before it acts on the request) */
static void state_restore(void)
{
    FILE *f;
    if (!g_state_restore)
        return;
    g_state_restore = 0;
    if (!g_state_had) {
        unlink(g_state_path);
    } else if ((f = fopen(g_state_path, "w"))) {
        fputs(g_state_was, f);
        fclose(f);
    }
    logf_("voice: Schwung's screen_reader_state.txt put back as it was");
}

static void off(const char *why)
{
    logf_("voice: off: %s", why);
    g_on = 0;
    __atomic_store_n(&g_mix_on, 0, __ATOMIC_RELEASE);
}

/* the request block, as the shim writes it (one writer: the control thread) */
static void publish(const char *text)
{
    const uint32_t seq = g_shm->req_seq;
    size_t n = strlen(text);
    __atomic_store_n(&g_shm->req_seq, seq + 1, __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    if (n > TTS_SHM_TEXT_LEN - 1)
        n = TTS_SHM_TEXT_LEN - 1;
    g_shm->want = g_want;
    memcpy(g_shm->text, text, n);
    g_shm->text[n] = 0;
    g_shm->speak_count = ++g_count;
    __atomic_store_n(&g_shm->req_seq, seq + 2, __ATOMIC_RELEASE);
    __atomic_store_n(&g_speak, g_count, __ATOMIC_RELEASE);
    g_said++;
    __atomic_store_n(&g_hush, 0, __ATOMIC_RELEASE);     /* (the ring's old sound is dropped until the sidecar answers) */
}

static void speak_pending(void)
{
    char t[EV_MAX + VAL_MAX + 4];
    snprintf(t, sizeof t, "%s%s%s", g_ev, g_ev[0] && g_val[0] ? ". " : "", g_val);
    g_ev[0] = g_val[0] = 0;
    if (!t[0])
        return;
    logf_("voice: \"%s\"", t);
    publish(t);
}

void voice_open(int open)
{
    open = open ? 1 : 0;
    if (open == g_open)
        return;
    g_open = open;
    if (open || !g_on)
        return;
    /* closed (the wheel let go, Off chosen): what waits is dropped, what is playing is cut off. The sidecar has no
     * stop (an empty text is not spoken and cancels nothing), so the audio thread drops its ring */
    g_ev[0] = g_val[0] = 0;
    __atomic_store_n(&g_hush, 1, __ATOMIC_RELEASE);
}

void voice_say(const char *text, int always)
{
    const uint32_t now = mono_ms();
    if (!g_on || !text || !text[0] || (!always && !g_open))
        return;
    if (!g_ev[0] && !g_val[0])
        g_first_ms = now;
    g_last_ms = now;
    if (strchr(text, ':')) {                            /* a value: it replaces the one still waiting */
        snprintf(g_val, sizeof g_val, "%s", text);
        return;
    }
    g_val[0] = 0;                                       /* (a value before an event is stale: the event changed what it was about) */
    {
        const size_t e = strlen(g_ev), n = strlen(text);
        if (e >= n && !strcmp(g_ev + e - n, text) && (e == n || g_ev[e - n - 1] == ' '))
            return;                                     /* (the same event again) */
        if (e && e + 2 + n < sizeof g_ev)
            memcpy(g_ev + e, ". ", 3);
        else if (e)                                     /* (too many: the newest win) */
            g_ev[0] = 0;
        strncat(g_ev, text, sizeof g_ev - strlen(g_ev) - 1);
    }
}

void voice_tick(void)
{
    uint32_t now;
    if (!g_on)
        return;
    now = mono_ms();
    if (now - g_check_ms >= 500u) {                     /* is the sidecar still there */
        int status;
        g_check_ms = now;
        if (g_pid > 0 && waitpid(g_pid, &status, WNOHANG) == g_pid) {
            g_pid = -1;
            off("the sidecar left");
            return;
        }
    }
    if (!g_ready) {
        const uint32_t s = __atomic_load_n(&g_shm->state_seq, __ATOMIC_ACQUIRE);
        if (s == g_seen_state) {
            if (now - g_start_ms > READY_MS)
                off("the sidecar never published its settings");
            return;
        }
        g_seen_state = s;
        g_want = g_shm->state;                          /* (restated as they are: nothing of the player's is changed or saved) */
        if (g_user_set) {                               /* Schwung 1.9: the player's own settings, as the shim would pass them */
            g_want.engine = g_user.engine, g_want.volume = g_user.volume;
            g_want.speed = g_user.speed, g_want.pitch = g_user.pitch;
        }
        /* enabled always: Feverdream's Speech setting says when words come (the sidecar's own setting may be off).
         * The sidecar then saves its state file as on: put back after the first request (state_restore) */
        g_state_restore = !g_want.enabled;
        g_want.enabled = 1;
        g_count = g_count0 = g_shm->speak_count;
        __atomic_store_n(&g_speak, g_count, __ATOMIC_RELEASE);
        g_ready = 1;
        logf_("voice: ready: %s, volume %d, speed %.2f, pitch %.0f%s", g_want.engine == 1 ? "Flite" : "eSpeak", g_want.volume, (double)g_want.speed,
              (double)g_want.pitch, g_state_restore ? " (Schwung's own screen reader is off)" : "");
        __atomic_store_n(&g_mix_on, 1, __ATOMIC_RELEASE);
    }
    if (g_state_restore && g_said && __atomic_load_n(&g_shm->speak_ack, __ATOMIC_ACQUIRE) == g_count)
        state_restore();                                /* (the sidecar acted on our first request: it saved its state then) */
    if ((g_ev[0] || g_val[0]) && (now - g_last_ms >= g_debounce || now - g_first_ms >= MAX_WAIT_MS))
        speak_pending();
}

/* the frames the ring holds of the utterance asked for last (the shim's ring_avail: what the sidecar pushed before it
 * acted on the newest request is the utterance before, and is dropped) */
static uint32_t ring_avail(uint32_t *rd)
{
    static uint32_t seen_ack;
    uint32_t r = g_shm->audio_read, avail;
    const uint32_t ack = __atomic_load_n(&g_shm->speak_ack, __ATOMIC_ACQUIRE);
    const uint32_t w = __atomic_load_n(&g_shm->audio_write, __ATOMIC_ACQUIRE);
    const uint32_t want = __atomic_load_n(&g_speak, __ATOMIC_ACQUIRE);
    if (ack != want) {
        r = w;
        avail = 0;
    } else {
        if (ack != seen_ack) {
            const uint32_t du = g_shm->discard_until;
            if ((int32_t)(du - r) > 0)
                r = du;
            seen_ack = ack;
        }
        avail = w - r;
        if (avail > TTS_SHM_RING_SAMPLES) {             /* (the sidecar started again under us) */
            r = w;
            avail = 0;
        }
    }
    if (r != g_shm->audio_read)
        __atomic_store_n(&g_shm->audio_read, r, __ATOMIC_RELEASE);
    *rd = r;
    return avail / 2;
}

void voice_mix(int16_t *out, int frames, int percent)
{
    uint32_t r, n, i;
    int pk = g_peak;
    if (!__atomic_load_n(&g_mix_on, __ATOMIC_ACQUIRE) || frames <= 0)
        return;
    if (__atomic_load_n(&g_hush, __ATOMIC_ACQUIRE)) {   /* (speech closed: what the sidecar still pushes is dropped) */
        __atomic_store_n(&g_shm->audio_read, __atomic_load_n(&g_shm->audio_write, __ATOMIC_ACQUIRE), __ATOMIC_RELEASE);
        return;
    }
    n = ring_avail(&r);
    if (!n)
        return;
    if (n > (uint32_t)frames)
        n = (uint32_t)frames;
    percent = percent < 0 ? 0 : percent > 100 ? 100 : percent;
    for (i = 0; i < 2 * n; i++) {
        const int s = g_shm->ring[(r + i) & (TTS_SHM_RING_SAMPLES - 1)];
        const int32_t v = out[i] + s * percent / 100;
        if ((s < 0 ? -s : s) > pk)
            pk = s < 0 ? -s : s;
        out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    __atomic_store_n(&g_shm->audio_read, r + 2 * n, __ATOMIC_RELEASE);
    g_mixed += n;
    g_peak = pk;
}

void voice_stop(void)
{
    if (g_on && g_ready && (g_ev[0] || g_val[0]))
        speak_pending();
    __atomic_store_n(&g_mix_on, 0, __ATOMIC_RELEASE);
    if (g_pid > 0) {
        int status, k;
        /* the last request delivered (the sidecar acts on it within some 5 ms) */
        for (k = 0; g_shm && k < 40 && __atomic_load_n(&g_shm->speak_ack, __ATOMIC_ACQUIRE) != g_count; k++)
            usleep(10000);
        kill(g_pid, SIGTERM);
        for (k = 0; k < 50 && waitpid(g_pid, &status, WNOHANG) != g_pid; k++)
            usleep(10000);
        if (k == 50) {
            kill(g_pid, SIGKILL);
            waitpid(g_pid, &status, 0);
        }
        g_pid = -1;
    }
    state_restore();
    if (g_shm)
        munmap(g_shm, sizeof(tts_shm_t));               /* (the segment stays: it is the shim's when Move is back) */
    g_shm = NULL;
    g_on = g_ready = 0;
}

void voice_stats(int *ready, uint32_t *said, uint32_t *acked, uint32_t *mixed, int *peak)
{
    *ready = g_on && g_ready;
    *said = g_said;
    *acked = g_shm && g_ready ? __atomic_load_n(&g_shm->speak_ack, __ATOMIC_ACQUIRE) - g_count0 : 0;
    *mixed = g_mixed;
    *peak = g_peak;
}
