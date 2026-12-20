/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: the arranger on the Move (docs/mockups/arranger-move/NOTES.md, approved by the
 * owner 20 December 2026; docs/M0-AUDIT.md 620). Design A, the map: a pad row is a row of the timeline (a track, or a return or the
 * master in the third bank), time runs left to right, a pad is two steps of time and the steps under the pads are the ruler. The
 * zoom is the grid and names what a pad is. The screen draws the same four rows (core/ui.c), the lights are core/leds.c's.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"

/* what a pad is at each zoom, in 64ths of a bar (a quarter of a sixteenth): 8 bars, 4, 2 (the start), 1, then 1/2 to 1/32 */
static const int AZ_PAD[AZ_N] = { 512, 256, 128, 64, 32, 16, 8, 4, 2 };
const char *const AZ_NAME[AZ_N] = { "8 BARS", "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4", "1/8", "1/16", "1/32" };
static const char *const AZ_PAD_SAY[AZ_N + 1] = { "8 bars", "4 bars", "2 bars", "a bar", "half a bar", "a beat", "an eighth", "a sixteenth", "a 32nd", "a 64th" };
#define AZ_STEP_SAY (AZ_PAD_SAY + 1)                            /* a step is half a pad */

int c_arr(void) { return C.mode == MODE_SESSION && C.arr && !C.mixer && !C.sampling && !C.grab && !c_ssview(); }
int c_arr_step(void) { return AZ_PAD[clampi(C.arr_zoom, 0, AZ_N - 1)] / 2; }
static int span(void) { return 16 * c_arr_step(); }                           /* the steps' sixteen, in 64ths */
fd_tline *c_arr_tl(int row) { return m_tl(&P, row < FD_NT ? row : FD_NT + (row - FD_NT) % 3); }
static int row_h(int row) { return row < FD_NT ? row : FD_NT + (row - FD_NT) % 3; }      /* the engine's number: a track's t, a strip's FD_NT + s */
int c_arr_away(int row) { return row >= 0 && row < FD_NT + 3 && !(P.afol >> row_h(row) & 1); }
int c_arr_muted(int row) { return row < FD_NT ? P.t[row].mute != 0 : row < FD_NT + 2 && (P.rmute >> (row - FD_NT) & 1); }
const char *c_arr_name(int row, int idx, char *out, int cap)
{
    const fd_tline *tl = c_arr_tl(row);
    const int c = idx >= 0 && idx < tl->na ? tl->arr[idx].clip : 0;
    const fd_clip *k = &m_tclips(&P, row_h(row))[c % FD_NCA];
    if (k->name[0]) snprintf(out, (size_t)cap, "%.11s", k->name);
    else if (c >= FD_NC) snprintf(out, (size_t)cap, "OWN CLIP");     /* (as the page names one: web/js/main/05-session.js clipName) */
    else snprintf(out, (size_t)cap, "CLIP %d", c + 1);
    return out;
}
/* the song's length for the overviews: to the end of its last item or its loop, in whole screens of sixteen bars (the mockup's 48 bars
 * for a song that ends in bar 45), sixteen bars at least */
int c_arr_songlen(void)
{
    int h, i, end = (int)(P.loop_a + P.loop_n);
    for (h = 0; h < FD_NT + 3; h++) {
        const fd_tline *tl = m_tl(&P, h);
        for (i = 0; i < tl->na; i++)
            if ((int)(tl->arr[i].at + tl->arr[i].len) > end)
                end = (int)(tl->arr[i].at + tl->arr[i].len);
    }
    return end <= 256 ? 256 : (end + 255) / 256 * 256;
}

