--#title "V32SYNTH demo"
--#tone tunes "chiptune.tone"

-- V32SYNTH: music and sound effects written as notes (chiptune.tone)
-- instead of recorded sounds. The whole bank costs about 26 KB of
-- cartridge; the same song recorded would be about 2.7 MB.
--
--   A      coin            B   jump          X  hit
--   Y      next note of a scale, played by hand (synth.note)
--   Start  music on / off  Up / Down  volume

local volume  = 12
local music   = true
local scale   = { 60, 62, 64, 67, 69, 72, 74, 76 }
local step    = 0

function main()
    synth.volume(volume)
    synth.play(tunes.theme)

    while true do
        if btnp(5) then synth.sfx(tunes.coin) end
        if btnp(6) then synth.sfx(tunes.jump) end
        if btnp(7) then synth.sfx(tunes.hit)  end

        if btnp(8) then
            -- voice 8: the song uses 7, so the last music voice is free
            step = step % #scale + 1
            synth.note(8, tunes.arp, scale[step], 20, 12)
        end

        if btnp(4) then
            music = not music
            if music then synth.play(tunes.theme) else synth.stop() end
        end
        if btnp(2) and volume < 15 then volume = volume + 1; synth.volume(volume) end
        if btnp(3) and volume > 0  then volume = volume - 1; synth.volume(volume) end

        ioports.gpu.clear("black")
        print(20, 20,  "V32SYNTH demo (chiptune.tone)")
        print(20, 60,  "A coin   B jump   X hit")
        print(20, 80,  "Y play a note by hand")
        print(20, 100, "Start music on/off   Up/Down volume")
        print(20, 140, "music:  " .. (synth.playing() and "playing" or "stopped"))
        print(20, 160, "volume: " .. volume .. " / 15")
        system.wait()
    end
end
