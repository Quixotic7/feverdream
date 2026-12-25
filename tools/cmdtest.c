/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The command layer's own checks (docs/M0-AUDIT.md, M1): make cmd-test.
 *
 *   1. A session is built, and every command is written down as it
 *      goes by. The project is then saved as text.
 *   2. Replay: a fresh engine is given the written-down commands and nothing else. Its project must come out as
 *      the same text, byte for byte, at the same revision.
 *   3. Nothing hidden: before each command the project is saved, and after it. Then the engine is thrown back to
 *      the saved "before" (by loading that text, which is all a client could ever hand over), the command is given
 *      again, and the result must be the saved "after". A command that leaned on something outside the project,
 *      such as a step chosen by an earlier call, fails here. Undo is left out: its journal is the engine's own.
 *   4. Refusals change nothing and say why; the revision counts changes and only changes. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmd.h"
#include "scenes.h"

static int failed;
static void ok(const char *what, int pass, const char *more)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", what, more && more[0] ? "  " : "", more ? more : "");
    failed += !pass;
}

/* ---- the log */
#define NLOG 4096
static struct { fd_cmd k; void *blob; int n; } L[NLOG];
static int nl;
static void rec(const fd_cmd *k, const void *blob, int n)
{
    if (nl >= NLOG)
        return;
    L[nl].k = *k, L[nl].n = blob ? n : 0, L[nl].blob = 0;
    if (blob && n > 0) {
        L[nl].blob = malloc((size_t)n);
        memcpy(L[nl].blob, blob, (size_t)n);
    }
    nl++;
}

static int cmd(int op, int t, int c, int dv, int pad, int a, int b, int d, float v, const void *blob, int n, fd_reply *r)
{
    const fd_cmd k = { (uint16_t)op, 0, 7, (int16_t)t, (int16_t)c, (int16_t)dv, (int16_t)pad, a, b, d, v };
    return fd_cmd_apply(&k, blob, n, r);
}
#define C(op, t, c, a, b, d, v) cmd(op, t, c, -1, -1, a, b, d, v, 0, 0, 0)

static char *text(size_t *n) { return st_to_text(&P, n); }

