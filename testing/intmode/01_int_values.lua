--#int
-- integer mode: strings, tables, booleans, type(), tostring(), tonumber()
function main()
    local s = tostring(42)
    number_tsok   = (s == "42") and 1 or 0
    number_tsneg  = (tostring(-17) == "-17") and 1 or 0
    number_cat    = (("x" .. 5 .. "y") == "x5y") and 1 or 0
    number_len    = #"hello"
    number_tonum  = tonumber("123") + 1
    number_tonumn = tonumber("-45")
    local t = {10, 20, 30}
    t[4] = 40
    number_tlen   = #t
    number_t3     = t[3]
    local sum = 0
    for i, v in ipairs(t) do sum = sum + i * v end
    number_ipairs = sum
    local k = {}
    k.a = 5
    k["b"] = 7
    k[100] = 9
    local ks = 0
    for key, v in pairs(k) do ks = ks + v end
    number_pairs  = ks
    number_k100   = k[100]
    boolean_t     = 3 > 2
    boolean_f     = 3 < 2
    boolean_eq    = (k.a == 5)
    number_typen  = (type(5) == "number") and 1 or 0
    number_types  = (type("x") == "string") and 1 or 0
    number_typet  = (type(k) == "table") and 1 or 0
    number_typeb  = (type(true) == "boolean") and 1 or 0
    number_typenil = (type(nil) == "nil") and 1 or 0
    number_typef  = (type(main) == "function") and 1 or 0
    number_nil    = (k.zzz == nil) and 1 or 0
    number_sub    = (("abcdef"):sub(2, 4) == "bcd") and 1 or 0
    number_byte   = ("A"):byte()
    number_char   = (string.char(72, 105) == "Hi") and 1 or 0
    number_neg    = (tostring(math.mininteger) == "-2147483648") and 1 or 0
    number_max    = (tostring(2130706431) == "2130706431") and 1 or 0
    number_upper  = (string.upper("ab") == "AB") and 1 or 0
    number_fmt    = (string.format("%d-%d", 3, -4) == "3--4") and 1 or 0
end
--[[
=== EXPECTED OUTPUT ===
number_tsok: 1
number_tsneg: 1
number_cat: 1
number_len: 5
number_tonum: 124
number_tonumn: -45
number_tlen: 4
number_t3: 30
number_ipairs: 300
number_pairs: 21
number_k100: 9
boolean_t: true
boolean_f: false
boolean_eq: true
number_typen: 1
number_types: 1
number_typet: 1
number_typeb: 1
number_typenil: 1
number_typef: 1
number_nil: 1
number_sub: 1
number_byte: 65
number_char: 1
number_neg: 1
number_max: 1
number_upper: 1
number_fmt: 1
]]
