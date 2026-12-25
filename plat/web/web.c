/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Feverdream in the browser: the core's model, sound and sequencer as one WebAssembly module, run inside an
 * AudioWorklet (web/js/worklet.js). The page has its own screen and controls, so the Move's control layer, screen and
 * lights (ctl.c, ui.c, leds.c) are left out. Everything here is called from the audio thread: the worklet takes the
 * page's commands between blocks, so no lock is needed. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmd.h"
#include "core.h"
#include "device.h"
#include "multi.h"
#include "view.h"

#define EXPORT __attribute__((used, visibility("default")))

/* Everything that changes the project comes in as a command (core/cmd.h): the 32-byte record is written at w_cmdbuf,
 * its blob if it has one at w_blob(n), then w_cmd. The reply is kept where w_reply points until the next one. What is
 * the page reads back to draw from is core/view.c, which any host can serve. */
static fd_cmd g_cmd;
static fd_reply g_reply;
static void *g_blob;
static int g_blobcap;
EXPORT fd_cmd *w_cmdbuf(void) { return &g_cmd; }
EXPORT void *w_blob(int n)
{
    if (n > g_blobcap) {
        free(g_blob);
        g_blob = malloc((size_t)n + 4);
        g_blobcap = g_blob ? n : 0;
    }
    return g_blob;
}
EXPORT int w_cmd(const fd_cmd *k, const void *blob, int nblob) { return fd_cmd_apply(k, blob, nblob, &g_reply); }
/* the reply, 88 bytes, little-endian (core/cmd.h fd_reply; docs/M0-AUDIT.md 488): seq u32 at +0, rev u32 at +4, result i32 at +8,
 * code i32 at +12 (core/cmd.h FD_OK, FD_E_*), then the words at +16, NUL-ended, empty when it was done */
EXPORT const fd_reply *w_reply(void) { return &g_reply; }
/* what a recording does to the command at w_cmdbuf, by the engine's one rule (core/rec_rule.c, docs/M0-AUDIT.md 497): 0 nothing stands in its way, 1 refused
 * (code 2), 2 taken with nothing to do, 3 a recording ends first. It changes nothing */
EXPORT int w_rec_rule(void) { return rec_rule(&g_cmd); }
EXPORT unsigned w_rev(void) { return fd_rev(); }
EXPORT unsigned w_epoch(void) { return fd_epoch(); }     /* the project's epoch: one more each time it is replaced (488) */
/* what changed since this was last asked, as text for a client's copy of the project (core/store.c): 0 when nothing
 * did; else w_deltalen bytes from the pointer it gave */
static char *g_delta;
static size_t g_deltan;
EXPORT char *w_delta(void) { free(g_delta); g_deltan = 0; g_delta = fd_delta_text(&g_deltan); return g_delta; }
EXPORT int w_deltalen(void) { return g_delta ? (int)g_deltan : 0; }

/* what the left-out parts of the core would have supplied */
void fd_host_sounds(void);
/* the core's lock: nothing where one thread does everything (the page's audio thread, the checks); a host with a
 * second thread supplies its own (tools/host.c), as the Move's does (core/app.c) */
__attribute__((weak)) void app_lock(void) {}
__attribute__((weak)) void app_unlock(void) {}
void st_mark(void) {}
void say(const char *fmt, ...) { (void)fmt; }
void say_view(void) {}

static float g_out[256];        /* left then right, a block of 128 */

/* every pad's sound, from what the project says it holds: one of the built-in samples, or a drum synth. A sample that
 * came from a file is not in the project, so its pad falls back to the built-in one */
