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
    C(FC_ARR_LAY, 2, -1, 400, 16, 1, 0);                /* .. an item made its own, its own clip changed, duplicated (a clip of its own too), and that one linked again */
    C(FC_ARR_EDIT, 2, -1, 400, 6, 0, 0);
    C(FC_NOTE_TOGGLE, 2, FD_NC, 3, 70, 0, 0);
    C(FC_ARR_EDIT, 2, -1, 400, 4, 0, 0);
    C(FC_ARR_EDIT, 2, -1, 416, 7, 0, 0);
    C(FC_ARR_GRID, -1, -1, 2, 3, 0, 0);                 /* .. the arrange view's GRID and zoom (audit 183) */
    C(FC_TRACK_ARM, 2, -1, 1, 0, 0, 0);                 /* .. a track armed as well (docs/mockups/arm/NOTES.md) */
    C(FC_ARR_VIEW, 1, -1, 0, 0, 0, 0);                  /* .. and how a track's lanes show: shown, PAN too, LEVEL taller */
    C(FC_ARR_VIEW, 1, -1, 1, 1, 1, 0);
    C(FC_ARR_VIEW, 1, -1, 2, 0, 36, 0);
    C(FC_ARR_LANE, 1, -1, 0, MX_LEVEL, 16, 0.5f);         /* a point of a lane on the timeline, and how a clip's lane of the mixer plays (docs/M0-AUDIT.md 154) */
    C(FC_ARR_LANE, 1, -1, 0, MX_LMUTE, 24, 1.0f);
    C(FC_LANE_MODE, 1, 0, MX_LEVEL, LANE_GLIDE, (int)P.t[1].id_mix, 0);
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
        if (fd_cmd_name(i) && !seen[i] && i != FC_NOP && i != FC_PROJECT_DEMO && i != FC_PROJECT_LOAD && i != FC_UNDO && i != FC_ARR_SEEK && i != FC_ARR_REC)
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
        if (L[i].k.op == FC_UNDO || L[i].k.op == FC_UNDO_MARK)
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
        bad += cmd(FC_NOTE_TOGGLE, 9, 0, -1, -1, 0, 60, 0, 0, 0, 0, &r) || !r.err[0];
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
        listed = n == 3 && in[0].ty == verb && in[0].role == RL_FX && in[0].at == 0 && in[0].id == ida && ida && in[0].p == P.retp[0] && in[0].np == FD_INSP && in[1].ty == r_type(DT_REVERB) && in[2].ty == r_type(DT_MASTER);
        bad += !(P.retp[0][2] == 1.0f && P.retp[0][0] == verb->dev->par[0].def);       /* its MIX came in full; the rest as a new one has them */
        rev = fd_rev();
        r2 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, FD_RET_INS + 200, 0, 0, 0, 0, &r), snprintf(w1, sizeof w1, "%s", r.err);
        r3 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, 1, 0, 0, 0, 0, &r), snprintf(w2, sizeof w2, "%s", r.err);       /* the reverb is return B's */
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
        r1 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, FD_RET_INS + IN_DELAY, 0, 0, 0, 0, &r);      /* the engine's delay as a chain has it: only its echoes here, at no gain */
        bad += !(r1 && P.retp[0][4] == 0.8f);
        r1 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 1, 0, 0, 0, 0, 0, &r);                           /* return B back to the delay of the three: nobody holds it */
        r2 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, 0, 0, 0, 0, 0, &r), snprintf(w4, sizeof w4, "%s", r.err);     /* .. and now return A may not */
        r3 = cmd(FC_RETURN_SET, -1, -1, -1, -1, 0, 1, 0, 0, 0, 0, &r);                           /* the reverb it may */
        n = r_list(&P, -1, in, 4);
        snprintf(d, sizeof d, "after DRIVE and the chain's DELAY on A: B takes the delay of the three; A is refused it (\"%s\") and takes the reverb: the returns hold %d and %d of the three, and no chain's kind (%d, %d)", w4, P.ret[0], P.ret[1], P.ret_ins[0], P.ret_ins[1]);
        ok("the three of a return's own come back as before, one of each", !bad && r1 && !r2 && r3 && n == 3 && in[0].ty == r_type(DT_REVERB) && in[1].ty == r_type(DT_DELAY) && in[0].p == P.fx && !P.ret_ins[0] && !P.ret_ins[1] && P.ret[0] == 1 && P.ret[1] == 0, d);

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

    free(a);
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
