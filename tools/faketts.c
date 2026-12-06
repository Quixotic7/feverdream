/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* A stand-in for Schwung's speech program, for tools/voicetest.c: it keeps the sidecar's side of the contract
 * (plat/move/tts_shm.h) as Schwung's src/host/tts_sidecar.c does, and makes a tone where that makes speech.
 *
 *   fd-faketts                  with FD_FAKETTS_SHM the segment's name and FD_FAKETTS_DIR a folder of its own
 *
 * What it does that the check can see: each utterance it is asked for is a line added to DIR/spoken.txt; its sound is
 * a steady level of 1000 times the utterance's number (so whose sound a frame is can be told), 300 frames for each
 * character; and, as the real one does, a request that says "enabled" when its own setting was off makes it write
 * DIR/screen_reader_state.txt as "1". It leaves when it is told to, or when its parent has gone. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include "tts_shm.h"

#define FILL_AHEAD 8192u
static volatile sig_atomic_t running = 1;
static void on_term(int s) { (void)s; running = 0; }

int main(void)
{
    const char *name = getenv("FD_FAKETTS_SHM"), *dir = getenv("FD_FAKETTS_DIR");
    const pid_t parent = getppid();
    char path[600], text[TTS_SHM_TEXT_LEN];
    tts_shm_t *shm = 0;
    uint32_t last_speak, last_seq, left = 0, nth = 0, w;
    int i, fd, enabled = 0, level = 0;
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);
    if (!name || !dir)
        return 2;
    for (i = 0; i < 200 && !shm; i++) {
        if ((fd = shm_open(name, O_RDWR, 0666)) >= 0) {
            shm = mmap(0, sizeof *shm, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            close(fd);
            if (shm == MAP_FAILED || shm->magic != TTS_SHM_MAGIC || shm->version != TTS_SHM_VERSION)
                shm = 0;
        }
        if (!shm)
            usleep(20000);
    }
    if (!shm)
        return 1;
    if (getenv("FD_FAKETTS_MUTE"))                      /* a sidecar that starts and never says what it loaded */
        while (running && getppid() == parent)
            usleep(20000);
    last_speak = shm->speak_count, last_seq = shm->req_seq;
    shm->sidecar_pid = (uint32_t)getpid();
    shm->discard_until = shm->audio_write;
    __atomic_store_n(&shm->speak_ack, last_speak, __ATOMIC_RELEASE);
    shm->state.enabled = 0, shm->state.volume = 65, shm->state.engine = 0, shm->state.speed = 1.0f, shm->state.pitch = 95.0f;
    __atomic_store_n(&shm->state_seq, shm->state_seq + 1, __ATOMIC_RELEASE);
    w = shm->audio_write;
    while (running && getppid() == parent) {
        const uint32_t s0 = __atomic_load_n(&shm->req_seq, __ATOMIC_ACQUIRE);
        if (!(s0 & 1) && s0 != last_seq) {
            const tts_settings_t want = shm->want;
            const uint32_t count = shm->speak_count;
            memcpy(text, shm->text, sizeof text);
            text[sizeof text - 1] = 0;
            if (__atomic_load_n(&shm->req_seq, __ATOMIC_ACQUIRE) == s0) {
                last_seq = s0;
                if (want.enabled && !enabled) {         /* the real one saves its setting when it is switched on */
                    FILE *f;
                    snprintf(path, sizeof path, "%s/screen_reader_state.txt", dir);
                    if ((f = fopen(path, "w")))
                        fputs("1", f), fclose(f);
                    enabled = 1;
                }
                if (count != last_speak) {
                    FILE *f;
                    last_speak = count;
                    snprintf(path, sizeof path, "%s/spoken.txt", dir);
                    if ((f = fopen(path, "a")))
                        fprintf(f, "%s\n", text), fclose(f);
                    nth++;
                    left = (uint32_t)strlen(text) * 300u, level = (int)(nth * 1000u);   /* a new utterance cuts the one before */
                    shm->discard_until = shm->audio_write;
                    __atomic_store_n(&shm->speak_ack, last_speak, __ATOMIC_RELEASE);
                }
            }
        }
        while (left) {                                  /* the ring kept filled a little ahead of its reader, no further */
            const uint32_t used = w - __atomic_load_n(&shm->audio_read, __ATOMIC_ACQUIRE);
            if (used >= FILL_AHEAD && used <= TTS_SHM_RING_SAMPLES)
                break;
            shm->ring[w & (TTS_SHM_RING_SAMPLES - 1)] = (int16_t)level;
            shm->ring[(w + 1) & (TTS_SHM_RING_SAMPLES - 1)] = (int16_t)level;
            w += 2, left--;
            __atomic_store_n(&shm->audio_write, w, __ATOMIC_RELEASE);
        }
        usleep(2000);
    }
    shm->sidecar_pid = 0;
    return 0;
}
