--@ --gc arena --gc-check: an outer-arena table stored into a global while an inner
--@ arena is open is reported (only the innermost arena was checked before).
--#gc arena
--#gc-check

function main()
    local outer = arena.mark()
    local t = {1, 2}
    local inner = arena.mark()
    g = t
    arena.release(inner)
    arena.release(outer)
    system.wait()
end

--[[
=== EXPECTED TRAP ===
label: __arena_err_escape
]]
