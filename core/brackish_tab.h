/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BRACKISH's tables: its values, their words, its presets, its dice. Made by tests/brackish-tables.mjs from the approved
 * tests/brackish/values.js and throw.js, and changed nowhere else. A file asks for the part it needs: BK_TAB_VALUES
 * (core/devices.c) or BK_TAB_SOUND (core/brackish.c). */
#ifdef BK_TAB_VALUES
static const char *const BK_MATERIAL_W[] = {
    "GLASS", "STEEL", "CLAY", "WOOD", "SKIN",
};
static const char *const BK_LIQUID_W[] = {
    "WATER", "HONEY", "MERCURY", "LAVA",
};
static const char *const BK_MOTION_W[] = {
    "STILL", "SWAY", "SWING", "BOUNCE", "LAUNCH", "TUMBLE", "ROLL", "ORBIT", "VORTEX", "SHAKE", "CAPSIZE", "FLOAT",
};
static const char *const BK_SPEED_W[] = {
    "1/4X", "1/2X", "1X", "2X", "4X",
};
static const char *const BK_STONES_W[] = {
    "PEBBLES", "MARBLES", "COINS", "BELLS",
};
static const char *const BK_RTIME_W[] = {
    "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4",
};
static const char *const BK_CREATURE_W[] = {
    "NONE", "GOLDFISH", "MINNOWS", "JELLYFISH", "CRAB", "EEL", "WHALE", "ANGLERFISH", "TARDIGRADE", "AXOLOTL",
};
static const char *const BK_NOTES_W[] = {
    "GLASS", "CHORD", "SCALE",
};
static const char *const BK_GRID_W[] = {
    "FREE", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4",
};
static const char *const BK_ONHIT_W[] = {
    "OFF", "NUDGE", "DICE", "UNDO",
};
static const fd_param BK_PAR[BK_NP] = {
    { BK_SHAPE, "Shape", "SHAPE", K_CONT, 0, 1, 0.25f, 0, U_BSHAPE, PIC_BAR, PF_LOCK, 0 },
    { BK_MATERIAL, "Material", "MATERIAL", K_CHOICE, 0, 4, 0, 0, 0, PIC_BAR, PF_LOCK, BK_MATERIAL_W },
    { BK_RING, "Ring", "RING", K_CONT, 0, 100, 0.55f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { BK_DAMP, "Damp", "DAMP", K_CONT, 0, 100, 0.35f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { BK_CRACK, "Crack", "CRACK", K_CONT, 0, 100, 0, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { BK_HARD, "Hardness", "HARD", K_CONT, 0, 1, 0.42f, 0, U_BHARD, PIC_BAR, PF_LOCK, 0 },
    { BK_RUB, "Rub", "RUB", K_CONT, 0, 100, 0, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { BK_RAIN, "Rain", "RAIN", K_CONT, 0, 100, 0, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { BK_WATER, "Water", "WATER", K_CONT, 0, 100, 0.45f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { BK_LIQUID, "Liquid", "LIQUID", K_CHOICE, 0, 3, 0, 0, 0, PIC_BAR, PF_LOCK, BK_LIQUID_W },
    { BK_HEAT, "Heat", "HEAT", K_CONT, 0, 1, 0.5f, 0, U_BHEAT, PIC_BAR, PF_LOCK, 0 },
    { BK_SLOSH, "Slosh", "SLOSH", K_CONT, 0, 100, 0.35f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { BK_SPLASH, "Splash", "SPLASH", K_CONT, 0, 100, 0.3f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { BK_EARX, "Ear across", "EAR X", K_CONT, 0, 1, 0.97f, 0, U_BEAR, PIC_BAR, PF_LOCK, 0 },
    { BK_EARY, "Ear height", "EAR Y", K_CONT, 0, 100, 0.86f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { BK_FOCUS, "Focus", "FOCUS", K_CONT, 0, 100, 0.3f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { BK_MOTION, "Motion", "MOTION", K_CHOICE, 0, 11, 2, 0, 0, PIC_BAR, PF_LOCK, BK_MOTION_W },
    { BK_FORCE, "Force", "FORCE", K_CONT, 0, 100, 0.6f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { BK_SPEED, "Speed", "SPEED", K_CHOICE, 0, 4, 2, 0, 0, PIC_BAR, PF_LOCK, BK_SPEED_W },
    { BK_TILT, "Tilt", "TILT", K_CONT, 0, 1, 0.5f, 0, U_BTILT, PIC_BAR, PF_LOCK, 0 },
    { BK_STONES, "Stones", "STONES", K_CHOICE, 0, 3, 0, 0, 0, PIC_BAR, PF_LOCK, BK_STONES_W },
    { BK_MANY, "How many", "MANY", K_INT, 0, 6, 3, 0, 0, PIC_BAR, PF_LOCK, 0 },
    { BK_RIPPLE, "Ripple", "RIPPLE", K_INT, -7, 7, 0, 0, U_BRIP, PIC_BAR, PF_LOCK, 0 },
    { BK_RTIME, "Ripple time", "R TIME", K_CHOICE, 0, 5, 2, 0, 0, PIC_BAR, PF_LOCK, BK_RTIME_W },
    { BK_CREATURE, "Creature", "CREATURE", K_CHOICE, 0, 9, 1, 0, 0, PIC_BAR, PF_LOCK, BK_CREATURE_W },
    { BK_COUNT, "Count", "COUNT", K_INT, 0, 6, 1, 0, 0, PIC_BAR, PF_LOCK, 0 },
    { BK_NERVES, "Nerves", "NERVES", K_CONT, 0, 100, 0.5f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { BK_NOTES, "Notes", "NOTES", K_CHOICE, 0, 2, 2, 0, 0, PIC_BAR, PF_LOCK, BK_NOTES_W },
    { BK_GRID, "Grid", "GRID", K_CHOICE, 0, 6, 0, 0, 0, PIC_BAR, PF_LOCK, BK_GRID_W },
    { BK_OCTAVE, "Octave", "OCTAVE", K_INT, -2, 2, 0, 0, U_BOCT, PIC_OCTAVE, PF_LOCK, 0 },
    { BK_SPREAD, "Spread", "SPREAD", K_CONT, 0, 100, 0.6f, 0, U_PCT, PIC_PAN, PF_LOCK, 0 },
    { BK_LEVEL, "Level", "LEVEL", K_CONT, 0, 100, 0.6f, 0, U_PCT, PIC_LEVEL, PF_LOCK, 0 },
    { BK_ONHIT, "On hit", "ON HIT", K_CHOICE, 0, 3, 0, 0, 0, PIC_BAR, PF_LOCK, BK_ONHIT_W },
};
static const fd_page BK_PAGE[5] = {
    { "TANK", 8, { BK_SHAPE, BK_MATERIAL, BK_RING, BK_DAMP, BK_CRACK, BK_HARD, BK_RUB, BK_RAIN } },
    { "WATER", 8, { BK_WATER, BK_LIQUID, BK_HEAT, BK_SLOSH, BK_SPLASH, BK_EARX, BK_EARY, BK_FOCUS } },
    { "MOTION", 8, { BK_MOTION, BK_FORCE, BK_SPEED, BK_TILT, BK_STONES, BK_MANY, BK_RIPPLE, BK_RTIME } },
    { "LIFE", 8, { BK_CREATURE, BK_COUNT, BK_NERVES, BK_NOTES, BK_GRID, BK_OCTAVE, BK_SPREAD, BK_LEVEL } },
    { "DICE", 1, { BK_ONHIT } },
};
#endif
#ifdef BK_TAB_SOUND
#define BK_NPRE 17
static const struct { const char *name; float v[BK_NP]; } BK_PRE[BK_NPRE] = {
    { "FISHBOWL", {
        0.25f, 0, 0.55f, 0.35f, 0, 0.42f, 0, 0, 0.45f, 0, 0.5f, 0.35f, 0.3f, 0.97f, 0.86f, 0.3f, 2, 0.6f, 2, 0.5f, 0,
        3, 0, 2, 1, 1, 0.5f, 2, 0, 0, 0.6f, 0.64f, 0, } },
    { "GLASS CHOIR", {
        0.12f, 0, 0.6f, 0.2f, 0, 0.2f, 0.85f, 0, 0.5f, 0, 0.5f, 0.42f, 0.12f, 0.96f, 0.5f, 0.45f, 1, 0.75f, 1, 0.5f,
        0, 0, 0, 2, 3, 2, 0.5f, 2, 0, 0, 0.9f, 0.63f, 0, } },
    { "HONEY BASS", {
        0.04f, 1, 0.42f, 0.7f, 0.34f, 0.5f, 0.35f, 0, 0.7f, 1, 0.5f, 0.3f, 0, 0.97f, 0.62f, 0.7f, 9, 0.3f, 2, 0.5f, 0,
        0, 0, 2, 0, 1, 0.5f, 2, 0, -1, 0.2f, 0.68f, 0, } },
    { "TIN CAN BAND", {
        0.62f, 1, 0.2f, 0.75f, 0, 0.85f, 0, 0, 0.2f, 0, 0.5f, 0.15f, 0.2f, 0.97f, 0.86f, 0.3f, 6, 0.85f, 2, 0.5f, 2,
        5, 0, 2, 4, 2, 0.5f, 2, 3, 0, 0.6f, 0.64f, 0, } },
    { "RAIN ROOM", {
        0.4f, 0, 0.7f, 0.15f, 0, 0.42f, 0.15f, 0.62f, 0.35f, 0, 0.5f, 0.35f, 0.4f, 0.97f, 0.75f, 0.3f, 11, 0.6f, 2,
        0.5f, 1, 2, 0, 2, 0, 1, 0.5f, 2, 0, 0, 1, 0.57f, 0, } },
    { "ICE BELLS", {
        0.5f, 0, 0.62f, 0.1f, 0, 0.45f, 0, 0, 0.6f, 0, 0.08f, 0.35f, 0.3f, 0.97f, 0.86f, 0.3f, 0, 0.6f, 2, 0.5f, 3, 3,
        4, 2, 0, 1, 0.5f, 2, 0, 1, 0.9f, 0.7f, 0, } },
    { "KETTLE", {
        0.2f, 2, 0.55f, 0.35f, 0, 0.42f, 0.25f, 0, 0.55f, 0, 0.96f, 0.35f, 0.35f, 0.97f, 0.6f, 0.5f, 9, 0.35f, 1,
        0.5f, 0, 0, 0, 2, 0, 1, 0.5f, 2, 3, 0, 0.6f, 0.8f, 0, } },
    { "SKIN DIVER", {
        0.72f, 4, 0.5f, 0.6f, 0, 0.55f, 0, 0, 0.65f, 0, 0.5f, 0.7f, 0.4f, 0.97f, 0.86f, 0.3f, 3, 0.8f, 3, 0.5f, 0, 3,
        0, 2, 2, 1, 0.5f, 2, 1, -1, 0.6f, 0.7f, 0, } },
    { "MERCURY SEVEN", {
        0.85f, 1, 0.5f, 0.4f, 0, 0.42f, 0, 0, 0.72f, 2, 0.5f, 0.5f, 0.3f, 0.8f, 0.66f, 0.85f, 7, 0.7f, 2, 0.5f, 1, 3,
        0, 2, 0, 1, 0.5f, 2, 0, 0, 0.6f, 0.95f, 0, } },
    { "EEL FARM", {
        0.3f, 1, 0.35f, 0.6f, 0.55f, 0.42f, 0, 0, 0.5f, 0, 0.5f, 0.35f, 0.3f, 0.97f, 0.86f, 0.3f, 8, 0.6f, 2, 0.5f, 2,
        2, 0, 2, 5, 3, 0.8f, 2, 3, 0, 0.6f, 0.63f, 0, } },
    { "WHALE SONG", {
        0.1f, 0, 0.8f, 0.1f, 0, 0.42f, 0.55f, 0, 0.8f, 0, 0.5f, 0.6f, 0.3f, 0.97f, 0.8f, 0.35f, 11, 0.7f, 2, 0.5f, 0,
        0, 0, 2, 6, 3, 0.7f, 2, 0, -1, 1, 0.7f, 0, } },
    { "BROKEN VASE", {
        0.95f, 0, 0.5f, 0.35f, 0.8f, 0.9f, 0, 0, 0.25f, 0, 0.5f, 0.35f, 0.6f, 0.97f, 0.4f, 0.6f, 10, 1, 3, 0.5f, 2, 6,
        0, 2, 0, 1, 0.5f, 2, 0, 0, 0.6f, 0.58f, 0, } },
    { "LAVA LAMP", {
        0.15f, 2, 0.6f, 0.35f, 0.25f, 0.42f, 0.7f, 0, 0.75f, 3, 0.8f, 0.55f, 0.3f, 0.97f, 0.7f, 0.7f, 2, 0.8f, 0,
        0.5f, 0, 0, 0, 2, 3, 1, 0.5f, 2, 0, -1, 0.6f, 0.68f, 0, } },
    { "DEEP LURE", {
        0.4f, 0, 0.62f, 0.25f, 0, 0.42f, 0.25f, 0, 0.85f, 0, 0.5f, 0.35f, 0.3f, 0.97f, 0.62f, 0.45f, 11, 0.45f, 2,
        0.5f, 0, 0, 0, 2, 7, 2, 0.75f, 2, 3, 0, 0.9f, 0.58f, 0, } },
    { "WATER BEAR", {
        0.3f, 3, 0.45f, 0.6f, 0, 0.35f, 0, 0, 0.6f, 0, 0.12f, 0.35f, 0.3f, 0.97f, 0.86f, 0.3f, 0, 0.6f, 2, 0.5f, 0, 0,
        0, 2, 8, 2, 0.85f, 2, 3, 0, 0.8f, 0.63f, 0, } },
    { "AXOLOTL CHOIR", {
        0.1f, 0, 0.7f, 0.15f, 0, 0.42f, 0.4f, 0, 0.75f, 0, 0.5f, 0.35f, 0.3f, 0.97f, 0.8f, 0.3f, 1, 0.5f, 2, 0.5f, 0,
        0, 0, 2, 9, 3, 0.7f, 2, 5, 0, 1, 0.72f, 0, } },
    { "MUSIC BOX", {
        0.55f, 1, 0.4f, 0.35f, 0, 0.7f, 0, 0, 0.1f, 0, 0.5f, 0.1f, 0.3f, 0.97f, 0.86f, 0.3f, 5, 0.5f, 3, 0.5f, 3, 3,
        2, 4, 0, 1, 0.5f, 2, 0, 1, 0.6f, 0.72f, 0, } },
};
static const uint8_t BK_KIND[BK_NP] = { 0, 2, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 2, 0, 1, 0, 2, 1, 1, 2, 2, 1, 0, 2, 2, 1, 0, 0, 2 };        /* 0 slides, 1 counts, 2 a choice */
static const int8_t BK_MIN[BK_NP] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -7, 0, 0, 0, 0, 0, 0, -2, 0, 0, 0 };
static const int8_t BK_MAX[BK_NP] = { 1, 4, 1, 1, 1, 1, 1, 1, 1, 3, 1, 1, 1, 1, 1, 1, 11, 1, 4, 1, 3, 6, 7, 5, 9, 6, 1, 2, 6, 2, 1, 1, 3 };
static const double BK_BEATS[12] = { 1, 4, 2, 2, 4, 4, 4, 4, 1, 1, 8, 8 };                  /* how many beats one movement takes */
static const double BK_SPEEDK[5] = { 4, 2, 1, 0.5, 0.25 };                                 /* .. and SPEED's share of them */
static const double BK_GRIDB[7] = { 0, 1.0 / 8, 1.0 / 6, 1.0 / 4, 1.0 / 3, 1.0 / 2, 1 };
static const double BK_RTIMEB[6] = { 1.0 / 8, 1.0 / 6, 1.0 / 4, 1.0 / 3, 1.0 / 2, 1 };
/* the dice: two letters a side, which draw it is and its LEVEL (throw.js, TABLE) */
static const char BK_DICE[] =
    "0m2_2X2Y1W0b0\\1k0_0:0h1L0W0U3e0L0S2]0i0P0X1l0Z0b1a0M0K0R0l0k0\\0D0L0S0U0]0U1U0[0d0U0a0k0I0c0b0g0k0b0P"
    "0b1R0b0T0[0S0X0]0J0]1K0M0E0`1R0a0V0O0c0f0B0h0U1Z0@0?0U0T0C0F0?3X0c0d1f0K0^0F0>1Q0I1a0Y0R0m1Y0\\1Q1\\3]"
    "1I2k0;0d0m0X1S1]0a0b1f0L0b0i0c0M0K0T0A0j0`0j0O1[1M1G0T2Z0L0P1R0U0e0`0I0X1j0O5R1S0N0U0d2D0[0f0Q2i0U0J"
    "0X0L0b0@0F0g1T1]0k3[0T0k4X2h0e0T1M0X0h0W0`0k0[0E2Q0C0R2X1V0D4f1N1N1X0\\0I1j0V0b0?0S0k0J0c1]2S1c0R0T1B"
    "0E0]0m0R0V0j1T1\\0k1`0K0b0E3_1N0^0D0X0K0f0Y0f0k1k0N0]0X0b0M1e0C0A0G0Y0b0e0S1Q0L0a0D2_0R0?0`2^3R2m0L1["
    "0[0^1\\0T1Z1I0Z0[0c0V0S0Q0d0K2C0h1L1B2K0<1U0K0h0D0;0Q1m0h0j0P2`0T0N0`0l1a0h0[0S1E0J0L0O1^0Q0a1`0U2X1_"
    "0R0K0U0G0Y0[0`0V1e0V1H1i1E0P0f0]1f2R1<1H0Z0a2g0c0T0>1g2^0e3N0e0Z1N0a0F0H2O0A0O0N0F1C0`0e0k1U2\\0\\0S0V"
    "0=0>1W0D0k0Z0h0i0N0E0Z2:0i1B0L0[1F0M0X0T0f1\\1Q0P0e0a0U0h1C0e1R0d0f0K0V0d0L0]1l0U0O0d0=0U2j0B0I0j0P0X"
    "0i0C1Q3[4Y0l0a1R0[0R0g1W0d0Q0I0X0H1j0S2I0k1M0e0J0;0_0_2]0P1D2P0C0=0d0T0a1e0B0T0^0Y0S0Z1O0m0\\1C0W0g0m"
    "1W0N1`3F0`0^0Y0f2F1:0Q1K0I0`0M0;0h0_1j1K0B0i0_0U1Y0D0N0i1>0I0I1i0d0Y0S1V1`0e0h0X0N1?0^0g2k0C0I1Z2]0\\"
    "0J0R1L0W0W2^1B0j1`0d0J0j3S1E0^0P0l0?2Y0B0\\0a1j1Q0W0k1d0P0`1S0i1L0a1^0l0e1C0I0N0^0f0B0J0d1i0B0D0B0?0^"
    "0G1E0O0B0N0a0V0]1Z0e0T0^0O1K2O0b0D0a1`0b0k0l0l1U0c0D0O0c2^0E2i0]0c080i0:0i0P1?0e0_0V2e0E0O0D0J0[0f0S"
    "0[0_1X0k0b1H0V0_0I1i0T1P0[0A0C1O0G1`1O1?0[1P0<0i0O0f0O2F0f0d0U0U0_0S0B0=0k090U1k3i0X0B0f0U0K0T0O0b0B"
    "0A0H1\\0G0h1Z2C1F2b0K0h0`0]1V0f0V0`0O0a0A0a0k1`0k0F0?0Z0X0`0K0c0b2[0Z0H3L0j2O0@0P0L0E0L0f0m0k1L0D0?0X"
    "0H0i0S1e0M0Y1j0g0E0_0@1f3Y0f0g0b0O0m0^0=0X0G1G0T0Q0D0g0P0N1E0g0^0`1]0E0U0l0A0G0]0J1e0\\1^0R0U0V0O0R1F"
    "1j0P0Z0k0T1X0P0T0`0R0m0b0\\0j0l0`0^0[0]0b0Z0N0i0K0T2P0f0^0E0K0J1V3R0D0;0e0\\0a0J0^0>5L0H1G0e0X1R0W0R0j"
    "1N080a0l1O0S0I0C0]2=1P0`1\\0e1L0P0E0b0K0_0V1[0g1V0Q0U0K0B0h0X2b1S0\\0_0[1e0P0^0Z1M1h0N1X0<0M0S2g0Q0D1Q"
    "0W0T0f0P1]1D0_1e0e0k0K1?0?0[0j0k0D0P0V0`0>0Z0Z0Q1L0D0T0H1>0l1S0g0a0T0P1?0U0>0P0V1c1m0P1e0c0N2V0H0N4`"
    "0M1h0\\1H0e0C0U0h0h0U0O0V0A0]0I0T0j0N0`0H0^0U0_0D0M0[090m0H0e0X0I0R0d0^2R0Y0j0m0\\2g1T0S1V0X1Z1\\1\\0E0_"
    "0S0D0_0]0O0g1O0k1d0h0k0K0U0Z3T0b0e1j1c1Q0O0h0[0a0\\1C1@0l0Z0H0R0G0j2F1T1Z1X0W1V0B0U0h1V1E1^0O0^0=0[2E"
    "0i0B0e1T0Y0B3g3\\0i0]0;1]0_0B1O0N0_0B0_1^0@0\\0d0N";
#endif