int (*w_load_hook)(int t, int slot, const char *ref);   /* a host with files (tools/host.c) reads a sound's file through this; the page's engine has none */
/* one track's sounds, from what the project says each of its places holds */
static void slot_sound(int t, int s)
{
    char keep[160];
    int which = P.t[t].type == TY_KIT ? s & 15 : 16;
    memcpy(keep, P.t[t].slot[s].path, sizeof keep);
    if (s == 0 && mu_is_file(keep))                     /* a MULTI's instrument is named there: the page hands it over (w_multi_*) */
        return;
    if (P.t[t].type == TY_SYNTH && P.t[t].engine == EN_ZONES)  /* a ZONES track's places name its zones' sounds: the page hands them over too */
        return;
    if (!keep[0] && P.t[t].type == TY_SYNTH) {          /* a synth track names no sound, but for an ELASTICAT that has been given one (docs/M0-AUDIT.md 103) */
        d_sample_none(t, s);
        return;
    }
    if (!keep[0] && P.t[t].type == TY_KIT && P.t[t].slot[s].src != SRC_DRUM) {      /* a kit's pad that holds nothing */
        d_sample_none(t, s);
        return;
    }
    if (!strncmp(keep, "builtin:", 8))
        which = atoi(keep + 8);
    else if (w_load_hook && keep[0] && P.t[t].slot[s].src != SRC_DRUM && w_load_hook(t, s, keep))
        return;                                         /* its file was found and read */
    d_sample_builtin(t, s, which);
    if (P.t[t].slot[s].src == SRC_DRUM)                 /* a drum synth pad keeps its preset's name */
        memcpy(P.t[t].slot[s].path, keep, sizeof keep);
    else if (keep[0] && strncmp(keep, "builtin:", 8)) {
        memcpy(P.t[t].slot[s].path, keep, sizeof keep); /* a sound this engine does not hold: the built-in one
                                                           plays, and the project goes on naming the missing one */
        d_sample_missing(t, s, 1);
    }
}
/* one place's sound again: a preset was put on a pad */
void fd_host_slot_sound(int t, int slot) { slot_sound(t, slot & (FD_NPAD - 1)); }
void fd_host_track_sounds(int t)
{
    int s;
    for (s = 0; s < FD_NPAD; s++)
        slot_sound(t, s);
}
void fd_host_sounds(void)
{
    int t;
    for (t = 0; t < FD_NT; t++) {
        fd_host_track_sounds(t);
        Q.tr[t].clip = -1, Q.tr[t].queued = -1;
    }
    q_sx_home();                                        /* (the strips: the project's chosen clips, review 7) */
}
/* ------------------------------------------------------------------ devices from outside, in the page's engine
 * (docs/M0-AUDIT.md 26). In a browser a device from outside is a WebAssembly module of its own, with its own memory:
 * it cannot be linked into this one. So this engine holds a stand-in for each: an effect whose whole state is a
 * handle, and whose call asks the page to run the real one. The page supplies these calls (web/js/extdev.js); they are
 * the only things this module takes from outside. The page reads a device's description out of the device's module
 * and hands it here as text, w_ext_add, and from then on the device is registered like any other (devices.c).
 *
 * Built for anything but a browser (the checks' tools, the desk host) there is no page: the calls are not there
 * and w_ext_add refuses. Those hosts load a device as a native library instead (core/load.c). */
#ifdef __EMSCRIPTEN__
#define IMPORT(name) __attribute__((import_module("env"), import_name(#name)))
IMPORT(fd_ext_new) int fd_ext_new(int dev);                                             /* a fresh state of that device, in its own memory: its handle */
IMPORT(fd_ext_free) void fd_ext_free(int dev, int handle);
/* x: the context as the engine has it (device.h, fd_fxctx; fd_inctx below): the page copies what is in it, the rate the engine runs at, the tempo and the clock */
IMPORT(fd_ext_fx) void fd_ext_fx(int dev, int handle, const float *v, const fd_fxctx *x, float *l, float *r, int n);
IMPORT(fd_ext_meter) float fd_ext_meter(int dev, int handle);
/* an instrument's: a note (op 1 begins, 0 ends, 2 all end, 3 a step's locks with no note), and n frames of its sound added to l and r.
 * lockw: FD_NINSTV bits, a value each, and lockv what each is locked at (device.h, fd_noteon); x: its context, x->v its values */
IMPORT(fd_ext_note) void fd_ext_note(int dev, int handle, int op, int pitch, int vel, int slide, const uint32_t *lockw, const float *lockv, const fd_inctx *x, int chan);
IMPORT(fd_ext_render) int fd_ext_render(int dev, int handle, const fd_inctx *x, float *l, float *r, int n);
/* a MIDI effect's (docs/M0-AUDIT.md 806): a stretch of time, as device.h's run; nin -1: its reset, and the rest is nothing */
IMPORT(fd_ext_midi) int fd_ext_midi(int dev, int handle, const fd_mictx *x, const fd_midiev *in, int nin, fd_midiev *out, int cap);

