/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: buttons.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"

/* ------------------------------------------------------------------ buttons */
static int rec_takes(int t) { return P.t[t].type != TY_AUDIO && !c_tumbling(t); }       /* a track whose clips take notes played */
void press(btn *b) { b->down = 1, b->held = 0, b->used = 0, b->t = C.now; }

static void track_btn(int row, int down)
{
    btn *b = &C.trkb[row];
    const int t = C.bank * 4 + row;
    if (C.ov && !down && c_arr()) {                     /* a row's button let go under a list: ended, no click (655) */
        b->down = b->held = b->used = 0;
        return;
    }
    if (C.ov)
        return;
    if (c_sview()) {                                    /* the returns and the master: the first three buttons, the fourth dark (34 D) */
        if (down && row < 3 && C.mute.down) {           /* Mute + its button: a return muted or heard again, as a track is (263); the one state the mixer sets */
            C.mute.used = 1;
            if (row == 2) {
                toast("NO MUTE", "ON THE MASTER");
                say("NO MUTE ON THE MASTER. It is what is heard");
            } else if (cmd(FC_STRIP_FX, -1, -1, row, 4, 0, (P.rmute >> row & 1) ? 0.0f : 1.0f))
                say("%s %s", sx_name(row), (P.rmute >> row & 1) ? "muted" : "unmuted");
            return;
        }
        if (down && row < 3 && C.copy.down) {           /* Copy + a return's button: copied; Copy + the other's: put there, as a track's (276) */
            C.copy.used = 1;
            if (row == 2) {
                toast("NOT DONE", "");
                say("A return is copied over the other return only");
            } else if (!C.tcb || C.tcb == FD_NT + row + 1) {
                C.tcb = FD_NT + row + 1, cb_unarm();
                toast(row ? "RETURN B" : "RETURN A", "COPIED");
                say("%s copied. Keep Copy held and press the other return's button to put it there", sx_name(row));
            } else if (cmd(FC_TRACK_COPY, FD_NT + row, -1, C.tcb - 1, 0, 0, 0)) {
                C.sxsel[row] = (uint8_t)c_sx_box_at(row, c_sx_first(row));
                toast("COPIED TO", row ? "RETURN B" : "RETURN A");
                say("%s copied to %s. Undo brings back what %s held", sx_name((C.tcb - 1 - FD_NT) % 3), sx_name(row), sx_name(row));
            }
            return;
        }
        if (down && row < 3) {
            C.strk = row; if (!C.sxin[row]) C.sxin[row] = 1, C.sxsel[row] = (uint8_t)c_sx_box_at(row, c_sx_first(row));     /* (first in, on its first box: MIX is last, 241) */
            sx_page_say(row);
            press(b);                                   /* (held: the wheel its pan, Volume its level, as a track's button held: 263) */
        } else if (!down)
            b->down = b->held = b->used = 0;
        return;
    }
    if (c_arr()) {                                      /* the arranger: the rows' names, as in Note Mode (M0-AUDIT 620, clash 7) */
        arr_track_btn(row, down);
        return;
    }
    if (C.mode == MODE_SESSION) {
        if (down)
            session_track_btn(row);
        return;
    }
    if (down) {
        if (c_shift()) {                                /* Shift + track: the same row in the other bank */
            C.bank ^= 1;
            track_select(C.bank * 4 + row);
            return;
        }
        if (C.mute.down) {
            track_mute(t, C.shift.down);
            return;
        }
        if (C.copy.down) {                              /* Copy + a track's button: that track copied; Copy + another's: put there (docs/M0-AUDIT.md 99) */
            char a[12];
            C.copy.used = 1;
            snprintf(a, sizeof a, "TRACK %d", t + 1);
            if (!C.tcb || C.tcb == t + 1) {
                C.tcb = t + 1, cb_unarm();
                toast(a, "COPIED");
                say("Track %d copied. Keep Copy held and press another track's button to put it there", t + 1);
            } else if (cmd(FC_TRACK_COPY, t, -1, C.tcb - 1, 0, 0, 0)) {
                C.indev[t] = 0, C.nlast[t] = 0, C.spage[t] = 0, C.dev[t] = DV_SOUND;
                memset(C.page[t], 0, sizeof C.page[t]);
                toast("COPIED TO", a);
                say("Track %d copied to track %d. Undo brings back what track %d held", C.tcb, t + 1, t + 1);
            }
            return;
        }
        if (C.del.down)
            return;
        press(b);
        return;
    }
    if (b->down && !b->used && !b->held && t != C.trk)
        track_select(t);
    else if (b->down && !b->used && !b->held)
        say_view();
    b->down = b->held = b->used = 0;
}

static void capture_now(void)                          /* what was just played, into the chosen clip */
{
    keep("CAPTURE");
    if (cmdq(FC_CAPTURE, C.trk, c_lo_sel(C.trk), -1, 0, 0, 0, 0, 0, 0)) {
        char b[16];
        snprintf(b, sizeof b, "%d NOTE%s", (int)R.result, R.result == 1 ? "" : "S");
        toast("CAPTURED", b);
        if (c_lo_sel(C.trk) >= FD_NC) say("Captured %d note%s into its own clip", (int)R.result, R.result == 1 ? "" : "s");
        else say("Captured %d note%s into clip %d", (int)R.result, R.result == 1 ? "" : "s", T()->clip_sel + 1);
        if (C.spage[C.trk] >= c_clip()->pages)
            C.spage[C.trk] = c_clip()->la;
    } else if (R.code == FD_E_NOTHING_CAPTURED) {
        toast("NOTHING", "PLAYED YET");
        say("Nothing was played to capture");
    } else
        refused();
    g_keep = 0;
}

/* Nothing at all on any timeline: no item and no lane's point, on no track and no strip (563) */
static int arr_blank(void)
{
    int h;
    for (h = 0; h < FD_NT + 3; h++)
        if (m_tl(&P, h)->na || m_tl(&P, h)->napt)
            return 0;
    return 1;
}
/* The Move's Play is the page's: it plays the arrangement, and takes no track off it (the owner, docs/M0-AUDIT.md 563; before, 517, each track
 * with nothing under the playhead was launched). Only a project with nothing on any timeline, where the page's Play is silent, launches: each
 * track and strip that follows its empty arrangement plays its chosen clip, which takes it to its session, as any launch does. Record the same.
 * a: LAUNCH's a (2: with the clock stopped, the clip waits for Play) */
static void move_launch_but(int a, int skip)
{
    int h;
    if (!arr_blank())
        return;
    for (h = 0; h < FD_NT + 3; h++)
        if (h != skip && (P.afol >> h & 1))
            cmd(FC_LAUNCH, h, h < FD_NT ? P.t[h].clip_sel % FD_NC : P.ssel[h - FD_NT] < FD_NC ? P.ssel[h - FD_NT] : Q.sx[h - FD_NT].clip >= 0 && Q.sx[h - FD_NT].clip < FD_NC ? Q.sx[h - FD_NT].clip : 0, a, 0, 0, 0);
}
/* Record may launch the clip in hand, to be recorded into: not on a track (or strip) h that follows an arrangement with something on it (563) */
static int rec_may_launch(int h) { return !(P.afol >> h & 1) || arr_blank(); }
static void move_launch_empty(int a) { move_launch_but(a, -1); }

/* A new clip recorded, as the page's record button on an empty slot records one (REC_CLIP, docs/BETA19-SPEC.md 1): into the chosen track's chosen
 * slot, when that track takes notes and the slot holds no clip. It grows a bar at a time while it is played into; Record again ends it at its bar
 * line (RECORD 2), and once more at once (RECORD 0). The Move says the end of each it began (rnew_watch) */
