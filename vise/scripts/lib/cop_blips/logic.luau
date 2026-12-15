--!strict
-- cop-blips: the decisions, free of the game, so they can be tested anywhere.
-- Port of ../../../../logic.h (the ViceHook version); keep the two in step.

local Logic = {}

local TWO_32 = 4294967296

-- The game's 32-bit name hash (Jenkins one-at-a-time over the lowercased name).
function Logic.joaat(name: string): number
	local lower = string.lower(name)
	local h = 0
	for i = 1, #lower do
		h = (h + string.byte(lower, i)) % TWO_32
		h = (h + bit32.lshift(h, 10)) % TWO_32
		h = bit32.bxor(h, bit32.rshift(h, 6))
	end
	h = (h + bit32.lshift(h, 3)) % TWO_32
	h = bit32.bxor(h, bit32.rshift(h, 11))
	h = (h + bit32.lshift(h, 15)) % TWO_32
	return h
end

-- Relationship groups, by their names in the game's data/relationships.meta.
Logic.REL_COP = Logic.joaat("COP")

-- Groups marked as enemies even out of combat (stealth): every gang, ambient criminals,
-- and the groups relationships.meta sets to hate the player.
local HOSTILE_GROUP_NAMES = {
	"REL_GANG", "REL_GANG_KOLT_AND_ASSOCIATES", "REL_GANG_FAP", "REL_GANG_KINGFISHERS",
	"REL_GANG_M7", "REL_GANG_CASHCITY", "REL_GANG_LA_POLILLA_NEGRA", "REL_GANG_GUARDIA",
	"REL_GANG_GRAVELLIS", "REL_GANG_RUSSIANMAFIA", "REL_GANG_PTT", "REL_GANG_FINAL_CHAPTER",
	"REL_GANG_3AM_CLUB", "REL_GANG_SAN_4_SAN", "REL_PILL_GANG", "REL_BILL_MAFIA",
	"REL_PLAYER_ENEMY", "CRIMINAL_PLAYER_ENEMY", "REL_HATE_ALL_PEDS", "CRIMINAL",
}
local hostile_groups: { [number]: boolean } = {}
for _, name in HOSTILE_GROUP_NAMES do
	hostile_groups[Logic.joaat(name)] = true
end

export type Kind = "none" | "cop" | "enemy"

-- Cops by relationship group; enemies by a gang or hostile group, or by fighting the player.
-- `down`: dead, dying or incapacitated; such peds get no blip.
function Logic.classify(down: boolean, relationship_group: number, in_combat_with_player: boolean): Kind
	if down then
		return "none"
	end
	if relationship_group == Logic.REL_COP then
		return "cop"
	end
	if hostile_groups[relationship_group] or in_combat_with_player then
		return "enemy"
	end
	return "none"
end

-- The managed array GET_PED_NEARBY_PEDS hands back (RAGE 9 scrArray): qword 2 of the
-- header is the count, 16-byte handles start at byte 0x28.
Logic.MOST_PEDS = 512
local HEADER_BYTES = 0x18
local COUNT_AT = 0x10
local HANDLES_AT = 0x28
local HANDLE_BYTES = 16
local LOWEST_ADDRESS = 0x10000
local NO_HANDLE = string.rep("\0", HANDLE_BYTES)

-- The live handles in the array at `address`, at most `cap`; nil for a bad array.
-- `read(address, bytes)` returns a buffer of those bytes, or nil when unreadable.
function Logic.decode_ped_array(address: number, read: (number, number) -> buffer?, cap: number): { string }?
	if address < LOWEST_ADDRESS then
		return nil
	end
	local header = read(address, HEADER_BYTES)
	if not header then
		return nil
	end
	-- Counts above 2^32 are refused below, so the high half only has to be zero.
	local count = buffer.readu32(header, COUNT_AT)
	if buffer.readu32(header, COUNT_AT + 4) ~= 0 or count > Logic.MOST_PEDS then
		return nil
	end
	local handles = {}
	for i = 0, count - 1 do
		if #handles >= cap then
			break
		end
		local cell = read(address + HANDLES_AT + i * HANDLE_BYTES, HANDLE_BYTES)
		if not cell then
			break
		end
		local handle = buffer.readstring(cell, 0, HANDLE_BYTES)
		if handle ~= NO_HANDLE then
			table.insert(handles, handle)
		end
	end
	return handles
end

-- An address held in the first 8 bytes of `b` (little endian), as a Luau number.
-- User-space addresses are below 2^47, so the double holds them exactly.
function Logic.read_address(b: buffer): number
	return buffer.readu32(b, 0) + buffer.readu32(b, 4) * TWO_32
end

return Logic
