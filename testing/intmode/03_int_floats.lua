--#int
-- integer mode: float values where they are asked for
function main()
    local f = float(7) / 2               -- a float local: 3.5
    number_ftrunc  = f                   -- stored into a global: truncated to 3
    number_fround  = math.floor(f + 0.5) -- 4
    local g = 2.75                       -- a float literal makes a float local
    number_gmul    = g * 4               -- 11
    number_int     = int(-2.9)           -- truncation: -2
    number_floor   = math.floor(-2.5)    -- floor of a float: -3
    number_ceil    = math.ceil(2.1)      -- 3
    number_sqrt    = math.sqrt(2) * 1000 -- 1414
    number_sin     = math.sin(math.pi / 6) * 1000 + 0.5 -- 500
    number_asint   = asint(1.0)          -- the float's bits: 0x3F800000
    number_asfloat = asfloat(0x40400000) * 10 -- 3.0 * 10
    local fs = 0.0
    for i = 1, 4 do fs = fs + 0.25 end
    number_facc    = fs * 100            -- 100
    local n = 0
    for x = 0.0, 1.0, 0.25 do n = n + 1 end
    number_floop   = n                   -- 5
    boolean_fcmp   = float(1) / 3 < 0.34
    boolean_mixeq  = float(3) == 3
    number_fstr    = (tostring(float(5) / 2) == "2.5") and 1 or 0
    number_tonum   = tonumber("1.5")     -- truncated: 1
    local h = float(10)
    h = h / 4
    number_hdiv    = h * 2               -- 5
    number_idiv    = 10 / 4              -- integer division: 2
    -- string.format: a float argument of %f / %e / %g / %s keeps its fraction
    local third = float(1) / 3
    number_fmt1    = (string.format("%.2f", third) == "0.33") and 1 or 0
    number_fmt2    = (string.format("%.2f", 5) == "5.00") and 1 or 0
    number_fmt3    = (string.format("%d", third) == "0") and 1 or 0
    number_fmt4    = (string.format("%g", float(2.5)) == "2.5") and 1 or 0
    number_fmt5    = (string.format("%5.1f|%s|%-6.2f|", float(7) / 2, third, -1.5) == "  3.5|0.333333|-1.50 |") and 1 or 0
    number_fmt6    = (string.format("%f %d%%", math.sqrt(2), 7) == "1.414214 7%") and 1 or 0
    number_tostr   = (("v=" .. third) == "v=0.333333") and 1 or 0
end
--[[
=== EXPECTED OUTPUT ===
number_ftrunc: 3
number_fround: 4
number_gmul: 11
number_int: -2
number_floor: -3
number_ceil: 3
number_sqrt: 1414
number_sin: 500
number_asint: 1065353216
number_asfloat: 30
number_facc: 100
number_floop: 5
boolean_fcmp: true
boolean_mixeq: true
number_fstr: 1
number_tonum: 1
number_hdiv: 5
number_idiv: 2
number_fmt1: 1
number_fmt2: 1
number_fmt3: 1
number_fmt4: 1
number_fmt5: 1
number_fmt6: 1
number_tostr: 1
]]
