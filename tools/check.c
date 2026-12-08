/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* A project checked without the Move or the page: make build/tools/fd-check.
 *
 *   fd-check [--devices DIR] [--quiet] project.json ...
 *
 * Each file is read as the engine reads it, written back, and compared (st_check, core/store.c): what the engine left
 * out (past a limit: notes, locks, trigs, arrangement items, mappings; a place that does not exist; a key it does not
 * read), what it changed on the way in (a value clamped to what it can be), and which devices the file names that are
 * not loaded here (kept as text and written back unchanged, but playing nothing). --devices loads the outside devices
 * of a folder first, as the Move loads /data/UserData/feverdream/devices, so a project made for one is checked with it.
 *
 *   fd-check --empty    the empty project, as this version saves it, to stdout: the one to start a made project from
 *
 * Exit status: 0 every file is read whole, with every device it names; 1 something was left out, changed or missing;
 * 2 a file is not a project (or cannot be read). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"

void w_init(void);
int fd_devices_load(const char *dir, void (*log)(const char *line));

static int g_quiet;
static void say_line(const char *line)
{
    if (!g_quiet)
        fprintf(stderr, "%s\n", line);
}
static char *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    char *b = 0;
    long sz;
    if (!f)
        return 0;
    if (fseek(f, 0, SEEK_END) == 0 && (sz = ftell(f)) > 0 && sz < 64L * 1024 * 1024 && fseek(f, 0, SEEK_SET) == 0 && (b = malloc((size_t)sz + 1))) {
        *n = fread(b, 1, (size_t)sz, f);
        b[*n] = 0;
    }
    fclose(f);
    return b;
}
int main(int argc, char **argv)
{
    int i, worst = 0, files = 0;
    w_init();
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--devices") && i + 1 < argc) {
            fd_devices_load(argv[++i], say_line);
            continue;
        }
        if (!strcmp(argv[i], "--empty")) {             /* what a new project is, as the file this version writes */
            static fd_project p;
            size_t n = 0;
            char *text;
            m_project_init(&p);
            if (!(text = st_to_text(&p, &n)))
                return 2;
            fwrite(text, 1, n, stdout);
            free(text);
            return 0;
        }
        if (!strcmp(argv[i], "--quiet")) {
            g_quiet = 1;
            continue;
        }
        if (argv[i][0] == '-') {
            fprintf(stderr, "usage: fd-check [--devices DIR] [--quiet] project.json ... | fd-check --empty\n");
            return 2;
        }
        {
            size_t n = 0;
            char *text = slurp(argv[i], &n), *rep;
            int c[4], st;
            files++;
            if (!text) {
                printf("%s: cannot be read\n", argv[i]);
                worst = 2;
                continue;
            }
            rep = st_check(text, n, c);
            st = c[3] ? 2 : c[0] || c[1] || c[2] ? 1 : 0;
            printf("%s: %s", argv[i], st == 2 ? "NOT A PROJECT\n" : st ? "" : "read whole, every device here\n");
            if (st == 1)
                printf("%d left out, %d changed, %d device%s missing\n", c[0], c[1], c[2], c[2] == 1 ? "" : "s");
            if (rep && rep[0] && (st || !g_quiet))
                fputs(rep, stdout);
            worst = st > worst ? st : worst;
            free(rep), free(text);
        }
    }
    if (!files) {
        fprintf(stderr, "usage: fd-check [--devices DIR] [--quiet] project.json ...\n");
        return 2;
    }
    return worst;
}
