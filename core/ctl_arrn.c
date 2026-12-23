/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: RENDER, the loop played once and laid as sound on an audio track (docs/mockups/arranger-move-tools/NOTES.md 3,
 * M0-AUDIT 805). From the song's list: first the wheel picks the track, an audio one, or NEW TRACK last where a track is empty; the clip to come stands in dots
 * at the loop. A press starts. The engine plays the loop once from its start and records what is heard before the master's level (AUDIO_REC, v 1); Back or Play
 * calls it off, every other control waits. The clip is laid as the loop ends, one step of undo, with the track it was laid on if that was made for it */
#include "ctl_int.h"

static int g_done;                                              /* how many had been laid as this one began */
static int tracks(int *t, int *fresh)                           /* where it can go: the audio tracks, then the first empty one */
{
    int i, n = 0;
    *fresh = 0;
    for (i = 0; i < FD_NT; i++)
        if (P.t[i].type == TY_AUDIO)
            t[n++] = i;
    for (i = 0; i < FD_NT; i++)
        if (P.t[i].type == TY_EMPTY) {
            t[n++] = i, *fresh = 1;
            break;
        }
    return n;
}
static void track_name(char *out, int cap)                      /* 6 VOX */
{
    if (C.rn_new && C.rn_on == 1) snprintf(out, (size_t)cap, "NEW TRACK");
    else snprintf(out, (size_t)cap, "%d %.11s", C.rn_row + 1, P.t[C.rn_row].name);
}
static void picked(void)                                        /* the choice the wheel is on; its row and the loop on the screen */
{
    const int st = c_arr_step(), pad = 2 * st, w = 16 * st, a = (int)P.loop_a * 4, n = (int)P.loop_n * 4;
    int t[FD_NT + 1], fresh, k = tracks(t, &fresh);
    if (!k)
        return;
    C.rn_k = clampi(C.rn_k, 0, k - 1), C.rn_row = t[C.rn_k], C.rn_new = fresh && C.rn_k == k - 1;
    C.arr_row = C.rn_row / 4 * 4;
    if (a < C.arr_at || a + (n < w - pad ? n : w - pad) > C.arr_at + w)
        arr_glide(a / pad > 0 ? (a / pad - 1) * pad : 0);
}
static int stale(void)                                          /* 1: a page has made the picked track another kind, or taken the one that was empty */
{
    int t[FD_NT + 1], fresh;
    const int k = tracks(t, &fresh);
    return C.rn_k >= k || t[C.rn_k] != C.rn_row || C.rn_new != (fresh && C.rn_k == k - 1);
}
static void picked_said(void)
{
    char nm[24];
    const int s = (int)((double)P.loop_n * 15.0 / (double)P.bpm + 0.5);
    arr_name_say(P.t[C.rn_row].name, nm, sizeof nm);
    if (C.rn_new) say("To a new audio track, track %d. It plays once, %d second%s. Press to start", C.rn_row + 1, s, s == 1 ? "" : "s");
    else say("To track %d, %s. It plays once, %d second%s. Press to start", C.rn_row + 1, nm, s, s == 1 ? "" : "s");
}
void arrn_open(void)                                            /* RENDER, from the song's list */
{
    int t[FD_NT + 1], fresh;
    if (!P.loop_n) {
        arr_strip("NO LOOP YET", "");
        say("The loop is off. Hold a step and press a later one");
        return;
    }
    if (!tracks(t, &fresh)) {
        arr_strip("NO AUDIO TRACK", "");
        say("There is no audio track to render to, and no empty track to make one of");
        return;
    }
    if ((double)P.loop_n * 15.0 / (double)P.bpm > (double)FD_SND_SECS_AU - 0.1) {
        arr_strip("LOOP TOO LONG", "4 MINUTES");
        say("The loop is longer than four minutes, the most a render holds. Make it shorter");
        return;
    }
    arrm_off(), arrm_quiet(), C.toast_until = 0;
    C.loop.down = C.loop.held = 0;                              /* (still held: it opens nothing here, and let go it is no click) */
    C.rn_on = 1, C.rn_k = 0;
    picked(), picked_said();
}
int arrn_busy(void) { return C.rn_on == 2; }
int arrn_wheel(int d)
{
    if (C.rn_on != 1)
        return C.rn_on != 0;
    C.rn_k += d > 0 ? 1 : -1;
    picked(), picked_said();
    return 1;
}
int arrn_press(void)
{
    char w[48], nm[24];
    if (C.rn_on != 1)
        return C.rn_on != 0;
    if (C.rec_ask || rc_get()->state != RC_IDLE) {
        say("A recording is under way. End it first");
        return 1;
    }
    if (stale()) {                                              /* (shown anew, not begun: arrn_tick does the same, a moment later) */
        picked(), picked_said();
        return 1;
    }
    if (C.rn_new && !cmd(FC_TRACK_TYPE, C.rn_row, -1, TY_AUDIO, 0, 0, 0))
        return 1;
    if (Q.rec)                                                  /* (nothing is recorded into the clips that play for it) */
        cmd(FC_RECORD, -1, -1, 0, 0, 0, 0);
    C.rn_on = 2, C.rn_play = 0, g_done = rc_rendered(0, 0);
    C.rec_ask = 1 + RS_MIX, C.rec_t = C.rn_row, C.rec_c = -1, C.rec_slot = -1, C.rec_pad = -1, C.rec_rn = C.rn_new ? 2 : 1;      /* (its memory is taken outside the lock, as any recording's: app.c) */
    if (P.loop_a * 4 < (uint32_t)C.arr_at || P.loop_a * 4 >= (uint32_t)(C.arr_at + 16 * c_arr_step()))
        C.arr_at = (int)P.loop_a * 4 / (16 * c_arr_step()) * (16 * c_arr_step());
    C.arr_fol = 1;
    arr_bars_say((int)P.loop_a, (int)P.loop_n, w, sizeof w), arr_name_say(P.t[C.rn_row].name, nm, sizeof nm);
    say("Rendering %s to %s", w, nm);
    return 1;
}
static int unmade(void)                                         /* the track made for it goes too. 0: it stays, something else was changed since, on a page */
{
    if (!C.rn_new)
        return 1;
    if (!u_newest_is("ADD DEVICE", C.rn_row))
        return 0;
    cmdq(FC_UNDO, -1, -1, -1, 0, 0, 0, 0, 0, 0), u_redo_gone();
    return 1;
}
void arrn_asked(int ok, const char *err)                        /* app.c has begun it, or the engine refused it */
{
    C.rec_rn = 0;
    if (ok) {
        C.rn_play = 1;
        return;
    }
    unmade();
    C.rn_on = 0;
    arr_strip("NOT RENDERED", "");
    say("%s", err && err[0] ? err : "The render could not be begun");
}
static void called_off(void)
{
    const int all = unmade();
    C.rn_on = 0;
    arr_strip("NOT RENDERED", "");
    if (all) say("Not rendered. Nothing changed");
    else say("Not rendered. Track %d stays, empty", C.rn_row + 1);
}
int arrn_back(void)                                             /* Back; and Play while it plays */
{
    if (C.rn_on == 1) {                                         /* to the list it came from */
        C.rn_on = 0, C.ai_item = 0;
        ov_open(OV_ARRI);
        C.ov_sel = arri_list_render();
        arri_list_say();
        return 1;
    }
    if (C.rn_on == 2) {
        if (!C.rn_play)                                         /* (its memory is being taken: a moment) */
            return 1;
        cmdq(FC_AUDIO_REC, C.rn_row, -1, -1, 2, 0, 0, 0, 0, 0);     /* (it has stopped and stands where it stood: the engine's) */
        called_off();
        return 1;
    }
    return 0;
}
void arrn_tick(void)
{
    const fd_rec *q = rc_get();
    if (C.rn_on == 1 && (!c_arr() || C.ov || !P.loop_n))        /* the arranger left, a list opened over it, the loop gone */
        C.rn_on = 0;
    if (C.rn_on == 1 && stale()) {
        int t[FD_NT + 1], fresh;
        if (tracks(t, &fresh)) picked(), picked_said();
        else C.rn_on = 0;
    }
    if (C.rn_on != 2 || !C.rn_play || (q->rn && (q->state == RC_WAIT || q->state == RC_ON || q->state == RC_END)))
        return;
    if (rc_rendered(0, 0) == g_done) {                              /* it ended with nothing laid: the clock stopped or the loop changed on a page, or there was no memory */
        called_off();
        return;
    }
    {
        const fd_tline *tl = m_tl(&P, C.rn_row);
        char nm[24], w[48], t[24];
        int i, a, n;
        rc_rendered(&a, &n);
        C.rn_on = 0;
        arrm_quiet(), arri_none();
        for (i = 0; i < tl->na; i++)
            if ((int)tl->arr[i].at >= a && (int)tl->arr[i].at < a + n) {
                arrm_blink(C.rn_row, (int)tl->arr[i].at, tl->arr[i].len);
                if (C.arr_nsel < ARR_NSEL)
                    C.arr_sel[C.arr_nsel].row = (int8_t)C.rn_row, C.arr_sel[C.arr_nsel++].at = (int)tl->arr[i].at;
            }
        arr_choose(C.rn_row);
        track_name(nm, sizeof nm), arr_bars_say(a, n, w, sizeof w), arr_name_say(P.t[C.rn_row].name, t, sizeof t);
        arrm_show("RENDERED", nm);
        say("Rendered %s to %s", w, t);
    }
}
int c_rn_words(char *l, char *r, int cap)
{
    if (!C.rn_on)
        return 0;
    if (C.rn_on == 1)
        snprintf(l, (size_t)cap, "RENDER TO"), track_name(r, cap);
    else {
        const int of = ((int)P.loop_n + 15) / 16, b = C.rn_play && rc_get()->rn ? (Q.apos - (int)P.loop_a) / 16 + 1 : 1;
        snprintf(l, (size_t)cap, "RENDER"), snprintf(r, (size_t)cap, "BAR %d/%d", b < 1 ? 1 : b > of ? of : b, of);
    }
    return 1;
}
int c_rn_clip(int *row, int *at, int *len, char *nm, int cap)
{
    if (C.rn_on != 1)
        return 0;
    *row = C.rn_row, *at = (int)P.loop_a, *len = (int)P.loop_n;
    fd_bars_name((int)P.loop_a, (int)(P.loop_a + P.loop_n) - 1, nm, cap);
    return 1;
}
