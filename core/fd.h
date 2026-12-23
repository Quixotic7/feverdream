/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Feverdream's app, as a platform sees it. The platform (plat/move on the unit, plat/sim on a desk) owns the
 * threads and the hardware.
 *   the audio thread    fd_midi_in (each packet the surface sent), fd_audio (a block), fd_leds_take (LEDs to send)
 *   the control thread  fd_ui_step (every 2 ms or so), fd_frame (the screen), fd_say_take (the voice) */
#ifndef FD_H
#define FD_H

#include <stdint.h>

void fd_init(const char *data_dir);                     /* 0: nothing is read or saved */
void fd_shutdown(void);                                 /* everything changed written now */
void fd_midi_in(const uint8_t pkt[4]);                  /* a USB-MIDI packet from the surface */
void fd_audio(int16_t *stereo, int frames);             /* 44.1 kHz, interleaved */
void fd_save_elsewhere(void);                           /* once: the host has another thread that will save. That thread then calls fd_save_pending now and then */
int fd_save_pending_at(const void *project, uint32_t rev);     /* .. and with that copy's revision: after another project is opened, nothing is written from a copy older than the opening */
int fd_save_pending(const void *project);               /* by that thread, with its own current copy of the project (an fd_project; 0: it has none yet): written to its file if a save is due. 1: it was */
void fd_jack(int which, int v);                         /* what the host knows of its jacks before the surface says: which 0 the way out (1 a jack is in), 1 the way in (1 a line); -1 not known */
void fd_battery_was(int percent);                       /* what the host knows of its battery before the surface says, 0..100: the surface's own word, once there is one, is kept */
void fd_power_was(int how);                             /* .. and of its cable: 0 none, 1 plugged in, 2 charging (docs/M0-AUDIT.md 801) */
int fd_battery(void);                                   /* the battery, 0..100 percent; -1 not known */
int fd_power(void);                                     /* its cable: 0 none, or not known; 1 plugged in; 2 charging */
int fd_power_bits(void);                                /* the surface's own word of its power, its button apart, for a host's log; -1 before its first report */
void fd_budget(int tenths);                             /* once, after fd_init: the most a project may be reckoned at here, in tenths of a percent of a block on the Move */
void fd_block_time(unsigned us);
void fd_res_line(char *out, int cap);                   /* any thread: the meter's figures as words, for a host's log or test hook */                         /* the audio thread, after fd_audio: how long that block took to make, for the meter */
void fd_page_addr(const char *s);
void fd_multi_thread(void);             /* a host with threads: MULTI reads the disk on one of its own from now on */                       /* where this host serves the page, "name.local:port", for the settings to show and say */
int fd_midi_out_take(uint8_t out[][4], int max);        /* the audio thread, after fd_audio: notes for the host's MIDI output, as USB-MIDI packets with no cable set */
void fd_midi_split(int on);                             /* once, at start: the host has its own MIDI socket and pages beside it (the Move): MIDI To splits between them */
int fd_midi_page_take(uint8_t out[][4], int max, int pages);    /* any thread: the pages' share, each its track then its three bytes; pages: a page is there to take them */
void fd_audio_in(const int16_t *stereo, int frames);    /* before fd_audio: the input for that block, for the recorder. Not called: silence */
int fd_leds_take(uint8_t out[][4], int max);            /* packets for the surface; returns how many */
int fd_ui_step(uint32_t now_ms);                        /* 1: the player asked to leave (back to Move) */
int fd_proj_page(int what, const char *name, char *out, int cap);    /* the page's projects on the Move (plat/net/serve.c 9, 10). Any thread */
int fd_proj_file(const char *file, const char *text, int n, int from);     /* a project's file from a page, opened as a project of its own. Any thread: 1, it will be; then */
int fd_proj_file_done(int *result, char *why, int cap);                 /* .. how it went: 0 not yet, 1 opened, 2 not (core/app.c) */
void fd_leave_ask(void);                                /* the page asked to leave, as Setup's EXIT does: the next fd_ui_step says 1. Any thread */
int fd_frame(uint8_t packed[1024], uint32_t now_ms);    /* the screen now, packed for the panel; 1: it changed */
int fd_intro_file(const char *path);                    /* the picture shown at launch, from its file (module/intro.fdl): how many frames it has; 0: none, and nothing is shown */
void fd_film_dir(const char *dir);                      /* the folder LIGHTHOUSE's films are in (the page's web/film); not called: web/film from where it runs */
int fd_intro_showing(void);                             /* that picture now: 0 gone, 1 or 2 on the screen, 3 dissolving */
int fd_say_take(char *out, int cap);                    /* the next words to speak; 0: none, 2: to be said whatever the Speech setting (its own change) */
int fd_speech_open(void);                               /* may words be spoken now: the Speech setting, and in its Jog mode the wheel touched */
void fd_describe(char *out, int cap);                   /* the state as a line of name=value words, for the checks */
int fd_test_sound(int t, int place, const char *path, int at);
int fd_test_cmd(int op, int t, int c, int a, int b);     /* for the checks: a command as another client would give it */
int fd_test_cmd2(int op, int t, int c, int a, int b, int d, float v, const char *blob);     /* .. with every field, and a text blob */
int ui_test_loop_fit(void);                              /* for the checks: lengths whose Loop-screen text meets the corner's mark (254) */
void fd_test_speech(int mode);                          /* for the checks: 0 off, 1 on, 2 jog */
void fd_lock_late(unsigned total);                      /* the control thread, before fd_ui_step: the audio blocks that came late since launch (the lock meter) */
void fd_lock_lines(char *lock, int lcap, char *lockmax, int mcap);  /* the lock meter (docs/M0-AUDIT.md 482): the last whole second's line, and the one since launch */
void fd_test_draw_wait(unsigned us);                    /* for the checks: the next fd_frame holds the lock that many microseconds longer */
int fd_led(int is_cc, int n);                           /* the colour last sent to a control, for the checks */

#endif
