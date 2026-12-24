/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: Sampling Mode and Grab.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"
#include "brackish.h"
#include "badrec.h"

/* ------------------------------------------------------------------ encoders, Volume, the wheel */
/* ------------------------------------------------------------------ Sampling Mode (10; docs/M0-AUDIT.md 43) */
/* A layer over an audio track (R3: it takes the pads, the steps and the knobs, and what has no job is dark and dead).
 * The left sixteen pads are the track's sixteen clips, the first at the top left as Session Mode has its scenes: a
 * press records into that clip, and any pad ends it; a pad held past the hold window ends it when let go (1.1). The
 * wheel chooses what is recorded. A press of it lets the input be heard through the track, or stops that. Sampling or
 * Back leaves, ending a recording under way and keeping it. Delete + a pad drops one, and nothing of it is kept.
 * The engine records into an audio track's clip and nowhere else, so that is all this mode does yet. */
/* what a recording is made from: the name for the screen, and the words (a track by its number and its name) */
const char *c_rec_name(int src)
{
    static const char *const N[RS_N] = { "INPUT", "LEFT", "RIGHT", "THE MIX" };
    static char b[12];
    if (src > RS_TRACK && src <= RS_LAST) {
        snprintf(b, sizeof b, "TRACK %d", src - RS_OF(0) + 1);
        return b;
    }
    return src == RS_TRACK ? "TRACK IN" : N[src >= 0 && src < RS_N ? src : 0];
}
const char *c_rec_say(int src)
{
    static const char *const N[RS_N] = { "the input", "the input's left side", "the input's right side", "the mix" };
    static char b[48];
    if (src > RS_TRACK && src <= RS_LAST) {
        snprintf(b, sizeof b, "track %d, %s", src - RS_OF(0) + 1, P.t[src - RS_OF(0)].name);
        return b;
    }
    return src == RS_TRACK ? "what comes into the track" : N[src >= 0 && src < RS_N ? src : 0];
}
int c_rec_busy(void) { const int st = rc_get()->state; return st == RC_WAIT || st == RC_ON || st == RC_END; }
int c_samp_clip(int pad) { return pad % 8 < 4 ? (3 - pad / 8) * 4 + pad % 8 : -1; }

void rec_end(void)
{
    const fd_rec *q = rc_get();
    const int waiting = q->state == RC_WAIT;
    if (cmd(FC_AUDIO_REC, q->t, q->c, 0, 0, 0, 0))
        say(waiting ? "Not recording after all" : Q.playing && q->quant ? "The recording ends at the coming bar" : "The recording has ended");
}
void sampling_leave(void)
{
    if (c_rec_busy())
        rec_end();
    C.sampling = 0, C.rec_pad = -1, C.howl_until = 0;
    say_view();
}
void sampling_toggle(void)
{
    if (C.sampling) {
        sampling_leave();
        return;
    }
    if (T()->type != TY_AUDIO && T()->type != TY_KIT) {     /* (a kit records into its pads: docs/M0-AUDIT.md 98) */
        toast("AUDIO", "OR KIT ONLY");
        say("Sound is recorded into an audio track's clip or a kit's pad. Track %d is neither", C.trk + 1);
        return;
    }
    C.ov = OV_NONE, C.mixer = 0, C.mix_from = 0, C.trig_view = 0, C.pads_view = 0, C.loop_latch = 0, C.mode = MODE_NOTE;
    memset(C.step, 0, sizeof C.step);
    C.sampling = 1, C.rec_pad = -1, C.howl_until = 0;
    C.toast_until = 0, C.pop = POP_NONE;                /* (its screen is not hidden behind the last thing's message) */
    say_view();
}
/* An audio track that another track is sent to, or that takes its input from one, records that: what comes into it
 * (docs/M0-AUDIT.md 126). Any other records what the wheel chose here */
int rec_track_in(int t)
{
    int u;
    if (P.t[t].type != TY_AUDIO)
        return 0;
    if (P.t[t].afrom >= AF_TRACK)
        return 1;
    for (u = 0; u < FD_NT; u++)
        if (u != t && P.t[u].outs >> t & 1)
            return 1;
    return 0;
}
/* app.c has begun the recording a pad asked for, or the engine refused it */
void c_rec_asked(int ok, const char *err)
{
    if (C.rec_rn == 3) {                                /* a scene for a station (808) */
        rx_scene_asked(ok, err);
        return;
    }
    if (C.rec_rn) {                                     /* a render (805) */
        arrn_asked(ok, err);
        return;
    }
    if (!ok) {
        C.rec_pad = -1;
        toast("NOT DONE", "");
        say("%s", err && err[0] ? err : "The recording could not be begun");
        return;
    }
    if (C.rec_c < 0 && C.rec_slot < 0) {                /* onto the timeline, from the arranger (624) */
        arrr_sound_begun();
        return;
    }
    if (C.rec_slot >= 0) say("Recording %s into pad %d, %s", c_rec_say(C.rec_src), C.rec_slot + 1, c_pad_name(C.rec_t, C.rec_slot));
    else say(Q.playing ? "Recording %s into clip %d from the next bar" : "Recording %s into clip %d", rec_track_in(C.rec_t) ? "what comes into the track" : c_rec_say(C.rec_src), C.rec_c + 1);
}
void sampling_pad(int pad)
{
    const int c = c_samp_clip(pad);
    const fd_rec *q = rc_get();
    if (C.del.down) {                                   /* Delete + a pad: the recording under way is dropped */
        if (c_rec_busy() && cmd(FC_AUDIO_REC, q->t, q->c, 2, 0, 0, 0)) {
            C.rec_seen = 0;
            msg("RECORDING", "DROPPED");
        }
        return;
    }
    if (c_rec_busy()) {                                 /* any pad ends it */
        rec_end();
        return;
    }
    if (T()->type == TY_KIT) {                          /* a kit: the pad pressed is the pad recorded into (docs/M0-AUDIT.md 98) */
        const int pitch = c_pad_pitch(C.trk, pad), kp = pitch - 36;
        if (pitch < 0 || kp < 0 || kp >= FD_NPAD || C.rec_ask)
            return;
        if (q->state != RC_IDLE) {
            toast("WAIT", "");
            say("The last recording is still being put away");
            return;
        }
        cmd(FC_PAD_SELECT, C.trk, -1, kp, 0, 0, 0);
        C.rec_ask = 1 + C.rec_src, C.rec_t = C.trk, C.rec_c = T()->clip_sel, C.rec_slot = kp, C.rec_pad = pad, C.rec_pad_t = C.now;
        return;
    }
    if (c < 0 || C.rec_ask)
        return;
    if (q->state != RC_IDLE) {
        toast("WAIT", "");
        say("The last recording is still being put away");
        return;
    }
    cmd(FC_LAUNCH, C.trk, c, 4, 0, 0, 0);               /* the clip is chosen, and nothing launched */
    C.rec_ask = 1 + (rec_track_in(C.trk) ? RS_TRACK : C.rec_src), C.rec_t = C.trk, C.rec_c = c, C.rec_slot = -1, C.rec_pad = pad, C.rec_pad_t = C.now;
}
void sampling_pad_up(int pad)
{
    if (pad != C.rec_pad)
        return;
    C.rec_pad = -1;
    if (C.now - C.rec_pad_t >= FD_HOLD_MS && c_rec_busy())      /* held past the window: it ends when let go */
        rec_end();
}
static int rec_side(void) { return C.rec_src == RS_LEFT ? 1 : C.rec_src == RS_RIGHT ? 2 : 0; }
void sampling_turn(int d)
{
    const int was = C.rec_src;
    if (c_rec_busy()) {
        say("A recording is under way: what it is made from stays");
        return;
    }
    {                                                   /* the input, its sides, the mix, then each track that holds something (docs/M0-AUDIT.md 127) */
        int v = was, n = d < 0 ? -d : d;
        while (n-- > 0) {
            int w = v;
            do
                w += d < 0 ? -1 : 1;
            while (w == RS_TRACK || (w > RS_TRACK && w <= RS_LAST && (w - RS_OF(0) == C.trk || P.t[w - RS_OF(0)].type == TY_EMPTY)));      /* (not itself, nor a track that holds nothing) */
            if (w < 0 || w > RS_LAST)
                break;
            v = w;
        }
        C.rec_src = v;
    }
    if (was == C.rec_src)
        return;
    C.howl_until = 0;
    if (T()->ain && C.rec_src < RS_MIX)                /* the track hears the input: it hears the side now chosen */
        cmd(FC_ROUTE, -1, -1, PT_AUDIO_IN, 4 * C.trk + PT_AU_IN, 1, (float)rec_side());
    say("Record from %s", c_rec_say(C.rec_src));
}
/* The input heard through the track. A speaker beside a microphone howls: where the Move's own speaker is playing and
 * a line is not known to be plugged in, the first press only warns, and a second within four seconds does it. It
 * warns and does not refuse: what is plugged in may be more than the surface has said (docs/M0-AUDIT.md 32) */
