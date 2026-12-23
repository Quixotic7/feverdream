/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of the person's own presets and kits on a host's disk (docs/M0-AUDIT.md 44): the text the engine writes of a
 * device and of a kit is text it reads; a name made ready, a file written, listed, read and taken away; a kit's stored
 * sounds going with it out of one project and into another; and a name that cannot lead out of its folder.
 * Everything is written under build/, in a folder made for this run. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "cmd.h"
#include "core.h"
#include "fd.h"

static int failed;
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static long size_of(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 ? (long)st.st_size : -1;
}

int main(void)
{
    static char names[8][160];
    static float tone[2000];
    char dir[200] = "build/libtest-XXXXXX", d[600], name[32], name2[32], a[420], b[420], kitsounds[420], ref[80], file[420];
    char *text, *back;
    size_t n = 0, m = 0;
    int i, r1, r2, r3, listed, synth = -1, kit = -1;
    mkdir("build", 0755);
    if (!mkdtemp(dir)) {
        printf("FAIL no folder to work in\n");
        return 1;
    }
    fd_init(dir);                                       /* a new project, in a data folder of its own */
    for (i = 0; i < FD_NT; i++) {
        if (P.t[i].type == TY_SYNTH && synth < 0) synth = i;
        if (P.t[i].type == TY_KIT && kit < 0) kit = i;
    }

    /* the text of a device and of a kit */
    {
        const void *ty = 0;
        static float vals[32];
        static fd_project q;
        char path[160], why[96];
        int preset = 0, left = -1, okp, okk;
        P.t[synth].synth[SY_CUT] = 0.3125f;
        text = st_preset_text(&P, synth, -1, 0, "DEEP ONE", &n);
        okp = text && st_preset_parse(text, n, &ty, vals, &preset, path, sizeof path, why, sizeof why);
        snprintf(d, sizeof d, "%d bytes; read back: %s, its filter at %.4f (set to 0.3125)%s%s", (int)n, okp ? ((const fd_devtype *)ty)->dev->name : "NOT READ", (double)vals[SY_CUT], okp ? "" : ": ", okp ? "" : why);
        ok("a synth's preset as the Move writes it is a preset the engine reads, value for value", okp && ((const fd_devtype *)ty)->dev == dev_engine(P.t[synth].engine) && vals[SY_CUT] == 0.3125f, d);
        free(text);
        P.t[kit].slot[3].strip[PS_CHOKE] = 5;
        text = st_kit_text(&P, kit, "HOUSE", &n, 1);
        okk = text && st_kit_parse(text, n, &q, &left);
        snprintf(d, sizeof d, "%d bytes; read back: %s, %d of its devices left out, pad 4 in choke group %g (set to 5), pad 1 holds %s", (int)n, okk ? "a kit" : "NOT READ", left, (double)q.t[0].slot[3].strip[PS_CHOKE],
                 q.t[0].slot[0].path);
        ok("a kit as the Move writes it is a kit the engine reads: its pads, their routing", okk && left == 0 && q.t[0].slot[3].strip[PS_CHOKE] == 5 && !strcmp(q.t[0].slot[0].path, P.t[kit].slot[0].path), d);
        ok("a synth track has no kit to write, and an audio track no preset", !st_kit_text(&P, synth, "X", &m, 0) && (P.t[synth].type = TY_AUDIO, !st_preset_text(&P, synth, -1, 0, "X", &m)), "");
        P.t[synth].type = TY_SYNTH;
    }

    /* one of the Move's own kits, read as a kit of this engine's (docs/M0-AUDIT.md 64): a small one made for this, in tests/lib/kits */
    {
        static fd_project q;
        char kname[24] = "", *list = so_lib_list(2, "Electronic"), *mk;
        size_t kn = 0;
        int left = -1, kleft = -1, okk;
        const fd_slot *s = q.t[0].slot;
        mk = so_movekit_read("Electronic/Desk 808 Kit.json", kname, sizeof kname, &kn, &left);
        okk = mk && st_kit_parse(mk, kn, &q, &kleft);
        snprintf(d, sizeof d, "its folder lists: %s; read: %s, called %s, %d of its pads left out (one names a sample that is not there)", list ? list : "NOTHING", okk ? "a kit" : "NOT A KIT", kname, left);
        ok("a kit of the Move's is listed, and read as a kit under its own name", list && strstr(list, "\"Desk 808 Kit.json\"") && okk && kleft == 0 && left == 1 && !strcmp(kname, "DESK 808"), d);
        snprintf(d, sizeof d, "pad 1: %s, start %.3f length %.3f tune %.5f decay %.4f cutoff %.4f level %.4f; pad 2: %s, mode %g, cutoff %g, pan %.3f, choke %g, level %.4f; pad 3: level %.3f, decay %g; pad 4 %s, pad 17 %s",
                 s[0].path, (double)s[0].p[SM_START], (double)s[0].p[SM_END], (double)s[0].p[SM_TUNE], (double)s[0].p[SM_DEC], (double)s[0].p[SM_CUT], (double)s[0].p[SM_LEVEL], s[1].path, (double)s[1].p[SM_MODE],
                 (double)s[1].p[SM_CUT], (double)s[1].p[SM_PAN], (double)s[1].strip[PS_CHOKE], (double)s[1].p[SM_LEVEL], (double)s[2].p[SM_LEVEL], (double)s[2].p[SM_DEC], m_pad_empty(&s[3]) ? "empty" : "NOT EMPTY",
                 m_pad_empty(&s[16]) ? "empty" : "NOT EMPTY");
#define NEAR(a, b) (fabs((double)(a) - (b)) < 0.002)
        ok("its pads name the Move's samples where they lie, with the values a pad here has",
           okk && strstr(s[0].path, "/Drums/Kick/Kick 808.aif") && NEAR(s[0].p[SM_START], 0.1) && NEAR(s[0].p[SM_END], 0.55) && s[0].p[SM_FILT] == 1 && s[0].p[SM_MODE] == 1 && s[0].p[SM_SUS] == 0 && NEAR(s[0].p[SM_REL], 0.4165) && NEAR(s[0].p[SM_TUNE], 0.46875) && NEAR(s[0].p[SM_DEC], 0.4165) && NEAR(s[0].p[SM_CUT], 0.6036)
           && NEAR(s[0].p[SM_LEVEL], 0.4505) && strstr(s[1].path, "/Drums/Snare/Snare Tight.aif") && s[1].p[SM_MODE] == 1 && s[1].p[SM_FILT] == 2 && NEAR(s[1].p[SM_CUT], 0.365) && s[1].p[SM_SUS] == 1 && NEAR(s[1].p[SM_REL], 0.4359) && NEAR(s[1].p[SM_PAN], 0.35) && s[1].strip[PS_CHOKE] == 1
           && NEAR(s[1].p[SM_LEVEL], 0.319) && NEAR(s[2].p[SM_LEVEL], 0.9) && s[2].p[SM_DEC] == 1 && s[2].p[SM_MODE] == 0 && m_pad_empty(&s[3]) && m_pad_empty(&s[16]), d);
        ok("nothing outside the Move's kits is read as one, and a kit's own file is no sound to hand out",
           !so_movekit_read("../core/Drums/Kick/Kick 808.aif", kname, sizeof kname, &kn, &left) && !so_movekit_read("../../../web/boot.json", kname, sizeof kname, &kn, &left) && !so_movekit_read("Electronic", kname, sizeof kname, &kn, &left)
           && !so_lib_sound("Desk 808 Kit.json"), "");
        free(list), free(mk);
    }

    /* a file of the library */
    r1 = st_lib_free("presets/SUB", 0, "SUB", name, sizeof name);
    r2 = st_lib_write("presets/SUB", name, text, n);
    listed = st_lib_list("presets/SUB", 0, names, 8);
    back = st_lib_read("presets/SUB", name, &m);
    r3 = st_lib_free("presets/SUB", 0, "SUB", name2, sizeof name2);
    st_lib_dir("presets/SUB", a, sizeof a);
    snprintf(d, sizeof d, "the first name made ready: %s; written to %s/SUB_1.json; the folder lists %d: %s; read back %d bytes of %d, the same: %s; the next name: %s", name, a, listed, listed ? names[0] : "",
             (int)m, (int)n, back && m == n && !memcmp(back, text, n) ? "yes" : "NO", name2);
    ok("a name is made ready, the file written, listed and read back as it was", r1 && r2 && listed == 1 && !strcmp(names[0], "SUB 1") && back && m == n && !memcmp(back, text, n) && r3 && !strcmp(name2, "SUB 2"), d);
    free(back);
    r1 = st_lib_remove("presets/SUB", name, 0);
    ok("forgotten, it is gone from the folder", r1 && st_lib_list("presets/SUB", 0, names, 8) == 0, "");

    /* a name cannot lead out of the library */
    st_lib_dir("presets/../../elsewhere", a, sizeof a);
    r1 = st_lib_write("presets/../..", "../../evil", text, n);
    snprintf(b, sizeof b, "%s/presets/evil.json", dir);
    snprintf(d, sizeof d, "presets/../../elsewhere is taken as %s; a preset named ../../evil under presets/../.. was written as %s", a, size_of(b) > 0 ? b : "SOMETHING ELSE");
    ok("a name that points out of its folder is kept inside it", !strstr(a, "..") && r1 && size_of(b) > 0, d);

    /* a kit's stored sounds: out of the project with the kit, and into another */
    for (i = 0; i < 2000; i++)
        tone[i] = 0.25f * (float)((i % 100) < 50 ? 1 : -1);
    r1 = fd_host_keep("CLAP", tone, 2000, ref, sizeof ref);
    snprintf(P.t[kit].slot[2].path, sizeof P.t[kit].slot[2].path, "%s", ref);
    st_lib_dir("kits/HOUSE 1", a, sizeof a);
    snprintf(kitsounds, sizeof kitsounds, "%s/sounds", a);
    r2 = st_lib_write("kits/HOUSE 1", "kit", text, n) && so_copy_out(ref, kitsounds);
    snprintf(file, sizeof file, "%s/%s", kitsounds, ref + 5);
    snprintf(d, sizeof d, "the project calls it %s; beside the kit: %s, %ld bytes", ref, file, size_of(file));
    ok("a sound the project stores for a kit's pad is copied beside the kit when the kit is kept", r1 && r2 && !strncmp(ref, "proj:", 5) && size_of(file) > 8000, d);
    snprintf(b, sizeof b, "%s/projects/another", dir);
    so_set_dir(b);                                      /* another project: it has no such sound */
    r1 = fd_host_file(ref, a, sizeof a) && size_of(a) < 0;
    r2 = so_copy_in(kitsounds);
    r3 = so_copy_in(kitsounds);
    snprintf(d, sizeof d, "in another project the sound was missing; loading the kit brought %d (a second time %d); it is at %s, %ld bytes, as beside the kit (%ld)", r2, r3, a, size_of(a), size_of(file));
    ok("and comes into whatever project the kit is loaded in, once", r1 && r2 == 1 && r3 == 0 && size_of(a) == size_of(file) && size_of(a) > 8000, d);
    listed = st_lib_list("kits", 1, names, 8);
    r1 = st_lib_remove("kits", "HOUSE 1", 1);
    snprintf(d, sizeof d, "the kits listed: %d, %s; forgotten: its text, its sound and its folder gone: %s", listed, listed ? names[0] : "", size_of(file) < 0 && st_lib_list("kits", 1, names, 8) == 0 ? "yes" : "NO");
    ok("a kit is listed by its folder, and forgotten with its sounds", listed == 1 && !strcmp(names[0], "HOUSE 1") && r1 && size_of(file) < 0 && st_lib_list("kits", 1, names, 8) == 0, d);
    free(text);

    /* the projects (docs/M0-AUDIT.md 45): a folder each; a copy with its sounds; the open one noted and never forgotten */
    {
        static fd_project q;
        char pn[64], mark[300], open1[64], open2[64], open3[64], at2[420];
        FILE *f;
        int copied, refused, bad, gone, left;
        st_project_open("default", 0);
        st_save(&P);
        r1 = fd_host_keep("SNAP", tone, 2000, ref, sizeof ref);
        r2 = st_project_free("PROJECT", pn, sizeof pn);
        copied = st_project_copy(pn);
        listed = st_project_list(names, 8);
        text = st_project_text(pn, &n);
        snprintf(a, sizeof a, "%s/projects/%s/sounds/%s", dir, pn, ref + 5);
        snprintf(b, sizeof b, "%s/projects/default/sounds/%s", dir, ref + 5);
        snprintf(d, sizeof d, "the name made ready: %s; the projects listed: %d, %s and %s (a folder with no project in it is not one); the copy's file reads as a project: %s; its stored sound came too: %ld bytes of %ld",
                 pn, listed, listed > 0 ? names[0] : "", listed > 1 ? names[1] : "", text && st_from_text(&q, text, n) ? "yes" : "NO", size_of(a), size_of(b));
        ok("a copy of the open project is a project of its own, with the sounds it stores", r1 && r2 && !strcmp(pn, "PROJECT_1") && copied && listed == 2 && !strcmp(names[0], "default") && !strcmp(names[1], "PROJECT_1")
           && text && st_from_text(&q, text, n) && size_of(a) == size_of(b) && size_of(a) > 8000, d);
        free(text);
        {   /* the projects' kept sounds, listed as a library is (docs/M0-AUDIT.md 119) */
            char *all = so_lib_list(4, ""), *one = so_lib_list(4, "PROJECT_1/sounds"), out[1300];
            const int both = all && strstr(all, "\"default\"") && strstr(all, "\"PROJECT_1\""), has = one && strstr(one, ".wav") != 0;
            const int kept = !so_lib_path(4, "../presets", out, (int)sizeof out) && !so_lib_path(4, "PROJECT_1/../../x", out, (int)sizeof out);
            snprintf(d, sizeof d, "the projects listed: %s; the copy's sounds: %s; a path that leads out: %s", both ? "both" : "NOT BOTH", has ? "a sound" : "NONE", kept ? "refused" : "TAKEN");
            ok("the sounds projects keep are listed for the browser: each project a folder, its sounds inside, and nothing outside the projects' folder", both && has && kept, d);
            free(all), free(one);
        }
        refused = !st_project_remove("default");
        bad = !st_project_named("..") && !st_project_named("a/b") && !st_project_named("") && !st_project_named(".open") && !st_project_remove("../presets") && !st_project_open("../elsewhere", 0) && !st_project_text("../../x", &n);
        snprintf(d, sizeof d, "forgetting the open one: %s; names that lead elsewhere (.., a/b, .open, ../presets): %s; the open one is still %s", refused ? "refused" : "DONE", bad ? "refused" : "TAKEN", st_project_name());
        ok("the open project is never forgotten, and a name cannot lead out of the projects' folder", refused && bad && !strcmp(st_project_name(), "default") && size_of(b) > 8000, d);
        st_project_open(pn, 1);
        snprintf(open1, sizeof open1, "%s", st_project_name());
        snprintf(mark, sizeof mark, "%s/projects/.open", dir);
        st_set_dir(dir);                                /* as at the next start */
        snprintf(open2, sizeof open2, "%s", st_project_name()), snprintf(at2, sizeof at2, "%s", so_dir());
        gone = st_project_remove("default");
        left = st_project_list(names, 8);
        if ((f = fopen(mark, "w"))) {                   /* the note names a folder that is not there */
            fprintf(f, "NOT_THERE\n");
            fclose(f);
        }
        st_set_dir(dir);
        snprintf(open3, sizeof open3, "%s", st_project_name());
        snprintf(d, sizeof d, "opened: %s; started again, the open one is %s, its folder %s; the one left behind forgotten: %s, %d listed; with the note naming a folder that is gone, the open one is %s",
                 open1, open2, at2, gone ? "yes" : "NO", left, open3);
        ok("the project that was open is the one opened at the next start, and a note that names nothing falls back to the first", !strcmp(open1, pn) && !strcmp(open2, pn) && gone && left == 1 && !strcmp(open3, "default"), d);
    }

    /* the safety copy, as the project was when it was opened, and numbered names (docs/M0-AUDIT.md 607) */
    {
        char keep[440], file[440], *was, *now, *after, nm[64], sf[64];
        const char *const LONG = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789WXYZ";      /* (forty, the longest a name can be) */
        size_t wn = 0, an = 0;
        int none, kept, still, freed, safe, gone, held;
        float bpm0 = P.bpm;
        st_project_open("NOFILE607", 0);
        none = !st_project_keep_opened() && !st_project_has_opened("NOFILE607");      /* no file yet: none */
        st_project_open("KEEP607", 0);
        P.bpm = 111;
        st_save(&P);
        kept = st_project_keep_opened();
        was = st_project_opened_text("KEEP607", &wn);
        P.bpm = 112, st_save(&P);
        P.bpm = 113, st_save(&P);
        now = st_project_text("KEEP607", &n);
        after = st_project_opened_text("KEEP607", &an);
        still = was && after && wn == an && !memcmp(was, after, wn) && strstr(after, "\"bpm\":111") && now && strstr(now, "\"bpm\":113");
        freed = st_project_free(LONG, nm, sizeof nm);
        safe = st_project_safe_free("KEEP607", sf, sizeof sf);
        held = st_project_safe_free(LONG, keep, sizeof keep) && !strcmp(keep, "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345678_SAFE")
            && st_project_safe_free("ABCDEFGHIJKLMNOPQRSTUVWXYZ01234567_9WXYZ", keep, sizeof keep) && !strcmp(keep, "ABCDEFGHIJKLMNOPQRSTUVWXYZ01234567_SAFE");     /* (the _ the cut left at its end goes) */
        snprintf(keep, sizeof keep, "%s/projects/KEEP607/project.json.opened", dir), snprintf(file, sizeof file, "%s/projects/KEEP607", dir);
        st_project_open("NOFILE607", 0);
        gone = st_project_remove("KEEP607") && size_of(keep) < 0 && size_of(file) < 0;
        snprintf(d, sizeof d, "with no file: %s; kept: %d; after two saves the copy %s; a forty-letter name numbered: %s; a safety copy's name: %s; forgotten with it: %s",
                 none ? "none" : "ONE", kept, still ? "is as it was" : "CHANGED", nm, sf, gone ? "yes" : "NO");
        ok("a project's safety copy is its file as it was opened, untouched by later saves and gone with it; numbered names keep 36 letters", none && kept && still && freed && !strcmp(nm, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_1") && safe && !strcmp(sf, "KEEP607_SAFE") && held && gone, d);
        free(was), free(now), free(after);
        P.bpm = bpm0;
    }

    /* how the host speaks is its own, and no project's (docs/M0-AUDIT.md 46) */
    {
        fd_cmd k;
        fd_reply r;
        size_t tn = 0;
        char *quiet;
        int none, kept, afternew, afterload, loaded;
        st_set_dir(dir);
        snprintf(a, sizeof a, "%s/settings.json", dir);
        unlink(a);
        none = st_setting_speech();
        kept = st_setting_pads() < 0 && st_settings_keep(2, 1476, 0) && st_setting_speech() == 2 && st_setting_pads() == 1476;     /* (and how the pads answer, beside it: docs/M0-AUDIT.md 89) */
        P.speech = 0;
        quiet = st_to_text(&P, &tn);                    /* a project whose file says: no speech */
        memset(&k, 0, sizeof k);
        k.op = FC_SPEECH, k.t = k.c = k.dv = k.pad = -1, k.a = 2;
        fd_cmd_apply(&k, 0, 0, &r);
        k.op = FC_PROJECT_NEW, k.a = 0;
        fd_cmd_apply(&k, 0, 0, &r);
        afternew = P.speech;
        k.op = FC_PROJECT_LOAD;
        loaded = fd_cmd_apply(&k, quiet, (int)tn, &r);
        afterload = P.speech;
        snprintf(d, sizeof d, "before it is kept: %d; kept as 2 and read back: %s; set to 2, then a new project: %d; then a project opened whose file says 0 (%s): %d", none, kept ? "2" : "NOT", afternew,
                 loaded ? "opened" : "NOT OPENED", afterload);
        ok("the speech mode is kept in the host's own file, and a new project or one opened leaves it as it is", none == -1 && kept && afternew == 2 && loaded && afterload == 2, d);
        free(quiet);
    }
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
