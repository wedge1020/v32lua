--#int
--#gc marksweep
-- integer mode: the collector looks at a block's words eight at a time and
-- skips the groups that hold only numbers. One reference at every position of
-- arrays of every length from 1 to 40 (blocks fall on every alignment), among small, negative, very large and
-- address-like numbers and nils, has to survive the collections, and what is
-- dropped has to be freed
function fill(n, at, kind)
    local t = {}
    for i = 1, n do
        local k = (i + n) % 6
        if k == 1 then t[i] = -i
        elseif n % 2 == 1 or k == 0 then t[i] = i % 9        -- (odd lengths: nothing but what can be skipped)
        elseif k == 2 then t[i] = math.mininteger + i
        elseif k == 3 then t[i] = 2130706431 - i
        elseif k == 4 then t[i] = 2000 + i * 3
        else t[i] = i end
    end
    if kind == 0 then t[at] = "s" .. (n * 100 + at)
    elseif kind == 1 then t[at] = { n * 100 + at }
    else
        local v = n * 100 + at
        t[at] = function() return v end
    end
    return t
end

function churn()
    for k = 1, 300 do
        local g = { k, "g" .. k, { k } }
    end
end

function main()
    local keep = {}
    local where = {}
    for n = 1, 40 do
        for at = 1, n, 3 do
            keep[#keep + 1] = fill(n, at, #keep % 3)
            where[#where + 1] = n * 100 + at
        end
    end
    collectgarbage()
    churn()
    collectgarbage()
    churn()                                  -- reuses whatever was freed by mistake
    local bad = 0
    local nums = 0
    for j = 1, #keep do
        local n = where[j] // 100
        local at = where[j] % 100
        local v = keep[j][at]
        local kind = (j - 1) % 3
        if kind == 0 then
            if v ~= "s" .. where[j] then bad = bad + 1 end
        elseif kind == 1 then
            if v[1] ~= where[j] then bad = bad + 1 end
        elseif v() ~= where[j] then bad = bad + 1 end
        for i = 1, n do
            if i ~= at and (i + n) % 6 == 1 and keep[j][i] ~= -i then nums = nums + 1 end
        end
    end
    -- sparse and keyed tables: nils among the references
    local s = {}
    s.a = "x" .. 1
    s[50] = { 50 }
    s.b = nil
    s.c = { name = "n" .. 2 }
    collectgarbage()
    churn()
    number_kept    = #keep
    number_bad     = bad
    number_nums    = nums
    number_sparse  = (s.a == "x1" and s[50][1] == 50 and s.b == nil and s.c.name == "n2") and 1 or 0
    collectgarbage()
    local before = collectgarbage("count")
    for r = 1, 20 do
        churn()
        collectgarbage()
    end
    number_grown   = collectgarbage("count") - before
    keep = nil
    collectgarbage()
    number_freed   = (collectgarbage("count") < before - 20) and 1 or 0
end
--[[
=== EXPECTED OUTPUT ===
number_kept: 287
number_bad: 0
number_nums: 0
number_sparse: 1
number_grown: 0
number_freed: 1
]]
