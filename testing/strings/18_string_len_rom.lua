--@ The length of a literal is remembered between calls of s:byte(i): two
--@ strings read in turn, a string built in RAM and a number turned to text
--@ must still give their own lengths.
function main()
    local a, b = "red", "yellow"
    number_mix = 0
    for i = 1, 6 do
        number_mix = number_mix + (a:byte(i) or 1) * i + b:byte(i)
    end
    number_lena = #a
    number_lenb = #b
    local c = a .. b
    number_lenc = #c + (c:byte(9) or 0)
    local d = ""
    for i = 8, 12 do d = d .. tostring(i); number_dig = #tostring(i) end
    number_lend = #d
    boolean_past = a:byte(4) == nil
end

--[[
=== EXPECTED OUTPUT ===

number_mix: 1299.0000
number_lena: 3.0000
number_lenb: 6.0000
number_lenc: 128.0000
number_dig: 2.0000
number_lend: 8.0000
boolean_past: true

--]]
