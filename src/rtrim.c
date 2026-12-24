// rtrim.c -- cut the emitted runtime library down to what the program uses.
//
// emit_runtime_library() appends whole runtime files (memory.s, table.s,
// string.s, ...), so even a ten-line program carried the string library,
// the table library, tostring()/ftoa(), the vircon32 API and so on. This
// pass works like a linker's unreferenced-section removal, at label
// granularity, on the finished assembly text:
//
//   * The runtime region (what emit_runtime_library wrote) is split into
//     units. A unit starts at a label (with the comment lines just above it,
//     so a routine keeps its header and its ;@fn hint) and runs to the next
//     label. Lines before the first label form unit 0, always kept.
//   * Roots: every identifier outside the runtime region (the user's code,
//     the entry vector, the variable map, the string pool, __rawasm__ text)
//     and every identifier in a %define inside it.
//   * A kept unit keeps every unit whose label it names (CALL, JMP, MOV of
//     an address, a data word holding a label...), and the unit after it
//     when control or data can run into it: a code unit whose last
//     instruction is not JMP/RET/HLT, a unit with no content (two labels in
//     a row), or a data unit followed by more data (tables read past their
//     label).
//   * %define and ;@src lines are always written, wherever they are.
//
// Comments and string literals are not searched for names. The pass leaves
// the runtime whole (and says why with --runtime-trim-stats) when it meets
// something it cannot follow: a preprocessor directive other than %define in
// the runtime, a %include anywhere, or a label defined twice.
//
// It changes no instruction that is kept, so a trimmed program runs the same
// code as before, at the same speed; only unreachable routines and data are
// gone. --no-runtime-trim turns it off.

#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "rtrim.h"

bool g_runtime_trim       = true;
bool g_runtime_trim_stats = false;

typedef enum { LN_NOTE, LN_LABEL, LN_KEEP, LN_BODY } LineKind;

typedef struct {
    const char *p;          // start of the line in the buffer
    size_t      n;          // length, without the '\n'
    LineKind    kind;
} Line;

typedef struct {
    size_t first, last;     // lines [first, last)
    char  *label;           // NULL for unit 0
    int    body;            // instruction/data lines
    bool   first_is_data;   // first body line is data (integer, float, ...)
    bool   last_is_data;
    bool   last_is_term;    // last body line is JMP / RET / HLT
    bool   live;
} Unit;

// --- the text of a line without its comment, string literals blanked -------
static size_t strip_line (const char *p, size_t n, char *dst, size_t cap)
{
    size_t o = 0;
    char   q = 0;
    for (size_t i = 0; i < n && o + 1 < cap; i++) {
        char c = p[i];
        if (q) {
            if (c == '\\' && i + 1 < n) { i++; dst[o++] = ' '; continue; }
            if (c == q) q = 0;
            dst[o++] = ' ';
            continue;
        }
        if (c == '"' || c == '\'') { q = c; dst[o++] = ' '; continue; }
        if (c == ';') break;
        dst[o++] = c;
    }
    while (o > 0 && isspace ((unsigned char) dst[o - 1])) o--;
    dst[o] = '\0';
    return o;
}

static const char *skip_ws (const char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\r') s++;
    return s;
}

static bool is_ident_start (int c) { return isalpha (c) || c == '_'; }
static bool is_ident_char  (int c) { return isalnum (c) || c == '_'; }

// "name:" at the start of a stripped line: returns the name length, 0 if
// the line is not a label. *rest points after the colon.
static size_t label_at (const char *s, const char **rest)
{
    s = skip_ws (s);
    if (!is_ident_start ((unsigned char) *s)) return 0;
    size_t n = 1;
    while (is_ident_char ((unsigned char) s[n])) n++;
    if (s[n] != ':') return 0;
    if (rest != NULL) *rest = s + n + 1;
    return n;
}

static bool word_is (const char *s, const char *w)
{
    size_t n = strlen (w);
    return strncasecmp (s, w, n) == 0 && !is_ident_char ((unsigned char) s[n]);
}

static bool body_is_data (const char *s)
{
    s = skip_ws (s);
    return word_is (s, "integer") || word_is (s, "float") || word_is (s, "string")
        || word_is (s, "pointer") || word_is (s, "datafile");
}

static bool body_is_term (const char *s)
{
    s = skip_ws (s);
    return word_is (s, "JMP") || word_is (s, "RET") || word_is (s, "HLT");
}

// --- label -> unit hash -------------------------------------------------------
typedef struct { const char *name; size_t len; int unit; } Slot;
typedef struct { Slot *s; size_t cap; } Map;

static uint32_t hash_name (const char *p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= (unsigned char) p[i]; h *= 16777619u; }
    return h;
}

static int map_find (const Map *m, const char *p, size_t n)
{
    for (size_t i = hash_name (p, n) & (m->cap - 1); m->s[i].name != NULL; i = (i + 1) & (m->cap - 1))
        if (m->s[i].len == n && memcmp (m->s[i].name, p, n) == 0) return m->s[i].unit;
    return -1;
}