/* a session that reaches every command at least once */
static void session(void)
{
    static char sample[24 + 4 * 2000];
    float *pcm = (float *)(void *)(sample + 24);
    int i;
    scene_everything();                                 /* a new project, notes, engines, effects, locks, a scene launched */
    cmd(FC_TRACK_NAME, 1, -1, -1, -1, 0, 0, 0, 0, "LOW END", 7, 0);
    cmd(FC_CLIP_NAME, 2, 0, -1, -1, 0, 0, 0, 0, "RISER", 5, 0);
    C(FC_UNDO_MARK, 0, 0, 0, 0, 0, 0);
    C(FC_KEY, -1, -1, 9, 3, 0, 0);
    C(FC_TEMPO, -1, -1, 0, 0, 0, 97.5f);
    C(FC_MASTER, -1, -1, 0, 0, 0, 0.62f);
    C(FC_METRONOME, -1, -1, 1, 0, 0, 0);
    C(FC_ARR_LOOP, -1, -1, 2, 6, 0, 0);
    cmd(FC_SCENE_NAME, -1, -1, -1, -1, 0, 0, 0, 0, "DROP", 4, 0);
    C(FC_TRACK_MUTE, 3, -1, 1, 0, 0, 0);
    C(FC_TRACK_SOLO, 5, -1, 1, 0, 0, 0);
    C(FC_PAD_SELECT, 0, -1, 6, 0, 0, 0);
    C(FC_PAD_SWAP, 0, -1, 2, 21, 0, 0);                 /* a kit's pads moved about: one into the second bank, one copied, one cleared (docs/M0-AUDIT.md 50) */
    C(FC_PAD_COPY, 0, -1, 21, 9, 0, 0);
    C(FC_PAD_MUTE, 0, -1, 3, 1, 0, 0);                  /* a pad muted and another soloed (docs/M0-AUDIT.md 77) */
    C(FC_PAD_SOLO, 0, -1, 4, 1, 0, 0);
    C(FC_MAP, 0, -1, SM_LEVEL, ML_MAC + 16 * 1, (int)P.t[0].slot[3].id, 0.4f);        /* values that follow a source (docs/M0-AUDIT.md 80): the kit's second macro holds pad 4's level, */
    C(FC_MACRO, 0, -1, 1, 0, 0, 0.5f);                  /* .. and is turned half way; */
    C(FC_MACRO, 0, -1, 1, 2, 0, 0);                     /* .. (its name taken away, which it had none) */
    C(FC_MAP, 0, -1, SM_TUNE, ML_RND, (int)P.t[0].slot[3].id, 0.1f);       /* its tune follows the pad's first random source, */
    C(FC_MAP, 0, -1, SM_CUT, ML_EXP + 16 * XS_WHEEL, (int)P.t[0].slot[3].id, -0.3f);       /* its filter the mod wheel, */
    C(FC_EXPR, 0, -1, XS_WHEEL, 0, 0, 0.3f);            /* .. which is moved */
    C(FC_PAD_CLEAR, 0, -1, 4, 0, 0, 0);
    C(FC_TRACK_CHOOSE, -1, -1, 3, 0, 0, 0);             /* what is chosen: a track, and a device of a track (docs/M0-AUDIT.md 49) */
    C(FC_DEVICE_CHOOSE, 3, -1, 6, 0, 0, 0);
    cmd(FC_PARAM_SET, 0, -1, DV_SOUND, 9, SM_TUNE, -1, 0, 0.71f, 0, 0, 0);     /* a named pad, not the chosen one */
    cmd(FC_PARAM_SET, 1, 0, DV_SOUND, -1, SY_RES, 7, 0, 0.83f, 0, 0, 0);       /* a lock: clip and step said in the command */
    cmd(FC_PARAM_SET, 1, 0, DV_SOUND, -1, SY_CUT, 7, 0, 0.33f, 0, 0, 0);
    cmd(FC_PARAM_SET, 1, 3, DV_SEQ, -1, CL_SPEED, -1, 0, 2, 0, 0, 0);          /* a clip that is not the chosen one */
    cmd(FC_PARAM_SET, 2, -1, DV_MIX, -1, MX_PAN, -1, 0, 0.2f, 0, 0, 0);
    cmd(FC_PARAM_SET, 0, -1, DV_DELAY, -1, FX_DL_FB, -1, 0, 0.44f, 0, 0, 0);   /* a return: the project's */
    cmd(FC_PARAM_SET, 0, -1, DV_INS1, -1, 0, -1, 0, 0.9f, 0, 0, 0);
    C(FC_PARAM_UNLOCK, 1, 0, SY_CUT, 4, 0, 0);
    cmd(FC_PARAM_SET, 1, 0, DV_INS1, -1, 0, 7, 0, 0.21f, 0, 0, 0);             /* a lock on an effect's value, the effect named by its place */
    cmd(FC_PARAM_SET, 1, 0, -1, -1, 1, 9, (int)P.t[1].id_ins[1], 0.5f, 0, 0, 0);    /* and one named by its id */
    cmd(FC_PARAM_SET, 0, 0, -1, -1, SM_TUNE, 3, (int)P.t[0].slot[5].id, 0.6f, 0, 0, 0);     /* a lock on one pad of a kit */
    cmd(FC_PARAM_SET, 2, -1, -1, -1, MX_PAN, -1, (int)P.t[2].id_mix, 0.3f, 0, 0, 0);        /* a value, its device named by id */
    C(FC_PARAM_UNLOCK, 1, 0, 1, 9, (int)P.t[1].id_ins[1], 0);
    C(FC_INSERT_SET, 6, -1, 0, IN_EQ, 0, 0);            /* another kind of effect in a place: another device (TREMOLO until it was retired: an old project opens it as MOTION) */
    C(FC_INSERT_MOVE, 6, -1, 0, 2, 0, 0);
    cmd(FC_PARAM_SET, 0, -1, -1, -1, PS_ENTRY, -1, (int)P.t[0].slot[2].sid, 2, 0, 0, 0);     /* a kit pad's routing: where it enters the effects, */
    cmd(FC_PARAM_SET, 0, -1, -1, -1, PS_CHOKE, -1, (int)P.t[0].slot[3].sid, 1, 0, 0, 0);     /* its choke group, */
    cmd(FC_PARAM_SET, 4, -1, -1, -1, PS_S2, -1, (int)P.t[4].slot[9].sid, 0.4f, 0, 0, 0);     /* its own send */
    C(FC_ROUTE, -1, -1, FD_PORT(1, PT_AU_OUT), FD_PORT(2, PT_AU_IN), 1, 0);     /* routes: a track's sound into another, its notes to a third, */
    C(FC_ROUTE, -1, -1, FD_PORT(5, PT_EV_OUT), FD_PORT(6, PT_EV_IN), 1, 0);
    C(FC_ROUTE, -1, -1, FD_PORT(3, PT_AU_OUT), FD_PORT(2, PT_AU_IN), 1, 0);
    C(FC_ROUTE, -1, -1, FD_PORT(3, PT_AU_OUT), FD_PORT(2, PT_AU_IN), 0, 0);     /* and one taken away again */
    C(FC_RETURN_SET, -1, -1, 0, 2, 0, 0);               /* return A holds the chorus now */
    C(FC_RETURN_SET, -1, -1, 1, FD_RET_INS + IN_ECF + 1, 0, 0);     /* and return B a kind of effect a chain holds: Elasticat's reverb */
    cmd(FC_PARAM_SET, 0, -1, -1, -1, 0, -1, (int)P.id_fx[1], 0.77f, 0, 0, 0);       /* its SIZE, the device named by its id */
    C(FC_TUMBLE, 5, 0, 0, 60, 0, 0);                    /* what TUMBLE plays of a clip: three notes in, one out, a seed */
    C(FC_TUMBLE, 5, 0, 0, 64, 0, 0);
    C(FC_TUMBLE, 5, 0, 0, 67, 0, 0);
    C(FC_TUMBLE, 5, 0, 1, 1, 0, 0);
    C(FC_TUMBLE, 5, 0, 3, 0, 21, 0);
    C(FC_SEQ_TYPE, 5, -1, SQ_TUMBLE, 0, 0, 0);          /* another sequencer on the track: another device */
    cmd(FC_PARAM_SET, 5, -1, -1, -1, TB_SPIN, -1, (int)P.t[5].id_seq, 0.2f, 0, 0, 0);       /* its own value, by its id */
    C(FC_STEP_TOOL, 1, 0, TL_ROTATE, -1, 2, 0);         /* the step tools: whole steps, then one row of notes */
    C(FC_STEP_TOOL, 2, 0, TL_REVERSE, -1, 0, 0);
    cmd(FC_DEVICE_NAME, 0, -1, -1, -1, 0, 0, 0, 0, "MY KIT", 6, 0);       /* the rack on track 1 called by a name of its own */
    C(FC_BAKE, 2, 0, 2, 0, 0, 0);                       /* what its sequencer plays of the clip over two bars, as plain steps */
    C(FC_STEP_TOOL, 0, 0, TL_EUCLID, 40, 5, 0);
    C(FC_STEP_TOOL, 0, 0, TL_INVERT, 41, 0, 0);
    C(FC_STEP_TOOL, 0, 0, TL_DENSITY, 41, 60, 0);
    C(FC_STEP_TOOL, 3, 0, TL_SHIFT, -1, 3, 0);
    C(FC_ENGINE, 6, -1, EN_PLUCK, 1, 0, 0);
    C(FC_INSERT_MOVE, 2, -1, 0, 3, 0, 0);
    C(FC_INSERT_SET, 3, -1, 1, IN_NONE, 0, 0);
    C(FC_INSERT_ADD, 3, -1, 0, IN_EQ, 0, 0);
    C(FC_DEVICE_POWER, 5, -1, 3, 0, 0, 0);
    C(FC_SEQ_TYPE, 4, -1, SQ_LANES, 0, 0, 0);
    C(FC_PAD_SOURCE, 0, -1, 12, SRC_DRUM, 3, 0);
    C(FC_PAD_BUILTIN, 3, -1, 0, 5, 0, 0);
    snprintf(sample, 24, "SINE 440");
    for (i = 0; i < 2000; i++)
        pcm[i] = sinf((float)i * 0.0627f) * 0.5f;
    cmd(FC_PAD_SAMPLE, 0, -1, -1, -1, 14, 0, 0, 0, sample, (int)sizeof sample, 0);
    C(FC_NOTE_TOGGLE, 7, 2, 5, 67, 0, 0);
    C(FC_NOTE_TOGGLE, 7, 2, 9, 70, 0, 0);
    C(FC_NOTE_SET, 7, 2, 5, 67, 44, 6);
    C(FC_NOTE_SET, 7, 2, 9, -1, 120, -1);
    C(FC_TRIG_SET, 7, 2, 5, 0, 55, 0);
    C(FC_TRIG_SET, 7, 2, 5, 1, 4, 0);
    C(FC_TRIG_SET, 7, 2, 9, 3, FN_JUMP, 0);
    C(FC_TRIG_SET, 7, 2, 9, 4, -3, 0);
    C(FC_NOTE_PUT, 7, 2, 12, 62, 90, 36);              /* what the Move's controls send (docs/M0-AUDIT.md 33): notes put in, changed and taken out .. */
    C(FC_NOTE_PUT, 7, 2, 12, 65, 70, 0);
    C(FC_NOTE_PUT, 7, 2, 13, 60, 100, 0);
    C(FC_NOTE_MOVE, 7, 2, 13, 60, 14 * 24 + 12, 64);    /* .. and what an editor's hand does: a note to another place and pitch, and its start pulled back */
    C(FC_NOTE_EDIT, 7, 2, 14, 64, 4, 14 * 24);
    C(FC_NOTE_EDIT, 7, 2, 12, 62, 3, -7);
    C(FC_NOTE_EDIT, 7, 2, 12, 65, 2, 69);
    C(FC_NOTE_DEL, 7, 2, 13, -1, 0, 0);
    C(FC_TRIG_SET, 7, 2, 12, 5, 1, 0);
    C(FC_TRIG_SET, 7, 2, 12, 6, 1, 0);
    C(FC_NOTE_PUT, 7, 2, 14, 55, 100, 0);
    C(FC_STEP_CLEAR, 7, 2, 14, 0, 0, 0);                /* .. a step emptied .. */
    C(FC_STEP_UNSET, 7, 2, 5, 0, -1, 0);                /* .. a step's chance let go, and its notes' own velocity .. */
    C(FC_STEP_UNSET, 7, 2, 5, 7, -1, 0);
    C(FC_CLIP_SPAN, 7, 2, 1, 40, 5, 0);                 /* .. and where the clip loops */
    C(FC_CLIP_LOOP, 7, 2, 21, 30, 0, 0);                /* .. and from a step mid-page (531) */
    C(FC_CLIP_LEN, 7, 2, 24, 0, 0, 0);
    cmd(FC_CLIP_NAME, 7, 2, -1, -1, 0, 0, 0, 0, "BELLS", 5, 0);
    C(FC_CLIP_COPY, 7, 2, 6, 4, 0, 0);
    C(FC_CLIP_OP, 6, 4, 1, 0, 0, 0);
    C(FC_CLIP_COPY, 0, 0, 0, 5, 0, 0);
    C(FC_CLIP_OP, 0, 5, 0, 0, 0, 0);
    C(FC_CLIP_COPY, 7, 2, 6, 5, 0, 0);
    C(FC_CLIP_OP, 6, 5, 2, 0, 0, 0);
    C(FC_CLIP_COPY, 7, 2, 6, 6, 0, 0);
    C(FC_CLIP_OP, 6, 6, 3, 0, 0, 0);
    C(FC_LAUNCH_AT, -1, -1, LAT_BEAT, 0, 0, 0);         /* how clips launch (docs/mockups/session/NOTES.md) .. */
    C(FC_CLIP_LAUNCH, 7, 2, 0, CM_GATE, 0, 0);
    C(FC_CLIP_LAUNCH, 7, 2, 2, CF_NEXT, 0, 0);
    C(FC_CLIP_LAUNCH, 7, 2, 3, 4, 0, 0);
    C(FC_SCENE_OP, -1, -1, 2, 0, 0, 0);                 /* .. and a scene's row copied, pasted, put in and taken out (rows the later commands leave alone) */
    C(FC_SCENE_OP, -1, -1, 12, 1, 0, 0);
    C(FC_SCENE_OP, -1, -1, 12, 2, 0, 0);
    C(FC_SCENE_OP, -1, -1, 13, 3, 0, 0);
    cmd(FC_PAD_FILE, 3, -1, -1, -1, 2, 0, 0, 0, "builtin:7", 9, 0);
    C(FC_SPEECH, -1, -1, 2, 0, 0, 0);
    C(FC_LANE_SET, 4, 0, 2, 0, 7, 0);
    C(FC_LANE_SET, 4, 0, 2, 1, 5, 0);
    C(FC_LANE_SET, 4, 0, 3, 2, DIR_REV, 0);
    C(FC_LANE_SET, 4, 0, 5, 3, 5, 0);
    C(FC_LANE_SET, 4, 0, 1, 4, 52, 0);
    C(FC_FN, 1, 0, 0, 0, LF_SWING, 0);
    C(FC_FN, 1, 0, 0, 0, LF_TRANS, 0);
    C(FC_FN, 1, 0, 3, 1, 7, 0);
    C(FC_FN, 1, 0, 4, 0, 0, 0);
    C(FC_FN, 1, 0, 2, 1, 0, 0);
    C(FC_FN, 1, 0, 5, 1, LF_VEL, 0);
    C(FC_TRACK_TYPE, 7, -1, TY_AUDIO, 0, 0, 0);         /* a track becomes an audio track: a sound into it, a clip that plays a stretch of it */
    cmd(FC_PAD_SAMPLE, 7, -1, -1, -1, 3, 0, 0, 0, sample, (int)sizeof sample, 0);
    C(FC_AUDIO_LAY, 7, -1, 32, 3, 0, 0);                /* .. and laid on the timeline (565) */
    C(FC_AUDIO_CLIP, 7, 1, 0, 3, 0, 0);
    C(FC_AUDIO_CLIP, 7, 1, 1, 0, 0, 0.25f);
    C(FC_AUDIO_CLIP, 7, 1, 2, 0, 0, 0.75f);
    C(FC_CLIP_LEN, 7, 1, 32, 0, 0, 0);
    cmd(FC_PARAM_SET, 7, -1, -1, -1, LP_MODE, -1, (int)P.t[7].id_src, LM_SLICE, 0, 0, 0);
    C(FC_INSERT_ADD, 7, -1, -1, IN_GATE, 0, 0);
    cmd(FC_PAD_SAMPLE, 7, -1, -1, -1, 9, 0, 0, 0, sample, (int)sizeof sample, 0);     /* a sound no clip plays .. */
    C(FC_SOUNDS_CLEAN, -1, -1, 0, 0, 0, 0);             /* .. is let go when the project is cleaned */
    C(FC_TRACK_TYPE, 6, -1, TY_KIT, 0, 0, 0);           /* and another a kit, with the starter sounds */
    C(FC_AUDIO_SLICE, 7, 1, 6, 5, 4 * 256 + 1, 0);      /* the second of four slices of the audio clip's stretch onto the kit's sixth pad (docs/M0-AUDIT.md 122) */
    {                                                   /* a preset into a synth and one added as an effect; a kit onto the new kit track */
        static const char PRE[] = "{\"feverdream-preset\":1,\"name\":\"A\",\"device\":{\"type\":17,\"ver\":1,\"p\":{\"2\":0.7000}}}";
        static const char FXP[] = "{\"feverdream-preset\":1,\"name\":\"B\",\"device\":{\"type\":34,\"ver\":1,\"p\":{\"0\":0.3000}}}";
        static const char KIT[] = "{\"feverdream-kit\":1,\"name\":\"K\",\"devices\":[{\"role\":\"pad\",\"at\":3,\"type\":22,\"ver\":1,\"on\":1,\"p\":{\"1\":40.0000}},"
                                  "{\"role\":\"strip\",\"at\":3,\"type\":23,\"ver\":1,\"on\":1,\"p\":{\"0\":1}},{\"role\":\"ins\",\"at\":0,\"type\":33,\"ver\":1,\"on\":1,\"p\":{\"0\":0.5000}}]}";
        cmd(FC_PRESET_LOAD, 2, -1, -1, -1, -1, 0, 0, 0, PRE, (int)sizeof PRE - 1, 0);
        cmd(FC_PRESET_LOAD, 5, -1, -1, -1, -1, 0, 0, 0, FXP, (int)sizeof FXP - 1, 0);
        cmd(FC_KIT_LOAD, 6, -1, -1, -1, 0, 0, 0, 0, KIT, (int)sizeof KIT - 1, 0);
    }
    C(FC_LAYER, 6, -1, 3, 0, 0, 0);                     /* a kit pad's layers (docs/M0-AUDIT.md 82): one more on pad 4, holding nothing; */
    C(FC_PAD_SOURCE, 6, -1, FD_NSLOT + 3, SRC_DRUM, 2, 0);            /* a third made by naming the pad past the kit's places, a drum synth; */
    C(FC_LAYER, 6, -1, 3, 3, 2, 0.5f);                  /* its level and the top of its range; the second shown; the third heard alone; */
    C(FC_LAYER, 6, -1, 3, 5, 2, 0.6f);
    C(FC_LAYER, 6, -1, 3, 2, 1, 0);
    C(FC_LAYER, 6, -1, 3, 9, 2, 0.8f);
    C(FC_LAYER, 6, -1, 3, 10, 3, 0.8f); C(FC_LAYER, 6, -1, 3, 1, 1, 0); C(FC_PREVIEW, -1, -1, 0, 0, 0, 0); C(FC_LAYER, 6, -1, 3, 11, 1, 0.3f); C(FC_PAD_STACK, 6, -1, 3, 4, 0, 0); C(FC_PAD_BAKE, 6, -1, 3, 0, 0, 0); C(FC_PAD_BAKE, 6, -1, 3, 3, 0, 0); C(FC_SAMPLE_EDIT, 6, -1, 0, 1, 0, 0);                     /* and the second taken away: the third is the second now */
    C(FC_ROUTE, -1, -1, FD_PORT(2, PT_EV_OUT), PT_MIDI_OUT, 1, 6);    /* the ends outside: a track's notes out as MIDI on a channel, */
    C(FC_ROUTE, -1, -1, PT_MIDI_IN, FD_PORT(4, PT_EV_IN), 1, 0);      /* a track that plays every note that comes in, */
    C(FC_ROUTE, -1, -1, PT_AUDIO_IN, FD_PORT(7, PT_AU_IN), 1, 1);     /* and one that hears the input's left side */
    C(FC_MIDI_IN, 2, -1, 0x93, 61, 90, 0);              /* a note from outside, and its end */
    C(FC_MIDI_IN, 2, -1, 0x83, 61, 0, 0);
    C(FC_AUDIO_FROM, 7, -1, AF_TRACK + 1, MON_AUTO, 0, 0);     /* the audio track takes its input from track 2, heard while it records (docs/M0-AUDIT.md 126) */
    C(FC_MIDI_FX, 2, -1, 1, -1, MZ_TRANSPOSE, 0);       /* a track's MIDI effects (docs/DEVICES-PLAN.md 1.1): two added, one put first, one switched off, */
    C(FC_MIDI_FX, 2, -1, 1, -1, MZ_HARMONIZE, 0);
    C(FC_MIDI_FX, 2, -1, 2, 1, 0, 0);
    C(FC_MIDI_FX, 2, -1, 3, 1, 0, 0);
    C(FC_MIDI_FX, 2, -1, 0, 1, MZ_MONO, 0);             /* one swapped for another, */
    C(FC_MIDI_FX, 2, -1, 4, 0, 0, 0);
    C(FC_MIDI_FX, 2, -1, 1, -1, MZ_ARP, 0);             /* an arp, and a step of its patterns: a TIE, and up a fifth (docs/DEVICES-PLAN.md 1.1.2) */
    cmd(FC_DEV_BLOB, 2, -1, DV_MFX1 + 2, -1, 3, 2, 0, 0, 0, 0, 0);
    cmd(FC_DEV_BLOB, 2, -1, DV_MFX1 + 2, -1, 16 + 3, 7, 0, 0, 0, 0, 0);
    C(FC_MOD, 2, -1, 1, -1, MO_LFO, 0);                 /* a track's modulators (docs/DEVICES-PLAN.md 1.2): two added, the second put first, one switched off */
    C(FC_MOD, 2, -1, 1, -1, MO_ENV, 0);
    C(FC_MOD, 2, -1, 2, 1, 0, 0);
    C(FC_MOD, 2, -1, 3, 1, 0, 0);
    C(FC_ENGINE, 2, -1, EN_QUARTET, 0, 0, 0);           /* QUARTET's REST (docs/DEVICES-PLAN.md 9.12), before ZONES takes its place */
    C(FC_QT_SEQ, 2, -1, 1, 0, 0, 0);
    C(FC_ENGINE, 2, -1, EN_ZONES, 0, 0, 0);             /* ZONES (docs/DEVICES-PLAN.md 4): two zones, one changed, a group's trigger, one copied and one taken out */
    cmd(FC_ZONE, 2, -1, -1, -1, 1, 48, 59, 0, "mine/low.wav", 12, 0);
    cmd(FC_ZONE, 2, -1, -1, -1, 1, 60, 72, 0, "mine/high.wav", 13, 0);
    cmd(FC_ZONE, 2, -1, -1, -1, 0, 1, ZF_TUNE, 0.5f, 0, 0, 0);
    cmd(FC_ZONE, 2, -1, -1, -1, 0, 1, ZF_GRP, 2, 0, 0, 0);
    cmd(FC_ZONE, 2, -1, -1, -1, 3, 2, ZG_TRIG, ZT_RR, 0, 0, 0);
    cmd(FC_ZONE, 2, -1, -1, -1, 3, 2, ZG_RFADE, 2.5f, 0, 0, 0);
    cmd(FC_ZONE, 2, -1, -1, -1, 4, 1, 0, 0, 0, 0, 0);
    cmd(FC_ZONE, 2, -1, -1, -1, 2, 0, 0, 0, 0, 0, 0);
    C(FC_AUDIO_REC, 7, 4, 1, RS_MIX, 0, 0);             /* a recording begun and dropped: what one records comes by the clock, not by a command, so none is kept here */
    C(FC_AUDIO_REC, 7, 4, 2, 0, 0, 0);
    fd_rec_settle();                                    /* the host's part: its memory let go */
    C(FC_ARR_PUT, 0, -1, 0, 8, 0, 0);
    C(FC_ARR_PUT, 1, -1, 2, 4, 0, 0);
    C(FC_ARR_PUT, 0, -1, 4, 2, 5, 0);
    C(FC_ARR_MOVE, 1, -1, 3, 8, 3, 0);
    C(FC_ARR_DEL, 0, -1, 7, 0, 0, 0);
    C(FC_ARR_LAY, 2, -1, 200, 24, 1, 4);                /* the timeline by sixteenths (docs/mockups/arranger/NOTES.md): an item half a bar in, a bar and a half long, a quarter into its clip */
    C(FC_ARR_EDIT, 2, -1, 210, 3, 216, 0);              /* .. split, its left edge moved, duplicated, made longer, moved */
    C(FC_ARR_EDIT, 2, -1, 220, 2, 218, 0);
    C(FC_ARR_EDIT, 2, -1, 200, 4, 0, 0);
    C(FC_ARR_EDIT, 2, -1, 200, 1, 12, 0);
    C(FC_ARR_EDIT, 2, -1, 300, 0, 320, 0);
    C(FC_NOTE_TOGGLE, 2, 1, 2, 62, 0, 0);               /* (a clip in the slot laid: an empty slot is refused, the design session's answer 5, 515) */
    C(FC_ARR_LAY, 2, -1, 400, 16, 1, 0);                /* .. an item made its own, its own clip changed, duplicated (a clip of its own too), and that one linked again */
    C(FC_ARR_EDIT, 2, -1, 400, 6, 0, 0);
    C(FC_NOTE_TOGGLE, 2, FD_NC, 3, 70, 0, 0);
    C(FC_ARR_EDIT, 2, -1, 400, 4, 0, 0);
    C(FC_ARR_EDIT, 2, -1, 416, 7, 0, 0);
    C(FC_ARR_GRID, -1, -1, 2, 3, 0, 0);                 /* .. the arrange view's GRID and zoom (audit 183) */
    C(FC_TRACK_COLOUR, 1, -1, 5, 0, 0, 0);              /* .. a track's colour (docs/ARRANGER-FEEDBACK-SPEC.md 2, audit 548) */
    C(FC_TRACK_ARM, 2, -1, 1, 0, 0, 0);                 /* .. a track armed as well (docs/mockups/arm/NOTES.md) */
    C(FC_STRIP_FX, -1, -1, 0, 0, IN_LOFI, 0);           /* .. an effect in return A's second place, and DRIVE on the master (docs/M0-AUDIT.md 227) */
    C(FC_STRIP_FX, -1, -1, 2, 0, IN_DRIVE, 0);
    C(FC_SCLIP, -1, -1, 1, 3, 24, 0);                   /* .. return B's clip 1 made 24 steps, a lock of its level on step 3 (docs/M0-AUDIT.md 230) */
    cmd(FC_SLOCK, -1, -1, DV_SMIX0 + 1, -1, 1, 2, 0, 0.25f, 0, 0, 0);
    C(FC_SSTEP, -1, -1, 1, 5, 0, 1);                    /* .. its step 6 put on, and its chance 50 (docs/M0-AUDIT.md 242) */
    C(FC_SSTEP, -1, -1, 1, 5, 3, 50);
    C(FC_ARR_VIEW, 1, -1, 0, 0, 0, 0);                  /* .. and how a track's lanes show: shown, PAN too, LEVEL taller */
    C(FC_ARR_VIEW, 1, -1, 1, 1, 1, 0);
    C(FC_ARR_VIEW, 1, -1, 2, 0, 36, 0);
    C(FC_ARR_LANE, 1, -1, 0, MX_LEVEL, 16, 0.5f);         /* a point of a lane on the timeline, and how a clip's lane of the mixer plays (docs/M0-AUDIT.md 154) */
    C(FC_ARR_LANE, 1, -1, 0, MX_LMUTE, 24, 1.0f);
    C(FC_LANE_MODE, 1, 0, MX_LEVEL, LANE_GLIDE, (int)P.t[1].id_mix, 0);
    /* the strips' timelines (docs/ARRANGER-STRIPS-SPEC.md 2, docs/M0-AUDIT.md 515): a return's lock clip laid, split, made its own, copied to the
     * master and moved to return B; their lanes and their view; an item moved between tracks */
    cmd(FC_PARAM_SET, FD_NT, 1, -1, -1, 0, 2, (int32_t)SX_MIX_INST(0), 0.4f, 0, 0, 0);
    C(FC_ARR_LAY, FD_NT, -1, 32, 32, 1, 0);
    C(FC_ARR_EDIT, FD_NT, -1, 40, 3, 48, 0);
    C(FC_ARR_EDIT, FD_NT, -1, 50, 6, 0, 0);
    cmd(FC_ARR_LAY, FD_NT + 2, -1, -1, FD_NT, 0, 16, 1, 0, 0, 0, 0);
    cmd(FC_ARR_EDIT, FD_NT, -1, -1, FD_NT + 1, 34, 8, 64, 0, 0, 0, 0);
    C(FC_ARR_LANE, FD_NT + 1, -1, 0, MX_PAN, 8, 0.25f);
    C(FC_ARR_LANE, FD_NT + 2, -1, 0, MX_LEVEL, 8, 0.6f);
    C(FC_ARR_VIEW, FD_NT + 1, -1, 2, MX_PAN, 40, 0);
    cmd(FC_ARR_EDIT, 2, -1, -1, 3, 216, 8, 512, 0, 0, 0, 0);
    {   /* several items, and several notes, at once (584, 585) */
        uint8_t b[5] = { 3, 0, 2, 0, 0 };
        cmd(FC_ARR_GROUP, -1, -1, -1, -1, 0, 32, 1, 0, b, 5, 0);
        if (P.t[1].clip[0].nn) {
            b[0] = P.t[1].clip[0].n[0].step, b[1] = P.t[1].clip[0].n[0].pitch, b[2] = (uint8_t)(b[1] + 1);
            cmd(FC_NOTE_GROUP, 1, 0, -1, -1, 1, 24 * 9, 0, 0, b, 3, 0);
        }
    }
    {   /* lanes of any value (516): a lane of track 2's instrument's first value a step could lock, a point in it, the mixer's PAN lane added
         * and taken out */
        int pp;
        for (pp = 0; pp < 64 && !m_lane_param(&P, 1, P.t[1].id_src, pp); pp++)
            ;
        C(FC_ARR_ALANE, 1, -1, 0, pp, (int32_t)P.t[1].id_src, 0);
        cmd(FC_ARR_LANE, 1, -1, -1, P.t[1].nal - 1, 0, 0, 40, 0.7f, 0, 0, 0);
        C(FC_ARR_ALANE, 1, -1, 0, MX_PAN, 0, 0);
        cmd(FC_ARR_ALANE, 1, -1, -1, P.t[1].nal - 1, 1, 0, 0, 0, 0, 0, 0);
        cmd(FC_ARR_VIEW, 1, -1, -1, 0, 2, 0, 300, 0, 0, 0, 0);
        C(FC_ARR_VIEW, 1, -1, 3, 0, 120, 0);                /* .. and its row taller, and a return's (550) */
        C(FC_ARR_VIEW, FD_NT, -1, 3, 0, 60, 0);
    }
    C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);                 /* every track back on its arrangement (517); the launches below take theirs to their session */
    C(FC_REC_LANES, -1, -1, 1, 0, 0, 0);                /* knob moves into the lanes (518): a value held (no Record: nothing written), a lane's points over a span */
    cmd(FC_LANE_TOUCH, 1, -1, DV_MIX, -1, 1, MX_LEVEL, 0, 0, 0, 0, 0);
    cmd(FC_LANE_TOUCH, 1, -1, DV_MIX, -1, 0, MX_LEVEL, 0, 0, 0, 0, 0);
    cmd(FC_ARR_SPAN, 1, -1, -1, 0, 0, 0, 64, 0, 0, 0, 0);
    {   /* a ramp in a lane (612), bent, from a start given */
        const float st = 0.25f;
        cmd(FC_ARR_RAMP, 1, -1, -1, 0, 16, 40, 48, 0.9f, &st, 4, 0);
    }
    C(FC_REC_LANES, -1, -1, 0, 0, 0, 0);
    C(FC_SCLIP, -1, -1, 0, 2, FD_NC, 0);                /* return A's timeline-only clip chosen, to be edited (answer 17, 519), its length set; its first again */
    C(FC_SCLIP, -1, -1, 0, 3, 12, 0);
    C(FC_SCLIP, -1, -1, 0, 2, 0, 0);
    {   /* a scene takes EVERY track and strip to its session, those with nothing in its row too (answer 12, 517) */
        char d[120];
        C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
        C(FC_SCENE, -1, -1, 15, 0, 0, 0);
        snprintf(d, sizeof d, "after scene 16 (its row empty): afol %x", P.afol);
        ok("a scene takes every track and strip to its session, whether or not its row holds their clip", P.afol == 0, d);
        C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
    }
    C(FC_SCENE, -1, -1, 0, 0, 0, 0);                    /* one track back alone (609), then all */
    C(FC_ARR_BACK, 3, -1, 0, 0, 0, 0);
    C(FC_ARR_BACK, -1, -1, 0, 0, 0, 0);
    C(FC_TIME_SHOW, -1, -1, 1, 0, 0, 0);                /* TIME in seconds (610) */
    C(FC_ARR_NEW, 4, -1, 192, 32, 0, 0);                /* a new empty clip on the timeline (613) */
    C(FC_ARR_LOOP, -1, -1, 2, 1, 0, 0);                 /* bars added under the loop, then cut (614) */
    C(FC_ARR_BARS, -1, -1, 0, 0, 0, 0);
    C(FC_ARR_LOOP, -1, -1, 3, 1, 0, 0);
    C(FC_ARR_BARS, -1, -1, 1, 0, 0, 0);
    C(FC_LAUNCH, 7, 2, 0, 0, 0, 0);
    C(FC_LAUNCH, 6, 4, 4, 0, 0, 0);
    C(FC_LAUNCH, 6, 5, 2, 0, 0, 0);
    C(FC_FILL, -1, -1, 1, 0, 0, 0);
    C(FC_AUDITION, 7, 2, 12, 0, 0, 0);
    C(FC_FILL, -1, -1, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 2, 0, 0, 0);
    C(FC_SCENE, -1, -1, 0, 0, 0, 0);
    C(FC_PAD, 1, -1, 50, 100, 0, 0);
    C(FC_PAD, 1, -1, 50, 0, 0, 0);
    C(FC_RECORD, -1, -1, 0, 0, 0, 0);
    C(FC_ARR_MODE, -1, -1, 0, 0, 0, 0);
    C(FC_STOP_ALL, -1, -1, 0, 0, 0, 0);
    C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    /* what the Move's controls were missing (docs/M0-AUDIT.md 99): a note played and not recorded, captured; a project's
     * colour; the host's own settings; a track copied onto another, its clips emptied, the track made empty; and a Grab,
     * which is refused here, where no ring keeps what was played */
    C(FC_PAD, 1, -1, 52, 100, 0, 0);
    C(FC_PAD, 1, -1, 52, 0, 0, 0);
    C(FC_CAPTURE, 1, 0, 0, 0, 0, 0);
    C(FC_PROJECT_COLOUR, -1, -1, 5, 0, 0, 0);
    C(FC_HOST_SET, -1, -1, 0, 1, 0, 0);
    C(FC_HOST_SET, -1, -1, 0, 0, 0, 0);
    C(FC_TRACK_COPY, 3, -1, 1, 0, 0, 0);
    C(FC_LOCK_REC_END, -1, -1, 0, 0, 0, 0);
    C(FC_TRACK_CLEAR, 3, -1, 1, 0, 0, 0);
    C(FC_TRACK_CLEAR, 3, -1, 0, 0, 0, 0);
    C(FC_GRAB, 6, -1, 2, 1, 0, 0);
    /* a track's MIDI From and MIDI To by device, and the control channel */
    cmd(FC_MIDI_DEV, 2, -1, -1, -1, 0, 0, 0, 0, "KEYSTEP", 7, 0);
    cmd(FC_MIDI_DEV, 2, -1, -1, -1, 1, 0, 0, 0, FD_MIDI_MOVE, 4, 0);
    C(FC_MIDI_CTL, -1, -1, 5, 0, 0, 0);
    /* an ELASTICAT, and the line after its first slice moved by hand (docs/M0-AUDIT.md 116) */
    C(FC_ENGINE, 1, -1, EN_ELASTI, 0, 0, 0);
    C(FC_EL_CUT, 1, -1, 0, 0, 0, 0.1f);
    /* a BRACKISH, thrown, nudged, taken back and kept (docs/M0-AUDIT.md 751) */
    C(FC_ENGINE, 3, -1, EN_BRACKISH, 0, 0, 0);
    C(FC_INST_ACT, 3, -1, 2, 417, 0, 0);
    C(FC_INST_ACT, 3, -1, 1, 88, 0, 0);
    C(FC_INST_ACT, 3, -1, 3, 0, 0, 0);
    C(FC_INST_ACT, 3, -1, 4, 0, 0, 0);
    /* a BAD RECEPTION, the same, and a kept pad brought back (docs/M0-AUDIT.md 808) */
    C(FC_ENGINE, 4, -1, EN_BADREC, 1, 0, 0);
    C(FC_INST_ACT, 4, -1, 2, 417, 0, 0);
    C(FC_INST_ACT, 4, -1, 4, 2, 0, 0);
    C(FC_INST_ACT, 4, -1, 1, 88, 0, 0);
    C(FC_INST_ACT, 4, -1, 3, 0, 0, 0);
    C(FC_INST_ACT, 4, -1, 5, 2, 0, 0);
    /* notes with shapes (docs/M0-AUDIT.md 809): the track's for new ones, a note put in with it, its values, a first pressure and its mapping, one put in whole */
    C(FC_SHAPE_DEF, 1, -1, 0, 0, NB_START, -2.5f);
    C(FC_NOTE_PUT, 1, 6, 0, 60, 100, 0);
    C(FC_NOTE_PUT, 1, 6, 4, 64, 100, 0);
    C(FC_NOTE_SHAPE, 1, 6, 0, 60, NB_END, 7);
    C(FC_NOTE_SHAPE, 1, 6, 0, -1, NB_CURVE, -40);
    C(FC_NOTE_SHAPE, 1, 6, 0, -1, NB_PRESS1, 80);
    C(FC_NOTE_SHAPE, 1, 6, 4, 64, NB_NEXT, 1);
    {
        const uint8_t b[18] = { 8, 0, 67, 90, 24, 0, 0, 0, 0, 241, 255, 128 + 30, 60, 12, 0, 226, 5, 50 };
        cmd(FC_NOTE_GROUP, 1, 6, -1, -1, 4, 0, 0, 0, b, 18, 0);
    }
    /* a clip held and pasted, as the page's copy and paste by the keys (docs/PAGE-CLIPS-SPEC.md 2, docs/M0-AUDIT.md 366) */
    C(FC_CLIP_HOLD, 2, 0, 0, 0, 0, 0);
    C(FC_CLIP_PUT, 2, 13, 0, 0, 0, 0);
    /* a clip dragged to another slot, as the page's drag (docs/PAGE-CLIPS-SPEC.md 1, docs/M0-AUDIT.md 369) */
    C(FC_CLIP_MOVE, 2, 13, 2, 14, 0, 0);
    /* last, a new clip recorded into an empty slot (docs/PAGE-CLIPS-SPEC.md 3, docs/M0-AUDIT.md 365). Its end (Record off, the clock stopped)
     * cuts it by how far its recording got, which is the engine's running state, not the project's, as the notes Record writes are: so
     * nothing after it here ends it */
    C(FC_REC_TL, 5, -1, 0, 0, 0, 0);                    /* notes onto track 6's timeline (616): it starts the clock, its item from the playhead */
    C(FC_REC_CLIP, 2, 12, 0, 0, 0, 0);
}

