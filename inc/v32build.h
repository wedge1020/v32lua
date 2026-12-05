/* v32build.h -- what the build scripts (Make.sh, Make.bat, Makefile) of v32as, v32cc, v32c++ and v32lua share:
 * the messages, the optimizer switch, the tool variables and the choice of the media converter.
 * Each of the four projects holds an identical copy of this file: change them together. */
#ifndef V32BUILD_H
#define V32BUILD_H

#include <stddef.h>
#include <string.h>

/* ---- the messages ---------------------------------------------------------------------------------------- */

#define V32B_MSG_NO_OPT      "note: v32opt not used -- skipping the optimized (Opt) build"
#define V32B_MSG_PRE_FAIL    "warning: the source did not preprocess -- skipping the optimized (Opt) build"
#define V32B_MSG_OPT_FAIL    "warning: v32opt failed -- skipping the optimized (Opt) build"
#define V32B_MSG_ASM_FAIL    "warning: the optimized code did not assemble -- skipping the optimized (Opt) build"
#define V32B_MSG_PACK_FAIL   "warning: the optimized cartridge was not packed"
/* the same in a batch file, where a parenthesis has to be escaped */
#define V32B_BAT_NO_OPT      "note: v32opt not used -- skipping the optimized ^(Opt^) build"
#define V32B_BAT_PRE_FAIL    "warning: the source did not preprocess -- skipping the optimized ^(Opt^) build"
#define V32B_BAT_OPT_FAIL    "warning: v32opt failed -- skipping the optimized ^(Opt^) build"
#define V32B_BAT_ASM_FAIL    "warning: the optimized code did not assemble -- skipping the optimized ^(Opt^) build"
#define V32B_BAT_PACK_FAIL   V32B_MSG_PACK_FAIL

/* ---- --build-scripts=FORMATS ----------------------------------------------------------------------------- */

/* A comma list of sh, bat and make.  NULL when it is good (want_* say what was named); else the offending word. */
static inline const char *v32b_formats(const char *list, int *want_sh, int *want_bat, int *want_make)
{
    static char word[64];
    const char *p = list;

    *want_sh = *want_bat = *want_make = 0;
    word[0] = 0;
    if (!*p)
        return word;
    while (*p) {
        size_t n = 0;
        while (p[n] && p[n] != ',')
            n++;
        if (n == 2 && !strncmp(p, "sh", 2))
            *want_sh = 1;
        else if (n == 3 && !strncmp(p, "bat", 3))
            *want_bat = 1;
        else if (n == 4 && !strncmp(p, "make", 4))
            *want_make = 1;
        else {
            if (n >= sizeof word)
                n = sizeof word - 1;
            memcpy(word, p, n);
            word[n] = 0;
            return word;
        }
        p += n;
        if (*p == ',')
            p++;
    }
    return NULL;
}

/* ---- the textures and sounds ------------------------------------------------------------------------------ */

enum {
    V32B_STOCK,     /* .png texture, .wav sound: png2vircon / wav2vircon (MEDIAtoVIRCON when they are missing) */
    V32B_MEDIA,     /* another format MEDIAtoVIRCON reads */
    V32B_NATIVE,    /* .vtex texture, .vsnd sound: converted already */
    V32B_OTHER      /* anything else */
};

static inline int v32b_ext_is(const char *ext, const char *list)   /* list: " png jpg "; any letter case */
{
    const char *p = list;
    while (*p) {
        size_t n = 0;
        while (*p == ' ')
            p++;
        while (p[n] && p[n] != ' ') {
            int c = (unsigned char) ext[n];
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
            if (c != p[n])
                break;
            n++;
        }
        if (n && (!p[n] || p[n] == ' ') && !ext[n])
            return 1;
        while (*p && *p != ' ')
            p++;
    }
    return 0;
}

