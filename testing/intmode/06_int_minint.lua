--#int
-- the most negative integer is written as 0x80000000 in the assembly: the
-- stock assembler refuses the decimal -2147483648 ("number out of range for a
-- 32-bit integer"), which -x // 0, -x / 0 and math.mininteger used to emit
function idiv(a, b) return a // b end
function tdiv(a, b) return a / b end
function main()
    local z = 0
    number_floordiv = idiv(-7, z)
    number_truncdiv = tdiv(-7, z)
    number_posdiv   = idiv(7, z)
    number_minint   = math.mininteger
    number_literal  = -2147483647 - 1
    number_hexmin   = 0x80000000
    number_same     = (number_minint == number_hexmin) and 1 or 0
end
--[[
=== EXPECTED OUTPUT ===
number_floordiv: -2147483648
number_truncdiv: -2147483648
number_posdiv: 2130706431
number_minint: -2147483648
number_literal: -2147483648
number_hexmin: -2147483648
number_same: 1
]]
