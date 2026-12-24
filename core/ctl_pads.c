/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: the pads.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"

/* ------------------------------------------------------------------ the pads */
/* A kit in the LAYERS layout (docs/M0-AUDIT.md 82): the right sixteen pads are the chosen pad's eight layers, twice.
 * The lower two rows choose a layer (1 to 4, then 5 to 8), and play it alone while the transport is stopped; the upper
 * two play the whole pad at eight pitches, its own and seven semitones up, by hand only. A press on the first free
 * place makes a layer there and opens the list of what it can hold. Mute held with a pad that chooses mutes that layer;
 * Delete held with one takes it away. Every press is said. */
static void pop_layers(void) { C.pop = POP_LAYER, C.pop_until = C.now + 1800u; }
void c_pad_say(int t, int pad, char *out, int cap)       /* a pad and its layers, said */
{
    const fd_track *k = &P.t[t];
    const int n = m_lay_n(k, pad &= FD_NPAD - 1), mode = (int)(k->slot[pad].strip[PS_MODE] + 0.5f) % PM_N;
    static const char *const MODE[PM_N] = { "stack", "velocity", "cycle", "random", "morph", "sequence" };
    if (n < 2 && m_pad_empty(&k->slot[pad])) snprintf(out, (size_t)cap, "Pad %d, empty", pad + 1);
    else if (n < 2) snprintf(out, (size_t)cap, "%s", c_pad_name(t, pad));
    else snprintf(out, (size_t)cap, "%s. %d layers, %s", c_pad_name(t, pad), n, MODE[mode]);
}
static void lay_pad(int t, int pad, int vel)
{
    const fd_track *k = &P.t[t];
    const int p = k->pad_sel & (FD_NPAD - 1), row = pad / 8, i = (row & 1) * 4 + pad % 8 - 4, hear = row >= 2, n = m_lay_n(k, p);
    const int s = i < n ? m_lay_slot(k, p, i) : -1, full = s >= 0 && !m_pad_empty(&k->slot[s]);
    char a[12];
    snprintf(a, sizeof a, "LAYER %d", i + 1);
    if (hear) {                                         /* the upper two rows: the whole pad at eight pitches, its own and seven semitones up. Played by hand: not written */
        if (n < 2 && m_pad_empty(&k->slot[p])) {
            say("Pad %d is empty", p + 1);
            return;
        }
        C.padlay[pad] = (int8_t)(p + 1), C.padtrk[pad] = (uint8_t)t;
        cmd(FC_LAYER, t, -1, p, 10, i, (float)vel / 127.0f);
        if (i) say("%s, up %d", c_pad_name(t, p), i);
        else say("%s", c_pad_name(t, p));
        return;
    }
    pop_layers();
    if (s < 0) {                                        /* no layer there */
        if (i == n && n < FD_NLAY && !C.mute.down && !C.del.down) {     /* the first free one: a layer is made there, and the list of what it can hold opens */
            if (cmd(FC_LAYER, t, -1, p, 0, 0, 0)) {
                say("Layer %d added. Choose what it holds", i + 1);
                if (C.ov == OV_BROWSE)
                    br_target(m_cur_slot(k));
                else
                    ov_open(OV_SRC);
            }
        } else
            say("Layer %d: none. Layer %d comes first", i + 1, n + 1);
        return;
    }
    if (C.mute.down && !hear) {                         /* Mute and a pad that chooses: that layer muted, or let sound again */
        const int was = k->slot[s].lay[LA_MUTE] > 0.5f;
        C.mute.used = 1;
        if (cmd(FC_LAYER, t, -1, p, 3 + LA_MUTE, i, was ? 0.0f : 1.0f)) {
            msg(a, was ? "UNMUTED" : "MUTED");
            say("Layer %d, %s, %s", i + 1, c_slot_name(t, s), was ? "sounds again" : "muted");
        }
        return;
    }
    if (C.del.down && !hear) {                          /* Delete and a pad that chooses: that layer taken away */
        char nm[28];
        snprintf(nm, sizeof nm, "%s", c_slot_name(t, s));
        C.del.used = 1;
        if (cmd(FC_LAYER, t, -1, p, 1, i, 0)) {
            msg(a, n > 1 ? "TAKEN AWAY" : "EMPTIED");
            say(n > 1 ? "Layer %d, %s, taken away. %d left" : "Layer %d, %s, taken away. The pad is empty", i + 1, nm, n - 1);
            if (C.ov == OV_BROWSE)
                br_target(m_cur_slot(k));
        }
        return;
    }
    if (full && !Q.playing) {                           /* stopped: the layer chosen is heard too, by itself, whatever the pad's mode; let go with the pad */
        C.padlay[pad] = (int8_t)(p + 1), C.padtrk[pad] = (uint8_t)t;
        cmd(FC_LAYER, t, -1, p, 9, i, (float)vel / 127.0f);
    }
    if (k->lay_sel != i) {
        cmd(FC_LAYER, t, -1, p, 2, i, 0);
        if (C.ov == OV_BROWSE)
            br_target(m_cur_slot(k));
    }
    say("Layer %d, %s%s", i + 1, c_slot_name(t, s), k->slot[s].lay[LA_MUTE] > 0.5f ? ", muted" : "");
}
/* STRUM's chord as words: its name, the capo, then each string low to high, its fret or "not played" */
void strum_say(int t)
{
    const fd_track *k = &P.t[t];
    const int chord = (int)lroundf(k->synth[ST_CHORD]), capo = (int)lroundf(k->synth[ST_CAPO]), n = st_strings((int)lroundf(k->synth[ST_TUNING]));
    char w[48], frets[96] = "";
    int8_t f[ST_NS];
    int s;
    st_chord_say(chord, w, sizeof w);
    st_shape(k->sblob, k->synth, chord, f);
    for (s = 0; s < n; s++) {
        char one[8];
        snprintf(one, sizeof one, "%d", f[s]);
        snprintf(frets + strlen(frets), sizeof frets - strlen(frets), "%s%s", s ? ", " : "", f[s] < 0 ? "not played" : f[s] == 0 ? "open" : one);
    }
    if (capo) say("%s, capo at %d. %s", w, capo, frets);
    else say("%s. %s", w, frets);
}
/* a chord pad: the strings fretted to it, as a value (a step's lock where steps are held, as a knob's is; with Record
 * on, a lock where the clip plays). It stays when the pad is let go. Its name shows large; it is not said while
 * playing (the wheel's touch says it). The capo pads move CAPO a fret */
