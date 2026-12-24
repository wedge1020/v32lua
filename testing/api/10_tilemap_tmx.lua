--#title "[v32lua] tilemap from a Tiled .tmx"
--#tilemap GROUND "tilemap_level.tmx"
--#tilemap WALLS  "tilemap_level.tmx" "the walls"   -- base64+zlib, one tile flipped
--#tilemap CSVMAP "tilemap_basic.map"

--@ A layer of a Tiled map as a tilemap: numbers are those of tiled2vircon
--@ (gid - first gid; an empty place and tile 0 are both 0), flip marks
--@ dropped. NAME_WIDTH / NAME_HEIGHT (.csv too), NAME_TILE_WIDTH /
--@ NAME_TILE_HEIGHT (.tmx only). A name the program declares stays its own.

CSVMAP_HEIGHT = 77
early = GROUND_WIDTH * 100 + GROUND_HEIGHT

function main()
    number_width    = GROUND_WIDTH                  -- 4
    number_height   = WALLS_HEIGHT                  -- 3
    number_tilew    = GROUND_TILE_WIDTH             -- 8
    number_tileh    = WALLS_TILE_HEIGHT             -- 16
    number_early    = early                         -- 403
    number_csvw     = CSVMAP_WIDTH                  -- 3
    number_own      = CSVMAP_HEIGHT                 -- 77, the program's
    boolean_notile  = CSVMAP_TILE_WIDTH == nil

    number_first    = tilemap.get(GROUND, 0, 0)     -- gid 1 -> 0
    number_empty    = tilemap.get(GROUND, 1, 1)     -- gid 0 -> 0
    number_last     = tilemap.get(GROUND, 3, 2)     -- gid 12 -> 11
    number_wall     = tilemap.get(WALLS, 2, 1)      -- gid 6 -> 5
    number_flipped  = tilemap.get(WALLS, 0, 2)      -- gid 3 flipped -> 2
    boolean_outside = tilemap.get(GROUND, GROUND_WIDTH, 0) == nil

    local sum = 0
    for y = 0, GROUND_HEIGHT - 1 do
        for x = 0, GROUND_WIDTH - 1 do
            sum = sum + tilemap.get(GROUND, x, y)
        end
    end
    number_sum      = sum                           -- 61

    tilemap.set(GROUND, 3, 2, 99)
    number_set      = tilemap.get(GROUND, 3, 2)     -- 99
    number_other    = tilemap.get(WALLS, 3, 2)      -- 0: its own data
end

--[[
=== EXPECTED OUTPUT ===
number_width: 4.0000
number_height: 3.0000
number_tilew: 8.0000
number_tileh: 16.0000
number_early: 403.0000
number_csvw: 3.0000
number_own: 77.0000
boolean_notile: true
number_first: 0.0000
number_empty: 0.0000
number_last: 11.0000
number_wall: 5.0000
number_flipped: 2.0000
boolean_outside: true
number_sum: 61.0000
number_set: 99.0000
number_other: 0.0000
]]
