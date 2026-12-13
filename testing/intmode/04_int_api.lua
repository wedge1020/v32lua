--#int
-- integer mode: the Vircon32 API takes and gives integers; float ports floats
number_mul = 0
function main()
    ioports.gpu.x = 123                    -- an integer port: the integer itself
    number_gpux   = ioports.gpu.x
    ioports.gpu.y = 7.9                    -- a float literal is truncated: 7
    number_gpuy   = ioports.gpu.y
    ioports.gpu.scaleX = 2.5               -- a float port keeps its float
    local sx = ioports.gpu.scaleX          -- a float local
    number_scale  = sx * 2                 -- 5
    ioports.gpu.angle = 3                  -- an integer into a float port: 3.0
    boolean_angle = ioports.gpu.angle == 3
    number_color  = color(0xFF00FF00)      -- a raw color word
    ioports.gpu.multiply = color(0x80204121)
    __rawasm__("IN R0, GPU_MultiplyColor")
    __rawasm__("MOV [var_number_mul], R0")
    local f1 = system.frames()
    number_frames = (f1 >= 0 and f1 == math.floor(f1)) and 1 or 0
    -- drawing and input calls go through the float API
    rect(10, 20, 30, 40)
    rectfill(1, 2, 3, 4)
    number_btn    = btn(0) and 1 or 0
    ioports.gpu.clear(color(0xFF000000))
    number_cars   = ioports.car.connected and 1 or 0
end
--[[
=== EXPECTED OUTPUT ===
number_gpux: 123
number_gpuy: 7
number_scale: 5
boolean_angle: true
number_color: -16711936
number_mul: -2145369823
number_frames: 1
number_btn: 0
number_cars: 1
]]
