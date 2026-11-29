--@ --gc arena --gc-check: a value made in an OUTER arena stored into a global while an
--@ inner arena is open also panics at the store (it outlives the outer arena's release).
--@ Results are not scraped: the test passes when the cart reaches the label below.
--#gc arena
--#gc-check

function main()
    local outer = arena.mark()
    local t = {1, 2}
    local inner = arena.mark()
    local u = {3}
    t.inner_ok = u          -- inner value into an outer-arena table: still the old escape
    arena.release(inner)
    system.wait()
end

--[[
=== EXPECTED TRAP ===
label: __arena_err_escape
]]
