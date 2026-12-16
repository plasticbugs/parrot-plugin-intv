-- speechtap.lua -- for tools/mame-compare/mame-dump.sh -lua: MAME's
-- Intellivoice, its SP0256's stream saved sample by sample (the sound
-- hook), and each write to its SPB640 ($0080-$0081) logged with the
-- machine's time, for test/intv/speech.py.
--   SPEECH_DEV   the SP0256's tag: ":voice:sp0256_speech" (intvoice) or
--                ":speech" (intvecs)
--   SPEECH_OUT   a folder: speech.f32 (MAME's floats, from sample 0) and
--                speech.log ("seconds attoseconds address data" a line)
local dev = os.getenv("SPEECH_DEV") or ":voice:sp0256_speech"
local dir = assert(os.getenv("SPEECH_OUT"), "speechtap.lua: SPEECH_OUT")
local log = assert(io.open(dir .. "/speech.log", "w"))
local f32 = assert(io.open(dir .. "/speech.f32", "wb"))
local space = manager.machine.devices[":maincpu"].spaces["program"]
local tap = space:install_write_tap(0x0080, 0x0081, "speech", function(offset, data, mask)
    local t = manager.machine.time
    log:write(string.format("%d %d %04x %04x\n", t.seconds, t.attoseconds, offset, data))
    return nil
end)
manager.machine.sounds[dev].hook = true
emu.register_sound_update(function(streams)
    local chans = streams[dev]
    if not chans then return end
    local buf = chans[1]
    local n = #buf
    for i = 1, n, 2000 do
        local j = math.min(i + 1999, n)
        f32:write(string.pack("<" .. string.rep("f", j - i + 1), table.unpack(buf, i, j)))
    end
end)
local stop = emu.add_machine_stop_notifier(function() log:close(); f32:close() end)
return { tap = tap, stop = stop }
