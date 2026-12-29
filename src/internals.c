#include "v32lua.h"
#include "tmx.h"
#include "pathutil.h"
#ifdef _WIN32
  #include <stdlib.h>
  #define realpath(N, R) _fullpath((R), (N), _MAX_PATH)
  // Declared by hand rather than through <windows.h>, whose macros (ERROR,
  // ...) collide with names used across the compiler. kernel32 is always
  // linked in.
  __declspec(dllimport) unsigned long __stdcall
      GetModuleFileNameA (void *module, char *filename, unsigned long size);
#elif defined(__APPLE__)
  #include <mach-o/dyld.h>
#elif defined(__linux__)
  #include <unistd.h>
#endif

int  w_mainwait  = -1;

// ============================================================================
// --#include preprocessing textual inclusion pass
//
// See inc/internals.h for the design rationale. This file is intentionally
// self-contained C (no flex/bison dependency) so it can be unit tested on
// its own.
// ============================================================================

// ----------------------------------------------------------------------------
// Small growable string buffer
// ----------------------------------------------------------------------------
typedef struct {
    char  *buf;
    size_t len;
    size_t cap;
} StrBuf;

static void sb_init (StrBuf *sb)
{
    sb->cap = 4096;
    sb->len = 0;
    sb->buf = (char *) malloc (sb->cap);
    if (sb->buf == NULL) {
        compiler_error (ERR_INTERNAL, -1, "Out of memory in --#include preprocessor");
    }
    sb->buf[0] = '\0';
}

static void sb_append_n (StrBuf *sb, const char *text, size_t n)
{
    if (sb->len + n + 1 > sb->cap) {
        while (sb->len + n + 1 > sb->cap) {
            sb->cap *= 2;
        }
        sb->buf = (char *) realloc (sb->buf, sb->cap);
        if (sb->buf == NULL) {
            compiler_error (ERR_INTERNAL, -1, "Out of memory in --#include preprocessor");
        }
    }
    memcpy (sb->buf + sb->len, text, n);
    sb->len += n;
    sb->buf[sb->len] = '\0';
}

static void sb_append_str (StrBuf *sb, const char *text)
{
    sb_append_n (sb, text, strlen (text));
}

// ----------------------------------------------------------------------------
// Line map builder
// ----------------------------------------------------------------------------
typedef struct {
    LineMapEntry *entries;
    int           count;
    int           cap;
} LineMapBuilder;

static void lmb_init (LineMapBuilder *b)
{
    b->cap     = 16;
    b->count   = 0;
    b->entries = (LineMapEntry *) malloc (sizeof (LineMapEntry) * b->cap);
    if (b->entries == NULL) {
        compiler_error (ERR_INTERNAL, -1, "Out of memory in --#include preprocessor");
    }
}

static void lmb_push (LineMapBuilder *b, int combined_start, int combined_end,
                       const char *file, int source_start)
{
    if (combined_end < combined_start) {
        return; // empty run, nothing to record
    }
    if (b->count == b->cap) {
        b->cap    *= 2;
        b->entries = (LineMapEntry *) realloc (b->entries, sizeof (LineMapEntry) * b->cap);
        if (b->entries == NULL) {
            compiler_error (ERR_INTERNAL, -1, "Out of memory in --#include preprocessor");
        }
    }
    b->entries[b->count].combined_start_line = combined_start;
    b->entries[b->count].combined_end_line   = combined_end;
    b->entries[b->count].source_file         = strdup (file);
    b->entries[b->count].source_start_line   = source_start;
    b->count++;
}

// ----------------------------------------------------------------------------
// Cycle-detection stack / include-once dedup list
// ----------------------------------------------------------------------------
typedef struct IncludeStackNode {
    char                      *resolved_path;
    struct IncludeStackNode   *next;
} IncludeStackNode;

typedef struct DoneListNode {
    char                  *resolved_path;
    struct DoneListNode   *next;
} DoneListNode;

// ----------------------------------------------------------------------------
// Path helpers
// ----------------------------------------------------------------------------

// Is path absolute? '/'-rooted everywhere; on Windows also "\\..." and a
// drive letter ("C:/...", "C:\\...").
static int is_absolute_path (const char *path)
{
    if (path[0] == '/') return 1;
#ifdef _WIN32
    if (path[0] == '\\') return 1;
    if (isalpha ((unsigned char) path[0]) && path[1] == ':') return 1;
#endif
    return 0;
}

// The last directory separator in path ('/', and on Windows also '\\'), or
// NULL if it has none.
static const char *last_separator (const char *path)
{
    const char *slash = strrchr (path, '/');
#ifdef _WIN32
    const char *bslash = strrchr (path, '\\');
    if (bslash != NULL && (slash == NULL || bslash > slash)) slash = bslash;
#endif
    return slash;
}

