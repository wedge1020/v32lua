--@ Mark-and-sweep (--gc marksweep): a program that makes far more garbage
--@ than the 4M-word RAM holds, with no collectgarbage() call at all, runs to
--@ the end -- __malloc collects when the heap would reach the stack -- and
--@ what it keeps along the way stays intact.
--@ frames: 3000
--#gc marksweep

function test_churn()
    local keep = {}
    local n = 0
    for i = 1, 120000 do
        local t = { name = "item" .. i, i, i * 2 }     -- about 40 words of garbage
        if i % 1000 == 0 then
            n = n + 1
            keep[n] = t                                -- 120 of them are kept
        end
    end
    local ok = 1
    for k = 1, n do
        local t = keep[k]
        local i = k * 1000
        if t.name ~= "item" .. i or t[1] ~= i or t[2] ~= i * 2 then ok = 0 end
    end
    number_result1 = n                                         -- Expected: 120
    number_result2 = ok                                        -- Expected: 1
    collectgarbage()
    number_result3 = (collectgarbage("count") < 256) and 1 or 0    -- Expected: 1
end

function main()
    ioports.gpu.clear("black")
    test_churn()
    print(100, 0, "--- churn ---")
end

--[[
=== EXPECTED OUTPUT ===
number_result1: 120.0000
number_result2: 1.0000
number_result3: 1.0000
]]