void sampling_hear(void)
{
    const int t = C.trk;
    if (T()->type == TY_KIT) {                          /* (a kit has no input of its own to hear: its pads record what the wheel chose) */
        say("Press a pad to record into it");
        return;
    }
    if (T()->ain) {
        if (cmd(FC_ROUTE, -1, -1, PT_AUDIO_IN, 4 * t + PT_AU_IN, 0, 0))
            msg("INPUT", "NOT HEARD");
        return;
    }
    if (C.rec_src > RS_TRACK) {
        toast("A TRACK", "IS HEARD");
        say("That track is heard already. Choose the input with the wheel to hear it through this track");
        return;
    }
    if (C.rec_src == RS_MIX) {
        toast("THE MIX", "IS HEARD");
        say("The mix is heard already. Choose the input with the wheel to hear it through this track");
        return;
    }
    if (rc_jack(0) == 0 && rc_jack(1) != 1 && C.now >= C.howl_until) {
        C.howl_until = C.now + 4000u;
        toast("HOWL RISK", "PRESS: YES");
        say("The Move's own speaker is playing beside its microphone, and hearing the input can howl. Turn the volume down or plug headphones in. Press again to hear it anyway");
        return;
    }
    C.howl_until = 0;
    if (cmd(FC_ROUTE, -1, -1, PT_AUDIO_IN, 4 * t + PT_AU_IN, 1, (float)rec_side()))
        msg("INPUT", "HEARD");
}
/* a recording seen under way, by whoever began it: when it is over, what came of it is shown and said */
void rec_watch(void)
{
    const fd_rec *q = rc_get();
    const fd_clip *cl;
    char b[20];
    if (c_rec_busy()) {
        if (q->rn || q->sc) {                           /* a render says it itself (805), and a scene for a station (808) */
            C.rec_seen = 0;
            return;
        }
        if (!C.rec_seen)
            C.rec_seen = 1, C.rec_wt = q->t & (FD_NT - 1), C.rec_wc = q->c < 0 ? -1 : q->c & (FD_NC - 1), C.rec_au = C.rec_wc < 0 ? 0 : P.t[C.rec_wt].clip[C.rec_wc].au;
        return;
    }
    if (!C.rec_seen)
        return;
    C.rec_seen = 0;
    if (P.t[C.rec_wt].type == TY_KIT) {                 /* a kit's pad: it holds the recording, or the recording came to nothing */
        const int kp = q->slot & (FD_NPAD - 1);
        if (q->dead) {
            msg("NOTHING", "RECORDED");
            return;
        }
        snprintf(b, sizeof b, "%.10s", c_pad_name(C.rec_wt, kp));
        toast("RECORDED", b);
        say("Recorded into pad %d, %s", kp + 1, b);
        return;
    }
    if (C.rec_wc < 0) {                                 /* the timeline's: its item is there, or nothing was (624) */
        if (q->dead) msg("NOTHING", "RECORDED");
        else {
            if (!c_arr_marked()) toast("RECORDED", "");     /* (ended by bars cut before it: what is said of them stands, 803) */
            say("%s recorded onto the timeline", P.t[C.rec_wt].name);
        }
        return;
    }
    cl = &P.t[C.rec_wt].clip[C.rec_wc];
    if (!cl->au || cl->au == C.rec_au) {
        msg("NOTHING", "RECORDED");
        return;
    }
    if (cl->len % 16 == 0) snprintf(b, sizeof b, "%d BAR%s", cl->len / 16, cl->len == 16 ? "" : "S");
    else snprintf(b, sizeof b, "%d STEP%s", cl->len, cl->len == 1 ? "" : "S");
    toast("RECORDED", b);
    if (cl->len % 16 == 0) say("Recorded %d bar%s into clip %d of track %d", cl->len / 16, cl->len == 16 ? "" : "s", C.rec_wc + 1, C.rec_wt + 1);
    else say("Recorded %d step%s into clip %d of track %d", cl->len, cl->len == 1 ? "" : "s", C.rec_wc + 1, C.rec_wt + 1);
}

/* ------------------------------------------------------------------ Grab (docs/DESIGN.md 10, docs/M0-AUDIT.md 99)
 * Shift + Sampling: what the engine played is always kept, and the last bars of it go onto a pad. The wheel says how
 * many bars; a kit's pad pressed takes them; on a sampler or an audio track a press of the wheel or any pad does */
void grab_leave(void)
{
    C.grab = 0;
    say_view();
}
void grab_toggle(void)
{
    const int ty = T()->type;
    if (C.grab) {
        grab_leave();
        return;
    }
    if (ty != TY_KIT && ty != TY_SAMPLER && ty != TY_AUDIO && !c_radio(C.trk)) {
        toast("NO PLACE", "FOR A SOUND");
        say("Grab puts what was just played onto a kit's pad, a sampler, an audio track's clip or a station of Bad Reception. Track %d is none of those", C.trk + 1);
        return;
    }
    if (C.sampling)
        sampling_leave();
    C.ov = OV_NONE, C.mixer = 0, C.mix_from = 0, C.trig_view = 0, C.pads_view = 0, C.tset = 0, C.loop_latch = 0, C.mapv = 0, C.mode = MODE_NOTE;
    memset(C.step, 0, sizeof C.step);
    C.grab = 1, C.toast_until = 0, C.pop = POP_NONE;
    say_view();
}
void grab_go(int place)
{
    const fd_track *k = T();
    if (C.grab_ask)
        return;
    if (k->type == TY_SAMPLER)
        place = 0;
    else if (k->type == TY_AUDIO) {                     /* a place of the track's sixteen that no clip plays, as a recording takes */
        int used = 0, i;
        for (i = 0; i < FD_NCA; i++)                    /* (the timeline's own clips play them too: 588) */
            if (k->clip[i].au)
                used |= 1 << (k->clip[i].au - 1);
        for (place = -1, i = 0; i < 16 && place < 0; i++)
            if (!(used >> i & 1))
                place = i;
        if (place < 0) {
            toast("NOT DONE", "");
            say("Every sound of that track is played by a clip: empty one first");
            return;
        }
    }
    C.grab_ask = 1 + place, C.grab_place = place, C.grab_t = C.trk, C.grab_bars = 1 << (C.set_grab & 3);
}
void grab_pad(int pad)
{
    if (T()->type == TY_KIT) {
        const int pitch = c_pad_pitch(C.trk, pad), kp = pitch - 36;
        if (pitch < 0 || kp < 0 || kp >= FD_NPAD)
            return;
        cmd(FC_PAD_SELECT, C.trk, -1, kp, 0, 0, 0);
        grab_go(kp);
    } else if (c_radio(C.trk))                          /* BAD RECEPTION: its column's station (808) */
        grab_go(C.rx_stn = (uint8_t)(pad % 8));
    else
        grab_go(0);
}
void grab_turn(int d)
{
    const int was = C.set_grab;
    C.set_grab = clampi(C.set_grab + d, 0, 3);
    if (was != C.set_grab)
        setup_say(ST_GRAB);
}
/* A sound put in a place of an audio track's sixteen, into its clip (docs/M0-AUDIT.md 588): as long as it is itself, at its own speed, as the page gives it (AUDIO_LAY).
 * The host reads a file after the command that names it, so it is asked again until it has */
static void snd_try(void)
{
    const char *const was = g_keep;
    int ok;
    g_keep = C.snd_said ? "GRAB" : "CLIP SOUND";
    ok = cmdq(FC_AUDIO_LAY, C.snd_t, C.snd_c, -1, 0, C.snd_place, 0, 0, 0, 0);
    g_keep = was;
    if (ok && R.result <= 0) {
        C.snd_next = C.now + 60;
        if ((int32_t)(C.now - C.snd_until) < 0)
            return;
        C.snd_on = 0;
        toast("NOT DONE", "");
        say("%s could not be read", C.snd_said ? "That sound" : C.snd_name);
        return;
    }
    C.snd_on = 0;
    if (!ok) {
        refused();
        return;
    }
    if (!C.snd_said) {
        const int n = P.t[C.snd_t].clip[C.snd_c].len;
        msg("LOADED", C.snd_name);
        if (n % 16 == 0) say("Loaded %s into clip %d, %d bar%s", C.snd_name, C.snd_c + 1, n / 16, n == 16 ? "" : "s");
        else say("Loaded %s into clip %d, %d step%s", C.snd_name, C.snd_c + 1, n, n == 1 ? "" : "s");
    }
}
void c_snd_lay(int t, int c, int place, const char *name)
{
    C.snd_on = 1, C.snd_t = t, C.snd_c = c, C.snd_place = place, C.snd_said = !name, C.snd_until = C.now + 15000;
    snprintf(C.snd_name, sizeof C.snd_name, "%s", name ? name : "");
    snd_try();
}
void snd_tick(void)
{
    if (C.snd_on && (int32_t)(C.now - C.snd_next) >= 0)
        snd_try();
}
void c_grab_done(int ok, int bars, const char *err)
{
    const int t = C.grab_t & (FD_NT - 1);
    const fd_track *k = &P.t[t];
    char b[12];
    if (!ok) {
        toast("NOT DONE", "");
        say("%s", err && err[0] ? err : "That could not be grabbed");
        return;
    }
    C.grab = 0;
    snprintf(b, sizeof b, "%d BAR%s", bars, bars == 1 ? "" : "S");
    if (k->type == TY_AUDIO)
        c_snd_lay(t, k->clip_sel, C.grab_place, 0);
    toast("GRABBED", b);
    if (k->type == TY_KIT) say("The last %d bar%s on pad %d", bars, bars == 1 ? " is" : "s are", C.grab_place + 1);
    else if (k->type == TY_AUDIO) say("The last %d bar%s in clip %d", bars, bars == 1 ? " is" : "s are", k->clip_sel + 1);
    else if (c_radio(t)) say("Station %d keeps what was just heard, %d bar%s", C.grab_place + 1, bars, bars == 1 ? "" : "s");
    else say("The last %d bar%s the sampler's sound", bars, bars == 1 ? " is" : "s are");
}

int c_route_text(const fd_target *g, char *num, char *sp)
{
    if (g->track < 0 || g->track >= FD_NT)              /* a strip's macro (FD_NT + s, 248): no track's to read (258) */
        return 0;
    const fd_track *k = &P.t[g->track];
    const int notes = g->p->id == RT_NOTES;
    const unsigned m = (notes ? k->evs : k->outs) & ~(1u << g->track) & 0xffu, mst = !notes && (!k->nomst || !m);
    char n[16] = "", s[64] = "";
    int u, many = (int)mst, i = 0;
    if (g->dv != DV_ROUTE || (g->p->id != RT_OUT && !notes))
        return 0;
    for (u = 0; u < FD_NT; u++)
        many += (int)(m >> u & 1);
    if (many < 2)                                       /* one place: its name, as the knob's list has it */
        return 0;
    if (mst)
        snprintf(n, sizeof n, "M"), snprintf(s, sizeof s, "the master and track%s", many > 2 ? "s" : "");
    else
        snprintf(s, sizeof s, "tracks");
    for (u = 0; u < FD_NT; u++)
        if (m >> u & 1) {
            const size_t ln = strlen(n), ls = strlen(s);
            i++;
            snprintf(n + ln, sizeof n - ln, "%s%d", ln ? "+" : "", u + 1);
            snprintf(s + ls, sizeof s - ls, "%s%d", i == 1 ? " " : i == many - (int)mst ? " and " : ", ", u + 1);
        }
    snprintf(num, 16, "%s", n), snprintf(sp, 64, "%s: %s", g->p->name, s);
    return 1;
}

