--#title "V32SYNTH in integer mode"
--@ The same calls with --#int: cues, instruments and volumes are integers,
--@ so nothing changes for the program.
--@ frames: 30
--#int
--#tone tunes "tests.tone"

local function frames (n)
    for i = 1, n do system.wait() end
end

function main()
    number_ping = tunes.ping
    synth.play(tunes.tune)
    synth.sfx(tunes.ping)
    frames(3)
    boolean_tune = synth.playing(tunes.tune)
    boolean_ping = synth.playing(tunes.ping)
    ioports.spu.channel = 4
    number_ch4_state = ioports.spu.state
    ioports.spu.channel = 12
    number_ch12_state = ioports.spu.state
    synth.stop(tunes.tune)
    frames(1)
    boolean_tune_after = synth.playing(tunes.tune)
end

--[[
=== EXPECTED OUTPUT ===

number_ping: 1
boolean_tune: true
boolean_ping: true
number_ch4_state: 66
number_ch12_state: 66
boolean_tune_after: false

--]]
