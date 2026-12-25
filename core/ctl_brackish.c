/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: BRACKISH (docs/BRACKISH-SPEC.md 7, docs/M0-AUDIT.md 760). Inside its pages, and
 * inside BAD RECEPTION's (ctl_badrec.c, 808), the wheel's press is the dice: let go before the hold window, NUDGE; held, DICE, at once; the wheel turned while
 * it is down, neither. KEEP is a row of its list. Which tank its pictures show, and what is said of it.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"
#include "brackish.h"
#include "badrec.h"

int c_brackish(int t) { return t >= 0 && t < FD_NT && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_BRACKISH; }
int c_tanks(int t) { return c_brackish(t) && P.t[t].layout == LY_TANKS; }      /* its own pads: a column a tank */
static int inside(int t) { return C.mode == MODE_NOTE && !C.ov && !C.mixer && !C.sampling && !C.trig_view && !C.pads_view && !C.tset && (c_brackish(t) || c_radio(t)) && C.indev[t] && C.dev[t] == DV_SOUND; }
const float *c_bk_view(int t)                           /* its numbers (brackish.h, BKV_*), of the tank brought to the front, or the one struck last. 0: it holds none */
{
    const float *v = c_brackish(t) ? x_fx_view(t, BK_SLOT, C.bk_front[t]) : 0;
    return v && v[0] >= BK_VIEW ? v + 1 : 0;
}
int c_bk_thrown(int t) { const float *v = c_bk_view(t); return v && v[BKV_THROWN] > 0; }
static const char *low(const char *s, char *out, int cap)       /* "DICE 417 +2" as it is said: "Dice 417 plus 2" */
{
    int i, n = 0;
    for (i = 0; s[i] && n < cap - 6; i++) {
        if (s[i] == '+') n += snprintf(out + n, (size_t)(cap - n), "plus ");
        else out[n++] = i ? (char)tolower((unsigned char)s[i]) : (char)toupper((unsigned char)s[i]);
    }
    out[n] = 0;
    return out;
}
const char *c_bk_title(int t, char *out, int cap)       /* the name of what is heard */
{
    char a[32];
    bk_title(t, 1, a, sizeof a);
    return low(a, out, cap);
}
float c_bk_val(int t, int id)                           /* a value as its knob has it: a held step's lock, the player's own while a step without one is held, else what is heard */
{
    int hs[16];
    const fd_lock *m = c_held_steps(hs) ? m_lock_get(c_clip(), hs[0], P.t[t].id_src, id) : 0;
    return m ? m->v : c_held_steps(0) ? P.t[t].synth[id] : bk_heard(t, id);
}
const char *c_bk_idle(int t, int id, const char **why)  /* a value that does nothing as things stand, for the dark box, and why, for the voice: the page's own list (bkIdle in web/js/main/21-brackish.js), so that both grey the same ones (762) */
{
    switch (id) {
    case BK_RTIME: if (lroundf(c_bk_val(t, BK_RIPPLE)) == 0) return *why = "Ripple is off", "RIPPLE OFF"; break;
    case BK_STONES: if (lroundf(c_bk_val(t, BK_MANY)) == 0) return *why = "How many is 0", "MANY 0"; break;
    case BK_COUNT: case BK_NERVES: if (lroundf(c_bk_val(t, BK_CREATURE)) == 0) return *why = "Nobody lives here", "NOBODY"; break;
    case BK_FORCE: case BK_SPEED: if (lroundf(c_bk_val(t, BK_MOTION)) == 0) return *why = "Motion is still", "STILL"; break;
    default: break;
    }
    return 0;
}
const char *c_note_name(int t, int pitch, int said, char *out, int cap)       /* a note of track t by name. On BRACKISH one under BK_NOTE_TOP is no pitch but what is done to a tank: "SHAKE 2", said "Shake tank 2" (762) */
{
    static const char *const DO[2][3] = { { "SHAKE", "FEED", "DROP" }, { "Shake tank", "Feed tank", "Drop tank" } };
    char nm[8];
    if (c_radio(t) && c_rx_note(pitch, said, out, cap))
        return out;
    if (pitch >= 0 && pitch < BK_NOTE_TOP && c_brackish(t))
        snprintf(out, (size_t)cap, "%s %d", DO[said != 0][pitch / BK_NT], pitch % BK_NT + 1);
    else
        m_note_name(pitch, nm), snprintf(out, (size_t)cap, "%s", nm);
    return out;
}
static const char *word(int t, int id, float v) { const fd_param *p = dev_param(c_dev_at(t, DV_SOUND), id); const int i = (int)lroundf(v); return p && p->choices && i >= 0 && i <= (int)p->max ? p->choices[i] : ""; }
static const char *moves(int t, const float *v, char *out, int cap)     /* how those values move, and what lives in the tank: "Tumble, anglerfish"; "Tumble" alone where nothing does */
{
    char a[24], b[24];
    low(word(t, BK_MOTION, v[BK_MOTION]), a, sizeof a), low(word(t, BK_CREATURE, v[BK_CREATURE]), b, sizeof b);
    b[0] = (char)tolower((unsigned char)b[0]);
    if (lroundf(v[BK_CREATURE]) > 0) snprintf(out, (size_t)cap, "%s, %s", a, b);
    else snprintf(out, (size_t)cap, "%s", a);
    return out;
}
int bk_touch_say(void)                                  /* the wheel touched, on its page at the chain or in its pages: what is heard. 0: not there, and the view is said */
{
    const int t = C.trk;
    const float *v = c_bk_view(t);
    char a[48], b[56];
    if ((!v && !c_radio(t)) || C.mode != MODE_NOTE || C.ov || C.mixer || C.sampling || C.trig_view || C.pads_view || C.tset || C.mapv || c_loop_mode() || c_held_steps(0) || C.dev[t] != DV_SOUND)
        return 0;
    if (!v)
        return rx_touch_say();
    say("%s. %s", c_bk_title(t, a, sizeof a), moves(t, v + BKV_VAL, b, sizeof b));
    return 1;
}
/* what steps do when they play, ON HIT locked to v on n of them: "Step 5, throws the dice". Nothing is said when one plays: it would not stop */
void c_bk_step_say(int step, int n, float v, char *out, int cap)
{
    static const char *const ONE[] = { "on hit off", "nudges", "throws the dice", "takes back the last throw or nudge" }, *const MORE[] = { "on hit off", "nudge", "throw the dice", "take back the last throw or nudge" };
    const int k = clampi((int)lroundf(v), 0, 3);
    if (n > 1) snprintf(out, (size_t)cap, "%d steps, %s", n, MORE[k]);
    else snprintf(out, (size_t)cap, "Step %d, %s", step % 16 + 1, ONE[k]);
}
int c_bk_step(int t, int step)                          /* what a step of the chosen clip does as it plays, BKA_*; 0 nothing */
{
    const fd_lock *k = c_brackish(t) || c_radio(t) ? m_lock_get(c_clip(), step, P.t[t].id_src, c_radio(t) ? RX_ONHIT : BK_ONHIT) : 0;
    return k ? clampi((int)lroundf(k->v), 0, 3) : 0;
}
void bk_do(int act)                                     /* NUDGE, DICE or KEEP, by hand (docs/M0-AUDIT.md 756) */
{
    static const char *const NAME[] = { "", "NUDGE", "DICE", "", "KEEP" };
    const char *const was = g_keep;
    const int t = C.trk;
    char a[56];
    int ok;
    if (c_radio(t)) {                                   /* (the two have the same three: BKA_* and RXA_*) */
        rx_hand(act, -1);
        return;
    }
    if (!c_brackish(t))
        return;
    g_keep = NAME[act];
    ok = cmdq(FC_INST_ACT, t, -1, -1, act, -1, 0, 0, 0, 0);
    g_keep = was;
    if (!ok) {
        refused();
        return;
    }
    if (act == BKA_KEEP) {
        if (!R.result) {
            say("Nothing to keep: no step has thrown anything");
            return;
        }
        toast("KEPT", "");
        say("Kept. %s is your own sound now", c_bk_title(t, a, sizeof a));
        return;
    }
    C.toast_until = 0;
    C.bk_act = (uint8_t)act, C.bk_n = R.result, C.bk_t = (uint8_t)t, C.bk_at = C.now ? C.now : 1, C.bk_count++;      /* its picture, for 1.5 s (ui.c, bk_card) */
    if (act == BKA_NUDGE)
        say(R.result == 1 ? "Nudge. %d value moved" : "Nudge. %d values moved", R.result);
    else
        say("Dice %d. %s", R.result, moves(t, P.t[t].synth, a, sizeof a));
}
/* the wheel pressed inside its pages. 0: not there, and the press is what it is anywhere */
int bk_press(void)
{
    if (!inside(C.trk))
        return 0;
    if (c_shift()) {
        ov_open(OV_SHEET);
        return 1;
    }
    if (C.copy.down || C.del.down || C.mute.down)       /* (nothing to copy, take out or mute in here: as on any device) */
        return 1;
    press(&C.jogc);
    C.bk_t = (uint8_t)C.trk;
    return 1;
}
void bk_turned(void) { C.jogc.used = 1, C.bk_at = 0; }  /* the wheel turned: neither, and what the wheel shows now is not hidden behind the last throw */
void bk_let_go(void)
{
    const int go = C.jogc.down && !C.jogc.held && !C.jogc.used && C.bk_t == C.trk && inside(C.trk);
    C.jogc.down = 0;
    if (go)
        bk_do(C.now - C.jogc.t < FD_HOLD_MS ? BKA_NUDGE : BKA_DICE);
}
void bk_tick(void)
{
    if (C.jogc.down && !C.jogc.held && !C.jogc.used && C.now - C.jogc.t >= FD_HOLD_MS) {
        C.jogc.held = 1;
        if (C.bk_t == C.trk && inside(C.trk))
            bk_do(BKA_DICE);
    }
}
int bk_front(int pad)                                   /* Shift + a pad of a column: that tank in front. Nothing sounds and nothing is written */
{
    const int t = C.trk, c = pad % 8, p = c_pad_pitch(t, c);
    char n[8];
    if (!c_tanks(t) || !c_shift() || C.del.down)
        return 0;
    C.shift.used = 1, C.bk_front[t] = (uint8_t)(c + 1);
    m_note_name(p < 0 ? 0 : p, n);
    say("Tank %d, %s", c + 1, n);
    return 1;
}