static inline int v32b_kind(const char *path, int sound)
{
    const char *dot = NULL, *base = path, *p;

    for (p = path; *p; p++)
        if (*p == '/' || *p == '\\') {
            base = p + 1;
            dot = NULL;
        } else if (*p == '.') {
            dot = p;
        }
    if (!dot || dot == base)
        return V32B_OTHER;
    dot++;
    if (v32b_ext_is(dot, sound ? "wav" : "png"))
        return V32B_STOCK;
    if (v32b_ext_is(dot, sound ? "vsnd" : "vtex"))
        return V32B_NATIVE;
    if (v32b_ext_is(dot, sound ? "wave mp3 ogg oga opus flac aif aiff aifc au snd m4a mp4 m4b mov aac adts wma asf voc"
                               : "jpg jpeg jpe jfif gif bmp dib tif tiff webp tga targa ppm pgm pbm pam pnm pcx ico xpm"))
        return V32B_MEDIA;
    return V32B_OTHER;
}

/* what a build converts */
typedef struct {
    int tex_stock, snd_stock;       /* there is a .png texture / a .wav sound */
    int media;                      /* there is a file only MEDIAtoVIRCON converts */
    int bios;                       /* a BIOS: MEDIAtoVIRCON is given --bios for sounds */
} v32b_assets;

static inline void v32b_count(v32b_assets *a, int kind, int sound)
{
    if (kind == V32B_STOCK) {
        if (sound)
            a->snd_stock = 1;
        else
            a->tex_stock = 1;
    } else if (kind == V32B_MEDIA) {
        a->media = 1;
    }
}

/* The text goes to the caller through this: it is written as it is (batch text already has its CR LF). */
typedef void v32b_put(void *ud, const char *text);

static inline void v32b_puts3(v32b_put *put, void *ud, const char *a, const char *b, const char *c)
{
    put(ud, a);
    put(ud, b);
    put(ud, c);
}

/* ---- Make.sh ---------------------------------------------------------------------------------------------- */

static inline void v32b_sh_start(v32b_put *put, void *ud)
{
    put(ud, "# work from the folder this script is in\n"
            "cd -- \"$(dirname -- \"${BASH_SOURCE[0]:-$0}\")\" || exit 1\n\n"
            "abort_build()\n{\n    echo\n    echo BUILD FAILED\n    exit 1\n}\n\n"
            "# the tools this build needs\n"
            "need_tool()\n{\n"
            "    command -v \"$1\" >/dev/null 2>&1 || { echo \"ERROR: $1 is needed to build, but was not found in PATH\"; abort_build; }\n}\n\n");
}

/* VAR="${VAR:-name}", and the check for it */
static inline void v32b_sh_tool(v32b_put *put, void *ud, const char *var, const char *name)
{
    v32b_puts3(put, ud, var, "=\"${", var);
    v32b_puts3(put, ud, ":-", name, "}\"\n");
    v32b_puts3(put, ud, "need_tool \"$", var, "\"\n");
}

static inline void v32b_sh_tools(v32b_put *put, void *ud, const v32b_assets *a)
{
    int any = a->tex_stock || a->snd_stock || a->media;

    v32b_sh_tool(put, ud, "PACKROM", "packrom");
    if (!any)
        return;
    put(ud, "\n# the converters (each variable names another program): .png and .wav files are converted by png2vircon and\n"
            "# wav2vircon, or by MEDIAtoVIRCON when the stock converter is not found (FORCE_MEDIACONV=1: always);\n"
            "# every other format needs MEDIAtoVIRCON\n");
    if (a->tex_stock)
        put(ud, "PNG2VIRCON=\"${PNG2VIRCON:-png2vircon}\"\n");
    if (a->snd_stock)
        put(ud, "WAV2VIRCON=\"${WAV2VIRCON:-wav2vircon}\"\n");
    put(ud, "MEDIACONV=\"${MEDIACONV:-MEDIAtoVIRCON}\"\n");
    if (a->tex_stock || a->snd_stock) {
        put(ud, "pick_converter()\n{\n"
                "    if [ -z \"$FORCE_MEDIACONV\" ] && command -v \"$1\" >/dev/null 2>&1; then\n        echo \"$1\"\n"
                "    elif [ -n \"$FORCE_MEDIACONV\" ] || command -v \"$MEDIACONV\" >/dev/null 2>&1; then\n        echo \"$MEDIACONV\"\n"
                "    else\n        echo \"$1\"\n    fi\n}\n");
        if (a->tex_stock)
            put(ud, "TEXCONV=\"$(pick_converter \"$PNG2VIRCON\")\"\nneed_tool \"$TEXCONV\"\n");
        if (a->snd_stock) {
            put(ud, "SNDCONV=\"$(pick_converter \"$WAV2VIRCON\")\"\nneed_tool \"$SNDCONV\"\n");
            if (a->bios)
                put(ud, "# MEDIAtoVIRCON checks the BIOS sound limit when told to\n"
                        "SNDFLAGS=\nif [ \"$SNDCONV\" = \"$MEDIACONV\" ]; then SNDFLAGS=--bios; fi\n");
        }
    }
    if (a->media)
        put(ud, "command -v \"$MEDIACONV\" >/dev/null 2>&1 || { echo \"ERROR: $MEDIACONV is needed to convert media other than PNG and WAV, but was not found in PATH\"; abort_build; }\n");
}

