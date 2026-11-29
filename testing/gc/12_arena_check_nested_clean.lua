--@ --gc arena --gc-check: legal nested stores are not reported: an outer value into
--@ an older table or a table of the same arena, an inner value into an inner table,
--@ a pre-arena value into a global, all while two arenas are open.
--#gc arena
--#gc-check

function main()
    local old = {0}
    local oldname = "x" .. "y"
    local m1 = arena.mark()
    local a = {1}
    local m2 = arena.mark()
    local b = {2}
    b.a = a                 -- container in the inner arena, value in the outer one
    a.old = old             -- value older than both arenas
    g_old = old
    g_name = oldname
    local c = {b}           -- inner into inner
    number_depth_ok = c[1].a[1]
    arena.release(m2)
    a.n = 5
    arena.release(m1)
    number_after = old[1]
    __rawasm__("__debug0:")
end

number_depth_ok = 0
number_after = -1

--[[
=== EXPECTED OUTPUT ===

number_depth_ok: 1.0000
number_after: 0.0000

--]]