typedef struct { int handle; } ext_t;                   /* all zeros: no state made yet */
static void ext_run(int dev, void *state, const float *v, const fd_fxctx *x, float *l, float *r, int n)
{
    ext_t *z = state;
    if (!z->handle && !(z->handle = fd_ext_new(dev)))
        return;                                         /* the page could not make one: the sound passes */
    fd_ext_fx(dev, z->handle, v, x, l, r, n);
}
static float ext_meter(int dev, const void *state) { const ext_t *z = state; return z->handle ? fd_ext_meter(dev, z->handle) : 1; }
static void ext_on(int dev, void *state, const fd_inctx *x, const fd_noteon *q)
{
    ext_t *z = state;
    if (!z->handle && !(z->handle = fd_ext_new(dev)))
        return;
    if (q->lockw)
        fd_ext_note(dev, z->handle, 1, q->pitch, q->vel, q->slide, q->lockw, q->lockv, x, q->chan);
    else {                                              /* (the engine gives lockw always; the first word alone, should it not) */
        const uint32_t w[FD_NINSTV / 32] = { q->lockmask };
        fd_ext_note(dev, z->handle, 1, q->pitch, q->vel, q->slide, w, q->lockv, x, q->chan);
    }
}
static void ext_off(int dev, void *state, const fd_inctx *x, int pitch) { const ext_t *z = state; if (z->handle) fd_ext_note(dev, z->handle, 0, pitch, 0, 0, 0, 0, x, 0); }
static void ext_alloff(int dev, void *state) { const ext_t *z = state; if (z->handle) fd_ext_note(dev, z->handle, 2, 0, 0, 0, 0, 0, 0, 0); }
static void ext_lockw(int dev, void *state, const uint32_t *bits, const float *lockv) { const ext_t *z = state; if (z->handle) fd_ext_note(dev, z->handle, 3, 0, 0, 0, bits, lockv, 0, 0); }
static int ext_render(int dev, void *state, const fd_inctx *x, float *l, float *r, int n) { const ext_t *z = state; return z->handle ? fd_ext_render(dev, z->handle, x, l, r, n) : 0; }
static int ext_midi(int dev, void *state, const fd_mictx *x, const fd_midiev *in, int nin, fd_midiev *out, int cap)
{
    ext_t *z = state;
    int i, n = 0;
    if (z->handle || (z->handle = fd_ext_new(dev)))
        return fd_ext_midi(dev, z->handle, x, in, nin, out, cap);
    for (i = 0; i < nin && n < cap; i++)                /* the page could not make one: everything passes */
        if (in[i].st < 0xF0)
            out[n++] = in[i];
    return n;
}
static void ext_mreset(int dev, void *state) { const ext_t *z = state; if (z->handle) fd_ext_midi(dev, z->handle, 0, 0, -1, 0, 0); }
/* a call is handed only its state, so each stand-in has calls of its own that know which device they stand for */
#define ONE(i) static void run##i(void *s, const float *v, const fd_fxctx *x, float *l, float *r, int n) { ext_run(i, s, v, x, l, r, n); } \
               static float meter##i(const void *s) { return ext_meter(i, s); } \
               static void on##i(void *s, const fd_inctx *x, const fd_noteon *q) { ext_on(i, s, x, q); } \
               static void off##i(void *s, const fd_inctx *x, int pitch) { ext_off(i, s, x, pitch); } \
               static void alloff##i(void *s) { ext_alloff(i, s); } \
               static int render##i(void *s, const fd_inctx *x, float *l, float *r, int n) { return ext_render(i, s, x, l, r, n); } \
               static void lockw##i(void *s, const uint32_t *b, const float *lv) { ext_lockw(i, s, b, lv); } \
               static int midi##i(void *s, const fd_mictx *x, const fd_midiev *in, int nin, fd_midiev *out, int cap) { return ext_midi(i, s, x, in, nin, out, cap); } \
               static void mreset##i(void *s) { ext_mreset(i, s); }