int c_tone_pair(const fd_target *g, char *num, char *sp)
{
    if (g->track < 0 || g->track >= FD_NT)              /* a strip's macro (FD_NT + s, 248): no track's to read (258) */
        return 0;
    const fd_track *k = &P.t[g->track];
    const fd_param *q;
    char u[8], n1[16], n2[16], s1[64];
    if (g->trig || g->dv != DV_SOUND || g->p->id != TN_RB1 || k->type != TY_SYNTH || k->engine != EN_TONE || !(q = dev_param(g->d, TN_RB2)))
        return 0;
    par_text(g->p, k->synth[TN_RB1], n1, u, s1), par_text(q, k->synth[TN_RB2], n2, u, s1);
    snprintf(num, 16, "%.7s %.7s", n2, n1), snprintf(sp, 64, "Ratio B, B 2 %s, B 1 %s", n2, n1);    /* B2 first, as FIZZ and the Digitone show the pair: it is the one that steps first */
    return 1;
}

/* a value's label on the screen: its own, but SCOPE's in a kind that gives it a meaning of its own: its SHAPE in FEVER
 * DREAM is its SCENE (docs/M0-AUDIT.md 166), and so on, by the engine's table (devices.c fd_sc_label: docs/mockups/fx/NOTES.md) */
const char *c_par_label(const fd_target *g)
{
    const int s = DV_INS_SLOT(g->dv);
    const char *w;
    if (s >= 0 && g->track >= 0 && g->track < FD_NT && P.t[g->track].ins[s] == IN_SCOPE && (w = fd_sc_label((int)lroundf(P.t[g->track].insp[s][SC_KIND]), g->p->id)))
        return w;
    return g->p->label;
}
/* a value of a REVERB whose MODE is CLASSIC, on a track or on a strip */
int c_verb_classic(const fd_target *g)
{
    return !g->trig && g->d == dev_insert(IN_REVERB) && (int)lroundf(dev_get(g->track >= 0 && g->track < FD_NT ? g->track : 0, g->dv, RVB_MODE)) == RVM_CLASSIC;
}
/* EVIL GENIUS: a chord on a pitch moves by whole octaves, so its DEPTH is worded as the RANGE it is ("UP 2", docs/DEVICES-PLAN.md 5.5) */
int c_ev_range(const fd_target *g, float v, char *num, char *sp)
{
    if (g->p->id == RVB_DECAY && c_verb_classic(g)) {   /* REVERB's CLASSIC has no seconds to show: DECAY as it was worded, a percent (780) */
        snprintf(num, 16, "%.0f%%", (double)v * 100), snprintf(sp, 64, "Reverb Decay: %.0f%%", (double)v * 100);
        return 1;
    }
    if (g->track < 0 || g->track >= FD_NT)              /* a strip's macro (FD_NT + s, 248): no track's to read (258) */
        return 0;
    const fd_track *k = &P.t[g->track];
    int j, r;
    if (g->dv == DV_SOUND && k->type == TY_SYNTH && k->engine == EN_QUARTET && g->p->id == QT_DTIME && k->synth[QT_DSYNC] >= 0.5f) {
        snprintf(num, 16, "%s", qt_div_name(v, 0)), snprintf(sp, 64, "Delay Time: %s", qt_div_name(v, 1));   /* (QUARTET's TIME with SYNC: a part of a beat, review D5) */
        return 1;
    }
    if (DV_INS_SLOT(g->dv) >= 0 && k->ins[DV_INS_SLOT(g->dv)] == IN_SCOPE && g->p->id == SC_TIME && k->insp[DV_INS_SLOT(g->dv)][SC_SYNC] >= 0.5f) {
        snprintf(num, 16, "%s", qt_div_name(v, 0)), snprintf(sp, 64, "Time: %s", qt_div_name(v, 1));     /* SCOPE's TIME with SYNC: a part of a beat (10.12) */
        return 1;
    }
    if (DV_INS_SLOT(g->dv) >= 0 && k->ins[DV_INS_SLOT(g->dv)] == IN_SCOPE && g->p->id == SC_SHAPE) {     /* SCOPE's SHAPE: the kind's own three words (10.11) */
        const int kind = (int)lroundf(k->insp[DV_INS_SLOT(g->dv)][SC_KIND]), i = (int)lroundf(v);
        const char *w = fd_sc_shape(kind, i);
        snprintf(num, 16, "%s", w), snprintf(sp, 64, "%s: %s", kind == SC_FEVER ? "Scene" : kind == SC_LIGHT ? "Light" : kind == SC_ZOE ? "Loop" : "Shape", w);      /* (FEVER DREAM's SHAPE is its SCENE: docs/M0-AUDIT.md 166; LIGHTHOUSE's its LIGHT: 169) */
        return 1;
    }
    if (DV_INS_SLOT(g->dv) >= 0 && k->ins[DV_INS_SLOT(g->dv)] == IN_SCOPE && g->p->id == SC_ART && (int)lroundf(k->insp[DV_INS_SLOT(g->dv)][SC_KIND]) == SC_LIGHT) {
        const char *w = fd_sc_art(SC_LIGHT, (int)lroundf(v));      /* LIGHTHOUSE's ART is its FILM (169) */
        snprintf(num, 16, "%s", w), snprintf(sp, 64, "Film: %s", w);
        return 1;
    }
    if (DV_INS_SLOT(g->dv) >= 0 && k->ins[DV_INS_SLOT(g->dv)] == IN_SCOPE && (int)lroundf(k->insp[DV_INS_SLOT(g->dv)][SC_KIND]) == SC_ZOE) {      /* ZOETROPE's own words (170) */
        static const char *const RN[5] = { "1/4X", "1/2X", "1X", "2X", "4X" }, *const RS[5] = { "a quarter", "half", "normal", "double", "4 times" };
        if (g->p->id == SC_ART) {
            const char *w = fd_sc_art(SC_ZOE, (int)lroundf(v));
            snprintf(num, 16, "%s", w), snprintf(sp, 64, "Cut: %s", w);
            return 1;
        }
        if (g->p->id == SC_PAL) {
            const char *w = fd_sc_pal(SC_ZOE, (int)lroundf(v));
            snprintf(num, 16, "%s", w), snprintf(sp, 64, "Palette: %s", w);
            return 1;
        }
        if (g->p->id == SC_TRIG) {
            const int i = (int)lroundf(v);
            snprintf(num, 16, "%s", FD_ZOEHIT[i < 0 ? 0 : i > 3 ? 3 : i]), snprintf(sp, 64, "Hits: %s", num);
            return 1;
        }
        if (g->p->id == SC_GAIN) {
            snprintf(num, 16, "%dX", 1 << fd_zoe_pixel(v)), snprintf(sp, 64, "Pixel: size %d", 1 << fd_zoe_pixel(v));
            return 1;
        }
        if (g->p->id == SC_CHAN) {
            const int n = fd_zoe_morph(v);
            snprintf(num, 16, n > 1 ? "%d BARS" : "%d BAR", n), snprintf(sp, 64, n > 1 ? "Morph: %d bars" : "Morph: %d bar", n);
            return 1;
        }
        if (g->p->id == SC_SPEED) {
            snprintf(num, 16, "%s", RN[fd_zoe_rate(v)]), snprintf(sp, 64, "Speed: %s", RS[fd_zoe_rate(v)]);
            return 1;
        }
        if (g->p->id == SC_EVOLVE) {
            const int n = fd_zoe_every(v);
            if (!n) snprintf(num, 16, "OFF"), snprintf(sp, 64, "Evolve: Off");
            else snprintf(num, 16, n > 1 ? "%d BARS" : "%d BAR", n), snprintf(sp, 64, n > 1 ? "Evolve: every %d bars" : "Evolve: every bar", n);
            return 1;
        }
    }
    if (!g->trig && g->dv == DV_SOUND && c_brackish(g->track) && g->p->id == BK_SPEED) {     /* BRACKISH's SPEED: how long one movement of its MOTION takes, a held step's own where that locks one (760) */
        bk_length((int)lroundf(c_bk_val(g->track, BK_MOTION)), (int)lroundf(v), num, 16);
        snprintf(sp, 64, "Speed: %s", num);
        for (j = 7; sp[j]; j++) sp[j] = (char)tolower((unsigned char)sp[j]);
        return 1;
    }
    if (g->dv != DV_SOUND || k->type != TY_SYNTH || k->engine != EN_EVIL || g->p->id < EV_PAL0 || g->p->id >= EV_OSC0 || (g->p->id - EV_PAL0) % EVP_N != EVP_DEPTH)
        return 0;
    j = (g->p->id - EV_PAL0) / EVP_N;
    if ((int)lroundf(k->synth[EV_PAL(j, EVP_WAVE)]) < EVW_OCT || !ev_to_pitch((int)lroundf(k->synth[EV_PAL(j, EVP_TO)])))
        return 0;
    r = ev_range(v * 2.0f - 1.0f);
    if (r)
        snprintf(num, 16, "%s %d", r > 0 ? "UP" : "DOWN", r < 0 ? -r : r), snprintf(sp, 64, "PAL %d Range: %s %d octave%s", j + 1, r > 0 ? "up" : "down", r < 0 ? -r : r, r == 1 || r == -1 ? "" : "s");
    else
        snprintf(num, 16, "OFF"), snprintf(sp, 64, "PAL %d Range: off", j + 1);
    return 1;
}

static float step_value(const fd_param *p, float cur, int d, int i)
{
    const int fine = c_shift();
    int div, n;
    if (p->kind == K_CONT)
        return clampf(cur + (float)d * (fine ? 0.0005f : 0.005f), 0, 1);
    div = p->kind == K_INT && p->unit != U_WAYS ? (p->max - p->min > 16 ? (fine ? 4 : 1) : 4) : 6;
    C.acc[i] += d;
    n = C.acc[i] / div;
    C.acc[i] -= n * div;
    if (p->unit == U_WAYS && p->max > 12) {             /* (BEND RANGE: 1 to 12, then 24, and none between: 793) */
        const int at = clampi((cur > 12 ? 13 : (int)cur) + n, 1, 13);
        return at > 12 ? p->max : (float)at;
    }
    return clampf(cur + (float)n, p->min, p->max);
}

void arp_edit(int what, int d);
void ev_own_edit(int what, int d);
/* EQ 8 on the Move (docs/DEVICES-PLAN.md 10.7): its first page is the chosen band, BAND, ON, TYPE, FREQ, GAIN, Q, then
 * SCALE and OUT; the band's FREQ and GAIN are values in the first set (macros reach them), numbers of its block in the
 * second. Each turn said as "Band 3, bell, 2.4 kilohertz, plus 3 dB" */