/* ------------------------------------------------------------------ words */
static void bars_said(int a, int n, char *out, int cap)             /* a stretch of 64ths, in bars, or in beats inside one bar */
{
    const int b0 = a / 64 + 1, b1 = (a + n - 1) / 64 + 1;
    if (n >= 64) {
        if (b0 == b1) snprintf(out, (size_t)cap, "bar %d", b0);
        else snprintf(out, (size_t)cap, "bars %d to %d", b0, b1);
    } else {
        const int e0 = a % 64 / 16 + 1, e1 = (a + n - 1) % 64 / 16 + 1;
        if (e0 == e1) snprintf(out, (size_t)cap, "bar %d, beat %d", b0, e0);
        else snprintf(out, (size_t)cap, "bar %d, beats %d to %d", b0, e0, e1);
    }
}
static void rows_said(char *out, int cap, int cap_first)
{
    if (C.arr_row >= FD_NT) snprintf(out, (size_t)cap, "%ceturn A, return B, master", cap_first ? 'R' : 'r');
    else snprintf(out, (size_t)cap, "%cracks %d to %d", cap_first ? 'T' : 't', C.arr_row + 1, C.arr_row + 4);
}
/* the arranger at rest, as the wheel's touch says it (rule 5): where the pads are, the chosen item, how many play their session */
void c_arr_words(char *out, int cap)
{
    char r[40], b[40];
    int n, on = c_on_session();
    rows_said(r, sizeof r, 0);
    bars_said(C.arr_at, span(), b, sizeof b);
    n = snprintf(out, (size_t)cap, "Arranger, %s, %s", r, b);
    if (on && n < cap)
        snprintf(out + n, (size_t)(cap - n), ". %d %s their session", on, on == 1 ? "plays" : "play");
}
static void say_where(void)                                       /* after the view moved: where it is now */
{
    char b[40];
    bars_said(C.arr_at, span(), b, sizeof b);
    b[0] = (char)toupper((unsigned char)b[0]);
    say("%s", b);
}

/* ------------------------------------------------------------------ the view */
static int ph64(void) { return Q.apos * 4; }
static int in_view(int p) { return p >= C.arr_at && p < C.arr_at + span(); }
static void moved(void) { C.arr_fol = in_view(ph64()); }          /* scrolled away it stops following; back over the playhead it follows again */
static void view_to(int at)
{
    const int end = c_arr_songlen() * 4 + span();                 /* (a screen past the song's end, where it may grow) */
    C.arr_at = clampi(at, 0, end > span() ? end - span() : 0);
    moved();
}
void arr_hold_tick(void);
void arr_tick(void)
{
    const int p = ph64();
    static char proj[64];
    if (strcmp(proj, st_project_name())) {                        /* another project: its own loop, from its start */
        snprintf(proj, sizeof proj, "%s", st_project_name());
        C.arr_lpa = C.arr_lpn = 0, C.arr_at = 0, C.arr_fol = 1, C.sm_from = 0;
    }
    if (P.loop_n)                                                 /* the loop as it is, wherever it was set: kept for Loop's click while it is off */
        C.arr_lpa = (int)P.loop_a, C.arr_lpn = (int)P.loop_n;
    if (!c_arr())
        return;
    arr_hold_tick();
    arri_tick();
    if (Q.playing && C.arr_fol && !in_view(p))                    /* a screen at a time */
        C.arr_at = p / span() * span();
}
static void zoom_to(int z)
{
    char b[40];
    const int was = C.arr_zoom, p = ph64(), anchor = in_view(p) ? p : C.arr_at;
    C.arr_zoom = clampi(z, 0, AZ_N - 1);
    if (C.arr_zoom == was)
        return;
    C.arr_at = anchor / span() * span();                          /* the screenful that holds the playhead, or the old left edge */
    moved();
    bars_said(C.arr_at, span(), b, sizeof b);
    b[0] = (char)toupper((unsigned char)b[0]);
    say("A step is %s%s. %s", AZ_STEP_SAY[C.arr_zoom], c_arr_step() < 4 ? ", places land on the sixteenth" : "", b);
}

