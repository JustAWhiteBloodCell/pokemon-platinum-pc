-- The player on the field (docs/re/field-movement.md): turning, walking and running on the tile grid, blocked by the
-- permission word, the height of the ground, and warps. Every rule here is ours, from the specs; which parts the
-- harness has shown and which are still guesses is in field-movement.md.
--
-- The world answers through host functions (src/sim/field.cpp): permission(zone, x, z), height(zone, x, z, y),
-- zone_at(zone, x, z), warp_at(zone, x, z), warp_zone/warp_arrival/warp_x/warp_z(zone, warp), is_water(behaviour).

local STAND, TURN, WALK, RUN, BUMP, HOP, PUSH = 0, 1, 2, 3, 4, 5, 6
local ON_FOOT, SURFING = 0, 2
local UP, DOWN, LEFT, RIGHT = 0, 1, 2, 3
local NONE, NO_HEIGHT = -1, -2147483648
local ELSEWHERE = 0xFFF
local NOBODY, BOULDER = 0, 2  -- the input's beside0-beside3: who stands on the tile beside, by direction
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

-- Water: tiles a walker cannot enter and a surfer can (field-movement.md, Surfing).
local function water(zone, x, z)
	local p = permission(zone, x, z)
	return p ~= NONE and is_water(p & 0xFF) == 1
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

-- The warp on the player's tile: one a script moved (command 394) stands on its new tile only. Moved ones are looked
-- at first; the game's order where two warps share a tile is not known.
local MOVED = 8
local function warp_here(state, input)
	local tile = state.x | state.z << 16
	for w = 0, MOVED - 1 do
		if input["moved" .. w] == tile then return w end
	end
	local w = warp_at(state.zone, state.x, state.z)
	if w ~= NONE and w < MOVED and input["moved" .. w] ~= NONE then return NONE end
	return w
end

-- A warp a script sent elsewhere (command 645) leads to the zone it was given, from the same arrival.
local function follow(state, input, w)
	local sent = w <= 3 and input["warp" .. w] or NONE
	local target = sent ~= NONE and sent or warp_zone(state.zone, w)
	if target == ELSEWHERE then return end  -- back where the player came from: not followed yet
	local arrival = warp_arrival(state.zone, w)
	state.x = warp_x(target, arrival)
	state.z = warp_z(target, arrival)
	state.zone = target
	settle(state)
end

-- On a new tile: the zone of its cell, the ground's height, and its warp unless it is one taken by walking off.
local function arrive(state, input)
	state.zone = zone_at(state.zone, state.x, state.z)
	settle(state)
	local w = warp_here(state, input)
	if w == NONE or EXITS[behaviour(state.zone, state.x, state.z)] ~= nil then return end
	follow(state, input, w)
end

-- The animation counter (docs/design/play.md, "Which frame, when"; tools/harness/character_cycle.py): the frame within
-- the facing's 16-frame walk sequence, or 16 + the frame within the run sequence. The game's objects tick every other
-- frame; on the odd frames of a motion a walk or run adds 1 (8 a walk, 4 a run), a turn 4 up to 8, and a bump 1 on
-- every fourth frame (8 a bump).
local RUNNING = 16

-- Standing: a walk keeps a whole half of its sequence; a run goes back to the walk's at its start
-- (tools/harness/character_cycle.py). A walk straight after a run takes the same rule, which is not measured (O31).
local function walking(cycle)
	if cycle >= RUNNING then return 0 end
	return cycle // 8 * 8
end

local function advance(state)
	local m, f = state.motion, state.frame
	if (m == WALK or m == RUN) and f % 2 == 1 then
		local base = state.cycle - state.cycle % RUNNING
		state.cycle = base + (state.cycle + 1) % RUNNING
	elseif m == TURN and f % 2 == 1 and state.cycle < 8 then
		state.cycle = state.cycle + 4
	elseif m == BUMP and f % 4 == 3 then
		state.cycle = (state.cycle + 1) % RUNNING
	end
end

local function begin(state, motion, frames)
	if motion == TURN then
		state.cycle = 0
	elseif motion == RUN and state.cycle < RUNNING then
		state.cycle = RUNNING + state.cycle // 4 * 4  -- the place in the stride is kept
	elseif (motion == WALK or motion == BUMP) and state.cycle >= RUNNING then
		state.cycle = 0  -- the frame between two held steps keeps the stride: STAND is not here
	end
	state.motion = motion
	state.frame = 0
	state.length = frames
end

function step(state, input)
	state.frames = state.frames + 1
	if state.motion == HOP and state.length == 0 then
		state.length = FRAMES.mount  -- the hop a script began (192)
	end
	if state.motion ~= STAND then
		state.frame = state.frame + 1
		advance(state)
		if state.frame < state.length then return end
		local moved = state.motion == WALK or state.motion == RUN or state.motion == HOP
		begin(state, STAND, 0)
		if moved then
			state.x = state.x + DX[state.facing]
			state.z = state.z + DZ[state.facing]
			arrive(state, input)
		end
		return
	end
	-- Off the water the frame after a hop to the bank ends.
	if state.ride == SURFING and not water(state.zone, state.x, state.z) then
		state.ride = ON_FOOT
	end
	-- The field reads the pad every other frame (field-movement.md, Timings): a press held only on an odd frame is not
	-- seen. Motions last an even number of frames from decision to decision, so decisions stay on even frames.
	if state.frames % 2 == 1 then return end
	local dir = direction(input)
	if dir == nil then
		state.cycle = walking(state.cycle)
		return
	end
	if dir ~= state.facing then
		state.facing = dir
		begin(state, TURN, FRAMES.turn)
		return
	end
	local w = warp_here(state, input)
	if w ~= NONE and EXITS[behaviour(state.zone, state.x, state.z)] == dir then
		-- How long the exit takes (the fade) is not modelled yet: the player is moved at once (O25).
		follow(state, input, w)
		return
	end
	local tx, tz = state.x + DX[dir], state.z + DZ[dir]
	-- Who stands there (field-movement.md, Strength): a person blocks; a boulder moves on with Strength when the tile
	-- past it is open.
	local who = input["beside" .. dir]
	local open = not blocked(state.zone, tx + DX[dir], tz + DZ[dir])
	if who == BOULDER and input.strength == 1 and state.ride ~= SURFING and open then
		begin(state, PUSH, FRAMES.push)
		return
	end
	if who ~= NOBODY then
		begin(state, BUMP, FRAMES.bump)
		return
	end
	if state.ride == SURFING then
		-- Surfing ignores the running shoes; a step onto land is the hop back to the bank.
		if blocked(state.zone, tx, tz) then
			begin(state, BUMP, FRAMES.bump)
		elseif water(state.zone, tx, tz) then
			begin(state, WALK, FRAMES.surf)
		else
			begin(state, HOP, FRAMES.hop)
		end
	elseif blocked(state.zone, tx, tz) or water(state.zone, tx, tz) then
		begin(state, BUMP, FRAMES.bump)
	elseif input.run == 1 then
		begin(state, RUN, FRAMES.run)
	else
		begin(state, WALK, FRAMES.walk)
	end
end
