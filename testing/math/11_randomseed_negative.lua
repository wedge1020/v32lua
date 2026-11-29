--@ math.randomseed(-5) seeds like math.randomseed(5) (absolute value), not like
--@ the port's sign-bit clearing (2147483643); ioports.rng.seed is the raw write.
function main()
    math.randomseed(5)
    local a = math.random(1000000)
    local a2 = math.random(1000000)
    math.randomseed(-5)
    local b = math.random(1000000)
    local b2 = math.random(1000000)
    math.randomseed(-5.9)
    local c = math.random(1000000)
    ioports.rng.seed = -5
    local d = math.random(1000000)
    math.randomseed(0)          -- ignored: the sequence just continues
    local e = math.random(1000000)
    boolean_neg_same = (a == b) and (a2 == b2)
    boolean_neg_frac_same = (a == c)
    boolean_raw_differs = (a ~= d)
    boolean_zero_ignored = (e ~= nil) and (e ~= a)
    __rawasm__("__debug0:")
end

boolean_neg_same = false
boolean_neg_frac_same = false
boolean_raw_differs = false
boolean_zero_ignored = false

--[[
=== EXPECTED OUTPUT ===

boolean_neg_same: true
boolean_neg_frac_same: true
boolean_raw_differs: true
boolean_zero_ignored: true

--]]