ONE(0) ONE(1) ONE(2) ONE(3) ONE(4) ONE(5) ONE(6) ONE(7) ONE(8) ONE(9) ONE(10) ONE(11) ONE(12) ONE(13) ONE(14) ONE(15) ONE(16) ONE(17) ONE(18) ONE(19) ONE(20) ONE(21) ONE(22) ONE(23)
#define TWO(i) { run##i, meter##i, on##i, off##i, alloff##i, render##i, lockw##i, midi##i, mreset##i }
static const struct {
    void (*run)(void *, const float *, const fd_fxctx *, float *, float *, int);
    float (*meter)(const void *);
    void (*on)(void *, const fd_inctx *, const fd_noteon *);
    void (*off)(void *, const fd_inctx *, int);
    void (*alloff)(void *);
    int (*render)(void *, const fd_inctx *, float *, float *, int);
    void (*lockw)(void *, const uint32_t *, const float *);
    int (*midi)(void *, const fd_mictx *, const fd_midiev *, int, fd_midiev *, int);
    void (*mreset)(void *);
} CALLS[FD_NEXT] = {
    TWO(0), TWO(1), TWO(2), TWO(3), TWO(4), TWO(5), TWO(6), TWO(7), TWO(8), TWO(9), TWO(10), TWO(11), TWO(12), TWO(13), TWO(14), TWO(15), TWO(16), TWO(17), TWO(18), TWO(19),
    TWO(20), TWO(21), TWO(22), TWO(23) };
#define XNV FD_NINSTV                                   /* the most values a device from outside has: an instrument's */
static fd_fxclass XCLS[FD_NEXT];
static fd_inclass XIN[FD_NEXT];
static fd_miclass XMI[FD_NEXT];
static fd_devdesc XDESC[FD_NEXT];
static fd_valdesc XVAL[FD_NEXT][XNV];
static const char *XCHOICE[FD_NEXT][XNV][32];
static char XTEXT[FD_NEXT][16384];                       /* a description's own text, kept: everything above points into it */
static int g_next_ext;
static char g_extwhy[160];
static void ext_drop(const fd_fxclass *c, void *state)
{
    if (c >= XCLS && c < XCLS + FD_NEXT && ((ext_t *)state)->handle)
        fd_ext_free((int)(c - XCLS), ((ext_t *)state)->handle);
}
static void ext_drop_in(const fd_inclass *c, void *state)
{
    if (c >= XIN && c < XIN + FD_NEXT && ((ext_t *)state)->handle)
        fd_ext_free((int)(c - XIN), ((ext_t *)state)->handle);
}
static void ext_drop_mi(const fd_miclass *c, void *state)
{
    if (c >= XMI && c < XMI + FD_NEXT && ((ext_t *)state)->handle)
        fd_ext_free((int)(c - XMI), ((ext_t *)state)->handle);
}
/* the next field of a line, ended where its tab was; the line moves on past it */
static char *field(char **at)
{
    char *s = *at, *e = s;
    while (*e && *e != '\t' && *e != '\n')
        e++;
    *at = *e == '\t' ? e + 1 : e;
    if (*e == '\t')
        *e = 0;
    return s;
}
/* A device from outside, described as text: a line "uid TAB name TAB say TAB cost TAB meter TAB what TAB version TAB
 * flags TAB lock TAB takes" (what: 0 an effect, 1 an instrument, 2 a MIDI effect; version and flags as device.h's fd_devdesc
 * has them, takes as its fd_miclass), then a line a value,
 * "id TAB name TAB label TAB kind TAB min TAB max TAB def TAB curve TAB unit TAB choice|choice|..". Returns the number
 * the page is to know it by in those calls, or -1, and then w_ext_why says why. */