static bool map_add (Map *m, const char *p, size_t n, int unit)
{
    size_t i = hash_name (p, n) & (m->cap - 1);
    for (; m->s[i].name != NULL; i = (i + 1) & (m->cap - 1))
        if (m->s[i].len == n && memcmp (m->s[i].name, p, n) == 0) return false;
    m->s[i].name = p; m->s[i].len = n; m->s[i].unit = unit;
    return true;
}

// --- reachability ------------------------------------------------------------
typedef struct { int *v; size_t n, cap; } Stack;

static void mark (Unit *u, Stack *st, int i)
{
    if (i < 0 || u[i].live) return;
    u[i].live = true;
    if (st->n == st->cap) {
        st->cap = st->cap ? st->cap * 2 : 256;
        st->v   = realloc (st->v, st->cap * sizeof (int));
    }
    st->v[st->n++] = i;
}

// Marks every unit named in the stripped text s.
static void mark_names (const char *s, const Map *m, Unit *u, Stack *st)
{
    while (*s) {
        unsigned char c = (unsigned char) *s;
        if (is_ident_start (c)) {
            const char *b = s;
            while (is_ident_char ((unsigned char) *s)) s++;
            mark (u, st, map_find (m, b, (size_t) (s - b)));
        } else if (isdigit (c)) {
            while (is_ident_char ((unsigned char) *s) || *s == '.') s++;   // 0xFF, 1.5e3
        } else {
            s++;
        }
    }
}

// Marks the names used (outside comments and strings) by buf[first, last).
static void mark_text (const char *buf, size_t first, size_t last, const Map *m, Unit *u, Stack *st,
                       char *tmp, size_t cap)
{
    const char *p = buf + first, *end = buf + last;
    while (p < end) {
        const char *nl = memchr (p, '\n', (size_t) (end - p));
        size_t n = nl ? (size_t) (nl - p) : (size_t) (end - p);
        strip_line (p, n, tmp, cap);
        mark_names (tmp, m, u, st);
        p += n + (nl ? 1 : 0);
    }
}

static RuntimeTrimStats whole (const char *buf, size_t len, FILE *dst, const char *why)
{
    RuntimeTrimStats r = { 0 };
    r.reason = why;
    fwrite (buf, 1, len, dst);
    return r;
}

