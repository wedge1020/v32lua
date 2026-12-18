--#title "V32SYNTH music and sfx volume"
--@ synth.volume(n, "music") and synth.volume(n, "sfx"): a level for voices 1..8
--@ and one for voices 9..12, each multiplied with the master volume. The
--@ instrument has volume 1 and sustain 1, so a channel's volume is the product
--@ of the levels.
--@ frames: 60
--#tone tunes "tests.tone"

local function frames (n)
    for i = 1, n do system.wait() end
end

-- volume of SPU channel ch, in thousandths
local function vol (ch)
    ioports.spu.channel = ch
    return math.floor (ioports.spu.chanvolume * 1000 + 0.5)
end

function main()
    synth.note(1, tunes.sq, 60)              -- channel 4, the first music voice
    synth.note(8, tunes.sq, 64)              -- channel 11, the last
    synth.note(9, tunes.sq, 67)              -- channel 12, the first sfx voice
    synth.note(12, tunes.sq, 72)             -- channel 15, the last
    frames(2)
    number_full_m = vol(4)                   -- 1000
    number_full_s = vol(12)                  -- 1000

    synth.volume(3, "music")                 -- notes already playing follow
    frames(1)
    number_m3_v1  = vol(4)                   -- 3/15 = 200
    number_m3_v8  = vol(11)                  -- 200
    number_m3_v9  = vol(12)                  -- 1000: not a music voice
    number_m3_v12 = vol(15)                  -- 1000

    synth.volume(6, "sfx")
    frames(1)
    number_s6_v8  = vol(11)                  -- 200
    number_s6_v9  = vol(12)                  -- 6/15 = 400
    number_s6_v12 = vol(15)                  -- 400

    synth.volume(5)                          -- the master multiplies both
    frames(1)
    number_all_m = vol(4)                    -- 1/3 * 1/5 = 67
    number_all_s = vol(12)                   -- 1/3 * 2/5 = 133

    synth.volume(99)                         -- clamped to 15
    synth.volume(-4, "music")                -- clamped to 0
    synth.volume(nil, "sfx")                 -- nil changes nothing
    frames(1)
    number_mute_m = vol(4)                   -- 0
    number_mute_s = vol(12)                  -- 400
    boolean_mute_plays = synth.playing()     -- true: silent, not stopped

    synth.stop()                             -- the levels stay
    frames(2)
    synth.volume(9, "music")
    synth.play(tunes.tune)
    synth.sfx(tunes.ping)
    frames(2)
    number_song = vol(4)                     -- 9/15 = 600
    ioports.spu.channel = 12
    if ioports.spu.state ~= 66 then ioports.spu.channel = 13 end
    number_ping = math.floor (ioports.spu.chanvolume * 1000 + 0.5)   -- 400
end

--[[
=== EXPECTED OUTPUT ===

number_full_m: 1000.0000
number_full_s: 1000.0000
number_m3_v1: 200.0000
number_m3_v8: 200.0000
number_m3_v9: 1000.0000
number_m3_v12: 1000.0000
number_s6_v8: 200.0000
number_s6_v9: 400.0000
number_s6_v12: 400.0000
number_all_m: 67.0000
number_all_s: 133.0000
number_mute_m: 0.0000
number_mute_s: 400.0000
boolean_mute_plays: true
number_song: 600.0000
number_ping: 400.0000

--]]
