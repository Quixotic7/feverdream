/* SPDX-License-Identifier: MIT */
/* Schwung's contract with its speech program, `schwung-tts`: the layout of the shared memory /schwung-tts, version 1.
 * Restated field for field from Schwung's src/host/tts_shm.h (MIT, Copyright (c) 2025-2026 Charles Vestal), which
 * also says why speech is a program of its own. Whoever asks (Schwung's shim; here voice.c) writes the request block
 * and reads the ring; the sidecar reads the request, publishes the settings it loaded, and fills the ring. */
#ifndef FD_TTS_SHM_H
#define FD_TTS_SHM_H
#include <stdint.h>

#define TTS_SHM_MAGIC 0x31535454u   /* "TTS1" */
#define TTS_SHM_VERSION 1
#define TTS_SHM_TEXT_LEN 8192
#define TTS_SHM_RING_SAMPLES 32768u
typedef struct {
    int32_t enabled;
    int32_t volume;   /* 0..100 */
    int32_t engine;   /* 0 eSpeak, 1 Flite */
    float speed;
    float pitch;      /* Hz */
} tts_settings_t;
typedef struct {
    uint32_t magic;
    uint32_t version;
    /* the asker -> the sidecar (a seqlock: req_seq is odd while it is being written) */
    volatile uint32_t req_seq;
    uint32_t speak_count;
    tts_settings_t want;
    char text[TTS_SHM_TEXT_LEN];
    /* the sidecar -> the asker */
    volatile uint32_t sidecar_pid;
    volatile uint32_t state_seq;
    tts_settings_t state;
    volatile uint32_t discard_until;
    volatile uint32_t speak_ack;
    /* the ring of sound (one writer, one reader; counters that only go up) */
    volatile uint32_t audio_write;
    volatile uint32_t audio_read;
    int16_t ring[TTS_SHM_RING_SAMPLES];
} tts_shm_t;
_Static_assert(sizeof(tts_shm_t) == 73808, "Schwung's tts_shm_t (version 1) is 73808 bytes");

#endif
