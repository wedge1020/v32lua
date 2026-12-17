// ============================================================================
//  v32tone -- the V32SYNTH command-line tool
//
//      v32tone check  FILE.tone                 parse; list instruments, songs, lengths, cost
//      v32tone render FILE.tone NAME OUT.wav [--loops N]   preview through the player model
//      v32tone bake   FILE.tone NAME OUT.vsnd [--loops N]  the same, as a Vircon32 sound
//      v32tone waves  DIR                       write every wavetable as DIR/<wave>.vsnd
//      v32tone midi   IN.mid [--grid N] [--voices N] [-o OUT.tone]   MIDI file -> .tone
//
//  Shares src/v32synth.c with the compiler, so a preview sounds like the cart.
// ============================================================================
#include "v32synth.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int usage (void)
{
    fprintf (stderr,
        "usage: v32tone check  FILE.tone\n"
        "       v32tone render FILE.tone NAME OUT.wav  [--loops N]\n"
        "       v32tone bake   FILE.tone NAME OUT.vsnd [--loops N]\n"
        "       v32tone waves  DIR\n"
        "       v32tone midi   IN.mid [--grid N] [--voices N] [-o OUT.tone]\n"
        "V32SYNTH format %d; see doc/V32SYNTH.md\n", V32S_VERSION);
    return 2;
}

static V32SDoc *load (const char *path)
{
    char err[512];
    V32SDoc *d = v32s_load (path, err, sizeof err);
    if (d == NULL) fprintf (stderr, "v32tone: %s\n", err);
    return d;
}

static int find (const V32SDoc *d, const char *name)
{
    int s = v32s_find_song (d, name);
    if (s < 0) fprintf (stderr, "v32tone: %s has no song or sfx named '%s'\n", d->path, name);
    return s;
}

int main (int argc, char **argv)
{
    if (argc < 3) return usage ();
    const char *cmd = argv[1];
    int loops = 1;
    for (int i = 2; i < argc - 1; i++) if (strcmp (argv[i], "--loops") == 0) loops = atoi (argv[i + 1]);

    if (strcmp (cmd, "check") == 0) {
        V32SDoc *d = load (argv[2]);
        if (d == NULL) return 1;
        unsigned used = v32s_waves_used (d);
        long rom = 0;
        printf ("%s: %d instruments, %d songs/sfx, tempo %d\n", d->path, d->ninst, d->nsongs, d->tempo);
        printf ("waves:");
        for (int w = 0; w < V32S_WAVES; w++) if (used & (1u << w)) { printf (" %s", v32s_wave_name (w)); rom += 8 + 4L * v32s_wave_length (w); }
        printf ("\n");
        rom += 4L * V32S_INST_WORDS * d->ninst;
        for (int s = 0; s < d->nsongs; s++) {
            const V32SSong *sg = &d->songs[s];
            long ev = 0, longest = 0;
            for (int k = 0; k < sg->nch; k++) { ev += sg->ch[k].n; if (sg->ch[k].frames > longest) longest = sg->ch[k].frames; }
            rom += 4L * (2 + 3 * sg->nch) + 8L * ev;
            float *buf = NULL;
            v32s_render (d, s, 1, &buf, NULL);
            free (buf);
            printf ("  %-4s %-16s %d channel%s, %5ld events, %6.2f s%s", sg->is_sfx ? "sfx" : "song", sg->name,
                    sg->nch, sg->nch == 1 ? " " : "s", ev, longest / 60.0, sg->loop ? ", loops" : "");
            if (v32s_render_wraps > 0) printf (", TOO LOUD: wraps in %ld samples", v32s_render_wraps);
            // each channel loops on its own: one whose length doesn't divide the
            // longest drifts out of step with it
            for (int k = 0; sg->loop && k < sg->nch; k++) {
                long len = sg->ch[k].frames, r = len > 0 ? longest % len : 0;
                if (len > 0 && r > 1 && r < len - 1) {
                    printf (", channel %d is %.2f s of %.2f s: it drifts as the song loops", k + 1,
                            len / 60.0, longest / 60.0);
                    break;
                }
            }
            printf ("\n");
        }
        long rec = 0;
        for (int s = 0; s < d->nsongs; s++) {
            long longest = 0;
            for (int k = 0; k < d->songs[s].nch; k++) if (d->songs[s].ch[k].frames > longest) longest = d->songs[s].ch[k].frames;
            rec += 8 + 4L * longest * (V32S_RATE / V32S_FPS);
        }
        printf ("cart cost: about %ld bytes as V32SYNTH data (waves + tables), %ld bytes as recorded sounds\n", rom, rec);
        v32s_free (d);
        return 0;
    }
    if (strcmp (cmd, "render") == 0 || strcmp (cmd, "bake") == 0) {
        if (argc < 5) return usage ();
        V32SDoc *d = load (argv[2]);
        if (d == NULL) return 1;
        int s = find (d, argv[3]);
        if (s < 0) { v32s_free (d); return 1; }
        float *buf;
        long ls;
        long n = v32s_render (d, s, loops, &buf, &ls);
        bool ok = (cmd[0] == 'r') ? v32s_write_wav (argv[4], buf, n) : v32s_write_vsnd (argv[4], buf, n);
        if (!ok) fprintf (stderr, "v32tone: cannot write %s\n", argv[4]);
        else printf ("%s: %ld samples (%.2f s)\n", argv[4], n, (double) n / V32S_RATE);
        if (v32s_render_wraps > 0)
            fprintf (stderr, "v32tone: warning: the mix went past 16 bits in %ld samples; the SPU wraps "
                     "them (clicks): lower some instrument volumes\n", v32s_render_wraps);
        free (buf);
        v32s_free (d);
        return ok ? 0 : 1;
    }
    if (strcmp (cmd, "waves") == 0) {
        for (int w = 0; w < V32S_WAVES; w++) {
            char path[1024];
            snprintf (path, sizeof path, "%s/%s.vsnd", argv[2], v32s_wave_name (w));
            if (!v32s_write_wave_vsnd (w, path)) { fprintf (stderr, "v32tone: cannot write %s\n", path); return 1; }
        }
        return 0;
    }
    if (strcmp (cmd, "midi") == 0) {
        int grid = 16, voices = V32S_MAX_CH;
        const char *outp = NULL;
        for (int i = 3; i < argc; i++) {
            if (strcmp (argv[i], "--grid") == 0 && i + 1 < argc) grid = atoi (argv[++i]);
            else if (strcmp (argv[i], "--voices") == 0 && i + 1 < argc) voices = atoi (argv[++i]);
            else if (strcmp (argv[i], "-o") == 0 && i + 1 < argc) outp = argv[++i];
            else return usage ();
        }
        if (grid < 1 || grid > 64 || 64 % grid != 0) { fprintf (stderr, "v32tone: --grid takes 1, 2, 4, 8, 16, 32 or 64\n"); return 2; }
        if (voices < 1 || voices > V32S_MAX_CH) { fprintf (stderr, "v32tone: --voices takes 1..%d\n", V32S_MAX_CH); return 2; }
        FILE *out = outp ? fopen (outp, "w") : stdout;
        if (out == NULL) { fprintf (stderr, "v32tone: cannot write %s\n", outp); return 1; }
        char err[512];
        bool ok = v32s_midi_to_tone (argv[2], out, grid, voices, err, sizeof err);
        if (outp) fclose (out);
        if (!ok) { fprintf (stderr, "v32tone: %s\n", err); return 1; }
        return 0;
    }
    return usage ();
}
