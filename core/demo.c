/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The demo project: three scenes of a beat, a bass and chords, named, with an arrangement to start from. Laid into an
 * empty project (m_project_init first). It was the browser shim's; it is the core's so that any platform can ask for it. */
#include <stdio.h>

#include "core.h"

static void note(int t, int c, int step, int pitch, int vel, int len)
{
    m_note_add(&P.t[t].clip[c], step, pitch, vel, len * FD_SUB, 0);
}

void m_demo(void)
{
    static const uint8_t KICK[4] = { 0, 4, 8, 12 }, KICK2[5] = { 0, 3, 6, 10, 12 }, BASS[6] = { 0, 3, 6, 8, 11, 14 },
                         BP[6] = { 36, 36, 39, 36, 43, 41 }, CH[3][3] = { { 60, 63, 67 }, { 56, 60, 63 }, { 58, 62, 65 } };
    int i, k, c;
    P.bpm = 120;
    m_engine_set(&P.t[2], EN_FM, 0);                    /* keys: the FM electric piano */
    m_engine_set(&P.t[5], EN_PLUCK, 0), snprintf(P.t[5].name, sizeof P.t[5].name, "STRING");
    m_engine_set(&P.t[7], EN_FM, 1), snprintf(P.t[7].name, sizeof P.t[7].name, "BELL");
    for (i = 0; i < 8; i++)                             /* the second kit: all drum synths */
        m_drum_preset(&P.t[4].slot[i], i);
    snprintf(P.t[4].name, sizeof P.t[4].name, "SYN KIT");
    P.t[2].send[1] = 0.85f, P.t[1].send[0] = 0.0f, P.t[0].send[1] = 0.27f;       /* (0.45 and 0.12 into the REVERB from before the rooms, which was about 14 dB louder: 780) */
    i = m_insert_add(&P.t[2], -1, IN_CHORUS);           /* the keys' chorus: what their send to the third return was, as the track's own effect */
    if (i >= 0)                                         /* (the chorus that send had: one copy a side, no TONE, as before the review of the effects) */
        P.t[2].insp[i][2] = m_dw_of_mix(IN_CHORUS, 0.3f), P.t[2].insp[i][3] = 1, P.t[2].insp[i][5] = 1;     /* (its old MIX 30 as DRY/WET, as loud and in the same balance: docs/M0-AUDIT.md 233) */
    snprintf(P.t[2].name, sizeof P.t[2].name, "KEYS");
    snprintf(P.t[3].name, sizeof P.t[3].name, "SAMPLE");
    snprintf(P.t[4].name, sizeof P.t[4].name, "PERC");
    for (c = 0; c < 3; c++) {                           /* an arrangement to start from: the three scenes in turn, the parts entering one by one */
        m_arr_put(&P.t[0].tl, c * 64, 64, c);
        if (c)
            m_arr_put(&P.t[1].tl, c * 64, 64, c);
        m_arr_put(&P.t[2].tl, (c * 4 + (c ? 0 : 2)) * 16, (c ? 4 : 2) * 16, c);
    }
    m_arr_put(&P.t[1].tl, 32, 32, 0);
    P.loop_a = 64, P.loop_n = 64;
    {                                                   /* names, so the first thing seen reads as a song */
        static const char *const CN[3][3] = { { "BEAT A", "BEAT B", "BEAT FILL" }, { "SUB 1", "SUB 2", "SUB 3" }, { "CHORDS", "CHORDS 2", "STABS" } };
        static const char *const SN[3] = { "INTRO", "VERSE", "CHORUS" };
        for (c = 0; c < 3; c++) {
            snprintf(P.scene[c], sizeof P.scene[c], "%s", SN[c]);
            for (i = 0; i < 3; i++)
                snprintf(P.t[i].clip[c].name, sizeof P.t[i].clip[c].name, "%s", CN[i][c]);
        }
    }
    for (c = 0; c < 3; c++) {                           /* three scenes */
        fd_clip *kit = &P.t[0].clip[c], *bass = &P.t[1].clip[c], *keys = &P.t[2].clip[c];
        kit->used = bass->used = keys->used = 1;
        for (i = 0; i < (c ? 5 : 4); i++)
            note(0, c, c ? KICK2[i] : KICK[i], 36, 110, 1);
        for (i = 4; i < 16; i += 8)
            note(0, c, i, 37, 100, 1);                  /* snare */
        for (i = c == 2 ? 0 : 2; i < 16; i += c == 2 ? 1 : 4)
            note(0, c, i, 38, i % 4 == 2 ? 96 : 60, 1); /* hat */
        for (i = 0; i < 6; i++)
            note(1, c, BASS[i], BP[(i + c) % 6], 100, 2);
        for (k = 0; k < 3; k++) {
            note(2, c, 0, CH[c][k], 90, 5);
            note(2, c, 10, CH[(c + 1) % 3][k], 80, 4);
        }
    }
    m_ids_fix(&P);                                      /* the instruments and drum synths put in above are new devices */
}