EXPORT int w_ext_add(const char *text)
{
    const int k = g_next_ext;
    fd_devdesc *d = &XDESC[k < FD_NEXT ? k : 0];
    char *line, *next;
    int nv = 0, meter, what, lock;
    uint32_t takes;
    g_extwhy[0] = 0;
    if (k >= FD_NEXT || !text || strlen(text) >= sizeof XTEXT[0]) {
        snprintf(g_extwhy, sizeof g_extwhy, "no room for another device from outside, or its description is too long");
        return -1;
    }
    snprintf(XTEXT[k], sizeof XTEXT[k], "%s", text);
    line = XTEXT[k];
    next = strchr(line, '\n');
    if (next) *next++ = 0;
    memset(d, 0, sizeof *d);
    d->api = FD_DEVICE_API;
    d->uid = field(&line), d->name = field(&line), d->say = field(&line), d->cost = (uint8_t)atoi(field(&line)), meter = atoi(field(&line));
    what = atoi(field(&line));
    d->version = (uint32_t)strtoul(field(&line), 0, 10), d->flags = (uint32_t)strtoul(field(&line), 0, 10), lock = atoi(field(&line)), takes = (uint32_t)strtoul(field(&line), 0, 10);
    for (line = next; line && *line && nv < XNV; line = next) {
        fd_valdesc *q = &XVAL[k][nv];
        char *ch;
        int nc = 0;
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        memset(q, 0, sizeof *q);
        q->id = (uint8_t)atoi(field(&line)), q->name = field(&line), q->label = field(&line), q->kind = (uint8_t)atoi(field(&line));
        q->min = (float)atof(field(&line)), q->max = (float)atof(field(&line)), q->def = (float)atof(field(&line));
        q->curve = (uint8_t)atoi(field(&line)), q->unit = (uint8_t)atoi(field(&line));
        for (ch = field(&line); q->kind == FD_V_CHOICE && ch && *ch && nc < 32; nc++) {       /* a choice's words, parted by bars */
            char *bar = strchr(ch, '|');
            XCHOICE[k][nv][nc] = ch;
            if (bar) *bar = 0;
            ch = bar ? bar + 1 : 0;
        }
        if (q->kind == FD_V_CHOICE) {
            if (nc != (int)q->max + 1) {
                snprintf(g_extwhy, sizeof g_extwhy, "a choice needs a word for each of its numbers");
                return -1;
            }
            q->choices = XCHOICE[k][nv];
        }
        nv++;
    }
    XCLS[k].type = 0, XCLS[k].state_size = sizeof(ext_t), XCLS[k].process = CALLS[k].run, XCLS[k].meter = meter ? CALLS[k].meter : 0;
    XIN[k].type = 0, XIN[k].state_size = sizeof(ext_t), XIN[k].note_on = CALLS[k].on, XIN[k].note_off = CALLS[k].off, XIN[k].all_off = CALLS[k].alloff, XIN[k].render = CALLS[k].render;
    XIN[k].lockw = lock ? CALLS[k].lockw : 0;           /* (it takes a step's locks with no note: by its lock call or its lockw, the page knows which) */
    d->nval = (uint8_t)nv, d->val = XVAL[k];
    XMI[k].state_size = sizeof(ext_t), XMI[k].takes = takes, XMI[k].run = CALLS[k].midi, XMI[k].reset = CALLS[k].mreset;
    if (what == 2) d->mi = &XMI[k]; else if (what) d->in = &XIN[k]; else d->fx = &XCLS[k];
    if (!r_register(d, g_extwhy, sizeof g_extwhy))
        return -1;
    x_drop_hook = ext_drop, d_drop_hook = ext_drop_in, z_drop_hook = ext_drop_mi;
    w_catalog_reset();
    return g_next_ext++;
}
EXPORT const char *w_ext_why(void) { return g_extwhy; }
#else
int w_ext_add(const char *text) { (void)text; return -1; }
const char *w_ext_why(void) { return "this engine is not in a browser: it loads a device as a native library"; }
#endif

EXPORT void w_init(void)
{
    m_project_init(&P);
    m_demo();
    rm_reset();
    if (rc_get()->state != RC_IDLE)                     /* an engine begun again in one process (the checks): a recording under way goes with the old one */
        free(rc_take());
    d_init();
    q_init();
    {   /* what the engine plays is always kept, for Grab (docs/M0-AUDIT.md 100, 130): 35 seconds of it, as the Move
         * keeps (core/app.c), which is eight bars at 64 beats a minute however far into a bar the grab is asked for */
        static float ring[2 * 35 * FD_SR];
        rc_ring(ring, 35 * FD_SR);
    }
    fd_host_sounds();
    x_settle();
}

/* The input, for the recorder (core/rec.c): w_in gives room for a block of it, the left side's 128 frames and then
 * the right's, to be filled before the w_render it belongs to. A block nobody filled is silence */
