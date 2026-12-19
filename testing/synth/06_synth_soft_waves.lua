--#title "V32SYNTH soft waves"
--@ epiano organ strings reed flute brass marimba choir: each is a wave of
--@ its own, and a song that uses all eight plays.
--#tone t "soft.tone"

function main()
    number_song = t.all
    synth.play(t.all)
    system.wait()
    boolean_plays = synth.playing(t.all)
end

--[[
=== EXPECTED OUTPUT ===

number_song: 0.0000
boolean_plays: true

--]]
