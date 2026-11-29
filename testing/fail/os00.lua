-- A read of the missing os library is refused at compile time.
function main()
    local t = os.time()
    system.wait()
end
