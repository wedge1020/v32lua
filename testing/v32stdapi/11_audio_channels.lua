--#title "v32lua SPU channel state and playback unit test"
--@ Vircon32 Lua audio unit test -- lib/audio.lua half 2 of 2
--@ Exercises the channel half of audio.h: the channel_stopped/
--@ channel_paused/channel_playing constants and sound_channels,
--@ get_channel_state / get_channel_speed / get_channel_position,
--@ set_channel_position, assign_channel_sound, play_sound_in_channel,
--@ and play_sound's stopped-channel search.
--@
--@ The console's rules this is written against: every channel starts
--@ stopped (0x40) with speed 1, position 0 and no sound (-1); a sound
--@ can only be assigned to a stopped channel, and only if the cartridge
--@ has it. So the cartridge declares 18 sounds: run_tests.sh writes
--@ them as 4410 samples of silence. play_sound(17) returns 0 because
--@ channel 0 is the first stopped channel it finds. The playback
--@ commands at the bottom are smoke calls: nothing is scraped after
--@ them.
--@ stub-sounds: 4410

--#sound stub_snd00 "stub_snd00.wav"
--#sound stub_snd01 "stub_snd01.wav"
--#sound stub_snd02 "stub_snd02.wav"
--#sound stub_snd03 "stub_snd03.wav"
--#sound stub_snd04 "stub_snd04.wav"
--#sound stub_snd05 "stub_snd05.wav"
--#sound stub_snd06 "stub_snd06.wav"
--#sound stub_snd07 "stub_snd07.wav"
--#sound stub_snd08 "stub_snd08.wav"
--#sound stub_snd09 "stub_snd09.wav"
--#sound stub_snd10 "stub_snd10.wav"
--#sound stub_snd11 "stub_snd11.wav"
--#sound stub_snd12 "stub_snd12.wav"
--#sound stub_snd13 "stub_snd13.wav"
--#sound stub_snd14 "stub_snd14.wav"
--#sound stub_snd15 "stub_snd15.wav"
--#sound stub_snd16 "stub_snd16.wav"
--#sound stub_snd17 "stub_snd17.wav"
--#include "../../lib/audio.lua"

function main()
    ioports.gpu.clear("black")

    -- === Test 1: constants from audio.h ===
    number_channels_const  = sound_channels    -- 16
    number_stopped_const   = channel_stopped   -- 0x40 = 64
    number_paused_const    = channel_paused    -- 0x41 = 65
    number_playing_const   = channel_playing   -- 0x42 = 66

    -- === Test 2: fresh channel defaults, read BEFORE any writes ===
    number_chsound_none   = ioports.spu.chansound  -- -1: nothing assigned
    number_state_ch0      = get_channel_state(0)   -- 64: stopped
    number_state_ch15     = get_channel_state(15)  -- 64: last channel too
    boolean_state_stopped = (get_channel_state(3) == channel_stopped)
    number_speed_default  = get_channel_speed(5)   -- 1: normal speed
    number_pos_default    = get_channel_position(5) -- 0: at sound start

    -- === Test 3: set_channel_position / get_channel_position round ===
    -- === trip. set_channel_* follow audio.h's select-then-act shape: ===
    -- === they take only the value and act on the SELECTED channel, so ===
    -- === channel 2 is selected first ===
    select_channel(2)
    set_channel_position(100)
    number_pos_roundtrip = get_channel_position(2)  -- 100

    -- === Test 4: assign_channel_sound -- selects, then assigns ===
    assign_channel_sound(4, 9)
    number_assigned_ch    = ioports.spu.channel   -- 4 (selected as a side effect)
    number_assigned_sound = ioports.spu.chansound -- 9

    -- === Test 5: play_sound_in_channel -- same writes plus Play ===
    play_sound_in_channel(5, 3)
    number_psch_ch    = ioports.spu.channel   -- 3
    number_psch_sound = ioports.spu.chansound -- 5

    -- === Test 6: play_sound -- searches for a stopped channel ===
    number_playsound_ch    = play_sound(17)      -- 0: first stopped channel
    number_playsound_sound = ioports.spu.chansound  -- 17: assigned there

    -- === Test 7: playback commands -- smoke calls, nothing is ===
    -- === scraped after them. The set_channel_* calls select their ===
    -- === channel first, per the select-then-act convention ===
    play_channel(6)
    pause_channel(6)
    stop_channel(6)
    pause_all_channels()
    resume_all_channels()
    stop_all_channels()
    select_channel(6)
    set_channel_volume(0.5)
    set_channel_speed(1.5)
    set_channel_loop(true)

    print(10, 0,   "--- SPU channels/playback unit test ---")
    print(10, 20,  "channels/stopped/paused/playing: " .. number_channels_const
                   .. "/" .. number_stopped_const
                   .. "/" .. number_paused_const
                   .. "/" .. number_playing_const)
    print(10, 40,  "state ch0/ch15: " .. number_state_ch0
                   .. "/" .. number_state_ch15)
    print(10, 60,  "speed/pos defaults: " .. number_speed_default
                   .. "/" .. number_pos_default)
    print(10, 80,  "play_sound(17) -> channel " .. number_playsound_ch
                   .. " with sound " .. number_playsound_sound)
end

--[[
=== EXPECTED OUTPUT ===

number_channels_const: 16.0000
number_stopped_const: 64.0000
number_paused_const: 65.0000
number_playing_const: 66.0000
number_chsound_none: -1.0000
number_state_ch0: 64.0000
number_state_ch15: 64.0000
boolean_state_stopped: true
number_speed_default: 1.0000
number_pos_default: 0.0000
number_pos_roundtrip: 100.0000
number_assigned_ch: 4.0000
number_assigned_sound: 9.0000
number_psch_ch: 3.0000
number_psch_sound: 5.0000
number_playsound_ch: 0.0000
number_playsound_sound: 17.0000

--]]
