/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: BAD RECEPTION (docs/M0-AUDIT.md 808). Its wheel is BRACKISH's (ctl_brackish.c):
 * pressed inside its pages and let go, NUDGE; held, DICE; KEEP a row of its list. Its pads: a column a station, from the
 * bottom the kept moments, which play no notes (held to keep, tapped to go back), its bits, its beat, tuned to.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"
#include "badrec.h"
#include "brackish.h"

#define RX_PUT 1500u                                    /* a full kept pad held so long, in ms, has another moment put on it */
int c_radio(int t) { return t >= 0 && t < FD_NT && rx_is(t); }
int c_radio_pads(int t) { return c_radio(t) && P.t[t].layout == LY_RADIO; }
const float *c_rx_view(int t)                           /* its numbers (badrec.h, RXV_*). 0: it holds none */
{
    const float *v = c_radio(t) ? x_fx_view(t, RX_SLOT, 0) : 0;
    return v && v[0] >= RX_VIEW ? v + 1 : 0;
}
static float mhz(float u) { return 88 + u * 20; }       /* a place on the dial, 0 to 1, in the radio's own numbers */
const char *c_rx_station(int t, int k)                  /* a station is called what its track is, or the sound it keeps; one whose file is gone, what the project calls it */
{
    static char b[40];
    const char *p = P.t[t].slot[k & 7].path, *e, *dot;
    int n;
    if (!rx_kept_len(t, k))
        return P.t[k & (FD_NT - 1)].name;
    if (!p[0] || !strcmp(p, "builtin:16"))              /* (its name is lost: an older version has saved the project) */
        return "NO SOUND";
    if (!d_slot_missing(t, k) && d_sample_data(t, k))
        return d_sample_name(t, k);
    e = strrchr(p, '/'), e = e ? e + 1 : !strncmp(p, "page:", 5) || !strncmp(p, "proj:", 5) ? p + 5 : p, dot = strrchr(e, '.');
    n = (int)(dot && dot > e ? dot - e : (long)strlen(e));
    if (!strncmp(p, "proj:", 5) && n > 9 && e[n - 9] == '-')     /* (without the mark of what it holds) */
        n -= 9;
    snprintf(b, sizeof b, "%.*s", n, e);
    return b;
}
static const char *kept_long(int t, int k, char *out, int cap)  /* how much of its sound a station plays, in words. "": it plays its track */
{
    const int n = rx_kept_len(t, k), first = P.t[t].sblob[RXB_KEPT + (k & 7)] > n;
    out[0] = 0;
    if (first) snprintf(out, (size_t)cap, "a kept sound, the first 8 bars of it");
    else if (n) snprintf(out, (size_t)cap, n % 16 ? "a kept sound, %d sixteenth%s" : "a kept sound, %d bar%s", n % 16 ? n : n / 16, n == 1 || n == 16 ? "" : "s");
    return out;
}
int c_rx_kept(int t, int k, char *num, int cap)         /* kept moment k of track t's: its place on the dial. 0: there is none */
{
    const int16_t *m = &P.t[t].sblob[RXB_MOM + (k & 7) * RX_VMOM];
    if (num) snprintf(num, (size_t)cap, "%.1f", (double)mhz((float)m[2 + RX_TUNE] / 9999.0f));
    return m[0] > 0;
}
float c_rx_val(int t, int id)                           /* a value as its knob has it: a held step's lock, the player's own while a step without one is held, else what is heard */
{
    int hs[16];
    const fd_lock *m = c_held_steps(hs) ? m_lock_get(c_clip(), hs[0], P.t[t].id_src, id) : 0;
    return m ? m->v : c_held_steps(0) ? P.t[t].synth[id] : rx_heard(t, id);
}
const char *c_rx_idle(int t, int id, const char **why)  /* a value that does nothing as things stand: the engine's own list, which the page's is a copy of */
{
    float v[RX_NP];
    int i;
    for (i = 0; i < RX_NP; i++)
        v[i] = c_rx_val(t, i);
    return rx_idle(v, id, why);
}
static const char *where(const float *v, char *out, int cap)    /* "91.8. Tune of 1, beat of 2" */
{
    const int m = (int)v[RXV_M], r = (int)v[RXV_R];
    if (v[RXV_LOST] > 0 || m < 0) snprintf(out, (size_t)cap, "%.1f. Lost", (double)mhz(v[RXV_U] / RX_NS));
    else snprintf(out, (size_t)cap, "%.1f. Tune of %d, beat of %d", (double)mhz(v[RXV_U] / RX_NS), m + 1, (r < 0 ? m : r) + 1);
    return out;
}
const char *c_rx_title(int t, char *out, int cap)       /* the name of what is heard, as it is said: "Dice 417 plus 2" */
{
    char a[32];
    int i, n = 0;
    rx_title(t, 1, a, sizeof a);
    for (i = 0; a[i] && n < cap - 6; i++) {
        if (a[i] == '+') n += snprintf(out + n, (size_t)(cap - n), "plus ");
        else out[n++] = i && a[i - 1] != ' ' ? (char)tolower((unsigned char)a[i]) : a[i];
    }
    out[n] = 0;
    return out;
}
/* its way of borrowing at work, where that is not the one chosen, and why (badrec.h, RXW_*). 0: it is the one chosen. The words are the page's (web/js/main/23-badrec.js, RX_WHY) */
const char *c_rx_way(int t, char *why, int cap)
{
    static const char *const WAY[] = { "OPEN", "DEAL", "NOTES" }, *const WHY[] = { "", "NOTES needs track %d muted", "Track %d's notes go elsewhere", "Track %d plays no clip", "Track %d is audio: its hits have no pitch",
                             "Track %d has a device that plays by itself", "Another radio moves track %d's notes", "Track %d's sequencer is off" };
    const float *v = c_rx_view(t);
    const int way = v ? (int)v[RXV_WAY] - 1 : -1, w = v ? (int)v[RXV_WHY] & 7 : 0;
    if (way < 0 || way > 2 || way == (int)lroundf(c_rx_val(t, RX_HOW)))
        return 0;
    why[0] = 0;
    if ((int)lroundf(c_rx_val(t, RX_HOW)) == RXH_DEAL && !rx_any_kept(t))
        snprintf(why, (size_t)cap, "No station is a kept sound");
    else if (w && v[RXV_M] >= 0)
        snprintf(why, (size_t)cap, WHY[w], (int)v[RXV_M] + 1);
    return WAY[way];
}
int rx_how_say(const fd_target *g, const char *sp)       /* HOW, touched or turned (sp: what it says for itself): that another way is at work, and why. 0: it is the one chosen, or another knob */
{
    char why[56];
    const char *w = !g->trig && g->dv == DV_SOUND && c_radio(g->track) && g->p->id == RX_HOW ? c_rx_way(g->track, why, sizeof why) : 0;
    if (!w)
        return 0;
    say("%s. At work now: %s. %s", sp, w, why);
    return 1;
}
/* why a station is only a gap in the air (badrec.h, RXS_*), in the page's words (RX_GAP), and for the screen; 0: it is none */
const char *c_rx_gap(int t, int k, const char **said)
{
    static const char *const GAP[][2] = { { 0, 0 }, { 0, 0 }, { "THIS RADIO", "That is this radio" }, { "GOES THERE", "This radio plays into that track" }, { "A RADIO", "That is a radio too" },
                         { "EMPTY", "That track is empty" }, { "NO SOUND", "Its sound is missing" }, { "STOPPED", "That track is not playing" } };
    int is = rx_is_to(t, k), c;
    if (is == RXS_EMPTY)
        for (c = 0; c < FD_NCA; c++)
            if (c_clip_full(k, c))
                is = 7;
    if (is < 0 || is > 7)
        is = 0;
    if (said) *said = GAP[is][1];
    return GAP[is][0];
}
const char *c_rx_note(int pitch, int said, char *out, int cap)  /* a note of its by name: "TUNE 3", said "Tune in 3". 0: it is none of its own */
{
    static const char *const DO[2][3] = { { "BITS", "BEAT", "TUNE" }, { "Bits of", "Beat of", "Tune in" } };
    if (pitch < 0 || (pitch > 15 && pitch < 24))
        return 0;
    snprintf(out, (size_t)cap, "%s %d", DO[said != 0][pitch > 23 ? 2 : pitch / 8], (pitch > 23 ? rx_station(pitch) : pitch & 7) + 1);
    return out;
}
int rx_touch_say(void)                                  /* the wheel touched, on its page at the chain or in its pages: where it stands */
{
    const float *v = c_rx_view(C.trk);
    char a[48], b[48];
    if (!v)
        return 0;
    say("%s. %s", c_rx_title(C.trk, a, sizeof a), where(v, b, sizeof b));
    return 1;
}
/* NUDGE, DICE, KEEP and back to a kept moment, by hand. pad: the kept pad it is for, 0 to 7; -1: the next that is free */
void rx_hand(int act, int pad)
{
    static const char *const NAME[] = { "", "NUDGE", "DICE", "", "KEEP", "KEPT SOUND" };
    const char *const was = g_keep;
    const int t = C.trk;
    char a[48], num[12];
    int ok, k;
    if (!c_radio(t))
        return;
    g_keep = NAME[act];
    ok = cmdq(FC_INST_ACT, t, -1, -1, act, pad, 0, 0, 0, 0);
    g_keep = was;
    if (!ok) {
        refused();
        return;
    }
    k = R.result;
    if (act == RXA_KEEP || act == RXA_RECALL) {
        if (k < 1)
            return;
        c_rx_kept(t, k - 1, num, sizeof num);
        snprintf(a, sizeof a, "KEPT %d", k), toast(a, num);
        say(act == RXA_KEEP ? "Kept on pad %d, %s" : "Kept %d, %s", k, num);
        return;
    }
    C.toast_until = 0;
    C.bk_act = (uint8_t)act, C.bk_n = k, C.bk_t = (uint8_t)t, C.bk_at = C.now ? C.now : 1, C.bk_count++;      /* its picture, for 1.5 s (ui.c, rx_card) */
    if (act == RXA_NUDGE)
        say(k == 1 ? "Nudge. %d value moved" : "Nudge. %d values moved", k);
    else
        say("Dice %d", k);                              /* (and nothing more: where the needle stands is the place before the throw until the next block is made) */
}
/* its pads. A kept one plays no note: tapped, back to that moment; an empty one held, what is heard is kept there; a full one held long, that is put in its
 * place. With Shift any of them says what it is, and nothing sounds. 0: not taken, and it is a note */
