-- A read of the missing utf8 library is refused at compile time.
function main()
    local n = utf8.char(65)
    system.wait()
end
