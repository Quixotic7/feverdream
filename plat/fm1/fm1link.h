/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The FM-1 over Wi-Fi, the host's side (core/fm1.h, plat/fm1/rfm_wire.h). Called from the control thread's loop, every
 * few milliseconds; it never blocks. While Setup's FM-1 row is Off it holds no socket.
 *
 *   searching   "RFM1?" by UDP broadcast every 2 s, and to the address last linked; the first FM-1 that answers and
 *               has no other host is taken (an FM-1 busy with another tool is left to it: the owner's decision 2)
 *   linking     TCP to the port its answer gave; HELLO, SESSION (keepalive 10 s), TOUCH (velocity and pressure)
 *   linked      its panel's events in (PANEL_EV); the screen's changed tiles and the lights out, one frame in flight.
 *               No PANEL_R for 6 s, no FRAME_ACK for 5 s, or the connection's end: dropped, and searching again
 *
 * The address last linked is kept in <data>/fm1-wifi.txt, so the next search asks it first. */
#ifndef FM1LINK_H
#define FM1LINK_H
#include <stdint.h>

void fm1link_init(const char *data_dir, uint16_t udp_port);   /* udp_port 0: RemoteFM1's 7741 (tests give their own) */
void fm1link_poll(uint32_t now_ms);
void fm1link_stop(void);
extern void (*fm1link_log)(const char *line);   /* where its lines go (the host's log); 0: stderr */

enum { FM1L_OFF, FM1L_SEARCHING, FM1L_LINKING, FM1L_LINKED };
typedef struct {
    int state;
    char addr[40], name[24];
    uint32_t links, drops, frames, frame_bytes, events, answers;
} fm1link_status;
void fm1link_status_get(fm1link_status *s);
const char *fm1link_state_name(int state);

#endif
