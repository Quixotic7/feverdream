/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Devices from outside, loaded as native libraries (docs/M0-AUDIT.md 24, 25). Every library in a folder is opened and
 * asked for its devices (device.h, fd_device); each is checked and registered (devices.c, r_register). A library is
 * never closed: its code and its descriptions are used for as long as the engine runs.
 *
 * This is for a host that can load a library: the Move, the desk host, the checks. The page's own engine is
 * WebAssembly and takes a device another way, which is not built yet. It is called once, while the host starts,
 * before any sound and before a project is read.
 *
 * Nothing walls a loaded device off from the engine. It is machine code in the same program: a faulty one can stall
 * the sound or end the program. What is checked here is only that its description makes sense. */
#include <dirent.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "device.h"

static int cmp(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

int fd_devices_load(const char *dir, void (*log)(const char *line))
{
    static char names[64][128];
    struct dirent *e;
    DIR *d = dir && dir[0] ? opendir(dir) : 0;
    char line[400], path[700];
    int n = 0, i, made = 0;
    if (!d)
        return 0;
    while ((e = readdir(d)) && n < 64) {
        const char *dot = strrchr(e->d_name, '.');
        if (e->d_name[0] != '.' && dot && (!strcmp(dot, ".so") || !strcmp(dot, ".dylib")) && strlen(e->d_name) < sizeof names[0])
            snprintf(names[n++], sizeof names[0], "%s", e->d_name);
    }
    closedir(d);
    qsort(names, (size_t)n, sizeof names[0], cmp);      /* always in the same order, whatever order the folder gives them in */
    for (i = 0; i < n; i++) {
        const fd_devdesc *(*get)(int);
        const fd_devdesc *q;
        void *h;
        int k;
        snprintf(path, sizeof path, "%s/%s", dir, names[i]);
        if (!(h = dlopen(path, RTLD_NOW | RTLD_LOCAL))) {
            snprintf(line, sizeof line, "devices: %.100s could not be loaded: %.200s", names[i], dlerror());
            if (log) log(line);
            continue;
        }
        if (!(get = (const fd_devdesc *(*)(int))dlsym(h, "fd_device"))) {
            snprintf(line, sizeof line, "devices: %.100s gives no fd_device: it is not a Feverdream device", names[i]);
            if (log) log(line);
            dlclose(h);
            continue;
        }
        for (k = 0; k < FD_NEXT && (q = get(k)); k++) {
            char why[160];
            if (r_register(q, why, sizeof why))
                made++, snprintf(line, sizeof line, "devices: %.100s: %.12s (%.31s) is loaded", names[i], q->name, q->uid);
            else
                snprintf(line, sizeof line, "devices: %.100s: device %d is not loaded: %.160s", names[i], k, why);
            if (log) log(line);
        }
    }
    return made;
}
