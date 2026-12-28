--#title "[v32lua] memcard computed position"

--@ memcard.save(value, position) and memcard[position] = value where the position
--@ is worked out by a CALL: the value waited in a register, and the called function
--@ used that register, so something else was written (fixed in 20261228-dev).

-- a function that uses many registers, like real ones do
function mix(a, b, c, d, e, f)
    local g, h, i, j = a * 2, b * 3, c * 4, d * 5
    return (g + h) * (i + j) + (e - f) * (g - j) + (a + (b + (c + (d + (e + f)))))
end

function slot(n)                -- where the value of level n is kept
    junk = mix(11, 12, 13, 14, 15, 16)
    if n < 16 then return n end
    return n + 1
end

function star(n) junk = mix(1, 2, 3, 4, 5, 6); return n end

STARS = { 3, 1, 2 }
WHERE = { 60, 61, 62 }

function store(n, s)            -- both are parameters
    memcard.save(s, slot(n))
end

function main()
    -- === Test 00: a literal value, a call as the position ===
    memcard.save(3, slot(2))
    number_result00 = memcard.load(2)

    -- === Test 01: a parameter as the value ===
    store(20, 5)
    number_result01 = memcard.load(21)

    -- === Test 02: bracket form ===
    memcard[slot(5)] = 7
    number_result02 = memcard[5]

    -- === Test 03: a table read as the value, in a loop ===
    for i = 1, 3 do memcard.save(STARS[i], slot(29 + i)) end
    number_result03 = memcard.load(31) * 100 + memcard.load(32) * 10 + memcard.load(33)

    -- === Test 04: the call in the middle of an expression ===
    memcard.save(9, 40 + slot(3) * 2)
    number_result04 = memcard.load(46)

    -- === Test 05: save() gives back the value, not what the call left ===
    number_result05 = memcard.save(8, slot(6))

    -- === Test 06: calls on both sides ===
    memcard.save(star(4), slot(7))
    number_result06 = memcard.load(7)

    -- === Test 07: a table read as the position ===
    for i = 1, 3 do memcard[WHERE[i]] = i end
    number_result07 = memcard.load(60) * 100 + memcard.load(61) * 10 + memcard.load(62)

    -- === Test 08: a plain variable as the position, as before ===
    local at = 50
    memcard.save(6, at)
    number_result08 = memcard.load(50)

    -- === Test 09: a save inside the position of another one ===
    memcard.save(2, memcard.save(70, slot(9)))
    number_result09 = memcard.load(9) * 10 + memcard.load(70)
end

--[[
=== EXPECTED OUTPUT ===
number_result00: 3.0000
number_result01: 5.0000
number_result02: 7.0000
number_result03: 312.0000
number_result04: 9.0000
number_result05: 8.0000
number_result06: 4.0000
number_result07: 123.0000
number_result08: 6.0000
number_result09: 702.0000
]]
