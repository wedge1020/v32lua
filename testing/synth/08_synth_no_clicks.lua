--#title "V32SYNTH no clicks"
--@ A note over a note, a large step of the volume and the end of a note
--@ must not make the sound jump (doc/V32SYNTH.md, "No clicks"). The sine of A3
--@ (speed 1.2771) moves 938.7 samples a frame: from where the position is after
--@ a frame, the test works out where the frame began, and how high the wave was.
--@ frames: 60
--#tone t "clicks.tone"

local function frames (n)
    for i = 1, n do system.wait() end
end

local function height ()            -- of the sine where the channel is, x its volume, x 1000
    return math.sin (ioports.spu.chanpos * 6.2831853 / 256) * ioports.spu.chanvolume * 1000
end

local function started (before)     -- how far the frame that has passed began from BEFORE
    local pos = ioports.spu.chanpos - ioports.spu.chanspeed * 735
    return math.abs (math.sin (pos * 6.2831853 / 256) * ioports.spu.chanvolume * 1000 - before)
end

function main()
    ioports.spu.channel = 4

    synth.note(1, t.soft, 57, 0, 15)       -- held, from silence: it starts at zero
    system.wait()
    boolean_from_zero = started (0) < 30

    frames(2)
    local h = height ()
    synth.note(1, t.soft, 64, 0, 10)       -- another note over it
    system.wait()
    boolean_note_over_note = started (h) < 30

    frames(3)
    h = height ()
    synth.voicevolume(1, 4)                -- 10 -> 2.7 of 15 in a frame
    system.wait()
    boolean_volume_step = started (h) < 30
    frames(8)
    number_volume = math.floor (ioports.spu.chanvolume * 1000 + 0.5)

    synth.voicevolume(1, 15)
    synth.stop()
    frames(3)
    synth.note(1, t.soft, 21, 0, 15)       -- a low note: a period lasts more than two frames
    system.wait()
    synth.note(1, t.soft, 0, 0, 15)        -- over: it plays on, without its loop ...
    system.wait()
    number_ending = ioports.spu.state
    boolean_loop = ioports.spu.chanloop
    boolean_playing = synth.playing()
    frames(2)
    number_ended = ioports.spu.state       -- ... and stops at the end of its wave

    synth.note(1, t.hard, 33, 0, 15)       -- a wave made of jumps stops at once
    frames(3)
    synth.note(1, t.hard, 0, 0, 15)
    system.wait()
    number_hard = ioports.spu.state
end

--[[
=== EXPECTED OUTPUT ===

boolean_from_zero: true
boolean_note_over_note: true
boolean_volume_step: true
number_volume: 178.0000
number_ending: 66.0000
boolean_loop: false
boolean_playing: false
number_ended: 64.0000
number_hard: 64.0000

--]]
