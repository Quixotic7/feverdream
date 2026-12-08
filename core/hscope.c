/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* HARMONOSCOPE's names (docs/HARMONOSCOPE.md): a chord's pitch classes and its bass, named in the project's key. The
 * page's web/js/harmon.js is the same rule, line for line: change both. Strings use four codes for the signs the 5x7
 * face lacks: HS_FLAT, HS_SHARP, HS_HALF (ø), HS_DIM (°); g_texta draws them on the Move.
 *
 * A chord is matched against the table below at every one of its notes as root; the one that fits best wins: the
 * earlier in the table, the bass as root, all its notes (a fifth may be left out of a chord of four or more). Notes are
 * spelled from the root by degree (Dm7b5's A-flat), the root by the key's signature. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"

/* a chord: what it is called (after the root), short (a history chip's), said; the Roman numeral's case (1 small) and
 * what follows it; its tones as semitones over the root with their degrees */
typedef struct { const char *name, *shortn, *words, *rsuf, *rwords; uint8_t low, n; uint8_t semi[7]; const char *deg[7]; } hs_tmpl;
#define F_ "\x01"
#define S_ "\x02"
static const hs_tmpl T[] = {
    { "maj", "maj", "major", "", "major", 0, 3, { 0, 4, 7 }, { "R", "3", "5" } },
    { "m", "m", "minor", "", "minor", 1, 3, { 0, 3, 7 }, { "R", F_ "3", "5" } },
    { "dim", "dim", "diminished", "\x04", "diminished", 1, 3, { 0, 3, 6 }, { "R", F_ "3", F_ "5" } },
    { "aug", "aug", "augmented", "+", "augmented", 0, 3, { 0, 4, 8 }, { "R", "3", S_ "5" } },
    { "sus4", "sus4", "suspended four", "sus4", "suspended four", 0, 3, { 0, 5, 7 }, { "R", "4", "5" } },
    { "sus2", "sus2", "suspended two", "sus2", "suspended two", 0, 3, { 0, 2, 7 }, { "R", "2", "5" } },
    { "5", "5", "five", "5", "five", 0, 2, { 0, 7 }, { "R", "5" } },
    { "7", "7", "seven", "7", "seven", 0, 4, { 0, 4, 7, 10 }, { "R", "3", "5", F_ "7" } },
    { "maj7", "M7", "major seven", "maj7", "major seven", 0, 4, { 0, 4, 7, 11 }, { "R", "3", "5", "7" } },
    { "m7", "m7", "minor seven", "7", "minor seven", 1, 4, { 0, 3, 7, 10 }, { "R", F_ "3", "5", F_ "7" } },
    { "m7" F_ "5", "m7" F_ "5", "minor seven flat five", "\x03" "7", "half-diminished seven", 1, 4, { 0, 3, 6, 10 }, { "R", F_ "3", F_ "5", F_ "7" } },
    { "dim7", "dim7", "diminished seven", "\x04" "7", "diminished seven", 1, 4, { 0, 3, 6, 9 }, { "R", F_ "3", F_ "5", F_ F_ "7" } },
    { "m(maj7)", "mM7", "minor major seven", "(maj7)", "minor major seven", 1, 4, { 0, 3, 7, 11 }, { "R", F_ "3", "5", "7" } },
    { "6", "6", "six", "add6", "six", 0, 4, { 0, 4, 7, 9 }, { "R", "3", "5", "6" } },
    { "m6", "m6", "minor six", "add6", "minor six", 1, 4, { 0, 3, 7, 9 }, { "R", F_ "3", "5", "6" } },
    { "7sus4", "7sus4", "seven suspended four", "7sus4", "seven suspended four", 0, 4, { 0, 5, 7, 10 }, { "R", "4", "5", F_ "7" } },
    { "7" S_ "5", "7" S_ "5", "seven sharp five", "+7", "augmented seven", 0, 4, { 0, 4, 8, 10 }, { "R", "3", S_ "5", F_ "7" } },
    { "7" F_ "5", "7" F_ "5", "seven flat five", "7" F_ "5", "seven flat five", 0, 4, { 0, 4, 6, 10 }, { "R", "3", F_ "5", F_ "7" } },
    { "maj7" S_ "5", "M7" S_ "5", "major seven sharp five", "+maj7", "augmented major seven", 0, 4, { 0, 4, 8, 11 }, { "R", "3", S_ "5", "7" } },
    { "add9", "add9", "add nine", "add9", "add nine", 0, 4, { 0, 2, 4, 7 }, { "R", "9", "3", "5" } },
    { "m(add9)", "madd9", "minor add nine", "add9", "minor add nine", 1, 4, { 0, 2, 3, 7 }, { "R", "9", F_ "3", "5" } },
    { "9", "9", "nine", "9", "nine", 0, 5, { 0, 2, 4, 7, 10 }, { "R", "9", "3", "5", F_ "7" } },
    { "maj9", "M9", "major nine", "maj9", "major nine", 0, 5, { 0, 2, 4, 7, 11 }, { "R", "9", "3", "5", "7" } },
    { "m9", "m9", "minor nine", "9", "minor nine", 1, 5, { 0, 2, 3, 7, 10 }, { "R", "9", F_ "3", "5", F_ "7" } },
    { "7" F_ "9", "7" F_ "9", "seven flat nine", "7" F_ "9", "seven flat nine", 0, 5, { 0, 1, 4, 7, 10 }, { "R", F_ "9", "3", "5", F_ "7" } },
    { "7" S_ "9", "7" S_ "9", "seven sharp nine", "7" S_ "9", "seven sharp nine", 0, 5, { 0, 3, 4, 7, 10 }, { "R", S_ "9", "3", "5", F_ "7" } },
    { "6/9", "6/9", "six nine", "6/9", "six nine", 0, 5, { 0, 2, 4, 7, 9 }, { "R", "9", "3", "5", "6" } },
    { "maj7" S_ "11", "M7" S_ "11", "major seven sharp eleven", "maj7" S_ "11", "major seven sharp eleven", 0, 5, { 0, 4, 6, 7, 11 }, { "R", "3", S_ "11", "5", "7" } },
    { "7" S_ "11", "7" S_ "11", "seven sharp eleven", "7" S_ "11", "seven sharp eleven", 0, 5, { 0, 4, 6, 7, 10 }, { "R", "3", S_ "11", "5", F_ "7" } },
    { "11", "11", "eleven", "11", "eleven", 0, 5, { 0, 2, 5, 7, 10 }, { "R", "9", "11", "5", F_ "7" } },
    { "m11", "m11", "minor eleven", "11", "minor eleven", 1, 6, { 0, 2, 3, 5, 7, 10 }, { "R", "9", F_ "3", "11", "5", F_ "7" } },
    { "7" F_ "13", "7" F_ "13", "seven flat thirteen", "7" F_ "13", "seven flat thirteen", 0, 5, { 0, 4, 7, 8, 10 }, { "R", "3", "5", F_ "13", F_ "7" } },
    { "13", "13", "thirteen", "13", "thirteen", 0, 6, { 0, 2, 4, 7, 9, 10 }, { "R", "9", "3", "5", "13", F_ "7" } },
    { "maj13", "M13", "major thirteen", "maj13", "major thirteen", 0, 6, { 0, 2, 4, 7, 9, 11 }, { "R", "9", "3", "5", "13", "7" } },
};
#define NT (int)(sizeof T / sizeof T[0])
static const char *const LET = "CDEFGAB";
static const int NAT[7] = { 0, 2, 4, 5, 7, 9, 11 };
static const char *const GEN[12] = { "R", F_ "2", "2", F_ "3", "3", "4", F_ "5", "5", S_ "5", "6", F_ "7", "7" };
static const char *const NUM[8] = { "", "I", "II", "III", "IV", "V", "VI", "VII" };
static const char *const NUMW[8] = { "", "one", "two", "three", "four", "five", "six", "seven" };
static const char *const UP[12] = { "DO", "DI", "RE", "RI", "MI", "FA", "FI", "SOL", "SI", "LA", "LI", "TI" };
static const char *const DN[12] = { "DO", "RA", "RE", "ME", "MI", "FA", "SE", "SOL", "LE", "LA", "TE", "TI" };

/* the degree's number in a label ("b9" 9): its letter is that many steps over the root's */
static int dnum(const char *d) { while (*d == 1 || *d == 2) d++; return *d == 'R' ? 1 : (int)strtol(d, 0, 10); }
/* whether the key spells its black keys with flats: by its major scale's tonic (a minor-like key's: three over) */
static int key_flats(int root, int scale)
{
    int8_t iv[12];
    const int n = m_scale_iv(scale, iv);
    int i, has3 = 0, has4 = 0, maj;
    for (i = 0; i < n; i++)
        has3 |= iv[i] == 3, has4 |= iv[i] == 4;
    maj = ((root + (has3 && !has4 ? 3 : 0)) % 12 + 12) % 12;
    return maj == 5 || maj == 10 || maj == 3 || maj == 8 || maj == 1 || maj == 6 || maj == 0;
}
/* a pitch class spelled on its own: by the key */
static void spell_pc(int pc, int flats, int *letter, int *acc)
{
    int l;
    for (l = 0; l < 7; l++)
        if (NAT[l] == pc) { *letter = l, *acc = 0; return; }
    if (flats && pc != 6) {
        for (l = 0; l < 7; l++) if (NAT[l] == (pc + 1) % 12) break;
        *letter = l, *acc = -1;
    } else {
        for (l = 0; l < 7; l++) if (NAT[l] == (pc + 11) % 12) break;
        *letter = l, *acc = 1;
    }
}
static void put_note(char *o, int cap, int letter, int acc)
{
    char a[4] = { 0 };
    if (acc == -1) a[0] = 1; else if (acc == -2) a[0] = a[1] = 1; else if (acc == 1) a[0] = 2; else if (acc == 2) a[0] = a[1] = 2;
    snprintf(o, (size_t)cap, "%c%s", LET[letter], a);
}
static void say_note(char *o, int cap, int letter, int acc)
{
    snprintf(o, (size_t)cap, "%c%s", LET[letter], acc == -1 ? " flat" : acc == 1 ? " sharp" : acc == -2 ? " double flat" : acc == 2 ? " double sharp" : "");
}
static const char *syll(int letter, int pc, int tl, int tpc)
{
    const int step = ((letter - tl) % 7 + 7) % 7, semi = ((pc - tpc) % 12 + 12) % 12, nat = NAT[step];
    if (semi == nat) return DN[semi];
    return ((semi - nat + 12) % 12) < 6 ? UP[semi] : DN[semi];
}

void hs_name(int mask, int bass, int keyroot, int keyscale, int fixed_do, hs_chord *c)
{
    int r, i, best = -1, bscore = 1 << 30, bomit = 0, nn = 0, pcs[12];
    const int flats = key_flats(keyroot, keyscale);
    int8_t iv[12];
    const int nsc = m_scale_iv(keyscale, iv);
    int tl, tacc, rl, racc;
    memset(c, 0, sizeof *c);
    mask &= 0xfff, bass = ((bass % 12) + 12) % 12;
    for (i = 0; i < 12; i++)
        if (mask >> ((bass + i) % 12) & 1)
            pcs[nn++] = (bass + i) % 12;                /* from the bass up */
    if (!nn)
        return;
    c->ok = 1, c->bass = bass, c->root = bass, c->tmpl = -1;
    for (r = 0; r < nn; r++) {
        const int root = pcs[r];
        int rel = 0, t;
        for (i = 0; i < nn; i++)
            rel |= 1 << ((pcs[i] - root + 12) % 12);
        for (t = 0; t < NT; t++) {
            int tm = 0, k, omit = 0, sc;
            for (k = 0; k < T[t].n; k++)
                tm |= 1 << T[t].semi[k];
            if (rel != tm) {
                if (T[t].n >= 4 && (tm & 1 << 7) && rel == (tm & ~(1 << 7)))
                    omit = 1;
                else
                    continue;
            }
            sc = t * 2 + (omit ? 3 : 0) + (root != bass ? 10 : 0);
            if (sc < bscore)
                bscore = sc, best = t, c->root = root, bomit = omit;
        }
    }
    c->tmpl = best;
    (void)bomit;
    /* the root's spelling, then every tone's from it */
    spell_pc(c->root, flats, &rl, &racc);
    spell_pc(((keyroot % 12) + 12) % 12, flats, &tl, &tacc);
    if (fixed_do)
        tl = 0, tacc = 0;
    {
        const int tpc = fixed_do ? 0 : ((keyroot % 12) + 12) % 12;
        char rn[8], bn[8], rw[24];
        int bl = 0, ba = 0;
        put_note(rn, sizeof rn, rl, racc), say_note(rw, sizeof rw, rl, racc);
        c->n = nn;
        for (i = 0; i < nn; i++) {
            const int pc = pcs[i], semi = (pc - c->root + 12) % 12;
            const char *d = 0;
            int k, letter, acc;
            if (best >= 0)
                for (k = 0; k < T[best].n; k++)
                    if (T[best].semi[k] == semi)
                        d = T[best].deg[k];
            if (d) {
                letter = (rl + dnum(d) - 1) % 7;
                acc = ((pc - NAT[letter]) % 12 + 12) % 12;
                acc = acc > 6 ? acc - 12 : acc;
                if (acc < -2 || acc > 2)
                    spell_pc(pc, flats, &letter, &acc);
            } else {
                d = GEN[semi];
                spell_pc(pc, flats, &letter, &acc);
            }
            c->pc[i] = pc;
            snprintf(c->deg[i], sizeof c->deg[i], "%s", d);
            put_note(c->note[i], sizeof c->note[i], letter, acc);
            snprintf(c->solf[i], sizeof c->solf[i], "%s", syll(letter, pc, tl, tpc));
            if (pc == bass)
                snprintf(bn, sizeof bn, "%s", c->note[i]), bl = letter, ba = acc;
        }
        if (best < 0) {                                 /* nothing in the table: its notes, from the bass */
            int at = 0;
            for (i = 0; i < nn && at < (int)sizeof c->name - 6; i++)
                at += snprintf(c->name + at, sizeof c->name - (size_t)at, "%s%s", i ? " " : "", c->note[i]);
            snprintf(c->shortn, sizeof c->shortn, "%s", nn <= 2 ? c->name : "?");
            if (nn == 1)
                snprintf(c->words, sizeof c->words, "%s", rw);
            else
                snprintf(c->words, sizeof c->words, "%d notes from %s", nn, rw);
            snprintf(c->roman, sizeof c->roman, "%s", "");
            snprintf(c->rwords, sizeof c->rwords, "%s", c->words);
            return;
        }
        {
            char sl[10] = "", slw[32] = "";
            if (c->root != bass) {
                snprintf(sl, sizeof sl, "/%s", bn);
                say_note(slw + 6, (int)sizeof slw - 6, bl, ba), memcpy(slw, " over ", 6);
            }
            snprintf(c->name, sizeof c->name, "%s%s%s", rn, T[best].name, sl);
            snprintf(c->shortn, sizeof c->shortn, "%s%s%s", rn, T[best].shortn, sl);
            snprintf(c->words, sizeof c->words, "%s %s%s", rw, T[best].words, slw);
        }
    }
    {                                                   /* its numeral in the key: a root outside the scale is out of key */
        const int rel = (c->root - keyroot % 12 + 24) % 12;
        int d = -1;
        for (i = 0; i < nsc; i++)
            if (iv[i] == rel)
                d = i;
        if (d < 0) {
            snprintf(c->roman, sizeof c->roman, "out of key");
            snprintf(c->rwords, sizeof c->rwords, "%s, out of key", c->words);
            c->out = 1;
            return;
        }
        if (nsc != 7) {                                 /* a scale of other than seven notes: numbered as the major scale's */
            for (i = 0; i < 7; i++)
                if (NAT[i] == rel)
                    d = i;
            if (NAT[d] != rel) {
                snprintf(c->roman, sizeof c->roman, "out of key");
                snprintf(c->rwords, sizeof c->rwords, "%s, out of key", c->words);
                c->out = 1;
                return;
            }
        }
        {
            char num[8], fig[6] = "";
            int k;
            snprintf(num, sizeof num, "%s", NUM[d + 1]);
            if (T[best].low)
                for (k = 0; num[k]; k++)
                    num[k] = (char)(num[k] - 'A' + 'a');
            if (c->root != bass) {                      /* an inversion's figures: a triad's, a seventh's */
                const int bs = (bass - c->root + 12) % 12;
                const char *bd = 0;
                for (k = 0; k < T[best].n; k++)
                    if (T[best].semi[k] == bs)
                        bd = T[best].deg[k];
                if (bd) {
                    const int dn = dnum(bd);
                    if (T[best].n == 3)
                        snprintf(fig, sizeof fig, "%s", dn == 3 ? "6" : dn == 5 ? "6/4" : "");
                    else if (T[best].n == 4 && dnum(T[best].deg[3]) == 7)
                        snprintf(fig, sizeof fig, "%s", dn == 3 ? "6/5" : dn == 5 ? "4/3" : dn == 7 ? "4/2" : "");
                }
            }
            if (fig[0] && T[best].n == 4 && strchr(T[best].rsuf, '7')) {
                char rs[12];
                const char *p = T[best].rsuf;
                int j = 0;
                for (; *p && j < 10; p++) if (*p != '7') rs[j++] = *p;
                rs[j] = 0;
                snprintf(c->roman, sizeof c->roman, "%s%s%s", num, rs, fig);
            } else
                snprintf(c->roman, sizeof c->roman, "%s%s%s", num, T[best].rsuf, fig);
            snprintf(c->rwords, sizeof c->rwords, "%s %s", NUMW[d + 1], T[best].rwords);
        }
    }
}
