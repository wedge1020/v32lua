--#title "V32SYNTH names"
--@ --#tone NAME "file.tone": NAME.song, NAME.sfx and NAME.instrument are
--@ compile-time numbers. Cues (songs and sfx) count up across every bank
--@ in hint order, and so do instruments.
--#tone tunes "tests.tone"
--#tone more  "more.tone"

function main()
    number_tune  = tunes.tune      -- 0: first cue
    number_ping  = tunes.ping      -- 1
    number_zap   = more.zap        -- 2: the second bank goes on from 2
    number_sq    = tunes.sq        -- 0: first instrument
    number_hat   = tunes.hat       -- 2
    number_buzz  = more.buzz       -- 3
    boolean_idle = synth.playing() -- nothing started yet
end

--[[
=== EXPECTED OUTPUT ===

number_tune: 0.0000
number_ping: 1.0000
number_zap: 2.0000
number_sq: 0.0000
number_hat: 2.0000
number_buzz: 3.0000
boolean_idle: false

--]]