int main(void)
{
    static uint8_t seen[FC_END];
    char *a, *b, why[320];
    size_t na = 0, nb = 0;
    uint32_t rev_a;
    fd_reply r;
    int i, missing = 0, hidden = 0, checked = 0;

    /* 1: the session, written down */
    w_init();
    fd_cmd_tap = rec;
    session();
    fd_cmd_tap = 0;
    a = text(&na), rev_a = fd_rev();
    for (i = 0; i < nl; i++)
        seen[L[i].k.op] = 1;
    why[0] = 0;
    for (i = 0; i < FC_END; i++)
        if (fd_cmd_name(i) && !seen[i] && i != FC_NOP && i != FC_PROJECT_DEMO && i != FC_PROJECT_LOAD && i != FC_UNDO && i != FC_ARR_SEEK && i != FC_ARR_REC && i != FC_LOCK_CARRY)     /* (LOCK_CARRY is kept as the PARAM_SET it becomes: 266) */
            missing++, snprintf(why + strlen(why), sizeof why - strlen(why), "%s ", fd_cmd_name(i));
    snprintf(why + strlen(why), sizeof why - strlen(why), "%d commands, project %zu bytes, revision %u", nl, na, rev_a);
    ok("the session reaches every command that changes the project", !missing && nl > 200, why);

    /* 2: replay into a fresh engine */
    {
        const uint32_t rev0 = fd_rev();
        fd_reply first;
        w_init();
        for (i = 0; i < nl; i++)
            fd_cmd_apply(&L[i].k, L[i].blob, L[i].n, i ? 0 : &first);
        b = text(&nb);
        snprintf(why, sizeof why, "%zu and %zu bytes", na, nb);
        ok("replaying the commands gives the same project, byte for byte", na == nb && !memcmp(a, b, na), why);
        snprintf(why, sizeof why, "%u changes both times", fd_rev() - rev0);
        ok("and the same number of revisions", fd_rev() - rev0 == rev_a && rev_a > 0, why);
        free(b);
    }

    /* 3: nothing hidden. Each command again, from nothing but the saved project before it */
    w_init();
    why[0] = 0;
    for (i = 0; i < nl; i++) {
        char *before, *after, *again;
        size_t n0 = 0, n1 = 0, n2 = 0;
        if (L[i].k.op == FC_UNDO || L[i].k.op == FC_UNDO_MARK || L[i].k.op == FC_CLIP_PUT     /* (CLIP_PUT pastes the clip CLIP_HOLD keeps outside the project, by design: docs/PAGE-CLIPS-SPEC.md 2, 366) */
            || L[i].k.op == FC_AUDIO_LAY     /* (as long as the sound: the project names its file, which a host reads and this check does not: 565) */
            || (L[i].k.op == FC_SCENE_OP && L[i].k.b == 1))     /* (.. and a scene's paste the row its copy keeps outside, which a project opened forgets as it forgets a held clip: the owner's
                                                                   answer 8, 500) */
            continue;
        before = text(&n0);
        fd_cmd_apply(&L[i].k, L[i].blob, L[i].n, 0);
        after = text(&n1);
        cmd(FC_PROJECT_LOAD, -1, -1, -1, -1, 0, 0, 0, 0, before, (int)n0, &r);
        fd_cmd_apply(&L[i].k, L[i].blob, L[i].n, 0);
        again = text(&n2);
        checked++;
        if (n1 != n2 || memcmp(after, again, n1)) {
            if (!hidden++) {
                size_t at = 0;
                while (at < n1 && at < n2 && after[at] == again[at])
                    at++;
                snprintf(why, sizeof why, "first: command %d, %s; they part at byte %zu: \"%.40s\" against \"%.40s\"", i,
                         fd_cmd_name(L[i].k.op), at, after + (at > 20 ? at - 20 : 0), again + (at > 20 ? at - 20 : 0));
            }
            cmd(FC_PROJECT_LOAD, -1, -1, -1, -1, 0, 0, 0, 0, after, (int)n1, &r);      /* carry on from the true state */
        }
        free(before), free(after), free(again);
    }
    if (!hidden)
        snprintf(why, sizeof why, "%d commands, each from the saved project alone", checked);
    ok("no command leans on anything outside the project", !hidden, why);

    /* 4: refusals, and what the revision counts */
    {
        char *t0, *t1;
        size_t n0 = 0, n1 = 0;
        uint32_t rev;
        int bad = 0;
        fd_dirty dirt;
        w_init();
        t0 = text(&n0), rev = fd_rev();
        bad += cmd(FC_NOTE_TOGGLE, FD_NT + 3, 0, -1, -1, 0, 60, 0, 0, 0, 0, &r) || !r.err[0];     /* (past the strips: 8 + s is a strip's address since 266) */
        bad += cmd(FC_NOTE_TOGGLE, 0, 99, -1, -1, 0, 60, 0, 0, 0, 0, &r) || !r.err[0];
        bad += cmd(FC_NOTE_TOGGLE, 0, 0, -1, -1, 4000, 60, 0, 0, 0, 0, &r) || !r.err[0];
        bad += cmd(FC_ENGINE, 0, -1, -1, -1, EN_FM, 0, 0, 0, 0, 0, &r) || !r.err[0];          /* track 1 is a kit */
        bad += cmd(FC_PROJECT_LOAD, -1, -1, -1, -1, 0, 0, 0, 0, "{\"not\":\"a project\"}", 19, &r) || !r.err[0];
        bad += cmd(999, 0, 0, -1, -1, 0, 0, 0, 0, 0, 0, &r) || !r.err[0];
        bad += cmd(FC_PARAM_SET, 1, -1, DV_SOUND, -1, 200, -1, 0, 0.5f, 0, 0, &r) || !r.err[0];
        t1 = text(&n1);
        snprintf(why, sizeof why, "last reason: %s", r.err);
        ok("a refused command changes nothing, keeps the revision and says why", !bad && fd_rev() == rev && n0 == n1 && !memcmp(t0, t1, n0), why);
        free(t0), free(t1);

        /* what an effects chain and a clip's functions cannot hold, or what is none, refused before the step of undo is kept (813: the page said it had been added) */
        {
            static const struct { int op, c, a, b, d; const char *words; } X[] = {
                { FC_INSERT_ADD, -1, -1, 2, 0, "That track has four effects, which is all it holds" }, { FC_INSERT_ADD, -1, 1, 2, 0, "That track has four effects, which is all it holds" },
                { FC_INSERT_SET, -1, 4, 2, 0, "That track has four effects, which is all it holds" }, { FC_INSERT_ADD, -1, -1, 9999, 0, "No such effect to put there" },
                { FC_INSERT_ADD, -1, -1, -3, 0, "No such effect to put there" }, { FC_INSERT_SET, -1, 0, 9999, 0, "No such effect to put there" },
                { FC_FN, 0, 0, 0, LF_SWING, "That clip has six functions, which is all it holds" }, { FC_FN, 0, 0, 0, 0, "No such function" }, { FC_FN, 0, 0, 0, LF_N, "No such function" } };
            char det[400] = "";
            int i, n = 0, d0;
            C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
            for (i = 0; i < 4; i++)
                n += C(FC_INSERT_ADD, 1, -1, -1, 1 + i, 0, 0) != 0;
            for (i = 0; i < 6; i++)
                n += C(FC_FN, 1, 0, 0, 0, LF_SWING, 0) != 0;
            for (i = 0, bad = 0; i < (int)(sizeof X / sizeof X[0]); i++) {
                int done, same;
                t0 = text(&n0), d0 = u_depth(), r.err[0] = 0;
                done = cmd(X[i].op, 1, X[i].c, -1, -1, X[i].a, X[i].b, X[i].d, 0, 0, 0, &r);
                t1 = text(&n1), same = n0 == n1 && !memcmp(t0, t1, n0) && u_depth() == d0;
                if (done || strncmp(r.err, X[i].words, sizeof r.err - 1) || !same)
                    bad++, snprintf(det + strlen(det), sizeof det - strlen(det), "%s %d: %s \"%s\"%s; ", fd_cmd_name(X[i].op), i, done ? "DONE" : "refused", r.err, same ? "" : ", CHANGED");
                free(t0), free(t1);
            }
            d0 = u_depth();
            i = cmd(FC_INSERT_SET, 1, -1, -1, -1, 3, 1, 0, 0, 0, 0, &r) && P.t[1].ins[3] == 1 && u_depth() == d0 + 1;
            snprintf(why, sizeof why, "%d filled of 10; wrong %d of 9; the fourth effect swapped for another %d. %.300s", n, bad, i, det);
            ok("813: a fifth effect, a seventh function and a kind that is none are refused in words, nothing changed and no step of undo", !bad && n == 10 && i, why);
        }
        w_init();

        fd_dirty_take(&dirt);
        rev = fd_rev();
        C(FC_PLAY, -1, -1, 1, 0, 0, 0);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        bad = fd_rev() != rev;
        C(FC_NOTE_TOGGLE, 2, 3, 8, 64, 0, 0);
        bad += fd_rev() != rev + 1;
        C(FC_TRACK_MUTE, 5, -1, 1, 0, 0, 0);
        C(FC_TEMPO, -1, -1, 0, 0, 0, 133);
        C(FC_ARR_PUT, 6, -1, 0, 2, 0, 0);
        bad += fd_rev() != rev + 4;
        fd_dirty_take(&dirt);
        snprintf(why, sizeof why, "clip %x track %x project %d arrangement %x all %d", (unsigned)dirt.clip[2][0], dirt.track, dirt.project, dirt.arr, dirt.all);
        ok("the revision counts changes, and what changed is named", !bad && dirt.clip[2][0] == 1u << 3 && !dirt.clip[2][1] && dirt.track == 1u << 5 && dirt.project == 1 && dirt.arr == 1u << 6 && !dirt.all, why);
        fd_dirty_take(&dirt);
        ok("asking what changed clears it", !dirt.track && !dirt.project && !FD_DIRTY_ANY(dirt, 2) && !dirt.arr, "");
    }

    /* undo still works through commands, and tells the client to take everything again */
    {
        fd_dirty dirt;
        char *t0, *t1, *t2;
        size_t n0 = 0, n1 = 0, n2 = 0;
        w_init();
        t0 = text(&n0);
        C(FC_NOTE_TOGGLE, 0, 0, 3, 40, 0, 0);           /* not a continuation: kept for undo by itself */
        t1 = text(&n1);
        fd_dirty_take(&dirt);
        cmd(FC_UNDO, -1, -1, -1, -1, 0, 0, 0, 0, 0, 0, &r);
        t2 = text(&n2);
        fd_dirty_take(&dirt);
        ok("a command that is not a continuation is its own step of undo", r.result == 1 && n1 != n0 && n2 == n0 && !memcmp(t0, t2, n0) && dirt.all, "");
        free(t0), free(t1), free(t2);
    }

    /* ---- the commands the Move's own controls send (docs/M0-AUDIT.md 33): a clip's notes, steps and loop, each change by itself */
    {
        const fd_clip *cl = &P.t[1].clip[0];
        char d[400];
        int i, bad = 0, full;
        uint32_t rev;
        w_init();
        w_new();
        cmd(FC_PARAM_SET, 1, -1, DV_SEQ, -1, TG_CHANCE, -1, 0, 40, 0, 0, 0);    /* the track's own trig values: what a new step gets */
        C(FC_NOTE_PUT, 1, 0, 4, 60, 90, 36);
        bad += !(cl->nn == 1 && cl->n[0].step == 4 && cl->n[0].pitch == 60 && cl->n[0].vel == 90 && cl->n[0].len == 36 && cl->t[4].chance == 40 && cl->used);
        C(FC_TRIG_SET, 1, 0, 4, 0, 77, 0);
        C(FC_NOTE_PUT, 1, 0, 4, 60, 50, 99);            /* there already: its velocity, and nothing else */
        C(FC_NOTE_PUT, 1, 0, 4, 64, 80, 0);             /* a second note: the track's own length, and the step's trig left alone */
        snprintf(d, sizeof d, "step 5 holds %d notes: pitch %d velocity %d length %d, and pitch %d length %d (the track's own is %d); its chance %d", cl->nn, cl->n[0].pitch, cl->n[0].vel, cl->n[0].len,
                 cl->n[1].pitch, cl->n[1].len, P.t[1].deflen, cl->t[4].chance);
        ok("a note put in takes the step's place, a new step the track's own trig values, and one there already only a new velocity",
           !bad && cl->nn == 2 && cl->n[0].vel == 50 && cl->n[0].len == 36 && cl->n[1].len == P.t[1].deflen && cl->t[4].chance == 77, d);
        C(FC_NOTE_EDIT, 1, 0, 4, 60, 0, 111);
        C(FC_NOTE_EDIT, 1, 0, 4, 60, 1, 60);
        C(FC_NOTE_EDIT, 1, 0, 4, 60, 3, -40);           /* past what it can be: held at the edge */
        C(FC_NOTE_EDIT, 1, 0, 4, 60, 2, 72);
        rev = fd_rev();
        bad = cmd(FC_NOTE_EDIT, 1, 0, -1, -1, 4, 60, 0, 10, 0, 0, &r) || !r.err[0] || fd_rev() != rev;        /* it is pitch 72 now: no such note */
        snprintf(d, sizeof d, "velocity %d, length %d, off its step by %d, pitch %d; the note it was is not there: %s", cl->n[0].vel, cl->n[0].len, cl->n[0].micro, cl->n[0].pitch, r.err);
        ok("a note's velocity, length, timing and pitch are each changed by themselves", !bad && cl->n[0].vel == 111 && cl->n[0].len == 60 && cl->n[0].micro == -23 && cl->n[0].pitch == 72, d);
        C(FC_TRIG_SET, 1, 0, 4, 5, 1, 0);
        C(FC_TRIG_SET, 1, 0, 4, 6, 1, 0);
        bad = cl->t[4].flags != (TF_SLIDE | TF_MUTE);
        C(FC_TRIG_SET, 1, 0, 4, 5, 0, 0);
        bad += cl->t[4].flags != TF_MUTE;
        C(FC_NOTE_DEL, 1, 0, 4, 64, 0, 0);
        bad += cl->nn != 1 || cl->t[4].chance != 77;    /* the step's trig stays */
        C(FC_NOTE_PUT, 1, 0, 9, 72, 100, 0);
        C(FC_NOTE_PUT, 1, 0, 9, 50, 100, 0);
        C(FC_NOTE_DEL, 1, 0, -1, 72, 0, 0);             /* that pitch out of the whole clip */
        bad += cl->nn != 1 || cl->n[0].pitch != 50;
        C(FC_NOTE_PUT, 1, 0, 4, 61, 100, 0);
        C(FC_STEP_CLEAR, 1, 0, 4, 0, 0, 0);
        snprintf(d, sizeof d, "after it step 5 has %d notes, chance %d, flags %d; the clip has %d note left", m_step_notes(cl, 4, 0), cl->t[4].chance, cl->t[4].flags, cl->nn);
        ok("slide and mute are a step's own; a note taken out leaves its step's values; a step cleared is as a new one", !bad && !m_step_notes(cl, 4, 0) && cl->t[4].chance == 100 && !cl->t[4].flags && cl->nn == 1, d);
        for (full = 0, i = 0; i < FD_CHORD + 1; i++)
            full += cmd(FC_NOTE_PUT, 1, 0, -1, -1, 2, 40 + i, 100, 0, 0, 0, &r);
        snprintf(d, sizeof d, "%d notes went onto one step; the next: %s", full, r.err);
        ok("a step that is full refuses another note, in words", full == FD_CHORD && r.err[0] && m_step_notes(cl, 2, 0) == FD_CHORD, d);
        C(FC_CLIP_SPAN, 1, 0, 2, 20, -1, 0);
        bad = !(cl->la == 2 && cl->len == 20 && cl->pages == 4);
        C(FC_CLIP_SPAN, 1, 0, -1, -1, 9, 0);
        bad += !(cl->la == 2 && cl->len == 20 && cl->pages == 9);
        C(FC_CLIP_SPAN, 1, 0, 15, 100, -1, 0);          /* the last page: one page is all the loop can be */
        snprintf(d, sizeof d, "from page 3 for 20 steps the clip has 4 pages; told to have 9 it has 9; a loop from the last page for 100 steps is %d steps from page %d", cl->len, cl->la + 1);
        ok("a clip's loop and reach are set together, and the clip always reaches its loop's end", !bad && cl->la == 15 && cl->len == 16 && cl->pages == 16, d);
        {   /* the loop from any step (docs/BETA19-SPEC.md 4, 531) */
            fd_clip *const w = &P.t[1].clip[0];
            char *t0, *t1;
            size_t n0, n1;
            fd_reply rr;
            int lo_read, lo_five;
            bad = 0;
            C(FC_CLIP_SPAN, 1, 0, 0, 16, 1, 0);
            C(FC_CLIP_LOOP, 1, 0, 37, 20, 0, 0);        /* from step 38: page 3, its sixth step */
            bad += !(w->la == 2 && w->lo == 5 && w->len == 20 && w->pages == 4 && m_clip_start(w) == 37 && m_clip_end(w) == 3);
            C(FC_CLIP_SPAN, 1, 0, 2, 24, -1, 0);        /* the same page: its step kept */
            bad += !(w->la == 2 && w->lo == 5 && w->len == 24);
            C(FC_CLIP_SPAN, 1, 0, -1, 20, -1, 0);       /* no page: its step kept */
            bad += !(w->la == 2 && w->lo == 5 && w->len == 20);
            C(FC_CLIP_LOOP, 1, 0, 250, 100, 0, 0);      /* within step 256 */
            bad += !(w->la == 15 && w->lo == 10 && w->len == 6 && w->pages == 16);
            C(FC_CLIP_SPAN, 1, 0, 14, -1, -1, 0);       /* another page: from its first step */
            bad += !(w->la == 14 && w->lo == 0 && w->len == 6);
            C(FC_CLIP_LOOP, 1, 0, 19, 13, 0, 0);
            t0 = text(&n0);
            C(FC_CLIP_LOOP, 1, 0, 0, 16, 0, 0);
            cmd(FC_PROJECT_LOAD, -1, -1, -1, -1, 0, 0, 0, 0, t0, (int)n0, &rr);
            lo_five = !!strstr(t0, "\"feverdream\":6") && !!strstr(t0, "\"la\":1,\"len\":13,\"lo\":3,");
            lo_read = P.t[1].clip[0].la == 1 && P.t[1].clip[0].lo == 3 && P.t[1].clip[0].len == 13;
            memcpy(strstr(t0, "\"feverdream\":6"), "\"feverdream\":5", 14);    /* a format 5 file: no "lo" in it; one past the bound read as 0 */
            {
                char *at = strstr(t0, "\"lo\":3,");
                memmove(at, at + 7, strlen(at + 7) + 1);
            }
            cmd(FC_PROJECT_LOAD, -1, -1, -1, -1, 0, 0, 0, 0, t0, (int)strlen(t0), &rr);
            bad += !(P.t[1].clip[0].la == 1 && P.t[1].clip[0].lo == 0 && P.t[1].clip[0].len == 13);
            t1 = text(&n1);
            bad += !!strstr(t1, "\"lo\":");           /* lo 0 is not written */
            snprintf(d, sizeof d, "la %d lo %d len %d pages %d; format 6 with lo written %d, read back %d; checks failed %d", w->la, w->lo, w->len, w->pages,
                     lo_five, lo_read, bad);
            ok("531: a clip's loop starts on any step (CLIP_LOOP); CLIP_SPAN keeps the step on the same page, 0 on another; format 6 keeps it, format 5 reads it as 0",
               !bad && lo_five && lo_read, d);
            free(t0), free(t1);
        }
        C(FC_NOTE_PUT, 1, 0, 3, 55, 100, 0);
        C(FC_NOTE_EDIT, 1, 0, 3, 55, 3, 11);
        C(FC_CLIP_OP, 1, 0, 2, 0, 0, 0);
        for (bad = 0, i = 0; i < cl->nn; i++)
            bad += cl->n[i].micro != 0;
        fd_cmd_undo_name("CLEAR CLIP");                 /* the name a sender in the same program gives the step: the Move's screen says what an undo undid */
        C(FC_CLIP_OP, 1, 0, 3, 0, 0, 0);
        bad += cl->nn != 0 || !cl->used;
        cmd(FC_UNDO, -1, -1, -1, -1, 0, 0, 0, 0, 0, 0, &r);
        snprintf(d, sizeof d, "quantized: no note off its step; emptied: no notes, and still a clip; undone (\"%s\"): %d notes again", u_was_what, cl->nn);
        ok("a clip is quantized, or emptied and kept; the step for undo goes by the name its sender gave", !bad && r.result == 1 && cl->nn == FD_CHORD + 2 && !strcmp(u_was_what, "CLEAR CLIP"), d);
    }
    /* ---- launching as the Move's pads do: the clock left alone, or a clip only chosen */
    {
        char d[300];
        int bad = 0;
        uint32_t rev;
        w_init();
        w_new();
        C(FC_NOTE_PUT, 2, 3, 0, 60, 100, 0);
        C(FC_LAUNCH, 2, 3, 4, 0, 0, 0);
        bad += !(P.t[2].clip_sel == 3 && !Q.playing && Q.tr[2].clip < 0 && Q.tr[2].queued < 0);
        C(FC_LAUNCH, 2, 3, 2, 0, 0, 0);
        bad += !(!Q.playing && (Q.tr[2].queued == 3 || Q.tr[2].clip == 3));
        rev = fd_rev();
        C(FC_FILL, -1, -1, 1, 0, 0, 0);
        bad += !Q.fill;
        C(FC_FILL, -1, -1, 0, 0, 0, 0);
        C(FC_AUDITION, 2, 3, 0, 0, 0, 0);
        C(FC_PLAY, -1, -1, 2, 0, 0, 0);
        bad += Q.fill || fd_rev() != rev;               /* none of these is a change to the project */
        C(FC_LAUNCH, 2, 3, 0, 0, 0, 0);
        snprintf(d, sizeof d, "chosen only: clip %d chosen, nothing queued; launched with the clock left alone: it waits, the clock stopped; launched as a page does: the clock %s", P.t[2].clip_sel + 1, Q.playing ? "runs" : "is STOPPED");
        ok("a clip can be chosen without launching, and launched without starting the clock", !bad && Q.playing, d);
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
        C(FC_SPEECH, -1, -1, 2, 0, 0, 0);
        bad = P.speech != 2;
        cmd(FC_PAD_FILE, 2, -1, -1, -1, 0, 0, 0, 0, "builtin:3", 9, &r);
        bad += !r.err[0];                               /* track 3 is a synth */
        C(FC_TRACK_TYPE, 2, -1, TY_KIT, 0, 0, 0);
        cmd(FC_PAD_FILE, 2, -1, -1, -1, 5, 0, 0, 0, "builtin:3", 9, &r);
        snprintf(d, sizeof d, "speech mode %d; a synth track: %s; a kit's pad 6 now names \"%s\"", P.speech, "A synth track has no pads", P.t[2].slot[5].path);
        ok("what is spoken is the project's; a pad is told its sound by name, for the host to read", !bad && !r.err[0] && !strcmp(P.t[2].slot[5].path, "builtin:3") && P.t[2].slot[5].src == SRC_SAMPLE, d);
    }

    /* a return holds any kind of effect a track's chain can (core.h, ret_ins) */
    {
        static fd_project back;
        fd_inst in[4];
        char d[500], w1[64], w2[64], w3[64], w4[64];
        char *t2;
        size_t n2 = 0;
        const fd_devtype *verb = r_type(DT_ECF + 1);
        int n, bad = 0, r1, r2, r3, r4, r5, listed, heavy = -1;
        uint32_t ida, idb, rev;
        w_init();
        C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
        r1 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, FD_RET_INS + IN_ECF + 1, 0, 0, 0, 0, &r);     /* return A: CAT VERB */
        n = r_list(&P, -1, in, 4), ida = P.id_fx[0];
        listed = n == 3 && in[0].ty == verb && in[0].role == RL_FX && in[0].at == 0 && in[0].id == ida && ida && in[0].p == P.retp[0] && in[0].np == FD_INSP && in[1].ty == r_type_ins(IN_REVERB) && in[2].ty == r_type(DT_MASTER);     /* (return B the chain's REVERB since part 35: 233) */
        bad += !(P.retp[0][2] == 1.0f && P.retp[0][0] == verb->dev->par[0].def);       /* its MIX came in full; the rest as a new one has them */
        rev = fd_rev();
        r2 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, FD_RET_INS + 200, 0, 0, 0, 0, &r), snprintf(w1, sizeof w1, "%s", r.err);
        r3 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, -1, 0, 0, 0, 0, &r), snprintf(w2, sizeof w2, "%s", r.err);      /* no such one */
        r4 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, FD_RET_INS, 0, 0, 0, 0, &r), snprintf(w3, sizeof w3, "%s", r.err);      /* 16 + IN_NONE: no effect at all */
        bad += fd_rev() != rev || P.id_fx[0] != ida;
        snprintf(d, sizeof d, "CAT VERB on return A: %d devices listed for the project, the first of type %d at %d with %d values of its own; refused: \"%s\", \"%s\", \"%s\"",
                 n, n ? in[0].ty->type : 0, n ? in[0].at : -1, n ? in[0].np : 0, w1, w2, w3);
        ok("a return takes a kind of effect a chain can hold, and is listed as that device; what it cannot hold is refused in words", r1 && listed && !bad && !r2 && !r3 && !r4 && w1[0] && w2[0] && w3[0], d);

        bad = 0;
        r1 = cmd(FC_PARAM_SET, 0, -1, -1, -1, 1, -1, (int)ida, 0.25f, 0, 0, &r);       /* its DAMP, by the device's id; the track said is any track */
        r2 = cmd(FC_PARAM_SET, 5, -1, -1, -1, 0, -1, (int)ida, 7.0f, 0, 0, &r);        /* past what a value can be: kept inside */
        r3 = cmd(FC_PARAM_SET, 0, -1, -1, -1, 9, -1, (int)ida, 0.5f, 0, 0, &r), snprintf(w1, sizeof w1, "%s", r.err);      /* a value it has not got */
        r4 = cmd(FC_PARAM_SET, 0, -1, DV_RETA, -1, 2, -1, 0, 0.9f, 0, 0, &r);          /* .. and by its place: DV_RETA */
        r5 = cmd(FC_PARAM_SET, 0, 0, -1, -1, 1, 3, (int)ida, 0.6f, 0, 0, &r);          /* a step said: a return's value is no lock, it is set */
        snprintf(d, sizeof d, "DAMP %.2f, SIZE %.2f, MIX %.2f; a value it has not got: \"%s\"; clip 1 of track 1 has %d locks", (double)P.retp[0][1], (double)P.retp[0][0], (double)P.retp[0][2], w1, P.t[0].clip[0].nl);
        ok("its values are set by the device's id, or by its place", r1 && r2 && !r3 && r4 && r5 && P.retp[0][1] == 0.6f && P.retp[0][0] == 1.0f && P.retp[0][2] == 0.9f && P.t[0].clip[0].nl == 0 && P.fx[FX_DL_FB] == 0.45f, d);

        r1 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 1, FD_RET_INS + IN_ECF + 1, 0, 0, 0, 0, &r);     /* return B: the same kind */
        idb = P.id_fx[1];
        cmd(FC_PARAM_SET, 0, -1, -1, -1, 0, -1, (int)idb, 0.1f, 0, 0, &r);
        r2 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, FD_RET_INS + IN_ECF + 1, 0, 0, 0, 0, &r);     /* what it holds already: left as it is */
        n = r_list(&P, -1, in, 4);
        snprintf(d, sizeof d, "both hold CAT VERB: ids %u and %u, SIZE %.2f and %.2f; asked for what it holds, return A is still device %u", (unsigned)ida, (unsigned)idb, (double)P.retp[0][0], (double)P.retp[1][0], (unsigned)P.id_fx[0]);
        ok("both returns may hold the same kind, each a device with its own values", r1 && r2 && idb && idb != ida && P.id_fx[0] == ida && n == 3 && in[0].ty == verb && in[1].ty == verb && in[1].at == 1 && P.retp[0][0] == 1.0f && P.retp[1][0] == 0.1f, d);

        t2 = st_to_text(&P, &n2);                       /* the file: a device of role "fx" at 0 and at 1, of the effect's type, with its values */
        st_from_text(&back, t2, n2);
        snprintf(d, sizeof d, "the file says %s and %s; read back: returns hold kinds %d and %d, ids %u and %u, A's SIZE %.2f DAMP %.2f MIX %.2f, B's SIZE %.2f",
                 strstr(t2, "\"role\":\"fx\",\"at\":0,\"type\":81") ? "\"role\":\"fx\",\"at\":0,\"type\":81" : "nothing of return A", strstr(t2, "\"role\":\"fx\",\"at\":1,\"type\":81") ? "the same at 1" : "nothing of return B",
                 back.ret_ins[0], back.ret_ins[1], (unsigned)back.id_fx[0], (unsigned)back.id_fx[1], (double)back.retp[0][0], (double)back.retp[0][1], (double)back.retp[0][2], (double)back.retp[1][0]);
        ok("saved and read back, the returns hold the same effects with the same values and ids", strstr(t2, "\"role\":\"fx\",\"at\":0,\"type\":81") && strstr(t2, "\"role\":\"fx\",\"at\":1,\"type\":81")
           && back.ret_ins[0] == IN_ECF + 1 && back.ret_ins[1] == IN_ECF + 1 && back.id_fx[0] == ida && back.id_fx[1] == idb && back.ret[0] != back.ret[1]
           && fabsf(back.retp[0][0] - 1.0f) < 1e-4f && fabsf(back.retp[0][1] - 0.6f) < 1e-4f && fabsf(back.retp[0][2] - 0.9f) < 1e-4f && fabsf(back.retp[1][0] - 0.1f) < 1e-4f, d);
        free(t2);

        r1 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, FD_RET_INS + IN_DRIVE, 0, 0, 0, 0, &r);      /* one of the engine's own, with a MIX: full */
        bad = !(r1 && P.ret_ins[0] == IN_DRIVE && P.retp[0][2] == 1.0f && P.id_fx[0] != ida);
        r1 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, FD_RET_INS + IN_DELAY, 0, 0, 0, 0, &r);      /* the chain's delay: fully wet, as on every return since part 35 (233) */
        bad += !(r1 && P.retp[0][4] == 1.0f);
        r1 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 1, 0, 0, 0, 0, 0, &r);                           /* the page's old list's delay, on B: the chain's, fully wet */
        r2 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, 0, 0, 0, 0, 0, &r), snprintf(w4, sizeof w4, "%s", r.err);     /* .. and on A too: both may hold the same */
        r3 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, 1, 0, 0, 0, 0, &r);                           /* the reverb of that list */
        n = r_list(&P, -1, in, 4);
        snprintf(d, sizeof d, "the old list's delay on B, then on A (%s), then its reverb on A: the returns hold the chain's %d and %d, %s fully wet", r2 ? "taken" : w4, P.ret_ins[0], P.ret_ins[1], P.retp[0][4] == 1 && P.retp[1][4] == 1 ? "both" : "NOT");
        ok("the page's old three are the chain's DELAY, REVERB and CHORUS on a return, fully wet; both returns may hold the same", !bad && r1 && r2 && r3 && n == 3 && in[0].ty == r_type_ins(IN_REVERB) && in[1].ty == r_type_ins(IN_DELAY) && P.ret_ins[0] == IN_REVERB && P.ret_ins[1] == IN_DELAY && P.retp[0][4] == 1 && P.retp[1][4] == 1, d);

        for (i = 0; i < r_type_n(); i++)                /* the budget: a kind that costs more than the delay it would take the place of on return B */
            if (r_type_at(i)->category == CAT_FX && r_type_at(i)->cost > r_type(DT_DELAY)->cost && heavy < 0)
                heavy = r_type_at(i)->kind;
        rm_budget(rm_cost(&P));
        r1 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 1, FD_RET_INS + heavy, 0, 0, 0, 0, &r), snprintf(w1, sizeof w1, "%s", r.err);
        r2 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 1, FD_RET_INS + IN_CRUSH, 0, 0, 0, 0, &r);      /* (one that costs what the delay did goes in) */
        rm_budget(0);
        snprintf(d, sizeof d, "with no room left, %s on return B: \"%s\"; CRUSH, which costs what the delay there did: %s", dev_insert(heavy)->name, w1, r2 ? "taken" : "refused");
        ok("a return's effect is counted in what the project costs, and refused when there is no room", heavy > 0 && !r1 && !strncmp(w1, "More than", 9) && r2 && P.ret_ins[1] == IN_CRUSH, d);
    }

    {   /* a clip copied onto another track: each lock onto the same kind of device there, or dropped (docs/M0-AUDIT.md 261) */
        char d[200];
        uint32_t dl4, ch4, dl5, rv5;
        const fd_lock *l;
        int r1;
        m_project_blank(&P);
        C(FC_TRACK_TYPE, 4, -1, 0, 0, 0, 0);
        C(FC_TRACK_TYPE, 5, -1, 0, 0, 0, 0);
        C(FC_INSERT_ADD, 4, -1, -1, IN_DELAY, 0, 0);      /* track 5: DELAY, CHORUS */
        C(FC_INSERT_ADD, 4, -1, -1, IN_CHORUS, 0, 0);
        C(FC_INSERT_ADD, 5, -1, -1, IN_REVERB, 0, 0);     /* track 6: REVERB, DELAY: its first DELAY, no CHORUS */
        C(FC_INSERT_ADD, 5, -1, -1, IN_DELAY, 0, 0);
        dl4 = P.t[4].id_ins[0], ch4 = P.t[4].id_ins[1], rv5 = P.t[5].id_ins[0], dl5 = P.t[5].id_ins[1];
        cmd(FC_PARAM_SET, 4, 0, -1, -1, 1, 2, (int)dl4, 0.25f, 0, 0, &r);      /* step 3: the DELAY's value 1, the CHORUS's value 0 */
        cmd(FC_PARAM_SET, 4, 0, -1, -1, 0, 2, (int)ch4, 0.75f, 0, 0, &r);
        r1 = cmd(FC_CLIP_COPY, 4, 0, -1, -1, 5, 3, 0, 0, 0, 0, &r);
        l = m_lock_get(&P.t[5].clip[3], 2, dl5, 1);
        snprintf(d, sizeof d, "source %d locks; copied: %d, %d dropped, the DELAY's on track 6's DELAY at %.2f, none on its REVERB", P.t[4].clip[0].nl, P.t[5].clip[3].nl, r.result, l ? (double)l->v : -1.0);
        ok("a clip copied to another track carries each lock to the same kind of device there, and drops the rest", r1 && P.t[4].clip[0].nl == 2 && P.t[5].clip[3].nl == 1 && r.result == 1 && l && l->v == 0.25f && !m_lock_get(&P.t[5].clip[3], 2, rv5, 1), d);
        r1 = cmd(FC_CLIP_COPY, 4, 0, -1, -1, 4, 5, 0, 0, 0, 0, &r);      /* onto the same track: as it is */
        ok("a clip copied on its own track keeps its locks as they are", r1 && P.t[4].clip[5].nl == 2 && m_lock_get(&P.t[4].clip[5], 2, ch4, 0), "");
    }

    {   /* an effect copied and pasted between tracks and the returns and the master: one path, the track's (docs/M0-AUDIT.md 264) */
        char d[240], *txt;
        size_t tn = 0;
        int r1, r2, r3, k0, nb, nm;
        m_project_blank(&P);
        C(FC_TRACK_TYPE, 2, -1, 0, 0, 0, 0);
        k0 = m_sx_kind(&P, 0, 0);                       /* return A's first effect, a value changed */
        P.retp[0][1] = 0.33f;
        txt = st_preset_text(&P, FD_NT + 0, 0, 0, "A FX", &tn);
        nb = m_sx_n(&P, 1);
        r1 = txt && cmd(FC_PRESET_LOAD, FD_NT + 1, -1, -1, -1, -1, 0, 0, 0, txt, (int)tn, &r);       /* onto return B: one more effect, of that kind, that value */
        snprintf(d, sizeof d, "return A's %s onto return B: %s, B has %d effects (was %d), the last %s at %.2f", dev_insert(k0)->name, r1 ? "taken" : r.err, m_sx_n(&P, 1), nb,
                 m_sx_n(&P, 1) > nb ? dev_insert(m_sx_kind(&P, 1, m_sx_n(&P, 1) - 1))->name : "-", m_sx_n(&P, 1) > nb ? (double)P.xp[1][m_sx_n(&P, 1) - 1][1] : -1.0);
        ok("a return's effect copied pastes onto another return as the same effect, with its values", r1 && m_sx_n(&P, 1) == nb + 1 && m_sx_kind(&P, 1, nb) == k0 && P.xp[1][nb][1] == 0.33f, d);
        r2 = txt && cmd(FC_PRESET_LOAD, 2, -1, -1, -1, -1, 0, 0, 0, txt, (int)tn, &r);               /* onto track 3: the same effect, at the end of its chain */
        ok("a return's effect pastes onto a track as the same effect", r2 && m_insert_n(&P.t[2]) == 1 && P.t[2].ins[0] == k0 && P.t[2].insp[0][1] == 0.33f, "");
        free(txt);
        C(FC_INSERT_ADD, 2, -1, -1, IN_CHORUS, 0, 0);    /* a track's CHORUS, onto the master */
        P.t[2].insp[1][0] = 0.6f;
        txt = st_preset_text(&P, 2, 1, 0, "CH", &tn);
        nm = m_sx_n(&P, 2);
        r3 = txt && cmd(FC_PRESET_LOAD, FD_NT + 2, -1, -1, -1, -1, 0, 0, 0, txt, (int)tn, &r);
        ok("a track's effect pastes onto the master as the same effect", r3 && m_sx_n(&P, 2) == nm + 1 && m_sx_kind(&P, 2, nm) == IN_CHORUS && P.xp[2][nm][0] == 0.6f, r3 ? "" : r.err);
        free(txt);
        txt = st_preset_text(&P, 2, -1, 0, "SYN", &tn);   /* a track's instrument, offered to return A: refused in words */
        r1 = txt && cmd(FC_PRESET_LOAD, FD_NT + 0, -1, -1, -1, -1, 0, 0, 0, txt, (int)tn, &r);
        snprintf(d, sizeof d, "\"%s\"", r.err);
        ok("an instrument offered to a return is refused, and says why", txt && !r1 && strstr(r.err, "no instrument"), d);
        free(txt);
    }

    {   /* a mute is no step lock (the owner: "Mutes should only be available as an arranger lane", docs/M0-AUDIT.md 265) */
        static fd_project back;
        char d[200], *t2;
        size_t n2 = 0;
        int r1, r2, r3, kept = 0;
        m_project_blank(&P);
        C(FC_TRACK_TYPE, 1, -1, 0, 0, 0, 0);
        m_lock_set(&P.t[1].clip[0], 3, P.t[1].id_mix, MX_LMUTE, 1.0f);      /* an old file's: a track's mute lock and a return's */
        m_lock_set(&P.t[1].clip[0], 4, P.t[1].id_mix, MX_LEVEL, 0.5f);
        m_lock_set(&P.sclip[0][0], 5, SX_MIX_INST(0), 3, 1.0f);
        m_lock_set(&P.sclip[0][0], 6, SX_MIX_INST(0), 0, 0.5f);
        P.sclip[0][0].used = 1;
        t2 = st_to_text(&P, &n2);
        memset(&back, 0, sizeof back);
        r1 = t2 && st_from_text(&back, t2, n2);
        kept = !!m_lock_get(&back.t[1].clip[0], 3, back.t[1].id_mix, MX_LMUTE) + !!m_lock_get(&back.sclip[0][0], 5, SX_MIX_INST(0), 3);
        snprintf(d, sizeof d, "read back: track 2 %d locks, return A %d locks, %d mute locks kept", back.t[1].clip[0].nl, back.sclip[0][0].nl, kept);
        ok("an old file's mute locks, a track's and a return's, are dropped as it is read; its other locks stay", r1 && !kept && back.t[1].clip[0].nl == 1 && back.sclip[0][0].nl == 1, d);
        free(t2);
        r1 = cmd(FC_PARAM_SET, 1, 0, DV_MIX, -1, MX_LMUTE, 7, 0, 1.0f, 0, 0, &r);
        r2 = cmd(FC_SLOCK, -1, -1, DV_SMIX0, -1, 0, 7, 3, 1.0f, 0, 0, &r);
        r3 = cmd(FC_PARAM_SET, FD_NT, 0, -1, -1, 3, 7, (int)SX_MIX_INST(0), 1.0f, 0, 0, &r);
        snprintf(d, sizeof d, "a track's mute on a step %s, a return's by SLOCK %s, by its id %s", r1 ? "TAKEN" : "refused", r2 ? "TAKEN" : "refused", r3 ? "TAKEN" : "refused");
        ok("a mute lock is refused, a track's and a return's, however it is asked for", !r1 && !r2 && !r3, d);
    }

    {   /* every place of both returns and the master and all their modulators, saved and read back (BETA-18-REVIEW A2, docs/M0-AUDIT.md 285) */
        static fd_project back;
        static const int KIND[4] = { IN_DRIVE, IN_CRUSH, IN_FILTER, IN_COMP };
        char d[300], *t2;
        size_t n2 = 0;
        int s, i, added = 0, mods = 0, same = 1, kept = 0, r1;
        m_project_blank(&P);
        for (s = 0; s < 3; s++) {
            for (i = m_sx_n(&P, s); i < FD_NINS; i++)
                added += C(FC_STRIP_FX, -1, -1, s, 0, KIND[i], 0);
            for (i = 0; i < FD_NMOD; i++)
                mods += C(FC_MOD, FD_NT + s, -1, 1, -1, 1 + i % (MO_N - 1), 0);
        }
        for (s = 0; s < 3; s++)
            for (i = 0; i < FD_NMOD; i++)
                P.sxm[s].modp[i][0] = 0.1f + 0.01f * (float)(s * FD_NMOD + i);     /* a value of its own each, to be read back */
        t2 = st_to_text(&P, &n2);
        memset(&back, 0, sizeof back);
        r1 = t2 && st_from_text(&back, t2, n2);
        for (s = 0; s < 3; s++) {
            same &= m_sx_n(&back, s) == m_sx_n(&P, s);
            for (i = 0; i < m_sx_n(&P, s); i++)
                same &= m_sx_kind(&back, s, i) == m_sx_kind(&P, s, i);
            for (i = 0; i < FD_NMOD; i++) {
                kept += back.sxm[s].mod[i] != MO_NONE;
                same &= back.sxm[s].mod[i] == P.sxm[s].mod[i] && back.sxm[s].id_mod[i] == P.sxm[s].id_mod[i] && fabsf(back.sxm[s].modp[i][0] - P.sxm[s].modp[i][0]) < 1e-4f;
            }
        }
        snprintf(d, sizeof d, "places %d/%d/%d (%d added), modulators %d/%d/%d (%d added); read back: places %d/%d/%d, %d modulators kept",
                 m_sx_n(&P, 0), m_sx_n(&P, 1), m_sx_n(&P, 2), added, mm_mod_n(&P.sxm[0]), mm_mod_n(&P.sxm[1]), mm_mod_n(&P.sxm[2]), mods,
                 m_sx_n(&back, 0), m_sx_n(&back, 1), m_sx_n(&back, 2), kept);
        ok("every place of the returns and the master and their 24 modulators are saved and read back, each as it was", r1 && m_sx_n(&P, 0) == FD_NINS && m_sx_n(&P, 1) == FD_NINS && m_sx_n(&P, 2) == FD_NINS
           && mods == 3 * FD_NMOD && kept == 3 * FD_NMOD && same, d);
        free(t2);
        {                                                   /* C4: a list too short for a strip's second effect leaves the first one's data its own */
            fd_inst one[1];
            const int n1 = r_list(&P, FD_NT, one, 1);
            snprintf(d, sizeof d, "%d listed, its data %s", n1, n1 == 1 && one[0].blob == P.xblob[0][0] ? "its own" : one[0].blob == P.xblob[0][1] ? "the second effect's" : "another's");
            ok("a return's devices listed into too short a list: each one's data is its own (BETA-18-REVIEW C4)", n1 == 1 && one[0].blob == P.xblob[0][0], d);
        }
    }

    {   /* a return's clip edited from a page, step by step: each edit one step of undo, also after an undo and after a project is
         * opened (BETA-18-REVIEW B1, docs/M0-AUDIT.md 290) */
        char d[200];
        int r1, r2, r3, r4, r5;
        const fd_clip *q = &P.sclip[0][0];
        uint32_t fb;
        m_project_blank(&P), u_clear();
        fb = P.id_fx[0];
        #define SXLOCK(st, v) (C(FC_UNDO_MARK, FD_NT, 0, 0, 0, 0, 0), cmd(FC_PARAM_SET, FD_NT, 0, -1, -1, 1, st, (int)fb, v, 0, 0, 0))
        SXLOCK(1, 0.2f); SXLOCK(2, 0.3f);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);                     /* step 2's lock taken off */
        SXLOCK(3, 0.4f);
        r1 = C(FC_UNDO, -1, -1, 0, 0, 0, 0);                /* step 3's taken off; step 1's stays */
        r2 = !!m_lock_get(q, 1, fb, 1), r3 = !m_lock_get(q, 2, fb, 1), r4 = !m_lock_get(q, 3, fb, 1);
        snprintf(d, sizeof d, "after lock 1, 2, undo, lock 3, undo: step 1 %s, step 2 %s, step 3 %s", r2 ? "locked" : "GONE", r3 ? "gone" : "LOCKED", r4 ? "gone" : "LOCKED");
        ok("a return's step locks from a page: every edit after an undo is its own step of undo", r1 && r2 && r3 && r4, d);
        {   /* a project opened: the first edit on a return's clip is a step of undo */
            m_project_blank(&P), u_clear();
            fb = P.id_fx[0];
            SXLOCK(1, 0.2f);                                /* (the mark kept is of an empty clip) */
            r1 = C(FC_PROJECT_NEW, -1, -1, 1, 0, 0, 0);     /* a new project: its return A's clip empty again */
            fb = P.id_fx[0];
            SXLOCK(5, 0.6f);
            r5 = C(FC_UNDO, -1, -1, 0, 0, 0, 0) && !m_lock_get(&P.sclip[0][0], 5, P.id_fx[0], 1);
            snprintf(d, sizeof d, "opened %s; its first lock %s by one undo", r1 ? "yes" : "NO", r5 ? "taken off" : "STAYS");
            ok("after a project is opened, the first edit of a return's clip is a step of undo", r1 && r5, d);
        }
        #undef SXLOCK
    }

    {   /* the returns' and the master's clips move with the scene rows as the tracks' do: insert, delete, paste, and their undo
         * (BETA-18-REVIEW B2, docs/M0-AUDIT.md 292) */
        char d[300];
        int r1, ok1, ok2, ok3, ok4, ok5;
        uint32_t fb;
        m_project_blank(&P), u_clear();
        fb = P.id_fx[0];
        C(FC_NOTE_PUT, 0, 2, 0, 60, 100, 0);                /* track 1's clip in row 3 */
        cmd(FC_PARAM_SET, FD_NT, 2, -1, -1, 1, 0, (int)fb, 0.3f, 0, 0, 0);     /* return A's clip in row 3: a lock */
        P.sclip[0][2].used = 1, P.ssel[0] = 2;
        #define T1(k) (P.t[0].clip[k].nn > 0)
        #define RA(k) (!!m_lock_get(&P.sclip[0][k], 0, fb, 1))
        r1 = C(FC_SCENE_OP, -1, -1, 1, 2, 0, 0);             /* INSERT under row 2: row 3 moves down to row 4 */
        ok1 = r1 && T1(3) && !T1(2) && RA(3) && !RA(2) && P.ssel[0] == 3;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        ok2 = T1(2) && RA(2) && !RA(3) && P.ssel[0] == 2;
        C(FC_SCENE_OP, -1, -1, 0, 3, 0, 0);                 /* DELETE row 1: row 3 moves up to row 2 */
        ok3 = T1(1) && RA(1) && !RA(2);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        ok4 = T1(2) && RA(2) && !RA(1);
        C(FC_SCENE_OP, -1, -1, 2, 0, 0, 0), C(FC_SCENE_OP, -1, -1, 6, 1, 0, 0);     /* COPY row 3, PASTE OVER row 7 */
        ok5 = T1(6) && RA(6) && T1(2) && RA(2);
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        ok5 = ok5 && !T1(6) && !RA(6);
        snprintf(d, sizeof d, "insert %s, its undo %s; delete %s, its undo %s; copy and paste with its undo %s", ok1 ? "moved both" : "LEFT THE RETURN", ok2 ? "back" : "NOT BACK",
                 ok3 ? "moved both" : "LEFT THE RETURN", ok4 ? "back" : "NOT BACK", ok5 ? "both" : "NOT THE RETURN");
        ok("the returns' clips move with the scene rows as the tracks' do, and back with undo", ok1 && ok2 && ok3 && ok4 && ok5, d);
        #undef T1
        #undef RA
    }

    {   /* a return's effects rack written in three parts, the long ones outside the audio lock: the same text as in one (BETA-18-REVIEW B4,
         * docs/M0-AUDIT.md 294) */
        char d[200], *one, *three;
        size_t n1 = 0, n3 = 0;
        fd_project *rk;
        int i;
        m_project_blank(&P), u_clear();
        for (i = 0; i < 3; i++)
            C(FC_STRIP_FX, -1, -1, 0, 0, IN_DRIVE + i, 0);
        C(FC_MOD, FD_NT, -1, 1, -1, 1, 0);
        one = st_kit_text(&P, FD_NT, "FX RACK", &n1, 3);
        rk = st_fx_rack_prep();
        st_fx_rack_take(rk, &P, 0);
        three = st_fx_rack_from(rk, "FX RACK", &n3);
        snprintf(d, sizeof d, "%zu and %zu bytes, %s", n1, n3, one && three && n1 == n3 && !memcmp(one, three, n1) ? "the same" : "NOT THE SAME");
        ok("a return's effects rack made ready, taken and written in three parts is the one text", one && three && n1 == n3 && !memcmp(one, three, n1) && strstr(one, "\"effects\":1"), d);
        free(one), free(three);
    }

    {   /* a clip copied to another track or return: its lanes' play modes go with its locks, onto the same kind of device there (BETA-18-REVIEW
         * B9, docs/M0-AUDIT.md 296) */
        char d[240];
        uint32_t fa, fb;
        int ok1, ok2, ok3;
        m_project_blank(&P), u_clear();
        C(FC_RETURN_SET, -1, -1, 1, FD_RET_INS + IN_DELAY, 0, 0);     /* return B a DELAY too: the same kind as A's */
        fa = P.id_fx[0], fb = P.id_fx[1];
        cmd(FC_PARAM_SET, FD_NT, 0, -1, -1, 1, 0, (int)fa, 0.2f, 0, 0, 0);
        cmd(FC_PARAM_SET, FD_NT, 0, -1, -1, 1, 8, (int)fa, 0.8f, 0, 0, 0);
        C(FC_LANE_MODE, FD_NT, 0, 1, LANE_GLIDE, (int)fa, 0);     /* return A's DELAY FEEDBACK lane: GLIDE */
        ok1 = m_lmode_get(&P.sclip[0][0], fa, 1) == LANE_GLIDE;
        C(FC_CLIP_COPY, FD_NT, 0, FD_NT + 1, 2, 0, 0);       /* .. its clip copied to return B's slot 3 */
        ok2 = P.sclip[1][2].nl == 2 && P.sclip[1][2].l[0].inst == fb && m_lmode_get(&P.sclip[1][2], fb, 1) == LANE_GLIDE;
        ok3 = P.sclip[1][2].nlm == 1 && P.sclip[1][2].lm[0].inst == fb;
        snprintf(d, sizeof d, "on A %s; copied to B: %d locks on B's DELAY, its lane %s, %d play modes kept, naming %s", ok1 ? "GLIDE" : "NOT SET",
                 P.sclip[1][2].nl, m_lmode_get(&P.sclip[1][2], fb, 1) == LANE_GLIDE ? "GLIDE" : "TRIG", P.sclip[1][2].nlm, P.sclip[1][2].nlm && P.sclip[1][2].lm[0].inst == fb ? "B's DELAY" : "A'S DELAY");
        ok("a clip copied to another return keeps its lanes' play modes, on that return's own device", ok1 && ok2 && ok3, d);
    }

    {   /* a track's change of kind voids only the steps of undo of its own devices: a return's clip, the tempo, LAUNCH AT and a scene row
         * kept before it are still undone after it (BETA-18-REVIEW-2 R5, docs/M0-AUDIT.md 308) */
        char d[300];
        uint32_t fb;
        int u1, u2, u3, u4, u5;
        m_project_blank(&P), u_clear();
        fb = P.id_fx[0];
        C(FC_NOTE_PUT, 1, 4, 0, 60, 100, 0);                /* track 2's clip in row 5 (its own step, first), later a row put in above it */
        C(FC_UNDO_MARK, FD_NT, 0, 0, 0, 0, 0), cmd(FC_PARAM_SET, FD_NT, 0, -1, -1, 1, 2, (int)fb, 0.4f, 0, 0, 0);     /* return A: a lock on step 3 */
        C(FC_TEMPO, -1, -1, 0, 1, 0, 133);                  /* the tempo, kept for undo */
        C(FC_LAUNCH_AT, -1, -1, 1, 0, 0, 0);                /* LAUNCH AT: the next beat */
        C(FC_SCENE_OP, -1, -1, 1, 2, 0, 0);
        C(FC_TRACK_TYPE, 0, -1, TY_KIT, 0, 0, 0);           /* track 1 becomes a kit (its t is 0, as these steps') */
        u1 = C(FC_UNDO, -1, -1, 0, 0, 0, 0) && P.t[0].type != TY_KIT;
        u2 = C(FC_UNDO, -1, -1, 0, 0, 0, 0) && P.t[1].clip[4].nn > 0 && P.t[1].clip[5].nn == 0;
        u3 = C(FC_UNDO, -1, -1, 0, 0, 0, 0) && P.launch != 1;
        u4 = C(FC_UNDO, -1, -1, 0, 0, 0, 0) && fabsf(P.bpm - 133) > 0.5f;
        u5 = C(FC_UNDO, -1, -1, 0, 0, 0, 0) && !m_lock_get(&P.sclip[0][0], 2, fb, 1);
        snprintf(d, sizeof d, "after the kind's undo: the row %s, LAUNCH AT %s, the tempo %s (%.1f), return A's lock %s", u2 ? "back" : "LEFT", u3 ? "back" : "LEFT",
                 u4 ? "back" : "LEFT", (double)P.bpm, u5 ? "off" : "LEFT ON");
        ok("a track's change of kind leaves a return's, the tempo's, LAUNCH AT's and a scene row's steps of undo whole", u1 && u2 && u3 && u4 && u5, d);
    }

    {   /* a track's colour (docs/ARRANGER-FEEDBACK-SPEC.md 2, docs/M0-AUDIT.md 548): its default its number's, set, let go, undone, joined, saved and read,
         * carried by a copy as its name is, gone with the track */
        char d[300];
        static fd_project back;
        char *t0, *t1;
        size_t n0 = 0, n1 = 0;
        int i, u, a1 = 1, a2, a3, a4, a5, a6, a7, a8;
        fd_cmd j = { FC_TRACK_COLOUR, FD_CF_CONT, 0, 2, -1, -1, -1, 0, 0, 0, 0 };
        fd_reply r;
        m_project_blank(&P), u_clear();
        for (i = 0; i < FD_NT; i++)
            a1 &= m_track_colour(i) == i && m_track_col(i) == FD_TRACK_COL[i] && m_track_dim(i) == FD_TRACK_DIM[i] && m_track_rgb(i) == FD_TRACK_RGB[i];
        t0 = st_to_text(&P, &n0);
        a2 = C(FC_TRACK_COLOUR, 2, -1, 6, 0, 0, 0) && m_track_colour(2) == 6 && m_track_rgb(2) == FD_TRACK_RGB[6] && u_depth() == 1;
        t1 = st_to_text(&P, &n1);
        memset(&back, 0, sizeof back);
        a3 = t1 && st_from_text(&back, t1, n1) && m_track_colour_of(&back.t[2], 2) == 6 && !back.t[1].col && strstr(t1, ",\"col\":6") && t0 && !strstr(t0, "\"col\"");
        free(t1);
        a4 = C(FC_TRACK_COLOUR, 2, -1, 6, 0, 0, 0) && u_depth() == 1;      /* its colour already: no step */
        j.a = 5, fd_cmd_apply(&j, 0, 0, &r), j.a = 4, fd_cmd_apply(&j, 0, 0, &r);      /* a knob's run goes on with the step */
        a4 &= m_track_colour(2) == 4 && u_depth() == 1 && r.result == 4;
        C(FC_UNDO, -1, -1, 0, 0, 0, 0), t1 = st_to_text(&P, &n1);
        a5 = t1 && t0 && n1 == n0 && !memcmp(t0, t1, n0);
        free(t1), free(t0);
        C(FC_UNDO, -1, -1, 1, 0, 0, 0);
        a5 &= m_track_colour(2) == 4;
        u = u_depth();
        a6 = !C(FC_TRACK_COLOUR, 2, -1, 8, 0, 0, 0) && !C(FC_TRACK_COLOUR, 2, -1, -2, 0, 0, 0) && !C(FC_TRACK_COLOUR, FD_NT, -1, 1, 0, 0, 0) && u_depth() == u && m_track_colour(2) == 4;
        a7 = C(FC_TRACK_COPY, 5, -1, 2, 0, 0, 0) && m_track_colour(5) == 4 && C(FC_TRACK_COPY, 6, -1, 1, 0, 0, 0) && m_track_colour(6) == 6      /* (a chosen one carried; a default one is the copy's own) */
             && C(FC_TRACK_COPY, 4, -1, 2, 0, 0, 0) && m_track_colour(4) == 4 && !P.t[4].col;
        C(FC_TRACK_TYPE, 2, -1, TY_KIT, 0, 0, 0);
        a8 = m_track_colour(2) == 4 && C(FC_TRACK_CLEAR, 2, -1, 0, 0, 0, 0) && m_track_colour(2) == 2 && C(FC_UNDO, -1, -1, 0, 0, 0, 0) && m_track_colour(2) == 4
             && C(FC_TRACK_COLOUR, 2, -1, -1, 0, 0, 0) && m_track_colour(2) == 2 && !P.t[2].col;
        snprintf(d, sizeof d, "defaults %d, set %d, saved and read %d, joined %d, undo and redo %d, refused %d, copied %d, kind, removed and let go %d", a1, a2, a3, a4, a5, a6, a7, a8);
        ok("a track's colour: its number's until set; a step of undo; saved, read, copied and removed as its name is", a1 && a2 && a3 && a4 && a5 && a6 && a7 && a8, d);
    }

    {   /* a play head on the last row when a row is put in above it: it stops, never past the last row, a track's (whose sixteenth up is an own clip
         * of the timeline) and a strip's (whose is the next strip's); a clip waiting there waits no more (BETA-18-REVIEW-2 S4, docs/M0-AUDIT.md 314) */
        char d[240];
        int r1, ok1;
        m_project_blank(&P), u_clear();
        Q.sx[0].clip = 15, Q.sx[0].queued = -1, Q.tr[0].clip = 15, Q.tr[0].queued = -1;     /* (left on their unused clip 16: the review's MAYBE, set by hand) */
        Q.sx[1].clip = 3, Q.sx[1].queued = 15;
        r1 = C(FC_SCENE_OP, -1, -1, 1, 2, 0, 0);            /* a row put in under row 2 */
        ok1 = r1 && Q.sx[0].clip == -1 && Q.tr[0].clip == -1 && Q.sx[1].clip == 4 && Q.sx[1].queued == -1;
        snprintf(d, sizeof d, "put in: %s; return A plays %d, track 1 plays %d, return B plays %d and waits for %d", r1 ? "yes" : "REFUSED", Q.sx[0].clip, Q.tr[0].clip,
                 Q.sx[1].clip, Q.sx[1].queued);
        ok("a row put in moves no play head past the last row: one there stops, a wait there ends", ok1, d);
        Q.sx[0].clip = Q.sx[1].clip = Q.tr[0].clip = -1, Q.sx[1].queued = -1;
    }

    {   /* a return's clip kept for undo by a command of its own (the strip's step command) leaves its mark as it found it: a marked edit after two
         * such commands that bring the clip back to the marked state is still a step of its own (BETA-18-REVIEW-2 T1, docs/M0-AUDIT.md 315) */
        char d[220];
        int r1, r2, r3, ch0;
        uint32_t fb;
        m_project_blank(&P), u_clear();
        fb = P.id_fx[0];
        #define SXL(st, v) (C(FC_UNDO_MARK, FD_NT, 0, 0, 0, 0, 0), cmd(FC_PARAM_SET, FD_NT, 0, -1, -1, 1, st, (int)fb, v, 0, 0, 0))
        SXL(0, 0.2f);                                       /* step 1 locked */
        C(FC_UNDO_MARK, FD_NT, 0, 0, 0, 0, 0);              /* marked as it is now */
        ch0 = P.sclip[0][0].t[5].chance;
        r1 = cmd(FC_SSTEP, -1, -1, -1, -1, 0, 5, 3, 50, 0, 0, 0) && cmd(FC_SSTEP, -1, -1, -1, -1, 0, 5, 3, (float)ch0, 0, 0, 0);     /* step 6's chance 50, then back */
        SXL(2, 0.4f);                                       /* step 3 locked: a step of its own */
        C(FC_UNDO, -1, -1, 0, 0, 0, 0);
        r2 = !m_lock_get(&P.sclip[0][0], 2, fb, 1), r3 = P.sclip[0][0].t[5].chance == ch0;
        snprintf(d, sizeof d, "chance set and back: %s; one undo: step 3's lock %s, step 6's chance %d (was %d)", r1 ? "yes" : "REFUSED", r2 ? "off" : "LEFT",
                 P.sclip[0][0].t[5].chance, ch0);
        ok("a return's clip kept for undo by its own step command still leaves the next marked edit its own step", r1 && r2 && r3, d);
        #undef SXL
    }

    {   /* every refusal of a kind a program tells apart answers its code (core/cmd.h FD_E_*; refactor phase 1, docs/M0-AUDIT.md 488, 491): REC_BUSY's four
         * sites, the recorded-slot refusals of copy, paste and move (code 2, inventory question 2), and the kit's (code 3). Each keeps its own words */
        static const char *const NAME[8] = { "NOTE_TOGGLE", "a pad's routing locked by id", "a sound's value locked", "the clip's SPEED", "CLIP_COPY onto it",
                                             "CLIP_PUT onto it", "CLIP_MOVE onto it", "UNDO of a kit tried" };
        char d[900];
        int i, kt = -1, at = 0, good = 0, code[8], res[8];
        char words[8][64];
        fd_reply rr;
        C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
        for (i = 0; i < FD_NT && kt < 0; i++)
            if (P.t[i].type == TY_KIT)
                kt = i;
        C(FC_NOTE_TOGGLE, kt, 0, 0, 36, 0, 0);             /* a clip of its own on slot 1, to copy, hold and move */
        C(FC_CLIP_HOLD, kt, 0, 0, 0, 0, 0);
        C(FC_REC_CLIP, kt, 12, 0, 0, 0, 0);                 /* slot 13: a page's new clip, waiting to begin */
        for (i = 0; i < 8; i++) {
            memset(&rr, 0, sizeof rr);
            switch (i) {
            case 0: cmd(FC_NOTE_TOGGLE, kt, 12, -1, -1, 2, 36, 0, 0, 0, 0, &rr); break;
            case 1: cmd(FC_PARAM_SET, kt, 12, -1, -1, PS_MORPH, 0, (int)P.t[kt].slot[0].sid, 0.5f, 0, 0, &rr); break;
            case 2: cmd(FC_PARAM_SET, kt, 12, DV_SOUND, 0, SM_CUT, 0, 0, 0.3f, 0, 0, &rr); break;
            case 3: cmd(FC_PARAM_SET, kt, 12, DV_SEQ, -1, CL_SPEED, -1, 0, (float)(P.t[kt].clip[12].speed ? 0 : 1), 0, 0, &rr); break;
            case 4: cmd(FC_CLIP_COPY, kt, 0, -1, -1, kt, 12, 0, 0, 0, 0, &rr); break;
            case 5: cmd(FC_CLIP_PUT, kt, 12, -1, -1, 0, 0, 0, 0, 0, 0, &rr); break;
            case 6: cmd(FC_CLIP_MOVE, kt, 0, -1, -1, kt, 12, 0, 0, 0, 0, &rr); break;
            default: cmd(FC_UNDO, kt, -1, -1, -1, 0, 1, 0, 0, 0, 0, &rr); break;
            }
            code[i] = rr.code, res[i] = rr.result;
            snprintf(words[i], sizeof words[i], "%s", rr.err);
            good += rr.result == -1 && rr.code == (i == 7 ? FD_E_KIT_STAYS : FD_E_REC_BUSY) && rr.err[0] && fd_cmd_rec_busy(&rr) == (i != 7);
        }
        for (i = 0; i < 8 && at < (int)sizeof d - 1; i++)
            at += snprintf(d + at, sizeof d - (size_t)at, "%s%s: %d code %d \"%s\"", i ? "; " : "", NAME[i], res[i], code[i], words[i]);
        ok("each REC_BUSY site and each recorded-slot refusal answers code 2, the kit's code 3, each with its own words", kt >= 0 && good == 8, d);
        {
            int c1, c0;
            char w1[64];
            memset(&rr, 0, sizeof rr);
            cmd(FC_NOTE_TOGGLE, 99, 0, -1, -1, 0, 60, 0, 0, 0, 0, &rr);
            c1 = rr.code, snprintf(w1, sizeof w1, "%s", rr.err);
            cmd(FC_TEMPO, -1, -1, -1, -1, 0, 0, 0, 121, 0, 0, &rr);
            c0 = rr.code;
            snprintf(d, sizeof d, "a track that is not there: code %d \"%s\"; a command done: code %d", c1, w1, c0);
            ok("any other refusal answers code 1, and a command done code 0", c1 == FD_E_REFUSED && w1[0] && c0 == FD_OK, d);
        }
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }

    {   /* the codes the Move's controls tell apart where they once read the words (refactor phase 1, docs/M0-AUDIT.md 496): a value a macro holds, a
         * track's (6) or a strip's (6); no room for one more device (7), at the commands a person reaches it by most; nothing played to capture (8) */
        char d[1200];
        int i, at = 0, good = 0, st = -1, kt = -1, et = -1, fx, heavy = -1, he = -1, e0;
        char *ftext, *stext;
        size_t fn = 0, sn = 0;
        fd_reply rr;
        static const char *const NAME[17] = { "a track's macro holds it", "a strip's macro holds it", "INSERT_SET", "INSERT_ADD", "RETURN_SET", "ENGINE",
                                              "STRIP_FX", "TRACK_TYPE", "DEVICE_POWER", "PAD_SOURCE", "CAPTURE with nothing played", "TRACK_COPY of a return",
                                              "TRACK_COPY of a track", "STRIP_FX swapped", "PRESET_LOAD of an effect on a return",
                                              "PRESET_LOAD of a synth", "PRESET_LOAD of an effect on a track" };     /* (PAD_SOURCE: an instrument from
                                                                                                                         outside on a pad, which this test has none of: its other refusal) */
        static const int WANT[17] = { FD_E_HELD_BY_MACRO, FD_E_HELD_BY_MACRO, FD_E_NO_ROOM, FD_E_NO_ROOM, FD_E_NO_ROOM, FD_E_NO_ROOM, FD_E_NO_ROOM,
                                      FD_E_NO_ROOM, FD_E_NO_ROOM, FD_E_REFUSED, FD_E_NOTHING_CAPTURED,
                                      FD_E_NO_ROOM, FD_E_NO_ROOM, FD_E_NO_ROOM, FD_E_NO_ROOM, FD_E_NO_ROOM, FD_E_NO_ROOM };
        C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
        for (i = 0; i < FD_NT && st < 0; i++)
            if (P.t[i].type == TY_SYNTH)
                st = i;
        for (i = 0; i < FD_NT && kt < 0; i++)
            if (P.t[i].type == TY_KIT)
                kt = i;
        for (i = 0; i < r_type_n(); i++)                    /* the effect that costs most, and an instrument a pad can be */
            if (r_type_at(i)->category == CAT_FX && (heavy < 0 || rm_class_cost(r_type_at(i)->cost, 0) > rm_class_cost(r_type_ins(heavy)->cost, 0)))
                heavy = r_type_at(i)->kind;
        C(FC_INSERT_SET, st, -1, 0, IN_DRIVE, 0, 0);       /* an effect on the synth track, its first value held by macro 1 */
        C(FC_MACRO, st, -1, 0, 1, 2, 0);
        C(FC_MAP, st, -1, 0, ML_MAC, (int)P.t[st].id_ins[0], 0.5f);
        fx = (int)P.id_fx[0];                               /* return A's effect, its first value held by the return's macro 1 */
        C(FC_MACRO, FD_NT, -1, 0, 1, 2, 0);
        C(FC_MAP, FD_NT, -1, 0, ML_MAC, fx, 0.5f);
        C(FC_INSERT_SET, st, -1, 1, IN_DRIVE, 0, 0);       /* a second effect, switched off before the budget is set: switched on again, it costs */
        C(FC_DEVICE_POWER, st, -1, 3, 0, 0, 0);
        C(FC_CAPTURE, st, 0, 1, 0, 0, 0);                   /* (nothing played kept: what was is forgotten) */
        C(FC_RETURN_SET, -1, -1, 1, FD_RET_INS + IN_CRUSH, 0, 0);      /* return B: one that costs little, which the dearest effect would take the place of */
        C(FC_STRIP_FX, -1, -1, 0, 0, IN_DRIVE, 0);         /* return A: two effects, more than B's one: A copied over B costs more */
        for (i = 0; i < FD_NT && et < 0; i++)               /* a track made empty, which a copy of the synth track would cost more than */
            if (i != st && i != kt)
                et = i;
        C(FC_TRACK_TYPE, et, -1, TY_EMPTY, 0, 0, 0);
        C(FC_INSERT_SET, st, -1, 2, heavy, 0, 0);           /* the dearest effect's preset, and an instrument's dearer than the synth's: written, then taken back */
        ftext = st_preset_text(&P, st, 2, 0, "HEAVY", &fn);
        C(FC_INSERT_SET, st, -1, 2, IN_NONE, 0, 0);
        e0 = P.t[st].engine;
        for (i = 0; i < EN_N; i++)
            if (rm_class_cost(r_type_engine(i)->cost, 0) > rm_class_cost(r_type_engine(he < 0 ? e0 : he)->cost, 0))
                he = i;
        C(FC_ENGINE, st, -1, he < 0 ? e0 : he, 0, 0, 0);
        stext = st_preset_text(&P, st, -1, 0, "BIG", &sn);
        C(FC_ENGINE, st, -1, e0, 0, 0, 0);
        for (i = 0; i < 17; i++) {
            memset(&rr, 0, sizeof rr);
            if (i == 2)
                rm_budget(rm_cost(&P));                     /* no room for anything more */
            if (i == 10)
                rm_budget(0);
            if (i == 11)
                rm_budget(rm_cost(&P));
            switch (i) {
            case 0: cmd(FC_PARAM_SET, st, -1, -1, -1, 0, -1, (int)P.t[st].id_ins[0], 0.2f, 0, 0, &rr); break;
            case 1: cmd(FC_PARAM_SET, st, -1, -1, -1, 0, -1, fx, 0.2f, 0, 0, &rr); break;
            case 2: cmd(FC_INSERT_SET, st, -1, -1, -1, 2, IN_REVERB, 0, 0, 0, 0, &rr); break;
            case 3: cmd(FC_INSERT_ADD, st, -1, -1, -1, -1, IN_REVERB, 0, 0, 0, 0, &rr); break;
            case 4: cmd(FC_RETURN_SET, -1, -1, -1, -1, 1, FD_RET_INS + heavy, 0, 0, 0, 0, &rr); break;
            case 5: cmd(FC_ENGINE, st, -1, -1, -1, P.t[st].engine == EN_WAVES ? EN_EVIL : EN_WAVES, 0, 0, 0, 0, 0, &rr); break;
            case 6: cmd(FC_STRIP_FX, -1, -1, -1, -1, 2, 0, IN_REVERB, 0, 0, 0, &rr); break;
            case 7: cmd(FC_TRACK_TYPE, st, -1, -1, -1, TY_SYNTH, 1 + (P.t[st].engine == EN_WAVES ? EN_EVIL : EN_WAVES), 0, 0, 0, 0, &rr); break;
            case 8: cmd(FC_DEVICE_POWER, st, -1, -1, -1, 3, 1, 0, 0, 0, 0, &rr); break;
            case 9: cmd(FC_PAD_SOURCE, kt, -1, -1, -1, 0, SRC_EXT, EN_WAVES, 0, 0, 0, &rr); break;
            case 10: cmd(FC_CAPTURE, st, 0, -1, -1, 0, 0, 0, 0, 0, 0, &rr); break;
            case 11: cmd(FC_TRACK_COPY, FD_NT + 1, -1, -1, -1, FD_NT, 0, 0, 0, 0, 0, &rr); break;
            case 12: cmd(FC_TRACK_COPY, et, -1, -1, -1, st, 0, 0, 0, 0, 0, &rr); break;
            case 13: cmd(FC_STRIP_FX, -1, -1, -1, -1, 1, 5, 0, (float)heavy, 0, 0, &rr); break;
            case 14: cmd(FC_PRESET_LOAD, FD_NT + 1, -1, -1, -1, -1, 0, 0, 0, ftext, (int)fn, &rr); break;
            case 15: cmd(FC_PRESET_LOAD, st, -1, -1, -1, -1, 0, 0, 0, stext, (int)sn, &rr); break;
            default: cmd(FC_PRESET_LOAD, st, -1, -1, -1, -1, 0, 0, 0, ftext, (int)fn, &rr); break;
            }
            good += rr.result == -1 && rr.code == WANT[i] && rr.err[0];
            if (at < (int)sizeof d - 1)
                at += snprintf(d + at, sizeof d - (size_t)at, "%s%s: code %d \"%s\"", i ? "; " : "", NAME[i], rr.code, rr.err);
        }
        rm_budget(0);
        ok("a value a macro holds answers code 6, no room code 7, nothing to capture code 8, each with its words", st >= 0 && kt >= 0 && et >= 0 && heavy > 0 && he >= 0 && ftext && stext && good == 17, d);
        free(ftext), free(stext);
        memset(&rr, 0, sizeof rr);                          /* a macro mapped onto the sequencer, which no macro reaches: code 6 too, so the Move shows it as it did */
        cmd(FC_MAP, st, -1, -1, -1, 0, ML_MAC, (int)P.t[st].id_seq, 0.5f, 0, 0, &rr);
        snprintf(d, sizeof d, "a macro onto the sequencer: code %d \"%s\"", rr.code, rr.err);
        ok("a macro's reach refused answers code 6, as a macro's hold", rr.result == -1 && rr.code == FD_E_HELD_BY_MACRO && !strncmp(rr.err, "A macro reaches", 15), d);
    }

    {   /* the recording rules in one place (core/rec_rule.c, refactor phase 2.1, docs/M0-AUDIT.md 497): every command declares a class, and each class
         * answers as the engine then does. A REC_CLIP recording into slot 13 of the kit track, waiting to begin; another track's clip 1 holds notes */
        static const char *const NAME[] = { "TEMPO (none)", "NOTE_TOGGLE on it (clip)", "LANE_SET b 4 on it (clip)", "CAPTURE a 1 on it (clip)",
            "NOTE_TOGGLE on another clip (clip)", "CLIP_LEN to its length (shape)", "CLIP_LEN to another (shape)", "a lock by hand on a step of it (param)",
            "its SPEED as it is (param)", "its SPEED changed (param)", "a lock on another clip (param)", "CLIP_MOVE onto it (move)", "CLIP_MOVE from it (move)",
            "CLIP_MOVE elsewhere (move)", "CLIP_COPY from it (copy)", "CLIP_COPY onto it (copy)", "CLIP_PUT onto it (put)", "CLIP_PUT elsewhere (put)",
            "CLIP_OP on it (ends)", "CLIP_OP on another clip (ends)", "SCENE_OP delete its row (ends)", "SCENE_OP put a row in (ends)",
            "SCENE_OP delete another row (ends)", "REC_CLIP on its track (ends)", "TRACK_CLEAR of its track (ends)", "TRACK_CLEAR of another (ends)",
            "UNDO reaching it (ends)" };
        enum { N = (int)(sizeof NAME / sizeof NAME[0]) };
        static const int WANT[N] = { RR_ALLOW, RR_REFUSE, RR_ALLOW, RR_ALLOW, RR_ALLOW, RR_NOTHING, RR_REFUSE, RR_REFUSE, RR_NOTHING, RR_REFUSE, RR_ALLOW,
            RR_REFUSE, RR_REFUSE, RR_ALLOW, RR_ALLOW, RR_REFUSE, RR_REFUSE, RR_ALLOW, RR_END, RR_ALLOW, RR_END, RR_ALLOW, RR_ALLOW, RR_END, RR_END, RR_ALLOW,
            RR_END };
        char d[2400];
        int i, kt = -1, ot = -1, at = 0, good = 0, every = 1, classes = 0;
        C(FC_PROJECT_NEW, -1, -1, 0, 0, 0, 0);
        for (i = 0; i < FD_NT && kt < 0; i++)
            if (P.t[i].type == TY_KIT)
                kt = i;
        ot = kt == 1 ? 2 : 1;
        C(FC_NOTE_TOGGLE, kt, 0, 0, 36, 0, 0);
        C(FC_NOTE_TOGGLE, ot, 0, 0, 60, 0, 0);
        C(FC_CLIP_HOLD, kt, 0, 0, 0, 0, 0);
        C(FC_REC_CLIP, kt, 12, 0, 0, 0, 0);
        for (i = 0; i < 256; i++) {                         /* (a command with no class is no build: cmd.def's macro has no default) */
            const int rc = fd_cmd_rec_class(i);
            every &= rc >= RC_NONE && rc <= RC_ENDS;
            classes |= 1 << rc;
        }
        for (i = 0; i < N; i++) {
            const int len = P.t[kt].clip[12].len, sp = P.t[kt].clip[12].speed;
            fd_cmd k = { 0, 0, 7, (int16_t)kt, 12, -1, -1, 0, 0, 0, 0 };
            int got;
            switch (i) {
            case 0: k.op = FC_TEMPO, k.t = -1, k.c = -1, k.v = 120; break;
            case 1: k.op = FC_NOTE_TOGGLE, k.a = 2, k.b = 36; break;
            case 2: k.op = FC_LANE_SET, k.b = 4, k.d = 40; break;
            case 3: k.op = FC_CAPTURE, k.a = 1; break;
            case 4: k.op = FC_NOTE_TOGGLE, k.c = 3, k.a = 2, k.b = 36; break;
            case 5: k.op = FC_CLIP_LEN, k.a = len; break;
            case 6: k.op = FC_CLIP_LEN, k.a = len == 16 ? 32 : 16; break;
            case 7: k.op = FC_PARAM_SET, k.dv = DV_SOUND, k.pad = 0, k.a = SM_CUT, k.b = 0, k.v = 0.3f; break;
            case 8: k.op = FC_PARAM_SET, k.dv = DV_SEQ, k.a = CL_SPEED, k.b = -1, k.v = (float)sp; break;
            case 9: k.op = FC_PARAM_SET, k.dv = DV_SEQ, k.a = CL_SPEED, k.b = -1, k.v = (float)(sp ? 0 : 1); break;
            case 10: k.op = FC_PARAM_SET, k.c = 3, k.dv = DV_SOUND, k.pad = 0, k.a = SM_CUT, k.b = 0, k.v = 0.3f; break;
            case 11: k.op = FC_CLIP_MOVE, k.c = 0, k.a = kt, k.b = 12; break;
            case 12: k.op = FC_CLIP_MOVE, k.a = kt, k.b = 9; break;
            case 13: k.op = FC_CLIP_MOVE, k.c = 0, k.a = kt, k.b = 9; break;
            case 14: k.op = FC_CLIP_COPY, k.a = kt, k.b = 9; break;
            case 15: k.op = FC_CLIP_COPY, k.c = 0, k.a = kt, k.b = 12; break;
            case 16: k.op = FC_CLIP_PUT; break;
            case 17: k.op = FC_CLIP_PUT, k.c = 9; break;
            case 18: k.op = FC_CLIP_OP; break;
            case 19: k.op = FC_CLIP_OP, k.c = 0; break;
            case 20: k.op = FC_SCENE_OP, k.t = -1, k.c = -1, k.a = 12, k.b = 3; break;
            case 21: k.op = FC_SCENE_OP, k.t = -1, k.c = -1, k.a = 12, k.b = 2; break;
            case 22: k.op = FC_SCENE_OP, k.t = -1, k.c = -1, k.a = 5, k.b = 3; break;
            case 23: k.op = FC_REC_CLIP, k.c = 14; break;
            case 24: k.op = FC_TRACK_CLEAR, k.c = -1; break;
            case 25: k.op = FC_TRACK_CLEAR, k.t = (int16_t)ot, k.c = -1; break;
            default: k.op = FC_UNDO, k.t = -1, k.c = -1; break;
            }
            got = rec_rule(&k);
            good += got == WANT[i];
            if (at < (int)sizeof d - 1)
                at += snprintf(d + at, sizeof d - (size_t)at, "%s%s: %d%s", i ? "; " : "", NAME[i], got, got == WANT[i] ? "" : " (WRONG)");
        }
        ok("every command declares a recording class, and every class is used", every && classes == (1 << (RC_ENDS + 1)) - 1, "");
        ok("each recording class answers allow, refuse, nothing to do or end first, as the engine does", kt >= 0 && good == N, d);
        {   /* .. and the engine does what the rule says: refused (code 2, nothing changed), nothing done, ended first */
            fd_reply rr;
            size_t n0, n1;
            char *t0 = text(&n0), *t1;
            const int len = P.t[kt].clip[12].len;
            int ref, same, nothing, ended;
            cmd(FC_NOTE_TOGGLE, kt, 12, -1, -1, 2, 36, 0, 0, 0, 0, &rr);
            ref = rr.result == -1 && rr.code == FD_E_REC_BUSY;
            cmd(FC_CLIP_COPY, kt, 0, -1, -1, kt, 12, 0, 0, 0, 0, &rr);
            ref &= rr.result == -1 && rr.code == FD_E_REC_BUSY && !strcmp(rr.err, "Nothing is copied onto a slot being recorded into");
            t1 = text(&n1);
            same = n0 == n1 && !memcmp(t0, t1, n0);
            cmd(FC_CLIP_LEN, kt, 12, -1, -1, len, 0, 0, 0, 0, 0, &rr);
            nothing = rr.result != -1 && q_rec_clip(kt) == 12;
            cmd(FC_CLIP_OP, kt, 12, -1, -1, 0, 0, 0, 0, 0, 0, &rr);
            ended = rr.result != -1 && q_rec_clip(kt) == -1;
            snprintf(d, sizeof d, "refused with code 2: %d; project unchanged: %d; a length as it is taken, recording on: %d; delete ended it: %d", ref, same, nothing, ended);
            ok("the engine refuses, does nothing or ends first as its rule says", ref && same && nothing && ended, d);
            free(t0), free(t1);
        }
        C(FC_PLAY, -1, -1, 0, 0, 0, 0);
    }

    free(a);
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
