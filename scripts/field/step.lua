-- The player on the field (docs/re/field-movement.md): turning, walking and running on the tile grid, blocked by the
-- permission word, the height of the ground, and warps. Every rule here is ours, from the specs; which parts the
-- harness has shown and which are still guesses is in field-movement.md.
--
-- The world answers through host functions (src/sim/field.cpp): permission(zone, x, z), height(zone, x, z, y),
-- zone_at(zone, x, z), warp_at(zone, x, z), warp_zone/warp_arrival/warp_x/warp_z(zone, warp).

local STAND, TURN, WALK, RUN, BUMP = 0, 1, 2, 3, 4
local UP, DOWN, LEFT, RIGHT = 0, 1, 2, 3
local NONE, NO_HEIGHT = -1, -2147483648
local ELSEWHERE = 0xFFF
local BLOCKED = 0x8000  -- bit 15 of the permission word (maps.md: a guess)
-- Tiles whose warp is taken by walking off them in one direction, not by stepping on: the exit mat (down) and the two
-- kinds of stairs (field-movement.md, Warps: confirmed for the mat, likely for the stairs).
local EXITS = { [0x65] = DOWN, [0x5E] = RIGHT, [0x5F] = LEFT }  -- behaviour -> the direction that takes the warp

local DX = { [UP] = 0, [DOWN] = 0, [LEFT] = -1, [RIGHT] = 1 }
local DZ = { [UP] = -1, [DOWN] = 1, [LEFT] = 0, [RIGHT] = 0 }

-- The pad's direction when several are held: up, then down, then left, then right (field-movement.md, confirmed).
-- The input carries one value an axis, so up with down and left with right must come here as up and left.
local function direction(input)
	if input.dz < 0 then return UP end
	if input.dz > 0 then return DOWN end
	if input.dx < 0 then return LEFT end
	if input.dx > 0 then return RIGHT end
	return nil
end

-- A warp's tile can be entered even when its bit 15 is set (a guess: 198 of the ROM's 1,213 warps sit on such
-- tiles, doors among them).
local function blocked(zone, x, z)
	local p = permission(zone, x, z)
	if p == NONE then return true end
	return (p & BLOCKED) ~= 0 and warp_at(zone, x, z) == NONE
end

local function settle(state)
	local y = height(state.zone, state.x, state.z, state.y)
	if y ~= NO_HEIGHT then state.y = y end
end

local function behaviour(zone, x, z)
	local p = permission(zone, x, z)
	if p == NONE then return NONE end
	return p & 0xFF
end

local function follow(state, w)
	local target = warp_zone(state.zone, w)
	if target == ELSEWHERE then return end  -- back where the player came from: not followed yet
	local arrival = warp_arrival(state.zone, w)
	state.x = warp_x(target, arrival)
	state.z = warp_z(target, arrival)
	state.zone = target
	settle(state)
end

-- On a new tile: the zone of its cell, the ground's height, and its warp unless it is one taken by walking off.
local function arrive(state)
	state.zone = zone_at(state.zone, state.x, state.z)
	settle(state)
	local w = warp_at(state.zone, state.x, state.z)
	if w == NONE or EXITS[behaviour(state.zone, state.x, state.z)] ~= nil then return end
	follow(state, w)
end

local function begin(state, motion, frames)
	state.motion = motion
	state.frame = 0
	state.length = frames
end

function step(state, input)
	state.frames = state.frames + 1
	if state.motion ~= STAND then
		state.frame = state.frame + 1
		if state.frame < state.length then return end
		local moved = state.motion == WALK or state.motion == RUN
		begin(state, STAND, 0)
		if moved then
			state.x = state.x + DX[state.facing]
			state.z = state.z + DZ[state.facing]
			arrive(state)
		end
		return
	end
	-- The field reads the pad every other frame (field-movement.md, Timings): a press held only on an odd frame is not
	-- seen. Motions last an even number of frames from decision to decision, so decisions stay on even frames.
	if state.frames % 2 == 1 then return end
	local dir = direction(input)
	if dir == nil then return end
	if dir ~= state.facing then
		state.facing = dir
		begin(state, TURN, FRAMES.turn)
		return
	end
	local w = warp_at(state.zone, state.x, state.z)
	if w ~= NONE and EXITS[behaviour(state.zone, state.x, state.z)] == dir then
		-- How long the exit takes (the fade) is not modelled yet: the player is moved at once (O25).
		follow(state, w)
		return
	end
	if blocked(state.zone, state.x + DX[dir], state.z + DZ[dir]) then
		begin(state, BUMP, FRAMES.bump)
	elseif input.run == 1 then
		begin(state, RUN, FRAMES.run)
	else
		begin(state, WALK, FRAMES.walk)
	end
end
