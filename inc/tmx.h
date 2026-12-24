// tmx.h: one layer of a Tiled map (.tmx) as the tile numbers that tiled2vircon makes of it. The same two files are in every v32tool that
// reads .tmx: v32as, v32cc, v32lua, MEDIAtoVIRCON. Change them together.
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
#endif
