--#int
-- integer mode: arithmetic, division, modulo, power
function main()
    number_div    = 7 / 2          -- truncating, like C
    number_divn   = -7 / 2
    number_fdiv   = -7 // 2        -- floor
    number_mod    = -7 % 3         -- floor modulo, sign of divisor
    number_mod2   = 7 % -3
    number_mod8   = -9 % 8
    number_expr   = 3 * 4 + 1 - 20
    number_pow    = 2 ^ 10
    number_pow0   = 5 ^ 0
    number_pown   = 2 ^ -1
    number_powm1  = (-1) ^ -3
    number_div0   = 5 / 0
    number_mod0   = 5 % 0
    number_neg    = -(3 - 10)
    local a, b = 1000000, 3000
    number_wrap   = a * b          -- wraps to 32 bits
    number_big    = 2130706431
    number_shl    = 1 << 4
    number_shr    = -1 >> 28
    number_band   = 0xF0 & 0x3C
    number_bor    = 0xF0 | 0x0F
    number_bxor   = 0xFF ~ 0x0F
    number_bnot   = ~0
    local s = 0
    for i = 1, 10 do s = s + i end
    number_sum    = s
    local d = 0
    for i = 10, 1, -3 do d = d + i end
    number_down   = d
    number_huge   = math.huge
    number_maxint = math.maxinteger
    number_minint = math.mininteger
    number_abs    = math.abs(-12)
    number_min    = math.min(4, -2, 9)
    number_max    = math.max(4, -2, 9)
    number_floor  = math.floor(-3)
    number_fmod   = math.fmod(-7, 3)
end
--[[
=== EXPECTED OUTPUT ===
number_div: 3
number_divn: -3
number_fdiv: -4
number_mod: 2
number_mod2: -2
number_mod8: 7
number_expr: -7
number_pow: 1024
number_pow0: 1
number_pown: 0
number_powm1: -1
number_div0: 2130706431
number_mod0: 0
number_neg: 7
number_wrap: -1294967296
number_big: 2130706431
number_shl: 16
number_shr: 15
number_band: 48
number_bor: 255
number_bxor: 240
number_bnot: -1
number_sum: 55
number_down: 22
number_huge: 2130706431
number_maxint: 2130706431
number_minint: -2147483648
number_abs: 12
number_min: -2
number_max: 9
number_floor: -3
number_fmod: -1
]]