static int rec_new_here(void)                           /* as the engine's REC_CLIP takes a slot (fd_clip_blank): a used clip with no notes is a clip, and Record and Play
                                                           do there what they did before (the design session's answer 10) */
{
    return c_lo() < FD_NT && rec_takes(C.trk) && T()->clip_sel < FD_NC && fd_clip_blank(&T()->clip[T()->clip_sel]);
}
static int rec_new_any(void)                            /* a new clip is being recorded, on any track: whoever began it */
{
    int t;
    for (t = 0; t < FD_NT; t++)
        if (q_rec_clip(t) >= 0)
            return 1;
    return 0;
}
static int rec_new(const char *before)                  /* REC_CLIP sent and said; 0 refused (said once by cmd, nothing of success) */
{
    const int t = C.trk, c = T()->clip_sel;
    char b[16];
    if (!cmd(FC_REC_CLIP, t, c, 0, 0, 0, 0))
        return 0;
    C.rnew = t * 16 + c + 1, C.rnew_seen = 0;
    snprintf(b, sizeof b, "CLIP %d", c + 1);
    toast("REC NEW", b);
    say("%sRecording a new clip in slot %d%s. It grows a bar at a time. Record again to end it.", before ? before : "", c + 1,
        Q.playing && Q.tr[t].queued == c ? " from the next bar" : "");
    return 1;
}
int c_rec_new(void) { return rec_new(0); }
int c_rec_takes(int t) { return rec_takes(t); }
/* each tick: the new clip the Move began has ended, by whatever ended it, said once with the bars it came to */
static void rnew_watch(void)
{
    const int t = (C.rnew - 1) / 16, c = (C.rnew - 1) % 16;
    char a[16], b[16];
    int bars;
    if (!C.rnew)
        return;
    if (q_rec_clip(t) == c) {
        if (Q.playing && Q.tr[t].clip == c)
            C.rnew_seen = 1;
        return;
    }
    C.rnew = 0;
    if (!C.rnew_seen || !P.t[t].clip[c].used)           /* never began: the slot is empty again, and nothing is said (the design session's answer 1) */
        return;
    bars = (P.t[t].clip[c].len + 15) / 16;
    snprintf(a, sizeof a, "CLIP %d", c + 1);
    snprintf(b, sizeof b, "%d BAR%s", bars, bars == 1 ? "" : "S");
    toast(a, b);
    say("Clip %d recorded, %d bar%s.", c + 1, bars, bars == 1 ? "" : "s");
}
/* A track that has something on the timeline taken off it, by a clip launched or recorded: said, with the way back, and shown the first time, when every one had followed it (599) */
static void afol_watch(void)
{
    const uint16_t was = C.afol_was, gone = (uint16_t)(was & ~P.afol);
    int h, first = -1, n = 0;
    C.afol_was = P.afol;
    if (!C.afol_seen) {
        C.afol_seen = 1;
        return;
    }
    for (h = 0; h < FD_NT + 3; h++)
        if (gone >> h & 1 && m_tl(&P, h)->na) {
            n++;
            if (first < 0)
                first = h;
        }
    if (!n)
        return;
    if (was == FD_AFOL_ALL) {
        char a[16];
        if (n > 1) snprintf(a, sizeof a, "%d TRACKS", n);
        else if (first < FD_NT) snprintf(a, sizeof a, "TRACK %d", first + 1);
        else snprintf(a, sizeof a, "%s", first == FD_NT + 2 ? "MASTER" : first == FD_NT ? "RETURN A" : "RETURN B");
        toast(a, "ON SESSION");
    }
    if (n > 1) say("%d tracks play their session now, not the arrangement. Shift and Record, TRACKS, takes them back", n);
    else if (first < FD_NT) say("Track %d plays its session now, not the arrangement. Shift and Record, TRACKS, takes it back", first + 1);
    else say("%s plays its session now, not the arrangement. Shift and Record, TRACKS, takes it back", sx_name(first - FD_NT));
}
/* A knob or a fader let go while Record is on (599): its own value alone, while another is still held; the last one let go ends them all, the locks' too */
void rec_hand_off(int knob)
{
    int i, any = 0;
    for (i = 0; i < 8; i++)
        any |= C.touch[i] != 0;
    any |= c_fad_any();
    if (any && P.rlanes) {
        if (knob >= 0 && knob < 8 && C.held[knob].on)
            cmdq(FC_LANE_TOUCH, C.held[knob].t, -1, C.held[knob].dv, 0, C.held[knob].id, (int)C.held[knob].in, 0, 0, 0);
    } else
        cmdq(FC_LOCK_REC_END, -1, -1, -1, 0, 0, 0, 0, 0, 0);
    if (knob >= 0 && knob < 8)
        C.held[knob].on = 0;
}
/* each tick: a Record pass had notes that found no room for a clip of their own (q_rec_lost, 617): told once a pass, wherever the Move is. Another
 * project's count, and the one there is at the start, are taken as they are (625) */
