/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: Record from the arranger on the Move (docs/mockups/arranger-move "Record onto the timeline",
 * M0-AUDIT 624). Where a recording lands follows the page's rule: come from the arranger and it lands on the timeline, come from the clips
 * and it lands in a slot. Over an item notes go into that item (the engine makes a linked one its own first, 615); over nothing a new
 * clip grows (REC_TL, 616); an audio track's sound is recorded where the arranger is (AUDIO_REC -1, 593). SONG at WRITE in the RECORD
 * list: Record in Session Mode writes what is launched onto the timeline (ARR_REC). ctl_arr.c is the rest */
#include "ctl_int.h"

static int from_arr(void)                                       /* the arranger, or the pads its Session button went to */
{
    return c_arr() || (C.arr && C.mode == MODE_NOTE && !C.mixer && !C.sampling && !C.grab && c_lo() < FD_NT);
}
static int at16(void)                                           /* where a recording begun now begins: the timeline's next bar, or the playhead while the clock stands */
{
    int at = Q.apos;
    if (Q.playing)
        q_arr_bar(&at);
    return at;
}
static void told(const char *what, int at)
{
    char a[16], w[48];
    arr_place_card(at, a, sizeof a), arr_bar_say(at, w, sizeof w);
    toast("RECORDING", a);
    say("%s, %s", what, w);
}
static int grow_tl(void)                                           /* a new clip on the timeline, from the next bar; from a stop the clock starts with it */
{
    const int at = at16();
    if (!cmd(FC_REC_TL, C.trk, -1, 0, 0, 0, 0))
        return 0;
    C.rtl_t = C.trk + 1, C.rtl_c = -1, C.rtl_full = 0;
    told("Recording onto the timeline", at);
    return 1;
}
static int over_item(void) { return m_arr_at(m_tl(&P, C.trk), at16()) >= 0; }
int arrr_record(void)                                           /* Record pressed. 1: taken */
{
    const fd_rec *q = rc_get();
    if (q_rtl_track() >= 0) {                                     /* a clip grows on the timeline: it ends at its bar line; pressed again, or before it has begun, at once */
        if (q_rec_ending() || q_rtl_clip() < 0 || !Q.playing) {
            const int begun = q_rtl_clip() >= 0;
            cmd(FC_RECORD, -1, -1, 0, 0, 0, 0);
            if (!begun)
                C.rtl_t = 0, say("Not recording after all");
        } else if (cmd(FC_RECORD, -1, -1, 2, 0, 0, 0)) {
            toast("REC ENDS", "AT THE BAR");
            say("Recording ends at the bar.");
        }
        return 1;
    }
    if (c_rec_busy() && q->c < 0) {                               /* sound onto the timeline: the same */
        rec_end();
        return 1;
    }
    if (Q.arec || (C.set_song && C.mode == MODE_SESSION && !C.mixer && !c_arr())) {     /* SONG at WRITE, in Session Mode: launches written down */
        if (cmd(FC_ARR_REC, -1, -1, !Q.arec, 0, 0, 0)) {
            char w[48];
            arr_bar_say(Q.apos, w, sizeof w);
            toast("SONG", Q.arec ? "WRITING" : "WRITTEN");
            if (Q.arec) say("What the session plays is written onto the timeline, from %s", w);
            else say("The session is no longer written onto the timeline");
        }
        return 1;
    }
    if (!from_arr())
        return 0;
    if (c_arr() && c_arr_row() >= FD_NT) {                           /* a return's or the master's row: Record on, for its knobs and lanes */
        cmd(FC_RECORD, -1, -1, !Q.rec, 0, 0, 0);
        say(Q.rec ? "Record on" : "Record off");
        return 1;
    }
    if (T()->type == TY_AUDIO && !Q.rec) {                        /* (Record on already, for its knobs and lanes: this press switches it off, below; the next records sound: decided 18, 661) */
        if (C.rec_ask || c_rec_busy())
            return 1;
        C.rec_ask = 1 + (rec_track_in(C.trk) ? RS_TRACK : C.rec_src), C.rec_t = C.trk, C.rec_c = -1, C.rec_slot = -1, C.rec_pad = -1;
        return 1;
    }
    if (Q.rec || !Q.playing || !c_rec_takes(C.trk)) {             /* off; or on for its pads, which Play starts */
        cmd(FC_RECORD, -1, -1, !Q.rec, 0, 0, 0);
        say(Q.rec ? "Record on" : "Record off");
        return 1;
    }
    if (!over_item())
        return grow_tl(), 1;
    if (c_arr_away(C.trk))                                        /* into the item: the track plays the arrangement again */
        cmd(FC_ARR_BACK, C.trk, -1, 0, 0, 0, 0);
    if (cmd(FC_RECORD, -1, -1, 1, 0, 0, 0))
        told("Recording into the item", Q.apos);
    return 1;
}
int arrr_play(void)                                             /* Play from a stop with Record on, come from the arranger, over nothing: the new clip starts the clock. 1: taken */
{
    if (Q.playing || q_counting() || !Q.rec || !from_arr() || (c_arr() && c_arr_row() >= FD_NT) || !c_rec_takes(C.trk))
        return 0;
    if (over_item()) {
        if (c_arr_away(C.trk))
            cmd(FC_ARR_BACK, C.trk, -1, 0, 0, 0, 0);
        return 0;
    }
    return grow_tl();
}
void arrr_tick(void)                                            /* the clip that grew has ended, by whatever ended it: said once, with how long it came to */
{
    char a[16], nm[16], w[48];
    if (!C.rtl_t)
        return;
    if (q_rtl_track() == C.rtl_t - 1) {
        if (q_rtl_clip() >= 0) {
            const fd_clip *k = &P.t[C.rtl_t - 1].clip[q_rtl_clip() % FD_NCA];
            C.rtl_c = q_rtl_clip(), C.rtl_full = k->nn || k->nl || k->tn;
        }
        return;
    }
    if (C.rtl_c >= FD_NC) {
        const fd_clip *k = &P.t[C.rtl_t - 1].clip[C.rtl_c % FD_NCA];
        const int full = k->used && (k->nn || k->nl || k->tn);
        if (full || (k->used && !C.rtl_full)) {                   /* (gone, or emptied since by Undo: that has said so) */
            snprintf(nm, sizeof nm, "%.11s", k->name[0] ? k->name : "OWN CLIP");
            arr_len_card(k->len, a, sizeof a), arr_len_say(k->len, w, sizeof w);
            toast(nm, full ? a : "EMPTY");
            arr_name_say(nm, a, sizeof a);
            say(full ? "%s recorded, %s" : "%s, %s, nothing recorded in it", a, w);     /* (669) */
        }
    }
    C.rtl_t = 0;
}
/* the sound asked for onto the timeline has begun, or waits for its bar (c_rec_asked, app.c): a stopped clock starts with it, as the notes' does */
void arrr_sound_begun(void)
{
    char w[24];
    const int at = at16();
    if (!Q.playing && !q_counting())
        cmd(FC_PLAY, -1, -1, 1, 0, 0, 0);
    snprintf(w, sizeof w, "Recording %s", P.t[C.rec_t & (FD_NT - 1)].name);
    told(w, at);
}
int c_arr_recording(int row, int clip) { return row < FD_NT && q_rtl_track() == row && q_rtl_clip() >= 0 && q_rtl_clip() == clip; }
