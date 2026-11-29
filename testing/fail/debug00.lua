-- A read of the missing debug library is refused at compile time.
function main()
    local s = debug.traceback()
    system.wait()
end