int rx_pad_down(int pad)
{
    const int t = C.trk, k = pad % 8, step = c_held_steps(0);
    const char *why = 0;
    char a[24], num[12], n[48];
    if (!c_radio_pads(t))
        return 0;
    if (pad > 7 && (c_shift() ? !C.del.down : !step && !C.del.down && !C.copy.down && !C.mute.down)) {      /* .. and one of a gap says why, as it is played too */
        c_rx_note(c_pad_pitch(t, pad), 1, a, sizeof a), c_rx_gap(t, k, &why);
        kept_long(t, k, n, sizeof n), C.rx_stn = (uint8_t)k;
        if (why) say("%s, %s. Only static there: %s", a, c_rx_station(t, k), why);
        else if (c_shift()) say("%s, %s%s%s", a, c_rx_station(t, k), n[0] ? ", " : "", n);
    }
    if (c_shift() && !C.del.down) {
        C.shift.used = 1;
        if (pad < 8)
            say(c_rx_kept(t, k, num, sizeof num) ? "Kept %d, %s" : "Kept %d, empty", k + 1, num);
        return 1;
    }
    if (pad > 7)
        return 0;
    if (step) {
        use_held();
        msg("KEPT PADS", "PLAY NO NOTES");
        return 1;
    }
    if (C.del.down || C.copy.down || C.mute.down)       /* (nothing here to take out, copy or mute) */
        return 1;
    C.rx_pad = (uint8_t)(pad + 1), C.rx_t = C.now, C.rx_trk = (uint8_t)t, C.rx_done = 0, C.rx_full = (uint8_t)c_rx_kept(t, k, 0, 0);
    return 1;
}
int rx_pad_up(int pad)
{
    if (!C.rx_pad || C.rx_pad != pad + 1)
        return 0;
    if (!C.rx_done && C.rx_trk == C.trk && C.now - C.rx_t < FD_HOLD_MS) {
        if (C.rx_full) rx_hand(RXA_RECALL, pad);
        else toast("HOLD IT", "TO KEEP"), say("Kept %d, empty. Hold it to keep what you hear", pad + 1);
    }
    C.rx_pad = 0;
    return 1;
}
static void scene_tick(void);
static int list_gone(void);
void rx_tick(void)
{
    scene_tick();
    list_gone();
    if (C.rx_pad && !C.rx_done && C.now - C.rx_t >= (C.rx_full ? RX_PUT : FD_HOLD_MS)) {
        C.rx_done = 1;
        if (C.rx_trk == C.trk)
            rx_hand(RXA_KEEP, C.rx_pad - 1);
    }
}

