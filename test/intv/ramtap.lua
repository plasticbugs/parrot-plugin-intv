-- ramtap.lua -- for tools/mame-compare/mame-dump.sh -lua: the
-- Intellivision's RAM each frame, read through the bus, for a system whose
-- driver gives Lua no save items (MAME's intvoice and intvecs: the
-- description can't name m_ram8 and m_ram16 there). At each frame's end,
-- as dump.lua's record: $0100-$01EF (the 8-bit RAM, a byte each) and
-- $0200-$035F (the 16-bit RAM, little-endian), 944 bytes a frame, to
-- RAM_OUT. The models write the same (test/intv/host.c -ram, src/main.c's
-- INTV_RAM), and test/intv/ramcmp.py compares them.
local out = assert(io.open(assert(os.getenv("RAM_OUT"), "ramtap.lua: RAM_OUT"), "wb"))
local s = manager.machine.devices[":maincpu"].spaces["program"]
local stop = emu.add_machine_stop_notifier(function() out:close() end)
return { stop = stop, frame = function(n)
    local t = {}
    for a = 0x100, 0x1ef do t[#t + 1] = string.char(s:read_u16(a) & 0xff) end
    for a = 0x200, 0x35f do
        local v = s:read_u16(a)
        t[#t + 1] = string.char(v & 0xff, v >> 8)
    end
    out:write(table.concat(t))
end }