/* ------------------------------------------------------------------ in and out */
static void place_said(void)                                      /* "Arranger, bar 6": where the playhead is */
{
    say("Arranger, bar %d", Q.apos / 16 + 1);
}
void arr_enter(void)                                              /* a press on ARRANGE (decided 2) */
{
    C.sarr = 0, C.arr = 1, C.spg = SP_CLIP;
    C.sbelt_until = 0;
    if (C.arr_ch < 0 || C.arr_ch > FD_NT + 2)
        C.arr_ch = C.trk;
    C.arr_fol = 1;
    say_view();
}
void arr_out(void)                                                /* Back, at the end of everything: out to SESSION, the clips */
{
    C.arr = 0, C.sarr = 0, C.spg = SP_CLIP;
    say_view();
}
/* Shift + a double click of Session, from anywhere: the arranger; again, back where you were (decided 2 and 7) */
void arr_shortcut(void)
{
    if (c_arr() && C.sm_from) {
        C.sm_from = 0;
        C.mode = C.sm_mode, C.arr = C.sm_arr, C.sview = C.sm_sview, C.mixer = C.sm_mixer, C.spg = C.sm_spg, C.sarr = 0;
        say_view();
        return;
    }
    if (c_arr()) {                                                /* in already, come by the wheel: nowhere to go back to */
        place_said();
        return;
    }
    C.sm_mode = C.mode, C.sm_arr = C.arr, C.sm_sview = C.sview, C.sm_mixer = C.mixer, C.sm_spg = C.spg, C.sm_from = 1;
    view_reset();
    C.mode = MODE_SESSION, C.arr = 1, C.sarr = 0, C.sview = 0, C.mixer = 0, C.mixbank = 0, C.spg = SP_CLIP;
    if (C.arr_ch < 0 || C.arr_ch > FD_NT + 2)
        C.arr_ch = C.trk;
    C.arr_fol = 1;
    arr_tick();
    place_said();
}
/* the Session button's click in the arranger: the chosen track's pads, and the arranger again from there (decided 2; clash 3) */
void arr_to_note(void)
{
    view_reset();
    C.mode = MODE_NOTE;
    if (C.arr_ch >= FD_NT) {                                      /* a return or the master chosen: the returns and the master, that one chosen (answer 2) */
        C.sview = 1, C.strk = C.arr_ch - FD_NT;
        if (!C.sxin[C.strk]) C.sxin[C.strk] = 1, C.sxsel[C.strk] = (uint8_t)c_sx_box_at(C.strk, c_sx_first(C.strk));
        sx_page_say(C.strk);
        return;
    }
    C.sview = 0;
    if (C.arr_ch != C.trk)
        C.trk = C.arr_ch, C.bank = C.trk / 4;
    C.tpop_until = C.now + 1000u, C.tpop_trk = C.trk;              /* (the track popup, as a track chosen shows it) */
    say("Track %d, %s, %s", C.trk + 1, T()->name, FD_TYPE_NAME[T()->type]);
}