static void rec_lost_watch(void)
{
    static int was = -1;
    static char proj[64];
    const int now = q_rec_lost(), other = strcmp(proj, st_project_name()) != 0;
    if (other)
        snprintf(proj, sizeof proj, "%s", st_project_name());
    if (was >= 0 && !other && now > was) {
        const int why = q_rec_lost_why();               /* (691: set before the count goes up) */
        if (why == RL_SESSION) toast("GONE TO", "SESSION"), say("Not recorded: this track went to its session");
        else if (why == RL_LOOP) toast("OUT OF", "THE LOOP"), say("Not recorded: the loop no longer reaches that bar");
        else if (why == RL_ITEMS) toast("A TRACK HAS", "64 ITEMS"), say("Not recorded: a track has 64 items");      /* (the session written into a full row: 813) */
        else toast("NO ROOM", "TO RECORD"), say("Not recorded: this track has no room for another clip of its own");
    }
    was = now;
}
static void mode_click(void)                            /* a quick click of Session: the mode */
{
    C.mixbank = 0;
    view_reset();
    if (C.mode == MODE_NOTE && C.arr)                   /* back to the arranger: its row the chosen track, or the strip whose page this is (650) */
        arr_from_note();
    C.mode = C.mode == MODE_NOTE ? MODE_SESSION : MODE_NOTE;
    if (C.mode == MODE_SESSION && C.arr)                /* back to the arranger from where its Session button went, a return's too (620; answer 2), whatever page a mixer was left on (675) */
        C.sview = 0, C.spg = SP_CLIP;
    C.mixer = 0, C.mix_from = 0;                        /* (a mixer left by the mode's click forgets where it was opened from, as Back's closing does: G, 381) */
    say_view();
}
/* Shift + a single click of Session, once no second one can come: what it does on each page (664). click 0: Session let go after something else was done with it held */
static void mode_shift_click(int click)
{
    if (click && !C.sampling && !C.ov && ((C.mode == MODE_NOTE && C.mixer) || C.mode == MODE_SESSION) && C.spg >= SP_TRACK && C.spg <= SP_SB) {
        C.mixbank = !C.mixbank;                         /* (the mixer's columns, as a click there flips them) */
        say(C.mixbank ? "Returns and master" : "Tracks");
    } else if (!(C.mode == MODE_NOTE && C.mixer)) {     /* the returns and the master in place of the tracks, and again back (the owner, 34 D) */
        view_reset();                                   /* (a step held, a list, Sampling Mode: none of them crosses to the other side; 284) */
        C.sview = !C.sview;                             /* (in Session Mode it stays there: their clips on the first three columns, 34 E) */
        if (C.mode == MODE_SESSION)
            C.spg = SP_CLIP;
        if (C.mode == MODE_SESSION && click)
            C.arr = 0, C.sarr = 0;                      /* (from the arranger: the returns' clips, as today in Session Mode) */
        if (C.sview) {
            if (!C.sxin[C.strk]) C.sxin[C.strk] = 1, C.sxsel[C.strk] = (uint8_t)c_sx_box_at(C.strk, c_sx_first(C.strk));     /* (on its first effect: 243) */
            sx_page_say(C.strk);
        } else
            say_view();
    } else                                              /* (a return's or the master's page of Note Mode's mixer: the mode) */
        mode_click();
}
static void on_cc(int cc, int v)
{
    const int down = v > 0;
    const int rel = v < 64 ? v : v - 128;
    if (cc != CC_MODE && C.toggle.down)
        C.toggle.used = 1;
    if (cc != CC_SHIFT && C.shift.down)
        C.shift.used = 1;
    if (cc >= CC_KNOB1 && cc < CC_KNOB1 + 8) { enc_turn(cc - CC_KNOB1, rel); return; }
    if (cc == CC_VOLUME) { volume_turn(rel); return; }
    if (cc == CC_JOG) { wheel_turn(rel); return; }
    if (cc >= CC_TRACK4 && cc <= CC_TRACK1) { track_btn(CC_TRACK1 - cc, down); return; }
    switch (cc) {
    case CC_JOG_CLICK:
        if (down)
            wheel_press();
        else
            bk_let_go();                                /* (BRACKISH's pages alone ask how long it was down: 760) */
        break;
    case CC_SHIFT:
        if (down) {
            if (C.shift_latch) {
                C.shift_latch = 0, C.shift.down = 1, C.shift.used = 1;
                say("Shift off");
            } else
                press(&C.shift);
        } else {
            if (C.shift.down && !C.shift.used && !C.shift.held) {
                if (C.now - C.shift_up < FD_DOUBLE_MS + FD_HOLD_MS) {   /* a double click: latched */
                    C.shift_latch = 1;
                    say("Shift latched");
                }
                C.shift_up = C.now;
            }
            C.shift.down = 0;
        }
        break;
    case CC_MODE:
        if (down) {
            if ((C.shift.down || C.shift_latch) && C.sm_wait && C.now - C.sm_up <= FD_DOUBLE_MS) {
                /* Shift + a double click of Session, at its second press: the arranger from anywhere, and again back (M0-AUDIT 620, decided 2, 7) */
                C.sm_wait = 0;
                press(&C.toggle);
                C.toggle.used = 1, C.sm_eat = 1;        /* (its release does nothing) */
                if (C.shift.down) C.shift.used = 1;
                arr_shortcut();
                break;
            }
            press(&C.toggle);
        } else {
            if (C.sm_eat) {                             /* the double click's second release */
                C.sm_eat = 0, C.toggle.down = 0;
                break;
            }
            if (C.toggle.down && !C.toggle.used && !C.toggle.held && (C.shift.down || C.shift_latch) && !(C.sampling && c_rec_busy())) {
                /* Shift + a single click waits out the double-click window, since a double click is the arranger's, wherever the Move is (clash 6; decided 20, 664):
                 * then what it did before (mode_shift_click). Not while Sampling records: there it does it at once, as before */
                C.sm_wait = 1, C.sm_up = C.now;
            } else if (C.toggle.down && !C.toggle.used && !C.toggle.held && !C.sampling && !C.ov
                && ((C.mode == MODE_NOTE && C.mixer) || C.mode == MODE_SESSION) && C.spg >= SP_TRACK && C.spg <= SP_SB) {
                /* a mixer up: the tracks, or the returns and the master (the owner, docs/mockups/move-screen 34 C) */
                C.mixbank = !C.mixbank;
                say(C.mixbank ? "Returns and master" : "Tracks");
            } else if (C.toggle.down && !C.toggle.held && (C.shift.down || C.shift_latch) && !(C.mode == MODE_NOTE && C.mixer)) {
                mode_shift_click(!C.toggle.used);                     /* (used for something else meanwhile, or Sampling recording: at once, as ever) */
            } else if (C.toggle.down && !C.toggle.used && !C.toggle.held && c_arr()) {     /* the arranger: the chosen track's pads (clash 3) */
                C.mixbank = 0;
                arr_to_note();
            } else if (C.toggle.down && !C.toggle.used && !C.toggle.held)     /* a quick click: the mode, at its release */
                mode_click();
            C.toggle.down = 0;
        }
        break;
    case CC_BACK:
        if (down)
            press(&C.back);
        else {
            if (C.back.down && !C.back.used && !C.back.held)
                back_click();
            C.back.down = 0;
        }
        break;
    case CC_PLAY:
        if (!down)
            break;
        if (arrn_busy()) {                              /* a render: called off (805) */
            arrn_back();
            break;
        }
        if (rx_busy()) {                                /* a scene for a station: the same (808) */
            rx_scene_back();
            break;
        }
        if (C.del.down) {                               /* Delete held + Play: the selected clip cleared */
            keep("CLEAR CLIP");
            clip(FC_CLIP_OP, 3, 0, 0, 0);               /* emptied, and still the track's clip (the lane owner's: a strip's, 259) */
            C.spage[c_lo()] = 0;
            msg("CLIP", "CLEARED");
        } else if (C.shift.down || C.shift_latch || C.toggle.down) {
            if (!Q.playing)                             /* (from a stop: a Play, and a launch where Play launches, 563) */
                move_launch_empty(2);
            cmd(FC_PLAY, -1, -1, 2, 0, 0, 0);           /* from the top: the loop's start, or bar 1 (567) */
            if (Q.arec)
                say("Retrigger");
            else if (P.loop_n)
                toast("PLAY FROM", "LOOP"), say("From the loop's start, bar %d", (int)P.loop_a / 16 + 1);
            else
                toast("PLAY FROM", "START"), say("From the start");
        } else {
            if (arrr_play())                            /* Record on, come from the arranger, nothing under the playhead: a new clip grows there (624) */
                break;
            /* With nothing on any timeline (563), and in Note Mode: the track in hand is heard, even if its clip was stopped in Session Mode */
            /* .. and with record on, an empty clip too: it is about to be played into (docs/M0-AUDIT.md 51) */
            if (c_lo() >= FD_NT) {                      /* .. among the returns, the chosen one's clip, not the track's behind (34 E; 259) */
                const int s2 = c_lo() - FD_NT;
                if (!Q.playing && arr_blank() && !c_ssview() && Q.sx[s2].clip < 0 && (!m_clip_empty(c_clip()) || Q.rec))     /* (as a track's: and with record on, an empty one; in Session Mode nothing launched, as a track's: 289) */
                    cmd(FC_LAUNCH, FD_NT + s2, P.ssel[s2], 2, 0, 0, 0);     /* (the track's, on its address: 275) */
            } else if (!Q.playing && !q_counting() && Q.rec && rec_new_here()) {     /* from a stop with Record on, an empty slot: a new clip, which starts the
                                                                                       clock itself, counted in as Play is (docs/BETA19-SPEC.md 1) */
                char ci[24] = "";
                move_launch_but(2, C.trk);              /* (the others first, waiting for the clock the new clip starts: all start together) */
                if (C.set_count)
                    snprintf(ci, sizeof ci, "Count in, %d bar%s. ", C.set_count, C.set_count == 1 ? "" : "s");
                if (!rec_new(ci) && !Q.playing && !q_counting()) {     /* refused (said): Play as it was before beta 19, the chosen clip launched in Note Mode */
                    if (C.mode == MODE_NOTE && arr_blank() && Q.tr[C.trk].clip < 0)
                        cmd(FC_LAUNCH, C.trk, T()->clip_sel, 2, 0, 0, 0);
                    cmd(FC_PLAY, -1, -1, 1, 0, 0, 0);
                    if (q_counting()) say("Count in, %d bar%s", C.set_count, C.set_count == 1 ? "" : "s");
                    else say(Q.playing ? "Playing" : "Stopped");
                }
                break;
            } else if (!Q.playing && arr_blank() && C.mode == MODE_NOTE && Q.tr[C.trk].clip < 0 && (c_clip_has(C.trk, T()->clip_sel) || (Q.rec && rec_takes(C.trk))))
                cmd(FC_LAUNCH, C.trk, T()->clip_sel, 2, 0, 0, 0);
            if (q_counting()) {                         /* Play while it counts in: nothing starts */
                cmd(FC_PLAY, -1, -1, 0, 0, 0, 0);
                say("Stopped");
                break;
            }
            if (!Q.playing)                             /* nothing on any timeline: the chosen clips (563) */
                move_launch_empty(2);
            cmd(FC_PLAY, -1, -1, !Q.playing, 0, 0, 0);
            if (q_counting()) say("Count in, %d bar%s", C.set_count, C.set_count == 1 ? "" : "s");
            else if (c_arr() && Q.playing) { char w[48]; arr_bar_say(Q.apos, w, sizeof w); say("Playing, %s", w); }     /* the arranger: where (M0-AUDIT 620) */
            else say(Q.playing ? "Playing" : "Stopped");
        }
        break;
    case CC_REC:
        C.ln_did = 0;                                   /* (as Undo's: 676) */
        if (down && c_shift()) {                        /* Shift + Record: RECORD, the record settings, and again closed; Record itself as it was (docs/BETA19-SPEC.md 6) */
            if (C.ov == OV_RECM)
                back_click();
            else {
                if (C.ov)                               /* another list open: left as Back leaves it, and this one opens (as Shift + a step's) */
                    back_click();
                ov_open(OV_RECM);
            }
            break;
        }
        if (down && arrr_record())                      /* onto the timeline, come from the arranger; the session written down (624) */
            break;
        if (down && rec_new_any() && Q.playing) {      /* a new clip grows: Record ends it at its bar line; pressed again while it waits, at once (docs/BETA19-SPEC.md 1) */
            if (q_rec_ending()) {
                cmd(FC_RECORD, -1, -1, 0, 0, 0, 0);
                if (!C.rnew)                            /* (one the Move began is said as it ends: rnew_watch) */
                    say("Record off");
            } else if (cmd(FC_RECORD, -1, -1, 2, 0, 0, 0)) {
                toast("REC ENDS", "AT THE BAR");
                say("Recording ends at the bar.");
            }
            break;
        }
        if (down && !Q.rec && Q.playing && rec_new_here()) {     /* Record on, the clock running, the chosen slot empty: a new clip there, in place of RECORD 1 */
            if (rec_new(0))
                move_launch_empty(0);                   /* (every other track and strip as Record does, 563) */
            break;
        }
        if (down) {
            cmd(FC_RECORD, -1, -1, !Q.rec, 0, 0, 0);
            /* Record on while the clock runs and the track in hand plays nothing: its chosen clip starts at the bar, to
             * be played into. Before this there was no way to record into an empty clip (docs/M0-AUDIT.md 51) */
            if (c_lo() >= FD_NT) {                      /* among the returns: the strip's clip, to be recorded into, never the track's behind (259) */
                const int s2 = c_lo() - FD_NT;
                if (Q.rec && Q.playing && rec_may_launch(FD_NT + s2) && !c_ssview() && Q.sx[s2].clip < 0 && Q.sx[s2].queued < 0) {     /* (in Session Mode nothing launched, as a track's: 289) */
                    cmd(FC_LAUNCH, FD_NT + s2, P.ssel[s2], 0, 0, 0, 0);     /* (the track's, on its address: 275) */
                    say("Record on. Clip %d from the next bar", P.ssel[s2] + 1);
                } else
                    say(Q.rec ? "Record on" : "Record off");
            } else if (Q.rec && Q.playing && rec_may_launch(C.trk) && C.mode == MODE_NOTE && Q.tr[C.trk].clip < 0 && Q.tr[C.trk].queued < 0 && rec_takes(C.trk)) {
                cmd(FC_LAUNCH, C.trk, T()->clip_sel, 0, 0, 0, 0);
                say("Record on. Clip %d from the next bar", T()->clip_sel + 1);
            } else
                say(Q.rec ? "Record on" : "Record off");
            if (Q.rec && Q.playing)                     /* .. and every other track and strip, where Play launches them (563) */
                move_launch_empty(0);
        }
        break;
    case CC_UNDO:
        if (down) {
            C.ln_did = 0;                               /* (a lane's hold goes on past it: its next change is a step of its own, 676) */
            if (c_arr() && !C.ov) {                     /* the arranger: the strip, and what came back shown on the timeline (802) */
                C.col_run = 0;
                arr_undo(c_shift() != 0);
                break;
            }
            const char *const w = cmdq(FC_UNDO, -1, -1, -1, c_shift() != 0, 0, 0, 0, 0, 0) && R.result ? u_was_what : 0;
            C.col_run = 0;                              /* (a colour chosen after it is a step of its own) */
            if (w) msg(c_shift() ? "REDO" : "UNDO", w);
            else msg("NOTHING", c_shift() ? "TO REDO" : "TO UNDO");
        }
        break;
    case CC_LOOP:
        if (c_arr() && (!C.ov || !down)) {              /* the arranger: the song's loop; held, the steps are the whole song (clash 4); let go under a list: ended, no click (655) */
            if (C.ov) C.loop.used = 1;
            arr_loop(down);
            break;
        }
        if (C.mode == MODE_SESSION && !C.ov) {          /* a quick click: the stop mode, on until the next or until Session Mode is left (docs/mockups/move-screen 20) */
            if (down) {
                if (!c_shift())
                    press(&C.loop);
            } else {
                if (C.loop.down && !C.loop.used && C.now - C.loop.t < FD_HOLD_MS) {
                    C.stopm = !C.stopm;
                    toast("STOP MODE", C.stopm ? "ON" : "OFF");
                    say(C.stopm ? "Stop mode on" : "Stop mode off");
                }
                C.loop.down = 0;
            }
            break;
        }
        if (C.mode != MODE_NOTE || C.ov)
            break;
        if (down) {
            if (C.back.down) {
                C.back.used = 1;
                loop_trim();
            } else if (C.shift.down || C.shift_latch || C.toggle.down) {    /* Shift + Loop, held: Fill */
                cmd(FC_FILL, -1, -1, 1, 0, 0, 0);
                C.loop.down = 1, C.loop.used = 1;
                say("Fill");
            } else {
                press(&C.loop);
                memset(C.step, 0, sizeof C.step);
            }
        } else {
            if (Q.fill)
                cmd(FC_FILL, -1, -1, 0, 0, 0, 0);
            else if (C.loop.down && !C.loop.used && !C.loop.held) {
                C.loop_latch = !C.loop_latch;
                if (C.loop_latch) loop_pop();
                else say("Loop off");
            }
            C.loop.down = 0;
            if (!C.loop_latch)
                memset(C.step, 0, sizeof C.step);
        }
        break;
    case CC_MUTE:
        if (down) {
            int hs[16], nh = c_held_steps(hs), i;
            press(&C.mute);
            if (nh) {                                   /* a step held: muted, keeping what is on it */
                const fd_clip *c = c_clip();
                use_held();
                keep_once("MUTE STEP");
                for (i = 0; i < nh; i++)
                    clip(FC_TRIG_SET, hs[i], 6, !(c->t[hs[i]].flags & TF_MUTE), 0);
                say(c->t[hs[0]].flags & TF_MUTE ? "Step %d muted" : "Step %d unmuted", hs[0] % 16 + 1);
            } else
                say("Mute");
        } else
            C.mute.down = 0;
        break;
    case CC_COPY:
        if (down) {
            press(&C.copy);
            C.cb_hold = 0, C.ccb_hold = 0;
            say("Copy");
        } else {
            if (C.cb_hold && (C.mode == MODE_NOTE || c_sx_strip() >= 0))     /* (a return's page in Session Mode shows its clip's steps too: BETA-18-REVIEW C13, 303) */
                C.cb_armed = 1;
            if (c_arr())                                /* the arranger: an item copied, its paste waits for an empty pad (622) */
                arri_copy_up();
            if (C.ccb_hold)                             /* a clip copied in this hold: the paste waits for the next plain press on an empty slot (docs/BETA19-SPEC.md 2) */
                C.ccb_wait = 1;
            C.ccb_hold = 0;
            C.copy.down = 0, C.cb_hold = 0, C.tcb = 0, C.scb = 0;
        }
        break;
    case CC_CAPTURE:                                    /* a name being written: kept. Else what was just played, into the chosen clip; with Shift, forgotten (docs/M0-AUDIT.md 99) */
        if (down && C.ov == OV_NAME)
            name_done();
        else if (down && C.ov == OV_PAGES && C.pl_pin)  /* the list pinned: closed, and nothing captured */
            pl_close();
        else if (down && !C.ov && c_shift()) {
            cmd(FC_CAPTURE, C.trk, c_lo_sel(C.trk), 1, 0, 0, 0);
            toast("CAPTURE", "CLEARED");
            say("What was played is forgotten");
        } else if (down && !C.ov) {
            /* In Note Mode a hold is the page list, so the click captures as it is let go; anywhere else, as it is pressed. A
             * kit's list is the chosen pad's pages (docs/mockups/move-screen 27) */
            if (!C.sampling && !C.grab) press(&C.capb);     /* (and in Session Mode and the mixer, the mixer's pages: 29) */
            else capture_now();
        } else if (!down && C.capb.down) {
            const int click = !C.capb.held && !C.capb.used && C.now - C.capb.t < FD_HOLD_MS;
            C.capb.down = 0;
            if (click && !C.ov && c_sview()) {          /* the returns and the master keep no notes (34 E) */
                toast("NOTHING", "TO CAPTURE");
                say("Nothing to capture here: the returns and the master keep no notes");
            } else if (click && !C.ov) capture_now();
            else if (C.ov == OV_PAGES && !C.pl_pin) pl_go();
        }
        break;
    case CC_DELETE:
        if (down && C.ov == OV_NAME) {
            name_delete();
            break;
        }
        if (down) {
            press(&C.del);
            C.cb_cut = 0, C.ccb_cut = 0;
            say("Delete");
        } else
            C.del.down = 0, C.cb_cut = 0, C.ccb_cut = 0;     /* (a clip cut stays in the clipboard; only Copy held and an empty slot pastes it: answer 1) */
        break;
    case CC_SAMPLE:
        if (!down)
            break;
        if (c_lo() >= FD_NT && !C.grab && !C.sampling)  /* among the returns: no pads or sampler to sample into, nothing to grab onto (260) */
            lo_refuse(c_shift() ? "NO GRAB" : "NO SAMPLING", "It has no pads to put a sound on");
        else if (c_shift())                             /* Shift + Sampling is Grab (10) */
            grab_toggle();
        else if (C.grab)
            grab_leave();
        else
            sampling_toggle();
        break;
    case CC_PLUS: if (down) plus_minus(1); break;
    case CC_MINUS: if (down) plus_minus(-1); break;
    case CC_LEFT: if (down && C.ov == OV_NAME) name_side(-1); else if (down) arrows(-1); break;
    case CC_RIGHT: if (down && C.ov == OV_NAME) name_side(1); else if (down) arrows(1); break;
    default: break;
    }
}

