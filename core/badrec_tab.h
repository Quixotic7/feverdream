/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BAD RECEPTION's tables: its values, their words, its presets. Made by tests/badrec-tables.mjs from the approved
 * tests/badrec/values.js, and changed nowhere else. A file asks for the part it needs: RX_TAB_VALUES (core/devices.c) or
 * RX_TAB_SOUND (core/badrec.c). */
#ifdef RX_TAB_VALUES
static const char *const RX_HOW_W[] = {
    "OPEN", "DEAL", "NOTES",
};
static const char *const RX_GRID_W[] = {
    "1/16", "1/8", "1/4", "1/2", "1 BAR",
};
static const char *const RX_PAT_W[] = {
    "1 BAR", "2 BARS", "4 BARS", "8 BARS",
};
static const char *const RX_ONHIT_W[] = {
    "OFF", "NUDGE", "DICE", "UNDO",
};
static const char *const RX_SET_W[] = {
    "HI-FI", "KITCHEN", "CAR", "POCKET", "PHONE",
};
static const fd_param RX_PAR[RX_NP] = {
    { RX_TUNE, "Tune", "TUNE", K_CONT, 0, 1, 0.1875f, 0, U_RTUNE, PIC_BAR, PF_LOCK, 0 },
    { RX_RECEP, "Reception", "RECEPT", K_CONT, 0, 100, 0.5f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { RX_REACH, "Reach", "REACH", K_CONT, 0, 100, 0.6f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { RX_LOCK, "Lock", "LOCK", K_CONT, 0, 1, 0.3f, 0, U_ROFF, PIC_BAR, PF_LOCK, 0 },
    { RX_DRIFT, "Drift", "DRIFT", K_CONT, 0, 1, 0.2f, 0, U_ROFF, PIC_BAR, PF_LOCK, 0 },
    { RX_FADE, "Fade", "FADE", K_CONT, 0, 1, 0.2f, 0, U_ROFF, PIC_BAR, PF_LOCK, 0 },
    { RX_PACE, "Pace", "PACE", K_CONT, 0, 1, 0.4f, 0, U_RPACE, PIC_BAR, PF_LOCK, 0 },
    { RX_SLIP, "Slip", "SLIP", K_CONT, 0, 1, 0.35f, 0, U_RSLIP, PIC_BAR, PF_LOCK, 0 },
    { RX_BORROW, "Borrow", "BORROW", K_CONT, 0, 1, 0.8f, 0, U_ROFF, PIC_BAR, PF_LOCK, 0 },
    { RX_HOW, "How a beat is borrowed", "HOW", K_CHOICE, 0, 2, 2, 0, 0, PIC_BAR, PF_LOCK, RX_HOW_W },
    { RX_GRID, "Grid", "GRID", K_CHOICE, 0, 4, 2, 0, 0, PIC_BAR, PF_LOCK, RX_GRID_W },
    { RX_PAT, "Repeat", "REPEAT", K_CHOICE, 0, 3, 1, 0, 0, PIC_BAR, PF_LOCK, RX_PAT_W },
    { RX_LENGTH, "Length", "LENGTH", K_CONT, 0, 100, 0.5f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { RX_BLEED, "Bleed", "BLEED", K_CONT, 0, 1, 0.25f, 0, U_ROFF, PIC_BAR, PF_LOCK, 0 },
    { RX_FAR, "Far", "FAR", K_CONT, 0, 1, 0.5f, 0, U_RFAR, PIC_BAR, PF_LOCK, 0 },
    { RX_ONHIT, "On hit", "ON HIT", K_CHOICE, 0, 3, 0, 0, 0, PIC_BAR, PF_LOCK, RX_ONHIT_W },
    { RX_STATIC, "Static", "STATIC", K_CONT, 0, 1, 0.4f, 0, U_ROFF, PIC_BAR, PF_LOCK, 0 },
    { RX_PULSE, "Pulse", "PULSE", K_CONT, 0, 100, 0.7f, 0, U_PCT, PIC_BAR, PF_LOCK, 0 },
    { RX_WHISTLE, "Whistle", "WHISTLE", K_CONT, 0, 1, 0.3f, 0, U_ROFF, PIC_BAR, PF_LOCK, 0 },
    { RX_RANGE, "Range", "RANGE", K_CONT, 0, 1, 0.5f, 0, U_ROCT, PIC_BAR, PF_LOCK, 0 },
    { RX_GLIDE, "Glide", "GLIDE", K_CONT, 0, 1, 0.3f, 0, U_ROFF, PIC_BAR, PF_LOCK, 0 },
    { RX_DIRT, "Dirt", "DIRT", K_CONT, 0, 1, 0.25f, 0, U_ROFF, PIC_BAR, PF_LOCK, 0 },
    { RX_SET, "The set", "SET", K_CHOICE, 0, 4, 0, 0, 0, PIC_BAR, PF_LOCK, RX_SET_W },
    { RX_LEVEL, "Level", "LEVEL", K_CONT, 0, 1, 0.8f, 0, U_RLEV, PIC_LEVEL, PF_LOCK, 0 },
};
static const fd_page RX_PAGE[3] = {
    { "DIAL", 8, { RX_TUNE, RX_RECEP, RX_REACH, RX_LOCK, RX_DRIFT, RX_FADE, RX_PACE, RX_SLIP } },
    { "CROSS", 8, { RX_BORROW, RX_HOW, RX_GRID, RX_PAT, RX_LENGTH, RX_BLEED, RX_FAR, RX_ONHIT } },
    { "AIR", 8, { RX_STATIC, RX_PULSE, RX_WHISTLE, RX_RANGE, RX_GLIDE, RX_DIRT, RX_SET, RX_LEVEL } },
};
#endif
#ifdef RX_TAB_SOUND
#define RX_NPRE 8
static const struct { const char *name; int uni; float v[RX_NP]; } RX_PRE[RX_NPRE] = {
    { "BAD RECEPTION", 0, {
        0.262f, 0.42f, 0.6f, 0.3f, 0.2f, 0.2f, 0.4f, 0.35f, 0.8f, 2, 2, 1, 0.5f, 0.25f, 0.5f, 0, 0.4f, 0.7f, 0.3f,
        0.5f, 0.3f, 0.25f, 0, 0.8f, } },
    { "NIGHT DRIVE", 212, {
        0.62f, 0.35f, 0.75f, 0.3f, 0.75f, 0.55f, 0.35f, 0.35f, 0.8f, 2, 2, 1, 0.5f, 0.25f, 0.5f, 0, 0.35f, 0.7f,
        0.25f, 0.5f, 0.3f, 0.25f, 2, 0.8f, } },
    { "TWO AT ONCE", 0, {
        0.5f, 0.1f, 0.9f, 0, 0, 0, 0.4f, 0.35f, 1, 2, 2, 1, 0.7f, 0, 0.5f, 0, 0.15f, 0.7f, 0, 0.5f, 0.3f, 0.25f, 0,
        0.8f, } },
    { "WHISTLER", 77, {
        0.72f, 0.3f, 0.6f, 0, 0.9f, 0.2f, 0.8f, 0.35f, 0.8f, 2, 2, 1, 0.5f, 0.1f, 0.5f, 0, 0.2f, 0.7f, 0.95f, 0.8f,
        0.65f, 0.25f, 0, 0.8f, } },
    { "STATIC HATS", 0, {
        0.33f, 0.2f, 0.5f, 0.3f, 0.2f, 0.2f, 0.4f, 0.35f, 0.9f, 2, 2, 1, 0.5f, 0.15f, 0.5f, 0, 1, 1, 0.1f, 0.5f, 0.3f,
        0.25f, 0, 0.8f, } },
    { "CUT-UP", 0, {
        0.1f, 0.6f, 0.6f, 0.3f, 0, 0.2f, 0.4f, 0.05f, 0.8f, 2, 1, 1, 0.5f, 0.4f, 1, 0, 0.25f, 0.7f, 0.3f, 0.5f, 0.3f,
        0.25f, 0, 0.8f, } },
    { "POCKET SET", 530, {
        0.81f, 0.4f, 0.6f, 0.3f, 0.2f, 0.2f, 0.4f, 0.35f, 0.8f, 2, 0, 0, 0.5f, 0.5f, 0.5f, 0, 0.4f, 0.7f, 0.3f, 0.5f,
        0.3f, 0.7f, 3, 0.8f, } },
    { "LAST BAR DICE", 0, {
        0.4f, 0.4f, 0.6f, 0.3f, 0.1f, 0.2f, 0.4f, 0.35f, 0.8f, 2, 2, 1, 0.5f, 0.3f, 0.5f, 0, 0.4f, 0.7f, 0.3f, 0.5f,
        0.3f, 0.25f, 0, 0.8f, } },
};
static const uint8_t RX_MAX[RX_NP] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 4, 3, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 4, 0 };        /* a choice's last; 0: it slides */
#endif