RuntimeTrimStats runtime_trim_write (const char *buf, size_t len,
                                     size_t rt_start, size_t rt_end, FILE *dst)
{
    if (!g_runtime_trim)                                 return whole (buf, len, dst, "--no-runtime-trim");
    if (rt_start > rt_end || rt_end > len)               return whole (buf, len, dst, "no runtime region");

    size_t cap = 16384;
    char  *tmp = malloc (cap);

    // 1. a %include anywhere hides names from us
    for (const char *p = buf; p < buf + len; ) {
        const char *nl = memchr (p, '\n', (size_t) (buf + len - p));
        size_t n = nl ? (size_t) (nl - p) : (size_t) (buf + len - p);
        strip_line (p, n, tmp, cap);
        const char *s = skip_ws (tmp);
        if (*s == '%' && !word_is (s + 1, "define")) {
            bool in_rt = (size_t) (p - buf) >= rt_start && (size_t) (p - buf) < rt_end;
            if (in_rt || word_is (s + 1, "include")) {
                free (tmp);
                return whole (buf, len, dst, in_rt ? "a preprocessor directive in the runtime"
                                                   : "a %include in the program");
            }
        }
        p += n + (nl ? 1 : 0);
    }

    // 2. lines of the runtime region
    size_t nlines = 0, lcap = 4096;
    Line  *L = malloc (lcap * sizeof (Line));
    for (const char *p = buf + rt_start; p < buf + rt_end; ) {
        const char *nl = memchr (p, '\n', (size_t) (buf + rt_end - p));
        size_t n = nl ? (size_t) (nl - p) : (size_t) (buf + rt_end - p);
        if (nlines == lcap) { lcap *= 2; L = realloc (L, lcap * sizeof (Line)); }
        L[nlines].p = p; L[nlines].n = n;
        const char *raw = skip_ws (p);
        if ((size_t) (raw - p) < n && strncmp (raw, ";@src", 5) == 0) {
            L[nlines].kind = LN_KEEP;
        } else {
            strip_line (p, n, tmp, cap);
            const char *s = skip_ws (tmp);
            if (*s == '\0')               L[nlines].kind = LN_NOTE;
            else if (*s == '%')           L[nlines].kind = LN_KEEP;     // %define (others refused above)
            else if (label_at (s, NULL))  L[nlines].kind = LN_LABEL;
            else                          L[nlines].kind = LN_BODY;
        }
        nlines++;
        p += n + (nl ? 1 : 0);
    }

    // 3. units: a label and the comments just above it start one
    size_t ucap = 512, nunits = 1;
    Unit  *U = calloc (ucap, sizeof (Unit));
    U[0].first = 0;
    size_t pending = (size_t) -1;           // first comment line above the next label
    for (size_t i = 0; i < nlines; i++) {
        Unit *cur = &U[nunits - 1];
        switch (L[i].kind) {
        case LN_NOTE:
            if (pending == (size_t) -1) pending = i;
            break;
        case LN_KEEP:
            pending = (size_t) -1;
            break;
        case LN_LABEL: {
            size_t start = (pending != (size_t) -1) ? pending : i;
            pending      = (size_t) -1;
            cur->last    = start;
            if (nunits == ucap) {
                U = realloc (U, ucap * 2 * sizeof (Unit));
                memset (U + ucap, 0, ucap * sizeof (Unit));
                ucap *= 2;
            }
            cur = &U[nunits++];
            cur->first = start;
            strip_line (L[i].p, L[i].n, tmp, cap);
            const char *rest = NULL;
            const char *s    = skip_ws (tmp);
            size_t      ln   = label_at (s, &rest);
            cur->label = calloc (ln + 1, 1);         // not strndup(): MinGW has none
            if (cur->label != NULL)  memcpy (cur->label, s, ln);
            rest = skip_ws (rest);
            if (*rest) {                    // "label: INSTR"
                cur->body++;
                cur->first_is_data = cur->last_is_data = body_is_data (rest);
                cur->last_is_term  = body_is_term (rest);
            }
            break;
        }
        case LN_BODY:
            pending = (size_t) -1;
            strip_line (L[i].p, L[i].n, tmp, cap);
            if (cur->body == 0) cur->first_is_data = body_is_data (tmp);
            cur->body++;
            cur->last_is_data = body_is_data (tmp);
            cur->last_is_term = body_is_term (tmp);
            break;
        }
    }
    U[nunits - 1].last = nlines;

    // 4. label map
    Map m;
    m.cap = 64;
    while (m.cap < nunits * 2) m.cap *= 2;
    m.s = calloc (m.cap, sizeof (Slot));
    const char *dup = NULL;
    for (size_t i = 1; i < nunits; i++)
        if (!map_add (&m, U[i].label, strlen (U[i].label), (int) i)) { dup = U[i].label; break; }

    RuntimeTrimStats r = { 0 };
    if (dup != NULL) {
        r = whole (buf, len, dst, "a runtime label defined twice");
    } else {
        // 5. roots, then the closure
        Stack st = { 0 };
        mark (U, &st, 0);
        mark_text (buf, 0, rt_start, &m, U, &st, tmp, cap);
        mark_text (buf, rt_end, len, &m, U, &st, tmp, cap);
        for (size_t i = 0; i < nlines; i++)
            if (L[i].kind == LN_KEEP) {
                strip_line (L[i].p, L[i].n, tmp, cap);
                mark_names (tmp, &m, U, &st);
            }
        while (st.n > 0) {
            int   k = st.v[--st.n];
            Unit *u = &U[k];
            for (size_t i = u->first; i < u->last; i++) {
                if (L[i].kind != LN_LABEL && L[i].kind != LN_BODY) continue;
                strip_line (L[i].p, L[i].n, tmp, cap);
                const char *s = tmp, *rest;
                if (L[i].kind == LN_LABEL && label_at (s, &rest)) s = rest;
                mark_names (s, &m, U, &st);
            }
            if ((size_t) k + 1 < nunits) {
                const Unit *nx = &U[k + 1];
                bool falls = (u->body == 0)
                          || (u->last_is_data ? (nx->body == 0 || nx->first_is_data)
                                              : !u->last_is_term);
                if (falls) mark (U, &st, k + 1);
            }
        }
        free (st.v);

        // 6. write
        r.applied = true;
        for (size_t i = 0; i < nunits; i++) {
            r.units_total += (i > 0);
            r.units_kept  += (i > 0 && U[i].live);
            r.lines_total += U[i].body;
            r.lines_kept  += U[i].live ? U[i].body : 0;
        }
        fwrite (buf, 1, rt_start, dst);
        fprintf (dst, ";; runtime trimmed to what this program reaches: %d of %d routines/labels,"
                      " %ld of %ld lines (--no-runtime-trim keeps it all)\n",
                 r.units_kept, r.units_total, r.lines_kept, r.lines_total);
        for (size_t k = 0; k < nunits; k++) {
            for (size_t i = U[k].first; i < U[k].last; i++) {
                if (U[k].live || L[i].kind == LN_KEEP) {
                    fwrite (L[i].p, 1, L[i].n, dst);
                    fputc ('\n', dst);
                }
            }
        }
        // the region's last line may have had no '\n' (it always has one in
        // practice: emit_asm ends lines); the suffix follows unchanged
        fwrite (buf + rt_end, 1, len - rt_end, dst);
    }

    for (size_t i = 1; i < nunits; i++) free (U[i].label);
    free (U); free (L); free (m.s); free (tmp);
    return r;
}