// Returns a malloc'd copy of the directory portion of path ("." if path has
// no directory separator). Never returns NULL.
static char *dir_of (const char *path)
{
    const char *slash = last_separator (path);
    if (slash == NULL) {
        return strdup (".");
    }
    size_t len   = (size_t) (slash - path);
    char  *out   = (char *) malloc (len + 1);
    if (out == NULL) {
        compiler_error (ERR_INTERNAL, -1, "Out of memory in --#include preprocessor");
    }
    memcpy (out, path, len);
    out[len] = '\0';
    return out;
}

// Joins a base directory and a (possibly-absolute) path the way an #include
// directive would. Returns a malloc'd string.
static char *join_path (const char *base_dir, const char *rel_path)
{
    char *joined;
    if (is_absolute_path (rel_path)) {
        joined = strdup (rel_path);
    } else {
        size_t need = strlen (base_dir) + 1 + strlen (rel_path) + 1;
        joined = (char *) malloc (need);
        if (joined == NULL) {
            compiler_error (ERR_INTERNAL, -1, "Out of memory in --#include preprocessor");
        }
        snprintf (joined, need, "%s/%s", base_dir, rel_path);
    }
    return joined;
}

// Canonicalizes a path for cycle/dedup comparison. Falls back to a plain
// strdup if the file doesn't exist yet (shouldn't happen -- callers resolve
// only after confirming the file opens) or realpath is unavailable.
static char *canonicalize_path (const char *path)
{
    char resolved[PATH_MAX];
    if (realpath (path, resolved) != NULL) {
        return strdup (resolved);
    }
    return strdup (path);
}

// Reads an entire file into a NUL-terminated malloc'd buffer. Calls
// compiler_error() (which exits) on failure.
static char *read_whole_file (const char *path, const char *referenced_from)
{
    FILE *f = fopen (path, "rb");
    if (f == NULL) {
        if (referenced_from != NULL) {
            compiler_error (ERR_INTERNAL, -1,
                "--#include: could not open '%s' (referenced from '%s')",
                path, referenced_from);
        } else {
            compiler_error (ERR_INTERNAL, -1, "Could not open input file '%s'", path);
        }
    }
    fseek (f, 0, SEEK_END);
    long size = ftell (f);
    fseek (f, 0, SEEK_SET);
    if (size < 0) {
        compiler_error (ERR_INTERNAL, -1, "Could not determine size of '%s'", path);
    }
    char *buf = (char *) malloc ((size_t) size + 1);
    if (buf == NULL) {
        compiler_error (ERR_INTERNAL, -1, "Out of memory reading '%s'", path);
    }
    size_t read_bytes = fread (buf, 1, (size_t) size, f);
    buf[read_bytes] = '\0';
    fclose (f);
    return buf;
}

// Parses a --#tilemap CSV file: rows of comma-separated tile ids, one row
// per line. Row count -> height, first row's value count -> width; every
// row must match or this is a compile error (a ragged map silently reading
// garbage past a short row is worse than refusing to build).
//
// The path is read relative to the folder of the source file (the one given
// to the compiler), like the --#texture and --#sound paths in the cartridge
// XML; an absolute path is used as is. (--#include is different: it also
// looks in the including file's folder and the current directory.)
//
// Where a --#tilemap file is; an error at the hint's line if it cannot be opened.
static char *tilemap_path (const char *filename, const char *name, int src_line)
{
    char *resolved = path_beside (g_lua_filename, filename);
    FILE *probe    = fopen (resolved, "rb");
    if (probe == NULL) {
        compiler_error (ERR_SEMANTIC, src_line,
            "--#tilemap '%s': could not open '%s' (a tilemap path is relative to the source file's "
            "folder, not to the current directory; tried '%s')",
            name, filename, resolved);
    }
    fclose (probe);
    return resolved;
}

// A --#tilemap "level.tmx" ["Layer"]: one layer of a Tiled map, numbered as
// tiled2vircon does (tmx.c); layer NULL is the map's first tile layer.
TilemapAsset *parse_tilemap_tmx (const char *filename, const char *name, const char *layer, int src_line)
{
    TmxLayer map;
    char     error[512];
    char    *resolved = tilemap_path (filename, name, src_line);

    if (tmx_read (resolved, layer, &map, error, sizeof (error)) != 0) {
        compiler_error (ERR_SEMANTIC, src_line, "--#tilemap '%s': %s", name, error);
    }
    free (resolved);
    if (map.flipped > 0) {
        compiler_warning (ERR_SEMANTIC, src_line,
            "--#tilemap '%s': flip marks dropped; %d tiles", name, map.flipped);
    }

    TilemapAsset *asset = (TilemapAsset *) calloc (1, sizeof (TilemapAsset));
    int           count = map.width * map.height;
    asset->name        = strdup (name);
    asset->filename    = strdup (filename);
    asset->width       = map.width;
    asset->height      = map.height;
    asset->tile_width  = map.tile_width;
    asset->tile_height = map.tile_height;
    asset->cells       = (int *) malloc (sizeof (int) * (size_t) count);
    for (int i = 0; i < count; i++) asset->cells[i] = (int) map.tiles[i];
    tmx_free (&map);
    return asset;
}

