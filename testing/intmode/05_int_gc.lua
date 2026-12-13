--#int
--#gc marksweep
-- integer mode with the mark-and-sweep collector: numbers of any value
-- (negative ones, ones that look like heap addresses) sit next to tables
-- and strings while the collector runs
function main()
    local keep = {}
    local total = 0
    for round = 1, 300 do
        local t = { -round, math.mininteger, round * 7, "s" .. round }
        t.neg = -2147483647
        t.big = 2130706431
        if round % 10 == 0 then keep[#keep + 1] = t end
        total = total + t[3] - t[1]
    end
    collectgarbage()
    number_kept   = #keep
    number_total  = total
    number_last   = keep[30][3]
    number_str    = (keep[30][4] == "s300") and 1 or 0
    number_neg    = keep[1].neg
    number_kb     = (collectgarbage("count") > 0) and 1 or 0
end
--[[
=== EXPECTED OUTPUT ===
number_kept: 30
number_total: 361200
number_last: 2100
number_str: 1
number_neg: -2147483647
number_kb: 1
]]