int c_sx_e8(void);
/* EQ 8's first page in front, a track's or a strip's: *t the track (or FD_PT_STRIP), *sl the slot (or place); 0 none (232) */
int e8_here(int *t, int *sl)
{
    const int x = c_sx_e8();
    if (x >= 0)
        return *t = FD_PT_STRIP(x >> 4), *sl = x & 15, 1;
    *t = C.trk, *sl = c_e8(C.trk);
    return *sl >= 0;
}
int c_e8(int t)                                         /* the effect's slot when EQ 8's first page is in front, else -1 */
{
    const int sl = DV_INS_SLOT(C.dev[t]);
    if (C.ov || !C.indev[t] || sl < 0 || P.t[t].ins[sl] != IN_EQ8 || C.mode != MODE_NOTE || C.mixer || C.tset || C.trig_view || C.pads_view)
        return -1;
    return C.page[t][C.dev[t]] == 0 ? sl : -1;
}
/* PULSE GATE's page (docs/mockups/fx/NOTES.md): its PATTERN is on the step buttons, lit where a step lets the sound
 * through. A quick click opens or shuts that step, at its release; a hold is the clip's step, as anywhere (its locks
 * by the knobs), and Shift, Copy, Delete and pads held do what they do elsewhere */
int c_pgate(int t)
{
    const int sl = DV_INS_SLOT(C.dev[t]);
    if (LO_STRIP() || C.ov || !C.indev[t] || sl < 0 || P.t[t].ins[sl] != IN_GATE || C.mode != MODE_NOTE || C.mixer || C.tset || C.trig_view || C.pads_view || c_loop_mode())
        return -1;
    return sl;
}
/* STUTTER's page (docs/mockups/fx/NOTES.md, the owner's answer): a pad held catches the sound and loops it, letting go
 * lets the sound back; with LATCH on, a press turns HOLD on or off and letting go does nothing. Any of the 32 pads,
 * and while the page is in front they play no notes; elsewhere the pads are as they always are. A pad's release is
 * STUTTER's if its press was, wherever the Move has gone since */
int c_stut(int t)
{
    const int sl = DV_INS_SLOT(C.dev[t]);
    if (LO_STRIP() || C.ov || !C.indev[t] || sl < 0 || P.t[t].ins[sl] != IN_STUTTER || C.mode != MODE_NOTE || C.mixer || C.tset || C.trig_view || C.pads_view || c_loop_mode() || C.grab || C.sampling)
        return -1;
    return sl;
}
static uint32_t g_stut_pads;                            /* the pads held down on STUTTER's page */
static struct { int8_t t; uint32_t id; } g_stut_of[32];     /* .. and whose each is: a track and the STUTTER's own id, so that it is
                                                         * found where it is when the pad is let go (moved; another pad on another
                                                         * STUTTER meanwhile), and nothing is when it is gone */
static void stut_set(int t, int sl, int on)
{
    param(t, DV_OF_SLOT(sl), 0, on ? 1.0f : 0.0f, -1);
    toast("STUTTER", on ? "ON" : "OFF");
    say("Stutter %s", on ? "on" : "off");
}
void stut_pad(int t, int sl, int pad)
{
    const int on = P.t[t].insp[sl][0] > 0.5f, latch = P.t[t].insp[sl][1] > 0.5f;
    g_stut_pads |= 1u << (pad & 31);
    g_stut_of[pad & 31].t = (int8_t)t, g_stut_of[pad & 31].id = P.t[t].id_ins[sl];
    if (latch)
        stut_set(t, sl, !on);
    else if (!on)
        stut_set(t, sl, 1);
}
int stut_pad_up(int pad)                         /* 1: the pad was STUTTER's */
{
    const uint32_t b = 1u << (pad & 31);
    const int t = g_stut_of[pad & 31].t;
    const uint32_t id = g_stut_of[pad & 31].id;
    int i, sl;
    if (!(g_stut_pads & b))
        return 0;
    g_stut_pads &= ~b;
    for (i = 0; i < 32; i++)
        if ((g_stut_pads >> i & 1u) && g_stut_of[i].t == t && g_stut_of[i].id == id)
            return 1;                                   /* another pad still holds the same one */
    for (sl = 0; sl < FD_NINS && id; sl++)
        if (P.t[t].id_ins[sl] == id && P.t[t].ins[sl] == IN_STUTTER) {
            if (P.t[t].insp[sl][1] <= 0.5f && P.t[t].insp[sl][0] > 0.5f)
                stut_set(t, sl, 0);                    /* the last pad on it let go, without LATCH: the sound comes back */
            break;
        }
    return 1;
}
int c_stut_held(int pad) { return (g_stut_pads >> (pad & 31)) & 1u; }
void note_step_down(int i);
/* a step pressed on PULSE GATE's page where no clip's step is under it (an audio track, a dead step): only the
 * pattern's, so it is kept here and not as C.step's press, which c_held_steps would count as a held clip step (a
 * knob turned during it would go to a lock nobody can have). When it went down; 0: not down */
uint32_t g_pg_dn[16];
void pg_step_down(int i)
{
    const int t = C.trk;
    if (P.t[t].type == TY_AUDIO || c_step_dead(t, c_clip(), C.spage[t] * 16 + i)) {     /* (no clip's step under it: only the pattern's) */
        if (!C.copy.down && !C.del.down)
            g_pg_dn[i] = C.now ? C.now : 1;
        return;
    }
    note_step_down(i);
}
void pg_step_up(int i)
{
    const int t = C.trk, sl = c_pgate(t);
    btn *b = &C.step[i];
    const int own = g_pg_dn[i] && C.now - g_pg_dn[i] < FD_HOLD_MS;     /* the pattern's own press, let go inside the window */
    g_pg_dn[i] = 0;
    if (((b->down && !b->used && !b->held) || own) && sl >= 0) {   /* a quick click: that step opened or shut */
        const int pat = ((int)lroundf(P.t[t].insp[sl][6]) & 0xFFFF) ^ (1 << i), open = pat >> i & 1;
        char w[12];
        keep("PATTERN");
        param(t, DV_OF_SLOT(sl), 6, (float)pat, -1);
        g_keep = 0;
        snprintf(w, sizeof w, "STEP %d", i + 1);
        toast(w, open ? "OPEN" : "SHUT");
        say("Step %d %s", i + 1, open ? "open" : "shut");
    }
    b->down = b->held = b->used = 0;
}
static const char *const E8_KNOB[8] = { "BAND", "ON", "TYPE", "FREQ", "GAIN", "Q", "SCALE", "OUT" };
/* EQ 8 on a track (t 0..7, sl its slot) or on a strip's place (t FD_PT_STRIP(s), sl the place: docs/M0-AUDIT.md 232) */
static int16_t *e8B(int t, int sl) { return t >= FD_PT_STRIP(0) ? m_sx_blob(&P, t - FD_PT_STRIP(0), sl) : P.t[t].iblob[sl]; }
static float *e8V(int t, int sl) { return t >= FD_PT_STRIP(0) ? m_sx_vals(&P, t - FD_PT_STRIP(0), sl) : P.t[t].insp[sl]; }
static int e8DV(int t, int sl) { return t >= FD_PT_STRIP(0) ? m_sx_dv(&P, t - FD_PT_STRIP(0), sl) : DV_OF_SLOT(sl); }
static void e8_band_of(int t, int sl, int *b, float *f, float *g)
{
    const int16_t *B = e8B(t, sl);
    const int set = B[E8_MODE] && B[E8_EDIT] ? 1 : 0, k = B[E8_BAND] & 7;
    *b = set * 8 + k;
    *f = set ? 20.0f * powf(2.0f, (float)B[E8_B(*b, E8_FREQ)] / 1200.0f) : 20.0f * powf(1000.0f, e8V(t, sl)[k]);
    *g = set ? (float)B[E8_B(*b, E8_GAIN)] / 100.0f : -15.0f + 30.0f * e8V(t, sl)[8 + k];
}
void c_e8_text(int t, int sl, int i, char *num, int nn, char *unit, int nu, char *sp, int ns)    /* knob i of the band page, as the card and the voice have it */
{
    const int16_t *B = e8B(t, sl);
    int b;
    float f, g;
    char fs[24];
    e8_band_of(t, sl, &b, &f, &g);
    const int ty = B[E8_B(b, E8_TYPE)] < 0 || B[E8_B(b, E8_TYPE)] >= E8T_N ? E8T_BELL : B[E8_B(b, E8_TYPE)];
    unit[0] = 0;
    if (f >= 1000) snprintf(fs, sizeof fs, "%.1f kilohertz", (double)(f / 1000)); else snprintf(fs, sizeof fs, "%.0f hertz", (double)f);
    switch (i) {
    case 0: snprintf(num, (size_t)nn, "%d", (b & 7) + 1); break;
    case 1: snprintf(num, (size_t)nn, "%s", B[E8_B(b, E8_ON)] ? "ON" : "OFF"); break;
    case 2: snprintf(num, (size_t)nn, "%s", FD_E8_TYPE[ty]); break;
    case 3: if (f >= 1000) snprintf(num, (size_t)nn, "%.1f", (double)(f / 1000)), snprintf(unit, (size_t)nu, "KHZ"); else snprintf(num, (size_t)nn, "%.0f", (double)f), snprintf(unit, (size_t)nu, "HZ"); break;
    case 4: snprintf(num, (size_t)nn, "%+.1f", (double)g), snprintf(unit, (size_t)nu, "DB"); break;
    case 5: snprintf(num, (size_t)nn, "%.2f", (double)B[E8_B(b, E8_Q)] / 100.0); break;
    case 6: snprintf(num, (size_t)nn, "%d", B[E8_SCALE]), snprintf(unit, (size_t)nu, "%%"); break;
    default: snprintf(num, (size_t)nn, "%+.1f", (double)B[E8_OUT] / 100.0), snprintf(unit, (size_t)nu, "DB"); break;
    }
    if (i == 6)
        snprintf(sp, (size_t)ns, "Scale %d percent", B[E8_SCALE]);
    else if (i == 7)
        snprintf(sp, (size_t)ns, "Out %+.1f dB", (double)B[E8_OUT] / 100.0);
    else if (i == 5)
        snprintf(sp, (size_t)ns, "Band %d, Q %.2f", (b & 7) + 1, (double)B[E8_B(b, E8_Q)] / 100.0);
    else {
        const int cut = ty <= E8T_LC48 || ty >= E8T_HC12 || ty == E8T_NOTCH;
        char tl[16];
        int j;
        snprintf(tl, sizeof tl, "%s", FD_E8_TYPE[ty]);
        for (j = 1; tl[j]; j++) tl[j] = (char)(tl[j] >= 'A' && tl[j] <= 'Z' ? tl[j] - 'A' + 'a' : tl[j]);
        tl[0] = (char)(tl[0] - 'A' + 'a');
        if (!B[E8_B(b, E8_ON)])
            snprintf(sp, (size_t)ns, "Band %d, %s, off", (b & 7) + 1, tl);
        else if (cut)
            snprintf(sp, (size_t)ns, "Band %d, %s, %s", (b & 7) + 1, tl, fs);
        else
            snprintf(sp, (size_t)ns, "Band %d, %s, %s, %s %.1f dB", (b & 7) + 1, tl, fs, g < 0 ? "minus" : "plus", (double)fabsf(g));
    }
}
void e8_card(int t, int sl, int i)
{
    char num[24], unit[8], sp[96];
    const int16_t *B = e8B(t, sl);
    int b;
    float f, g, u;
    c_e8_text(t, sl, i, num, sizeof num, unit, sizeof unit, sp, sizeof sp);
    e8_band_of(t, sl, &b, &f, &g);
    u = i == 0 ? (float)(b & 7) / 7 : i == 1 ? (float)(B[E8_B(b, E8_ON)] != 0) : i == 2 ? (float)B[E8_B(b, E8_TYPE)] / (E8T_N - 1) : i == 3 ? log10f(f / 20) / 3
      : i == 4 ? (g + 15) / 30 : i == 5 ? log10f((float)B[E8_B(b, E8_Q)] / 10) / log10f(180) : i == 6 ? (float)(B[E8_SCALE] + 200) / 400 : (float)(B[E8_OUT] + 1200) / 2400;
    pop_text(E8_KNOB[i], num, unit, clampf(u, 0, 1));      /* (its place along its way, under the number) */
    say("%s", sp);
}
static void e8_blob(int t, int sl, int a, int v) { cmdq(FC_DEV_BLOB, t >= FD_PT_STRIP(0) ? C.trk : t, -1, e8DV(t, sl), a, v, 0, 0, 0, 0); }
static void e8_knob(int i, int d)
{
    int t, sl;
    const int dv = (e8_here(&t, &sl), e8DV(t, sl)), tt = t >= FD_PT_STRIP(0) ? C.trk : t;
    const int16_t *B = e8B(t, sl);
    int b;
    float f, g;
    e8_band_of(t, sl, &b, &f, &g);
    if (i <= 2) {                                       /* stepped: one in six clicks */
        int n;
        C.acc[i] += d, n = C.acc[i] / 6, C.acc[i] -= n * 6;
        if (!n)
            return;
        if (i == 0) e8_blob(t, sl, E8_BAND, clampi((B[E8_BAND] & 7) + n, 0, 7));
        else if (i == 1) e8_blob(t, sl, E8_B(b, E8_ON), n > 0);
        else e8_blob(t, sl, E8_B(b, E8_TYPE), clampi(B[E8_B(b, E8_TYPE)] + n, 0, E8T_N - 1));
    } else if (i == 3) {
        if (b < 8) param(tt, dv, b, clampf(e8V(t, sl)[b] + (float)d * (c_shift() ? 0.0005f : 0.003f), 0, 1), -1);
        else e8_blob(t, sl, E8_B(b, E8_FREQ), clampi(B[E8_B(b, E8_FREQ)] + d * (c_shift() ? 3 : 20), 0, 11959));
    } else if (i == 4) {
        if (b < 8) param(tt, dv, 8 + b, clampf(e8V(t, sl)[8 + b] + (float)d * (c_shift() ? 0.001f : 0.005f), 0, 1), -1);
        else e8_blob(t, sl, E8_B(b, E8_GAIN), clampi(B[E8_B(b, E8_GAIN)] + d * (c_shift() ? 3 : 15), -1500, 1500));
    } else if (i == 5)
    {
        const int was = B[E8_B(b, E8_Q)];
        int q = (int)lroundf((float)was * powf(2.0f, (float)d / (c_shift() ? 200.0f : 40.0f)));
        if (q == was) q = was + (d > 0 ? 1 : -1);       /* (never stuck: at least a hundredth a click) */
        e8_blob(t, sl, E8_B(b, E8_Q), clampi(q, 10, 1800));
    }
    else if (i == 6)
        e8_blob(t, sl, E8_SCALE, clampi(B[E8_SCALE] + d * (c_shift() ? 1 : 2), -200, 200));
    else
        e8_blob(t, sl, E8_OUT, clampi(B[E8_OUT] + d * (c_shift() ? 1 : 10), -1200, 1200));
    e8_card(t, sl, i);
}

