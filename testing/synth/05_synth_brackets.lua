--#title "V32SYNTH brackets"
--@ An instrument name right before a closing bracket, and text right after a
--@ bracket, are not glued together when the repeat is written out. "glued"
--@ used to stop the compiler (unknown instrument '@minc').
--#tone t "brackets.tone"

function main()
    number_plain = t.plain
    number_glued = t.glued
    synth.play(t.glued)
    system.wait()
    boolean_plays = synth.playing(t.glued)
end

--[[
=== EXPECTED OUTPUT ===

number_plain: 0.0000
number_glued: 1.0000
boolean_plays: true

--]]
