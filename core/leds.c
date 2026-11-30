/* The lights (docs/DESIGN.md 3.2): a function from the focus record, the model and the transport to a colour a
 * control, sent only where it changed (app.c). A control with nothing to do is dark (rules R1, R3, R4). */
#include <math.h>
#include <string.h>

#include "ctl.h"

static uint8_t white(int on) { return (uint8_t)(on ? 124 : 16); }

static uint8_t pad_led(int pad, int blink)
{
    const int t = C.trk, r = pad / 8, col = pad % 8;
    const fd_track *k = &P.t[t];
    const fd_clip *c = c_clip();
    int pitch, hs[16], nh, idx[FD_CHORD], n, i;
    if (C.ov)
        return C_OFF;
    if (C.sampling) {                                   /* Sampling Mode: the left sixteen are the track's clips, pink: each can take a
                                                           recording. The chosen one is white; the one being recorded into is red,
                                                           pulsing while it waits for its bar. The right sixteen have no job */
        const int sc = c_samp_clip(pad);
        const fd_rec *q = rc_get();
        if (sc < 0)
            return C_OFF;
        if (c_rec_busy() && q->t == t && q->c == sc)
            return q->state == RC_WAIT ? (blink ? C_RED : C_DRED) : C_RED;
        return sc == k->clip_sel ? C_WHITE : C_PINK;
    }
    if (C.mode == MODE_SESSION) {
        const int tt = col, sc = C.scene_top + 3 - r;
        const fd_play *p = &Q.tr[tt];
        const int used = P.t[tt].clip[sc].used;
        if (C.ccb_has && C.ccb_t == tt && C.ccb_c == sc && C.copy.down)
            return blink ? C_WHITE : FD_TRACK_COL[tt];
        if (Q.playing && p->queued == sc)
            return blink ? C_GREEN : C_DGREEN;                          /* queued: pulsing green */
        if (Q.playing && p->clip == sc && p->queued != -1)
            return blink ? FD_TRACK_COL[tt] : FD_TRACK_DIM[tt];         /* about to stop */
        if (p->clip == sc && used)
            return Q.playing ? (blink ? C_WHITE : FD_TRACK_COL[tt]) : C_WHITE;
        if (used)
            return FD_TRACK_COL[tt];
        return P.t[tt].clip_sel == sc && tt == t ? C_DGREY : C_OFF;
    }
    if (c_loop_mode()) {
        if (r <= 1) {
            const int kk = (1 - r) * 8 + col + 1, ll = m_clip_lastlen(c);
            if (c->feel && (kk - 1) % 4 == 3)
                return C_OFF;
            return kk == ll ? C_WHITE : kk < ll ? FD_TRACK_COL[t] : C_DGREY;
        }
        if (r == 2)
            return col == c->speed ? C_WHITE : C_BLUE;
        return col == 6 + c->feel ? C_WHITE : col >= 6 ? C_BLUE : C_OFF;
    }
    pitch = c_pad_pitch(t, pad);
    if (pitch < 0)
        return C_OFF;
    if (C.padpitch[pad] >= 0)
        return C_WHITE;
    nh = c_held_steps(hs);
    if (nh) {                                           /* a held step shows its notes in white */
        n = m_step_notes(c, hs[0], idx);
        for (i = 0; i < n; i++)
            if (c->n[idx[i]].pitch == pitch && (k->type != TY_KIT || col < 4))
                return C_WHITE;
    }
    if (k->type == TY_KIT) {
        if (col < 4)
            return (r * 4 + col) == k->pad_sel ? FD_TRACK_COL[t] : FD_TRACK_DIM[t];
        return (r * 4 + col - 4) >= 12 ? C_LGREY : C_GREY;
    }
    if (((pitch - P.root) % 12 + 12) % 12 == 0)
        return FD_TRACK_COL[t];
    if (k->layout == LY_KEYS)
        return (r & 1) ? C_DGREY : m_in_scale(pitch) ? C_LGREY : C_GREY;
    return m_in_scale(pitch) ? C_LGREY : C_DGREY;
}

static uint8_t step_led(int i, int blink, int fast)
{
    const int t = C.trk;
    const fd_clip *c = c_clip();
    (void)fast;
    if (C.ov || C.sampling)
        return C_OFF;
    if (C.mode == MODE_SESSION) {
        const int tt = i / 2;
        if (i & 1)
            return Q.tr[tt].clip >= 0 && P.t[tt].clip[Q.tr[tt].clip].used ? C_GREY : C_OFF;
        if (C.step[i].down)
            return C_WHITE;
        return P.t[tt].solo ? C_BLUE : tt == t ? C_WHITE : P.t[tt].mute ? FD_TRACK_DIM[tt] : FD_TRACK_COL[tt];
    }
    if (C.loop_latch || (C.loop.down && (C.loop.held || C.loop.used) && !Q.fill)) {     /* the steps are the pages */
        const int e = m_clip_end(c);
        if (C.step[i].down)
            return C_WHITE;
        if (i >= c->pages)
            return C.ghost && i == C.spage[t] ? (blink ? C_WHITE : C_DGREY) : C_OFF;
        if (i == q_page(t) && blink)
            return C_GREEN;
        if (i == C.spage[t])
            return C_WHITE;
        return i >= c->la && i <= e ? FD_TRACK_COL[t] : FD_TRACK_DIM[t];
    }
    {
        const int s = C.spage[t] * 16 + i, a = c->la * 16, in = s >= a && s < a + c->len;
        if (c_step_dead(t, c, s))                       /* a step with no job is dark (R3) */
            return C_OFF;
        if (C.step[i].down)
            return C.step[i].held ? FD_TRACK_COL[t] : C_WHITE;
        if (s == q_step(t))
            return C_GREEN;
        if (C.cb_clip == t * FD_NC + P.t[t].clip_sel && ((C.cb_mark[s / 32] >> (s % 32)) & 1u) && blink)
            return C_OFF;
        if (c_step_on(t, c, s))
            return in ? C_WHITE : C_LGREY;
        if (m_step_locks(c, s) || c->t[s].func)
            return FD_TRACK_COL[t];
        if (C.spage[t] >= c->pages)
            return C_DGREY;
        return in ? FD_TRACK_DIM[t] : C_DGREY;
    }
}

