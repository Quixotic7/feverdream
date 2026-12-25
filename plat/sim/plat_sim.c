/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The desk's platform: the app run headless on a simulated clock from a script of surface gestures, the screen
 * written as PGM pictures (4x), the sound as a WAV, the words as lines. No hardware, no threads: the audio and the
 * control take turns. After EvilGenius for Move's simulator, the same author's.
 *
 *     fd-sim SCRIPT OUT_DIR
 *
 * The script, a command a line ('#' a comment):
 *     wait MS                run MS milliseconds
 *     note N VEL             a surface note (pads 68..99, steps 16..31, touches 0..9); VEL 0: released
 *     cc N V                 a surface CC (buttons: 127 down, 0 up; encoders: 1..63 clockwise, 127..65 back)
 *     tap N                  a button: cc N 127, 30 ms, cc N 0, 30 ms
 *     step N                 a quick click on step N (1..16); hold N MS: step N held MS milliseconds, still down
 *     pad N VEL              pad N (1..32, 1 the bottom left)
 *     speech N               the Speech setting: 0 off, 1 on, 2 jog
 *     shot NAME              OUT_DIR/NAME.pgm, the screen now
 *     state NAME             the state line, printed
 *     expect WORD            the state line must contain WORD (name=value), or the run fails
 *     said TEXT              something said since the last 'said' must contain TEXT, or the run fails
 *     nosaid [TEXT]          nothing said since the last 'said' or 'nosaid' (or nothing containing TEXT), or the run fails
 *     led note|cc N V        that control's light must be V, or the run fails
 *     pitch PAD N            the note pad PAD plays on the chosen track must be N (-1: none), or the run fails
 *     bent LO HI             the chosen track's bend now, in cents of a semitone, must be from LO to HI, or the run fails
 *     peak MIN               the loudest sample since the last 'peak' must be at least MIN (0: must be silent)
 *     wav PATH               the sound from here on into PATH */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cmd.h"
#include "core.h"
#include "fd.h"
int c_pad_pitch(int t, int pad);       /* (core/ctl_steps.c) */
extern char g_drawn[2048];             /* (core/gfx.c: the small face's words, while g_drawn_on) */
extern int g_drawn_on;
extern char g_drawnbig[1024];          /* (core/gfx.c: the large face's words, while g_drawn_on: "drewbig", 273) */

static uint32_t now;
static uint64_t frames_done;
static uint8_t screen[1024];
static FILE *wavf;
static uint32_t wavn;
static long peak;
static char said[8192];
static int fails;

static void run(uint32_t n)
{
    while (n--) {
        uint8_t leds[20][4];
        char w[200];
        now++;
        fd_ui_step(now);
        while (fd_say_take(w, sizeof w)) {
            printf("  say: %s\n", w);
            if (strlen(said) + strlen(w) + 2 < sizeof said)
                strcat(said, w), strcat(said, "\n");
        }
        if (now % 33u == 0u)
            fd_frame(screen, now);
        while (frames_done + 128u <= (uint64_t)now * 44100u / 1000u) {
            int16_t blk[256];
            int i;
            fd_audio(blk, 128);
            for (i = 0; i < 256; i++)
                if (labs((long)blk[i]) > peak)
                    peak = labs((long)blk[i]);
            if (wavf)
                wavn += (uint32_t)fwrite(blk, 2, 256, wavf) * 2u;
            frames_done += 128u;
            while (fd_leds_take(leds, 20) == 20)
                ;
        }
    }
}

static void midi(int status, int d1, int d2)
{
    const uint8_t p[4] = { (uint8_t)(status >> 4), (uint8_t)status, (uint8_t)d1, (uint8_t)d2 };
    fd_midi_in(p);
}

static int shot(const char *dir, const char *name)
{
    char path[1024];
    FILE *f;
    int x, y, lit = 0;
    fd_frame(screen, now);
    snprintf(path, sizeof path, "%s/%s.pgm", dir, name);
    if (!(f = fopen(path, "wb")))
        return -1;
    fprintf(f, "P5\n%d %d\n255\n", 128 * 4, 64 * 4);
    for (y = 0; y < 64 * 4; y++)
        for (x = 0; x < 128 * 4; x++) {
            const int on = (screen[(y / 4 / 8) * 128 + x / 4] >> ((y / 4) & 7)) & 1;
            lit += on;
            fputc(on ? 255 : 0, f);
        }
    fclose(f);
    return lit / 16;
}

