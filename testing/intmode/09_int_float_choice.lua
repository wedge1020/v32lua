--#int
--@ `cond and x or y` with two numbers and a float among them is a float: each
--@ side used to be cut to an integer. Nested choices, an integer on one side,
--@ a float port, a float local, a comparison; a value that may be nil keeps
--@ Lua's rules and stays an integer.
function pick (i, w) return int (((i == 1) and (w - 24) * 0.125 or 1.0) * 100.0) end

function main()
    local i, w = 1, 406
    ioports.gpu.scaleX = (i == 1) and (w - 24) * 0.125 or 1.0
    number_port  = ioports.gpu.scaleX * 100.0
    ioports.gpu.scaleX = (i == 2) and (w - 24) * 0.125 or 1.5
    number_port2 = ioports.gpu.scaleX * 100.0
    number_fn1   = pick (1, 406)
    number_fn2   = pick (2, 406)
    local f      = (i == 1) and 0.25 or 2
    number_local = f * 100
    local g      = (i == 3) and 0.25 or 2
    number_int   = g * 100 + 50
    local h      = (i == 3) and 0.5 or (w > 400 and i == 1) and 0.75 or -1.25
    number_nest  = h * 100
    number_neg   = ((i == 3) and 0.5 or (w > 999) and 0.75 or -1.25) * 100
    boolean_cmp  = ((i == 1) and 0.5 or 1.0) < 0.75
    local sum = 3 + ((i == 1) and 0.5 or 1.0) * ((i == 1) and 4.5 or 1.0)
    number_sum   = sum * 100
    local none
    number_nil   = (i == 2) and 0.5 or none or 7
    number_glob  = (i == 1) and 2.75 or 1.0
end

--[[
=== EXPECTED OUTPUT ===

number_port: 4775
number_port2: 150
number_fn1: 4775
number_fn2: 100
number_local: 25
number_int: 250
number_nest: 75
number_neg: -125
boolean_cmp: true
number_sum: 525
number_nil: 7
number_glob: 2

--]]