static void enc_turned(int i, int d)
{
    fd_target g;
    char num[16], unit[8], sp[64];
    int hs[16], nh, k;
    float cur, nv;
    if (!C.ov && i < 8 && arr_knob(i, d))               /* the arranger's knobs (M0-AUDIT 620) */
        return;
    if (i < 8 && c_nb()) {                              /* BEND: the values of the step's notes, or of the notes to come (809) */
        nb_turn(i, d);
        return;
    }
    if (!C.ov && i < 2 && c_ev_own(C.trk) >= 0 && c_arp_held() >= 0) {     /* EVIL GENIUS's OWN, a step held: knob 1 its LENGTH, knob 2 its LOOP, one in three clicks */
        C.acc[i] += d;
        if (C.acc[i] / 3) {
            ev_own_edit(1 + i, C.acc[i] / 3);
            C.acc[i] -= C.acc[i] / 3 * 3;
        }
        return;
    }
    if (!C.ov && i == 0 && c_arp_front(C.trk) && c_arp_held() >= 0) {      /* an ARP's step held: knob 1 is its semitones, one in three clicks */
        C.acc[0] += d;
        if (C.acc[0] / 3) {
            arp_edit(1, C.acc[0] / 3);
            C.acc[0] -= C.acc[0] / 3 * 3;
        }
        return;
    }
    if (c_macs() && !C.ov && i < 8 && c_held_steps(0)) {        /* a macro has no locks: said, and nothing moves */
        use_held();
        say("Macros take no step locks");
        return;
    }
    if (e8_here(&(int){ 0 }, &(int){ 0 }) && !c_target(i, &g)) {     /* EQ 8's first page, a track's or a strip's (232): the chosen band */
        e8_knob(i, d);
        return;
    }
    if (C.ov == OV_NAME) {                              /* a name: knob 1 is the mark's letter, a letter in three clicks; knob 8 makes names up, one in six */
        int n;
        if (i != 0 && i != 7)
            return;
        C.acc[i] += d;
        n = C.acc[i] / (i ? 6 : 3);
        C.acc[i] -= n * (i ? 6 : 3);
        if (n && i == 0) name_letter(n);
        else if (n) name_made(n);
        return;
    }
    if (C.ov == OV_TOOLS) {                             /* the Tools belt: knob 1 is how much the tool in the middle does; the rest have no job */
        const int tool = c_tool_at(C.ov_sel);
        if (i == 0 && c_tool_has_amount(tool)) {
            char b[24];
            C.tool_amt[tool] = 1000 + clampi(C.tool_amt[tool] ? C.tool_amt[tool] - 1000 + d * (tool == TOOL_DENSITY ? 5 : 1) : TOOL_DEF[tool] + d * (tool == TOOL_DENSITY ? 5 : 1), TOOL_LO[tool], TOOL_HI[tool]);
            c_tool_text(tool, b, sizeof b);
            say("%s", b);
        }
        return;
    }
    if (c_trow_colour(C.ov_sel)) {                      /* the track's colour, as the project's below (549) */
        int n;
        if (i != 0)
            return;
        C.acc[0] += d;
        n = C.acc[0] / 6;
        C.acc[0] -= n * 6;
        if (n)
            trow_colour_turn(n, 0);
        return;
    }
    if (C.ov == OV_PMENU) {                             /* the project's colour, a colour in six clicks */
        int n;
        if (i != 0 || C.ov_sel != 8)
            return;
        C.acc[0] += d;
        n = C.acc[0] / 6;
        C.acc[0] -= n * 6;
        if (n && clampi((P.col & 15) + n, 0, 15) != (P.col & 15)) {
            cmd(FC_PROJECT_COLOUR, -1, -1, clampi((P.col & 15) + n, 0, 15), 0, 0, 0);
            ov_say();
        }
        return;
    }
    if (C.ov == OV_MACRO) {                             /* how many macros: two more or fewer in six clicks */
        int n;
        if (i != 0 || C.ov_sel != 1)
            return;
        C.acc[0] += d;
        n = C.acc[0] / 6;
        C.acc[0] -= n * 6;
        if (n)
            mac_count(T()->nmac + 2 * n);
        return;
    }
    if (C.ov == OV_PATCH) {                             /* knob 1 is the chosen cable's depth */
        const int k = C.ov_sel & (QT_NCABLE - 1);
        float nv;
        if (i != 0 || C.ov_edit || !pt_plugged(k))
            return;
        nv = clampf(T()->synth[QT_C0 + 3 * k + 2] + (float)d * (c_shift() ? 0.001f : 0.005f), 0, 1);
        if (param(C.trk, DV_SOUND, QT_C0 + 3 * k + 2, nv, -1))
            say("Cable %d, %d percent", k + 1, (int)lroundf((nv * 2 - 1) * 100));
        return;
    }
    if (C.ov == OV_MODMAP) {                            /* knob 1 is how far the chosen value follows the modulator; never to nothing, which Delete does */
        const fd_map *m;
        const int src = C.fx_at & (FD_NMOD - 1);
        float nv;
        char w[24], sp[64], num[12];
        if (i != 0 || !(m = mm_at(C.ov_sel)))
            return;
        nv = clampf(m->a + (float)d * (c_shift() ? 0.002f : 0.01f), -1, 1);
        if (fabsf(nv) < 0.01f)                          /* under one percent is no mapping at all (cmd.c, FC_MAP): it stops at one percent, and from there steps past nothing to the other side (review A5) */
            nv = fabsf(m->a) > 0.0105f ? (m->a > 0 ? 0.01f : -0.01f) : d > 0 ? 0.01f : -0.01f;
        if (nv == m->a || !cmd(FC_MAP, C.trk, -1, m->param, ML_MOD + 16 * src, (int)m->inst, nv))
            return;
        map_where(C.trk, m, w, sizeof w, sp, sizeof sp);
        snprintf(num, sizeof num, "%+d", (int)lroundf(nv * 100.0f));
        say("%s to %s, %d percent", mod_name(src), sp, (int)lroundf(nv * 100.0f));
        return;
    }
    if (C.ov == OV_FXOPT && i == 0 && C.ov_sel >= 9 && C.ov_sel < fxopt_n()) {     /* EQ 8's switch: knob 1 turns it, one in six clicks */
        int n;
        C.acc[0] += d, n = C.acc[0] / 6, C.acc[0] -= n * 6;
        if (n)
            e8sw_step(C.ov_sel, n);
        return;
    }
    if (C.ov == OV_ROUTE) {                             /* knob 1 is the chosen place: right on, left off, in six clicks */
        int n;
        if (i != 0)
            return;
        C.acc[0] += d;
        n = C.acc[0] / 6;
        C.acc[0] -= n * 6;
        if (n)
            rt_set(C.ov_sel, n > 0);
        return;
    }
    if (C.ov == OV_PADFN || C.ov == OV_SETUP || C.ov == OV_RECM) {     /* knob 1 is the chosen row's value, with no click: a level by ones, a choice a place in six clicks */
        int n;
        if (i != 0 || (C.ov == OV_SETUP && !setup_n(C.ov_sel)))
            return;
        if (C.ov == OV_PADFN && C.ov_sel == 1) {
            C.pf_level = clampi(C.pf_level + d, 1, 127);
            padfn_say(1);
            return;
        }
        C.acc[0] += d;
        n = C.acc[0] / 6;
        C.acc[0] -= n * 6;
        if (!n)
            return;
        if (C.ov == OV_SETUP) {
            setup_put(C.ov_sel, clampi(setup_get(C.ov_sel) + n, 0, setup_n(C.ov_sel) - 1));
            return;
        }
        if (C.ov == OV_RECM) {
            recm_put(C.ov_sel, clampi(recm_get(C.ov_sel) + n, 0, recm_n(C.ov_sel) - 1));
            return;
        }
        {
            const int was = C.ov_sel == 0 ? C.pf_fixed : C.ov_sel == 2 ? C.pf_curve : C.pf_sens, to = clampi(was + n, 0, C.ov_sel == 0 ? 1 : 2);
            if (to == was)
                return;
            if (C.ov_sel == 0) C.pf_fixed = (uint8_t)to;
            else if (C.ov_sel == 2) C.pf_curve = (uint8_t)to;
            else C.pf_sens = (uint8_t)to;
            padfn_say(C.ov_sel);
        }
        return;
    }
    if (c_map_here() && !C.ov && !c_held_steps(0)) {   /* the mapping view: the knob is how far its value follows the source (a return's mixer page too, 293) */
        map_turn(i, d);
        return;
    }
    if (!c_target(i, &g))
        return;
    nh = c_held_steps(hs);
    if (nh)
        use_held();
    if (!nh && c_tone_pair(&g, num, sp)) {              /* FM TONE's RATIO B: the pair steps as one, B2 first and B1 each time B2 comes round */
        const fd_track *tk = &P.t[g.track];
        const int nb = (int)g.p->max + 1, b1 = (int)lroundf(tk->synth[TN_RB1]), b2 = (int)lroundf(tk->synth[TN_RB2]), was = b1 * nb + b2;
        int n, to;
        C.acc[i] += d;
        n = C.acc[i] / 4;
        C.acc[i] -= n * 4;
        to = clampi(was + n, 0, nb * nb - 1);
        C.pop = POP_ENC, C.pop_enc = i, C.pop_until = C.now + 1000u, C.pop_turn_until = C.now + 900u;
        if (to == was)
            return;
        if ((to % nb != b2 && !param(g.track, g.dv, TN_RB2, (float)(to % nb), -1)) || (to / nb != b1 && !param(g.track, g.dv, TN_RB1, (float)(to / nb), -1))) {
            refused();
            return;
        }
        c_tone_pair(&g, num, sp);
        say("%s", sp);
        return;
    }
    if (g.dv == DV_PADS && c_idle(&g, 0)) {             /* PAD BEND where nothing bends: its card says why, and nothing moves (793) */
        C.pop = POP_ENC, C.pop_enc = i, C.pop_until = C.now + 1000u, C.pop_turn_until = C.now + 900u;
        return;
    }
    cur = c_target_get(&g);
    nv = step_value(g.p, cur, d, i);
    if (g.dv == DV_STRIP && g.p->id == KP + PS_ENTRY && nv > (float)m_insert_n(&P.t[g.track])) {   /* no further than past the last effect there is */
        nv = (float)m_insert_n(&P.t[g.track]);
        say(nv > 0 ? "That is past the last effect" : "The track has no effects to join after");
    }
    C.pop = POP_ENC, C.pop_enc = i, C.pop_until = C.now + 1000u, C.pop_turn_until = C.now + 900u;
    if (nv == cur)
        return;
    if (nh) {
        keep_once(g.trig ? "STEP VALUE" : "LOCK");
        for (k = 0; k < nh; k++) {
            if (g.trig) trig_set(hs[k], g.p->id, (int)lroundf(nv));
            else if (c_lo() >= FD_NT) {                 /* a strip's device: locked on the strip's own clip, by its id, as a pasted lock is (257) */
                if (!cmdq(FC_PARAM_SET, c_lo(), c_lo_sel(c_lo()), -1, g.p->id, hs[k], (int)sx_inst(c_lo() - FD_NT, g.dv), nv, 0, 0)) {
                    if (fd_cmd_rec_busy(&R)) {          /* (its clip being recorded into: said, at most once a second, and the turn stops: 465, 470) */
                        refused();
                        return;
                    }
                    if (R.code == FD_E_HELD_BY_MACRO) refused();
                    else msg("NO ROOM", "FOR LOCKS");
                } else if (g_keep) {                    /* (one step of undo for the turn, as param keeps a track's) */
                    if (g_keep_once)
                        C.edit_open = 1;
                    g_keep = 0;
                }
            } else if (g.dv == DV_STRIP ? !cmdq(FC_PARAM_SET, g.track, c_lo_sel(g.track), -1, g.p->id - KP, hs[k], (int)P.t[g.track].slot[P.t[g.track].pad_sel & (FD_NPAD - 1)].sid, nv, 0, 0)
                     : !param(g.track, g.dv, g.p->id, nv, hs[k])) {
                if (fd_cmd_rec_busy(&R)) {              /* (its clip being recorded into: said, at most once a second, and the turn stops: 465, 470) */
                    refused();
                    return;
                }
                if (R.code == FD_E_HELD_BY_MACRO) refused();
                else msg("NO ROOM", "FOR LOCKS");
            }
        }
    } else if (DV_SSEQ_S(g.dv) >= 0) {                 /* a strip's SEQ, no step held: its clip's values; a step's values want a step (257) */
        if (g.p->id < CL_SPEED) {
            say("Hold a step to set its %s", g.p->name);
            return;
        }
        keep_once("CLIP VALUE");
        if (!param(c_lo(), DV_SEQ, g.p->id, nv, -1)) {
            refused();
            return;
        }
    } else if (g.dv == DV_ROUTE) {
        /* A route. The knob steps over what the engine would refuse (the track itself, a loop, the wrong kind) to the
         * next thing it would take, and says why only when there is nothing further that way. Letting the input in
         * beside the Move's own speaker is warned of first, as in Sampling Mode: the next turn within four seconds does it */
        const int t = g.track, dir = nv > cur ? 1 : -1;
        const char *why = 0;
        int v, a = 0, b = 0, make = 0, done = 0;
        float n = 0;
        if (g.p->id == RT_FROM || g.p->id == RT_MON) {  /* where its input comes from, and when it is heard: one command for both */
            const int from = g.p->id == RT_FROM;
            v = (int)lroundf(nv);
            if (from && v == AF_TRACK + t)              /* (not itself: the next one that way) */
                v += dir;
            if (v < g.p->min || v > g.p->max)
                return;
            const int au = P.t[t].type == TY_AUDIO, was = (int)lroundf(cur), hears = v == MON_IN || (au && v == MON_AUTO), heard = was == MON_IN || (au && was == MON_AUTO);
            if (!from && hears && !heard && P.t[t].afrom <= 2 && rc_jack(0) == 0 && rc_jack(1) != 1 && C.now >= C.howl_until) {      /* (a track with notes lets its input in only at IN) */
                C.howl_until = C.now + 4000u;
                toast("HOWL RISK", "TURN AGAIN");
                say("The Move's own speaker is playing beside its microphone, and hearing the input can howl. Turn the volume down or plug headphones in. Turn again to hear it anyway");
                return;
            }
            if (!cmd(FC_AUDIO_FROM, t, -1, from ? v : -1, from ? -1 : v, 0, 0)) {
                refused();
                return;
            }
            C.toast_until = 0, C.howl_until = 0;
            nv = (float)v;
        } else {
        for (v = (int)lroundf(nv); v >= g.p->min && v <= g.p->max; v += dir) {
            route_ports(t, g.p->id, v, &a, &b, &make, &n);
            if (!(why = m_route_why(&P, a, b)))
                break;
        }
        if (why) {
            toast("NOT DONE", "");
            say("%s", why);
            return;
        }
        if (g.p->id == RT_IN && v > 0 && cur == 0 && rc_jack(0) == 0 && rc_jack(1) != 1 && C.now >= C.howl_until) {
            C.howl_until = C.now + 4000u;
            toast("HOWL RISK", "TURN AGAIN");
            say("The Move's own speaker is playing beside its microphone, and hearing the input can howl. Turn the volume down or plug headphones in. Turn again to hear it anyway");
            return;
        }
        done = cmd(FC_ROUTE, -1, -1, a, b, make, n);
        if (!done)
            return;
        while (g.p->id == RT_NOTES && !v && P.t[t].evs && cmd(FC_ROUTE, -1, -1, a, 4 * (m_route_first(P.t[t].evs) - 1) + PT_EV_IN, 0, 0))
            ;                                           /* OFF: its notes go to none of the tracks a page sent them to either (docs/M0-AUDIT.md 136) */
        nv = (float)v;
        C.toast_until = 0;                              /* (the warning, if it was up, has been answered) */
        if (g.p->id == RT_IN)
            C.howl_until = 0;
        }
    } else if (g.dv == DV_ZONE) {                       /* the chosen zone's number, or its group's: a step of undo for each turn begun */
        const fd_track *k = &P.t[g.track];
        const int grp = g.p->id >= ZPG;
        const float rv = g.p->id == ZP + ZF_PAN ? nv * 2 - 1 : g.p->id == ZPG + ZG_RFADE ? nv * 10 : nv;
        if (!k->nzone) {
            toast("NO ZONES", "");
            say("There are no zones yet: press the front to add a sound");
            return;
        }
        keep_once("ZONE");
        if (!clipx(FC_ZONE, g.track, -1, grp ? 3 : 0, grp ? (int)k->zone[k->zsel][ZF_GRP] : k->zsel, grp ? g.p->id - ZPG : g.p->id - ZP, rv))
            return;
    } else if (g.dv == DV_SHAPE) {                      /* the chord's shape: kept for this chord in this tuning and capo, as the page keeps it */
        if (!shape_set(g.track, g.p->id, (int)lroundf(nv)))
            return;
    } else if (g.dv == DV_CRP) {                        /* CHORALROOT's perform numbers, in its data as the page writes them: a step of undo for the turn */
        const int s = crp_slot(g.p->id), i = (g.p->id - CRB) % 8;
        keep_once("CHORALROOT");
        if (!cmdq(FC_DEV_BLOB, g.track, -1, DV_MFX1 + s, 2 + i, (int)lroundf(nv), 0, 0, 0, 0)) {
            refused();
            return;
        }
        g_keep = 0;
    } else if (g.dv == DV_MACRO) {                      /* one of the kit's macros: every value it holds moves with it. The one turned last is the one a mapping is made to */
        if (!cmd(FC_MACRO, g.track, -1, g.p->id, 0, 0, nv))
            return;
        C.map_src[ML_MAC] = g.p->id;
    } else if (g.dv == DV_STRIP) {                      /* the chosen pad's routing: named by its own id, as a page names it */
        if (!cmdq(FC_PARAM_SET, g.track, -1, -1, g.p->id - KP, -1, (int)P.t[g.track].slot[P.t[g.track].pad_sel & (FD_NPAD - 1)].sid, nv, 0, 0)) {
            refused();
            return;
        }
    } else if (g.d == dev_tumble()) {                   /* the sequencer's own: named by the device, as a page names it */
        if (!cmdq(FC_PARAM_SET, g.track, -1, -1, g.p->id, -1, (int)P.t[g.track].id_seq, nv, 0, 0)) {
            refused();
            return;
        }
    } else if (g.dv == DV_SEQ && g.p->id >= LN_LEN) {   /* a lane's: the first choice is "as the clip has it" */
        const int pad = P.t[g.track].pad_sel & (FD_NLANE - 1), v = (int)lroundf(nv);
        keep_once("LANE");
        clip(FC_LANE_SET, pad, g.p->id - LN_LEN, g.p->id == LN_LEN ? v : v - 1, 0);
    } else {
        const int evd = g.dv == DV_SOUND && P.t[g.track].type == TY_SYNTH && P.t[g.track].engine == EN_EVIL && g.p->id >= EV_PAL0 && g.p->id < EV_OSC0
                        && (g.p->id - EV_PAL0) % EVP_N == EVP_WAVE ? EV_PAL((g.p->id - EV_PAL0) / EVP_N, EVP_DEPTH) : -1;
        const float dwas = evd >= 0 ? P.t[g.track].synth[evd] : 0;
        const int sx = DV_RET_BUS(g.dv) >= 0 ? DV_RET_BUS(g.dv) : DV_SFX_S(g.dv) >= 0 ? DV_SFX_S(g.dv) : DV_SMIX_S(g.dv) >= 0 ? DV_SMIX_S(g.dv) : DV_SMOD_S(g.dv);
        if (g.dv == DV_SEQ && g.p->id >= CL_SPEED)
            keep_once("CLIP VALUE");
        if (g.dv == DV_SOUND && P.t[g.track & (FD_NT - 1)].type == TY_AUDIO)
            keep_once("LOOP");                          /* (the clip's own value, a step of undo a turn: 589) */
        if (sx >= 0 && DV_SMOD_S(g.dv) < 0 && Q.rec && Q.playing && Q.sx[sx].clip == (int)P.ssel[sx] && Q.sxcur[sx] >= 0) {     /* a strip's value with Record on and its clip playing: a lock on the step that plays, in the strip's clip (34 E) */
            keep_once("LOCK");
            if (!cmdq(FC_SLOCK, -1, -1, g.dv, sx, -1, g.p->id, nv, 0, 0)) {
                refused();
                return;
            }
            par_text(g.p, nv, num, unit, sp);
            say("Recording lock, %s", sp);
            return;
        }
        if (!param(g.track, g.dv, g.p->id, nv, sx >= 0 ? -2 : -1)) {     /* (a strip's value never records into the track's clip: 257) */
            refused();
            return;
        }
        if (evd >= 0 && P.t[g.track].synth[evd] != dwas) {     /* EVIL's OWN chosen: the shape drawn in and DEPTH set to 100 %, or OWN left and DEPTH back: said (review F7) */
            char dn[16], du[8], ds[64];
            par_text(g.p, nv, num, unit, sp);
            par_text(dev_param(g.d, evd), P.t[g.track].synth[evd], dn, du, ds);
            toast("DEPTH", dn);
            say("%s. %s, %s", sp, ds, (int)lroundf(nv) == EVW_OWN ? "the shape drawn in to bend" : "as it was");
            return;
        }
    }
    par_text(g.p, nv, num, unit, sp);
    if (c_ev_range(&g, nv, num, sp))
        unit[0] = 0;
    if (nh && !g.trig && g.dv == DV_SOUND && ((c_brackish(g.track) && g.p->id == BK_ONHIT) || (c_radio(g.track) && g.p->id == RX_ONHIT))) {      /* what the steps held do as they play (760, 808) */
        char w[80];
        c_bk_step_say(hs[0], nh, nv, w, sizeof w);
        say("%s", w);
    } else if (!nh && rx_how_say(&g, sp))               /* BAD RECEPTION's HOW (808) */
        ;
    else if (g.dv == DV_MIX && (C.mode == MODE_SESSION || C.mixer))
        say("Track %d %s", g.track + 1, sp);
    else if (nh == 1 && g.trig && c_lo() < FD_NT && c_laning(g.track)) {  /* LANES, a step held: whose value it is (docs/mockups/lanes-move, its words; never a strip's, 257) */
        const int st = hs[0] % 16 + 1, own = g.p->id == TG_RATCH || g.p->id == TG_CHANCE || g.p->id == TG_COND, pad = P.t[g.track].pad_sel & (FD_NPAD - 1);
        char w[64];
        int a, b;
        for (a = b = 0; sp[a] && b < (int)sizeof w - 9; a++) {  /* "Chance: 50%" as "CHANCE 50 PERCENT" */
            if (sp[a] == ':' && sp[a + 1] == ' ') continue;     /* (the name's colon only: a condition keeps its 1:2) */
            if (sp[a] == '%') b += snprintf(w + b, sizeof w - (size_t)b, " PERCENT");
            else w[b++] = (char)toupper((unsigned char)sp[a]);
        }
        w[b] = 0;
        if (!own) say("STEP %d, %s.", st, w);
        else if (m_pad_note(c_clip(), hs[0], pad) >= 0) say("%s, STEP %d, %s.", c_pad_name(g.track, pad), st, w);
        else say("%s HAS NO NOTE ON STEP %d. STEP %d, %s.", c_pad_name(g.track, pad), st, st, w);
    } else
        say(nh && !g.trig ? "Lock, %s" : Q.rec && Q.playing && R.result == 2 ? "Recording lock, %s" : "%s", sp);     /* (Record on and the clip playing: it is a lock on the step that plays, docs/M0-AUDIT.md 111) */
}

