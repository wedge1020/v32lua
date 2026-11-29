-- A read of the missing coroutine library is refused at compile time.
function main()
    local co = coroutine.create(function() end)
    system.wait()
end
