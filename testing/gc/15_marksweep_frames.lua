--@ Mark-and-sweep (--gc marksweep): a game_loop() that makes garbage every
--@ frame is collected at frame ends (no collectgarbage() call): the heap in
--@ use stays near the collection threshold instead of growing by the
--@ megabyte, and the data kept across frames stays intact.
--@ frames: 400
--#gc marksweep

frames = 0
kept = {}
number_result1 = 0
number_result2 = 0
number_result3 = 0

function game_loop()
    frames = frames + 1
    for i = 1, 300 do
        local t = { i, "f" .. i }                      -- garbage
    end
    if frames % 20 == 0 then kept[#kept + 1] = "frame" .. frames end
    if frames == 200 then
        -- about 200 frames * 300 tables * 20 words were made: over 4 MB.
        number_result1 = (collectgarbage("count") < 1024) and 1 or 0  -- Expected: 1
        local ok = (#kept == 10) and 1 or 0
        for k = 1, #kept do
            if kept[k] ~= "frame" .. (k * 20) then ok = 0 end
        end
        number_result2 = ok                                   -- Expected: 1
        number_result3 = 1                                    -- Expected: 1
    end
end

--[[
=== EXPECTED OUTPUT ===
number_result1: 1.0000
number_result2: 1.0000
number_result3: 1.0000
]]