/* ------------------------------------------------------------------ the controls */
int arr_back(void)                                                /* Back: one thing at a time. 1: done */
{
    if (!c_arr())
        return 0;
    if (arri_back())
        return 1;
    arr_out();
    return 1;
}
void arr_wheel(int d)
{
    const int ht = held_track();
    if (ht >= 0 || held_sx() >= 0)                                /* (a row's button held: its pan, as in Note Mode: wheel_turn) */
        return;
    if (arri_wheel(d))                                            /* an item held: it moves; an empty pad held: its clips (622) */
        return;
    if (C.shift.down || C.shift_latch) {                          /* Shift + the wheel: zoom (the left hand's Shift is Shift) */
        C.shift.used = 1;
        zoom_to(C.arr_zoom + (d > 0 ? 1 : -1));
        return;
    }
    view_to(C.arr_at + d * 2 * c_arr_step());                     /* along the song, a pad a click */
    say_where();
}
void arr_arrows(int d)
{
    if (arri_arrows(d))
        return;
    if (c_shift()) {                                              /* the song's start or end */
        const int end = c_arr_songlen() * 4;
        view_to(d < 0 ? 0 : (end - 1) / span() * span());
    } else
        view_to(C.arr_at + d * span());                           /* a screenful back or on */
    say_where();
}
void arr_plus_minus(int d)                                        /* the rows in three banks: tracks 1 to 4, 5 to 8, the returns and the master */
{
    char r[40];
    const int to = clampi(C.arr_row - d * 4, 0, FD_NT);
    if (arri_rows(d))
        return;
    if (to == C.arr_row) {
        rows_said(r, sizeof r, 1);
        say("%s, the %s", r, d > 0 ? "first" : "last");
        return;
    }
    C.arr_row = to;
    rows_said(r, sizeof r, 1);
    say("%s", r);
}
static void row_choose(int row)
{
    C.arr_ch = row;
    if (row < FD_NT) {
        if (row != C.trk)
            C.trk = row, C.bank = row / 4;
        say("Track %d, %s", row + 1, P.t[row].name);
    } else {
        C.strk = row - FD_NT;
        say("%s", sx_name(row - FD_NT));
    }
}
/* a track button: chooses the row; Shift swaps the banks of tracks; Mute + it mutes, with Shift solos (clash 7, as Note Mode) */
void arr_track_btn(int i, int down)
{
    btn *b = &C.trkb[i];
    int row = C.arr_row + i;
    if (!down) {
        if (b->down && !b->used && !b->held && row <= FD_NT + 2) {
            if (row != C.arr_ch)
                row_choose(row);
            else {                                                /* a second click: that row back to the arrangement, from the playhead (decided 13; ARR_BACK t, 609) */
                char w[16], a[16];
                if (row < FD_NT) snprintf(w, sizeof w, "Track %d", row + 1), snprintf(a, sizeof a, "TRACK %d", row + 1);
                else snprintf(w, sizeof w, "%s", sx_name(row - FD_NT)), snprintf(a, sizeof a, "%s", row == FD_NT + 2 ? "MASTER" : row == FD_NT ? "RETURN A" : "RETURN B");
                if (c_arr_away(row) && cmd(FC_ARR_BACK, row_h(row), -1, 0, 0, 0, 0))
                    toast(a, "ARRANGE");
                say("%s plays the arrangement", w);
            }
        }
        b->down = b->held = b->used = 0;
        return;
    }
    if (row > FD_NT + 2)                                          /* the third bank's fourth button: dark */
        return;
    if (c_shift()) {                                              /* Shift + a button: that row of the other bank of tracks; from the third, tracks 1 to 4 (answer 3) */
        C.shift.used = 1, C.toggle.used = C.toggle.used || C.toggle.down;
        C.arr_row = C.arr_row == 0 ? 4 : 0, row = C.arr_row + i;
        row_choose(row);
        return;
    }
    if (C.mute.down) {
        C.mute.used = 1;
        if (row < FD_NT)
            track_mute(row, C.shift.down);
        else if (row == FD_NT + 2) {
            toast("NO MUTE", "ON THE MASTER");
            say("NO MUTE ON THE MASTER. It is what is heard");
        } else if (cmd(FC_STRIP_FX, -1, -1, row - FD_NT, 4, 0, (P.rmute >> (row - FD_NT) & 1) ? 0.0f : 1.0f))
            say("%s %s", sx_name(row - FD_NT), (P.rmute >> (row - FD_NT) & 1) ? "muted" : "unmuted");
        return;
    }
    if (C.copy.down || C.del.down)
        return;
    press(b);
}
int arr_held_row(void)                                            /* the row whose button is held, or -1 */
{
    int i;
    for (i = 0; c_arr() && i < 4; i++)
        if (C.trkb[i].down && C.arr_row + i <= FD_NT + 2)
            return C.arr_row + i;
    return -1;
}

/* ------------------------------------------------------------------ the knobs: 5 LOOP FROM, 6 LOOP LEN, 7 TEMPO, 8 ZOOM; 1 to 4 the
 * chosen item's (dark with nothing chosen) */