static void on_note(int n, int vel)
{
    if (C.toggle.down)
        C.toggle.used = 1;
    if (C.shift.down)
        C.shift.used = 1;
    if (n < 8 && vel)
        C.bk_at = 0;                                    /* (a knob in the hand: its card, not the last throw's: 760) */
    if (n >= N_PAD0 && n < N_PAD0 + 32) {
        if (c_arr() && (!C.ov || !vel)) {               /* the arranger: the map (M0-AUDIT 620); a pad let go under a list too */
            if (vel) arr_pad(n - N_PAD0, vel);
            else {
                arr_pad_up(n - N_PAD0);
                if (!fad_up(n - N_PAD0)) pad_up(n - N_PAD0);    /* (and one held as the arranger came is let go as any pad is: its note, its pressure, its layer, a STUTTER, a clip's GATE, a fader: 660) */
            }
            return;
        }
        if (C.sampling && !C.ov) {
            if (vel) sampling_pad(n - N_PAD0);
            else sampling_pad_up(n - N_PAD0), pad_up(n - N_PAD0);   /* (and a pad that was held as Sampling came on is let go as any pad is: its note ends) */
        } else if (vel && c_fad()) fad_down(n - N_PAD0);
        else if (vel) pad_down(n - N_PAD0, vel);
        else if (!fad_up(n - N_PAD0)) pad_up(n - N_PAD0);
        return;
    }
    if (n >= N_STEP0 && n < N_STEP0 + 16) {
        const int i = n - N_STEP0;
        if (!vel && mix_step_up(i))
            return;
        if (C.sampling && !C.ov)                        /* the steps have no job there */
            return;
        if (!vel && C.arp_down >> i & 1) {              /* an arp step let go, wherever the Move is now */
            C.arp_down &= (uint16_t)~(1u << i), C.arp_began = 0;
            return;
        }
        if (!vel && i < 8 && C.cr_down >> i & 1) {      /* a chord key let go: on the CHORALROOT it was pressed on, if that is still there */
            if (C.cr_sl < FD_NMFX && P.t[C.cr_t].mfx[C.cr_sl] == MZ_CROOT)
                cr_key(C.cr_t, C.cr_sl, i, 0);
            else
                C.cr_down &= (uint8_t)~(1u << i);
            return;
        }
        if (vel && c_shift()) { shift_step(i); return; }
        if (c_arr() && (!C.ov || !vel)) {               /* the arranger: the steps are the ruler (clash 1). One let go under a list ends its hold, and is no click (655) */
            if (C.ov) C.step[i].used = 1;
            if (vel) arr_step(i);
            else arr_step_up(i);
            return;
        }
        if (c_qt_rec(C.trk)) {                          /* QUARTET recording: steps 14 to 16 REST, TIE, RATCHET; the others do nothing */
            if (vel && i >= 13)
                C.arp_down |= (uint16_t)(1u << i), C.arp_began = 0, qt_rec_key(C.trk, i - 12);
            return;
        }
        if (c_ev_own(C.trk) >= 0) {                     /* EVIL GENIUS's OWN: the step held, for the wheel and knobs 1 and 2 */
            if (vel)
                C.arp_down |= (uint16_t)(1u << i), C.arp_began = 0, ev_own_say(C.trk, c_ev_own(C.trk), i);
            return;
        }
        if (!C.ov && c_arp_front(C.trk)) {             /* an ARP's front: the step held, for the wheel and knob 1 */
            if (vel)
                C.arp_down |= (uint16_t)(1u << i), C.arp_began = 0, arp_say_step(i);
            return;
        }
        if (!C.ov && c_mfx_front(C.trk, MZ_CROOT)) {   /* CHORALROOT's front: steps 1 to 8 its chord keys; the rest have no job */
            if (vel && i < 8)
                cr_key(C.trk, DV_MFX_SLOT(C.dev[C.trk]), i, 1);
            return;
        }
        if (!C.ov && c_mfx_front(C.trk, MZ_GRIII)) {   /* GRIII's front: its steps are shown, not edited (its voice's numbers are the page's) */
            if (vel)
                gr_say(C.trk, DV_MFX_SLOT(C.dev[C.trk]));
            return;
        }
        if (C.ov) {                                     /* a list open: a step's press does nothing there; its release marks it let go, with no click, no
                                                         * toggle and no lock, so a step let go while a list was open is not held after it (the sixth
                                                         * review's reader, docs/M0-AUDIT.md 412) */
            if (!vel)
                C.step[i].down = C.step[i].held = C.step[i].used = 0, g_pg_dn[i] = 0;     /* (a clip's step, a page in loop mode, a strip's
                                                         * step: C.step; PULSE GATE's own pattern press: g_pg_dn. 414) */
            return;
        }
        if (c_lo() >= FD_NT && !c_loop_mode() && !c_ssview()) {     /* the returns and the master (34 E), among the returns or on a strip's mixer page (236): the track's own step code on the strip's clip (256; in Session Mode among the returns they are the columns' buttons, 289) */
            if (vel) note_step_down(i);
            else note_step_up(i);
            return;
        }
        if (c_pgate(C.trk) >= 0) {                      /* PULSE GATE's page: the steps are its PATTERN */
            if (vel) pg_step_down(i);
            else pg_step_up(i);
            return;
        }
        if (c_mix_steps() && vel)
            mix_step_down(i);
        else if (C.mode == MODE_SESSION)
            C.step[i].down = 0;
        else if (c_loop_mode()) {
            if (vel) loop_step_down(i);
            else loop_step_up(i);
        } else {
            if (vel) note_step_down(i);
            else note_step_up(i);
        }
        return;
    }
    if (n <= N_JOG_TOUCH) {                             /* a touch: it shows what it is at once */
        C.touch[n] = vel > 0;
        if (n == N_JOG_TOUCH && vel)                    /* the wheel touched inside SCOPE: its header, for a moment */
            C.schead_until = C.now + 1500u;
        if (n < 8 && !vel && Q.rec)                     /* a knob let go while Record is on: what it was turning stands where it stood (docs/M0-AUDIT.md 110) */
            rec_hand_off(n);
        if (n < 8 && vel && Q.rec && P.rlanes) {        /* a knob touched while knob moves go into the lanes: its value held, Touch (518); let go, LOCK_REC_END */
            fd_target g;
            if (c_target(n, &g) && g.p) {
                const fd_track *const k = &P.t[g.track & (FD_NT - 1)];
                const int strip = g.dv == DV_STRIP;     /* (a pad's: named by its own id, as its turn is, or its let-go went to nothing, or to the pad chosen since, while another knob was held: 815) */
                C.held[n].on = 1, C.held[n].t = (int16_t)g.track, C.held[n].dv = (uint8_t)g.dv, C.held[n].id = (int16_t)(g.p->id - (strip ? KP : 0));
                C.held[n].in = strip ? k->slot[k->pad_sel & (FD_NPAD - 1)].sid : g.dv == DV_SOUND && k->type == TY_KIT ? k->slot[m_cur_slot(k)].id : 0;
                cmdq(FC_LANE_TOUCH, g.track, -1, g.dv, 1, C.held[n].id, (int)C.held[n].in, 0, 0, 0);
            }
        }
        if (C.ov == OV_NAME && n == 0 && !C.nm_edit)    /* knob 1 touched: its letters under the name; let go, they go */
            C.nm_strip = vel > 0 && !C.nm_ok;
        if (n < 8 && c_arr() && (!C.ov || !vel))        /* the arranger's knobs: its cards (M0-AUDIT 620) */
            arr_knob_touch(n, vel);
        else if (n < 8 && c_nb())                       /* BEND (809) */
            nb_touch(n, vel > 0);
        else if (n < 8 && vel && (C.mode == MODE_SESSION || C.mixer) && C.spg == SP_CLIP && C.ov != OV_LAYOUT) {
            if (c_ssview()) {                           /* among the returns: knobs 1 to 3 choose return A, B, the master, as their buttons do; the rest nothing (289) */
                if (n < 3 && n != C.strk) {
                    C.strk = n; if (!C.sxin[n]) C.sxin[n] = 1, C.sxsel[n] = (uint8_t)c_sx_box_at(n, c_sx_first(n));
                    sx_page_say(n);
                }
            } else if (C.mode == MODE_SESSION && n < FD_NT && n != C.trk)   /* CLIP: a knob touched selects its track */
                track_select(n);
        } else if (n < 8 && vel && c_map_here() && !C.ov && !c_held_steps(0)) {
            float amt;                                  /* the mapping view: how far the knob's value follows the source; with Delete, no further */
            fd_target g;
            if (C.del.down)
                map_drop(n);
            else if (c_target(n, &g) && c_map_amount(n, &amt)) {
                char b[24];
                map_src_name(C.mapv - 1, C.map_src[C.mapv - 1], b, sizeof b);
                if (amt == 0) say("%s does not follow %s", g.p->name, b);
                else say("%s follows %s by %d percent", g.p->name, b, (int)lroundf(amt * 100.0f));
            } else if (c_target(n, &g))
                say("%s cannot follow a source", g.p->name);
        } else if (n < 8 && vel && e8_here(&(int){ 0 }, &(int){ 0 }) && !c_target(n, &(fd_target){ 0 })) {    /* EQ 8's band page: the knob's card and words (a value a macro holds has the card any value has) */
            int et, es;
            e8_here(&et, &es);
            e8_card(et, es, n);
        } else if (n < 8 && vel) {
            fd_target g;
            if (c_target(n, &g)) {
                char num[16], unit[8], sp[64];
                if (!C.tset && (C.mode == MODE_SESSION || C.mixer) && C.spg >= SP_LEVEL && C.spg <= SP_SB)      /* a knob a track: touched, it chooses its own */
                    DV_SMIX_S(g.dv) >= 0 ? (void)(C.strk = DV_SMIX_S(g.dv)) : mix_choose(g.track);
                C.pop = POP_ENC, C.pop_enc = n, C.pop_until = C.now + 1000u, C.pop_value_at = C.now + 600u;
                const char *why = 0;
                par_text(g.p, c_target_get(&g), num, unit, sp);
                if (c_ev_range(&g, c_target_get(&g), num, sp))
                    unit[0] = 0;
                c_tone_pair(&g, num, sp);
                c_route_text(&g, num, sp);
                if (g.dv == DV_ZONE && !P.t[g.track].nzone)     /* (no zone to have a value: its name alone, and why) */
                    snprintf(sp, sizeof sp, "%s", g.p->name);
                if (DV_SMIX_S(g.dv) >= 0) {             /* a strip's MIX: "Return A level, 70 percent" (227) */
                    const char *c = strstr(sp, ": ");
                    char v2[40], lab[16];
                    int a2, n2 = 0;
                    for (c = c ? c + 2 : sp, a2 = 0; c[a2] && n2 < (int)sizeof v2 - 10; a2++)
                        if (c[a2] == '%') n2 += snprintf(v2 + n2, sizeof v2 - (size_t)n2, " percent");
                        else v2[n2++] = c[a2];
                    v2[n2] = 0;
                    for (a2 = 0; g.p->label[a2] && a2 < 15; a2++)
                        lab[a2] = (char)tolower((unsigned char)g.p->label[a2]);
                    lab[a2] = 0;
                    say("%s %s, %s", sx_name(DV_SMIX_S(g.dv)), lab, v2);
                } else if (g.dv == DV_MIX && (C.mode == MODE_SESSION || C.mixer) && C.spg == SP_TRACK && g.p->id < MX_NP) {     /* TRACK: "Track 3, pan", then its value (30) */
                    const char *c = strstr(sp, ": ");
                    say("Track %d, %s, %s", g.track + 1, (const char *[]){ "level", "pan", "send A", "send B" }[g.p->id & 3], c ? c + 2 : sp);
                } else if (g.dv == DV_MIX && (C.mode == MODE_SESSION || C.mixer)) say("Track %d %s", g.track + 1, sp);
                else if (c_mac_held(&g) >= 0) {         /* a macro holds it: which (docs/mockups/move-screen 14) */
                    char w[32], u[96];
                    const char *c = strstr(sp, ": ");
                    int a, n = 0;
                    if (c) n = snprintf(u, sizeof u, "%.*s, ", (int)(c - sp), sp);
                    for (c = c ? c + 2 : sp, a = 0; c[a] && n < (int)sizeof u - 10; a++)
                        if (c[a] == '%') n += snprintf(u + n, sizeof u - (size_t)n, " percent");
                        else u[n++] = c[a];
                    u[n] = 0;
                    say("%s, held by %s%s%s", u, c_mac_said(g_owner(&g), c_mac_held(&g), w, sizeof w), c_idle(&g, &why) ? ". " : "", c_idle(&g, &why) ? why : "");
                }
                else if (c_idle(&g, &why)) say("%s. %s", sp, why);      /* a knob that does nothing as things stand says why */
                else if (!rx_how_say(&g, sp)) say("%s", sp);
            } else if (C.pop == POP_ENC)                /* a knob with no job here: the last knob's card does not stand in for it */
                C.pop = POP_NONE;
        } else if (n == N_VOL_TOUCH && vel)
            volume_turn(0);
        else if (n == N_JOG_TOUCH && vel && C.mode == MODE_NOTE && !C.ov && P.t[C.trk].type == TY_SYNTH && P.t[C.trk].engine == EN_STRUM && P.t[C.trk].layout == LY_STRUM)
            strum_say(C.trk);                           /* STRUM's pads: the chord they fret (docs/DEVICES-PLAN.md 5.4) */
        else if (n == N_JOG_TOUCH && vel && bk_touch_say())
            ;                                           /* (BRACKISH: what is heard, 760) */
        else if (n == N_JOG_TOUCH && vel)
            say_view();
    }
}

