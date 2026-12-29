// tmx.h: one layer of a Tiled map (.tmx) as the tile numbers that tiled2vircon makes of it. The same two files are in every v32tool that
// reads .tmx: v32as, v32cc, v32c++, v32csharp, v32lua, V32BASIC, MEDIAtoVIRCON. Change them together.
// Also the .vmap files that tiled2vircon and MEDIAtoVIRCON write: one layer, one 32-bit word for each tile, and no size.
#ifndef TMX_H
#define TMX_H
#include <stddef.h>

typedef struct {
    int width, height;              // in tiles
    int tile_width, tile_height;    // in pixels
    int first;                      // the map's first tile id (firstgid): it became 0, and so did "no tile"
    int flipped;                    // how many tiles are flipped or turned in Tiled: their marks are dropped
    char *name;                     // the layer's
    unsigned *tiles;                // width * height numbers, row by row
} TmxLayer;

// The layer called `layer` of the map in `path`, or its first one if `layer` is NULL. 0, or -1 with what is wrong in `error`.
int tmx_read(const char *path, const char *layer, TmxLayer *out, char *error, size_t size);
// The same, by number: 0 is the first layer. -1 with an empty `error` when there is no such layer.
int tmx_read_index(const char *path, int index, TmxLayer *out, char *error, size_t size);
void tmx_free(TmxLayer *l);

// Does the file name end in .vmap, in any letter case?
int vmap_named(const char *path);
// The size after a .vmap's name in a source file, "WIDTH [HEIGHT]" in tiles: a number that is not there is 0. Returns where it ends (blanks
// skipped), or NULL if a number is no whole number from 1 to 1048576.
const char *vmap_size(const char *text, int *width, int *height);
// The .vmap in `path`, `width` tiles wide; a height that is not 0 is checked. 0, or -1 with what is wrong in `error` (a width of 0 is: the file
// does not say it). `name` is "", `first`, `tile_width` and `tile_height` are 0. A number below 0 stays as it is: cast the tiles to int.
int vmap_read(const char *path, int width, int height, TmxLayer *out, char *error, size_t size);
#endif
