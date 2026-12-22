/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* A held note hears every value (docs/DEVICES-PLAN.md 7.1). On each instrument a key is held; each of its values is
 * sent to near its top and near its bottom by the page's own PARAM_SET while the note sounds, and the four blocks
 * after are compared with a run where nothing was turned. A value changes the note if either differs.
 *
 * A value often has nothing to act on at the instrument's defaults (a second oscillator at no level, a slot with no
 * depth): DEPS sets what it depends on first, before the key, in both runs. A value that by its nature acts only at
 * a note's start is EXCUSED, by name and with why; nothing else may be unheard. make held-test; fd-heldtest -v lists
 * every value as it is judged. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

static int verbose;
static int C(int op, int t, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, FD_CF_CONT, 0, (int16_t)t, -1, -1, -1, a, b, dd, v };
    fd_reply r;
    return fd_cmd_apply(&k, 0, 0, &r) ? r.result : -1000;
}

/* what a value needs before it can be heard: the value (by its spoken name), when it is turned, then up to four
 * others and what each is set to first (a K_CONT one as 0..1, a stepped one as itself). WHEN: W_HELD, the note held
 * a while; W_ATTACK, two blocks after the key (an attack's time is judged in the attack, set long first); W_RELEASE,
 * two blocks after the key is let go (a release's in the release); W_SLOW, the note held, and listened to for two
 * seconds (what a thing does in its own time: a creature's next knock, a stone's, a drop of rain). A name of "@bend", "@wheel" or "@press" is the
 * hand's (0..1; the bend at rest is 0.5); "@sound" N puts a sound of two seconds, a rising sweep, into the track's
 * place N (1 to 16) */