static inline void v32b_sh_opt(v32b_put *put, void *ud)
{
    put(ud, "\n# the optimizer is optional: without it (or with NO_OPT set) only the regular build is made;\n"
            "# V32OPT names another v32opt, V32OPT_FLAGS changes its options (default -O3)\n"
            "V32OPT=\"${V32OPT:-v32opt}\"\nV32OPT_FLAGS=\"${V32OPT_FLAGS:--O3}\"\nHAVE_OPT=0\n"
            "if [ -z \"$NO_OPT\" ] && command -v \"$V32OPT\" >/dev/null 2>&1; then\n    HAVE_OPT=1\nelse\n"
            "    echo \"" V32B_MSG_NO_OPT "\"\nfi\n");
}

/* one conversion; in and out are quoted already */
static inline void v32b_sh_convert(v32b_put *put, void *ud, int kind, int sound, int bios, const char *in, const char *out)
{
    if (kind == V32B_STOCK)
        put(ud, sound ? "\"$SNDCONV\" " : "\"$TEXCONV\" ");
    else if (kind == V32B_MEDIA)
        put(ud, "\"$MEDIACONV\" ");
    else
        put(ud, "cp ");
    v32b_puts3(put, ud, in, kind == V32B_NATIVE ? " " : " -o ", out);
    if (sound && bios && kind == V32B_STOCK)
        put(ud, " $SNDFLAGS");
    else if (sound && bios && kind == V32B_MEDIA)
        put(ud, " --bios");
    put(ud, " || abort_build\n");
}

/* ---- Make.bat --------------------------------------------------------------------------------------------- */

static inline void v32b_bat_start(v32b_put *put, void *ud)
{
    put(ud, "REM work from the folder this script is in\r\ncd /d \"%~dp0\"\r\n\r\nREM the tools this build needs\r\n");
}

static inline void v32b_bat_need(v32b_put *put, void *ud, const char *name)
{
    v32b_puts3(put, ud, "call :need_tool \"", name, "\" || goto :failed\r\n");
}

static inline void v32b_bat_tool(v32b_put *put, void *ud, const char *var, const char *name)
{
    v32b_puts3(put, ud, "if not defined ", var, " set \"");
    v32b_puts3(put, ud, var, "=", name);
    v32b_puts3(put, ud, "\"\r\ncall :need_tool \"%", var, "%\" || goto :failed\r\n");
}

static inline void v32b_bat_pick(v32b_put *put, void *ud, const char *var, const char *stock)
{
    v32b_puts3(put, ud, "set \"", var, "=%");
    v32b_puts3(put, ud, stock, "%\"\r\ncall :have_tool \"%", stock);
    v32b_puts3(put, ud, "%\"\r\nif errorlevel 1 (\r\n    call :have_tool \"%MEDIACONV%\"\r\n    if not errorlevel 1 set \"", var,
               "=%MEDIACONV%\"\r\n)\r\n");
    v32b_puts3(put, ud, "if defined FORCE_MEDIACONV set \"", var, "=%MEDIACONV%\"\r\n");
    v32b_puts3(put, ud, "call :need_tool \"%", var, "%\" || goto :failed\r\n");
}