static void c_midi_in(const uint8_t p[4]);
/* The lane owner changed between two events with a return or the master one of the two (the mixer closed with Back or Shift + step 12,
 * the wheel off a return's page, Session Mode's columns): what was bound to the old one ends with it, as view_reset ends it, the mapping
 * view and the steps held, so neither is taken up by the one shown now. A track to a track is its own buttons' business, which end them
 * already (BETA-18-REVIEW-2 T2, T3, docs/M0-AUDIT.md 316, 317) */
static void lo_watch(void)
{
    static int was = -1;
    const int lo = c_lo();
    if (was >= 0 && lo != was && (lo >= FD_NT || was >= FD_NT))
        C.mapv = 0, memset(C.step, 0, sizeof C.step);
    was = lo;
}
void c_midi(const uint8_t p[4])
{
    const int ev0 = g_ev, hush0 = g_hush;               /* (inside an FM-1 event, what it forwards: part of that event, 477; the Move alone: 0, 0) */
    sx_target_sweep();                                  /* (before and after every event: 284) */
    lo_watch();
    oc_watch();
    g_ev = 1, g_hush = ev0 ? hush0 : 0;                 /* (one event of the surface: a refusal in it said once, and nothing after it: 465) */
    c_midi_in(p);
    g_ev = ev0, g_hush = ev0 ? g_hush : 0;
    sx_target_sweep();
    lo_watch();
    oc_watch();
}
static void c_midi_in(const uint8_t p[4])
{
    const int st = p[1] & 0xF0;
    g_keep = 0;                                         /* a step for undo that was to begin and did not is not owed by the next thing pressed */
    chain_fix();
    nb_look();
    if (p[0] >> 4 == 2) {                               /* cable 2 is the USB port: a keyboard plugged into the Move plays the tracks that listen (docs/M0-AUDIT.md 31) */
        cmd(FC_MIDI_IN, C.trk, -1, p[1], p[2], p[3], 0);
        return;
    }
    if (p[0] >> 4)
        return;                                         /* cable 0 is the surface */
    if (st == 0xB0 && (p[2] == 114 || p[2] == 115)) {   /* its jacks: 115 the way out (0: the speaker plays), 114 the way in (0: the microphone listens) */
        rc_jack_set(p[2] == 114, p[3] != 0);
        return;
    }
    /* a render plays (805): Back and Play call it off and the volume is the hand's; every other press, turn and touch waits. What is let go is let go */
    if ((arrn_busy() || rx_busy()) && !(st == 0x80 || (p[3] == 0 && (st == 0x90 || st == 0xB0)) || (st == 0xB0 && (p[2] == CC_BACK || p[2] == CC_PLAY || p[2] == CC_VOLUME)) || (st == 0x90 && p[2] == N_VOL_TOUCH)))
        return;
    if (st == 0x90) on_note(p[2], p[3]);
    else if (st == 0x80) on_note(p[2], 0);
    else if (st == 0xA0 && p[2] >= N_PAD0 && p[2] < N_PAD0 + 32) {
        const int pad = p[2] - N_PAD0;
        if (g_fad[pad % 8].down >> (pad / 8) & 1) g_fad[pad % 8].press[pad / 8] = p[3] & 127;
        else if (!bc_press(pad, p[3])) pad_press(pad, p[3]);
    }
    else if (st == 0xB0) on_cc(p[2], p[3]);
}