// A --#tilemap "ground.vmap" WIDTH [HEIGHT]: a layer as tiled2vircon writes it,
// one little-endian 32-bit word per tile, row by row, and nothing else. The
// file does not say how wide the map is, so the hint does; a width or height
// of 0 is one the hint left out.
//
// tiled2vircon does not know Tiled's flip marks (bits 28-31 of a tile): it
// makes 0 of a tile with bit 31, and keeps the others in the number. Those are
// dropped here, as for a .tmx. A negative number is no such tile (another tool
// may write -1 for an empty place) and stays.
TilemapAsset *parse_tilemap_vmap (const char *filename, const char *name, int width, int height, int src_line)
{
    char *resolved = tilemap_path (filename, name, src_line);
    FILE *f        = fopen (resolved, "rb");
    long  size     = -1;
    if (f != NULL && fseek (f, 0, SEEK_END) == 0) size = ftell (f);
    if (size < 0 || fseek (f, 0, SEEK_SET) != 0) {
        compiler_error (ERR_SEMANTIC, src_line, "--#tilemap '%s': cannot read '%s'", name, resolved);
    }
    if (size == 0 || size % 4 != 0) {
        compiler_error (ERR_SEMANTIC, src_line,
            "--#tilemap '%s': '%s' is not a .vmap: it has %ld bytes, and a .vmap has 4 for each tile",
            name, filename, size);
    }
    if (size / 4 > 0x100000) {
        compiler_error (ERR_SEMANTIC, src_line,
            "--#tilemap '%s': '%s' has more than %d tiles", name, filename, 0x100000);
    }

    int count = (int) (size / 4);
    if (width == 0) {
        compiler_error (ERR_SEMANTIC, src_line,
            "--#tilemap '%s': a .vmap does not say how wide the map is; write its width in tiles after "
            "the path: --#tilemap %s \"%s\" WIDTH ('%s' has %d tiles)",
            name, name, filename, filename, count);
    }
    if (count % width != 0 || (height != 0 && count / width != height)) {
        char want[64];
        if (height != 0) snprintf (want, sizeof (want), "%d x %d", width, height);
        else             snprintf (want, sizeof (want), "rows of %d", width);
        compiler_error (ERR_SEMANTIC, src_line,
            "--#tilemap '%s': '%s' has %d tiles, not %s (tiled2vircon needs a map whose Tile Layer "
            "Format is CSV in Tiled's map properties)", name, filename, count, want);
    }

    unsigned char *raw   = (unsigned char *) malloc ((size_t) size);
    TilemapAsset  *asset = (TilemapAsset *) calloc (1, sizeof (TilemapAsset));
    int           *cells = (int *) malloc (sizeof (int) * (size_t) count);
    if (raw == NULL || asset == NULL || cells == NULL) {
        compiler_error (ERR_INTERNAL, src_line, "Out of memory reading '%s'", resolved);
    }
    if (fread (raw, 1, (size_t) size, f) != (size_t) size) {
        compiler_error (ERR_SEMANTIC, src_line, "--#tilemap '%s': cannot read '%s'", name, resolved);
    }
    fclose (f);
    free (resolved);

    int flipped = 0;
    for (int i = 0; i < count; i++) {
        const unsigned char *b = raw + 4 * (size_t) i;
        unsigned v = b[0] | (unsigned) b[1] << 8 | (unsigned) b[2] << 16 | (unsigned) b[3] << 24;
        if ((v & 0x80000000u) == 0 && (v & 0x70000000u) != 0) {
            v &= 0x0FFFFFFFu;
            flipped++;
        }
        cells[i] = (int) v;
    }
    free (raw);
    if (flipped > 0) {
        compiler_warning (ERR_SEMANTIC, src_line,
            "--#tilemap '%s': flip marks dropped; %d tiles", name, flipped);
    }

    asset->name     = strdup (name);
    asset->filename = strdup (filename);
    asset->width    = width;
    asset->height   = count / width;
    asset->cells    = cells;
    return asset;
}

