--#int
-- rgba() with run-time integer components: clamped to 0..255 with integer
-- instructions (no float round trip); a nil alpha is opaque
function c(r, g, b, a) return rgba(r, g, b, a) end
function c3(r, g, b) return rgba(r, g, b) end
function main()
    number_plain  = c(10, 20, 30, 40)
    number_clamp  = c(300, -5, 255, 0)
    number_nilalp = c(1, 2, 3, nil)
    number_big    = c(-1000000, 2000000000, 128, 200)
    number_float  = c(float(100.7), 0, 0, 255)
    number_three  = c3(10, 20, 30) == c(10, 20, 30, 255) and 1 or 0
    local k = 5
    number_expr   = c(k, k + 1, k + 2, k + 3)
    -- 0x7Fxxxxxx is not a number in integer mode: alpha 127 becomes 126
    number_a127   = c(1, 2, 3, 127) + 1
    number_a127k  = rgba(1, 2, 3, 127) + 1
    number_a128   = c(1, 2, 3, 128)
end
--[[
=== EXPECTED OUTPUT ===
number_plain: 673059850
number_clamp: 16711935
number_nilalp: -16580095
number_big: -931070208
number_float: -16777116
number_three: 1
number_expr: 134678021
number_a127: 2114126338
number_a127k: 2114126338
number_a128: -2147286527
]]
