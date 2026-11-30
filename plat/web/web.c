/* SPDX-License-Identifier: MPL-2.0 */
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
EXPORT const fd_reply *w_reply(void) { return &g_reply; }
EXPORT unsigned w_rev(void) { return fd_rev(); }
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
void fd_host_sounds(void)
{
    int t, s;
    for (t = 0; t < FD_NT; t++) {
        for (s = 0; s < 16; s++) {
            char keep[160];
            int which = P.t[t].type == TY_KIT ? s : 16;
            memcpy(keep, P.t[t].slot[s].path, sizeof keep);
            if (!strncmp(keep, "builtin:", 8))
                which = atoi(keep + 8);
            else if (w_load_hook && keep[0] && P.t[t].slot[s].src != SRC_DRUM && w_load_hook(t, s, keep))
                continue;                               /* its file was found and read */
            d_sample_builtin(t, s, which);
            if (P.t[t].slot[s].src == SRC_DRUM)         /* a drum synth pad keeps its preset's name */
                memcpy(P.t[t].slot[s].path, keep, sizeof keep);
            else if (keep[0] && strncmp(keep, "builtin:", 8)) {
                memcpy(P.t[t].slot[s].path, keep, sizeof keep);     /* a sound this engine does not hold: the built-in one
                                                                       plays, and the project goes on naming the missing one */
                d_sample_missing(t, s, 1);
            }
        }
        Q.tr[t].clip = -1, Q.tr[t].queued = -1;
    }
}
EXPORT void w_init(void)
{
    m_project_init(&P);
    m_demo();
    d_init();
    q_init();
    fd_host_sounds();
    x_settle();
}

EXPORT float *w_render(int frames)
{
    if (frames > 128)
        frames = 128;
    q_process(g_out, g_out + 128, frames);
    return g_out;
}




/* ------------------------------------------------------------------ the top bar: the project as a file, undo, record, the key */
static char *g_save;
static size_t g_saven;
/* the project as its file's text: w_save then w_savelen bytes from the pointer it gave */
EXPORT char *w_save(void) { free(g_save); g_saven = 0; g_save = st_to_text(&P, &g_saven); return g_save; }
EXPORT int w_savelen(void) { return g_save ? (int)g_saven : 0; }