enum { W_HELD, W_ATTACK, W_RELEASE, W_SLOW };
typedef struct { int en; const char *val; int when; struct { const char *n; float v; } dep[4]; } fd_dep;
static const fd_dep DEPS[] = {
    { EN_JUNE, "L F O Delay", W_HELD, { { "Vibrato", 0.8f }, { "L F O Delay", 0.08f } } },    /* (240 ms: turned in its fade-in) */
    { EN_JUNE, "Attack", W_ATTACK, { { "Attack", 0.6f } } },
    { EN_JUNE, "Release", W_RELEASE, { { "Release", 0.6f } } },
    { EN_JUNE, "Bend Range", W_HELD, { { "@bend", 1.0f } } },
    { EN_JUNE, "Bend Filter", W_HELD, { { "@bend", 1.0f } } },
    { EN_JUNE, "Mod Wheel Vibrato", W_HELD, { { "@wheel", 1.0f } } },
    { EN_QUARTET, "Oscillator 3 Wave", W_HELD, { { "Mixer 3", 0.7f } } },
    { EN_QUARTET, "Oscillator 3 Octave", W_HELD, { { "Mixer 3", 0.7f } } },
    { EN_QUARTET, "Oscillator 3 Fine", W_HELD, { { "Mixer 3", 0.7f } } },
    { EN_QUARTET, "Oscillator 3 Sync", W_HELD, { { "Mixer 3", 0.7f }, { "Oscillator 3 Fine", 0.8f } } },
    { EN_QUARTET, "Oscillator 4 Wave", W_HELD, { { "Mixer 4", 0.7f } } },
    { EN_QUARTET, "Oscillator 4 Octave", W_HELD, { { "Mixer 4", 0.7f } } },
    { EN_QUARTET, "Oscillator 4 Fine", W_HELD, { { "Mixer 4", 0.7f } } },
    { EN_QUARTET, "Oscillator 4 Sync", W_HELD, { { "Mixer 4", 0.7f }, { "Oscillator 4 Fine", 0.8f } } },
    { EN_QUARTET, "Filter Attack", W_ATTACK, { { "Filter Attack", 0.5f } } },
    { EN_QUARTET, "Filter Release", W_RELEASE, { { "Filter Release", 0.6f } } },
    { EN_QUARTET, "Amp Attack", W_ATTACK, { { "Amp Attack", 0.5f } } },
    { EN_QUARTET, "Amp Release", W_RELEASE, { { "Amp Release", 0.6f } } },
    { EN_QUARTET, "L F O 1 Rate", W_HELD, { { "L F O 1 to Cutoff", 0.5f } } },
    { EN_QUARTET, "L F O 1 Wave", W_HELD, { { "L F O 1 to Cutoff", 0.5f } } },
    { EN_QUARTET, "L F O 2 Rate", W_HELD, { { "Cable 1 From", 22 }, { "Cable 1 To", 22 }, { "Cable 1 Depth", 0.75f } } },
    { EN_QUARTET, "Delay Feedback", W_HELD, { { "Delay Mix", 0.5f }, { "Delay Time", 0 }, { "Delay Spacing", 0 } } },
    { EN_QUARTET, "Delay Time", W_HELD, { { "Delay Mix", 0.5f }, { "Delay Time", 0.3f } } },
    { EN_QUARTET, "Delay Spacing", W_HELD, { { "Delay Mix", 0.5f }, { "Delay Time", 0.3f } } },
    { EN_QUARTET, "Delay Sync", W_HELD, { { "Delay Mix", 0.5f }, { "Delay Time", 0.3f } } },
    { EN_QUARTET, "Attenuator 1", W_HELD, { { "Cable 1 From", 19 }, { "Cable 1 To", 22 } } },
    { EN_QUARTET, "Attenuator 2", W_HELD, { { "Cable 1 From", 20 }, { "Cable 1 To", 22 } } },
    { EN_QUARTET, "Attenuator 3", W_HELD, { { "Cable 1 From", 21 }, { "Cable 1 To", 22 } } },
    { EN_QUARTET, "Cable 1 From", W_HELD, { { "Cable 1 To", 22 }, { "Cable 2 From", 5 }, { "Cable 2 To", 55 }, { "Cable 2 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 1 To", W_HELD, { { "Cable 1 From", 15 }, { "Cable 1 To", 22 } } },
    { EN_QUARTET, "Cable 1 Depth", W_HELD, { { "Cable 1 From", 15 }, { "Cable 1 To", 22 } } },
    { EN_QUARTET, "Cable 2 From", W_HELD, { { "Cable 2 To", 22 }, { "Cable 3 From", 5 }, { "Cable 3 To", 55 }, { "Cable 3 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 2 To", W_HELD, { { "Cable 2 From", 15 }, { "Cable 2 To", 22 } } },
    { EN_QUARTET, "Cable 2 Depth", W_HELD, { { "Cable 2 From", 15 }, { "Cable 2 To", 22 } } },
    { EN_QUARTET, "Cable 3 From", W_HELD, { { "Cable 3 To", 22 }, { "Cable 4 From", 5 }, { "Cable 4 To", 55 }, { "Cable 4 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 3 To", W_HELD, { { "Cable 3 From", 15 }, { "Cable 3 To", 22 } } },
    { EN_QUARTET, "Cable 3 Depth", W_HELD, { { "Cable 3 From", 15 }, { "Cable 3 To", 22 } } },
    { EN_QUARTET, "Cable 4 From", W_HELD, { { "Cable 4 To", 22 }, { "Cable 5 From", 5 }, { "Cable 5 To", 55 }, { "Cable 5 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 4 To", W_HELD, { { "Cable 4 From", 15 }, { "Cable 4 To", 22 } } },
    { EN_QUARTET, "Cable 4 Depth", W_HELD, { { "Cable 4 From", 15 }, { "Cable 4 To", 22 } } },
    { EN_QUARTET, "Cable 5 From", W_HELD, { { "Cable 5 To", 22 }, { "Cable 6 From", 5 }, { "Cable 6 To", 55 }, { "Cable 6 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 5 To", W_HELD, { { "Cable 5 From", 15 }, { "Cable 5 To", 22 } } },
    { EN_QUARTET, "Cable 5 Depth", W_HELD, { { "Cable 5 From", 15 }, { "Cable 5 To", 22 } } },
    { EN_QUARTET, "Cable 6 From", W_HELD, { { "Cable 6 To", 22 }, { "Cable 7 From", 5 }, { "Cable 7 To", 55 }, { "Cable 7 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 6 To", W_HELD, { { "Cable 6 From", 15 }, { "Cable 6 To", 22 } } },
    { EN_QUARTET, "Cable 6 Depth", W_HELD, { { "Cable 6 From", 15 }, { "Cable 6 To", 22 } } },
    { EN_QUARTET, "Cable 7 From", W_HELD, { { "Cable 7 To", 22 }, { "Cable 8 From", 5 }, { "Cable 8 To", 55 }, { "Cable 8 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 7 To", W_HELD, { { "Cable 7 From", 15 }, { "Cable 7 To", 22 } } },
    { EN_QUARTET, "Cable 7 Depth", W_HELD, { { "Cable 7 From", 15 }, { "Cable 7 To", 22 } } },
    { EN_QUARTET, "Cable 8 From", W_HELD, { { "Cable 8 To", 22 }, { "Cable 9 From", 5 }, { "Cable 9 To", 55 }, { "Cable 9 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 8 To", W_HELD, { { "Cable 8 From", 15 }, { "Cable 8 To", 22 } } },
    { EN_QUARTET, "Cable 8 Depth", W_HELD, { { "Cable 8 From", 15 }, { "Cable 8 To", 22 } } },
    { EN_QUARTET, "Cable 9 From", W_HELD, { { "Cable 9 To", 22 }, { "Cable 10 From", 5 }, { "Cable 10 To", 55 }, { "Cable 10 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 9 To", W_HELD, { { "Cable 9 From", 15 }, { "Cable 9 To", 22 } } },
    { EN_QUARTET, "Cable 9 Depth", W_HELD, { { "Cable 9 From", 15 }, { "Cable 9 To", 22 } } },
    { EN_QUARTET, "Cable 10 From", W_HELD, { { "Cable 10 To", 22 }, { "Cable 11 From", 5 }, { "Cable 11 To", 55 }, { "Cable 11 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 10 To", W_HELD, { { "Cable 10 From", 15 }, { "Cable 10 To", 22 } } },
    { EN_QUARTET, "Cable 10 Depth", W_HELD, { { "Cable 10 From", 15 }, { "Cable 10 To", 22 } } },
    { EN_QUARTET, "Cable 11 From", W_HELD, { { "Cable 11 To", 22 }, { "Cable 12 From", 5 }, { "Cable 12 To", 55 }, { "Cable 12 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 11 To", W_HELD, { { "Cable 11 From", 15 }, { "Cable 11 To", 22 } } },
    { EN_QUARTET, "Cable 11 Depth", W_HELD, { { "Cable 11 From", 15 }, { "Cable 11 To", 22 } } },
    { EN_QUARTET, "Cable 12 From", W_HELD, { { "Cable 12 To", 22 }, { "Cable 13 From", 5 }, { "Cable 13 To", 55 }, { "Cable 13 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 12 To", W_HELD, { { "Cable 12 From", 15 }, { "Cable 12 To", 22 } } },
    { EN_QUARTET, "Cable 12 Depth", W_HELD, { { "Cable 12 From", 15 }, { "Cable 12 To", 22 } } },
    { EN_QUARTET, "Cable 13 From", W_HELD, { { "Cable 13 To", 22 }, { "Cable 14 From", 5 }, { "Cable 14 To", 55 }, { "Cable 14 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 13 To", W_HELD, { { "Cable 13 From", 15 }, { "Cable 13 To", 22 } } },
    { EN_QUARTET, "Cable 13 Depth", W_HELD, { { "Cable 13 From", 15 }, { "Cable 13 To", 22 } } },
    { EN_QUARTET, "Cable 14 From", W_HELD, { { "Cable 14 To", 22 }, { "Cable 15 From", 5 }, { "Cable 15 To", 55 }, { "Cable 15 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 14 To", W_HELD, { { "Cable 14 From", 15 }, { "Cable 14 To", 22 } } },
    { EN_QUARTET, "Cable 14 Depth", W_HELD, { { "Cable 14 From", 15 }, { "Cable 14 To", 22 } } },
    { EN_QUARTET, "Cable 15 From", W_HELD, { { "Cable 15 To", 22 }, { "Cable 16 From", 5 }, { "Cable 16 To", 55 }, { "Cable 16 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Cable 15 To", W_HELD, { { "Cable 15 From", 15 }, { "Cable 15 To", 22 } } },
    { EN_QUARTET, "Cable 15 Depth", W_HELD, { { "Cable 15 From", 15 }, { "Cable 15 To", 22 } } },
    { EN_QUARTET, "Cable 16 From", W_HELD, { { "Cable 16 To", 22 }, { "Cable 1 From", 5 }, { "Cable 1 To", 55 }, { "Cable 1 Depth", 1.0f } } },     /* (at its top it is MULT 2D: LFO 1 into MULT 2A by another cable) */
    { EN_QUARTET, "Sync Enable", W_HELD, { { "Mixer 2", 0.7f }, { "Oscillator 2 Sync", 1 }, { "Oscillator 2 Fine", 0.8f } } },
    { EN_QUARTET, "L F O 1 to Pulse Width", W_HELD, { { "Oscillator 1 Wave", 2 } } },
    { EN_QUARTET, "Arp Seq Mode", W_HELD, { { "Arp Seq Play", 1 } } },
    { EN_QUARTET, "Cable 16 To", W_HELD, { { "Cable 16 From", 15 }, { "Cable 16 To", 22 } } },
    { EN_QUARTET, "Cable 16 Depth", W_HELD, { { "Cable 16 From", 15 }, { "Cable 16 To", 22 } } },
    { EN_STRUM, "Force By", W_HELD, { { "@press", 1.0f } } },            /* (PRESS swells a held string with the pad's pressure: 11.4) */
    { EN_WAVES, "Oscillator A Warp", W_HELD, { { "Oscillator A Warp Amount", 0.5f } } },
    { EN_WAVES, "Oscillator A Warp Amount", W_HELD, { { "Oscillator A Warp", 1 } } },
    { EN_WAVES, "Oscillator A Detune", W_HELD, { { "Oscillator A Unison", 3 } } },
    { EN_WAVES, "Oscillator A Spread", W_HELD, { { "Oscillator A Unison", 3 } } },
    { EN_WAVES, "Oscillator B Table", W_HELD, { { "Oscillator B Level", 0.7f } } },
    { EN_WAVES, "Oscillator B Position", W_HELD, { { "Oscillator B Level", 0.7f } } },
    { EN_WAVES, "Oscillator B Octave", W_HELD, { { "Oscillator B Level", 0.7f } } },
    { EN_WAVES, "Oscillator B Semitone", W_HELD, { { "Oscillator B Level", 0.7f } } },
    { EN_WAVES, "Oscillator B Fine", W_HELD, { { "Oscillator B Level", 0.7f } } },
    { EN_WAVES, "Oscillator B Unison", W_HELD, { { "Oscillator B Level", 0.7f } } },
    { EN_WAVES, "Oscillator B Pan", W_HELD, { { "Oscillator B Level", 0.7f } } },
    { EN_WAVES, "Oscillator B Warp", W_HELD, { { "Oscillator B Level", 0.7f }, { "Oscillator B Warp Amount", 0.5f } } },
    { EN_WAVES, "Oscillator B Warp Amount", W_HELD, { { "Oscillator B Level", 0.7f }, { "Oscillator B Warp", 1 } } },
    { EN_WAVES, "Oscillator B Detune", W_HELD, { { "Oscillator B Level", 0.7f }, { "Oscillator B Unison", 3 } } },
    { EN_WAVES, "Oscillator B Spread", W_HELD, { { "Oscillator B Level", 0.7f }, { "Oscillator B Unison", 3 } } },
    { EN_WAVES, "Sub Wave", W_HELD, { { "Sub Level", 0.7f } } },
    { EN_WAVES, "Sub Octave", W_HELD, { { "Sub Level", 0.7f } } },
    { EN_WAVES, "Filter 2 Type", W_HELD, { { "Oscillator A to Filter 2", 0.5f } } },
    { EN_WAVES, "Filter 2 Slope", W_HELD, { { "Oscillator A to Filter 2", 0.5f } } },
    { EN_WAVES, "Filter 2 Cutoff", W_HELD, { { "Oscillator A to Filter 2", 0.5f } } },
    { EN_WAVES, "Filter 2 Resonance", W_HELD, { { "Oscillator A to Filter 2", 0.5f } } },
    { EN_WAVES, "Filter 2 Drive", W_HELD, { { "Oscillator A to Filter 2", 0.5f } } },
    { EN_WAVES, "Oscillator B to Filter 2", W_HELD, { { "Oscillator B Level", 0.7f } } },
    { EN_WAVES, "Sub to Filter 2", W_HELD, { { "Sub Level", 0.7f } } },
    { EN_WAVES, "Envelope 1 Attack", W_ATTACK, { { "Envelope 1 Attack", 0.5f } } },
    { EN_WAVES, "Envelope 1 Release", W_RELEASE, { { 0, 0 } } },
    { EN_WAVES, "Envelope 2 Attack", W_ATTACK, { { "Envelope 2 Attack", 0.5f }, { "Matrix 1 Source", 2 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "Envelope 2 Decay", W_HELD, { { "Matrix 1 Source", 2 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "Envelope 2 Sustain", W_HELD, { { "Matrix 1 Source", 2 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "Envelope 2 Release", W_RELEASE, { { "Matrix 1 Source", 2 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "Envelope 3 Attack", W_ATTACK, { { "Envelope 3 Attack", 0.5f }, { "Matrix 1 Source", 3 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "Envelope 3 Decay", W_HELD, { { "Matrix 1 Source", 3 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "Envelope 3 Sustain", W_HELD, { { "Matrix 1 Source", 3 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "Envelope 3 Release", W_RELEASE, { { "Matrix 1 Source", 3 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "L F O 1 Wave", W_HELD, { { "Matrix 1 Source", 4 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "L F O 1 Rate", W_HELD, { { "Matrix 1 Source", 4 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "L F O 2 Wave", W_HELD, { { "Matrix 1 Source", 5 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "L F O 2 Rate", W_HELD, { { "Matrix 1 Source", 5 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 1 Source", W_HELD, { { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 1 Target", W_HELD, { { "Matrix 1 Source", 1 }, { "Matrix 1 Target", 11 }, { "Matrix 1 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 1 Depth", W_HELD, { { "Matrix 1 Source", 1 }, { "Matrix 1 Target", 11 } } },
    { EN_WAVES, "Matrix 2 Source", W_HELD, { { "Matrix 2 Target", 11 }, { "Matrix 2 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 2 Target", W_HELD, { { "Matrix 2 Source", 1 }, { "Matrix 2 Target", 11 }, { "Matrix 2 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 2 Depth", W_HELD, { { "Matrix 2 Source", 1 }, { "Matrix 2 Target", 11 } } },
    { EN_WAVES, "Matrix 3 Source", W_HELD, { { "Matrix 3 Target", 11 }, { "Matrix 3 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 3 Target", W_HELD, { { "Matrix 3 Source", 1 }, { "Matrix 3 Target", 11 }, { "Matrix 3 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 3 Depth", W_HELD, { { "Matrix 3 Source", 1 }, { "Matrix 3 Target", 11 } } },
    { EN_WAVES, "Matrix 4 Source", W_HELD, { { "Matrix 4 Target", 11 }, { "Matrix 4 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 4 Target", W_HELD, { { "Matrix 4 Source", 1 }, { "Matrix 4 Target", 11 }, { "Matrix 4 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 4 Depth", W_HELD, { { "Matrix 4 Source", 1 }, { "Matrix 4 Target", 11 } } },
    { EN_WAVES, "Matrix 5 Source", W_HELD, { { "Matrix 5 Target", 11 }, { "Matrix 5 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 5 Target", W_HELD, { { "Matrix 5 Source", 1 }, { "Matrix 5 Target", 11 }, { "Matrix 5 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 5 Depth", W_HELD, { { "Matrix 5 Source", 1 }, { "Matrix 5 Target", 11 } } },
    { EN_WAVES, "Matrix 6 Source", W_HELD, { { "Matrix 6 Target", 11 }, { "Matrix 6 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 6 Target", W_HELD, { { "Matrix 6 Source", 1 }, { "Matrix 6 Target", 11 }, { "Matrix 6 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 6 Depth", W_HELD, { { "Matrix 6 Source", 1 }, { "Matrix 6 Target", 11 } } },
    { EN_WAVES, "Matrix 7 Source", W_HELD, { { "Matrix 7 Target", 11 }, { "Matrix 7 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 7 Target", W_HELD, { { "Matrix 7 Source", 1 }, { "Matrix 7 Target", 11 }, { "Matrix 7 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 7 Depth", W_HELD, { { "Matrix 7 Source", 1 }, { "Matrix 7 Target", 11 } } },
    { EN_WAVES, "Matrix 8 Source", W_HELD, { { "Matrix 8 Target", 11 }, { "Matrix 8 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 8 Target", W_HELD, { { "Matrix 8 Source", 1 }, { "Matrix 8 Target", 11 }, { "Matrix 8 Depth", 0.2f } } },
    { EN_WAVES, "Matrix 8 Depth", W_HELD, { { "Matrix 8 Source", 1 }, { "Matrix 8 Target", 11 } } },
    { EN_WAVES, "Table Cut", W_HELD, { { "@sound", 1 }, { "Oscillator A Table", 40 } } },
    { EN_SUB, "Filter Attack", W_ATTACK, { { "Filter Attack", 0.8f } } },
    { EN_SUB, "Filter Decay", W_HELD, { { "Filter Decay", 0.85f }, { "Filter Sustain", 0 } } },
    { EN_SUB, "Filter Release", W_RELEASE, { { "Filter Release", 0.8f }, { "Release", 0.8f } } },
    { EN_SUB, "Attack", W_ATTACK, { { "Attack", 0.8f } } },
    { EN_SUB, "Release", W_RELEASE, { { "Release", 0.8f } } },
    { EN_SUB, "LFO Rate", W_HELD, { { "LFO to Pitch", 0.5f } } },
    { EN_SUB, "LFO Wave", W_HELD, { { "LFO to Pitch", 0.5f } } },
    { EN_FM, "Attack", W_ATTACK, { { "Attack", 0.8f } } },
    { EN_FM, "Release", W_RELEASE, { { "Release", 0.8f } } },
    { EN_FM, "Vibrato Rate", W_HELD, { { "Vibrato Depth", 0.5f } } },
    { EN_PLUCK, "Release", W_RELEASE, { { "Release", 0.8f } } },
    { EN_PLUCK, "Second String Detune", W_HELD, { { "Second String Level", 0.7f } } },
    { EN_TONE, "Ratio A", W_HELD, { { "A Level", 127 } } },
    { EN_TONE, "Ratio B", W_HELD, { { "Mix", 0 }, { "B Level", 127 } } },
    { EN_TONE, "Detune", W_HELD, { { "A Level", 127 } } },
    { EN_TONE, "Feedback", W_HELD, { { "A Level", 127 } } },
    { EN_TONE, "Mix", W_HELD, { { "A Level", 127 } } },
    { EN_TONE, "Offset A", W_HELD, { { "A Level", 127 } } },
    { EN_TONE, "Offset B1", W_HELD, { { "Mix", 0 } } },
    { EN_TONE, "Offset B2", W_HELD, { { "B Level", 127 } } },
    { EN_TONE, "A Attack", W_ATTACK, { { "A Level", 127 }, { "A Attack", 64 } } },
    { EN_TONE, "A Decay", W_HELD, { { "A Level", 127 }, { "A End", 0 }, { "A Decay", 100 } } },
    { EN_TONE, "A End", W_HELD, { { "A Level", 127 }, { "A End", 64 } } },
    { EN_TONE, "B Attack", W_ATTACK, { { "B Level", 127 }, { "B Attack", 64 } } },
    { EN_TONE, "B Decay", W_HELD, { { "B Level", 127 }, { "B End", 0 }, { "B Decay", 100 } } },
    { EN_TONE, "B End", W_HELD, { { "B Level", 127 }, { "B End", 64 } } },
    { EN_TONE, "A Delay", W_ATTACK, { { "A Level", 127 }, { "A Delay", 64 } } },
    { EN_TONE, "B Delay", W_ATTACK, { { "B Level", 127 }, { "B Delay", 64 } } },
    { EN_TONE, "Velocity", W_HELD, { { "A Level", 127 } } },
    { EN_TONE, "A Key Track", W_HELD, { { "A Level", 127 } } },
    { EN_TONE, "B1 Key Track", W_HELD, { { "B Level", 127 } } },
    { EN_TONE, "B2 Key Track", W_HELD, { { "B Level", 127 } } },
    { EN_TONE, "Ratio B2", W_HELD, { { "B Level", 127 } } },
    { EN_TONE, "Filter Attack", W_ATTACK, { { "Filter Frequency", 0.3f }, { "Filter Depth", 0.9f }, { "Filter Attack", 80 } } },
    { EN_TONE, "Filter Decay", W_HELD, { { "Filter Frequency", 0.3f }, { "Filter Depth", 0.9f }, { "Filter Decay", 100 } } },
    { EN_TONE, "Filter Sustain", W_HELD, { { "Filter Frequency", 0.3f }, { "Filter Depth", 0.9f }, { "Filter Decay", 0 } } },
    { EN_TONE, "Filter Release", W_RELEASE, { { "Filter Frequency", 0.3f }, { "Filter Depth", 0.9f }, { "Filter Sustain", 127 }, { "Filter Release", 100 } } },
    { EN_TONE, "Filter Delay", W_ATTACK, { { "Filter Frequency", 0.3f }, { "Filter Depth", 0.9f }, { "Filter Delay", 64 } } },
    { EN_TONE, "Filter Key Track", W_HELD, { { "Filter Frequency", 0.4f } } },
    { EN_TONE, "Amp Attack", W_ATTACK, { { "Amp Attack", 100 } } },
    { EN_TONE, "Amp Release", W_RELEASE, { { "Amp Release", 100 } } },
    { EN_TONE, "L F O 1 Speed", W_HELD, { { "L F O 1 Destination", 1 }, { "L F O 1 Depth", 0.9f } } },
    { EN_TONE, "L F O 1 Multiplier", W_HELD, { { "L F O 1 Destination", 1 }, { "L F O 1 Depth", 0.9f } } },
    { EN_TONE, "L F O 1 Fade", W_HELD, { { "L F O 1 Destination", 1 }, { "L F O 1 Depth", 0.9f } } },
    { EN_TONE, "L F O 1 Destination", W_HELD, { { "L F O 1 Destination", 1 }, { "L F O 1 Depth", 0.9f } } },
    { EN_TONE, "L F O 1 Phase", W_HELD, { { "L F O 1 Destination", 1 }, { "L F O 1 Depth", 0.9f } } },
    { EN_TONE, "L F O 1 Depth", W_HELD, { { "L F O 1 Destination", 1 } } },
    { EN_TONE, "L F O 2 Speed", W_HELD, { { "L F O 2 Destination", 1 }, { "L F O 2 Depth", 0.9f } } },
    { EN_TONE, "L F O 2 Multiplier", W_HELD, { { "L F O 2 Destination", 1 }, { "L F O 2 Depth", 0.9f } } },
    { EN_TONE, "L F O 2 Fade", W_HELD, { { "L F O 2 Destination", 1 }, { "L F O 2 Depth", 0.9f } } },
    { EN_TONE, "L F O 2 Destination", W_HELD, { { "L F O 2 Destination", 1 }, { "L F O 2 Depth", 0.9f } } },
    { EN_TONE, "L F O 2 Phase", W_HELD, { { "L F O 2 Destination", 1 }, { "L F O 2 Depth", 0.9f } } },
    { EN_TONE, "L F O 2 Depth", W_HELD, { { "L F O 2 Destination", 1 } } },
    { EN_TONE, "L F O 3 Speed", W_HELD, { { "L F O 3 Destination", 1 }, { "L F O 3 Depth", 0.9f } } },
    { EN_TONE, "L F O 3 Multiplier", W_HELD, { { "L F O 3 Destination", 1 }, { "L F O 3 Depth", 0.9f } } },
    { EN_TONE, "L F O 3 Fade", W_HELD, { { "L F O 3 Destination", 1 }, { "L F O 3 Depth", 0.9f } } },
    { EN_TONE, "L F O 3 Destination", W_HELD, { { "L F O 3 Destination", 1 }, { "L F O 3 Depth", 0.9f } } },
    { EN_TONE, "L F O 3 Phase", W_HELD, { { "L F O 3 Destination", 1 }, { "L F O 3 Depth", 0.9f } } },
    { EN_TONE, "L F O 3 Depth", W_HELD, { { "L F O 3 Destination", 1 } } },
    { EN_TONE, "Hold", W_HELD, { { "Amp Mode", 1 }, { "Hold", 64 } } },
    { EN_TONE, "Filter Shape", W_HELD, { { "Filter Type", 4 }, { "Filter Frequency", 0.5f } } },
    { EN_TONE, "Filter Gain", W_HELD, { { "Filter Type", 7 }, { "Filter Frequency", 0.5f } } },
    { EN_TONE, "Unison Detune", W_HELD, { { "Unison", 4 } } },
    { EN_TONE, "Unison Spread", W_HELD, { { "Unison", 4 } } },
    { EN_TONE, "Mod 1 Source", W_HELD, { { "Mod 1 Source", 1 }, { "Mod 1 Destination", 1 }, { "Mod 1 Depth", 127 } } },
    { EN_TONE, "Mod 1 Destination", W_HELD, { { "Mod 1 Source", 1 }, { "Mod 1 Destination", 1 }, { "Mod 1 Depth", 127 } } },
    { EN_TONE, "Mod 1 Depth", W_HELD, { { "Mod 1 Source", 1 }, { "Mod 1 Destination", 1 } } },
    { EN_TONE, "Mod 2 Source", W_HELD, { { "Mod 2 Source", 1 }, { "Mod 2 Destination", 1 }, { "Mod 2 Depth", 127 } } },
    { EN_TONE, "Mod 2 Destination", W_HELD, { { "Mod 2 Source", 1 }, { "Mod 2 Destination", 1 }, { "Mod 2 Depth", 127 } } },
    { EN_TONE, "Mod 2 Depth", W_HELD, { { "Mod 2 Source", 1 }, { "Mod 2 Destination", 1 } } },
    { EN_TONE, "Mod 3 Source", W_HELD, { { "Mod 3 Source", 1 }, { "Mod 3 Destination", 1 }, { "Mod 3 Depth", 127 } } },
    { EN_TONE, "Mod 3 Destination", W_HELD, { { "Mod 3 Source", 1 }, { "Mod 3 Destination", 1 }, { "Mod 3 Depth", 127 } } },
    { EN_TONE, "Mod 3 Depth", W_HELD, { { "Mod 3 Source", 1 }, { "Mod 3 Destination", 1 } } },
    { EN_TONE, "Mod 4 Source", W_HELD, { { "Mod 4 Source", 1 }, { "Mod 4 Destination", 1 }, { "Mod 4 Depth", 127 } } },
    { EN_TONE, "Mod 4 Destination", W_HELD, { { "Mod 4 Source", 1 }, { "Mod 4 Destination", 1 }, { "Mod 4 Depth", 127 } } },
    { EN_TONE, "Mod 4 Depth", W_HELD, { { "Mod 4 Source", 1 }, { "Mod 4 Destination", 1 } } },
    { EN_TONE, "Mod 5 Source", W_HELD, { { "Mod 5 Source", 1 }, { "Mod 5 Destination", 1 }, { "Mod 5 Depth", 127 } } },
    { EN_TONE, "Mod 5 Destination", W_HELD, { { "Mod 5 Source", 1 }, { "Mod 5 Destination", 1 }, { "Mod 5 Depth", 127 } } },
    { EN_TONE, "Mod 5 Depth", W_HELD, { { "Mod 5 Source", 1 }, { "Mod 5 Destination", 1 } } },
    { EN_TONE, "Mod 6 Source", W_HELD, { { "Mod 6 Source", 1 }, { "Mod 6 Destination", 1 }, { "Mod 6 Depth", 127 } } },
    { EN_TONE, "Mod 6 Destination", W_HELD, { { "Mod 6 Source", 1 }, { "Mod 6 Destination", 1 }, { "Mod 6 Depth", 127 } } },
    { EN_TONE, "Mod 6 Depth", W_HELD, { { "Mod 6 Source", 1 }, { "Mod 6 Destination", 1 } } },
    { EN_TONE, "Mod 7 Source", W_HELD, { { "Mod 7 Source", 1 }, { "Mod 7 Destination", 1 }, { "Mod 7 Depth", 127 } } },
    { EN_TONE, "Mod 7 Destination", W_HELD, { { "Mod 7 Source", 1 }, { "Mod 7 Destination", 1 }, { "Mod 7 Depth", 127 } } },
    { EN_TONE, "Mod 7 Depth", W_HELD, { { "Mod 7 Source", 1 }, { "Mod 7 Destination", 1 } } },
    { EN_TONE, "Mod 8 Source", W_HELD, { { "Mod 8 Source", 1 }, { "Mod 8 Destination", 1 }, { "Mod 8 Depth", 127 } } },
    { EN_TONE, "Mod 8 Destination", W_HELD, { { "Mod 8 Source", 1 }, { "Mod 8 Destination", 1 }, { "Mod 8 Depth", 127 } } },
    { EN_TONE, "Mod 8 Depth", W_HELD, { { "Mod 8 Source", 1 }, { "Mod 8 Destination", 1 } } },
    { EN_STRUM, "Amp Drive", W_HELD, { { "Amp", 1 } } },
    { EN_STRUM, "Tuning", W_HELD, { { "Tuning", 1 } } },
    { EN_STRUM, "Hand Position", W_HELD, { { "Chord", 1 } } },
    { EN_STRUM, "Own Tuning String 1", W_HELD, { { "Tuning", 7 } } },
    { EN_STRUM, "Own Tuning String 2", W_HELD, { { "Tuning", 7 } } },
    { EN_STRUM, "Own Tuning String 3", W_HELD, { { "Tuning", 7 } } },
    { EN_STRUM, "Own Tuning String 4", W_HELD, { { "Tuning", 7 } } },
    { EN_STRUM, "Own Tuning String 5", W_HELD, { { "Tuning", 7 } } },
    { EN_STRUM, "Own Tuning String 6", W_HELD, { { "Tuning", 7 }, { "String", 3 } } },
    { EN_BRACKISH, "Damp", W_RELEASE, { { "Damp", 0.2f } } },
    { EN_BRACKISH, "Focus", W_HELD, { { "Water", 0.9f }, { "Ear height", 0.1f } } },      /* (what the ear hears of the water: under it) */
    { EN_BRACKISH, "Rain", W_SLOW, { { 0, 0 } } },
    { EN_BRACKISH, "Stones", W_SLOW, { { "Motion", 3 } } },
    { EN_BRACKISH, "How many", W_SLOW, { { "Motion", 3 } } },
    { EN_BRACKISH, "Creature", W_SLOW, { { 0, 0 } } },
    { EN_BRACKISH, "Count", W_SLOW, { { 0, 0 } } },
    { EN_BRACKISH, "Nerves", W_SLOW, { { 0, 0 } } },
    { EN_BRACKISH, "Notes", W_SLOW, { { 0, 0 } } },
    { EN_BRACKISH, "Grid", W_SLOW, { { 0, 0 } } },
    { EN_EVIL, "PAL Clock", W_HELD, { { "PAL 1 Depth", 0.9f } } },
    { EN_EVIL, "PAL 1 Wave", W_HELD, { { "PAL 1 Depth", 0.9f } } },
    { EN_EVIL, "PAL 1 To", W_HELD, { { "PAL 1 Depth", 0.9f } } },
    { EN_EVIL, "PAL 1 Speed", W_HELD, { { "PAL 1 Depth", 0.9f } } },
    { EN_EVIL, "PAL 1 Phase", W_HELD, { { "PAL 1 Depth", 0.9f } } },
    { EN_EVIL, "PAL 1 Fade", W_HELD, { { "PAL 1 Depth", 0.9f } } },
    { EN_EVIL, "PAL 1 Trigger", W_HELD, { { "PAL 1 Depth", 0.9f } } },
    { EN_EVIL, "PAL 2 Wave", W_HELD, { { "PAL 2 Depth", 0.9f } } },
    { EN_EVIL, "PAL 2 To", W_HELD, { { "PAL 2 Depth", 0.9f } } },
    { EN_EVIL, "PAL 2 Speed", W_HELD, { { "PAL 2 Depth", 0.9f } } },
    { EN_EVIL, "PAL 2 Phase", W_HELD, { { "PAL 2 Depth", 0.9f } } },
    { EN_EVIL, "PAL 2 Fade", W_HELD, { { "PAL 2 Depth", 0.9f } } },
    { EN_EVIL, "PAL 2 Trigger", W_HELD, { { "PAL 2 Depth", 0.9f } } },
    { EN_EVIL, "PAL 3 Wave", W_HELD, { { "PAL 3 Depth", 0.9f } } },
    { EN_EVIL, "PAL 3 To", W_HELD, { { "PAL 3 Depth", 0.9f } } },
    { EN_EVIL, "PAL 3 Speed", W_HELD, { { "PAL 3 Depth", 0.9f } } },
    { EN_EVIL, "PAL 3 Phase", W_HELD, { { "PAL 3 Depth", 0.9f } } },
    { EN_EVIL, "PAL 3 Fade", W_HELD, { { "PAL 3 Depth", 0.9f }, { "PAL 3 Wave", 0 } } },
    { EN_EVIL, "Oscillator 2 Coarse", W_HELD, { { "Oscillator 2 Wave", 2 } } },
    { EN_EVIL, "Oscillator 2 Fine", W_HELD, { { "Oscillator 2 Wave", 2 } } },
    { EN_EVIL, "Oscillator 2 Width", W_HELD, { { "Oscillator 2 Wave", 3 } } },
    { EN_EVIL, "Oscillator 2 Sync and Ring", W_HELD, { { "Oscillator 2 Wave", 2 }, { "Oscillator 2 Coarse", 7 } } },
    { EN_EVIL, "Oscillator 3 Coarse", W_HELD, { { "Oscillator 3 Wave", 2 } } },
    { EN_EVIL, "Oscillator 3 Fine", W_HELD, { { "Oscillator 3 Wave", 2 } } },
    { EN_EVIL, "Oscillator 3 Width", W_HELD, { { "Oscillator 3 Wave", 3 } } },
    { EN_EVIL, "Oscillator 3 Sync and Ring", W_HELD, { { "Oscillator 3 Wave", 2 }, { "Oscillator 3 Coarse", 7 } } },
    { EN_EVIL, "Oscillator Detune", W_HELD, { { "Oscillator 2 Wave", 2 } } },
    { EN_EVIL, "Envelope 1 Attack", W_ATTACK, { { "Envelope 1 Attack", 9 } } },
    { EN_EVIL, "Envelope 1 Decay", W_HELD, { { "Envelope 1 Decay", 11 }, { "Envelope 1 Sustain", 0 } } },
    { EN_EVIL, "Envelope 1 Release", W_RELEASE, { { "Envelope 1 Release", 9 } } },
    { EN_EVIL, "Envelope 2 Attack", W_ATTACK, { { "Oscillator 2 Wave", 2 }, { "Envelope 2 Link", 0 }, { "Envelope 2 Attack", 9 } } },
    { EN_EVIL, "Envelope 2 Decay", W_HELD, { { "Oscillator 2 Wave", 2 }, { "Envelope 2 Link", 0 }, { "Envelope 2 Decay", 11 }, { "Envelope 2 Sustain", 0 } } },
    { EN_EVIL, "Envelope 2 Sustain", W_HELD, { { "Oscillator 2 Wave", 2 }, { "Envelope 2 Link", 0 } } },
    { EN_EVIL, "Envelope 2 Release", W_RELEASE, { { "Oscillator 2 Wave", 2 }, { "Envelope 2 Link", 0 }, { "Envelope 2 Release", 9 } } },
    { EN_EVIL, "Envelope 3 Attack", W_ATTACK, { { "Oscillator 3 Wave", 2 }, { "Envelope 3 Link", 0 }, { "Envelope 3 Attack", 9 } } },
    { EN_EVIL, "Envelope 3 Decay", W_HELD, { { "Oscillator 3 Wave", 2 }, { "Envelope 3 Link", 0 }, { "Envelope 3 Decay", 11 }, { "Envelope 3 Sustain", 0 } } },
    { EN_EVIL, "Envelope 3 Sustain", W_HELD, { { "Oscillator 3 Wave", 2 }, { "Envelope 3 Link", 0 } } },
    { EN_EVIL, "Envelope 3 Release", W_RELEASE, { { "Oscillator 3 Wave", 2 }, { "Envelope 3 Link", 0 }, { "Envelope 3 Release", 9 } } },
    { EN_EVIL, "Envelope 2 Link", W_HELD, { { "Oscillator 2 Wave", 2 }, { "Envelope 2 Sustain", 0 } } },
    { EN_EVIL, "Envelope 3 Link", W_HELD, { { "Oscillator 3 Wave", 2 }, { "Envelope 3 Sustain", 0 } } },
    { EN_EVIL, "Filter Frequency", W_HELD, { { "Filter Mode", 1 } } },
    { EN_EVIL, "Filter Resonance", W_HELD, { { "Filter Mode", 1 }, { "Filter Frequency", 600 } } },
    { EN_EVIL, "Filter In", W_HELD, { { "Filter Mode", 1 }, { "Filter Frequency", 600 } } },
    { EN_EVIL, "Filter Envelope", W_HELD, { { "Filter Mode", 1 }, { "Filter Frequency", 300 } } },
    { EN_EVIL, "Filter Key Tracking", W_HELD, { { "Filter Mode", 1 }, { "Filter Frequency", 600 } } },
    { EN_EVIL, "Filter Envelope Attack", W_ATTACK, { { "Filter Mode", 1 }, { "Filter Frequency", 300 }, { "Filter Envelope", 0.9f }, { "Filter Envelope Attack", 0.5f } } },
    { EN_EVIL, "Filter Envelope Decay", W_HELD, { { "Filter Mode", 1 }, { "Filter Frequency", 300 }, { "Filter Envelope", 0.9f }, { "Filter Envelope Decay", 0.5f } } },
    { EN_EVIL, "Filter Envelope Sustain", W_HELD, { { "Filter Mode", 1 }, { "Filter Frequency", 300 }, { "Filter Envelope", 0.9f } } },
    { EN_EVIL, "Filter Envelope Release", W_RELEASE, { { "Filter Mode", 1 }, { "Filter Frequency", 300 }, { "Filter Envelope", 0.9f }, { "Filter Envelope Release", 0.5f } } },
    { EN_EVIL, "Chip", W_HELD, { { "Filter Mode", 1 }, { "Filter Frequency", 600 } } },
    { EN_EVIL, "Unison Detune", W_HELD, { { "Unison", 2 } } },
    { EN_EVIL, "Unison Spread", W_HELD, { { "Unison", 2 } } },
    { EN_ELASTI, "Crossfade", W_HELD, { { "Loop End", 0.01f } } },
    { EN_ELASTI, "Warp Macro", W_HELD, { { "Warp", 6 }, { "Interval 2", 12 } } },
    { EN_ELASTI, "Sample Steps", W_HELD, { { "Warp", 1 } } },
    { EN_ELASTI, "Loop Division", W_HELD, { { "Loop Division", 32 } } },
    { EN_ELASTI, "Grain Size", W_HELD, { { "Warp", 3 } } },
    { EN_ELASTI, "Grain Density", W_HELD, { { "Warp", 3 } } },
    { EN_ELASTI, "Grain Spread", W_HELD, { { "Warp", 3 } } },
    { EN_ELASTI, "Grain Speed", W_HELD, { { "Warp", 3 } } },
    { EN_ELASTI, "Grain Speed Random", W_HELD, { { "Warp", 3 } } },
    { EN_ELASTI, "Grain Direction", W_HELD, { { "Warp", 3 } } },
    { EN_ELASTI, "Chop Steps", W_HELD, { { "Warp", 2 } } },
    { EN_ELASTI, "Chop Slice Length", W_HELD, { { "Warp", 2 } } },
    { EN_ELASTI, "Chop Loop", W_HELD, { { "Warp", 2 } } },
    { EN_ELASTI, "Chop Attack", W_HELD, { { "Warp", 2 }, { "Chop Attack", 0.95f } } },
    { EN_ELASTI, "Chop Gate", W_HELD, { { "Warp", 2 } } },
    { EN_ELASTI, "Chop Release", W_HELD, { { "Warp", 2 }, { "Chop Gate", 0.1f }, { "Chop Release", 0.95f } } },
    { EN_ELASTI, "Slice Count", W_HELD, { { "Machine", 2 }, { "Slice Count", 2 } } },
    { EN_ELASTI, "Slice Play", W_HELD, { { "Machine", 2 }, { "Slice Count", 1 }, { "Slice Play", 4 }, { "Slice Reverse", 1 } } },
    { EN_ELASTI, "Slice Reverse", W_HELD, { { "Machine", 2 }, { "Slice Count", 1 } } },
    { EN_ELASTI, "Slice Sync", W_HELD, { { "Machine", 2 }, { "Slice Count", 1 } } },
    { EN_ELASTI, "Slice Rate", W_HELD, { { "Machine", 2 }, { "Slice Count", 1 }, { "Slice Sync", 0 } } },
    { EN_ELASTI, "Interval 1", W_HELD, { { "Warp", 6 }, { "Warp Macro", 1.0f } } },
    { EN_ELASTI, "Interval 2", W_HELD, { { "Warp", 6 }, { "Warp Macro", 1.0f } } },
    { EN_ELASTI, "Interval 3", W_HELD, { { "Warp", 6 }, { "Warp Macro", 1.0f } } },
    { EN_ELASTI, "O L A Window", W_HELD, { { "Warp", 4 }, { "Warp Macro", 1.0f }, { "Grain Density", 64 } } },
    { EN_ELASTI, "O L A Wander", W_HELD, { { "Warp", 4 }, { "Warp Macro", 1.0f }, { "Grain Density", 64 } } },
    { EN_ELASTI, "Pitch Window", W_HELD, { { "Warp", 5 } } },
    { EN_ELASTI, "Pitch Dispersion", W_HELD, { { "Warp", 5 }, { "Pitch Window", 0.2f } } },
    { EN_ELASTI, "Table Size", W_HELD, { { "Warp", 7 }, { "Warp Macro", 0.5f } } },
    { EN_ELASTI, "Cycle Width", W_HELD, { { "Warp", 7 } } },
    { EN_ELASTI, "Table L F O Rate", W_HELD, { { "Warp", 7 }, { "Table L F O Depth", 1.0f }, { "Table L F O Rate", 0.5f } } },
    { EN_ELASTI, "Table L F O Shape", W_HELD, { { "Warp", 7 }, { "Table L F O Depth", 1.0f }, { "Table L F O Rate", 0.5f } } },
    { EN_ELASTI, "Table L F O Depth", W_HELD, { { "Warp", 7 }, { "Table L F O Rate", 0.5f } } },
    { EN_ELASTI, "Freeze", W_HELD, { { "Warp", 8 } } },
    { EN_ELASTI, "Spectral Blur", W_HELD, { { "Warp", 8 } } },
    { EN_ELASTI, "Formant Shift", W_HELD, { { "Warp", 9 } } },
    { EN_ELASTI, "Filter Morph", W_HELD, { { "Filter Machine", 1 }, { "Filter Frequency", 0.5f } } },
    { EN_ELASTI, "Filter Mix", W_HELD, { { "Filter Machine", 3 }, { "Filter Frequency", 0.4f } } },
    { EN_ELASTI, "Filter Envelope Mode", W_HELD, { { "Filter Envelope Depth", 1.0f }, { "Filter Frequency", 0.3f } } },
    { EN_ELASTI, "Filter Attack", W_ATTACK, { { "Filter Envelope Depth", 1.0f }, { "Filter Frequency", 0.3f }, { "Filter Attack", 100 } } },
    { EN_ELASTI, "Filter Decay", W_ATTACK, { { "Filter Envelope Depth", 1.0f }, { "Filter Frequency", 0.3f }, { "Filter Envelope Mode", 0 }, { "Filter Decay", 100 } } },
    { EN_ELASTI, "Filter Sustain", W_HELD, { { "Filter Envelope Depth", 1.0f }, { "Filter Frequency", 0.3f }, { "Filter Envelope Mode", 0 }, { "Filter Decay", 20 } } },
    { EN_ELASTI, "Filter Release", W_RELEASE, { { "Filter Envelope Depth", 1.0f }, { "Filter Frequency", 0.3f }, { "Filter Envelope Mode", 0 }, { "Filter Release", 100 } } },
    { EN_ELASTI, "Filter Hold", W_HELD, { { "Filter Envelope Depth", 1.0f }, { "Filter Frequency", 0.3f } } },
    { EN_ELASTI, "Attack", W_ATTACK, { { "Attack", 100 } } },
    { EN_ELASTI, "Decay", W_ATTACK, { { "Envelope Mode", 0 }, { "Decay", 100 } } },
    { EN_ELASTI, "Sustain", W_HELD, { { "Envelope Mode", 0 }, { "Decay", 20 } } },
    { EN_ELASTI, "Release", W_RELEASE, { { "Envelope Mode", 0 }, { "Release", 100 } } },
    { EN_ELASTI, "Envelope Mode", W_HELD, { { "Decay", 20 } } },
    { EN_ELASTI, "L F O 1 Wave", W_HELD, { { "Mod 1 Source", 1 }, { "Mod 1 Depth", 1.0f }, { "L F O 1 Depth", 1.0f } } },
    { EN_ELASTI, "L F O 1 Mode", W_HELD, { { "Mod 1 Source", 1 }, { "Mod 1 Depth", 1.0f }, { "L F O 1 Depth", 1.0f } } },
    { EN_ELASTI, "L F O 1 Speed", W_HELD, { { "Mod 1 Source", 1 }, { "Mod 1 Depth", 1.0f }, { "L F O 1 Depth", 1.0f } } },
    { EN_ELASTI, "L F O 1 Depth", W_HELD, { { "Mod 1 Source", 1 }, { "Mod 1 Depth", 1.0f } } },
    { EN_ELASTI, "L F O 2 Wave", W_HELD, { { "Mod 1 Source", 2 }, { "Mod 1 Depth", 1.0f }, { "L F O 2 Depth", 1.0f } } },
    { EN_ELASTI, "L F O 2 Mode", W_HELD, { { "Mod 1 Source", 2 }, { "Mod 1 Depth", 1.0f }, { "L F O 2 Depth", 1.0f } } },
    { EN_ELASTI, "L F O 2 Speed", W_HELD, { { "Mod 1 Source", 2 }, { "Mod 1 Depth", 1.0f }, { "L F O 2 Depth", 1.0f } } },
    { EN_ELASTI, "L F O 2 Depth", W_HELD, { { "Mod 1 Source", 2 }, { "Mod 1 Depth", 1.0f } } },
    { EN_ELASTI, "Mod Attack", W_ATTACK, { { "Mod 1 Source", 3 }, { "Mod 1 Depth", 1.0f }, { "Mod Envelope Depth", 1.0f }, { "Mod Attack", 0.8f } } },
    { EN_ELASTI, "Mod Decay", W_ATTACK, { { "Mod 1 Source", 3 }, { "Mod 1 Depth", 1.0f }, { "Mod Envelope Depth", 1.0f }, { "Mod Decay", 0.8f } } },
    { EN_ELASTI, "Mod Sustain", W_HELD, { { "Mod 1 Source", 3 }, { "Mod 1 Depth", 1.0f }, { "Mod Envelope Depth", 1.0f }, { "Mod Decay", 0.3f } } },
    { EN_ELASTI, "Mod Release", W_RELEASE, { { "Mod 1 Source", 3 }, { "Mod 1 Destination", 3 }, { "Mod 1 Depth", 1.0f }, { "Mod Envelope Depth", 1.0f } } },
    { EN_ELASTI, "Mod Envelope Depth", W_HELD, { { "Mod 1 Source", 3 }, { "Mod 1 Depth", 1.0f } } },
    { EN_ELASTI, "Velocity Depth", W_HELD, { { "Mod 1 Source", 4 }, { "Mod 1 Depth", 1.0f } } },
    { EN_ELASTI, "Macro 1", W_HELD, { { "Mod 1 Source", 8 }, { "Mod 1 Depth", 1.0f } } },
    { EN_ELASTI, "Macro 2", W_HELD, { { "Mod 1 Source", 9 }, { "Mod 1 Depth", 1.0f } } },
    { EN_ELASTI, "Macro 3", W_HELD, { { "Mod 1 Source", 10 }, { "Mod 1 Depth", 1.0f } } },
    { EN_ELASTI, "Macro 4", W_HELD, { { "Mod 1 Source", 11 }, { "Mod 1 Depth", 1.0f } } },
    { EN_ELASTI, "Mod 1 Source", W_HELD, { { "Mod 1 Source", 8 }, { "Mod 1 Depth", 1.0f }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 1 Destination", W_HELD, { { "Mod 1 Source", 8 }, { "Mod 1 Depth", 1.0f }, { "Macro 1", 0.5f }, { "Mod 1 Destination", 1 } } },
    { EN_ELASTI, "Mod 1 Depth", W_HELD, { { "Mod 1 Source", 8 }, { "Mod 1 Destination", 1 }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 2 Source", W_HELD, { { "Mod 2 Source", 8 }, { "Mod 2 Depth", 1.0f }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 2 Destination", W_HELD, { { "Mod 2 Source", 8 }, { "Mod 2 Depth", 1.0f }, { "Macro 1", 0.5f }, { "Mod 2 Destination", 1 } } },
    { EN_ELASTI, "Mod 2 Depth", W_HELD, { { "Mod 2 Source", 8 }, { "Mod 2 Destination", 1 }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 3 Source", W_HELD, { { "Mod 3 Source", 8 }, { "Mod 3 Depth", 1.0f }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 3 Destination", W_HELD, { { "Mod 3 Source", 8 }, { "Mod 3 Depth", 1.0f }, { "Macro 1", 0.5f }, { "Mod 3 Destination", 1 } } },
    { EN_ELASTI, "Mod 3 Depth", W_HELD, { { "Mod 3 Source", 8 }, { "Mod 3 Destination", 1 }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 4 Source", W_HELD, { { "Mod 4 Source", 8 }, { "Mod 4 Depth", 1.0f }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 4 Destination", W_HELD, { { "Mod 4 Source", 8 }, { "Mod 4 Depth", 1.0f }, { "Macro 1", 0.5f }, { "Mod 4 Destination", 1 } } },
    { EN_ELASTI, "Mod 4 Depth", W_HELD, { { "Mod 4 Source", 8 }, { "Mod 4 Destination", 1 }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 5 Source", W_HELD, { { "Mod 5 Source", 8 }, { "Mod 5 Depth", 1.0f }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 5 Destination", W_HELD, { { "Mod 5 Source", 8 }, { "Mod 5 Depth", 1.0f }, { "Macro 1", 0.5f }, { "Mod 5 Destination", 1 } } },
    { EN_ELASTI, "Mod 5 Depth", W_HELD, { { "Mod 5 Source", 8 }, { "Mod 5 Destination", 1 }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 6 Source", W_HELD, { { "Mod 6 Source", 8 }, { "Mod 6 Depth", 1.0f }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 6 Destination", W_HELD, { { "Mod 6 Source", 8 }, { "Mod 6 Depth", 1.0f }, { "Macro 1", 0.5f }, { "Mod 6 Destination", 1 } } },
    { EN_ELASTI, "Mod 6 Depth", W_HELD, { { "Mod 6 Source", 8 }, { "Mod 6 Destination", 1 }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 7 Source", W_HELD, { { "Mod 7 Source", 8 }, { "Mod 7 Depth", 1.0f }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 7 Destination", W_HELD, { { "Mod 7 Source", 8 }, { "Mod 7 Depth", 1.0f }, { "Macro 1", 0.5f }, { "Mod 7 Destination", 1 } } },
    { EN_ELASTI, "Mod 7 Depth", W_HELD, { { "Mod 7 Source", 8 }, { "Mod 7 Destination", 1 }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 8 Source", W_HELD, { { "Mod 8 Source", 8 }, { "Mod 8 Depth", 1.0f }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Mod 8 Destination", W_HELD, { { "Mod 8 Source", 8 }, { "Mod 8 Depth", 1.0f }, { "Macro 1", 0.5f }, { "Mod 8 Destination", 1 } } },
    { EN_ELASTI, "Mod 8 Depth", W_HELD, { { "Mod 8 Source", 8 }, { "Mod 8 Destination", 1 }, { "Macro 1", 0.5f } } },
    { EN_ELASTI, "Hold", W_HELD, { { "Release", 60 } } },
    { -1, 0, 0, { { 0, 0 } } },
};
/* values that act only where a note begins: named, with why */
typedef struct { int en; const char *val; const char *why; } fd_excuse;
static const fd_excuse EXCUSED[] = {
    { EN_JUNE, "Portamento", "a glide's time: it acts only when a note moves to a new key" },
    { EN_QUARTET, "Mode", "the voice mode: which oscillator takes which key, chosen as keys come" },
    { EN_QUARTET, "Glide", "glide time: acts only when a note moves to a new key" },
    { EN_QUARTET, "Multi Trigger", "whether a new key starts the envelopes again: acts only when a key comes" },
    { EN_QUARTET, "Hold", "keeps the keys for ARP / SEQ when they are let go: acts only then" },
    { EN_QUARTET, "L F O 1 Pitch Assign", "chooses which oscillators LFO 1's PITCH moves: heard only with PITCH up, which a new sound has at nothing" },
    { EN_QUARTET, "Ping Pong", "crosses what the delay's lines write: heard a delay's time after it is turned (20 ms at the least), past the 12 ms judged" },
    { EN_QUARTET, "Arp Seq Rate", "ARP / SEQ's clock: a new rate takes over at its next step" },
    { EN_QUARTET, "Direction", "ARP / SEQ's order: read at its next step" },
    { EN_QUARTET, "Octaves Or Bank", "ARP / SEQ's octaves or bank: read at its next step" },
    { EN_QUARTET, "Sequence", "chooses a recorded sequence: none is recorded here, so each is silent alike" },
    { EN_WAVES, "L F O 1 Start", "a key-sync mode: where the LFO starts as a note begins" },
    { EN_WAVES, "L F O 2 Start", "a key-sync mode: where the LFO starts as a note begins" },
    { EN_WAVES, "Mode", "the voice mode: poly, mono or legato, chosen as keys come" },
    { EN_WAVES, "Glide", "glide time: acts only when a note moves to a new key" },
    { EN_SUB, "Glide", "glide time: acts only when a note moves to a new key" },
    { EN_SUB, "LFO Each Key", "whether a key's own LFO begins when it goes down: acts only when a key comes" },
    { EN_PLUCK, "Pluck Brightness", "shapes the pluck itself, which happens at the strike" },
    { EN_PLUCK, "Pick Position", "shapes the pluck itself, which happens at the strike" },
    { EN_PLUCK, "Velocity Amount", "a velocity amount: read at the strike" },
    { EN_PLUCK, "Velocity to Tone", "a hard key's brighter pick: the pick happens at the strike" },
    { EN_PLUCK, "Second String Width", "places the second string: heard only with UNISON up, which a new PLUCK has at nothing" },
    { EN_TONE, "A Trigger", "a trigger mode: it acts where a note begins" },
    { EN_TONE, "A Reset", "a reset mode: it acts where a note begins" },
    { EN_TONE, "B Trigger", "a trigger mode: it acts where a note begins" },
    { EN_TONE, "B Reset", "a reset mode: it acts where a note begins" },
    { EN_TONE, "Portamento", "a glide's mode: it acts only when a note moves to a new key" },
    { EN_TONE, "Glide Time", "a glide's time: it acts only when a note moves to a new key" },
    { EN_TONE, "Glide Slope", "a glide's mode: it acts only when a note moves to a new key" },
    { EN_TONE, "Voice Mode", "the voice mode: it acts where a note begins" },
    { EN_TONE, "Unison", "the voice count: it acts where a note begins" },
    { EN_TONE, "Priority", "the note priority: it acts where a note begins" },
    { EN_STRUM, "Pick Position", "where the pick strikes: it shapes the pluck, at the strike" },
    { EN_STRUM, "Pick Hardness", "how hard the pick is: it shapes the pluck, at the strike" },
    { EN_STRUM, "Strum Time", "a strum's time: when each string is struck" },
    { EN_STRUM, "Strum Direction", "a strum's direction: which string is struck first" },
    { EN_STRUM, "Human", "a strum's unevenness: when and how hard each string is struck" },
    { EN_STRUM, "Velocity", "a velocity amount: read at the strike" },
    { EN_STRUM, "String", "which string a note is given: the voice it takes, chosen at the strike" },
    { EN_BRACKISH, "Hardness", "how hard the hand is: it shapes the blow, at the strike" },
    { EN_BRACKISH, "Ripple", "a strike's ripples: which notes follow it, chosen at the strike" },
    { EN_BRACKISH, "Ripple time", "a strike's ripples: when each comes, chosen at the strike" },
    { EN_EVIL, "PAL 3 Trigger", "a trigger mode: where its shape starts, free or from the note" },
    { EN_EVIL, "Hard Restart", "a retrigger mode: acts only when a sounding chip is struck again" },
    { EN_EVIL, "Voice Mode", "the voice mode: poly or mono, chosen as keys come" },
    { EN_EVIL, "Unison", "the voice count: how many chips a note takes, at the key" },
    { EN_EVIL, "Portamento", "glide time: acts only when a note moves to a new key" },
    { EN_EVIL, "Glide", "glide mode: acts only when a note moves to a new key" },
    { EN_ELASTI, "Mode Fade", "a fade's time: it acts only while the warp is being changed" },
    { EN_ELASTI, "Playhead Return", "a reset mode: where the playhead goes when a loop key is let go" },
    { EN_ELASTI, "Portamento", "a glide mode: it acts only when a note moves to a new key" },
    { EN_ELASTI, "Poly", "the voice mode: one slice at a time or eight" },
    { EN_ELASTI, "Freeze", "a spectral value: it takes effect at the next FFT frame, within 23 ms (hop 1024 at 44.1 kHz)" },
    { EN_ELASTI, "Spectral Blur", "a spectral value: it takes effect at the next FFT frame, within 23 ms (hop 1024 at 44.1 kHz)" },
    { EN_ELASTI, "Formant Shift", "a spectral value: it takes effect at the next FFT frame, within 23 ms (hop 1024 at 44.1 kHz)" },
    { -1, 0, 0 },
};

static const int EN[] = { EN_SUB, EN_FM, EN_PLUCK, EN_TONE, EN_ELASTI, EN_JUNE, EN_QUARTET, EN_WAVES, EN_STRUM, EN_EVIL, EN_BRACKISH };
#define NEN ((int)(sizeof EN / sizeof EN[0]))
#define KEY 67                          /* G above middle C: off the pivot a key follow turns about */
#define HALF 60                         /* blocks before the turn */
#define AFTER 4                         /* blocks judged after it: about 12 ms */
#define SLOW 689                        /* .. and with W_SLOW: two seconds */
static float A[(HALF + SLOW) * 256], B[(HALF + SLOW) * 256];
static int g_after = AFTER;

static int pid(const fd_dev *d, const char *name)
{
    int k;
    for (k = 0; k < d->npar; k++)
        if (!strcmp(d->par[k].name, name))
            return d->par[k].id;
    return -1;
}
static float wire(const fd_param *p, int up)    /* near the top or near the bottom, as PARAM_SET takes it */
{
    return p->kind == K_CONT ? (up ? 0.9f : 0.1f) : up ? p->max : p->min;
}
static float SND[44100 * 2];
static void sound_at(int place)         /* a sweep from 220 Hz up, into one of the track's sixteen places for sounds */
{
    const int n = 44100 * 2;
    char *blob = calloc(1, 24 + sizeof(float) * (size_t)n);
    const fd_cmd k = { FC_PAD_SAMPLE, 0, 0, 0, -1, -1, -1, place, 0, 0, 0 };
    fd_reply r;
    int q;
    for (q = 0; q < n; q++)
        SND[q] = 0.6f * sinf(6.2831853f * (220.0f * (float)q / FD_SR + 0.25f * 220.0f * (float)q * (float)q / (FD_SR * (float)FD_SR)));
    snprintf(blob, 24, "%s", "SWEEP");
    memcpy(blob + 24, SND, sizeof(float) * (size_t)n);
    fd_cmd_apply(&k, blob, 24 + (int)sizeof(float) * n, &r);
    free(blob);
}
static void run(int e, const fd_dev *d, const fd_dep *dp, int id, int up, float *o)
{
    int i, k;
    g_after = dp && dp->when == W_SLOW ? SLOW : AFTER;
    srand(1), w_init(), w_new(), w_bpm(120);
    C(FC_TRACK_TYPE, 0, TY_SYNTH, 0, 0, 0);
    C(FC_ENGINE, 0, e, 0, 0, 0);
    C(FC_EXPR, 0, XS_BEND, 0, 0, 0.5f), C(FC_EXPR, 0, XS_WHEEL, 0, 0, 0), C(FC_EXPR, 0, XS_PRESS, 0, 0, 0);
    for (k = 0; dp && k < 4 && dp->dep[k].n; k++) {
        const char *n = dp->dep[k].n;
        if (!strcmp(n, "@sound"))
            sound_at((int)dp->dep[k].v - 1);
        else if (*n == '@')
            C(FC_EXPR, 0, !strcmp(n, "@bend") ? XS_BEND : !strcmp(n, "@wheel") ? XS_WHEEL : XS_PRESS, 0, 0, dp->dep[k].v);
        else
            C(FC_PARAM_SET, 0, pid(d, n), -2, (int)P.t[0].id_src, dp->dep[k].v);
    }
    if (!dp || dp->when != W_ATTACK)
        C(FC_PAD, 0, KEY, 100, 0, 0);
    for (i = 0; i < HALF; i++) {
        if (dp && (dp->when == W_ATTACK || dp->when == W_RELEASE) && i == HALF - 2)
            C(FC_PAD, 0, KEY, dp->when == W_ATTACK ? 100 : 0, 0, 0);
        memcpy(o + i * 256, w_render(128), 256 * sizeof(float));
    }
    if (id >= 0)
        C(FC_PARAM_SET, 0, id, -2, (int)P.t[0].id_src, wire(dev_param(d, id), up));
    for (i = HALF; i < HALF + g_after; i++)
        memcpy(o + i * 256, w_render(128), 256 * sizeof(float));
}
/* The other hands (7.1): one value of the instrument, near its top or its bottom, given by a macro turned from its
 * nothing to its full, by a modulator mapped onto it, or by a lock on a step that has no note, the clip started
 * under the held key. HOW: 0 the macro, 1 the modulator, 2 the lock. ACT 0: all the same but that. */
static const char *const HOWN[3] = { "a macro", "a modulator", "a lock on a step with no note" };
static void route(int e, const fd_dev *d, int id, int how, int act, float *o)
{
    const fd_param *p = dev_param(d, id);
    const float to = p->def < 0.5f ? 0.95f : 0.05f;
    uint32_t inst;
    int i;
    g_after = AFTER, srand(1), w_init(), w_new(), w_bpm(120);
    C(FC_TRACK_TYPE, 0, TY_SYNTH, 0, 0, 0);
    C(FC_ENGINE, 0, e, 0, 0, 0);
    inst = P.t[0].id_src;
    C(FC_EXPR, 0, XS_BEND, 0, 0, 0.5f), C(FC_EXPR, 0, XS_WHEEL, 0, 0, 0), C(FC_EXPR, 0, XS_PRESS, 0, 0, 0);
    if (how == 0)                                       /* the macro holds it from where it stands (at the macro's nothing) to the far end */
        C(FC_MAP, 0, id, ML_MAC, (int)inst, to - p->def);
    if (how == 1)                                       /* an LFO in the first slot */
        C(FC_MOD, 0, 0, 0, 1, 0);
    if (how == 2 && act)                                /* step 1 of clip 1 locks it, and has no note */
        K(FC_PARAM_SET, 0, 0, DV_SOUND, id, 0, 0, to);
    C(FC_PAD, 0, KEY, 100, 0, 0);
    for (i = 0; i < HALF; i++)
        memcpy(o + i * 256, w_render(128), 256 * sizeof(float));
    if (how == 0 && act)
        C(FC_MACRO, 0, 0, 0, 0, 1.0f);
    if (how == 1 && act)
        C(FC_MAP, 0, id, ML_MOD, (int)inst, to < p->def ? -0.8f : 0.8f);      /* (the same way as the macro and the lock go) */
    if (how == 2)
        K(FC_LAUNCH, 0, 0, -1, 1, 0, 0, 0), w_play(1);
    for (i = HALF; i < HALF + g_after; i++)
        memcpy(o + i * 256, w_render(128), 256 * sizeof(float));
}
static double moved(void)               /* how far the blocks after the turn are from the untouched run's */
{
    double s = 0;
    int i;
    for (i = HALF * 256; i < (HALF + g_after) * 256; i++)
        s += fabs((double)A[i] - B[i]);
    return s;
}

int main(int argc, char **argv)
{
    int e, k, bad = 0, nexc = 0;
    verbose = argc > 1 && !strcmp(argv[1], "-v");
    for (e = 0; e < NEN; e++) {
        const fd_dev *d = dev_engine(EN[e]);
        if (argc > 2 && strcmp(argv[2], FD_ENGINE_NAME[EN[e]]))
            continue;
        char un[2048] = "", ex[2048] = "";
        int nun = 0, i, pick = -1;
        nexc = 0;
        double held = 0;
        if (!d)
            continue;
        for (k = 0; k < d->npar; k++) {
            const fd_param *p = &d->par[k];
            const fd_dep *dp = 0;
            const fd_excuse *xc = 0;
            double base, g1, g2;
            if (EN[e] == EN_BRACKISH && !strcmp(p->name, "On hit"))      /* (not a value of the sound: what a step does to it, docs/M0-AUDIT.md 751) */
                continue;
            for (i = 0; DEPS[i].val; i++)
                if (DEPS[i].en == EN[e] && !strcmp(DEPS[i].val, p->name))
                    dp = &DEPS[i];
            for (i = 0; EXCUSED[i].val; i++)
                if (EXCUSED[i].en == EN[e] && !strcmp(EXCUSED[i].val, p->name))
                    xc = &EXCUSED[i];
            run(EN[e], d, dp, -1, 0, A), run(EN[e], d, dp, -1, 0, B), base = moved();
            if (!k)
                for (i = HALF * 256; i < (HALF + AFTER) * 256; i++)
                    held += fabs(A[i]);
            run(EN[e], d, dp, p->id, 1, B), g1 = moved();
            run(EN[e], d, dp, p->id, 0, B), g2 = moved();
            {
                const int heard = g1 > base * 2 + 1e-4 || g2 > base * 2 + 1e-4;
                if (verbose)
                    printf("   %-8s %-28s %s%s  (%.4f / %.4f, run to run %.4f)\n", FD_ENGINE_NAME[EN[e]], p->name, heard ? "heard" : "UNHEARD", xc ? ", excused" : "", g1, g2, base);
                if (heard && !dp && pick < 0 && p->kind == K_CONT && (p->flags & PF_LOCK))
                    pick = p->id;                       /* the value the other hands are tried on */
                if (!heard && xc)
                    snprintf(ex + strlen(ex), sizeof ex - strlen(ex), "%s%s", nexc++ ? ", " : "", p->name);
                else if (!heard)
                    snprintf(un + strlen(un), sizeof un - strlen(un), "%s%s", nun++ ? ", " : "", p->name);
            }
        }
        printf("%s %s: %d values, %d unheard on a held note%s%s%s%s\n", nun ? "FAIL" : "ok  ", FD_ENGINE_NAME[EN[e]], d->npar, nun, nun ? ": " : "", un,
               *ex ? "; excused: " : "", ex);
        if (held < 1e-3)
            printf("FAIL %s is silent with a key held\n", FD_ENGINE_NAME[EN[e]]), bad++;
        if (pick < 0)
            printf("FAIL %s has no value that turns smoothly and can be locked, to try the other hands on\n", FD_ENGINE_NAME[EN[e]]), bad++;
        else {
            char rt[256] = "";
            int h, nb = 0;
            for (h = 0; h < 3; h++) {
                double g;
                route(EN[e], d, pick, h, 0, A), route(EN[e], d, pick, h, 1, B), g = moved();
                if (!(g > 1e-4))
                    snprintf(rt + strlen(rt), sizeof rt - strlen(rt), "%s%s", nb++ ? ", " : "", HOWN[h]);
            }
            printf("%s %s: %s on a held note by a macro, a modulator and a lock on a step with no note%s%s\n", nb ? "FAIL" : "ok  ", FD_ENGINE_NAME[EN[e]], dev_param(d, pick)->name,
                   nb ? "; not by " : "", rt);
            bad += nb > 0;
        }
        bad += nun > 0;
    }
    printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad ? 1 : 0;
}
