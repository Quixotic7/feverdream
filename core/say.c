/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The words (docs/DESIGN.md 3.4). Everything that is shown is also said here; the Speech setting decides what is
 * let through to the platform's voice: Off nothing, On everything, Jog only while the wheel is touched. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "ctl.h"

#define NSAY 6
static char g_q[NSAY][200];                            /* (long enough for EVIL GENIUS's OWN page, which says whose the steps are: docs/M0-AUDIT.md 201) */
static uint8_t g_always[NSAY];                          /* said whatever the setting is now: the setting's own change */
static int g_n;

void say(const char *fmt, ...)
{
    char b[200], *colon;
    va_list ap;
    int force = 0, i, key;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    if (b[0] == '!') {                                  /* a change of the Speech setting is said in every mode */
        force = 1;
        memmove(b, b + 1, strlen(b));
    }
    if (!force && (P.speech == SP_OFF || (P.speech == SP_JOG && !C.touch[N_JOG_TOUCH])))
        return;
    /* a new value of the same thing replaces the one still waiting: a turned knob never queues up */
    colon = strchr(b, ':');
    key = colon ? (int)(colon - b) : -1;
    for (i = 0; i < g_n && key > 0; i++)
        if (!strncmp(g_q[i], b, (size_t)key + 1)) {
            snprintf(g_q[i], sizeof g_q[i], "%s", b);
            g_always[i] |= (uint8_t)force;
            return;
        }
    if (g_n == NSAY) {
        memmove(g_q[0], g_q[1], sizeof g_q[0] * (NSAY - 1));
        memmove(g_always, g_always + 1, NSAY - 1);
        g_n--;
    }
    g_always[g_n] = (uint8_t)force;
    snprintf(g_q[g_n++], sizeof g_q[0], "%s", b);
}

/* may words be spoken now? Off never; On always; Jog while the wheel is touched. A voice cuts off what it is saying
 * when this turns to no */
int say_open(void) { return P.speech == SP_ON || (P.speech == SP_JOG && C.touch[N_JOG_TOUCH]); }

void say_view(void)
{
    char b[200];
    ui_words(b, sizeof b);
    say("%s", b);
}

int say_take(char *out, int cap)                        /* 0: nothing waits; 1: words; 2: words said whatever the setting */
{
    const int always = g_always[0];
    if (!g_n)
        return 0;
    snprintf(out, (size_t)cap, "%s", g_q[0]);
    memmove(g_q[0], g_q[1], sizeof g_q[0] * (NSAY - 1));
    memmove(g_always, g_always + 1, NSAY - 1);
    g_n--;
    return always ? 2 : 1;
}