static void strum_pad(int t, int pad)
{
    const int ch = c_strum_pad(t, pad);
    int hs[16], nh = c_held_steps(hs), i;
    if (ch == SPAD_UP || ch == SPAD_DOWN) {
        const int capo = clampi((int)lroundf(P.t[t].synth[ST_CAPO]) + (ch == SPAD_UP ? 1 : -1), 0, 12);
        char b[8];
        param(t, DV_SOUND, ST_CAPO, (float)capo, -1);
        snprintf(b, sizeof b, "%d", capo);
        toast("CAPO", capo ? b : "NONE");
        if (capo) say("Capo at fret %d", capo);
        else say("No capo");
        return;
    }
    {
        const int chord = ch == SPAD_OPEN ? 0 : ch;
        char w[48];
        st_chord_say(chord, w, sizeof w);
        if (nh) {                                       /* steps held: the chord on them */
            use_held();
            keep_once("STEP CHORD");
            for (i = 0; i < nh; i++)
                param(t, DV_SOUND, ST_CHORD, (float)chord, hs[i]);
            toast("STEP CHORD", ST_CHORD_NAME[chord]);
            say("Step %d, %s", hs[0] % 16 + 1, w);
            return;
        }
        param(t, DV_SOUND, ST_CHORD, (float)chord, -1);
        toast("CHORD", ST_CHORD_NAME[chord]);
        if (!Q.playing)
            say("%s", w);
    }
}
void pad_down(int pad, int vel)
{
    const int t = C.trk;
    const fd_track *k = T();
    int pitch, hs[16], nh, i;
    if (C.padpitch[pad] >= 0 || C.padlay[pad])          /* its let go never came: what it still holds ends first, or the engine, which counts how often a pitch is held, would wait for two (660) */
        pad_up(pad);
    C.pad_at = C.now ? C.now : 1;                       /* (a ZONES track's chosen zone follows what the hand plays: zones_tick) */
    if (C.ov == OV_NAME) {                              /* a name being written has the pads: each types its character */
        const char ch = c_name_key(pad, C.shift.down || C.shift_latch);
        if (ch)
            name_type(ch);
        return;
    }
    if (C.ov == OV_PAGES) {                             /* Capture held: the pads are the devices and their pages */
        pl_pad(pad);
        return;
    }
    if (c_sview() && !C.ov) {                           /* the returns and the master: the pads are dark and play nothing; in loop mode, the track's Loop pads on the strip's clip (255) */
        if (c_loop_mode()) {
            C.loop.used = 1;
            loop_pad(pad);
        }
        return;
    }
    if (c_rx_columns() && !C.grab) {                    /* BAD RECEPTION, a station's list or the sounds for it: the pad's column is the station they are about (808) */
        rx_choose(pad % 8);
        return;
    }
    if (C.ov && C.ov != OV_LAYOUT && !(((C.ov == OV_BROWSE || (C.ov == OV_LIB && C.lib_kit)) && k->type == TY_KIT && C.mode == MODE_NOTE) || (C.ov == OV_LIB && C.lib_kit == 2 && k->type == TY_SYNTH && C.mode == MODE_NOTE)))      /* (a kit's pads stay pads while its sounds are browsed, and while kits are, a synth's while its chains are (139); and any track's while their layout is chosen) */
        return;
    if (C.grab) {                                       /* Grab: the pad pressed takes the bars */
        grab_pad(pad);
        return;
    }
    if (C.mode == MODE_SESSION) {
        session_pad(pad, vel);
        return;
    }
    if (c_loop_mode()) {
        C.loop.used = 1;
        loop_pad(pad);
        return;
    }
    if (c_stut(t) >= 0) {                               /* STUTTER's page: a pad holds it (stut_pad) */
        stut_pad(t, c_stut(t), pad);
        return;
    }
    if (c_strum_pad(t, pad) != -1) {                    /* STRUM's chords and capo (docs/DEVICES-PLAN.md 5.4) */
        strum_pad(t, pad);
        return;
    }
    if (bk_front(pad))                                  /* BRACKISH, Shift + a pad: that tank in front, and nothing sounds (760) */
        return;
    if (rx_pad_down(pad))                               /* BAD RECEPTION: its kept pads, and what Shift says of any of them (808) */
        return;
    if (bc_down(pad))                                   /* PAD BEND's column (793) */
        return;
    pitch = c_pad_pitch(t, pad);
    if (pitch < 0)
        return;
    vel = pf_vel(vel);                                  /* as hard as the settings make it (Shift + Step 10) */
    if (k->type == TY_KIT && C.mute.down && !C.ov && (pad % 8 < 4 || m_kit_both(k))) {
        C.mute.used = 1;
        pad_mute(t, (pitch - 36) & (FD_NPAD - 1), c_shift());
        return;
    }
    if (m_kit_lays(k) && pad % 8 >= 4) {                /* the chosen pad's layers, and the pad at eight pitches */
        lay_pad(t, pad, vel);
        return;
    }
    if (m_kit_pitch(k) && pad % 8 >= 4) {               /* the chosen pad at sixteen pitches, a semitone a pad upward from the lowest. By hand: nothing writes it */
        const int p = k->pad_sel & (FD_NPAD - 1), off = (pad / 8) * 4 + pad % 8 - 4 + C.pbase[t];
        if (m_lay_n(k, p) < 2 && m_pad_empty(&k->slot[p])) {
            say("Pad %d is empty", p + 1);
            return;
        }
        C.padlay[pad] = (int8_t)(p + 1), C.padtrk[pad] = (uint8_t)t;
        nh = c_held_steps(hs);
        if (nh) {                                       /* a step held: the pad is on it, at this pitch (docs/M0-AUDIT.md 92) */
            const fd_clip *c = c_clip();
            use_held();
            keep_once("STEP PITCH");
            for (i = 0; i < nh; i++) {
                int idx[FD_CHORD], n = m_step_notes(c, hs[i], idx), j, found = 0;
                for (j = 0; j < n; j++)
                    found |= c->n[idx[j]].pitch == 36 + p;
                if (!found)
                    clip(FC_NOTE_PUT, hs[i], 36 + p, C.lastv[t][0] && C.last[t][0] == 36 + p ? C.lastv[t][0] : 100, 0), grow(hs[i]);
                step_semis(hs[i], p, off);
            }
            if (!Q.playing)
                cmd(FC_LAYER, t, -1, p, 10, off, (float)vel / 127.0f);
            if (off) say("Step %d, %s, %s %d", hs[0] % 16 + 1, c_pad_name(t, p), off > 0 ? "up" : "down", off > 0 ? off : -off);
            else say("Step %d, %s, at its pitch", hs[0] % 16 + 1, c_pad_name(t, p));
            C.last[t][0] = (uint8_t)(36 + p), C.nlast[t] = 1, C.lastsemi[t] = (int8_t)off;
            return;
        }
        cmd(FC_LAYER, t, -1, p, 10, off, (float)vel / 127.0f);
        if (C.last[t][0] != 36 + p || C.nlast[t] != 1 || !C.lastv[t][0])
            C.lastv[t][0] = 100;
        C.last[t][0] = (uint8_t)(36 + p), C.nlast[t] = 1, C.lastsemi[t] = (int8_t)off;      /* a step put in next is this pad at this pitch */
        if (off) say("%s, %s %d", c_pad_name(t, p), off > 0 ? "up" : "down", off > 0 ? off : -off);
        else say("%s", c_pad_name(t, p));
        return;
    }
    if (k->type == TY_KIT) {
        if (pad % 8 < 4 || m_kit_both(k)) {
            const int other = k->pad_sel != pitch - 36;         /* (another pad than the chosen one: its name is said below as it is chosen) */
            if (k->pad_sel != pitch - 36) {
                char w[64];
                cmd(FC_PAD_SELECT, t, -1, pitch - 36, 0, 0, 0);
                c_pad_say(t, k->pad_sel, w, sizeof w);
                say("%s", w);
                if (m_kit_lays(k))
                    pop_layers();
                if (C.ov == OV_BROWSE)
                    br_target(m_cur_slot(k));
            }
            if (c_shift() && !C.del.down) {             /* Shift + a pad: chosen, and not sounded (the owner, docs/M0-AUDIT.md 88) */
                C.shift.used = 1;
                if (!other) {
                    char w[64];
                    c_pad_say(t, k->pad_sel, w, sizeof w);
                    say("%s", w);
                }
                return;
            }
        } else
            vel = ((pad / 8) * 4 + pad % 8 - 4 + 1) * 8 - 1;    /* the right 16: 16 velocities of the selected pad */
    }
    if (C.del.down && c_tumbling(t)) {                  /* Delete + a pad under TUMBLE: that pitch's notes out of the polygon */
        const fd_clip *c = c_clip();
        int gone = 0;
        keep("TAKE NOTE OUT");
        for (i = c->tn - 1; i >= 0; i--)
            if (c->tp[i] == pitch)
                gone += clip(FC_TUMBLE, 1, i, 0, 0);
        if (gone) msg("NOTE", "TAKEN OUT");
        else msg("NOT IN", "THE POLYGON");
        return;
    }
    if (C.del.down) {                                   /* Delete + a pad: that note out of the whole clip */
        keep("DELETE NOTE");
        clip(FC_NOTE_DEL, -1, pitch, 0, 0);
        msg("NOTE", "DELETED");
        return;
    }
    C.padpitch[pad] = (int8_t)pitch, C.padtrk[pad] = (uint8_t)t;
    C.bk_front[t] = 0;                                  /* (the tank struck is the one in front again) */
    cmd(FC_PAD, t, -1, pitch, vel, 0, 0);
    if (c_tumbling(t)) {                                /* under TUMBLE a pad played is a note dropped into the polygon: it holds twelve */
        char nm[16];
        c_note_name(t, pitch, 1, nm, sizeof nm);
        keep("DROP NOTE");
        if (cmdq(FC_TUMBLE, t, c_lo_sel(t), -1, 0, pitch, 0, 0, 0, 0)) {
            g_keep = 0;
            if (!C.arr && Q.tr[t].clip < 0 && Q.tr[t].queued < 0)        /* into a stopped track: its clip plays, as a step put in does; come from the arranger nothing is launched (654) */
                cmd(FC_LAUNCH, t, T()->clip_sel, 2, 0, 0, 0);
            say("%s dropped in, %d of 12", nm, c_clip()->tn);
        } else {
            g_keep = 0;
            msg("THE POLYGON", "IS FULL");
        }
        return;
    }
    nh = c_held_steps(hs);
    if (nh) {                                           /* a step held: the note goes in, or comes out */
        const fd_clip *c = c_clip();
        const int velpad = k->type == TY_KIT && pad % 8 >= 4 && !m_kit_both(k);
        if (velpad)
            say("Step %d, %s, velocity %d", hs[0] % 16 + 1, c_pad_name(t, (pitch - 36) & (FD_NPAD - 1)), vel);
        const int bend = c_nb();                        /* on BEND a pad that is lit chooses its note, and takes none away (809) */
        use_held();
        if (bend && nb_pad(hs[0], pitch))
            return;
        keep_once("STEP NOTES");
        for (i = 0; i < nh; i++) {
            int idx[FD_CHORD], n = m_step_notes(c, hs[i], idx), j, found = -1;
            for (j = 0; j < n; j++)
                if (c->n[idx[j]].pitch == pitch)
                    found = idx[j];
            if (velpad) {                               /* one of a kit's sixteen strengths: the pad is on the step, that hard */
                clip(FC_NOTE_PUT, hs[i], pitch, vel, 0);
                if (found < 0)
                    grow(hs[i]);
            } else if (found >= 0) {
                if (!bend)
                    clip(FC_NOTE_DEL, hs[i], pitch, 0, 0);
            } else {
                const uint8_t pp = (uint8_t)pitch, pv = (uint8_t)vel;
                ctl_step_fill(hs[i], &pp, &pv, 1);
                if (bend && !i)
                    nb_added(hs[0], pitch);
            }
        }
        set_last(c, hs[0]);
        return;
    }
    /* the last notes: a chord is the pads down together */
    {
        int others = 0;
        for (i = 0; i < 32; i++)
            others += i != pad && C.padpitch[i] >= 0 && C.padtrk[i] == t;
        if (!others)
            C.nlast[t] = 0;
        if (k->type == TY_KIT && (pad % 8 < 4 || m_kit_both(k)))      /* the pad itself struck: at its own pitch again */
            C.lastsemi[t] = 0;
        if (C.nlast[t] < FD_CHORD)
            C.last[t][C.nlast[t]] = (uint8_t)pitch, C.lastv[t][C.nlast[t]] = (uint8_t)vel, C.nlast[t]++;
    }
}