static void hold_check(btn *b)
{
    if (b->down && !b->held && C.now - b->t >= FD_HOLD_MS)
        b->held = 1;
}

/* MULTI's instruments are read by another thread (multi.c): what became of each is shown and said when it is known */
static void multi_tick(void)
{
    static unsigned was[FD_NT];
    int t;
    for (t = 0; t < FD_NT; t++) {
        const mu_info *in = mu_about(t);
        const int st = in->state;
        if (in->serial == was[t] || st == MU_LOADING)
            continue;
        if (is_zones(t)) {                              /* ZONES reads its sounds again at each zone added: said only when some are not found */
            if (st == MU_READY && in->missing) {
                toast("NOT FOUND", in->missing > 1 ? "SOUNDS" : "A SOUND");
                say("Track %d: %d of its zones' sounds could not be found", t + 1, in->missing);
            }
            was[t] = in->serial;
            continue;
        }
        if (st == MU_READY) {
            char nm[12];
            snprintf(nm, sizeof nm, "%.9s", in->name);
            toast("LOADED", nm);
            if (in->missing)
                say("Loaded %s on track %d: %d regions. %d of its %d recordings could not be found", in->name, t + 1, in->nreg, in->missing, in->nsmp);
            else
                say("Loaded %s on track %d: %d regions", in->name, t + 1, in->nreg);
        } else if (st == MU_FAILED) {
            toast("CANNOT", "READ IT");
            say("%s", in->why[0] ? in->why : "That instrument could not be read");
        }
        was[t] = in->serial;
    }
}
/* ZONES: the chosen zone is the one the hand last made sound, so its keys and values are on the knobs at once. What
 * the clock plays moves nothing, so a knob turned while a clip plays stays on its zone */
