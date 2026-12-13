--#int
-- integer mode: functions, closures, varargs, multiple returns, function values
local function divmod(a, b) return a // b, a % b end
local function count(...) local t = {...}; return #t end
local function sum(...)
    local s = 0
    for _, v in ipairs({...}) do s = s + v end
    return s
end
local function counter()
    local n = 0
    return function(k) n = n + (k or 1); return n end
end
local function fib(n) if n < 2 then return n end return fib(n - 1) + fib(n - 2) end

function main()
    local q, r = divmod(-17, 5)
    number_q      = q
    number_r      = r
    number_count  = count(1, 2, 3)
    number_sum    = sum(10, 20, 30, 40)
    local c = counter()
    c(); c(5)
    number_closure = c(10)
    number_fib    = fib(20)
    -- table.unpack into table fields and locals
    local w = {}
    w.a, w.b = table.unpack({ 8, 9 })
    number_ua     = w.a
    number_ub     = w.b
    local x, y = table.unpack({ 8, 9, 10 }, 2)
    number_ux     = x
    number_uy     = y
    local t = { 1, table.unpack({ 5, 6, 7 }) }
    number_ulen   = #t
    number_ulast  = t[4]
    -- math functions used as values take and give integers
    local fl, ab, mx, mn, fm = math.floor, math.abs, math.max, math.min, math.fmod
    number_vfloor = fl(7)
    number_vabs   = ab(-9)
    number_vmax   = mx(3, 8)
    number_vmin   = mn(3, 8)
    number_vfmod  = fm(-7, 3)
    local sq, pw = math.sqrt, math.pow
    number_vsqrt  = sq(50)
    number_vpow   = pw(3, 4)
    -- math.random(n) and (m, n) give integers in range
    math.randomseed(1234)
    local ok = 1
    for i = 1, 200 do
        local a = math.random(6)
        local b = math.random(-3, 3)
        if a < 1 or a > 6 or b < -3 or b > 3 then ok = 0 end
    end
    number_random = ok
    math.randomseed(99)
    local r1 = math.random(1000000)
    math.randomseed(99)
    number_seeded = (math.random(1000000) == r1) and 1 or 0
    number_fmt    = (string.format("%d|%5d|%x|%X", -12, 42, 255, 3054) == "-12|   42|ff|BEE") and 1 or 0
    local apply = function(fn, v) return fn(v) end
    number_apply  = apply(function(v) return v * 11 end, 7)
end
--[[
=== EXPECTED OUTPUT ===
number_q: -4
number_r: 3
number_count: 3
number_sum: 100
number_closure: 16
number_fib: 6765
number_ua: 8
number_ub: 9
number_ux: 9
number_uy: 10
number_ulen: 4
number_ulast: 7
number_vfloor: 7
number_vabs: 9
number_vmax: 8
number_vmin: 3
number_vfmod: -1
number_vsqrt: 7
number_vpow: 81
number_random: 1
number_seeded: 1
number_fmt: 1
number_apply: 77
]]