static inline void v32b_bat_tools(v32b_put *put, void *ud, const v32b_assets *a)
{
    int any = a->tex_stock || a->snd_stock || a->media;

    v32b_bat_tool(put, ud, "PACKROM", "packrom");
    if (!any)
        return;
    put(ud, "\r\nREM the converters (each variable names another program): .png and .wav files are converted by png2vircon and\r\n"
            "REM wav2vircon, or by MEDIAtoVIRCON when the stock converter is not found (set FORCE_MEDIACONV=1: always);\r\n"
            "REM every other format needs MEDIAtoVIRCON\r\n");
    if (a->tex_stock)
        put(ud, "if not defined PNG2VIRCON set \"PNG2VIRCON=png2vircon\"\r\n");
    if (a->snd_stock)
        put(ud, "if not defined WAV2VIRCON set \"WAV2VIRCON=wav2vircon\"\r\n");
    put(ud, "if not defined MEDIACONV set \"MEDIACONV=MEDIAtoVIRCON\"\r\n");
    if (a->tex_stock)
        v32b_bat_pick(put, ud, "TEXCONV", "PNG2VIRCON");
    if (a->snd_stock) {
        v32b_bat_pick(put, ud, "SNDCONV", "WAV2VIRCON");
        if (a->bios)
            put(ud, "REM MEDIAtoVIRCON checks the BIOS sound limit when told to\r\n"
                    "set SNDFLAGS=\r\nif \"%SNDCONV%\"==\"%MEDIACONV%\" set SNDFLAGS=--bios\r\n");
    }
    if (a->media)
        put(ud, "call :need_media || goto :failed\r\n");
}

static inline void v32b_bat_opt(v32b_put *put, void *ud)
{
    put(ud, "\r\nREM the optimizer is optional: without it (or with NO_OPT set) only the regular build is made;\r\n"
            "REM V32OPT names another v32opt, V32OPT_FLAGS changes its options (default -O3)\r\n"
            "if not defined V32OPT set V32OPT=v32opt\r\nif not defined V32OPT_FLAGS set V32OPT_FLAGS=-O3\r\nset HAVE_OPT=0\r\n"
            "if not defined NO_OPT (\r\n    call :have_tool \"%V32OPT%\"\r\n    if not errorlevel 1 set HAVE_OPT=1\r\n)\r\n"
            "if \"%HAVE_OPT%\"==\"0\" echo " V32B_BAT_NO_OPT "\r\n");
}

static inline void v32b_bat_convert(v32b_put *put, void *ud, int kind, int sound, int bios, const char *in, const char *out)
{
    if (kind == V32B_STOCK)
        put(ud, sound ? "\"%SNDCONV%\" " : "\"%TEXCONV%\" ");
    else if (kind == V32B_MEDIA)
        put(ud, "\"%MEDIACONV%\" ");
    else
        put(ud, "copy /y ");
    v32b_puts3(put, ud, in, kind == V32B_NATIVE ? " " : " -o ", out);
    if (sound && bios && kind == V32B_STOCK)
        put(ud, " %SNDFLAGS%");
    else if (sound && bios && kind == V32B_MEDIA)
        put(ud, " --bios");
    else if (kind == V32B_NATIVE)
        put(ud, " >nul");
    put(ud, " || goto :failed\r\n");
}

/* the end of the file: the two banners, then the subroutines */
static inline void v32b_bat_end(v32b_put *put, void *ud)
{
    put(ud, "goto :succeeded\r\n\r\n:failed\r\necho.\r\necho BUILD FAILED\r\nexit /b 1\r\n\r\n"
            ":succeeded\r\necho.\r\necho BUILD SUCCESSFUL\r\nexit /b 0\r\n\r\n"
            "REM is %1 a program: a file named with its path, or a command found in PATH\r\n"
            ":have_tool\r\nif exist \"%~1\" if not exist \"%~1\\\" exit /b 0\r\nwhere \"%~1\" >nul 2>nul\r\n"
            "if errorlevel 1 exit /b 1\r\nexit /b 0\r\n\r\n"
            ":need_tool\r\ncall :have_tool %1\r\nif not errorlevel 1 exit /b 0\r\n"
            "echo ERROR: %~1 is needed to build, but was not found in PATH\r\nexit /b 1\r\n\r\n"
            ":need_media\r\ncall :have_tool \"%MEDIACONV%\"\r\nif not errorlevel 1 exit /b 0\r\n"
            "echo ERROR: %MEDIACONV% is needed to convert media other than PNG and WAV, but was not found in PATH\r\nexit /b 1\r\n");
}