static void zones_tick(void)
{
    static unsigned was[FD_NT];
    const int t = C.trk, z = mu_zone_last(t);
    const unsigned n = mu_zone_count(t);
    if (!is_zones(t) || n == was[t])
        return;
    was[t] = n;
    if (z < 0 || z >= P.t[t].nzone || z == P.t[t].zsel || !C.pad_at || C.now - C.pad_at > 250u)
        return;
    cmdq(FC_ZONE, t, -1, -1, 5, z, 0, 0, 0, 0);
}
/* A key STRUM's strings cannot play is neither shown nor said: the owner, 14 December 2026, "Get rid of the 'No String F#9'
 * device messages" and "Yes, remove it too" (docs/M0-AUDIT.md 221, 222). The engine still counts them (ST_VMISS) */
/* A project with a track soloed, at launch: one message, and said, as the logo closes (docs/mockups/move-screen, round 7;
 * docs/M0-AUDIT.md 217). The solo is kept; this says why the other tracks are silent */
static void solo_notice(void)
{
    int t, n = 0, one = 0;
    char a[16];
    for (t = 0; t < FD_NT; t++)
        if (P.t[t].solo)
            n++, one = t;
    if (!n)
        return;
    if (n == 1) snprintf(a, sizeof a, "TRACK %d", one + 1);
    else snprintf(a, sizeof a, "%d TRACKS", n);
    toast(a, "SOLO");
    if (n == 1) say("Track %d is soloed", one + 1);
    else say("%d tracks are soloed", n);
}
int fd_intro_showing(void);
void c_tick(uint32_t now)
{
    int i, any = 0;
    static int logo = -1;                               /* the logo as it was at the last tick; -1 before the first */
    C.now = now;
    sx_target_sweep();
    if ((C.mode == MODE_SESSION || C.mixer) && C.spg == SP_TRACK && C.pop == POP_ENC && C.pop_enc < MX_NP)
        C.tpar = C.pop_enc;                             /* TRACK: the screen and the pads follow the knob touched */
    {
        const int on = fd_intro_showing();
        if (on == 0 && logo != 0)                       /* it has gone, dissolved after a press or after running out; or there was none: the message has the screen for its second */
            solo_notice();
        logo = on;
    }
    g_keep = 0;
    if (C.mode != MODE_SESSION)
        C.stopm = 0;
    chain_fix();
    nb_look();
    sel_sync();
    fad_tick();
    bc_tick();
    rec_watch();
    rnew_watch();
    afol_watch();
    oc_watch();
    arr_tick();
    arrr_tick();
    if (C.sm_wait && now - C.sm_up > FD_DOUBLE_MS) {    /* Shift + a single click of Session, the window passed with no second press: what it did before (clash 6) */
        C.sm_wait = 0;
        mode_shift_click(1);
    }
    rec_lost_watch();
    if (q_touch_full()) {
        toast("LANES FULL", "NOT RECORDED");
        say("This row's lanes hold all the points they can: the knob's moves are not recorded");
    }
    if (C.ccb_has && !clip_held_from(C.ccb_t, C.ccb_c)) {       /* another clip copied since, on a page: this one is not what a paste would give (599) */
        C.ccb_has = 0, C.ccb_wait = 0, C.ccb_cut = 0, C.ccb_hold = 0;
    }
    snd_tick();
    br_tick();
    multi_tick();
    zones_tick();
    if (g_baking) {                                     /* a bake asked for here: said when it is done and put away */
        int bt, bp, bm, bn;
        const float *bb;
        if (!d_bake(&bt, &bp, &bm, &bb, &bn)) {
            char a[12];
            snprintf(a, sizeof a, "PAD %d", g_baking);
            g_baking = 0;
            msg("BAKED", a);
        }
    }
    /* The kits' list (docs/M0-AUDIT.md 99). The kit the wheel has rested on is loaded onto the pads, to be played before
     * it is kept: the one tried before it is undone first, so one step of undo stands between the track and the kit it
     * had. The list left by anything but a press: that step is undone, and the track is as it was */
    if (C.ov == OV_LIB && C.lib_kit && C.lib_land && now >= C.lib_land && !C.lib_ask && !C.del.down) {
        const int moves = C.lib_kit == 1 && C.ov_sel >= C.lib_mine;
        char shown[48];
        C.lib_land = 0;
        if (C.kit_prev)
            cmdq(FC_UNDO, -1, -1, -1, 0, 0, 0, 0, 0, 0), C.kit_prev = 0;
        c_ov_item(C.ov_sel, shown, sizeof shown);
        snprintf(C.lib_name, sizeof C.lib_name, "%.23s", moves ? shown : C.browse[C.ov_sel % NBROWSE]);
        snprintf(C.lib_rel, sizeof C.lib_rel, "%s", moves ? C.browse[C.ov_sel % NBROWSE] : "");
        C.lib_ask = LIB_LOAD_KIT, C.lib_t = C.trk, C.lib_prev = 1, C.kit_row = C.ov_sel;
    }
    if (C.kit_prev && !(C.ov == OV_LIB && C.lib_kit) && !C.lib_ask) {
        C.kit_prev = 0, C.lib_land = 0;
        if (cmdq(FC_UNDO, -1, -1, -1, 0, 0, 0, 0, 0, 0))
            say("The kit as it was");
    }
    if (C.sampling && T()->type != TY_AUDIO && T()->type != TY_KIT)      /* the track chosen now is no audio track nor a kit, or a page made this one something else */
        sampling_leave();
    for (i = 0; i < 16; i++) {
        btn *b = &C.step[i];
        any |= b->down;
        if (b->down && !b->held && now - b->t >= FD_HOLD_MS) {  /* the hold window ends: now it is held */
            b->held = 1;
            if (C.mode == MODE_NOTE && !c_loop_mode() && c_lo() < FD_NT) {     /* (a strip's held step: no audition, it plays no note; 256) */
                const fd_clip *c = c_clip();
                const int s = C.spage[C.trk] * 16 + i;
                if (!Q.playing && m_step_notes(c, s, 0))
                    cmd(FC_AUDITION, C.trk, c_lo_sel(C.trk), s, T()->type == TY_KIT ? kit_pitch() : 0, 0, 0);     /* a kit's steps are the chosen pad's: that pad alone */
                if (m_step_notes(c, s, 0))
                    set_last(c, s);
                say_view();
            } else if ((C.mode == MODE_NOTE || c_lo() >= FD_NT) && !c_loop_mode())     /* a strip's held step is said as a track's is, in Session Mode on its page too (BETA-18-REVIEW B3, 291; S1, 311) */
                say_view();
        }
    }
    if (!any)                                           /* no step down, however it was let go (a list or Loop Mode may be there by then): BEND's notes are all chosen again (809) */
        nb_all();
    for (i = 0; i < 4; i++) {
        btn *b = &C.trkb[i];
        if (b->down && !b->held && now - b->t >= FD_HOLD_MS) {
            b->held = 1;
            if (c_arr()) {                              /* the arranger's: the row it names (666) */
                const int row = C.arr_btn[i] - 1;
                if (row >= FD_NT) say("%s", sx_name(row - FD_NT));
                else if (row >= 0) say("Track %d, %s", row + 1, P.t[row].name);
            } else if (!c_sview())                      /* (a strip's button: its name was said as it was pressed, 263) */
                say("Track %d, %s", C.bank * 4 + i + 1, P.t[C.bank * 4 + i].name);
        }
    }
    bk_tick(), rx_tick();
    pl_tick();
    if (C.back.down && !C.back.held && !C.back.used && now - C.back.t >= FD_HOLD_MS) {
        C.back.held = 1;
        if (rx_busy()) rx_scene_back();
        else home();
    }
    if (C.shift.down && !C.shift.held && !C.shift.used && now - C.shift.t >= FD_HOLD_MS) {
        C.shift.held = 1;
        say("Shift");
    }
    if (C.toggle.down && !C.toggle.held && !C.toggle.used && now - C.toggle.t >= FD_HOLD_MS) {
        C.toggle.held = 1;
        say("Shift");
    }
    if (C.mode == MODE_NOTE && C.loop.down && !C.loop.held && !Q.fill && now - C.loop.t >= FD_HOLD_MS) {     /* (a strip's too: 255) */
        C.loop.held = 1;
        if (!C.loop.used)
            loop_pop();
    }
    hold_check(&C.copy);
    hold_check(&C.del);
    hold_check(&C.mute);
    for (i = 0; i < 10; i++)
        any |= C.touch[i];
    if (!any)
        C.edit_open = 0;
    for (i = 0; i < 8; i++)                             /* a touched knob keeps the screen */
        if (C.touch[i] && C.pop == POP_ENC && C.pop_enc == i)
            C.pop_until = now + 1000u;
    if (C.touch[8] && C.pop == POP_TEXT)
        C.pop_until = now + 600u;
    for (i = 0; i < 32; i++)                            /* a layer held, played alone: its pad's layers stay up */
        if (C.padlay[i] && C.pop == POP_LAYER)
            C.pop_until = now + 1200u;
    if (C.pop && now >= C.pop_until)
        C.pop = POP_NONE;
    C.tbelt_off *= 0.72f;
    C.belt_off *= 0.72f;                                /* the belt's slide: a spring, home in under a fifth of a second */
    C.sbelt_off *= 0.72f;
}

