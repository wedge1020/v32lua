--@ Mark-and-sweep (--gc marksweep): collectgarbage() frees what nothing
--@ reaches any more, keeps what is still reachable intact (strings, tables,
--@ closures with their upvalues, metatables), and its stop / restart /
--@ isrunning options work. Results in globals for memory scraping.
--#gc marksweep

local kept_global = nil

function make_counter(start)
    local n = start
    return function() n = n + 1; return n end
end

function test_marksweep()
    -- === Test 1: garbage is freed ===
    collectgarbage()
    local base = collectgarbage("count")
    for j = 1, 300 do
        local t = { j, j + 1, name = "tmp" .. j }
    end
    local mid = collectgarbage("count")
    collectgarbage("collect")
    local after = collectgarbage("count")
    number_result1 = (mid > base) and 1 or 0                   -- Expected: 1
    number_result2 = (after < mid) and 1 or 0                  -- Expected: 1
    number_result3 = (after - base < 1) and 1 or 0             -- Expected: 1

    -- === Test 2: live data survives collections ===
    local keep = {}
    for i = 1, 50 do
        keep[i] = { id = i, label = "item" .. i, list = { i, i * 2, i * 3 } }
    end
    kept_global = { greeting = "hello" .. " " .. "world" }
    local c = make_counter(10)
    c()
    local mt = { __index = function(t, k) return "dflt_" .. k end }
    local obj = setmetatable({}, mt)
    for j = 1, 200 do local junk = { "x" .. j } end
    collectgarbage()
    for j = 1, 200 do local junk = tostring(j * 0.5) end
    collectgarbage()
    local ok = 1
    for i = 1, 50 do
        local e = keep[i]
        if e.id ~= i or e.label ~= "item" .. i or e.list[3] ~= i * 3 then ok = 0 end
    end
    number_result4 = ok                                        -- Expected: 1
    string_result1 = kept_global.greeting                      -- Expected: "hello world"
    number_result5 = c()                                       -- Expected: 12
    string_result2 = obj.zz                                    -- Expected: "dflt_zz"

    -- === Test 3: freed memory is reused ===
    collectgarbage()
    local b2 = collectgarbage("count")
    for round = 1, 5 do
        for j = 1, 100 do local t = { j, "s" .. j } end
        collectgarbage()
    end
    number_result6 = (collectgarbage("count") - b2 < 1) and 1 or 0  -- Expected: 1

    -- === Test 4: stop / restart / isrunning / step ===
    number_result7 = collectgarbage("isrunning") and 1 or 0    -- Expected: 1
    collectgarbage("stop")
    number_result8 = collectgarbage("isrunning") and 1 or 0    -- Expected: 0
    collectgarbage("restart")
    number_result9 = collectgarbage("isrunning") and 1 or 0    -- Expected: 1
    number_result10 = collectgarbage("step") and 1 or 0        -- Expected: 1
end

function main()
    ioports.gpu.clear("black")
    test_marksweep()
    print(100, 0, "--- mark and sweep ---")
end

--[[
=== EXPECTED OUTPUT ===
number_result1: 1.0000
number_result2: 1.0000
number_result3: 1.0000
number_result4: 1.0000
string_result1: "hello world"
number_result5: 12.0000
string_result2: "dflt_zz"
number_result6: 1.0000
number_result7: 1.0000
number_result8: 0.0000
number_result9: 1.0000
number_result10: 1.0000
]]
