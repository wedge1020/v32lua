--#title "[v32lua] music.pause/resume/stop channel command unit test"
--@ Vircon32 Lua music.* Unit Test -- pause() / resume() / stop() command emission
--@ Self-checking coverage of the SPU command each form sends and the channel it
--@ selects, observed as the console shows them: through the state of the
--@ channels (SPU_ChannelState: stopped 64, paused 65, playing 66) and the
--@ selected channel. SPU_Command is write-only and SPU_ChannelState read-only,
--@ so states are only ever set up with play / pause / stop commands.
--@   pause  ()  PauseAllChannels       pause  (ch) PauseSelectedChannel
--@   resume ()  ResumeAllChannels      resume (ch) PlaySelectedChannel
--@   stop   ()  StopAllChannels        stop   (ch) StopSelectedChannel
--@ and, for a channel that is a variable, the run-time rules: nil means all
--@ channels, the number is truncated and clamped to 0-15.
--@
--@ REGRESSION: the dynamic-channel form once emitted "MOV R0, SPUCommand_..."
--@ -- the SPUCommand_* names are only valid as OUT operands, so the cart did
--@ not assemble (and no test used a variable channel, so nothing noticed).
--@
--@ resume(ch) sends Play ONLY to a channel whose state is PAUSED:
--@ PlayChannel() restarts a stopped channel and retriggers a playing one from
--@ position 0, which is not "resume".
--@
--@ The channels play the BIOS sound (no sound assigned); everything happens
--@ within one frame, so no channel runs out of sound while being looked at.

-- state of channel ch (leaves it selected)
function state_of(ch)
    ioports.spu.channel = ch
    return ioports.spu.state
end

function play(ch)
    ioports.spu.channel = ch
    ioports.spu.cmd("play")
end

-- channels 0, 2, 3, 4, 5, 7 and 15 playing, every other one stopped
function setup()
    ioports.spu.cmd("stopall")
    play(0)
    play(2)
    play(3)
    play(4)
    play(5)
    play(7)
    play(15)
    ioports.spu.channel = 1
end

-- the states of channels a and b as one number: 100 * a's + b's
function pair_of(a, b)
    local sa = state_of(a)
    return 100 * sa + state_of(b)
end

function test_music_channel_cmds()
    local live = 321

    -- === Tests 00-02: no channel -> the all-channels commands ===
    setup()
    music.pause()
    number_result00 = pair_of(0, 7)         -- 6565: both paused
    music.resume()
    number_result01 = pair_of(0, 7)         -- 6666: both playing
    music.stop()
    number_result02 = pair_of(0, 7)         -- 6464: both stopped
    __rawasm__("__debug02:")

    -- === Tests 03-05: literal channel -> that channel only ===
    setup()
    music.pause(3)
    number_result04 = ioports.spu.channel   -- 3
    number_result03 = pair_of(3, 7)         -- 6566
    setup()
    music.stop(5)
    number_result05 = pair_of(5, 7)         -- 6466
    __rawasm__("__debug05:")

    -- === Tests 06-08: VARIABLE channel (the form that did not assemble) ===
    local c4 = 4
    setup()
    music.pause(c4)
    number_result07 = ioports.spu.channel   -- 4
    number_result06 = pair_of(4, 7)         -- 6566
    music.stop(c4)
    number_result08 = pair_of(4, 7)         -- 6466
    __rawasm__("__debug08:")

    -- === Tests 09-10: nil variable -> all channels ===
    local cnil = nil
    setup()
    music.pause(cnil)
    number_result09 = pair_of(0, 7)         -- 6565
    music.stop(cnil)
    number_result10 = pair_of(0, 7)         -- 6464
    __rawasm__("__debug10:")

    -- === Tests 11-13: clamp and truncate ===
    local hi, lo, fr = 99, -5, 2.7
    setup()
    music.pause(hi)
    number_result11 = ioports.spu.channel   -- 15
    music.pause(lo)
    number_result12 = ioports.spu.channel   -- 0
    music.pause(fr)
    number_result13 = ioports.spu.channel   -- 2
    __rawasm__("__debug13:")

    -- === Tests 14-17: resume(ch) on a PAUSED channel -> Play ===
    setup()
    music.pause()
    music.resume(3)
    number_result14 = pair_of(3, 7)         -- 6665: only channel 3 resumed
    music.resume(c4)
    number_result16 = ioports.spu.channel   -- 4
    number_result15 = pair_of(4, 7)         -- 6665
    music.resume(cnil)                      -- nil -> ResumeAllChannels
    number_result17 = pair_of(0, 7)         -- 6666
    __rawasm__("__debug17:")

    -- === Tests 18-21: resume(ch) on a PLAYING or STOPPED channel -> no ===
    -- === command at all (Play would retrigger / restart it from 0)    ===
    setup()
    ioports.spu.channel = 3
    ioports.spu.chanpos = 100
    music.resume(3)
    number_result18 = ioports.spu.chanpos   -- 100: not retriggered
    music.stop()
    music.resume(3)
    music.resume(c4)
    number_result20 = ioports.spu.channel   -- 4: the channel was still selected
    number_result19 = pair_of(3, 4)         -- 6464: still stopped
    __rawasm__("__debug20:")

    -- === Test 21: caller state survives every form above ===
    number_result21 = live                  -- 321
    __rawasm__("__debug21:")
end

function main()
    test_music_channel_cmds()
end

--[[
=== EXPECTED OUTPUT ===
number_result00: 6565.0000
number_result01: 6666.0000
number_result02: 6464.0000
number_result03: 6566.0000
number_result04: 3.0000
number_result05: 6466.0000
number_result06: 6566.0000
number_result07: 4.0000
number_result08: 6466.0000
number_result09: 6565.0000
number_result10: 6464.0000
number_result11: 15.0000
number_result12: 0.0000
number_result13: 2.0000
number_result14: 6665.0000
number_result15: 6665.0000
number_result16: 4.0000
number_result17: 6666.0000
number_result18: 100.0000
number_result19: 6464.0000
number_result20: 4.0000
number_result21: 321.0000
]]