/* ---- Makefile (GNU make) ---------------------------------------------------------------------------------- */

/* VAR ?= name */
static inline void v32b_mk_tool(v32b_put *put, void *ud, const char *var, const char *name)
{
    v32b_puts3(put, ud, var, " ?= ", name);
    put(ud, "\n");
}

/* the packer, the converters and the check for a missing program */
static inline void v32b_mk_head(v32b_put *put, void *ud, const v32b_assets *a)
{
    v32b_mk_tool(put, ud, "PACKROM", "packrom");
    put(ud, "# stop with a message when a program is missing\n"
            "need = @command -v $(1) >/dev/null 2>&1 || { echo \"ERROR: $(1) is needed to build, but was not found in PATH\"; exit 1; }\n");
    if (a->tex_stock || a->snd_stock || a->media) {
        put(ud, "\n# the converters: .png and .wav files are converted by png2vircon and wav2vircon, or by MEDIAtoVIRCON when the\n"
                "# stock converter is not found (FORCE_MEDIACONV=1: always); every other format needs MEDIAtoVIRCON\n");
        if (a->tex_stock)
            put(ud, "PNG2VIRCON ?= png2vircon\n");
        if (a->snd_stock)
            put(ud, "WAV2VIRCON ?= wav2vircon\n");
        put(ud, "MEDIACONV ?= MEDIAtoVIRCON\n");
        if (a->tex_stock || a->snd_stock) {
            put(ud, "have = $(shell command -v $(1) >/dev/null 2>&1 && echo 1)\n"
                    "pick_converter = $(if $(FORCE_MEDIACONV),$(MEDIACONV),$(if $(call have,$(1)),$(1),$(if $(call have,$(MEDIACONV)),$(MEDIACONV),$(1))))\n");
            if (a->tex_stock)
                put(ud, "TEXCONV = $(call pick_converter,$(PNG2VIRCON))\n");
            if (a->snd_stock) {
                put(ud, "SNDCONV = $(call pick_converter,$(WAV2VIRCON))\n");
                if (a->bios)
                    put(ud, "# MEDIAtoVIRCON checks the BIOS sound limit when told to\n"
                            "SNDFLAGS = $(if $(filter $(MEDIACONV),$(SNDCONV)),--bios)\n");
            }
        }
        if (a->media)
            put(ud, "need_media = @command -v $(MEDIACONV) >/dev/null 2>&1 || { echo \"ERROR: $(MEDIACONV) is needed to convert media other than PNG and WAV, but was not found in PATH\"; exit 1; }\n");
    }
    put(ud, "\n");
}

/* the optimizer switch */
static inline void v32b_mk_opt(v32b_put *put, void *ud)
{
    put(ud, "# the optimizer is optional: without v32opt in the PATH (or with NO_OPT set) only the regular cartridge is built;\n"
            "# V32OPT names another v32opt, V32OPT_FLAGS changes its options (default -O3)\n"
            "V32OPT ?= v32opt\nV32OPT_FLAGS ?= -O3\n"
            "ifeq ($(NO_OPT),)\nHAVE_OPT := $(shell command -v $(V32OPT) >/dev/null 2>&1 && echo 1)\nendif\n"
            "ifneq ($(HAVE_OPT),1)\n$(info " V32B_MSG_NO_OPT ")\nendif\n\n");
}

/* all, drop-stale-opt: rom and rom_opt are escaped for a rule, rom_opt_sh for a recipe */
static inline void v32b_mk_all(v32b_put *put, void *ud, const char *rom, const char *rom_opt, const char *rom_opt_sh)
{
    v32b_puts3(put, ud, ".DELETE_ON_ERROR:\n.PHONY: all clean\n\nall: ", rom, "\n");
    if (!rom_opt) {
        put(ud, "\n");
        return;
    }
    /* without the twin, an optimized cartridge from an earlier build is not current: a recipe of all (not $(shell),
     * which would run on make -n and make clean too) removes it */
    v32b_puts3(put, ud, "ifeq ($(HAVE_OPT),1)\nall: ", rom_opt, "\nelse\nall: drop-stale-opt\n.PHONY: drop-stale-opt\n");
    v32b_puts3(put, ud, "drop-stale-opt:\n\t@rm -f ", rom_opt_sh, "\nendif\n\n");
}

