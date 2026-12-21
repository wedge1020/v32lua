--#title "V32SYNTH voice volume"
--@ synth.voicevolume(voice, n): a level for one voice, multiplied with the
--@ master and group volumes. The instrument has volume 1 and sustain 1, so a
--@ channel's volume is the product of the levels.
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
    synth.note(1, tunes.sq, 60)              -- channel 4
    synth.note(2, tunes.sq, 64)              -- channel 5
    synth.voicevolume(1, 3)
    frames(2)
    number_v1 = vol(4)                       -- 3/15 = 200
    number_v2 = vol(5)                       -- 1000

    synth.volume(5, "music")                 -- the three multiply
    frames(1)
    number_both = vol(4)                     -- 1/3 * 1/5 = 67

    synth.voicevolume(1, 99)                 -- clamped to 15
    synth.voicevolume(2, -4)                 -- clamped to 0
    synth.voicevolume(13, 0)                 -- no such voice: nothing
    synth.voicevolume(0, 0)
    synth.voicevolume(1, nil)                -- nil changes nothing
    frames(1)
    number_clamped = vol(4)                  -- 333
    number_mute = vol(5)                     -- 0

    synth.stop()                             -- the level stays
    frames(2)
    synth.note(2, tunes.sq, 67)
    frames(2)
    number_kept = vol(5)                     -- 0
end

--[[
=== EXPECTED OUTPUT ===

number_v1: 200.0000
number_v2: 1000.0000
number_both: 67.0000
number_clamped: 333.0000
number_mute: 0.0000
number_kept: 0.0000

--]]
