#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#if defined(_WIN32)
#include <direct.h>          // _mkdir (Windows, MinGW / MSYS2)
#define V32_MKDIR(p) _mkdir (p)
#else
#define V32_MKDIR(p) mkdir ((p), 0777)
#endif
#include "pathutil.h"

// The last '/' or '\' in `path`, or NULL.
static const char *last_separator (const char *path)
{
    const char *fwd  = strrchr (path, '/');
    const char *back = strrchr (path, '\\');
    if (fwd == NULL)  return back;
    if (back == NULL) return fwd;
    return (back > fwd) ? back : fwd;
}

char *replace_extension (const char *path, const char *new_ext)
{
    const char *dot       = strrchr (path, '.');
    const char *slash     = last_separator (path);
    size_t      base_len  = (dot != NULL && (slash == NULL || dot > slash))
                          ? (size_t) (dot - path)
                          : strlen (path);
    size_t      ext_len   = strlen (new_ext);
    char       *result    = malloc (base_len + ext_len + 1);

    if (result == NULL) { fprintf (stderr, "Compiler Error: out of memory\n"); exit (2); }
    memcpy (result,            path,    base_len);
    memcpy (result + base_len, new_ext, ext_len);
    result[base_len + ext_len] = '\0';
    return result;
}

const char *path_basename (const char *path)
{
    const char *slash = last_separator (path);
    return (slash != NULL) ? slash + 1 : path;
}

char *path_dirname (const char *path)
{
    const char *slash = last_separator (path);

    if (slash == NULL)  return strdup (".");
    if (slash == path)  return strdup ("/");     // "/foo" -> "/"

    size_t len    = (size_t) (slash - path);
    char  *result = malloc (len + 1);
    if (result == NULL) { fprintf (stderr, "Compiler Error: out of memory\n"); exit (2); }
    memcpy (result, path, len);
    result[len] = '\0';
    return result;
}

// Splits `path` (made absolute against the current directory when it is
// relative) into normalized components. "." is dropped and ".." pops the
// previous component. Returns the count; the caller frees each part.
static int split_normalized (const char *path, char **parts, int max_parts)
{
    char    cwd[4096];
    size_t  cap    = strlen (path) + sizeof (cwd) + 2;
    char   *full   = malloc (cap);
    int     is_abs = (path[0] == '/' || path[0] == '\\' ||
                      (path[0] != '\0' && path[1] == ':'));
    int     count  = 0;

    if (full == NULL) { fprintf (stderr, "Compiler Error: out of memory\n"); exit (2); }
    full[0] = '\0';
    if (!is_abs && getcwd (cwd, sizeof (cwd)) != NULL)
    {
        strcat (full, cwd);
        strcat (full, "/");
    }
    strcat (full, path);

    for (char *tok = full; *tok != '\0'; )
    {
        char *end = tok;
        while (*end != '\0' && *end != '/' && *end != '\\') end++;
        char saved = *end;
        *end = '\0';

        if (tok[0] == '\0' || strcmp (tok, ".") == 0)
        {
            // skip
        }
        else if (strcmp (tok, "..") == 0)
        {
            if (count > 0) free (parts[--count]);
        }
        else if (count < max_parts)
        {
            parts[count++] = strdup (tok);
        }

        if (saved == '\0') break;
        tok = end + 1;
    }
    free (full);
    return count;
}

char *path_relative_to (const char *from_dir, const char *target)
{
    enum { MAXP = 256 };
    char *from_parts[MAXP], *to_parts[MAXP];
    int   nf     = split_normalized (from_dir, from_parts, MAXP);
    int   nt     = split_normalized (target,   to_parts,   MAXP);
    int   common = 0;

    while (common < nf && common < nt - 1 &&
           strcmp (from_parts[common], to_parts[common]) == 0)
    {
        common++;
    }

    size_t cap = 4;
    for (int i = common; i < nt; i++) cap += strlen (to_parts[i]) + 1;
    cap += (size_t) (nf - common) * 3;

    char *result = malloc (cap);
    if (result == NULL) { fprintf (stderr, "Compiler Error: out of memory\n"); exit (2); }
    result[0] = '\0';
    for (int i = common; i < nf; i++) strcat (result, "../");
    for (int i = common; i < nt; i++)
    {
        strcat (result, to_parts[i]);
        if (i + 1 < nt) strcat (result, "/");
    }
    for (int i = 0; i < nf; i++) free (from_parts[i]);
    for (int i = 0; i < nt; i++) free (to_parts[i]);
    return result;
}