/* one conversion rule.  target, prereq: escaped for a rule; in, out, outdir: quoted for a recipe */
static inline void v32b_mk_convert(v32b_put *put, void *ud, int kind, int sound, int bios, const char *target,
                                   const char *prereq, const char *in, const char *out, const char *outdir)
{
    const char *conv = kind == V32B_MEDIA ? "$(MEDIACONV)" : sound ? "$(SNDCONV)" : "$(TEXCONV)";

    v32b_puts3(put, ud, target, ": ", prereq);
    put(ud, "\n");
    if (kind == V32B_MEDIA)
        put(ud, "\t$(need_media)\n");
    else if (kind == V32B_STOCK)
        v32b_puts3(put, ud, "\t$(call need,", conv, ")\n");
    if (strcmp(outdir, "."))
        v32b_puts3(put, ud, "\t@mkdir -p ", outdir, "\n");
    put(ud, "\t");
    if (kind == V32B_NATIVE) {
        v32b_puts3(put, ud, "cp ", in, " ");
        put(ud, out);
    } else {
        v32b_puts3(put, ud, conv, " ", in);
        v32b_puts3(put, ud, " -o ", out, "");
        if (sound && bios)
            put(ud, kind == V32B_MEDIA ? " --bios" : " $(SNDFLAGS)");
    }
    put(ud, "\n\n");
}

/* The recipe of the optimized cartridge: its steps in one shell, so that a step that fails is a warning (the same
 * as in Make.sh) and make goes on.  cmd[i] is a recipe command, msg[i] what is said when it fails. */
static inline void v32b_mk_twin(v32b_put *put, void *ud, int n, const char *const *cmd, const char *const *msg,
                                const char *rom_opt_sh)
{
    int i;

    v32b_puts3(put, ud, "\t@rm -f ", rom_opt_sh, "\n\t@run() { echo \"$$*\"; \"$$@\"; }; \\\n");
    for (i = 0; i < n; i++) {
        v32b_puts3(put, ud, i ? "\telif ! run " : "\tif ! run ", cmd[i], "; then echo \"");
        v32b_puts3(put, ud, msg[i], "\"", "");
        if (i == n - 1)
            v32b_puts3(put, ud, "; rm -f ", rom_opt_sh, "");
        put(ud, "; \\\n");
    }
    put(ud, "\tfi\n\n");
}

/* a word inside a make function: '#' would start a comment in older GNU makes */
static inline void v32b_mk_hashed(v32b_put *put, void *ud, const char *s)
{
    char one[2];

    one[1] = 0;
    for (; *s; s++) {
        one[0] = *s;
        put(ud, *s == '#' ? "$(V32_HASH)" : one);
    }
}

/* The compile rule writes the dependency file make learns the includes from, then touches `stamp`.  When something
 * else wrote `out` last (the run that wrote this Makefile, Make.sh, a command typed by hand), that file is missing or
 * may be out of date, so make runs the compile rule again.  target: `out` as a make target; out, stamp: as shell
 * words in a recipe. */
static inline void v32b_mk_deps(v32b_put *put, void *ud, const char *target, const char *out, const char *stamp)
{
    put(ud, "# the compile step writes the dependency file and then a stamp. If something else wrote its output last (the run\n"
            "# that wrote this Makefile, Make.sh, a command typed by hand), make compiles again, to learn the includes\n"
            "V32_HASH := \\#\n"
            "ifneq ($(shell test -f ");
    v32b_mk_hashed(put, ud, stamp);
    put(ud, " && ! test ");
    v32b_mk_hashed(put, ud, out);
    put(ud, " -nt ");
    v32b_mk_hashed(put, ud, stamp);
    v32b_puts3(put, ud, " && echo current),current)\n", target, ": v32-compile-again\nendif\n");
    put(ud, ".PHONY: v32-compile-again\nv32-compile-again:\n\n");
}

#endif /* V32BUILD_H */
