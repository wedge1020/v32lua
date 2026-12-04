--@ Vircon32 Lua Math Random Unit Test
--@ Tests ONLY random math functions.
--@ Results stored in global variables for automated memory scraping.
--@
--@ The values math.random returns depend on the random number generator, so
--@ the test does not check them: it checks what holds for any good generator,
--@ and every result is a count that is the same on every run:
--@   - every value is in its range (and an integer, for random(n) and random(m, n))
--@   - over 200 draws, every possible value of random(10) and random(5, 10) comes up
--@     (a working generator misses one with a chance below 1 in 10^8)
--@   - the same seed gives the same sequence again
--@   - another seed gives another sequence
--@   - random() is not stuck: over 200 draws it lands in both halves of [0, 1)

function test_math_random()
    local draws = 200

    -- === Test 1: math.random() no args: a float in [0, 1) ===
    math.randomseed(42)
    local in_range, low, high = 0, 0, 0
    for i = 1, draws do
        local r = math.random()
        if r >= 0 and r < 1 then in_range = in_range + 1 end
        if r < 0.5 then low = low + 1 else high = high + 1 end
    end
    number_result1 = in_range                                   -- draws
    if low > 0 and high > 0 then number_result2 = 1 else number_result2 = 0 end

    -- === Test 2: math.random(n): an integer in [1, n], every value comes up ===
    local seen, distinct = {}, 0
    in_range = 0
    for i = 1, draws do
        local r = math.random(10)
        if r >= 1 and r <= 10 and math.floor(r) == r then in_range = in_range + 1 end
        if not seen[r] then seen[r] = true; distinct = distinct + 1 end
    end
    number_result3 = in_range                                   -- draws
    number_result4 = distinct                                   -- 10

    -- === Test 3: math.random(m, n): an integer in [m, n], every value comes up ===
    seen, distinct, in_range = {}, 0, 0
    for i = 1, draws do
        local r = math.random(5, 10)
        if r >= 5 and r <= 10 and math.floor(r) == r then in_range = in_range + 1 end
        if not seen[r] then seen[r] = true; distinct = distinct + 1 end
    end
    number_result5 = in_range                                   -- draws
    number_result6 = distinct                                   -- 6

    -- === Test 4: math.randomseed(s): the same seed, the same sequence ===
    local first = {}
    math.randomseed(123)
    for i = 1, 20 do first[i] = math.random(1000) end
    math.randomseed(123)
    local same = 0
    for i = 1, 20 do
        if math.random(1000) == first[i] then same = same + 1 end
    end
    number_result7 = same                                       -- 20

    -- === Test 5: another seed, another sequence ===
    math.randomseed(456)
    local differ = 0
    for i = 1, 20 do
        if math.random(1000) ~= first[i] then differ = differ + 1 end
    end
    if differ > 0 then number_result8 = 1 else number_result8 = 0 end
end

function main()
    ioports.gpu.clear("black")
    test_math_random()

    print(100, 00,  "--- Math Random Test ---")
    print(100, 20,  "random() in range: " .. number_result1)
    print(100, 40,  "random() both halves: " .. number_result2)
    print(100, 60,  "random(10) in range: " .. number_result3)
    print(100, 80,  "random(10) values: " .. number_result4)
    print(100, 100, "random(5,10) in range: " .. number_result5)
    print(100, 120, "random(5,10) values: " .. number_result6)
    print(100, 140, "same seed, same draws: " .. number_result7)
    print(100, 160, "other seed differs: " .. number_result8)
end

--[[
=== EXPECTED OUTPUT ===
number_result1: 200.0000
number_result2: 1.0000
number_result3: 200.0000
number_result4: 10.0000
number_result5: 200.0000
number_result6: 6.0000
number_result7: 20.0000
number_result8: 1.0000
]]