static void loop_knob_show(int i, int speak);
static void loop_knob(int i, int d);
static void card(const char *name, int pic, const char *value)
{
    snprintf(C.arr_card[0], sizeof C.arr_card[0], "%s", name);
    snprintf(C.arr_card[1], sizeof C.arr_card[1], "%s", value);
    C.arr_card[2][0] = (char)pic;
    C.pop = POP_ARR, C.pop_until = C.now + 1000u;
}
static void knob_show(int i, int speak)
{
    char v[16];
    if (i == 6) {
        snprintf(v, sizeof v, "%d BPM", (int)lroundf(P.bpm));
        card("TEMPO", AC_TEMPO, v);
        if (speak) say("Tempo, %d beats a minute", (int)lroundf(P.bpm));
    } else if (i == 7) {
        card("ZOOM", AC_ZOOM, AZ_NAME[C.arr_zoom]);
        if (speak) say("Zoom, a pad is %s%s", AZ_PAD_SAY[C.arr_zoom], c_arr_step() < 4 ? ". Places land on the sixteenth" : "");
    }
}
int arr_knob_touch(int i, int on)                                 /* 1: the arranger took the touch */
{
    if (!c_arr())
        return 0;
    if (i < 4)
        return arri_knob_touch(i, on);
    if (on && (i == 6 || i == 7)) {
        C.pop_enc = i;
        knob_show(i, 1);
    } else if (on && (i == 4 || i == 5)) {
        C.pop_enc = i;
        loop_knob_show(i, 1);
    } else if (on && C.pop == POP_ARR)                            /* a knob with no job here: the last card does not stand in for it */
        C.pop = POP_NONE;
    return 1;
}
int arr_knob(int i, int d)                                        /* 1: the arranger took the turn */
{
    if (!c_arr())
        return 0;
    if (i < 4)
        return arri_knob(i, d);
    if (i == 4 || i == 5) {                                       /* LOOP FROM, LOOP LEN */
        C.pop_enc = i;
        loop_knob(i, d);
    } else if (i == 6) {                                          /* TEMPO, a beat a minute a click; Shift a tenth */
        cmd(FC_TEMPO, -1, -1, 0, 0, 0, clampf(P.bpm + (float)d * (c_shift() ? 0.1f : 1.0f), 40, 240));
        C.pop_enc = i;
        knob_show(i, 0);
        say("%d", (int)lroundf(P.bpm));
    } else if (i == 7) {                                          /* ZOOM, a level in six clicks */
        int n;
        C.acc[i] += d, n = C.acc[i] / 6, C.acc[i] -= n * 6;
        C.pop_enc = i;
        if (n)
            zoom_to(C.arr_zoom + n);                              /* (turned up, in: all the way, a pad is 1/32) */
        knob_show(i, 0);
    }
    return 1;
}


/* ------------------------------------------------------------------ playing and the loop (M0-AUDIT 621). A step's click: the
 * playhead there, at its release; a double click starts with the same and plays. A step held and a later one pressed: the loop over
 * them and all between, on. Loop's click: the loop off, and on again with the same bars */