/* ------------------------------------------------------------------ what a station plays (docs/BAD-RECEPTION-SPEC.md 6)
 * The radio's list, STATIONS: the last bars, a sound, a scene, or the track itself, for one station; the page's list by the same names. While it is
 * open, and in Grab and the sound browser, every pad is its column's station: pressed, that is the one it is about */
static const char *const RXL_NAME[RXL_N] = { "LAST BARS", "A SOUND", "A SCENE", "THE TRACK" };
static int scenes(void) { return C.ov == OV_STN && C.rx_sc == 1; }     /* the list shows the scenes there are */
static const char *scene_name(int c, char *out, int cap)
{
    if (P.scene[c][0]) snprintf(out, (size_t)cap, "%d %s", c + 1, P.scene[c]);
    else snprintf(out, (size_t)cap, "SCENE %d", c + 1);
    return out;
}
static const char *scene_said(int c, char *out, int cap)
{
    if (P.scene[c][0]) snprintf(out, (size_t)cap, "Scene %d, %s", c + 1, P.scene[c]);
    else snprintf(out, (size_t)cap, "Scene %d", c + 1);
    return out;
}
const char *rx_list_name(int row)
{
    static char b[24];
    return scenes() ? scene_name(C.rx_row[clampi(row, 0, FD_NC - 1)], b, sizeof b) : RXL_NAME[row & 3];
}
void rx_list_title(char *out, int cap)
{
    if (scenes()) snprintf(out, (size_t)cap, "SCENE FOR %d", (C.rx_stn & 7) + 1);
    else snprintf(out, (size_t)cap, "%d %.12s", (C.rx_stn & 7) + 1, c_rx_station(C.trk, C.rx_stn));
}
int rx_list_cur(int row) { return scenes() ? CUR_DO : row == RXL_TRACK ? (rx_kept_len(C.trk, C.rx_stn) ? CUR_DO : CUR_USE) : CUR_OPEN; }
int c_rx_columns(void) { return c_radio(C.trk) && C.mode == MODE_NOTE && (C.grab || C.ov == OV_STN || C.ov == OV_BROWSE); }
/* The list is for the radio it was opened on. Another track chosen by a page, or that track no radio any more: it closes, and nothing in it is done. 1: it was so */
static int list_gone(void)
{
    if (C.ov != OV_STN || (C.trk == C.rx_lt && c_radio(C.trk)))
        return 0;
    C.ov = OV_NONE, C.rx_sc = 0;
    if (C.trk != C.rx_lt) track_select(C.trk);          /* (followed now, as it would have been with no list open: ctl_core.c, sel_sync) */
    else say_view();
    return 1;
}
void rx_choose(int k)
{
    const int t = C.trk;
    char n[48];
    C.rx_stn = (uint8_t)(k & 7);
    if (C.ov == OV_BROWSE)
        br_target(k & 7);
    kept_long(t, k, n, sizeof n);
    say("Station %d, %s%s%s", (k & 7) + 1, c_rx_station(t, k), n[0] ? ", " : "", n);
}
void rx_list_say(void)
{
    if (scenes()) {
        const int c = C.rx_row[C.ov_sel % FD_NC], n = rx_scene_bars(C.trk, c), sec = (int)((double)n * 240 / (double)P.bpm + 0.5);
        char a[40];
        say("%s, %d bar%s. It plays once, %d second%s. Press to start", scene_said(c, a, sizeof a), n, n == 1 ? "" : "s", sec, sec == 1 ? "" : "s");
        return;
    }
    static const char *const SAY[RXL_N] = { "The last bars: what was just heard, kept by this station", "A sound: one from the library, kept by this station", "A scene, kept by this station", "The track itself" };
    say("%s%s", SAY[C.ov_sel & 3], C.ov_sel == RXL_TRACK && !rx_kept_len(C.trk, C.rx_stn) ? ", in use" : "");
}
/* A SCENE: played once from its start, out loud and without this radio, recorded and kept by the station (rec.c, rc_scene), as RENDER does with the loop (805). Back
 * or Play calls it off and nothing is changed; every other control waits. The page plays it out of hearing in a second engine, which there is no room for here */
