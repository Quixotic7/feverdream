/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* MULTI, the multisample player (docs/M0-AUDIT.md 101): an instrument made of many recordings laid over the keys and
 * the strengths, read from an SFZ file or a DecentSampler preset. multi.c is all of it. */
#ifndef FD_MULTI_H
#define FD_MULTI_H

#include <stdint.h>

#define MU_NREG 1536            /* regions an instrument has, at the most */
#define MU_NSMP 1536            /* and sound files */
#define MU_NV 24                /* voices */
#define MU_HEAD 32768           /* frames of every sound kept in memory; what lies past them is read from the disk as it plays */
#define MU_PAGE_BYTES (32L << 20)       /* the most an instrument may hold where there is no disk to read from */

enum { MU_NONE, MU_LOADING, MU_READY, MU_FAILED };
typedef struct {
    int state;                  /* MU_* */
    unsigned serial;            /* counted up each time a reading ends, well or badly: who watches it knows there is news */
    int nreg, nsmp;             /* regions, sound files */
    int done;                   /* sound files read so far, while it loads */
    int streamed;               /* how many of them are longer than what is kept, and so are read as they play */
    int missing;                /* how many could not be found or read */
    long bytes;                 /* memory it holds */
    int lokey, hikey;           /* the keys that play anything */
    char name[40];
    char why[96];               /* MU_FAILED: what was wrong, as a sentence */
} mu_info;

struct fd_inclass;
extern const struct fd_inclass E_MULTI;
void mu_bind(void *state, int t);       /* dsp.c, before every call: this state plays that track's instrument */
void mu_unbind(void *state);            /* its state is given back: what its voices held is let go */
void mu_tick(void);                     /* dsp.c, once a block */

/* An instrument put together by a host that hands the sounds over itself (the page). mu_begin reads the text and
 * returns how many sound files it names, or -1 and why; each is then asked for by name and given as frames; mu_commit
 * makes it the track's. kind: 0 SFZ, 1 DecentSampler. */
int mu_begin(int t, const char *name, const char *text, int kind, char *why, int cap);
const char *mu_want(int t, int i);
int mu_put(int t, int i, const float *l, const float *r, int frames, int rate);
int mu_commit(int t);
void mu_drop(int t);                    /* the track's instrument, gone */
const mu_info *mu_about(int t);
int mu_key_plays(int t, int key);       /* 1: that key has a region */
int mu_sounding(int t, uint8_t keys[16]);      /* which keys sound now, a bit a key; returns how many voices */
int mu_starved(void);                   /* how many times a voice wanted frames the disk had not given yet */

/* Hosts with files. mu_ask: the track should hold the instrument in that file ("" none); it is read by mu_service,
 * which also keeps the playing voices fed from the disk, and is called over and over by one thread that may take its
 * time (never the one that makes the sound). mu_load does the same at once, for a host with one thread. */
void mu_ask(int t, const char *path);
int mu_service(void);                   /* 1: it had something to do */
int mu_load(int t, const char *path);
void mu_follow(void);                  /* the control thread, at every step: each track is asked to hold what the project says it plays */
int mu_is_file(const char *name);       /* by its name, an instrument's file: .sfz or .dspreset */

/* ZONES (docs/DEVICES-PLAN.md 4): a mark that changes when any of a ZONES track's sounds does; and the text its
 * instrument is made from (a region a zone, each sample= its place's path), for a host that hands sounds over. Returns
 * how many zones have a sound */
unsigned mu_zones_sig(int t);
int mu_zones_text(int t, char *out, int cap);
int mu_zone_last(int t);                /* the zone that last began to sound, -1 none yet */
unsigned mu_zone_count(int t);          /* how many times one has begun: a change says a zone began, the same one or another */
uint64_t mu_zone_sounding(int t);       /* the zones sounding now, a bit each */
int mu_region(int t, int i, float *z, char *name, int cap);     /* a MULTI's region i as a zone's ZF_N numbers and its sound's name; 0: none, 1 a region, 2 one of a round robin, 3 one drawn at random */

#endif