static int step16(int i) { return (C.arr_at + i * c_arr_step()) / 4; }   /* a step's place, in sixteenths (the two finest zooms land on the sixteenth) */
static void place_text(int p16, char *out, int cap, int big)      /* BAR 17, 17.3, 17.3.2 at the finest; big: "BAR 17" on a bar line */
{
    const int bar = p16 / 16 + 1, beat = p16 % 16 / 4 + 1, six = p16 % 4 + 1;
    if (p16 % 16 == 0 && big) snprintf(out, (size_t)cap, "BAR %d", bar);
    else if (p16 % 16 == 0) snprintf(out, (size_t)cap, "%d", bar);
    else if (p16 % 4 == 0 || c_arr_step() >= 4) snprintf(out, (size_t)cap, "%d.%d", bar, beat);
    else snprintf(out, (size_t)cap, "%d.%d.%d", bar, beat, six);
}
static void place_said_of(int p16, char *out, int cap)            /* "bar 17", "bar 17, beat 3", "bar 17, beat 3, sixteenth 2" */
{
    const int bar = p16 / 16 + 1, beat = p16 % 16 / 4 + 1, six = p16 % 4 + 1;
    if (p16 % 16 == 0) snprintf(out, (size_t)cap, "bar %d", bar);
    else if (p16 % 4 == 0) snprintf(out, (size_t)cap, "bar %d, beat %d", bar, beat);
    else snprintf(out, (size_t)cap, "bar %d, beat %d, sixteenth %d", bar, beat, six);
}
static void loop_set(int a16, int n16)
{
    if (n16 > 0)
        C.arr_lpa = a16, C.arr_lpn = n16;
    cmd(FC_ARR_LOOP, -1, -1, a16, n16 > 0 ? n16 : 0, 1, 0);
}
static void loop_said(void)
{
    char a[40], b[40];
    const int la = (int)P.loop_a, ln = (int)P.loop_n;
    if (!ln) {
        say("Loop off");
        return;
    }
    place_said_of(la, a, sizeof a);
    if (la % 16 == 0 && ln % 16 == 0) {
        if (ln == 16) snprintf(b, sizeof b, "bar %d", la / 16 + 1);
        else snprintf(b, sizeof b, "bars %d to %d", la / 16 + 1, (la + ln) / 16);
        say("Loop, %s", b);
    } else {
        place_said_of(la + ln, b, sizeof b);
        say("Loop, from %s to %s", a, b);
    }
}
/* Loop's click: off, and on again with the same bars (the Move keeps them while it is off, as the page does) */
static void loop_click(void)
{
    if (P.loop_n)
        C.arr_lpa = (int)P.loop_a, C.arr_lpn = (int)P.loop_n, loop_set((int)P.loop_a, 0);
    else if (C.arr_lpn)
        loop_set(C.arr_lpa, C.arr_lpn);
    else {
        toast("NO LOOP", "YET");
        say("No loop yet. Hold a step and press a later one");
        return;
    }
    loop_said();
}
static void len_text(int n16, char *out, int cap)                /* 8 BARS, 1 BAR, 6 BEATS, 3/16 */
{
    if (n16 % 16 == 0) snprintf(out, (size_t)cap, n16 == 16 ? "1 BAR" : "%d BARS", n16 / 16);
    else if (n16 % 4 == 0) snprintf(out, (size_t)cap, n16 == 4 ? "1 BEAT" : "%d BEATS", n16 / 4);
    else snprintf(out, (size_t)cap, "%d/16", n16);
}
static void len_said(int n16, char *out, int cap)
{
    if (n16 % 16 == 0) snprintf(out, (size_t)cap, n16 == 16 ? "1 bar" : "%d bars", n16 / 16);
    else if (n16 % 4 == 0) snprintf(out, (size_t)cap, n16 == 4 ? "1 beat" : "%d beats", n16 / 4);
    else snprintf(out, (size_t)cap, "%d sixteenths", n16);
}
/* knobs 5 LOOP FROM and 6 LOOP LEN: a step a click, on the zoom's grid; LOOP LEN turned all the way down is OFF */
static void loop_knob_show(int i, int speak)
{
    char v[16], w[40];
    const int on = P.loop_n != 0, a = on ? (int)P.loop_a : C.arr_lpa, n = on ? (int)P.loop_n : 0;
    if (i == 4) {
        place_text(a, v, sizeof v, 1);
        card("LOOP FROM", on ? AC_LOOP : AC_LOOPOFF, v);
        if (speak) place_said_of(a, w, sizeof w), say("Loop from, %s%s", w, on ? "" : ". The loop is off");
    } else {
        if (n) len_text(n, v, sizeof v);
        else snprintf(v, sizeof v, "OFF");
        card("LOOP LEN", n ? AC_LOOP : AC_LOOPOFF, v);
        if (speak && n) len_said(n, w, sizeof w), say("Loop length, %s", w);
        else if (speak) say("Loop length, off");
    }
}
static void loop_knob(int i, int d)
{
    const int st = c_arr_step() >= 4 ? c_arr_step() / 4 : 1, on = P.loop_n != 0;
    char w[40];
    if (i == 4) {                                                 /* where it starts: the loop moves, its length kept */
        const int a = clampi((on ? (int)P.loop_a : C.arr_lpa) / st * st + d * st, 0, FD_ARR_END - st);
        if (on) loop_set(a, (int)P.loop_n);
        else C.arr_lpa = a;
        place_said_of(a, w, sizeof w);
        w[0] = (char)toupper((unsigned char)w[0]);
        say("%s", w);
    } else {                                                      /* how long: all the way down, off */
        const int n = clampi((on ? (int)P.loop_n : 0) / st * st + d * st, 0, 999 * 16);
        loop_set(on ? (int)P.loop_a : C.arr_lpa, n);
        if (n) len_said(n, w, sizeof w), say("%s", w);
        else say("Loop off");
    }
    loop_knob_show(i, 0);
}