char *path_absolute (const char *path)
{
    enum { MAXP = 256 };
    char   *parts[MAXP];
    int     n       = split_normalized (path, parts, MAXP);
    size_t  cap     = 2;
    // A Windows drive ("C:") may come from the path itself or from the
    // current directory prepended to a relative path, so test the first
    // normalized component rather than the input.
    int     drive   = (n > 0 && strlen (parts[0]) == 2 && parts[0][1] == ':' &&
                       ((parts[0][0] >= 'A' && parts[0][0] <= 'Z') ||
                        (parts[0][0] >= 'a' && parts[0][0] <= 'z')));

    for (int i = 0; i < n; i++) cap += strlen (parts[i]) + 1;

    char *result = malloc (cap);
    if (result == NULL) { fprintf (stderr, "Compiler Error: out of memory\n"); exit (2); }
    result[0] = '\0';
    if (n == 0) strcpy (result, "/");
    for (int i = 0; i < n; i++)
    {
        // "C:" at the front of a Windows path stays without a leading '/'.
        if (!(i == 0 && drive)) strcat (result, "/");
        strcat (result, parts[i]);
        free (parts[i]);
    }
    return result;
}

char *path_project_dir (const char *source_filename, const char *output_filename)
{
    char *src_dir = path_dirname (source_filename);
    char *out_dir = path_dirname (output_filename);
    char *abs_src = path_absolute (src_dir);
    char *abs_out = path_absolute (out_dir);
    char *project = abs_src;

    if (strcmp (path_basename (abs_src), "src") == 0 && strcmp (abs_src, abs_out) != 0)
    {
        char *up_src = path_dirname (abs_src);
        char *up_out = path_dirname (abs_out);
        if (strcmp (up_src, up_out) == 0) { project = up_src; up_src = NULL; free (abs_src); abs_src = NULL; }
        free (up_src);
        free (up_out);
    }

    // As a directory relative to the current one: take the path of a file in it.
    size_t cap  = strlen (project) + 3;
    char  *file = malloc (cap);
    if (file == NULL) { fprintf (stderr, "Compiler Error: out of memory\n"); exit (2); }
    snprintf (file, cap, "%s/x", project);
    char *rel = path_relative_to (".", file);
    char *dir = path_dirname (rel);

    if (project == abs_src) abs_src = NULL;
    free (rel); free (file); free (project);
    free (abs_src); free (src_dir); free (out_dir); free (abs_out);
    return dir;
}

int path_is_absolute (const char *path)
{
    return path[0] == '/' || path[0] == '\\' ||
           (path[0] != '\0' && path[1] == ':');
}

char *path_beside (const char *source_filename, const char *rel_path)
{
    if (source_filename == NULL || path_is_absolute (rel_path)) return strdup (rel_path);

    char *dir = path_dirname (source_filename);
    if (strcmp (dir, ".") == 0) { free (dir); return strdup (rel_path); }

    size_t cap    = strlen (dir) + strlen (rel_path) + 2;
    char  *result = malloc (cap);
    if (result == NULL) { fprintf (stderr, "Compiler Error: out of memory\n"); exit (2); }
    // "/" + "x" must not become "//x"
    snprintf (result, cap, "%s%s%s", dir,
              (dir[strlen (dir) - 1] == '/' || dir[strlen (dir) - 1] == '\\') ? "" : "/",
              rel_path);
    free (dir);
    return result;
}

int path_make_parent_dirs (const char *file_path)
{
    char *copy = strdup (file_path);
    if (copy == NULL) return -1;

    // Skip a leading root ("/", "C:/") -- those exist or cannot be made.
    char *p = copy;
    if (p[0] != '\0' && p[1] == ':') p += 2;
    while (*p == '/' || *p == '\\') p++;

    int rc = 0;
    for (; *p != '\0'; p++)
    {
        if (*p != '/' && *p != '\\') continue;
        char saved = *p;
        *p = '\0';
        if (copy[0] != '\0' && V32_MKDIR (copy) != 0 && errno != EEXIST)
        {
            struct stat st;
            if (stat (copy, &st) != 0 || !S_ISDIR (st.st_mode)) { rc = -1; *p = saved; break; }
        }
        *p = saved;
    }
    free (copy);
    return rc;
}
