#ifndef __V32LUA_PATHUTIL_H
#define __V32LUA_PATHUTIL_H

// Small file-name helpers used to work out the paths written into the
// cartridge XML (see emit_cart_xml in emit.c). '/' and '\' both separate
// path components.

// Malloc'd copy of `path` with its extension (everything after the last '.',
// provided that dot comes after the last separator) replaced by `new_ext`,
// or `new_ext` appended when there is none. `new_ext` includes its leading
// dot (".xml", ".vbin", ...). "obj/game.asm" + ".xml" -> "obj/game.xml".
// Caller frees.
char       *replace_extension (const char *path, const char *new_ext);

// Pointer to the final component of `path` (not a copy).
const char *path_basename     (const char *path);

// Malloc'd directory part of `path`, without a trailing separator; "." when
// there is none. Caller frees.
char       *path_dirname      (const char *path);

// Malloc'd path of `target` relative to the directory `from_dir` (both are
// resolved against the current directory first, "." and ".." are folded
// lexically; symlinks are not consulted), written with '/' separators.
// "obj" + "obj/game.vbin" -> "game.vbin"; "src" + "obj/game.vbin" ->
// "../obj/game.vbin". Caller frees.
char       *path_relative_to  (const char *from_dir, const char *target);

// Malloc'd absolute, normalized form of `path` (resolved against the current
// directory, "." and ".." folded, '/' separators). Caller frees.
char       *path_absolute     (const char *path);

// The project folder for a build of `source_filename` into `output_filename`:
// the source file's folder -- or, when that folder is named "src" and the
// output goes to a sibling of it (src/ and obj/ side by side), its parent.
// Malloc'd, relative to the current directory ("." for it). Where the build
// scripts go, and (--xml-preserve-paths) the cartridge XML.
char       *path_project_dir  (const char *source_filename, const char *output_filename);


// True for "/x", "\\x" and "C:x" style paths.
int         path_is_absolute  (const char *path);

// Malloc'd path of `rel_path` taken relative to the directory of
// `source_filename` (the way texture and sound hint paths are read): an
// absolute `rel_path`, or a source file in the current directory, gives
// `rel_path` unchanged. Caller frees.
char       *path_beside       (const char *source_filename, const char *rel_path);

// Creates every missing directory above the file `file_path` ("obj/x/game.asm"
// makes obj and obj/x). 0 when they all exist afterwards (or there are none),
// -1 when one could not be created (errno is left set).
int         path_make_parent_dirs (const char *file_path);

#endif
