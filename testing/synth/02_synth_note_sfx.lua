--#title "V32SYNTH note, sfx, volume"
--@ synth.note(voice, instrument, note, frames, vol) plays one note by hand;
--@ voice 1 is SPU channel 4. A4 on the square is speed 440*256/44100.
--@ synth.sfx() takes the sfx voices, SPU channels 12..15 in turn.
--@ synth.volume(n) scales every voice by n/15.
--@ frames: 90
--#tone tunes "tests.tone"

local function frames (n)
    for i = 1, n do system.wait() end
end

local function milli (x) return math.floor (x * 1000 + 0.5) end

function main()
    synth.note(1, tunes.sq, 69, 10)
    frames(2)
    ioports.spu.channel = 4
    number_a4_speed = milli(ioports.spu.chanspeed)   -- 2.554
    boolean_note_on = synth.playing()
    frames(12)
    boolean_note_off = synth.playing()               -- 10 frames, release 0

    synth.volume(5)                                  -- a third
    synth.note(2, tunes.sq, 60, 0, 15)               -- held
    frames(2)
    ioports.spu.channel = 5
    number_c4_vol = milli(ioports.spu.chanvolume)    -- 333
    synth.note(2, tunes.sq, 0)                       -- note 0: release
    frames(2)
    number_c4_state = ioports.spu.state              -- 64

    synth.volume(15)
    synth.sfx(tunes.ping)
    frames(2)
    boolean_ping = synth.playing(tunes.ping)
    ioports.spu.channel = 12
    number_ch12_state = ioports.spu.state            -- 66
    synth.sfx(tunes.ping)
    frames(2)
    ioports.spu.channel = 13
    number_ch13_state = ioports.spu.state            -- 66: the next sfx voice
    frames(40)
    boolean_ping_done = synth.playing(tunes.ping)    -- 3 sixteenths: 23 frames
end

--[[
=== EXPECTED OUTPUT ===

number_a4_speed: 2554.0000
boolean_note_on: true
boolean_note_off: false
number_c4_vol: 333.0000
number_c4_state: 64.0000
boolean_ping: true
number_ch12_state: 66.0000
number_ch13_state: 66.0000
boolean_ping_done: false

--]]