void enc_turn(int i, int d)
{
    fd_target g;
    g_heldby = c_target(i, &g) ? c_mac_held(&g) : -1;  /* (so that a refusal names the macro that holds it) */
    g_heldby_t = g_heldby >= 0 ? g_owner(&g) : C.trk;   /* (.. by its owner's name: 295) */
    g_enc_now = i, C.bk_at = 0;
    enc_turned(i, d);
    g_enc_now = -1;
    g_heldby = -1;
}
void volume_turn(int d)
{
    int hs[16], nh = c_held_steps(hs), ht = held_track(), hp = held_page(), i;
    char num[16];
    if (nh) {
        use_held();
        edit_steps(hs, nh, 0, d);
        return;
    }
    if (hp >= 0) {
        for (i = 0; i < 16; i++)
            hs[i] = hp * 16 + i;
        edit_steps(hs, 16, 0, d);
        return;
    }
    if (held_sx() >= 0) {                               /* a strip's button held: its level, as a track's (263) */
        const int s2 = held_sx();
        const fd_param *p = &dev_of(C.trk, DV_SMIX0 + s2)->par[0];
        const float nv = clampf(dev_get(C.trk, DV_SMIX0 + s2, 0) + (float)d * (c_shift() ? 0.001f : 0.005f), 0, 1);
        char num2[16], unit[8], sp[64];
        C.trkb[s2].used = C.trkb[s2].held = 1;
        param(C.trk, DV_SMIX0 + s2, 0, nv, -2);
        par_text(p, nv, num2, unit, sp);
        pop_text(s2 == 2 ? "MASTER" : s2 ? "RETURN B" : "RETURN A", num2, unit, nv);
        say("%s level: %s%s", sx_name(s2), num2, unit);
        return;
    }
    if (ht >= 0) {
        if (C.mode == MODE_NOTE)
            C.trkb[ht % 4].used = C.trkb[ht % 4].held = 1;
        else
            g_ms[ht * 2].used = g_ms[ht * 2].held = 1;
        level_pop(ht, d);
        return;
    }
    cmd(FC_MASTER, -1, -1, 0, 0, 0, clampf(P.master + (float)d * 0.005f, 0, 1));
    if (P.master < 0.0001f) snprintf(num, sizeof num, "-INF");
    else snprintf(num, sizeof num, "%+.1f", 20.0 * log10((double)(P.master * 1.25f) * (double)(P.master * 1.25f)));
    pop_text("MASTER", num, "DB", P.master);
    say("Master: %s decibels", num);
}

