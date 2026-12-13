/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* An FM-1 on a page's computer: the FM-1 runs RemoteFM1's USB / Bluetooth build, is plugged into (or paired with) the
 * computer whose browser has Feverdream's page open on the Move, and the page passes its bytes both ways over the
 * page's socket (plat/net/serve.c, messages 11 and 140; web/js/fm1relay.js). The link (fm1link.c) then speaks to it
 * as to one on Wi-Fi: the page turns RemoteFM1's SysEx and its panel's plain MIDI into the TCP framing ('R' 'F' cmd 00
 * len16 seq32 body; the panel's events as PANEL_EV) and back.
 *
 * Two threads: the server's puts in and takes out (fm1pipe_page_*), the control thread's link reads and writes
 * (fm1pipe_*). One page owns the pipe at a time: the first that offers an FM-1. It says so again every two seconds;
 * not heard from for six, or gone, or withdrawn, and the pipe is free (a page that still has one takes it next). */
#ifndef FM1PIPE_H
#define FM1PIPE_H
#include <stdint.h>

enum { FM1P_USB = 0, FM1P_BLE = 1 };

/* the server's side. A message 11 from client cl, its first byte left off (d[0]: 0 no FM-1 here any more, 1 an offer:
 * then the transport byte and the port's name, 2 the FM-1's bytes); n < 0: that client is gone */
void fm1pipe_page_in(int cl, const uint8_t *d, int n);
/* what the link wrote, for the owning page (message 140): its length, the client in *cl; 0 nothing */
int fm1pipe_page_out(int *cl, uint8_t *out, int cap);

/* the link's side. A page's FM-1 there now: its generation (never 0; a new one each time a page takes the pipe), with
 * its port's name and transport; 0 none */
uint32_t fm1pipe_offered(char *name, int cap, int *transport);
int fm1pipe_read(uint32_t gen, uint8_t *buf, int cap);          /* bytes from the FM-1; -1 that page's FM-1 is gone */
int fm1pipe_write(uint32_t gen, const uint8_t *p, int n);       /* bytes taken (fewer when the page is behind); -1 gone */
uint32_t fm1pipe_refused(void);         /* the FM-1's messages refused whole, the link not reading them fast enough (never a part of one) */

#endif
