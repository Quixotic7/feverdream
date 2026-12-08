/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the Move host's voice (plat/move/voice.c, docs/M0-AUDIT.md 34) on this computer, against a stand-in for
 * Schwung's speech program (tools/faketts.c) that keeps the same contract and makes a tone where that makes speech.
 * What it shows is that Feverdream keeps its side: the sidecar started and waited for, words held back a moment and
 * joined, an utterance cut by the next, the ring mixed at the level asked, speech closed and opened, and Schwung's
 * own file put back. What it cannot show is the real program on the Move, or a word understood by an ear.
 *
 *   fd-voicetest PATH_OF_FAKETTS */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "voice.h"

static int failed;
static char d[700], g_logged[4000];
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static void logline(const char *line)
{
    const size_t n = strlen(g_logged);
    snprintf(g_logged + n, sizeof g_logged - n, "%s\n", line);
}
static char DIR[300], SHM[40];
static void put(const char *file, const char *text)
{
    char p[400];
    FILE *f;
    snprintf(p, sizeof p, "%s/%s", DIR, file);
    if ((f = fopen(p, "w")))
        fputs(text, f), fclose(f);
}
static const char *get(const char *file)
{
    static char buf[2000];
    char p[400];
    FILE *f;
    size_t n = 0;
    snprintf(p, sizeof p, "%s/%s", DIR, file);
    if ((f = fopen(p, "r")))
        n = fread(buf, 1, sizeof buf - 1, f), fclose(f);
    buf[n] = 0;
    return f ? buf : "(no file)";
}
/* the host's loop for ms: its tick every two milliseconds and, as its audio thread does, a block mixed every 2.9.
 * What was mixed is added up by its level: loud[k] is frames at the level of utterance k (k * 1000 * percent / 100) */
static long loud[12], frames_heard;
static void run(int ms, int percent)
{
    int t, i;
    for (t = 0; t < ms * 1000; t += 2900) {
        int16_t out[256];
        memset(out, 0, sizeof out);
        voice_tick();
        voice_mix(out, 128, percent);
        for (i = 0; i < 128; i++)
            if (out[i * 2]) {
                const int k = percent ? out[i * 2] * 100 / percent / 1000 : 0;
                frames_heard++;
                if (k >= 0 && k < 12)
                    loud[k]++;
            }
        usleep(2900);
    }
}
static void forget(void) { memset(loud, 0, sizeof loud), frames_heard = 0; }

