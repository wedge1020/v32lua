--#title "[v32lua] tilemap from a .vmap of tiled2vircon"
--#tilemap GROUND "tilemap_level.vmap" 4        -- `tiled2vircon tilemap_level.tmx`, its layer "ground"
--#tilemap SAME   "tilemap_level.vmap" 4 3
--#tilemap TILED  "tilemap_level.tmx"
--#tilemap FLIPS  "tilemap_flips.vmap" 6        -- gids 0, 1, 6, and 6 flipped in x, in y, on the diagonal

--@ A .vmap is one 32-bit word per tile and no size: the hint gives the width
--@ (and the height, checked, if you like). The numbers are those of the .tmx.
--@ tiled2vircon makes 0 of a tile flipped in x; the marks of the others are
--@ dropped. NAME_WIDTH / NAME_HEIGHT are there, NAME_TILE_WIDTH is not.

function main()
    number_width    = GROUND_WIDTH                  -- 4
    number_height   = GROUND_HEIGHT                 -- 3, worked out
    number_height2  = SAME_HEIGHT                   -- 3, given
    boolean_notile  = GROUND_TILE_WIDTH == nil

    number_last     = tilemap.get(GROUND, 3, 2)     -- gid 12 -> 11
    boolean_outside = tilemap.get(GROUND, GROUND_WIDTH, 0) == nil

    local differ = 0
    local sum = 0
    for y = 0, GROUND_HEIGHT - 1 do
        for x = 0, GROUND_WIDTH - 1 do
            local v = tilemap.get(GROUND, x, y)
            sum = sum + v
            if v ~= tilemap.get(TILED, x, y) then differ = differ + 1 end
            if v ~= tilemap.get(SAME, x, y) then differ = differ + 1 end
        end
    end
    number_sum      = sum                           -- 61
    number_differ   = differ                        -- 0

    number_plain    = tilemap.get(FLIPS, 2, 0)      -- 5
    number_flipx    = tilemap.get(FLIPS, 3, 0)      -- 0: lost in tiled2vircon
    number_flipy    = tilemap.get(FLIPS, 4, 0)      -- 5
    number_flipd    = tilemap.get(FLIPS, 5, 0)      -- 5

    tilemap.set(GROUND, 3, 2, 99)
    number_set      = tilemap.get(GROUND, 3, 2)     -- 99
    number_other    = tilemap.get(SAME, 3, 2)       -- 11: its own data
end

--[[
=== EXPECTED OUTPUT ===
number_width: 4.0000
number_height: 3.0000
number_height2: 3.0000
boolean_notile: true
number_last: 11.0000
boolean_outside: true
number_sum: 61.0000
number_differ: 0.0000
number_plain: 5.0000
number_flipx: 0.0000
number_flipy: 5.0000
number_flipd: 5.0000
number_set: 99.0000
number_other: 11.0000
]]