void leds_update(uint32_t now)
{
    const int blink = (int)((now / 250u) & 1u), fast = (int)((now / 90u) & 1u), t = C.trk;
    const int shift = c_shift() && !(C.toggle.down && !C.toggle.held && !C.toggle.used);
    fd_target g;
    int i;
    for (i = 0; i < 32; i++)
        led_send(0, N_PAD0 + i, pad_led(i, blink));
    for (i = 0; i < 16; i++) {
        led_send(0, N_STEP0 + i, step_led(i, blink, fast));
        /* the icon under a step: lit when the step is a function (R6) */
        led_send(1, CC_STEP_ICON0 + i, (uint8_t)(shift && !C.ov && c_shift_live(i) ? 124 : 0));
    }
    for (i = 0; i < 8; i++) {                           /* a knob in use is lit (R4), as bright as its value */
        static const uint8_t LV[4] = { C_DGREY, C_GREY, C_LGREY, C_WHITE };
        float v;
        int k;
        if (C.ov == OV_TOOLS) {                         /* the Tools belt: knob 1 is how much, where the tool has a how much */
            led_send(1, CC_KNOB1 + i, (uint8_t)(i == 0 && c_tool_has_amount(C.ov_sel) ? C_WHITE : C_OFF));
            continue;
        }
        if (!c_target(i, &g)) {
            led_send(1, CC_KNOB1 + i, C_OFF);
            continue;
        }
        v = par_norm(g.p, c_target_get(&g));
        if (g.dv == DV_SOUND && !c_held_steps(0) && !C.touch[i])   /* as the sound has it: modulation pulses it */
            v = par_norm(g.p, d_live(g.track, g.p->id));
        if (g.p->curve == CV_BI || g.p->unit == U_PAN)  /* from the middle: dimmest there, brighter either way */
            v = fabsf(v - 0.5f) * 2;
        k = (int)(v * 4);
        led_send(1, CC_KNOB1 + i, LV[k < 0 ? 0 : k > 3 ? 3 : k]);
    }
    for (i = 0; i < 4; i++) {
        uint8_t v;
        if (C.mode == MODE_SESSION) {
            const int sc = C.scene_top + i;
            int tt, any = 0;
            for (tt = 0; tt < FD_NT; tt++)
                any |= P.t[tt].clip[sc].used;
            v = c_scene_playing(sc) ? C_GREEN : any ? C_GREY : C_OFF;
        } else {
            const int bank = shift ? !C.bank : C.bank, tt = bank * 4 + i;     /* Shift held: the other bank's colours */
            if (C.trkb[i].down && !shift) v = C_WHITE;
            else if (P.t[tt].solo) v = C_BLUE;
            else if (tt == t) v = C_WHITE;
            else if (t % 4 == i && !shift) v = C_LGREY;                       /* selected, in the other bank */
            else v = P.t[tt].mute ? FD_TRACK_DIM[tt] : FD_TRACK_COL[tt];
        }
        led_send(1, CC_TRACK1 - i, v);
    }
    led_send(1, CC_SHIFT, white(C.shift.down || C.shift_latch));
    led_send(1, CC_MODE, white(C.mode == MODE_SESSION || C.toggle.down));
    led_send(1, CC_BACK, (uint8_t)(C.ov || C.mixer || C.trig_view || C.pads_view || C.loop_latch || (C.mode == MODE_NOTE && C.indev[t]) ? 64 : 6));
    led_send(1, CC_CAPTURE, 0);
    /* Sampling: lit while its mode is up, red while a recording runs; dim on an audio track, where it has a job (R4) */
    led_send(1, CC_SAMPLE, (uint8_t)(c_rec_busy() ? C_RED : C.sampling ? C_WHITE : P.t[t].type == TY_AUDIO ? C_DGREY : C_OFF));
    led_send(1, CC_MUTE, white(C.mute.down || P.t[t].mute));
    led_send(1, CC_COPY, white(C.copy.down || (C.cb_armed && blink)));
    led_send(1, CC_DELETE, white(C.del.down));
    led_send(1, CC_UNDO, 16);
    led_send(1, CC_LOOP, (uint8_t)(C.mode != MODE_NOTE ? 0 : Q.fill ? (fast ? 124 : 16) : C.loop_latch ? 124 : C.loop.down ? 64 : 16));
    {
        const int kit = P.t[t].type == TY_KIT && C.mode == MODE_NOTE && !c_held_steps(0);
        led_send(1, CC_PLUS, (uint8_t)(kit ? 0 : 16));
        led_send(1, CC_MINUS, (uint8_t)(kit ? 0 : 16));
    }
    led_send(1, CC_LEFT, (uint8_t)(C.mode == MODE_SESSION ? (t > 0 ? 16 : 0) : C.spage[t] > 0 ? 16 : 0));
    led_send(1, CC_RIGHT, (uint8_t)(C.mode == MODE_SESSION ? (t < FD_NT - 1 ? 16 : 0) : C.spage[t] < FD_NPAGE - 1 ? 16 : 0));
    led_send(1, CC_PLAY, (uint8_t)(Q.playing ? C_GREEN : C_GREY));
    led_send(1, CC_REC, (uint8_t)(Q.rec ? C_RED : C_DRED));
}