int rx_busy(void) { return C.rx_sc == 2; }
static void scene_start(int row)
{
    char a[40];
    if (Q.rec || Q.arec || q_counting()) {
        toast("RECORD", "IS ON");
        say("Record is on. Switch it off first");
        return;
    }
    if (C.rec_ask || rc_get()->state != RC_IDLE) {
        toast("WAIT", "");
        say("A recording is under way. End it first");
        return;
    }
    C.rx_scene = C.rx_row[clampi(row, 0, FD_NC - 1)], C.rx_bars = (uint8_t)rx_scene_bars(C.trk, C.rx_scene), C.rx_st = (uint8_t)C.trk;
    C.ov = OV_NONE, C.rx_sc = 2, C.rx_play = 0, C.rx_were = rc_scenes(0), C.toast_until = 0, C.pop = POP_NONE;
    C.rec_ask = 1 + RS_MIX, C.rec_t = C.trk, C.rec_c = C.rx_scene, C.rec_slot = C.rx_stn & 7, C.rec_pad = -1, C.rec_rn = 3;      /* (its memory is taken outside the lock, as any recording's: app.c) */
    say("%s plays once, for station %d", scene_said(C.rx_scene, a, sizeof a), C.rec_slot + 1);
}
void rx_scene_asked(int ok, const char *err)            /* app.c has begun it, or the engine refused it */
{
    C.rec_rn = 0;
    if (ok) {
        C.rx_play = 1;
        return;
    }
    C.rx_sc = 0;
    toast("NOT KEPT", "");
    say("%s", err && err[0] ? err : "The scene could not be recorded");
}
static void scene_off(void)
{
    const char *brief, *why = rc_scene_why(&brief);
    C.rx_sc = 0;
    toast("NOT KEPT", brief);
    if (why[0]) say("Not kept. %s. Nothing changed", why);
    else say("Not kept. Nothing changed");
}
void rx_scene_back(void)
{
    if (!rx_busy() || !C.rx_play)                       /* (its memory is being taken: a moment) */
        return;
    if (rc_get()->sc && rc_get()->state != RC_DONE)     /* (whole already: it is the station's in a moment) */
        cmdq(FC_AUDIO_REC, C.rx_st, -1, -1, 2, 0, 0, 0, 0, 0);
}
static void scene_tick(void)
{
    char a[16], n[48];
    const int k = C.rx_stn & 7;
    if (!rx_busy() || !C.rx_play || rc_get()->sc)
        return;
    if (rc_scenes(0) == C.rx_were) {                    /* it found no memory, no room or no radio; or it was called off here; or stopped, the tempo changed or Record switched on, on a page */
        scene_off();
        return;
    }
    C.rx_sc = 0;
    snprintf(a, sizeof a, "STATION %d", k + 1), toast(a, c_rx_station(C.rx_st, k));
    say("Station %d keeps %s, %d bar%s", k + 1, scene_said(C.rx_scene, n, sizeof n), C.rx_bars, C.rx_bars == 1 ? "" : "s");
}
int c_rx_scene(int *bar, int *of)
{
    const int64_t at = rc_scene_on() ? q_song_tick() / FD_BAR + 1 : C.rx_play ? C.rx_bars : 1;
    *of = C.rx_bars, *bar = at < 1 ? 1 : at > *of ? *of : (int)at;
    return rx_busy();
}
int rx_list_back(void)
{
    if (!scenes())
        return 0;
    C.rx_sc = 0, C.ov_n = RXL_N, C.ov_sel = RXL_SCENE;
    rx_list_say();
    return 1;
}
void rx_list_do(int row)
{
    const int t = C.trk, k = C.rx_stn & 7;
    char a[16];
    if (list_gone())
        return;
    if (scenes()) {
        scene_start(row);
        return;
    }
    if (row == RXL_SCENE) {
        int i, n = 0;
        for (i = 0; i < FD_NC; i++)
            if (rx_scene_bars(t, i))
                C.rx_row[n++] = (uint8_t)i;
        if (!n) {
            toast("NO SCENE", "HOLDS A CLIP");
            say("No scene holds a clip of another track yet");
            return;
        }
        C.rx_sc = 1, C.ov_n = n, C.ov_sel = 0;
        rx_list_say();
        return;
    }
    C.ov = OV_NONE;
    if (row == RXL_BARS) grab_toggle();
    else if (row == RXL_SOUND) ov_open(OV_BROWSE);
    else if (!cmd(FC_PAD_BUILTIN, t, -1, k, 16, 0, 0)) refused();
    else {
        snprintf(a, sizeof a, "STATION %d", k + 1), toast(a, P.t[k].name);
        say("Station %d plays track %d, %s, again", k + 1, k + 1, P.t[k].name);
    }
}
