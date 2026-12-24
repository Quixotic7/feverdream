/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The command layer (docs/M0-AUDIT.md 5.2). fd_cmd_apply is the one way the project is changed from outside the
 * core: the page, a network client, a test and the Move's own controls all send these records. A command
 * carries everything it needs; none depends on one sent before it, except through the project itself. */
#ifndef FD_CMD_H
#define FD_CMD_H

#include <stddef.h>
#include <stdint.h>

enum { N0, NT, NTC };
enum { RC_NONE, RC_CLIP, RC_SHAPE, RC_PARAM, RC_MOVE, RC_COPY, RC_PUT, RC_ENDS };     /* a command's recording class (cmd.def, core/rec_rule.c) */
#define FD_CMD(name, num, needs, rc, doc) FC_##name = num,
enum {
#include "cmd.def"
    FC_END
};
#undef FD_CMD

enum {
    FD_CF_CONT = 1,             /* this goes on with a gesture already begun: no new step for undo */
    FD_CF_REPLACE = 4,          /* PROJECT_NEW, _DEMO, _LOAD from a page to a host that keeps projects: in place of the open one, meant so (the checks on the Move). Without it
                                   the server refuses them, as the open project's file would be written over (plat/net/serve.c, 606) */
    FD_CF_BACK = 2,             /* a sound put back where it was (a page giving its engine the sounds it keeps): no change, so no step of undo (docs/M0-AUDIT.md 132) */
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

/* What a command's answer says, beside its words (docs/REFACTOR-SPEC.md phase 1, docs/M0-AUDIT.md 488). A refusal's
 * words say why to a person; its code says what kind of refusal it is to a program, which never reads the words */
enum {
    FD_OK = 0,                  /* done */
    FD_E_REFUSED = 1,           /* refused; the words say why (every refusal not below) */
    FD_E_REC_BUSY = 2,          /* a clip or slot is being recorded into (REC_BUSY, and move's, copy's and paste's recorded-slot refusals) */
    FD_E_KIT_STAYS = 3,         /* "The kit stays on": an undo of a kit put on, something having been changed since */
    FD_E_NO_ENGINE = 4,         /* the page has no engine (its link is down): made by the page itself */
    FD_E_NOT_ANSWERING = 5,     /* the server could not queue it (plat/net/serve.c) */
    FD_E_HELD_BY_MACRO = 6,     /* "A macro holds that value: turn the macro" */
    FD_E_NO_ROOM = 7,           /* "More than the Move can play at once: take a device out first" (core/cmd.c NO_ROOM) */
    FD_E_NOTHING_CAPTURED = 8,  /* "Nothing was played to capture" (CAPTURE) */
    FD_E_OTHER_PROJECT = 9      /* another project is open than the page that sent it had last seen (core/cross.c, 605) */
};

typedef struct {               /* 88 bytes, little-endian: seq +0, rev +4, result +8, code +12, err +16 (plat/web/web.c w_reply) */
    uint32_t seq, rev;          /* rev: the project's revision after it */
    int32_t result;             /* what the command gives back, where it gives something; -1 with err set: refused */
    int32_t code;               /* FD_OK, or the kind of refusal: FD_E_* above */
    char err[64];               /* why it was refused, in words; empty: it was done */
} fd_reply;

/* what the next clip kept for undo is to be called, by a sender in the same program that has a name for it; it
 * lasts one command */
void fd_cmd_undo_name(const char *what);

/* blob: the bytes a few commands carry (a name, a project, a sound), or 0. r may be 0. Returns 1 if it was done */
int fd_cmd_apply(const fd_cmd *c, const void *blob, int nblob, fd_reply *r);
int fd_cmd_rec_busy(const fd_reply *r);                 /* was it refused because its clip is being recorded into by REC_CLIP (docs/M0-AUDIT.md 461, 470)? */

/* The recording rules, in one place (core/rec_rule.c, docs/REFACTOR-SPEC.md 2.1, docs/M0-AUDIT.md 497): what a REC_CLIP recording or the
 * transport's Record does to command k, from its class in cmd.def. It changes nothing. Ends: what RR_END says ends, ended */
enum { RR_ALLOW = 0, RR_REFUSE = 1, RR_NOTHING = 2, RR_END = 3 };
int rec_rule(const fd_cmd *k);
void rec_rule_end(const fd_cmd *k);
int fd_cmd_rec_class(int op);                           /* its class, RC_*; RC_NONE for no such command */

/* A command in three steps, for a host where the thread that asks is not the one that makes the sound (cross.h).
 *   fd_cmd_prepare  by the asker: whatever of the command takes time or memory. A project's text is parsed into a
 *                   project of its own; a sound's memory is taken and filled
 *   fd_cmd_apply2   by the audio thread: the change itself. It allocates nothing, frees nothing, reads no file
 *   fd_cmd_finish   by the asker again: lets go of what the command did not take, and of the sounds it replaced
 * fd_cmd_apply is the three in a row, for where one thread does everything. */
struct fd_project;
typedef struct {
    struct fd_project *proj; int proj_ok, lost, notes; float *pcm; int frames; char name[24];
    int ea, eb;                 /* SAMPLE_EDIT, a trim: how many frames the sound had, and the first that was kept */
    int ch;                     /* PAD_SAMPLE, PAD_BAKE: 2 when pcm is of two channels, the right's frames after the left's and four more */
    float *lpcm[7]; int lframes[7], nlp;    /* PAD_COPY: the same for each of the pad's further layers that has a sound of its own (docs/M0-AUDIT.md 82); nlp: how many were asked for */
    float *tpcm[48]; int tframes[48];   /* TRACK_COPY: the same for every place of the track copied that has a sound of its own */
    struct { int8_t t, place, to, same; float *pcm; int frames; } br[16];    /* clips that go to another audio track (604): each sound they play (track t's place), the track it goes to,
                                                            that track's place holding the very same sound already (-1 none), else the copy */
    int nbr;
    int bars;                   /* GRAB: how many bars pcm holds */
    float rate;                 /* PAD_FILE for a BAD RECEPTION's station: the rate of the sound, read already (docs/M0-AUDIT.md 808) */
    char ref[96];               /* a sound the host stored with the project: what the project is to call it */
    char (*names)[64];          /* SOUNDS_CLEAN: room for the stored sounds the project still names, filled by the change itself */
    int nnames, names_ok;
    /* PRESET_LOAD: the kind of device the preset is for, its values (by id), which preset of the engine's own it began as; or why it will not do */
    const void *ptype;
    float pvals[128];           /* (FD_NSYNV: the most values a device has) */
    char ppath[160];            /* .. and, of a pad's or a sampler's preset, the sound it names */
    char ppool[16][160];        /* .. and, of an ELASTICAT's, all sixteen of its sounds by place, where has_pool */
    int has_pool;
    void *pzones;               /* (an fd_track) .. and a ZONES preset's zones, where it has them (its own, let go in fd_cmd_finish) */
    int16_t pblob[256];         /* (FD_MBLOB) .. and, of a MIDI effect's, its numbers beside its values, where has_blob */
    int has_blob;
    char pname[12];             /* PRESET_LOAD, KIT_LOAD: what the text calls itself */
    int ppreset, kit_ok, kit_left;      /* KIT_LOAD: the kit is read into proj's first track; how many of its devices are not installed */
    int rack;                           /* .. and it is a rack: a chain with its MIDI effects, modulators and macros (docs/DEVICES-PLAN.md 1.3) */
    int fxr;                            /* .. and an effects rack (281): how many effects it holds (-1 none), else 0 */
    char why[64];
} fd_prep;
void fd_cmd_prepare(const fd_cmd *c, const void *blob, int nblob, fd_prep *p);
int fd_cmd_plays(const fd_cmd *c);      /* 1: it plays, chooses or sets a value, and can never change which devices the project has: it need not wait for a page's pictures (core/cross.h) */
int fd_cmd_heavy(const fd_cmd *c);      /* 1: fd_cmd_prepare reads a sound, takes memory or writes a file for it: never under the lock the sound is made under */
int fd_cmd_apply2(const fd_cmd *c, const void *blob, int nblob, fd_prep *p, fd_reply *r);
void fd_cmd_finish(fd_prep *p);

/* The project's revision: it goes up by one with every command that changed the project. */
uint32_t fd_rev(void);
/* The project's epoch: 1 at launch, and one more each time the project is replaced (opened, made new, the demo). An undo
 * does not change it (docs/REFACTOR-SPEC.md phase 1, docs/M0-AUDIT.md 488) */
uint32_t fd_epoch(void);

/* What has changed since this was last asked: the pieces a client is sent again. Asking clears it. */
typedef struct {
    uint8_t all;                /* everything: a new, loaded or undone project */
    uint8_t project;            /* tempo, key, master, the returns' and master's values, loop, scene names */
    uint8_t track;              /* a bit a track: its name, mix, devices and pads */
    uint16_t arr;               /* a bit a track: its arrangement (FD_NT + s: a strip's, 515) */
    uint64_t clip[8][2];        /* a bit a clip, for each track: the session's sixteen and the own ones (FD_NCA) */
    uint64_t sown[3];           /* a bit a strip's own clip (16 to 79: bit c - 16), changed. Each also marks `project`, whose text holds it; a copy of the
                                   project's memory (cross.c) takes them, and a strip's timeline (arr), apart from the head (515) */
} fd_dirty;
#define FD_DIRTY_HAS(d, t, c) (((d).clip[t][(c) >> 6] >> ((c) & 63)) & 1u)
#define FD_DIRTY_ANY(d, t) ((d).clip[t][0] | (d).clip[t][1])
void fd_dirty_take(fd_dirty *out);

/* What changed since it was last asked, as text a client applies to its copy (store.c): 0 when nothing did. From
 * malloc; n: its length. */
char *fd_delta_text(size_t *n);
/* the same text for a copy of the project kept elsewhere: what changed in it, by the dirty marks and the revision given
 * (store.c). The copy's keeper calls this, on its own thread */
struct fd_project;
char *st_delta_text(const struct fd_project *p, const fd_dirty *d, uint32_t rev, size_t *n);
/* A preset's text read (store.c): the kind of device it is for (a void pointer to keep this header free of core.h), its
 * values by id over that kind's first values, and the engine's own preset it names. 0, with why, when it will not do.
 * And a kit's text read into the first track of a project of its own: 0 when it is not a kit. */
int st_preset_pool(const char *text, size_t n, char (*pool)[160]);
int st_preset_zones(const char *text, size_t n, void *track);
int st_preset_qseq(const char *text, size_t n, void *track);      /* a QUARTET preset's sequences into k: 1 where it has them (else k's emptied) */     /* a ZONES preset's zones into k (its zones, groups and places): 1 where it has them */
int st_preset_blob(const char *text, size_t n, int16_t *b);     /* a MIDI effect's preset: its numbers beside its values (1: it has them) */
int st_preset_parse(const char *text, size_t n, const void **type, float *vals, int *preset, char *path, int pathcap, char *why, int cap);
int st_text_effects(const char *text, size_t n);     /* an effects rack's text (281): how many effects it holds (-1 none), 0 another text */
int st_kit_parse(const char *text, size_t n, struct fd_project *into, int *left_out);
int st_chain_parse(const char *text, size_t n, struct fd_project *into, int *left_out);       /* a synth chain's effects and mappings (docs/M0-AUDIT.md 139) */
void fd_host_track_sounds(int t);                       /* the platform's part: a track's pads were replaced, put a sound on each */

/* The interim rule for code that still changes the project without a command (the Move's own controls, core/ctl.c):
 * everything is marked as changed, so every client takes the whole project again. Such code already calls st_mark
 * when it changes something; st_mark calls this unless a command is what is running. */
void fd_touch_all(void);
/* A recording (rec.c) waits to be put away: the host gives AUDIO_REC's settle from a thread that may take the time.
 * fd_rec_settle does it where one thread does everything, and says whether there was one */
int fd_rec_waiting(void);
int fd_bake_waiting(void);     /* a pad baked waits to be put away the same way (PAD_BAKE, b 2): fd_rec_settle gives that too */
int fd_rec_settle(void);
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
