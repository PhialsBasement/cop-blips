-- Tests of cop-blips' VISE logic. Run: luau vise/tests/logic.test.luau
local Logic = require("../scripts/lib/cop_blips/logic")

local failures = 0
local function check(ok: boolean, what: string)
	print((if ok then "PASS  " else "FAIL  ") .. what)
	if not ok then failures += 1 end
end

local function name_hashes_match_the_games()
	-- Group hashes the game's scripts and the ViceHook build's log show.
	check(Logic.joaat("COP") == 0xA49E591C, "joaat(COP) is the cop relationship group")
	check(Logic.joaat("REL_GANG_KOLT_AND_ASSOCIATES") == 0xCC7D7358, "joaat(REL_GANG_KOLT_AND_ASSOCIATES), a group scripts set")
	check(Logic.joaat("CRIMINAL") == 0xB94FC338, "joaat(CRIMINAL), the group seen most in the gang area")
	check(Logic.joaat("COLOR_RED") == 0x333FC632, "joaat(COLOR_RED), a hash with the top bit set")
	check(Logic.joaat("color_red") == Logic.joaat("COLOR_RED"), "the hash ignores case")
end

local function cops_and_enemies_get_blips()
	local civilian_group = Logic.joaat("GEN_POP")
	check(Logic.classify(false, Logic.REL_COP, false) == "cop", "a cop is a cop, fighting or not")
	check(Logic.classify(false, Logic.REL_COP, true) == "cop", "a cop fighting the player stays blue, not red")
	check(Logic.classify(false, Logic.joaat("REL_GANG_M7"), false) == "enemy", "a gang member in stealth, not fighting, is red")
	check(Logic.classify(false, Logic.joaat("CRIMINAL"), false) == "enemy", "an ambient criminal is red")
	check(Logic.classify(false, civilian_group, true) == "enemy", "anyone else fighting the player is red")
	check(Logic.classify(false, civilian_group, false) == "none", "a calm civilian gets no blip")
	check(Logic.classify(false, Logic.joaat("TOURIST_YOUNG"), false) == "none", "a tourist gets no blip")
	local down = true -- dead, dying or incapacitated alike
	check(Logic.classify(down, Logic.REL_COP, false) == "none", "a downed cop gets no blip")
	check(Logic.classify(down, Logic.joaat("CRIMINAL"), true) == "none", "an incapacitated criminal still fighting gets no blip")
end

-- Fake game memory: one array at ARRAY_AT, built like the game's (count at +0x10, handles at +0x28).
local ARRAY_AT = 0x200000
local memory: buffer = buffer.create(0)
local function fake_read(address: number, bytes: number): buffer?
	local offset = address - ARRAY_AT
	if offset < 0 or offset + bytes > buffer.len(memory) then return nil end
	local out = buffer.create(bytes)
	buffer.copy(out, 0, memory, offset, bytes)
	return out
end
local function make_array(count: number, handles: { string })
	memory = buffer.create(0x28 + #handles * 16)
	buffer.writeu32(memory, 0x10, count)
	for i, h in handles do
		buffer.writestring(memory, 0x28 + (i - 1) * 16, h)
	end
end

local function the_ped_array_decodes()
	local a = string.rep("\x11", 16)
	local b = "\x33" .. string.rep("\0", 14) .. "\x44"
	local empty = string.rep("\0", 16)
	make_array(3, { a, empty, b })
	local peds = Logic.decode_ped_array(ARRAY_AT, fake_read, 8)
	check(peds ~= nil and #peds == 2 and peds[1] == a and peds[2] == b, "three slots, one empty: the two handles")
	local capped = Logic.decode_ped_array(ARRAY_AT, fake_read, 1)
	check(capped ~= nil and #capped == 1, "the cap holds")
	check(Logic.decode_ped_array(0, fake_read, 8) == nil, "a null array is refused")
	make_array(Logic.MOST_PEDS + 1, {})
	check(Logic.decode_ped_array(ARRAY_AT, fake_read, 8) == nil, "an absurd count is refused")
	make_array(5, { a })
	local short = Logic.decode_ped_array(ARRAY_AT, fake_read, 8)
	check(short ~= nil and #short == 1, "a count past readable memory stops at the end")
end

local function addresses_read_whole()
	local cell = buffer.create(8)
	local address = 0x7FF6_1234_5678 -- a typical 47-bit user-space address
	buffer.writeu32(cell, 0, address % 4294967296)
	buffer.writeu32(cell, 4, address // 4294967296)
	check(Logic.read_address(cell) == address, "an out-pointer reads back as the same address")
end

name_hashes_match_the_games()
cops_and_enemies_get_blips()
the_ped_array_decodes()
addresses_read_whole()
print(string.format("%s: %d failed", if failures > 0 then "FAILED" else "ok", failures))
if failures > 0 then error("tests failed") end
