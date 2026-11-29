-- String methods other than len/sub/upper/lower/rep/byte/find/reverse/gsub are refused on a literal.
function main()
    local s = ("%d"):format(3)
    system.wait()
end