/* A pad's pressure is the hand's pressure on the track that pad plays: the most of the pads held there. It is what an
 * instrument hears as pressure (JUNE's MOD LFO, docs/DEVICES-PLAN.md 5.1; the hand map's PRESSURE) */
static uint8_t g_press[32];
void pad_press(int pad, int v)
{
    static int was[FD_NT];
    int t, k, top = 0;
    if (pad < 0 || pad >= 32 || C.padpitch[pad] < 0)
        return;
    t = C.padtrk[pad] & (FD_NT - 1);
    const int each = z_each(t), last = g_press[pad];    /* a MIDI effect from outside takes each note by itself: a pad's pressure is its note's, and not the track's (807) */
    g_press[pad] = (uint8_t)(v & 127);
    if (each && (abs(g_press[pad] - last) >= 2 || (!g_press[pad] && last)))
        cmd(FC_EXPR, t, -1, XS_PRESS, C.padpitch[pad] + 1, 0, (float)g_press[pad] / 127.0f);
    else if (each)
        g_press[pad] = (uint8_t)last;                   /* (so small a change is not sent, and is counted with the next) */
    for (k = 0; k < 32; k++)
        if (C.padpitch[k] >= 0 && (C.padtrk[k] & (FD_NT - 1)) == t && g_press[k] > top)
            top = g_press[k];
    top = each ? 0 : top;
    {                                                   /* (a pad sends its pressure many times a second: a change that small is not sent. Others
                                                         * set the track's pressure too, a keyboard's or a recording's: what it is now is asked) */
        const int now = (int)(md_hand(t, XS_PRESS) * 127.0f + 0.5f);
        if ((top == was[t] || (top && abs(top - was[t]) < 2)) && abs(top - now) < 2 && (top || !now))
            return;
    }
    was[t] = top;
    cmd(FC_EXPR, t, -1, XS_PRESS, 0, 0, (float)top / 127.0f);
}
void pad_up(int pad)
{
    session_pad_up(pad);
    if (stut_pad_up(pad) || bc_up(pad) || rx_pad_up(pad))
        return;
    if (C.padpitch[pad] >= 0 && g_press[pad])
        pad_press(pad, 0);
    if (C.padlay[pad]) {                                /* a layer played alone is let go */
        cmd(FC_LAYER, C.padtrk[pad], -1, C.padlay[pad] - 1, 9, 0, 0);
        C.padlay[pad] = 0;
    }
    if (C.padpitch[pad] >= 0) {
        cmd(FC_PAD, C.padtrk[pad], -1, C.padpitch[pad], 0, 0, 0);
        C.padpitch[pad] = -1;
    }
}