static float g_in[256];
static int g_in_ok;
EXPORT float *w_in(void) { g_in_ok = 1; return g_in; }
/* a render's stems (core/core.h d_stems): asked for once (1), each w_render after leaves them here, ten times the left's 128 frames and the right's */
static float g_stem[FD_NSTEM * 2 * 128];
static int g_stem_on;
EXPORT float *w_stems(int on) { g_stem_on = on; if (!on) d_stems(0, 0); return g_stem; }
EXPORT float *w_render(int frames)
{
    if (frames > 128)
        frames = 128;
    if (g_stem_on)
        memset(g_stem, 0, sizeof g_stem), d_stems(g_stem, 128);
    if (g_in_ok)
        rc_input(g_in, g_in + 128), g_in_ok = 0;
    q_process(g_out, g_out + 128, frames);
    return g_out;
}
/* The notes that go out as MIDI (core/seq.c): after a block, w_midioutn says how many there are and w_midiout where
 * they lie, five numbers each: the frame of that block, the three bytes, and the track (255: the clock), whose MIDI
 * To says which of the page's devices it goes to. Asking takes them */
static fd_mev g_mo[FD_NMO];
static uint16_t g_mow[FD_NMO * 5];
EXPORT int w_midioutn(void)
{
    const int n = q_midi_out_take(g_mo, FD_NMO);
    int i;
    for (i = 0; i < n; i++)
        g_mow[i * 5] = g_mo[i].frame, g_mow[i * 5 + 1] = g_mo[i].st, g_mow[i * 5 + 2] = g_mo[i].d1, g_mow[i * 5 + 3] = g_mo[i].d2, g_mow[i * 5 + 4] = (uint16_t)(g_mo[i].t < 0 ? 255 : g_mo[i].t);
    return n;
}
EXPORT const uint16_t *w_midiout(void) { return g_mow; }
/* a recording that waits to be put away is put away: the page asks between blocks. 1: there was one */
/* MULTI's instrument, handed over by the page (docs/M0-AUDIT.md 101): its text in the blob (w_blob), then each
 * recording it names as frames in the blob, then made the track's. w_multi_begin returns how many recordings it names,
 * -1 when the text is no instrument (w_multi_why says why) */
static char g_muwhy[96];
EXPORT int w_multi_begin(int t, int kind, int n)
{
    char *text = g_blob && n > 0 ? malloc((size_t)n + 1) : 0;
    int got;
    if (!text)
        return -1;
    memcpy(text, g_blob, (size_t)n), text[n] = 0;
    got = mu_begin(t, "", text, kind, g_muwhy, sizeof g_muwhy);
    free(text);
    return got;
}
EXPORT const char *w_multi_why(void) { return g_muwhy; }
EXPORT const char *w_multi_want(int t, int i) { return mu_want(t, i); }
EXPORT int w_multi_put(int t, int i, int frames, int ch, int rate)      /* the blob: the left's frames as 32-bit floats, then the right's when ch is 2 */
{
    const float *f = (const float *)g_blob;
    return f && frames > 1 ? mu_put(t, i, f, ch == 2 ? f + frames : 0, frames, rate) : 0;
}
EXPORT int w_multi_commit(int t) { return mu_commit(t); }
EXPORT void w_multi_drop(int t) { mu_drop(t); }
EXPORT const mu_info *w_multi_info(int t) { return mu_about(t); }
EXPORT int w_multi_keys(int t, uint8_t *out) { return mu_sounding(t, out); }
EXPORT int w_rec_settle(void) { return fd_rec_settle(); }
/* a place's sound, for a page that keeps its own copy of what was recorded: w_soundlen frames from the pointer */
EXPORT const float *w_sound(int t, int slot) { return d_sample_data(t, slot); }
EXPORT const float *w_soundr(int t, int slot) { return d_sample_right(t, slot); }       /* its right channel, or 0 when it has one channel (docs/M0-AUDIT.md 85) */
EXPORT int w_soundlen(int t, int slot) { return d_sample_frames(t & (FD_NT - 1), slot & (FD_NSLOT - 1)); }
EXPORT int w_soundrate(int t, int slot) { return d_sample_rate(t & (FD_NT - 1), slot & (FD_NSLOT - 1)); }     /* the rate its frames are at */




/* ------------------------------------------------------------------ the top bar: the project as a file, undo, record, the key */
static char *g_save;
static size_t g_saven;
/* the project as its file's text: w_save then w_savelen bytes from the pointer it gave */
EXPORT char *w_save(void) { free(g_save); g_saven = 0; g_save = st_to_text(&P, &g_saven); return g_save; }
EXPORT int w_savelen(void) { return g_save ? (int)g_saven : 0; }