/* ------------------------------------------------------------------ Loop, held: the steps are the whole song, a step a screenful */
int c_arr_pages(void) { return C.loop.down && C.loop.held && c_arr(); }
static void pages_said(void)
{
    char b[40];
    bars_said(C.arr_at, span(), b, sizeof b);
    say("Song, page %d, %s", C.arr_at / span() + 1, b);
}
void arr_loop(int down)
{
    if (down) {
        press(&C.loop);
        memset(C.step, 0, sizeof C.step);
        return;
    }
    if (C.loop.down && !C.loop.used && !C.loop.held)            /* a click, at its release: the loop off, or on again */
        loop_click();
    C.loop.down = C.loop.held = 0;
    memset(C.step, 0, sizeof C.step);
}

/* ------------------------------------------------------------------ the pads and the steps */
void arr_pad(int pad, int vel)
{
    (void)vel;
    C.arr_pdown |= 1u << pad;
    arri_pad(pad);
}
void arr_pad_up(int pad)
{
    C.arr_pdown &= ~(1u << pad);
    arri_pad_up(pad);
}
static int g_sclick = -1;                                         /* the step last clicked, for its double click */
static uint32_t g_sclick_t;
void arr_step(int i)
{
    int j;
    press(&C.step[i]);
    if (arri_step(i)) {                                           /* an item held: cut there (622) */
        C.step[i].used = 1;
        return;
    }
    if (c_arr_pages()) {                                          /* Loop held: that screenful */
        C.loop.used = 1, C.step[i].used = 1;
        view_to(i * span());
        pages_said();
        return;
    }
    for (j = 0; j < 16; j++)                                      /* a step held and another pressed: the loop over both and all between, on */
        if (j != i && C.step[j].down) {
            const int lo = j < i ? j : i, hi = j < i ? i : j, a = step16(lo), e = step16(hi + 1) > a ? step16(hi + 1) : a + 1;
            C.step[i].used = C.step[j].used = 1;
            loop_set(a, e - a);
            loop_said();
            return;
        }
    if (g_sclick == i && C.now - g_sclick_t <= FD_DOUBLE_MS) {    /* a double click: there, and play (its first click took the playhead there) */
        C.step[i].used = 1, g_sclick = -1;
        if (!Q.playing)
            cmd(FC_PLAY, -1, -1, 1, 0, 0, 0);
        say("Playing, bar %d", Q.apos / 16 + 1);
    }
}
void arr_step_up(int i)
{
    btn *b = &C.step[i];
    if (b->down && !b->used && !b->held && !c_arr_pages()) {      /* a click, at its release: the playhead there, playing or stopped */
        char w[40];
        const int p = step16(i);
        cmd(FC_ARR_SEEK, -1, -1, p, 1, 1, 0);                    /* (playing: on the launch quantize, the step blinking until then: decided 12, 611) */
        C.arr_fol = 1;
        g_sclick = i, g_sclick_t = C.now;
        place_said_of(p, w, sizeof w);
        w[0] = (char)toupper((unsigned char)w[0]);
        say("%s", w);
    }
    b->down = b->held = b->used = 0;
}
void arr_hold_tick(void)
{
    if (!c_arr())
        return;
    if (C.loop.down && !C.loop.held && C.now - C.loop.t >= FD_HOLD_MS) {
        C.loop.held = 1;
        if (!C.loop.used)
            pages_said();
    }
}