TilemapAsset *parse_tilemap_csv (const char *filename, const char *name, int src_line)
{
    char *resolved = tilemap_path (filename, name, src_line);
    char *text = read_whole_file (resolved, NULL);
    free (resolved);

    TilemapAsset *asset = (TilemapAsset *) calloc (1, sizeof (TilemapAsset));
    asset->name     = strdup (name);
    asset->filename = strdup (filename);

    int  cell_cap   = 64;
    int *cells      = (int *) malloc (sizeof (int) * cell_cap);
    int  width      = -1;
    int  height     = 0;
    int  cell_count = 0;

    // Two SEPARATE save pointers -- plain strtok() keeps a single global
    // saved position, so splitting rows on "\n" and splitting a row's
    // values on "," cannot interleave safely with it: the inner scan
    // clobbers the outer scan's position, and every row after the first
    // silently disappears. strtok_r's caller-supplied save pointers keep
    // the two tokenizations fully independent.
    char *line_save  = NULL;
    char *value_save = NULL;

    char *line = strtok_r (text, "\n", &line_save);
    while (line != NULL) {
        // Trim a trailing \r (Windows-authored CSVs) and skip blank lines.
        size_t len = strlen (line);
        while (len > 0 && (line[len-1] == '\r' || line[len-1] == ' ')) line[--len] = '\0';
        if (len == 0) { line = strtok_r (NULL, "\n", &line_save); continue; }

        int row_count = 0;
        char *value = strtok_r (line, ",", &value_save);
        while (value != NULL) {
            if (cell_count >= cell_cap) {
                cell_cap *= 2;
                cells = (int *) realloc (cells, sizeof (int) * cell_cap);
            }
            cells[cell_count++] = atoi (value);
            row_count++;
            value = strtok_r (NULL, ",", &value_save);
        }

        if (width == -1) {
            width = row_count;
        } else if (row_count != width) {
            compiler_error (ERR_SEMANTIC, -1,
                "--#tilemap '%s': row %d has %d values, expected %d (from row 1) in '%s'",
                name, height + 1, row_count, width, filename);
        }
        height++;
        line = strtok_r (NULL, "\n", &line_save);
    }

    free (text);
    asset->width  = (width == -1) ? 0 : width;
    asset->height = height;
    asset->cells  = cells;
    return asset;
}

// ----------------------------------------------------------------------------
// Directive recognition
//
// Matches (after skipping leading spaces/tabs):
//   --#include "path"
//   --#include 'path'
// Trailing whitespace after the closing quote is tolerated; anything else
// trailing is tolerated too (treated as an end-of-line comment) so a stray
// "-- reason" note after the path doesn't break the match.
// Returns a malloc'd copy of the path on match, NULL otherwise.
// ----------------------------------------------------------------------------
static char *match_include_directive (const char *line)
{
    const char *p = line;
    while (*p == ' ' || *p == '\t') p++;

    const char *prefix = "--#include";
    size_t      plen   = strlen (prefix);
    if (strncmp (p, prefix, plen) != 0) {
        return NULL;
    }
    p += plen;

    if (*p != ' ' && *p != '\t') {
        return NULL; // e.g. "--#includes_foo" -- not our directive
    }
    while (*p == ' ' || *p == '\t') p++;

    char quote = *p;
    if (quote != '"' && quote != '\'') {
        return NULL;
    }
    p++;
    const char *start = p;
    while (*p != '\0' && *p != quote && *p != '\n' && *p != '\r') p++;
    if (*p != quote) {
        return NULL; // unterminated -- let it fall through and lex as-is
    }
    size_t len  = (size_t) (p - start);
    char  *path = (char *) malloc (len + 1);
    if (path == NULL) {
        compiler_error (ERR_INTERNAL, -1, "Out of memory in --#include preprocessor");
    }
    memcpy (path, start, len);
    path[len] = '\0';
    return path;
}

// ----------------------------------------------------------------------------
// Include search path
// ----------------------------------------------------------------------------

// Returns true when a file exists and can be opened for reading. Used only
// to probe --#include candidates; the winner is then opened for real by
// read_whole_file() inside expand_file().
static bool include_file_exists (const char *path)
{
    FILE *f = fopen (path, "rb");
    if (f == NULL) {
        return false;
    }
    fclose (f);
    return true;
}

// ----------------------------------------------------------------------------
// The compiler's own location (for the last-resort include candidates)
// ----------------------------------------------------------------------------

// argv[0], recorded by main() through include_set_program_name(). Only
// looked at when an include is found nowhere else, so the (cheap, but
// platform-specific) executable lookup below runs at most once and only on
// that path.
static const char *g_program_argv0 = NULL;

void include_set_program_name (const char *argv0)
{
    g_program_argv0 = argv0;
}