/* An ELASTICAT's slice lines, moved from the Move (docs/M0-AUDIT.md 128; the page drags them, 116). A pad held is a
 * slice sounding: the wheel moves the line that slice starts at, a two-hundredth of the loop a click and a thousandth
 * with Shift, kept between the lines either side; a press of the wheel puts it back where the count has it.
 * slice_held: the slice of the pad held on the chosen track, or -1 */
int slice_held(void)
{
    const int t = C.trk;
    int pad, n, mach;
    if (C.mode != MODE_NOTE || C.ov || T()->type != TY_SYNTH || T()->engine != EN_ELASTI)
        return -1;
    mach = (int)lroundf(T()->synth[EL_MACH]), n = (int)lroundf(T()->synth[EL_SCOUNT]);
    if ((mach != ELM_SLICE && mach != ELM_POLY) || n < 2)
        return -1;
    for (pad = 0; pad < 32; pad++)
        if (C.padpitch[pad] >= 36 && C.padtrk[pad] == t)
            return (n <= 24 && C.padpitch[pad] >= 60 ? C.padpitch[pad] - 60 : C.padpitch[pad] - 36) % n;
    return -1;
}
void slice_line(int sl, int d)
{
    const int t = C.trk, n = (int)lroundf(T()->synth[EL_SCOUNT]);
    float at;
    if (sl <= 0) {
        toast("SLICE 1", "IS THE START");
        say("Slice 1 starts where the loop does: it has no line to move");
        return;
    }
    if (d == 0) {
        if (cmd(FC_EL_CUT, t, -1, sl - 1, 0, 0, 0)) {
            toast("SLICE LINE", "BACK");
            say("Slice %d starts where the count puts it again, at %d percent", sl + 1, (int)lroundf(el_cut_at(T()->cut, n, sl) * 100));
        }
        return;
    }
    at = el_cut_at(T()->cut, n, sl) + (float)d * (c_shift() ? 0.001f : 0.005f);
    if (!cmd(FC_EL_CUT, t, -1, sl - 1, 0, 0, at < 0.001f ? 0.001f : at))
        return;
    C.sline_until = C.now + 1200u, C.sline = sl;
    say("Slice %d starts at %.1f percent", sl + 1, (double)(el_cut_at(T()->cut, n, sl) * 100));
}
/* an ARP's step: its kind and its semitones, said ("Step 3, tie, up 7") */
void arp_say_step(int i)
{
    const int t = C.trk, sl = DV_MFX_SLOT(C.dev[t]), k = P.t[t].mblob[sl][i], tr = P.t[t].mblob[sl][16 + i];
    const int ml = (int)lroundf(P.t[t].mfxp[sl][11]);
    char b[24];
    if (tr) snprintf(b, sizeof b, ", %s %d", tr > 0 ? "up" : "down", tr > 0 ? tr : -tr);
    else b[0] = 0;
    say("Step %d, %s%s%s", i + 1, k >= 0 && k < 14 ? ARP_SAY[k] : "as played", b, i >= ml ? ", past the pattern's length" : "");
}
void arp_edit(int what, int d)                   /* what 0: the held step's kind, by the wheel; 1: its semitones, by knob 1 */
{
    const int t = C.trk, sl = DV_MFX_SLOT(C.dev[t]), i = c_arp_held();
    int v;
    if (i < 0)
        return;
    v = what ? clampi(P.t[t].mblob[sl][16 + i] + d, -48, 48) : (P.t[t].mblob[sl][i] + d % 14 + 14) % 14;
    if (!C.arp_began)
        keep("PATTERN"), C.arp_began = 1;
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, what ? 16 + i : i, v, 0, 0, 0, 0);
    g_keep = 0;
    arp_say_step(i);
}
/* EVIL GENIUS's OWN steps: on a pitch a step is said in semitones (a 24th of two octaves is 100 / 24 of its -100..100), else in percent */
void ev_own_say(int t, int k, int i)
{
    const int16_t *o = P.t[t].sblob + k * EV_OWNN;
    const int x = o[i], len = ev_own_len(o), pitch = ev_to_pitch((int)lroundf(P.t[t].synth[EV_PAL(k, EVP_TO)]));
    const int n = pitch ? (int)lroundf((float)x * 24.0f / 100.0f) : x;
    char w[24];
    if (n) snprintf(w, sizeof w, "%s %d%s", n > 0 ? "plus" : "minus", n < 0 ? -n : n, pitch ? "" : " percent");
    else snprintf(w, sizeof w, "0");
    say("Step %d, %s%s", i + 1, w, i >= len ? ", past the length" : "");
}
void ev_own_edit(int what, int d)                /* what 0: the held step's value, by the wheel; 1: LENGTH; 2: LOOP */
{
    const int t = C.trk, k = c_ev_own(t), i = c_arp_held();
    const int16_t *o;
    int pitch, v, len;
    if (k < 0 || i < 0)
        return;
    o = P.t[t].sblob + k * EV_OWNN, len = ev_own_len(o);
    pitch = ev_to_pitch((int)lroundf(P.t[t].synth[EV_PAL(k, EVP_TO)]));
    if (!C.arp_began)
        keep("OWN"), C.arp_began = 1;
    if (what == 0) {
        if (pitch)                                      /* a semitone a click */
            v = (int)lroundf((float)clampi((int)lroundf((float)o[i] * 24.0f / 100.0f) + d, -24, 24) * 100.0f / 24.0f);
        else                                            /* 5 % a click; with Shift, 1 % */
            v = clampi(o[i] + d * (c_shift() ? 1 : 5), -100, 100);
        cmdq(FC_DEV_BLOB, t, -1, DV_SOUND, k * EV_OWNN + i, v, 0, 0, 0, 0);
        g_keep = 0;
        ev_own_say(t, k, i);
        return;
    }
    if (what == 1) {
        v = clampi(len + d, 1, EV_OWNSTEPS);
        cmdq(FC_DEV_BLOB, t, -1, DV_SOUND, k * EV_OWNN + EV_OLEN, v, 0, 0, 0, 0);
        if (ev_own_loop(o) > v)
            g_keep = 0, cmdq(FC_DEV_BLOB, t, -1, DV_SOUND, k * EV_OWNN + EV_OLOOP, v, 0, 0, 0, 0);
        g_keep = 0;
        say("Length: %d step%s", v, v > 1 ? "s" : "");
        return;
    }
    v = clampi(ev_own_loop(o) + d, 1, len);
    cmdq(FC_DEV_BLOB, t, -1, DV_SOUND, k * EV_OWNN + EV_OLOOP, v, 0, 0, 0, 0);
    g_keep = 0;
    say(v == 1 ? "Loop: all of it" : "Loop: from step %d", v);
}
/* devices group 5 on the Move (docs/DEVICES-PLAN.md 2.4, 2.7, 2.8). CHORALROOT's front: steps 1 to 8 its chord keys */
static const char *const CR_KEY[8] = { "DIM", "MIN", "MAJ", "SUS", "6", "minor 7", "major 7", "9" };
static void cr_say(int t, int sl)
{
    const int keys = P.t[t].mblob[sl][0] & 255;
    char b[80] = "";
    int i, n = 0;
    for (i = 0; i < 8; i++)
        if (keys >> i & 1)
            n += snprintf(b + n, sizeof b - (size_t)n, "%s%s", n ? ", " : "", CR_KEY[i]);
    say("Chord keys: %s", n ? b : "none, a root alone");
}
void cr_key(int t, int sl, int i, int down)      /* a chord key on a step: LOCK on, a press puts it down or up; off, it is down while held */
{
    const int lock = P.t[t].mfxp[sl][0] >= 0.5f, type = i < 4;
    int k = P.t[t].mblob[sl][0] & 255, on;
    if (!lock && !down && !(C.cr_down >> i & 1))
        return;
    if (down)                                           /* where it was pressed: let go there, wherever the Move is by then (second reader, 145) */
        C.cr_t = (uint8_t)t, C.cr_sl = (uint8_t)sl;
    on = lock ? !(k >> i & 1) : down;
    if (down)
        C.cr_down |= (uint8_t)(1u << i);
    else
        C.cr_down &= (uint8_t)~(1u << i);
    if (lock && !down)
        return;
    if (!on)
        k &= ~(1 << i);
    else if (type && lock && !(P.t[t].mfxp[sl][8] > 0.5f && (k & 15) && !((k & 15) & ((k & 15) - 1))))
        k = (k & ~15) | 1 << i;                         /* a type takes the other's place, unless SECRET allows the pair */
    else
        k |= 1 << i;
    keep("CHORD KEY");
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 0, k, 0, 0, 0, 0);
    if (type && on)
        cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 1, i, 0, 0, 0, 0);
    g_keep = 0;
    if (lock || down)
        cr_say(t, sl);
}
/* RAKE's front: the wheel is the pick, a turn adding speed either way; a press stops it dead (no step of undo: cmd.c) */
void rake_push(int d)
{
    const int t = C.trk, sl = DV_MFX_SLOT(C.dev[t]);
    const int16_t *b = P.t[t].mblob[sl];
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 3, 0, 0, 0, 0, 0);
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 1, clampi(d, -8, 8) * 120, 0, 0, 0, 0);
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 0, (b[0] + 1) & 0x7fff, 0, 0, 0, 0);
}
void rake_stop(void)
{
    const int t = C.trk, sl = DV_MFX_SLOT(C.dev[t]);
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 2, (P.t[t].mblob[sl][2] + 1) & 0x7fff, 0, 0, 0, 0);
    toast("RAKE", "STOPPED");
    say("Stopped");
}
/* GRIII's front: the wheel chooses the voice its steps show; a press mutes it or lets it play */
static const char *const GR_VOICE[4] = { "KICK", "SNARE", "HAT", "PERC" };
void gr_say(int t, int sl)
{
    const int v = C.gr_voice & 3, len = clampi(P.t[t].mblob[sl][8 * v + 2], 1, 32), hits = (int)lroundf(P.t[t].mfxp[sl][v] / 255.0f * (float)len);
    say("%s, %d hits in %d steps%s", GR_VOICE[v], hits, len, P.t[t].mblob[sl][8 * v + 7] ? ", muted" : "");
}
void gr_mute(void)
{
    const int t = C.trk, sl = DV_MFX_SLOT(C.dev[t]), v = C.gr_voice & 3, m = !P.t[t].mblob[sl][8 * v + 7];
    keep(m ? "MUTE" : "UNMUTE");
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 8 * v + 7, m, 0, 0, 0, 0);
    g_keep = 0;
    toast(GR_VOICE[v], m ? "MUTED" : "PLAYS");
    gr_say(t, sl);
}