int main(int argc, char **argv)
{
    char line[256], d[1400];
    FILE *f;
    int ln = 0;
    if (argc < 3 || !(f = fopen(argv[1], "r"))) {
        fprintf(stderr, "usage: fd-sim SCRIPT OUT_DIR\n");
        return 2;
    }
    fd_init(getenv("FD_DATA"));                         /* (a data folder, to check what is kept between runs) */
    run(100);
    FILE *outer = 0;                                    /* include FILE: its lines first, then on (the arranger's example song: 620) */
    while (fgets(line, sizeof line, f) || (outer && (fclose(f), f = outer, outer = 0, fgets(line, sizeof line, f)))) {
        char cmd[32] = "", a[128] = "", b[32] = "", c[32] = "";
        char *hash = strchr(line, '#');
        ln++;
        if (hash)
            *hash = 0;
        if (sscanf(line, "%31s %127s %31s %31s", cmd, a, b, c) < 1)
            continue;
        if (!strcmp(cmd, "include") && !outer) {
            FILE *g = fopen(a, "r");
            if (g) outer = f, f = g;
            else printf("FAIL line %d: no %s\n", ln, a), fails++;
        }
        else if (!strcmp(cmd, "wait")) run((uint32_t)atoi(a));
        else if (!strcmp(cmd, "note")) { midi(atoi(b) ? 0x90 : 0x80, atoi(a), atoi(b)); run(2); }
        else if (!strcmp(cmd, "power")) {               /* power BITS PERCENT: the surface's report of its power button and battery; power was PERCENT, and power cable 0..2: the host's word before one (713, 801) */
            const uint8_t R[4][4] = { { 0x04, 0xF0, 0x00, 0x21 }, { 0x04, 0x1D, 0x01, 0x01 }, { 0x04, 0x3A, (uint8_t)atoi(a), (uint8_t)atoi(b) }, { 0x06, 0x00, 0xF7, 0x00 } };
            if (!strcmp(a, "was")) fd_battery_was(atoi(b));
            else if (!strcmp(a, "cable")) fd_power_was(atoi(b));
            else for (int i = 0; i < 4; i++) fd_midi_in(R[i]);
            run(2);
        }
        else if (!strcmp(cmd, "cc")) { midi(0xB0, atoi(a), atoi(b)); run(2); }
        else if (!strcmp(cmd, "tap")) { midi(0xB0, atoi(a), 127); run(30); midi(0xB0, atoi(a), 0); run(30); }
        else if (!strcmp(cmd, "step")) { midi(0x90, 15 + atoi(a), 100); run(40); midi(0x80, 15 + atoi(a), 0); run(40); }
        else if (!strcmp(cmd, "hold")) { midi(0x90, 15 + atoi(a), 100); run((uint32_t)atoi(b)); }
        else if (!strcmp(cmd, "press")) { midi(0xA0, 67 + atoi(a), atoi(b)); run(2); }     /* a pad's pressure: press PAD VALUE */
        else if (!strcmp(cmd, "pad")) { midi(atoi(b) ? 0x90 : 0x80, 67 + atoi(a), atoi(b)); run(2); }
        else if (!strcmp(cmd, "pitch")) {
            const int p = c_pad_pitch(P.trk, atoi(a) - 1);
            if (p != atoi(b)) { printf("FAIL line %d: pad %s plays %d, not %s\n", ln, a, p, b); fails++; }
        }
        else if (!strcmp(cmd, "bent")) {
            float st;
            md_bend_for(P.trk), st = md_st[1] * 100, md_bend_for(-1);
            if (!(st >= atof(a) - 0.01 && st <= atof(b) + 0.01)) { printf("FAIL line %d: bent %.1f cents, not %s to %s\n", ln, (double)st, a, b); fails++; }
        }
        else if (!strcmp(cmd, "speech")) fd_test_speech(atoi(a));
        else if (!strcmp(cmd, "loopfit")) { const int n = ui_test_loop_fit(); if (n) { printf("FAIL line %d: %d loop lengths meet the corner mark\n", ln, n); fails++; } }     /* (254) */
        else if (!strcmp(cmd, "listen")) {              /* listen N [click]: N pages hear the host and want it quiet; click: LISTEN was clicked in one just now */
            extern void fd_listen_set(int listeners, int mute), fd_listen_click(void);
            fd_listen_set(atoi(a), 1);
            if (!strcmp(b, "click")) fd_listen_click();
        }
        else if (!strcmp(cmd, "intro")) {               /* the picture at launch, from its file, starting now; "intro on|off": is it showing? */
            if (!strcmp(a, "on") || !strcmp(a, "off")) { if ((fd_intro_showing() != 0) != !strcmp(a, "on")) { printf("FAIL line %d: the picture at launch is %sshowing\n", ln, fd_intro_showing() ? "" : "not "); fails++; } }
            else if (!fd_intro_file(a)) { printf("FAIL line %d: no picture in %s\n", ln, a); fails++; }
        }
        else if (!strcmp(cmd, "shot")) printf("shot %-18s %5d dots lit, %u ms\n", a, shot(argv[2], a), (unsigned)now);
        else if (!strcmp(cmd, "lit")) {                 /* lit N: the screen now has N of its dots lit, or more (a picture is there, not only its words) */
            int i, n = 0;
            fd_frame(screen, now);
            for (i = 0; i < 128 * 64; i++)
                n += (screen[(i / 128 / 8) * 128 + i % 128] >> ((i / 128) & 7)) & 1;
            if (n < atoi(a)) {
                printf("FAIL line %d: %d dots lit, fewer than %s\n", ln, n, a);
                fails++;
            }
        } else if (!strcmp(cmd, "drewbig") || !strcmp(cmd, "nodrewbig")) {     /* drewbig WORDS: the screen now shows them, whole, in the large face (273) */
            const char *want = strstr(line, "drewbig") + 8;
            char w[120];
            int had;
            snprintf(w, sizeof w, "|%s", want);
            w[strcspn(w, "\r\n#")] = 0;
            for (char *e = w + strlen(w); e > w && e[-1] == ' '; )
                *--e = 0;
            strcat(w, "|");
            snprintf(g_drawnbig, sizeof g_drawnbig, "|"), snprintf(g_drawn, sizeof g_drawn, "|"), g_drawn_on = 1;
            fd_frame(screen, now);
            g_drawn_on = 0;
            had = strstr(g_drawnbig, w) != 0;
            if (had != !strcmp(cmd, "drewbig")) {
                printf("FAIL line %d: %s %s in: %.600s\n", ln, cmd, w, g_drawnbig);
                fails++;
            }
        } else if (!strcmp(cmd, "drew") || !strcmp(cmd, "nodrew")) {    /* drew WORDS: the screen now shows them, whole, in the small face (nodrew: it does not) */
            const char *want = strstr(line, "drew") + 5;
            char w[120];
            int had;
            snprintf(w, sizeof w, "|%s", want);
            w[strcspn(w, "\r\n")] = 0;
            for (char *e = w + strlen(w); e > w && e[-1] == ' '; )
                *--e = 0;
            strcat(w, "|");
            snprintf(g_drawn, sizeof g_drawn, "|"), g_drawn_on = 1;
            fd_frame(screen, now);
            g_drawn_on = 0;
            had = strstr(g_drawn, w) != 0;
            if (had != !strcmp(cmd, "drew")) {
                printf("FAIL line %d: %s %s in: %.600s\n", ln, cmd, w, g_drawn);
                fails++;
            }
        } else if (!strcmp(cmd, "state")) {
            fd_describe(d, sizeof d);
            printf("state %-12s %s\n", a, d);
        } else if (!strcmp(cmd, "expect")) {
            char want[140];
            fd_describe(d, sizeof d);
            strcat(d, " ");
            snprintf(want, sizeof want, "%s ", a);
            if (!strstr(d, want)) {
                printf("FAIL line %d: expected %s in: %s\n", ln, a, d);
                fails++;
            }
        } else if (!strcmp(cmd, "nosaid")) {            /* nothing said since the last check, or nothing with TEXT in it */
            const char *want = strstr(line, "nosaid") + 6;
            char w[200];
            while (*want == ' ') want++;
            snprintf(w, sizeof w, "%s", want);
            while (strlen(w) && (w[strlen(w) - 1] == '\n' || w[strlen(w) - 1] == ' '))
                w[strlen(w) - 1] = 0;
            if (w[0] ? strstr(said, w) != 0 : said[0] != 0) {
                printf("FAIL line %d: said: %.300s\n", ln, said);
                fails++;
            }
            said[0] = 0;
        } else if (!strcmp(cmd, "said")) {
            const char *want = strstr(line, "said") + 5;
            char w[200];
            snprintf(w, sizeof w, "%s", want);
            while (strlen(w) && (w[strlen(w) - 1] == '\n' || w[strlen(w) - 1] == ' '))
                w[strlen(w) - 1] = 0;
            if (!strstr(said, w)) {
                printf("FAIL line %d: nothing said contains \"%s\"\n", ln, w);
                fails++;
            }
            said[0] = 0;
        } else if (!strcmp(cmd, "cost")) {              /* cost NAME [TIMES]: the slowest of 200 frames drawn (with the lights) and of 200 ticks of the controls, as things stand, in
                                                           microseconds of this machine; TIMES: a frame may take that many times the first one measured, and 50 us, or the run fails (657) */
            struct timespec t0, t1;
            static long first;
            long fr = 0, tk = 0, u;
            int i, tries;
            for (tries = 0; tries < 3; tries++) {       /* (the best of three runs: another program's work is not ours) */
                long f1 = 0, k1 = 0;
                for (i = 0; i < 200; i++) {
                    clock_gettime(CLOCK_MONOTONIC, &t0), now++, fd_ui_step(now), clock_gettime(CLOCK_MONOTONIC, &t1);
                    u = (t1.tv_sec - t0.tv_sec) * 1000000L + (t1.tv_nsec - t0.tv_nsec) / 1000L, k1 = u > k1 ? u : k1;
                    clock_gettime(CLOCK_MONOTONIC, &t0), fd_frame(screen, now), clock_gettime(CLOCK_MONOTONIC, &t1);
                    u = (t1.tv_sec - t0.tv_sec) * 1000000L + (t1.tv_nsec - t0.tv_nsec) / 1000L, f1 = u > f1 ? u : f1;
                }
                fr = !tries || f1 < fr ? f1 : fr, tk = !tries || k1 < tk ? k1 : tk;
            }
            printf("cost %-18s frame %ld us, controls %ld us\n", a, fr, tk);
            if (!first)
                first = fr;
            if (atoi(b) && fr > first * atoi(b) + 50) {
                printf("FAIL line %d: a frame took %ld us, the first %ld\n", ln, fr, first);
                fails++;
            }
        } else if (!strcmp(cmd, "items") || !strcmp(cmd, "notes") || !strcmp(cmd, "chosen") || !strcmp(cmd, "itemat") || !strcmp(cmd, "itemlen") || !strcmp(cmd, "points")) {
            /* the project itself (650): items T N: T's timeline holds N items (T 9 to 11 a strip's); notes T C N: clip C of track T, from 0, holds N notes; chosen T C: clip C is
             * chosen on T; itemat T I POS: its item I, from 0, starts at sixteenth POS; itemlen T AT LEN: the item that starts at sixteenth AT is LEN long, 0 none there (662); points T N: its lanes hold N points */
            const int tt = atoi(a) <= 8 ? atoi(a) - 1 : FD_NT + atoi(a) - 9;
            int at = 0;
            if (!strcmp(cmd, "itemlen"))
                at = m_arr_at(m_tl(&P, tt), atoi(b)), at = at >= 0 && (int)m_tl(&P, tt)->arr[at].at == atoi(b) ? m_tl(&P, tt)->arr[at].len : 0;
            const int got = !strcmp(cmd, "itemlen") ? at : !strcmp(cmd, "itemat") ? (int)m_tl(&P, tt)->arr[atoi(b) % FD_NARR].at : !strcmp(cmd, "points") ? m_tl(&P, tt)->napt : !strcmp(cmd, "items") ? m_tl(&P, tt)->na : !strcmp(cmd, "notes") ? P.t[tt & 7].clip[atoi(b) % FD_NCA].nn : tt < FD_NT ? P.t[tt].clip_sel : P.ssel[tt - FD_NT];
            const int want = atoi(!strcmp(cmd, "notes") || !strcmp(cmd, "itemat") || !strcmp(cmd, "itemlen") ? c : b);
            if (got != want) {
                printf("FAIL line %d: %s %s %s is %d, expected %d\n", ln, cmd, a, b, got, want);
                fails++;
            }
        } else if (!strcmp(cmd, "shape")) {             /* shape S PITCH D V: value D (NB_*) of the shape of that note, on step S (from 1) of the chosen track's chosen clip, is V; S 0: of the track's notes to come (809) */
            const fd_track *k = &P.t[P.trk & 7];
            const fd_clip *cl = &k->clip[k->clip_sel];
            float v[NB_N] = { 0 }, want = 0;
            int i, got = !atoi(a);
            sscanf(line, "%*s %*s %*s %*s %f", &want);
            m_sh_read(&k->defshape, v);
            for (i = 0; atoi(a) && i < cl->nn; i++)
                if (cl->n[i].step == atoi(a) - 1 && cl->n[i].pitch == atoi(b))
                    m_shape(&cl->n[i], v), got = 1;
            if (!got || v[atoi(c) & 7] < want - 0.01f || v[atoi(c) & 7] > want + 0.01f) {
                if (got) printf("FAIL line %d: shape %s %s %s is %g, expected %g\n", ln, a, b, c, (double)v[atoi(c) & 7], (double)want);
                else printf("FAIL line %d: there is no note %s on step %s\n", ln, b, a);
                fails++;
            }
        } else if (!strcmp(cmd, "dot")) {               /* dot X Y 0|1: that dot of the screen now (671) */
            const int dx = atoi(a), dy = atoi(b);
            fd_frame(screen, now);
            if (((screen[dy / 8 * 128 + dx] >> (dy & 7)) & 1) != atoi(c)) {
                printf("FAIL line %d: dot %s %s is %d\n", ln, a, b, !atoi(c));
                fails++;
            }
        } else if (!strcmp(cmd, "changed")) {           /* what a page would be sent again since this was last asked: - (nothing), all, project, track:N, arr:N, clip:N.M, with commas between */
            fd_dirty q;
            char got[400] = "";
            int t, k, n = 0;
            fd_dirty_take(&q);
            if (q.all) n += snprintf(got + n, sizeof got - (size_t)n, "all,");
            if (q.project) n += snprintf(got + n, sizeof got - (size_t)n, "project,");
            for (t = 0; t < 8; t++)
                if (q.track >> t & 1) n += snprintf(got + n, sizeof got - (size_t)n, "track:%d,", t + 1);
            for (t = 0; t < 8; t++)
                if (q.arr >> t & 1) n += snprintf(got + n, sizeof got - (size_t)n, "arr:%d,", t + 1);
            for (t = 0; t < 8; t++)
                for (k = 0; k < 16 && n < 380; k++)
                    if (FD_DIRTY_HAS(q, t, k)) n += snprintf(got + n, sizeof got - (size_t)n, "clip:%d.%d,", t + 1, k + 1);
            if (n) got[n - 1] = 0;
            else strcpy(got, "-");
            if (strcmp(a, "?") && strcmp(a, got)) {
                printf("FAIL line %d: changed %s, expected %s\n", ln, got, a);
                fails++;
            } else if (!strcmp(a, "?"))
                printf("changed %s\n", got);
        } else if (!strcmp(cmd, "budget")) {            /* what this machine can play, as the Move sets it: tenths of a percent of a block; 0 none */
            fd_budget(atoi(a));
        } else if (!strcmp(cmd, "seen") || !strcmp(cmd, "unseen")) {      /* seen note N COLOUR: over the next second that light is this colour at some time; unseen: at none (one that comes and goes: 566) */
            int i, was = 0;
            for (i = 0; i < 20; i++) {
                run(50);
                fd_frame(screen, now);
                was |= fd_led(!strcmp(a, "cc"), atoi(b)) == atoi(c);
            }
            if (was != !strcmp(cmd, "seen")) {
                printf("FAIL line %d: %s %s %s is %s %s in a second\n", ln, cmd, a, b, was ? "once" : "never", c);
                fails++;
            }
        } else if (!strcmp(cmd, "led")) {
            fd_frame(screen, now);
            if (fd_led(!strcmp(a, "cc"), atoi(b)) != atoi(c)) {
                printf("FAIL line %d: led %s %s is %d, expected %s\n", ln, a, b, fd_led(!strcmp(a, "cc"), atoi(b)), c);
                fails++;
            }
        } else if (!strcmp(cmd, "page")) {              /* what a page beside the unit would do: page track N | page device T CODE | page pad T N | page key T NOTE (all from 1, CODE and NOTE from 0) */
            if (!strcmp(a, "track")) fd_test_cmd(73, -1, -1, atoi(b) - 1, 0);
            else if (!strcmp(a, "device")) fd_test_cmd(74, atoi(b) - 1, -1, atoi(c), 0);
            else if (!strcmp(a, "insadd")) fd_test_cmd(FC_INSERT_ADD, atoi(b) - 1, -1, -1, atoi(c));     /* page insadd T KIND: an effect more, from the page */
            else if (!strcmp(a, "pad")) fd_test_cmd(35, atoi(b) - 1, -1, atoi(c) - 1, 0);
            else if (!strcmp(a, "key")) fd_test_cmd(FC_PAD, atoi(b) - 1, -1, atoi(c), 100);
            else if (!strcmp(a, "colour")) fd_test_cmd(FC_TRACK_COLOUR, atoi(b) - 1, -1, atoi(c), 0);     /* page colour T N: track T given colour N, 0 to 7; -1 its default (548) */
            else if (!strcmp(a, "lay")) fd_test_cmd(FC_ARR_LAY, atoi(b) - 1, -1, 0, atoi(c));        /* page lay T N: T's clip 1 on its timeline, from its start, N sixteenths long (563) */
            else if (!strcmp(a, "loop")) fd_test_cmd(FC_ARR_LOOP, -1, -1, atoi(b) - 1, atoi(c));     /* page loop BAR N: the loop from that bar, N bars; 0 off (567) */
            else if (!strcmp(a, "back")) fd_test_cmd(FC_ARR_BACK, -1, -1, 0, 0);
            else if (!strcmp(a, "tempo")) fd_test_cmd2(FC_TEMPO, -1, -1, 0, 0, 0, (float)atof(b), 0);     /* page tempo BPM (805) */
            else if (!strcmp(a, "seek")) fd_test_cmd2(FC_ARR_SEEK, -1, -1, atoi(b), 0, 1, 0, 0);     /* page seek N: the arrangement's playhead to sixteenth N (from 0: 620) */
            else if (!strcmp(a, "scene")) {              /* page scene T C BARS NAME: clip C of T that long, a note on each of its beats, and its scene's name (808) */
                int sb = 1, si;
                char sn[32] = "";
                sscanf(line, "%*s %*s %*s %*s %d %31[^#\n]", &sb, sn);
                while (sn[0] && sn[strlen(sn) - 1] == ' ')
                    sn[strlen(sn) - 1] = 0;
                fd_test_cmd2(FC_CLIP_LEN, atoi(b) - 1, atoi(c) - 1, sb * 16, 0, 0, 0, 0), fd_test_cmd2(FC_SCENE_NAME, -1, -1, atoi(c) - 1, 0, 0, 0, sn);
                for (si = 0; si < sb * 4; si++)
                    fd_test_cmd2(FC_NOTE_PUT, atoi(b) - 1, atoi(c) - 1, si * 4, 60, 100, 24, 0);
            }
            else if (!strcmp(a, "nomem")) {              /* page nomem: the recording under way is waited for, and put away as where there is no memory for its copy (808) */
                fd_cmd nk = { 0 };
                int nw = 60000;
                while (!fd_rec_waiting() && nw--)
                    run(1);
                nk.op = FC_AUDIO_REC, nk.flags = FD_CF_CONT, nk.c = nk.dv = nk.pad = -1, nk.a = 3, fd_cmd_apply2(&nk, 0, 0, 0, 0);
            }
            else if (!strcmp(a, "audio")) {              /* page audio T C: T made an audio track, one of the engine's own sounds in its clip C, a bar long, and launched (808) */
                fd_test_cmd(FC_TRACK_TYPE, atoi(b) - 1, -1, 3, 0), fd_test_cmd(FC_PAD_BUILTIN, atoi(b) - 1, -1, 0, 0);
                fd_test_cmd(FC_AUDIO_CLIP, atoi(b) - 1, atoi(c) - 1, 0, 0), fd_test_cmd(FC_CLIP_LEN, atoi(b) - 1, atoi(c) - 1, 16, 0), fd_test_cmd(FC_LAUNCH, atoi(b) - 1, atoi(c) - 1, 1, 0);
            }
            else if (!strcmp(a, "dlane")) fd_test_cmd2(FC_ARR_ALANE, atoi(b) - 1, -1, 0, atoi(c), (int)m_src_inst(&P.t[atoi(b) - 1], -1), 0, 0);      /* page dlane T PARAM: a lane of T's instrument's value PARAM (623) */
            else if (!strcmp(a, "point")) {              /* page point T PARAM POS V: a point of T's mixer lane PARAM (0 level ..) at sixteenth POS (623) */
                int pos = 0;
                float pv = 0;
                sscanf(line, "%*s %*s %*s %*s %d %f", &pos, &pv);
                fd_test_cmd2(FC_ARR_LANE, atoi(b) - 1, -1, 0, atoi(c), pos, pv, 0);
            }
            else if (!strcmp(a, "points")) {             /* page points T FROM N [STEP]: N points of T's level lane, STEP sixteenths apart (1), the last put in first (673) */
                int pn = 0, ps = 1, pi;
                sscanf(line, "%*s %*s %*s %*s %d %d", &pn, &ps);
                for (pi = pn - 1; pi >= 0; pi--)
                    fd_test_cmd2(FC_ARR_LANE, atoi(b) - 1, -1, 0, 0, atoi(c) + pi * ps, (float)(pi * 37 % 100) / 100.0f, 0), run(1);
            }
            else if (!strcmp(a, "note") || !strcmp(a, "shape")) {      /* page note T S PITCH LEN: a note of the page's on step S (from 1) of T's chosen clip, LEN steps long; page shape T S PITCH D V: value D of its shape, as the page sends it (S 0: of T's notes to come) (809) */
                float d4 = 0, e4 = 0;
                const int tt = atoi(b) - 1, st = atoi(c) - 1;
                int pitch = 60;
                sscanf(line, "%*s %*s %*s %*s %d %f %f", &pitch, &d4, &e4);
                if (a[0] == 'n') fd_test_cmd2(FC_NOTE_PUT, tt, P.t[tt & 7].clip_sel, st, pitch, 100, d4 * FD_SUB, 0);
                else if (st < 0) fd_test_cmd2(FC_SHAPE_DEF, tt, -1, 0, 0, (int)d4, e4, 0);
                else fd_test_cmd2(FC_NOTE_SHAPE, tt, P.t[tt & 7].clip_sel, st, pitch, (int)d4, e4, 0);
            }
            else if (!strcmp(a, "seq")) fd_test_cmd(FC_SEQ_TYPE, atoi(b) - 1, -1, atoi(c), 0);      /* page seq T A: track T's sequencer, 0 STEP, 1 LANES, 2 TUMBLE (654) */
            else if (!strcmp(a, "type")) fd_test_cmd(FC_TRACK_TYPE, atoi(b) - 1, -1, atoi(c), 0);      /* page type T A: track T made a 0 synth, 1 sampler, 2 kit, 3 audio (620) */
            else if (!strcmp(a, "arr") || !strcmp(a, "own") || !strcmp(a, "link")) {      /* page arr T C BAR BARS NAME: clip C of T (9 to 11 the returns and the master) named and laid from that bar; page own T BAR: the item there made its own (620) */
                char d4[32] = "", e4[32] = "", n4[32] = "";
                const int tt = atoi(b) <= 8 ? atoi(b) - 1 : 8 + atoi(b) - 9;
                sscanf(line, "%*s %*s %*s %*s %31s %31s %31[^#\n]", d4, e4, n4);
                if (!strcmp(a, "own") || !strcmp(a, "link")) fd_test_cmd2(FC_ARR_EDIT, tt, -1, (atoi(c) - 1) * 16, a[0] == 'o' ? 6 : 7, 0, 0, 0);     /* (page link T BAR: linked again) */
                else {
                    fd_test_cmd2(FC_CLIP_NAME, tt, atoi(c) - 1, 0, 0, 0, 0, n4);
                    fd_test_cmd2(FC_CLIP_LEN, tt, atoi(c) - 1, atoi(e4) * 16 > 256 ? 256 : atoi(e4) * 16, 0, 0, 0, 0);      /* (as long as it is laid the first time) */
                    fd_test_cmd2(FC_ARR_LAY, tt, -1, (atoi(d4) - 1) * 16, atoi(e4) * 16, atoi(c) - 1, 0, 0);
                }
            }                     /* page back: BACK TO ARRANGEMENT (563) */
            else if (!strcmp(a, "trigger") || !strcmp(a, "gate") || !strcmp(a, "toggle"))      /* page gate T C: clip C of T (from 1; 9 to 11 return A, B, the master) set to that MODE, as the page's MODE list sets it (275) */
                fd_test_cmd(FC_CLIP_LAUNCH, atoi(b) - 1, atoi(c) - 1, 0, a[0] == 't' && a[1] == 'r' ? CM_TRIGGER : a[0] == 'g' ? CM_GATE : CM_TOGGLE);
            else if (!strcmp(a, "undo")) fd_test_cmd(FC_UNDO, -1, -1, atoi(b), 0);      /* page undo R: an undo of the page's, 1 a redo (809) */
            else if (!strcmp(a, "engine")) fd_test_cmd(FC_ENGINE, atoi(b) - 1, -1, atoi(c), 0);     /* page engine T E: track T, a synth, given instrument E (EN_*); page mfx T KIND: a MIDI effect more, of that kind (809) */
            else if (!strcmp(a, "unmap")) { const int tt = (atoi(b) - 1) & 7; while (P.t[tt].nmap && fd_test_cmd2(FC_MAP, tt, -1, P.t[tt].map[0].param, P.t[tt].map[0].layer + 16 * P.t[tt].map[0].src + 4 * 1024, (int)P.t[tt].map[0].inst, 0, 0)) ; }      /* page unmap T: every mapping of track T taken out (809) */
            else if (!strcmp(a, "mfx")) fd_test_cmd2(FC_MIDI_FX, atoi(b) - 1, -1, 1, -1, atoi(c), 0, 0);
            else if (!strcmp(a, "mfxdel")) fd_test_cmd(FC_MIDI_FX, atoi(b) - 1, -1, 0, atoi(c) - 1);      /* page mfxdel T PLACE: the page takes the MIDI effect at that place out (from 1) */      /* page key T NOTE: a key played on the page's keyboard into track T */
            run(40);
        } else if (!strcmp(cmd, "soundfile")) {         /* soundfile FILE T RESULT: a page gives track T's place 1 a file of this machine, and lays it on the timeline at once: not read yet, 0; a moment later 1 (565) */
            const int tt = atoi(b) - 1, r0 = (fd_test_cmd(FC_TRACK_TYPE, tt, -1, 3, 0), run(40), fd_test_sound(tt, 0, a, 0), fd_test_sound(tt, 0, 0, 32)), r1 = (run(200), fd_test_sound(tt, 0, 0, 32));
            if (r0 != 0 || r1 != atoi(c)) { printf("FAIL line %d: a file laid on the timeline: %d at once (0 wanted), %d once read (%s wanted)\n", ln, r0, r1, c), fails++; }
        } else if (!strcmp(cmd, "ledburst")) {          /* ledburst CC MAX: what one frame queues for the lights when control CC is pressed (a track's button: a track
                                                           change), counted in packets; at most MAX, the ring holding 1024 (docs/BETA19-SPEC.md 3, 539) */
            uint8_t lp[20][4];
            int k, got = 0;
            fd_frame(screen, now);
            while (fd_leds_take(lp, 20) > 0)
                ;
            midi(0xB0, atoi(a), 127);                   /* (a click: pressed and let go, no frame between) */
            now++, fd_ui_step(now);
            midi(0xB0, atoi(a), 0);
            now++, fd_ui_step(now);
            fd_frame(screen, now);
            while ((k = fd_leds_take(lp, 20)) > 0)
                got += k;
            printf("ledburst %d packets\n", got);
            if (got > atoi(b)) {
                printf("FAIL line %d: ledburst %d packets, more than %s\n", ln, got, b);
                fails++;
            }
            run(30);
        } else if (!strcmp(cmd, "rgb")) {               /* a light given an exact colour: rgb note 68 RRGGBB (in sixteens) */
            const int want = 0x1000000 | (int)strtol(c, 0, 16);
            fd_frame(screen, now);
            if (fd_led(!strcmp(a, "cc"), atoi(b)) != want) {
                const int got = fd_led(!strcmp(a, "cc"), atoi(b));
                if (got & 0x1000000) printf("FAIL line %d: rgb %s %s is %06X, expected %s\n", ln, a, b, got & 0xFFFFFF, c);
                else printf("FAIL line %d: rgb %s %s is the palette's %d, expected the exact colour %s\n", ln, a, b, got, c);
                fails++;
            }
        } else if (!strcmp(cmd, "peak")) {
            if ((atoi(a) == 0 && peak > 0) || peak < atoi(a)) {
                printf("FAIL line %d: peak %ld, expected %s\n", ln, peak, atoi(a) ? "at least that" : "silence");
                fails++;
            }
            printf("peak %ld\n", peak);
            peak = 0;
        } else if (!strcmp(cmd, "wav")) {
            static const unsigned char H[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
                                                16, 0, 0, 0, 1, 0, 2, 0, 0x44, 0xAC, 0, 0, 0x10, 0xB1, 2, 0, 4, 0, 16, 0,
                                                'd', 'a', 't', 'a', 0, 0, 0, 0};
            if ((wavf = fopen(a, "wb")))
                fwrite(H, 1, 44, wavf);
        } else
            fprintf(stderr, "line %d: unknown command: %s\n", ln, cmd);
    }
    if (wavf) {
        const uint32_t riff = wavn + 36u;
        fseek(wavf, 4, SEEK_SET); fwrite(&riff, 4, 1, wavf);
        fseek(wavf, 40, SEEK_SET); fwrite(&wavn, 4, 1, wavf);
        fclose(wavf);
    }
    fd_shutdown();
    printf(fails ? "%d FAILED\n" : "ok\n", fails);
    return fails ? 1 : 0;
}
