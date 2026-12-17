--#title "V32SYNTH play and stop"
--@ synth.play() starts a song on the music voices (SPU channels 4..11):
--@ channel 1 of the song is SPU channel 4, channel 2 is SPU channel 5.
--@ tempo 120: a quarter is 30 frames. The square's speed for C4 is
--@ 440 * 256 / 44100 * 2^(-9/12) = 1.51866. The triangle (attack 2,
--@ decay 4 to 0.5) is halfway down its decay after 5 frames: level 0.75,
--@ the same as `v32tone render` gives.
--@ frames: 60
--#tone tunes "tests.tone"

local function frames (n)
    for i = 1, n do system.wait() end
end

local function milli (x) return math.floor (x * 1000 + 0.5) end

function main()
    synth.play(tunes.tune)
    frames(5)
    boolean_playing = synth.playing(tunes.tune)
    boolean_any     = synth.playing()
    boolean_ping    = synth.playing(tunes.ping)

    ioports.spu.channel = 4
    number_ch4_state = ioports.spu.state       -- 0x42 = 66: playing
    number_ch4_speed = milli(ioports.spu.chanspeed)
    number_ch4_vol   = milli(ioports.spu.chanvolume)
    ioports.spu.channel = 5
    number_ch5_vol   = milli(ioports.spu.chanvolume)
    ioports.spu.channel = 6
    number_ch6_state = ioports.spu.state       -- 64: the song has 2 channels

    frames(30)                                 -- second quarter: E4
    ioports.spu.channel = 4
    number_ch4_speed_e = milli(ioports.spu.chanspeed)

    synth.stop()
    frames(1)
    boolean_after   = synth.playing()
    ioports.spu.channel = 4
    number_ch4_stop = ioports.spu.state        -- 64: stopped
end

--[[
=== EXPECTED OUTPUT ===

boolean_playing: true
boolean_any: true
boolean_ping: false
number_ch4_state: 66.0000
number_ch4_speed: 1519.0000
number_ch4_vol: 1000.0000
number_ch5_vol: 750.0000
number_ch6_state: 64.0000
number_ch4_speed_e: 1913.0000
boolean_after: false
number_ch4_stop: 64.0000

--]]