int c_leave(void) { return C.leave; }

void c_power_cable(void)                                /* the cable went in or out, or the battery is full: said while its row is the chosen one (801) */
{
    if (C.ov == OV_SETUP && C.ov_sel == ST_BATTERY)
        setup_say(ST_BATTERY);
}
void c_power(void)                                      /* the power button: Setup, on Exit to Move */
{
    ov_open(OV_SETUP);
    C.ov_sel = ST_EXIT;
    ov_say();
}

void c_init(void)
{
    int t;
    memset(&C, 0, sizeof C);
    C.spm = -1;                                         /* (SPECTRUM's marker: off) */
    memset(C.padpitch, -1, sizeof C.padpitch);
    C.last_page_click = C.last_pad_click = C.last_trk_click = C.last_shpad_click = -1;
    for (t = 0; t < FD_NT; t++)
        C.dev[t] = DV_SOUND;
    C.load_all = -1;
    C.rec_pad = -1;
    C.ov_step = -1;
    C.arr_zoom = AZ_2, C.arr_fol = 1, C.acb_mrow = -1, C.ln_hs = C.ln_hp = -1;                   /* the arranger: 2 bars a pad, a bar a step, following the playhead (620) */
    c_padfn_set(100 << 1 | 1 << 8 | 1 << 10);           /* played, 100 when fixed, linear, medium: until the settings file says otherwise */
}

void c_describe(char *out, int cap)
{
    const fd_clip *c = c_clip();
    char snd[40];                                       /* what the chosen pad (or the sampler) holds, by name, as one word */
    int i;
    snprintf(snd, sizeof snd, "%s", T()->type == TY_KIT || T()->type == TY_SAMPLER ? c_pad_name(C.trk, T()->type == TY_KIT ? T()->pad_sel : 0) : "-");
    for (i = 0; snd[i]; i++)
        if (snd[i] == ' ')
            snd[i] = '_';
    if (!snd[0])
        snprintf(snd, sizeof snd, "-");
    snprintf(out, (size_t)cap,
             "mode=%s trk=%d bank=%d dev=%d in=%d page=%d spage=%d play=%d rec=%d step=%d clip=%d pclip=%d loop=%d "
             "ov=%d mixer=%d trig=%d shift=%d nn=%d nl=%d la=%d len=%d pages=%d speed=%d feel=%d bpm=%.1f voices=%d "
             "type=%d oct=%d speech=%d fx=%d off=%d pad=%d lay=%d snd=%s osel=%d prev=%d src=%d strip=%d/%d/%d/%d samp=%d rst=%d rfrom=%d ain=%d io=%d/%d au=%d ovn=%d eng=%d proj=%s rt=%d/%d/%d/%d/%d rts=%u/%d/%u ret=%d/%d tset=%d cur=%d toast=%s/%s mfx=%d%d%d%d moff=%d mods=%d%d%d%d%d%d%d%d modoff=%d nmap=%d mapv=%d zn=%d/%d/%d/%d/%d xp=%d bh=%d/%d/%d/%d/%d sxp=%d/%d/%d sxs=%d/%d/%d sxn=%d/%d/%d afol=%x rnew=%d rend=%d rlanes=%d recq=%d count=%d apos=%d batt=%d cable=%d bk=%d",
             C.mode == MODE_NOTE ? "note" : "session", C.trk + 1, C.bank, C.dev[C.trk], C.indev[C.trk],
             C.page[C.trk][C.dev[C.trk]], C.spage[C.trk], Q.playing, Q.rec, q_step(C.trk), T()->clip_sel,
             Q.tr[C.trk].clip, c_loop_mode(), C.ov, C.mixer, C.trig_view, c_shift(), c->nn, c->nl, c->la, c->len,
             c->pages, c->speed, c->feel, (double)P.bpm, d_voices(), T()->type, T()->oct, P.speech, m_insert_n(T()), T()->off,
             (T()->pad_sel & (FD_NPAD - 1)) + 1, T()->layout, snd, C.ov ? C.ov_sel : -1, C.br.struck, T()->slot[T()->pad_sel & (FD_NPAD - 1)].src, (int)lroundf(T()->slot[T()->pad_sel & (FD_NPAD - 1)].strip[PS_CHOKE]),
             (int)lroundf(T()->slot[T()->pad_sel & (FD_NPAD - 1)].strip[PS_ENTRY]), (int)lroundf(T()->slot[T()->pad_sel & (FD_NPAD - 1)].strip[PS_S1] * 100),
             (int)lroundf(T()->slot[T()->pad_sel & (FD_NPAD - 1)].strip[PS_S2] * 100), C.sampling, rc_get()->state, C.rec_src, T()->ain, T()->afrom, T()->mon, c->au, C.ov ? C.ov_n : 0, T()->engine, st_project_name(),
             T()->nomst ? m_route_first(T()->outs) : 0, m_route_first(T()->evs), T()->mo, T()->mi, T()->ain, (unsigned)T()->outs, T()->nomst, (unsigned)T()->evs,
             P.ret_ins[0] ? FD_RET_INS + P.ret_ins[0] : P.ret[0], P.ret_ins[1] ? FD_RET_INS + P.ret_ins[1] : P.ret[1],     /* what the returns hold, as RETURN_SET says it */
             C.tset, C.ov ? c_ov_cur(C.ov_sel) : -1,
             C.now < C.toast_until ? C.toast[0] : "-", C.now < C.toast_until ? C.toast[1] : "-",
             T()->mfx[0], T()->mfx[1], T()->mfx[2], T()->mfx[3], T()->moff,
             T()->mod[0], T()->mod[1], T()->mod[2], T()->mod[3], T()->mod[4], T()->mod[5], T()->mod[6], T()->mod[7], T()->modoff, T()->nmap, C.mapv,
             T()->nzone, T()->zsel, (int)T()->zone[T()->zsel % FD_NZONE][ZF_LO], (int)T()->zone[T()->zsel % FD_NZONE][ZF_HI], (int)T()->zone[T()->zsel % FD_NZONE][ZF_ROOT],     /* ZONES: how many, the chosen one, its keys */
             (int)lroundf(md_expr(C.trk, XS_PRESS) * 127),      /* the hand's pressure on the chosen track (JUNE, docs/DEVICES-PLAN.md 5.1) */
             c_trk_clip()->nn, c_trk_clip()->nl, c_trk_clip()->len, c_trk_clip()->pages, Q.tr[C.trk].clip,      /* the chosen track's own clip, whatever the steps show: the track behind the strips (256) */
             Q.sx[0].clip, Q.sx[1].clip, Q.sx[2].clip, Q.sxcur[0], Q.sxcur[1], Q.sxcur[2], m_sx_n(&P, 0), m_sx_n(&P, 1), m_sx_n(&P, 2), (unsigned)P.afol, q_rec_clip(C.trk), q_rec_ending(), P.rlanes, C.set_recq, C.set_count, Q.apos, fd_battery(), fd_power(), C.bk_front[C.trk]);     /* (bk: the tank brought to the front, 760) */     /* (afol: which follow their arrangement, 517) */     /* (.. and how many effects each holds: 264) */          /* the strips' playing clips, and the step each plays */
}
