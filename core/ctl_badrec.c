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
const char *c_rx_station(int k) { return P.t[k & (FD_NT - 1)].name; }        /* a station is called what its track is */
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
    static const char *const WAY[] = { "OPEN", "DEAL", "NOTES" }, *const WHY[] = { "", "NOTES needs track %d muted", "Track %d's notes go elsewhere", "Track %d plays no clip", "Track %d is audio: it has no notes",
                             "Track %d has a device that plays by itself", "Another radio moves track %d's notes", "Track %d's instrument is off" };
    const float *v = c_rx_view(t);
    const int way = v ? (int)v[RXV_WAY] - 1 : -1, w = v ? (int)v[RXV_WHY] & 7 : 0;
    if (way < 0 || way > 2 || way == (int)lroundf(c_rx_val(t, RX_HOW)))
        return 0;
    why[0] = 0;
    if (w && v[RXV_M] >= 0)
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
    const float *v;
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
    v = c_rx_view(t);
    if (act == RXA_NUDGE)
        say(k == 1 ? "Nudge. %d value moved" : "Nudge. %d values moved", k);
    else
        say("Dice %d. %s", k, v ? where(v, a, sizeof a) : "");
}
/* its pads. A kept one plays no note: tapped, back to that moment; an empty one held, what is heard is kept there; a full one held long, that is put in its
 * place. With Shift any of them says what it is, and nothing sounds. 0: not taken, and it is a note */
int rx_pad_down(int pad)
{
    const int t = C.trk, k = pad % 8, step = c_held_steps(0);
    const char *why = 0;
    char a[24], num[12];
    if (!c_radio_pads(t))
        return 0;
    if (pad > 7 && (c_shift() ? !C.del.down : !step && !C.del.down && !C.copy.down && !C.mute.down)) {      /* .. and one of a gap says why, as it is played too */
        c_rx_note(c_pad_pitch(t, pad), 1, a, sizeof a), c_rx_gap(t, k, &why);
        if (why) say("%s, %s. Only static there: %s", a, c_rx_station(k), why);
        else if (c_shift()) say("%s, %s", a, c_rx_station(k));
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
void rx_tick(void)
{
    if (C.rx_pad && !C.rx_done && C.now - C.rx_t >= (C.rx_full ? RX_PUT : FD_HOLD_MS)) {
        C.rx_done = 1;
        if (C.rx_trk == C.trk)
            rx_hand(RXA_KEEP, C.rx_pad - 1);
    }
}