int main(int argc, char **argv)
{
    static const char LONG[] = "A long line of words that would take a good while to say, were it left to finish";
    voice_cfg cfg;
    uint32_t said, acked, mixed, mixed0;
    int ready, peak, i;
    if (argc < 2)
        return 2;
    snprintf(DIR, sizeof DIR, "build/voicetest");
    mkdir("build", 0777), mkdir(DIR, 0777);
    snprintf(SHM, sizeof SHM, "/fd-voicetest-%d", (int)getpid() % 10000);
    setenv("FD_FAKETTS_SHM", SHM, 1), setenv("FD_FAKETTS_DIR", DIR, 1);
    put("screen_reader_state.txt", "0");                /* Schwung's own screen reader: off */
    put("tts.json", "{ \"engine\": \"espeak\", \"speed\": 1.00, \"pitch\": 95.0, \"volume\": 65, \"debounce_ms\": 120 }");
    unlink("build/voicetest/spoken.txt");
    memset(&cfg, 0, sizeof cfg);
    cfg.sidecar = "build/voicetest/no-such-program", cfg.shm = SHM, cfg.config_dir = DIR, cfg.log = logline;

    ok("with no speech program there, nothing is started and it says so", voice_start(&cfg) == 0 && strstr(g_logged, "nothing will be spoken"), g_logged);

    cfg.sidecar = argv[1];
    g_logged[0] = 0;
    i = voice_start(&cfg);
    run(600, 100);
    voice_stats(&ready, &said, &acked, &mixed, &peak);
    snprintf(d, sizeof d, "started: %s; ready after its settings came: %s; the log: %s", i ? "yes" : "NO", ready ? "yes" : "NO", strstr(g_logged, "ready:") ? strstr(g_logged, "ready:") : "(nothing)");
    for (i = 0; d[i]; i++)
        if (d[i] == '\n') d[i] = ' ';
    ok("the speech program is started and waited for, and its own settings are taken as they are", ready && strstr(g_logged, "volume 65") && strstr(g_logged, "pitch 95") && strstr(g_logged, "words wait 120 ms"), d);

    voice_say("Track 2, Bass", 0);                      /* closed: the Speech setting is Off */
    run(400, 100);
    voice_stats(&ready, &said, &acked, &mixed, &peak);
    snprintf(d, sizeof d, "%u utterances sent while closed", (unsigned)said);
    ok("while speech is closed nothing is sent", said == 0 && !frames_heard, d);

    voice_open(1);
    voice_say("Track 2, Bass", 0);
    voice_say("Step 3 on", 0);
    voice_say("Cutoff: 40 percent", 0);
    run(60, 100);                                       /* inside the wait: nothing yet */
    voice_stats(&ready, &said, &acked, &mixed, &peak);
    i = said == 0;
    voice_say("Cutoff: 55 percent", 0);                 /* a value replaces the value still waiting */
    run(700, 100);
    voice_stats(&ready, &said, &acked, &mixed, &peak);
    snprintf(d, sizeof d, "sent after the wait, as one: \"%.200s\"; %u sent, %u acted on", get("spoken.txt"), (unsigned)said, (unsigned)acked);
    for (peak = 0; d[peak]; peak++)
        if (d[peak] == '\n') d[peak] = ' ';
    ok("words wait a moment and go as one utterance: events joined, the newest value only", i && said == 1 && acked == 1 && !strcmp(get("spoken.txt"), "Track 2, Bass. Step 3 on. Cutoff: 55 percent\n"), d);

    voice_stats(&ready, &said, &acked, &mixed, &peak);
    snprintf(d, sizeof d, "%ld frames of it reached the output, all at its own level (%ld); the loudest sample taken from the ring %d; Schwung's screen_reader_state.txt reads \"%s\" again (the program had made it \"1\")",
             frames_heard, loud[1], peak, get("screen_reader_state.txt"));
    ok("its sound is mixed into the output, and Schwung's own setting is put back as it was", frames_heard > 4000 && loud[1] == frames_heard && peak == 1000 && !strcmp(get("screen_reader_state.txt"), "0")
       && strstr(g_logged, "put back as it was"), d);

    forget();
    voice_say(LONG, 0);
    run(250, 100);                                      /* it begins */
    i = loud[2] > 0;
    voice_say("Stop", 0);
    run(400, 100);
    snprintf(d, sizeof d, "the long one played %ld frames of its %d, then the next cut it: %ld frames of the next", loud[2], (int)strlen(LONG) * 300, loud[3]);
    ok("a new utterance cuts the one still playing", i && loud[2] > 0 && loud[2] < (long)strlen(LONG) * 300 && loud[3] > 0 && loud[3] <= 4 * 300, d);

    forget();
    voice_say("Another long line of words, which the wheel being let go is to cut short at once", 0);
    run(300, 100);
    voice_open(0);                                      /* the wheel let go in Jog mode, or Off chosen */
    i = (int)frames_heard;
    forget();
    run(300, 100);
    snprintf(d, sizeof d, "%d frames before speech closed, %ld after", i, frames_heard);
    ok("closing speech cuts off what is playing", i > 0 && frames_heard == 0, d);

    forget();
    voice_say("Step 5 on", 0);                          /* closed: dropped */
    voice_say("Speech off", 1);                         /* the setting's own change: said whatever it is */
    run(500, 100);
    snprintf(d, sizeof d, "the last line sent: \"%s\"; %ld frames of it heard", strrchr(get("spoken.txt"), 'S') ? strrchr(get("spoken.txt"), 'S') : "", frames_heard);
    for (i = 0; d[i]; i++)
        if (d[i] == '\n') d[i] = ' ';
    ok("the Speech setting's own change is said even while speech is closed, and nothing else is", strstr(get("spoken.txt"), "\nSpeech off\n") && !strstr(get("spoken.txt"), "Step 5") && frames_heard > 0, d);

    forget();
    voice_open(1);
    voice_stats(&ready, &said, &acked, &mixed0, &peak);
    voice_say("Quiet words", 0);
    run(500, 0);                                        /* a silent test: the output at 0 percent */
    voice_stats(&ready, &said, &acked, &mixed, &peak);
    i = (int)(mixed - mixed0);
    voice_say("Soft words", 0);
    run(500, 10);
    snprintf(d, sizeof d, "at 0 percent %d frames were taken from the ring and none reached the output; at 10 percent the output's level was a tenth of the ring's (%ld frames at it)", i, loud[7]);
    ok("a silent test stays silent and the words are still taken; at 10 percent they are a tenth as loud", i > 1000 && loud[7] > 1000 && loud[7] == frames_heard, d);

    voice_stop();
    usleep(100000);
    snprintf(d, sizeof d, "after stopping: the program %s; Schwung's file reads \"%s\"", system("pgrep -f fd-faketts > /dev/null") == 0 ? "is STILL THERE" : "has gone", get("screen_reader_state.txt"));
    ok("stopping ends the speech program and leaves Schwung's file as it was", system("pgrep -f fd-faketts > /dev/null") != 0 && !strcmp(get("screen_reader_state.txt"), "0"), d);

    setenv("FD_FAKETTS_MUTE", "1", 1);                  /* a program that starts and never answers */
    g_logged[0] = 0;
    voice_start(&cfg);
    run(300, 100);
    voice_say("Anyone", 1);
    run(300, 100);
    voice_stats(&ready, &said, &acked, &mixed, &peak);
    snprintf(d, sizeof d, "ready: %s; sent: %u (nothing is sent to a program that has not said what it loaded)", ready ? "YES" : "no", (unsigned)said);
    ok("a speech program that never answers is waited for, and nothing is sent to it meanwhile", !ready && said == 0, d);
    voice_stop();

    shm_unlink(SHM);
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
