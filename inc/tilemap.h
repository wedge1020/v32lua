#ifndef __TILEMAP_H
#define __TILEMAP_H

typedef struct tilemap_asset TilemapAsset;
struct tilemap_asset
{
    char         *name;
    char         *filename;
    int           width;
    int           height;
    int          *cells;        // width*height ints, row-major
    int           tile_width;   // in pixels; 0: not known (.csv, .vmap)
    int           tile_height;
    unsigned      constants;    // which NAME_WIDTH, ... globals are ours to set
    TilemapAsset *next;
};

extern TilemapAsset *tilemaps_head;
extern TilemapAsset *tilemaps_tail;

void          emit_tilemap_rom_data               (FILE       *);
TilemapAsset *tilemap_resolve_name                (ASTNode *);
void          tilemap_register_constants          (void);
void          tilemap_emit_constants              (void);
bool          emit_vircon32_tilemap_get_intrinsic (ASTNode *, int);
bool          emit_vircon32_tilemap_set_intrinsic (ASTNode *, int);

#endif
