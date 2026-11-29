/* SPDX-License-Identifier: MPL-2.0 */
/* The command layer (docs/M0-AUDIT.md 5.2). fd_cmd_apply is the one way the project is changed from outside the
 * core: the page, a network client, a test and, in time, the Move's own controls all send these records. A command
 * carries everything it needs; none depends on one sent before it, except through the project itself. */
#ifndef FD_CMD_H
#define FD_CMD_H

#include <stddef.h>
#include <stdint.h>

enum { N0, NT, NTC };
#define FD_CMD(name, num, needs, doc) FC_##name = num,
enum {
#include "cmd.def"
    FC_END
};
#undef FD_CMD

enum {
    FD_CF_CONT = 1,             /* this goes on with a gesture already begun: no new step for undo */
};

/* The record, the same bytes in C, in WebAssembly and on the wire (little-endian, 32 bytes). A place that names
 * nothing holds -1. Until devices have ids of their own (M2b), dv is a device's place in its track: core.h's DV_*. */
typedef struct {
    uint16_t op, flags;
    uint32_t seq;               /* the sender's count, given back in the reply */
    int16_t t, c, dv, pad;      /* track, clip, device, kit pad */
    int32_t a, b, d;
    float v;
} fd_cmd;

typedef struct {
    uint32_t seq, rev;          /* rev: the project's revision after it */
    int32_t result;             /* what the command gives back, where it gives something; -1 with err set: refused */
    char err[64];               /* why it was refused, in words; empty: it was done */
} fd_reply;

/* blob: the bytes a few commands carry (a name, a project, a sound), or 0. r may be 0. Returns 1 if it was done */
int fd_cmd_apply(const fd_cmd *c, const void *blob, int nblob, fd_reply *r);

/* The project's revision: it goes up by one with every command that changed the project. */
uint32_t fd_rev(void);

/* What has changed since this was last asked: the pieces a client is sent again. Asking clears it. */
typedef struct {
    uint8_t all;                /* everything: a new, loaded or undone project */
    uint8_t project;            /* tempo, key, master, the returns' and master's values, loop, scene names */
    uint8_t track;              /* a bit a track: its name, mix, devices and pads */
    uint8_t arr;                /* a bit a track: its arrangement */
    uint16_t clip[8];           /* a bit a clip, for each track */
} fd_dirty;
void fd_dirty_take(fd_dirty *out);

/* What changed since it was last asked, as text a client applies to its copy (store.c): 0 when nothing did. From
 * malloc; n: its length. */
char *fd_delta_text(size_t *n);

/* The interim rule for code that still changes the project without a command (the Move's own controls, core/ctl.c):
 * everything is marked as changed, so every client takes the whole project again. Such code already calls st_mark
 * when it changes something; st_mark calls this unless a command is what is running. */
void fd_touch_all(void);
int fd_cmd_busy(void);

/* For a test or a recorder: called with every command before it is looked at. 0: nobody listens. */
extern void (*fd_cmd_tap)(const fd_cmd *c, const void *blob, int nblob);

/* A command's name and what its fields mean, from cmd.def; 0 for a number that is not a command. */
const char *fd_cmd_name(int op);
const char *fd_cmd_doc(int op);

/* The platform's part: after the project was replaced whole, put a sound on every pad (the built-in ones, or the
 * files the project names). The core has a version that does nothing, for platforms that have not written theirs. */
void fd_host_sounds(void);

#endif
