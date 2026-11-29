--#title "[v32lua] user-defined os / io / coroutine"
--@ os, io and coroutine are not part of v32lua, and a read of the missing library is a
--@ compile error (testing/fail/os00.lua, io00.lua, coroutine00.lua, strformat00.lua).
--@ A program that defines its own table with one of those names must keep working:
--@ a global assigned anywhere, a local, a parameter. The same names under the PICO-8
--@ and TIC-80 layers behave the same way (tests/hints/hints.sh).

os = { time = function() return 41 end }

local io = { write = function(s) return s + 1 end }

local function use_param(coroutine)
    return coroutine.create(5)
end

function main()
    number_result00 = os.time() + 1
    number_result01 = io.write(9)
    number_result02 = use_param({ create = function(x) return x * 2 end })
    -- a string method on a literal that does exist, and string.format
    number_result03 = ("abc"):len()
    string_result04 = string.format("%d", 7)
    __rawasm__("__debug0:")
end

number_result00 = 0
number_result01 = 0
number_result02 = 0
number_result03 = 0
string_result04 = ""

--[[
=== EXPECTED OUTPUT ===

number_result00: 42.0000
number_result01: 10.0000
number_result02: 10.0000
number_result03: 3.0000
string_result04: "7"

--]]