// Returns a malloc'd path to the running executable, or NULL when it can't
// be determined. The OS is asked first where it can say (Windows, macOS,
// Linux); elsewhere (the BSDs, Haiku, ...) argv[0] is used: as a path when
// it has a directory separator, otherwise looked up on PATH, as the shell
// did to start us.
static char *find_executable_path (const char *argv0)
{
    char buf[PATH_MAX];

#if defined(_WIN32)
    unsigned long n = GetModuleFileNameA (NULL, buf, (unsigned long) sizeof (buf));
    if (n > 0 && n < sizeof (buf)) {
        return strdup (buf);
    }
#elif defined(__APPLE__)
    uint32_t size = (uint32_t) sizeof (buf);
    if (_NSGetExecutablePath (buf, &size) == 0) {
        return canonicalize_path (buf);
    }
#elif defined(__linux__)
    ssize_t n = readlink ("/proc/self/exe", buf, sizeof (buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        return strdup (buf);
    }
#endif

    if (argv0 == NULL || argv0[0] == '\0') {
        return NULL;
    }
    if (last_separator (argv0) != NULL) {
        return canonicalize_path (argv0);
    }

    const char *path_env = getenv ("PATH");
    if (path_env == NULL || path_env[0] == '\0') {
        return NULL;
    }
    char *path_copy = strdup (path_env);
    char *save      = NULL;
    char *found     = NULL;
    for (char *entry = strtok_r (path_copy, V32LUA_PATH_LIST_SEP, &save);
         entry != NULL && found == NULL;
         entry = strtok_r (NULL, V32LUA_PATH_LIST_SEP, &save)) {
        char *candidate = join_path (entry, argv0);
        if (include_file_exists (candidate)) {
            found = canonicalize_path (candidate);
        }
        free (candidate);
    }
    free (path_copy);
    return found;
}

// The directories next to the compiler that can hold the --#include
// library, relative to the executable's directory:
//   include/v32lua                    -- Windows installs (v32tools/
//                                        v32lua.exe beside v32tools/include/
//                                        v32lua) and the release zips
//   ../Vircon32/v32tools/include/v32lua -- Unix installs under any prefix
//                                        (<prefix>/bin/v32lua)
static const char *const program_relative_include_dirs[] = {
    "include/v32lua",
    "../Vircon32/v32tools/include/v32lua",
};

// The executable's directory (malloc'd), computed once; NULL if unknown.
static const char *program_dir (void)
{
    static bool  looked = false;
    static char *dir    = NULL;
    if (!looked) {
        looked = true;
        char *exe = find_executable_path (g_program_argv0);
        if (exe != NULL) {
            dir = dir_of (exe);
            free (exe);
        }
    }
    return dir;
}

// Resolves one --#include target to an existing file.
//
// Search order (first hit wins):
//   1. The directory of the file containing the directive -- the original
//      behavior, kept first so includes nested inside includes keep
//      resolving relative to their own file no matter what else is on the
//      search path.
//   2. The compiler's current working directory ("the present directory").
//   3. Each entry of the V32LUA_INCLUDE environment variable, when set --
//      a colon-separated list (semicolon-separated on Windows), letting a
//      project point at its own library copy without installing anything.
//   4. The compile-time default V32LUA_INCLUDE_PATH (see inc/config.h),
//      where an installed v32lua standard-library port is expected to live.
//   5. The library directories next to the compiler executable (see
//      program_relative_include_dirs): what lets a release zip, unpacked
//      anywhere, or an install under a prefix other than the compiled-in
//      one, find its own library.
//
// An ABSOLUTE include path skips the search and is returned verbatim, so
// the preexisting behavior (and read_whole_file()'s own error message)
// is unchanged for it.
//
// Returns a malloc'd path. If no candidate exists, calls compiler_error()
// (which exits) naming every location searched -- falling back to only the
// first candidate would make a missing include look like a plain "file not
// found" with no hint that the search path exists at all.
static char *resolve_include_path (const char *base_dir, const char *inc_path,
                                   const char *referenced_from)
{
    // Candidate 1: next to the including file (or verbatim when absolute --
    // join_path() already returns absolute paths untouched).
    char *candidate = join_path (base_dir, inc_path);
    if (is_absolute_path (inc_path) || include_file_exists (candidate)) {
        return candidate;
    }
    free (candidate);

    // Candidate 2: the current working directory. A bare relative path
    // already means "relative to the CWD" to fopen(), so it can be probed
    // as-is; canonicalize_path() later normalizes it for dedup/cycle checks.
    if (include_file_exists (inc_path)) {
        return strdup (inc_path);
    }

    // Candidate 3: each entry of V32LUA_INCLUDE (colon-separated; ';' on
    // Windows, see V32LUA_PATH_LIST_SEP). strtok_r skips empty entries, so
    // a stray "::" or a trailing ':' is harmless.
    const char *env_paths = getenv (V32LUA_INCLUDE_ENV_VAR);
    if (env_paths != NULL && env_paths[0] != '\0') {
        char *env_copy = strdup (env_paths);
        char *save     = NULL;

        char *entry = strtok_r (env_copy, V32LUA_PATH_LIST_SEP, &save);
        while (entry != NULL) {
            candidate = join_path (entry, inc_path);
            if (include_file_exists (candidate)) {
                free (env_copy);
                return candidate;
            }
            free (candidate);
            entry = strtok_r (NULL, V32LUA_PATH_LIST_SEP, &save);
        }

        free (env_copy);
    }

    // Candidate 4: the compile-time default include directory.
    candidate = join_path (V32LUA_INCLUDE_PATH, inc_path);
    if (include_file_exists (candidate)) {
        return candidate;
    }
    free (candidate);

    // Candidate 5: the library directories next to the compiler.
    const char *exe_dir = program_dir ();
    if (exe_dir != NULL) {
        size_t count = sizeof (program_relative_include_dirs)
                     / sizeof (program_relative_include_dirs[0]);
        for (size_t i = 0; i < count; i++) {
            char *lib_dir = join_path (exe_dir, program_relative_include_dirs[i]);
            candidate = join_path (lib_dir, inc_path);
            free (lib_dir);
            if (include_file_exists (candidate)) {
                return candidate;
            }
            free (candidate);
        }
    }

    compiler_error (ERR_INTERNAL, -1,
        "--#include: could not find '%s' (referenced from '%s'). Searched: "
        "the including file's directory, the current directory, the "
        V32LUA_INCLUDE_ENV_VAR " environment variable, \""
        V32LUA_INCLUDE_PATH "\" and the library directories next to the "
        "compiler (in '%s')",
        inc_path,
        (referenced_from != NULL) ? referenced_from : "the main program",
        (exe_dir != NULL) ? exe_dir : "an unknown directory");

    return NULL;    // unreachable -- compiler_error() exits
}

// ----------------------------------------------------------------------------
// Core recursive expansion
// ----------------------------------------------------------------------------
static void expand_file (const char *path, const char *referenced_from, int is_included,
                          StrBuf *out, LineMapBuilder *lm, int *combined_line,
                          IncludeStackNode **stack, DoneListNode **done)
{
    char *resolved = canonicalize_path (path);

    for (IncludeStackNode *s = *stack; s != NULL; s = s->next) {
        if (strcmp (s->resolved_path, resolved) == 0) {
            compiler_error (ERR_INTERNAL, -1,
                "Circular --#include: '%s' includes itself, directly or indirectly", path);
        }
    }

    if (is_included) {
        for (DoneListNode *d = *done; d != NULL; d = d->next) {
            if (strcmp (d->resolved_path, resolved) == 0) {
                // Already spliced in once elsewhere -- include-once by
                // default. Silently skip; this is the common "shared
                // helper file pulled in from two places" case.
                free (resolved);
                return;
            }
        }
    }

    char *text = read_whole_file (path, referenced_from);

    IncludeStackNode frame = { resolved, *stack };
    *stack = &frame;

    if (is_included) {
        DoneListNode *dn = (DoneListNode *) malloc (sizeof (DoneListNode));
        dn->resolved_path = strdup (resolved);
        dn->next          = *done;
        *done             = dn;

        // NO do/end wrapper. An included file's body must land at the
        // chunk's genuine top level, exactly as if its text had been
        // pasted into the including file by hand.
        //
        // Wrapping it was actively harmful: prepass_walk() walks a
        // NODE_DO_BLOCK body with is_chunk_top_level = 0, so a top-level
        // `local` inside the wrapper never gets promoted to a global. It
        // instead gets a stack slot in __global_scope_initialization's
        // frame -- which RETs long before init()/game_loop() run -- while
        // every function that reads that name resolves it through
        // get_variable_access_string() -> register_global(), i.e. a RAM
        // word nothing ever writes. Same root cause as the ORB_W/ORB_H
        // bug (bug-toplevel-local-ram-allocation.md), different route.

    }

    char *base_dir = dir_of (path);

    int source_line         = 1;
    int run_start_combined  = *combined_line + 1;
    int run_start_source    = source_line;

    const char *p = text;
    while (*p != '\0') {
        const char *line_start = p;
        while (*p != '\0' && *p != '\n') p++;
        int has_newline = (*p == '\n');
        const char *line_end = p; // exclusive, before '\n'
        if (has_newline) p++;     // consume '\n' for next iteration

        size_t raw_len = (size_t) (line_end - line_start);
        char  *line    = (char *) malloc (raw_len + 1);
        memcpy (line, line_start, raw_len);
        line[raw_len] = '\0';

        char *inc_path = match_include_directive (line);
        if (inc_path != NULL) {
            // Close off the run of plain lines emitted so far from this file.
            lmb_push (lm, run_start_combined, *combined_line, path, run_start_source);

            char *child_path = resolve_include_path (base_dir, inc_path, path);
            expand_file (child_path, path, /*is_included=*/1, out, lm, combined_line, stack, done);
            free (child_path);
            free (inc_path);

            source_line++;
            run_start_combined = *combined_line + 1;
            run_start_source   = source_line;
        } else {
            sb_append_n (out, line, raw_len);
            sb_append_str (out, "\n");
            (*combined_line)++;
            source_line++;
        }

        free (line);
    }

    lmb_push (lm, run_start_combined, *combined_line, path, run_start_source);
    free (base_dir);
    free (text);

    *stack = frame.next;
    free (resolved);
}

char *expand_includes (const char *entry_path, LineMapEntry **out_map, int *out_map_count)
{
    StrBuf out;
    sb_init (&out);
    LineMapBuilder lm;
    lmb_init (&lm);

    int               combined_line = 0;
    IncludeStackNode *stack         = NULL;
    DoneListNode     *done          = NULL;

    expand_file (entry_path, NULL, /*is_included=*/0, &out, &lm, &combined_line, &stack, &done);

    while (done != NULL) {
        DoneListNode *next = done->next;
        free (done->resolved_path);
        free (done);
        done = next;
    }

    *out_map       = lm.entries;
    *out_map_count = lm.count;
    return out.buf;
}

void free_line_map (LineMapEntry *map, int count)
{
    if (map == NULL) return;
    for (int i = 0; i < count; i++) {
        free (map[i].source_file);
    }
    free (map);
}

void resolve_source_location (const LineMapEntry *map, int map_count,
                               int combined_line, const char *fallback_file,
                               const char **out_file, int *out_line)
{
    if (map == NULL || map_count == 0) {
        *out_file = fallback_file;
        *out_line = combined_line;
        return;
    }

    for (int i = 0; i < map_count; i++) {
        if (combined_line >= map[i].combined_start_line &&
            combined_line <= map[i].combined_end_line) {
            *out_file = map[i].source_file;
            *out_line = map[i].source_start_line + (combined_line - map[i].combined_start_line);
            return;
        }
    }

    // Landed on a synthetic line (a "do"/"end" wrapper, or an --#include
    // directive line itself, neither of which appears in the map). Fall
    // back to the closest preceding run so the error still points somewhere
    // useful instead of an unmapped combined-buffer line number.
    const LineMapEntry *best = NULL;
    for (int i = 0; i < map_count; i++) {
        if (map[i].combined_end_line < combined_line) {
            if (best == NULL || map[i].combined_end_line > best->combined_end_line) {
                best = &map[i];
            }
        }
    }
    if (best != NULL) {
        *out_file = best->source_file;
        *out_line = best->source_start_line + (best->combined_end_line - best->combined_start_line);
    } else {
        *out_file = fallback_file;
        *out_line = combined_line;
    }
}

void compiler_error (ErrorType type, int line_num, const char* format, ...)
{
    // 1. Print the Error Type Prefix
    fprintf (stderr, "\n");
    switch (type)
    {
        case ERR_LEXICAL:
            fprintf (stderr, "[Lexical Error]");
            break;

        case ERR_SYNTAX:
            fprintf (stderr, "[Syntax Error]");
            break;

        case ERR_SEMANTIC:
            fprintf (stderr, "[Semantic Error]");
            break;

        case ERR_INTERNAL:
            fprintf (stderr, "[Internal Compiler Error]");
            break;

        default:
            fprintf (stderr, "[Unknown Error]");
            break;
    }

    // When --#include has been used, line_num is a position in the
    // combined buffer that actually became yyin -- translate it back to
    // the original source file/line for display. For a plain single-file
    // compile g_line_map_count is 0 and this is a no-op: disp_file always
    // equals g_lua_filename, so the message is byte-identical to before.
    const char *disp_file = g_lua_filename;
    int         disp_line = line_num;
    if (line_num > 0 && g_line_map_count > 0)
    {
        resolve_source_location (g_line_map, g_line_map_count, line_num,
                                  g_lua_filename, &disp_file, &disp_line);
    }
    
    if (line_num >  0)
    {
        if (disp_file != NULL && g_lua_filename != NULL && strcmp (disp_file, g_lua_filename) != 0)
        {
            fprintf (stderr, " in %s on line %d: ", disp_file, disp_line);
        }
        else
        {
            fprintf (stderr, " on line %d: ", disp_line);
        }
    }
    else
    {
        fprintf (stderr, ": ");
    }

    // 2. Format and print the custom message
    va_list args;
    va_start (args, format);
    vfprintf (stderr, format, args);
    va_end (args);
    fprintf (stderr, "\n");

    // 3. Highlight the line of code (if we have a valid line number and file).
    // yyin holds whatever was actually parsed -- the combined buffer when
    // --#include was used -- so this still seeks by the raw line_num; only
    // the printed line-number label uses the translated disp_line.
    if (line_num > 0 && yyin != NULL)
    {
        rewind (yyin);
        char  line_buffer[1024];
        int   current_line    = 1;
        while (fgets(line_buffer, sizeof(line_buffer), yyin))
        {
            if (current_line == line_num)
            {
                fprintf (stderr, "      |\n");
                fprintf (stderr, " %4d | %s", disp_line, line_buffer);
                if (strchr(line_buffer, '\n') == NULL)
                {
                    fprintf (stderr, "\n");
                }
                fprintf (stderr, "      |\n\n");
                break;
            }
            current_line++;
        }
    }

    // 4. Halt compilation
    exit (1);
}

// Set by -w: suppresses every compiler_warning().
bool g_suppress_warnings = false;

void compiler_warning (ErrorType type, int line_num, const char* format, ...)
{
    if (g_suppress_warnings) return;

    // 1. Print the Error Type Prefix
    fprintf (stderr, "\n");
    switch (type)
    {
        case ERR_LEXICAL:
            fprintf (stderr, "[Lexical Warning]");
            break;

        case ERR_SYNTAX:
            fprintf (stderr, "[Syntax Warning]");
            break;

        case ERR_SEMANTIC:
            fprintf (stderr, "[Semantic Warning]");
            break;

        case ERR_INTERNAL:
            fprintf (stderr, "[Internal Compiler Warning]");
            break;

        default:
            fprintf (stderr, "[Unknown Warning]");
            break;
    }

    // See compiler_error() above for why this translation is a no-op
    // (disp_file == g_lua_filename) unless --#include was used.
    const char *disp_file = g_lua_filename;
    int         disp_line = line_num;
    if (line_num > 0 && g_line_map_count > 0)
    {
        resolve_source_location (g_line_map, g_line_map_count, line_num,
                                  g_lua_filename, &disp_file, &disp_line);
    }

    if (line_num >  0)
    {
        if (disp_file != NULL && g_lua_filename != NULL && strcmp (disp_file, g_lua_filename) != 0)
        {
            fprintf (stderr, " in %s on line %d: ", disp_file, disp_line);
        }
        else
        {
            fprintf (stderr, " on line %d: ", disp_line);
        }
    }
    else
    {
        fprintf (stderr, ": ");
    }
    
    // 2. Format and print the custom message
    va_list args;
    va_start (args, format);
    vfprintf (stderr, format, args);
    va_end (args);
    fprintf (stderr, "\n");

    // 3. Highlight the line of code (if we have a valid line number and file).
    // yyin holds whatever was actually parsed -- the combined buffer when
    // --#include was used -- so this still seeks by the raw line_num; only
    // the printed line-number label uses the translated disp_line.
    if (line_num > 0 && yyin != NULL)
    {
        // A warning raised while the parser is still reading yyin (a malformed
        // --# hint, ...) must leave the read position where it was: the
        // lexer carries on from there. (Unlike an error, a warning returns.)
        long saved_pos = ftell (yyin);
        rewind (yyin);
        char  line_buffer[1024];
        int   current_line    = 1;
        while (fgets(line_buffer, sizeof(line_buffer), yyin))
        {
            if (current_line == line_num)
            {
                fprintf (stderr, "      |\n");
                fprintf (stderr, " %4d | %s", disp_line, line_buffer);
                if (strchr(line_buffer, '\n') == NULL)
                {
                    fprintf (stderr, "\n");
                }
                fprintf (stderr, "      |\n\n");
                break;
            }
            current_line++;
        }
        if (saved_pos >= 0) fseek (yyin, saved_pos, SEEK_SET);
    }
}

// Helper function to look up return count
int get_builtin_return_count(const char *func_name) {
    // mouse() 7, mouse.delta()/position() 2 -- unless the program has its own mouse
    int mouse_values = v32mouse_call_values (func_name);
    if (mouse_values > 0) return mouse_values;
    for (int i = 0; builtin_return_counts[i].name != NULL; i++) {
        if (strcmp(func_name, builtin_return_counts[i].name) == 0) {
            return builtin_return_counts[i].return_count;
        }
    }
    return 1;  // Default to single return value
}

// Derives a fallback cart title from the input filename: strips any
// directory path (handles both '/' and '\' separators defensively,
// since command-line invocation could come from either) and strips a
// trailing ".lua" extension if present. Returns a pointer into a static
// buffer -- caller should copy out before calling this again.
char *derive_cart_title_from_filename(const char *path)
{
    const char *base = strrchr(path, '/');
    const char *base_bs = strrchr(path, '\\');
    if (base_bs != NULL && (base == NULL || base_bs > base)) {
        base = base_bs;
    }
    base = (base != NULL) ? base + 1 : path;

    static char title_buf[256];
    strncpy(title_buf, base, sizeof(title_buf) - 1);
    title_buf[sizeof(title_buf) - 1] = '\0';

    char *dot = strrchr(title_buf, '.');
    if (dot != NULL && (strcmp(dot, ".lua") == 0 || strcmp(dot, ".p8") == 0 ||
                        strcmp(dot, ".tic") == 0)) {
        *dot = '\0';
    }
    return title_buf;
}

