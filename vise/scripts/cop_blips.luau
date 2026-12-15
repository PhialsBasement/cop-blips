--!strict
-- cop-blips for VISE: small minimap blips on cops (blue) and on gang members and anyone
-- fighting the player (red). Dead, dying and incapacitated peds get none.

local Logic = require("cop_blips/logic")

-- Settings.
local SHOW_COPS = true
local SHOW_ENEMIES = true
local BLIP_SCALE = 0.5
local UPDATE_EVERY_SECONDS = 0.25

-- Blip definitions from the game's data/ui/loose/map/data/blip_data (data.rpf).
-- The person style scripts give most entity blips; its dot colour is layer 0.
local PERSON_STYLE = 0x811F9939
-- Modifiers whose only component sets colour layer 0.
local MODIFIER = {
	cop = 0x2262B668, -- COLOR_BLUE
	enemy = 0x291894AD, -- COLOR_RED, the one the game's scripts add
}
-- The entity's blip slot every script call names; a key of 0 makes no blip.
local ENTITY_BLIP_SLOT = 0xEA2BE367
local MOST_TRACKED = 256
local STATS_EVERY_SECONDS = 10

local call = vise.native.call

type Tracked = { blip: number, kind: Logic.Kind, seen: boolean }
local tracked: { [string]: Tracked } = {}
local tracked_count = 0

local stats = { passes = 0, list_failed = 0, peds = 0, down = 0, cops = 0, enemies = 0, added = 0, refused = 0 }

local function log(message: string)
	vise.log("cop-blips: " .. message)
end

-- Blips -----------------------------------------------------------------------

local function remove_blip(blip: number)
	local cell = buffer.create(8)
	buffer.writei32(cell, 0, blip)
	pcall(call, "MAP::REMOVE_BLIP", "buf->", cell)
end

-- A blip on the ped, made as the game's scripts make theirs, then coloured. 0 if refused.
local function add_blip(ped: string, kind: Logic.Kind): number
	local ok, blip = pcall(call, "MAP::BLIP_ADD_FOR_ENTITY", "u32,h,u32,i32,v3,b->i32",
		PERSON_STYLE, ped, ENTITY_BLIP_SLOT, 0, 0, 0, 0, true)
	if not ok or blip == 0 then
		return 0
	end
	pcall(call, "MAP::BLIP_ADD_MODIFIER", "i32,u32->b", blip, MODIFIER[kind])
	pcall(call, "HUD::SET_BLIP_SCALE", "i32,f32->b", blip, BLIP_SCALE)
	return blip
end

local function blip_alive(blip: number): boolean
	local ok, exists = pcall(call, "MAP::DOES_BLIP_EXIST", "i32->b", blip)
	return ok and exists == true
end

-- Peds ------------------------------------------------------------------------

local function nearby_peds(player: string): { string }?
	local out = buffer.create(8)
	if not pcall(call, "PED::GET_PED_NEARBY_PEDS", "h,buf,i32->", player, out, -1) then
		return nil
	end
	return Logic.decode_ped_array(Logic.read_address(out), vise.memory.read, MOST_TRACKED)
end

local function bool_native(name: string, sig: string, ...: any): boolean
	local ok, result = pcall(call, name, sig, ...)
	return ok and result == true
end

local function kind_of(ped: string, player: string): Logic.Kind
	if not bool_native("ENTITY::DOES_ENTITY_EXIST", "h->b", ped) then
		return "none"
	end
	local down = bool_native("PED::IS_PED_DEAD_OR_DYING", "h,b->b", ped, true)
		or bool_native("PED::WAS_PED_KNOCKED_OUT", "h->b", ped) -- _IS_PED_INCAPACITATED
	local ok, group = pcall(call, "PED::GET_PED_RELATIONSHIP_GROUP_HASH", "h->u32", ped)
	local fighting = bool_native("PED::IS_PED_IN_COMBAT", "h,h->b", ped, player)
	local kind = Logic.classify(down, if ok then group else 0, fighting)
	if down then stats.down += 1 end
	if kind == "cop" then stats.cops += 1 end
	if kind == "enemy" then stats.enemies += 1 end
	if (kind == "cop" and not SHOW_COPS) or (kind == "enemy" and not SHOW_ENEMIES) then
		return "none"
	end
	return kind
end

-- Gives the ped the blip its kind needs, unless it already has it.
local function mark(ped: string, kind: Logic.Kind)
	local t = tracked[ped]
	if t and t.kind == kind and t.blip ~= 0 and blip_alive(t.blip) then
		t.seen = true
		return
	end
	if not t then
		if tracked_count >= MOST_TRACKED then
			return
		end
		t = { blip = 0, kind = kind, seen = false }
		tracked[ped] = t
		tracked_count += 1
	end
	if t.blip ~= 0 then
		remove_blip(t.blip)
	end
	t.blip = add_blip(ped, kind)
	t.kind = kind
	t.seen = t.blip ~= 0
	if t.blip ~= 0 then stats.added += 1 else stats.refused += 1 end
end

-- Drops every tracked ped not marked this pass, and its blip.
local function drop_unseen()
	for ped, t in tracked do
		if not t.seen then
			if t.blip ~= 0 then remove_blip(t.blip) end
			tracked[ped] = nil
			tracked_count -= 1
		end
	end
end

-- One pass: blips for the cops and enemies near the player, none for anyone else.
local function update()
	local ok, player = pcall(call, "PLAYER::PLAYER_PED_ID", "->h")
	if not ok or not vise.native.handle_valid(player) then
		return
	end
	stats.passes += 1
	local peds = nearby_peds(player)
	if not peds then
		stats.list_failed += 1
		return
	end
	stats.peds += #peds
	for _, t in tracked do
		t.seen = false
	end
	for _, ped in peds do
		if ped == player then continue end
		local kind = kind_of(ped, player)
		if kind == "none" then continue end -- an earlier blip goes in drop_unseen
		mark(ped, kind)
	end
	drop_unseen()
end

local function log_stats()
	log(string.format("last %d passes: lists failed %d, peds %d, down %d, cops %d, enemies %d, blips made %d, refused %d, alive %d",
		stats.passes, stats.list_failed, stats.peds, stats.down, stats.cops, stats.enemies, stats.added, stats.refused, tracked_count))
	for key in stats do
		stats[key] = 0
	end
end

local since_update = 0
local since_stats = 0

vise.on_tick(function(dt: number)
	since_update += dt
	since_stats += dt
	if since_update < UPDATE_EVERY_SECONDS then
		return
	end
	since_update = 0
	update()
	if since_stats >= STATS_EVERY_SECONDS then
		since_stats = 0
		log_stats()
	end
end)

vise.on_unload(function(reason)
	if reason == "shutdown" then
		return -- natives are unavailable, and the game is closing anyway
	end
	for _, t in tracked do
		if t.blip ~= 0 then remove_blip(t.blip) end
	end
	tracked = {}
	tracked_count = 0
end)

log(string.format("on: style 0x%08x, cop modifier 0x%08x, enemy modifier 0x%08x, scale %.2f, every %.2f s",
	PERSON_STYLE, MODIFIER.cop, MODIFIER.enemy, BLIP_SCALE, UPDATE_EVERY_SECONDS))
