-- The player on the field (docs/re/field-movement.md): turning, walking and running on the tile grid, blocked by the
-- permission word, the height of the ground, and warps. Every rule here is ours, from the specs; which parts the
-- harness has shown and which are still guesses is in field-movement.md.
--
-- The world answers through host functions (src/sim/field.cpp): permission(zone, x, z), height(zone, x, z, y),
-- rise(zone, x, z, y, way), zone_at(zone, x, z), warp_at(zone, x, z, from), warp_zone/warp_arrival/warp_x/warp_z(zone, warp),
-- is_water(behaviour, on_bridge),
-- gym_blocks(zone, x, z, count), walkway_blocks(x, z, walkways), canalave_blocks(x, z, y).

local STAND, TURN, WALK, RUN, BUMP, HOP, PUSH, JUMP, SLIDE, SLOPE, ICE, LEAP, ICE_BACK, STRUGGLE, CAUGHT, SPIN =
	0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
local ON_FOOT, BIKE, SURFING = 0, 1, 2
local STEADY, SPEEDING = 0, 1  -- the bike's gears
local MOVING = 2  -- the steady gear's speed level while it moves, as the game keeps it
local TOP_SPEED = 3
-- Tiles where B does not switch the gear (the explainer's reading, field-movement.md, The bicycle).
local KEEPS_GEAR = { [0xD7] = true, [0xD8] = true }
local UP, DOWN, LEFT, RIGHT = 0, 1, 2, 3
local NONE, NO_HEIGHT = -1, -2147483648
local ELSEWHERE = 0xFFF
local NOBODY, BOULDER, SNOWBALL = 0, 2, 3  -- the input's beside0-beside3: who stands on the tile beside, by direction
local BLOCKED = 0x8000  -- bit 15 of the permission word (maps.md: a guess)
local BEHAVIOUR = 0xFF  -- the permission word's low byte: the tile's behaviour (maps.md)
local SENT_WARPS = 4  -- the warps command 645 can send elsewhere, the zone's first
local TILE_Z_SHIFT = 16  -- a moved warp's tile, x | z << 16
-- Tiles whose warp is taken by walking off them in one direction, not by stepping on: the exit mat (down), the two
-- kinds of stairs, and the side and lower exits 0x62, 0x6C (right), 0x63, 0x6D (left) and 0x6F (down)
-- (field-movement.md, Warps: confirmed for the mat and the side and lower exits, likely for the stairs).
local EXITS = {  -- behaviour -> the direction that takes the warp
	[0x65] = DOWN, [0x5E] = RIGHT, [0x5F] = LEFT,
	[0x62] = RIGHT, [0x6C] = RIGHT, [0x63] = LEFT, [0x6D] = LEFT, [0x6F] = DOWN,
}
-- A warp on a plain tile is never taken by stepping onto it (field-movement.md, Warps).
local PLAIN = 0
local DOOR = 0x69
-- Ledges: the tile is jumped over, two tiles in all, in the one direction it names, walking or on the bike
-- (field-movement.md, Ledges: confirmed for 0x3B down; the other three are the explainer's reading).
local LEDGES = { [0x3A] = UP, [0x3B] = DOWN, [0x39] = LEFT, [0x38] = RIGHT }  -- behaviour -> the way it is jumped
local LEDGE_TILES = 2  -- tiles a jump moves
-- The Distortion World's hop (distortion-world.md, The hop on 0x5A-0x5D; input distortion): facing such a tile the
-- way it names, the player leaps 3 tiles over it, blocked or not, in 24 frames (sim::distortion's kHopFrames).
local HOPS = { [0x5A] = UP, [0x5B] = DOWN, [0x5C] = LEFT, [0x5D] = RIGHT }
local HOP_TILES, HOP_FRAMES = 3, 23
-- Tiles a walker enters and the bike bumps into: deep grass (3) and the mud of 0xA4-0xA7 (field-movement.md, The
-- bicycle: confirmed for 3 and 0xA4, the rest the explainer's reading).
local NO_BIKE = { [0x03] = true, [0xA4] = true, [0xA5] = true, [0xA6] = true, [0xA7] = true }
-- Deep mud (field-movement.md, Deep mud): arriving on it holds the player until the fifth press of a direction they
-- do not face. state.mud is 0 free, else 1 + the presses so far.
local DEEP_MUD = { [0xA5] = true, [0xA7] = true }
local PRESSES_TO_FREE = 5
-- Slopes (field-movement.md, Slopes): facing down the player is carried down; facing up only the bike at its top
-- level with up held climbs, and anyone else slides back down a tile without turning.
local SLOPES = { [0xD9] = true, [0xDA] = true }
-- The Cycling Road's slope: with 201's bit (input.slope_ride), the bike with no direction held is pulled down a
-- tile at a time on these tiles (field-movement.md, The bicycle; script-commands/200-299.md, Command 201).
local PULLED = {}
for b = 0x71, 0x7D do PULLED[b] = true end
-- Ice (ice-and-snow.md): a step that ends on it goes on the way the player faces, a tile at a time, the pad
-- not read, until the way ahead is barred or the tile is no longer ice. The slide count is state.speed, as in the game.
local ICY = 0x20
local MOST_COUNT = 3
local OPPOSITE = { [UP] = DOWN, [DOWN] = UP, [LEFT] = RIGHT, [RIGHT] = LEFT }
-- Push tiles (field-movement.md, Push tiles): a step that ends on one sends the player its way, a tile at a time, the
-- pad not read, until the way on is barred; each push tile on the way gives a new way, and any other keeps it. The
-- player turns round as they go: state.speed is the way they move, and state.sliding whether they go on after the tile.
local PUSHES = { [0x40] = RIGHT, [0x41] = LEFT, [0x42] = UP, [0x43] = DOWN }
local QUARTER = { [UP] = LEFT, [LEFT] = DOWN, [DOWN] = RIGHT, [RIGHT] = UP }
local SPIN_TURNS = { [4] = true, [8] = true, [12] = true }  -- the frames of a tile that turn the player
local SPIN_LOOKS = 14  -- the frame that looks past the tile
-- Deep snow (ice-and-snow.md): a step begun on these tiles walks at their pace, running or not.
local SNOW = { [0xA1] = "walk", [0xA2] = "snow", [0xA3] = "deep_snow" }  -- behaviour -> its FRAMES entry
-- Bridges (field-movement.md, Bridges): stepping on an end puts the player on the bridge, until a tile that is none of
-- its deck's. On it the water under it does not count, and its narrow planks are ridden only on the bike and only along
-- them: 0x76-0x79 up and down, 0x7A-0x7D left and right. Under it the planks stop nobody.
local BRIDGE_END, FIRST_DECK, LAST_DECK = 0x70, 0x71, 0x7D
local ALONG_Z, ALONG_X = 1, 2
local BRIDGES = {}
for b = 0x76, 0x79 do BRIDGES[b] = ALONG_Z end
for b = 0x7A, 0x7D do BRIDGES[b] = ALONG_X end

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

-- The warp on a tile of the player's zone: one a script moved (command 394) stands on its new tile only. Moved ones are
-- looked at first; the game's order where two warps share a tile is not known.
local MOVED = 8
local function warp_on(zone, x, z, input)
	local tile = x | z << TILE_Z_SHIFT
	for w = 0, MOVED - 1 do
		if input["moved" .. w] == tile then return w end
	end
	-- A warp moved away is passed over: the zone's next one on the tile, if any, is the tile's.
	local w = warp_at(zone, x, z, 0)
	while w ~= NONE and w < MOVED and input["moved" .. w] ~= NONE do w = warp_at(zone, x, z, w + 1) end
	return w
end

-- A warp's tile can be entered even when its bit 15 is set (a guess: 198 of the ROM's 1,213 warps sit on such
-- tiles, doors among them); a warp a script moved away no longer opens its old tile (`confirmed` for Valley
-- Windworks' door, zone 200, before it opens: field-movement.md, Warps).
-- In the Eterna Gym, its grid for the input's count of turns blocks tiles as well (script-commands/700-799.md, Commands 713 and
-- 714), and in the Sunyshore Gym the walkways' rectangles for their rotation (field-movement.md, Walkways). In the
-- Canalave Gym the walls of the floor at height `y` take the place of the map's collision (map-blocks.md, Kind 3).
local function blocked(zone, x, z, input, y)
	if input.canalave == 1 then return canalave_blocks(x, z, y) == 1 end
	local p = permission(zone, x, z)
	if p == NONE or gym_blocks(zone, x, z, input.gym) == 1 then return true end
	if walkway_blocks(x, z, input.walkways) == 1 then return true end
	return (p & BLOCKED) ~= 0 and warp_on(zone, x, z, input) == NONE
end

-- Water: tiles a walker cannot enter and a surfer can (field-movement.md, Surfing).
local function water(state, x, z)
	local p = permission(state.zone, x, z)
	return p ~= NONE and is_water(p & BEHAVIOUR, state.on_bridge) == 1
end

-- The Pastoria Gym's water (field-movement.md, The Pastoria Gym), at the input's level, none where there is none: the
-- tiles of 0x56, 0x57 and 0x58 are entered only from the heights of levels 0, 1 and 2, and over its plane the ground
-- is the plane's height where the map has none, the map's where the plane is not above it, else the nearer of the two.
local WATER_GYM = 122
local LEVEL_HEIGHT = 0x20000  -- 32.0 a level
local LEVEL_OF = { [0x56] = 0, [0x57] = 1, [0x58] = 2 }  -- behaviour -> the level whose height may enter it
local PLANE_X0, PLANE_X1, PLANE_Z0, PLANE_Z1 = 1, 25, 2, 39  -- the plane's tiles, inclusive

local function water_level(state, input)
	if input.water == NONE or state.zone ~= WATER_GYM then return nil end
	return input.water
end

local function ground(state, input)
	-- In the Canalave Gym the player keeps the height a lift gives (map-blocks.md, Kind 3).
	if input.canalave == 1 then return state.y end
	local y = height(state.zone, state.x, state.z, state.y)
	local level = water_level(state, input)
	if level == nil or state.x < PLANE_X0 or state.x > PLANE_X1 or state.z < PLANE_Z0 or state.z > PLANE_Z1 then
		return y
	end
	local plane = level * LEVEL_HEIGHT
	if y == NO_HEIGHT then return plane end
	if plane <= y then return y end
	if math.abs(plane - state.y) < math.abs(y - state.y) then return plane end
	return y
end

local function settle(state, input)
	local y = ground(state, input)
	if y ~= NO_HEIGHT then state.y = y end
end

local function behaviour(zone, x, z)
	local p = permission(zone, x, z)
	if p == NONE then return NONE end
	return p & BEHAVIOUR
end

-- Tiles with walls on their sides (field-movement.md, Side walls): the ways out of the tile each stops, which are also
-- the sides no one comes in by.
local WALLS = {
	[0x30] = { [RIGHT] = true }, [0x31] = { [LEFT] = true }, [0x32] = { [UP] = true }, [0x33] = { [DOWN] = true },
	[0x34] = { [UP] = true, [RIGHT] = true }, [0x35] = { [UP] = true, [LEFT] = true },
	[0x36] = { [DOWN] = true, [RIGHT] = true }, [0x37] = { [DOWN] = true, [LEFT] = true },
	[0x49] = { [UP] = true, [DOWN] = true }, [0x4A] = { [LEFT] = true, [RIGHT] = true },
}

-- Whether a side wall stands between the player's tile and the one beside it, (x, z), whose behaviour is `there`.
local function walled(state, x, z, there)
	local here = behaviour(state.zone, state.x, state.z)
	for way = UP, RIGHT do
		if x == state.x + DX[way] and z == state.z + DZ[way] then
			return WALLS[here] ~= nil and WALLS[here][way] == true
				or WALLS[there] ~= nil and WALLS[there][OPPOSITE[way]] == true
		end
	end
	return false
end

-- A tile the player cannot enter as they go: a walker's blocks, and the bike's tiles above; a narrow bridge only
-- the bike enters. In the Distortion World's normal map water's behaviours do not stop a step: its void (0x15) is
-- floor (distortion-world.md, Planes; the game's test of its ground plates there is not made).
local function barred(state, x, z, input)
	local b = behaviour(state.zone, x, z)
	local level = LEVEL_OF[b]
	return blocked(state.zone, x, z, input, state.y) or walled(state, x, z, b) or input.distortion ~= 1 and water(state, x, z)
		or state.ride == BIKE and NO_BIKE[b] == true or state.ride ~= BIKE and state.on_bridge == 1 and BRIDGES[b] ~= nil
		or level ~= nil and water_level(state, input) ~= nil and state.y ~= level * LEVEL_HEIGHT
end

-- A direction across a narrow bridge, on it or onto it: the bike does nothing at all, not even turn.
local function across(state, dir)
	if state.on_bridge ~= 1 then return false end
	local along = (dir == UP or dir == DOWN) and ALONG_Z or ALONG_X
	local here = BRIDGES[behaviour(state.zone, state.x, state.z)]
	local there = BRIDGES[behaviour(state.zone, state.x + DX[dir], state.z + DZ[dir])]
	return here ~= nil and here ~= along or there ~= nil and there ~= along
end

-- The warp on the player's tile.
local function warp_here(state, input)
	return warp_on(state.zone, state.x, state.z, input)
end

-- A warp that leads back (zone ELSEWHERE) has this arrival: it goes to the return point, save section 6's record 3,
-- onto the record's warp, or with no warp to the zone's tile (0, 0): the game passes on only the zone and the warp
-- (field-movement.md, Warps that lead back).
local LEADS_BACK = 0x100
local NO_WARP = 0xFFFFFFFF
local NO_WARP_X, NO_WARP_Z = 0, 0
local WORD = 0x100000000  -- a record keeps the tile as a u32 word

-- A warp a script sent elsewhere (command 645) leads to the zone it was given, from the same arrival. Arriving on a
-- warp that leads back keeps the warp taken as the return point, as the game copies record 1 into record 3.
local function leads(state, input, w)
	local sent = w < SENT_WARPS and input["warp" .. w] or NONE
	local target = sent ~= NONE and sent or warp_zone(state.zone, w)
	local arrival = warp_arrival(state.zone, w)
	if target == ELSEWHERE then
		-- Another arrival there stops the game; a record that leads nowhere is not followed.
		if arrival ~= LEADS_BACK or can_land(state.back_zone, state.back_warp) == 0 then return nil end
		target, arrival = state.back_zone, state.back_warp
	end
	return target, arrival
end

local function follow(state, input, w)
	local target, arrival = leads(state, input, w)
	if target == nil then return end
	if arrival == NO_WARP then
		state.x, state.z, state.zone = NO_WARP_X, NO_WARP_Z, target
		settle(state, input)
		return
	end
	if warp_arrival(target, arrival) == LEADS_BACK then
		state.back_zone, state.back_warp, state.back_x, state.back_z = state.zone, w, state.x % WORD, state.z % WORD
		state.back_facing = state.facing
	end
	state.x = warp_x(target, arrival)
	state.z = warp_z(target, arrival)
	state.zone = target
	settle(state, input)
end

-- Takes a warp. With input.passages it is only asked for, in state.passing (field_parts.h, passingOf): the engine plays
-- the way out, and the step with input.through goes through it. `ahead`: a push at the door on the tile ahead.
local PASSING_ZONE, PASSING_DOOR = 16, 32
local WARP_WORD = 0xFFFF
local function take(state, input, w, ahead)
	if input.passages == 0 then
		follow(state, input, w)
		return
	end
	local target = leads(state, input, w)
	if target == nil then return end
	state.passing = w + 1 | target << PASSING_ZONE | (ahead and 1 or 0) << PASSING_DOOR
	state.speed = 0
	state.motion, state.frame, state.length = STAND, 0, 0
end

-- Whether a step trigger runs on the tile (input.trigger0-3, the tiles beside the player where one would): then the
-- trigger comes first and a warp there is not taken (field-movement.md, Step triggers).
local function triggered(state, input)
	local tile = state.x | state.z << TILE_Z_SHIFT
	for f = 0, 3 do
		if input["trigger" .. f] == tile then return true end
	end
	return false
end

-- On a new tile: the zone of its cell, the ground's height, and its warp unless it is one taken by walking off, it
-- stands on a plain tile, or a step trigger there runs first.
local function arrive(state, input)
	state.zone = zone_at(state.zone, state.x, state.z)
	settle(state, input)
	local on = behaviour(state.zone, state.x, state.z)
	if on == BRIDGE_END then
		state.on_bridge = 1
	elseif on < FIRST_DECK or on > LAST_DECK then
		state.on_bridge = 0
	end
	if DEEP_MUD[on] then state.mud = 1 end
	if triggered(state, input) then return end
	local w = warp_here(state, input)
	if w == NONE or EXITS[on] ~= nil or on == PLAIN then return end
	take(state, input, w, false)
end

-- The animation counter (docs/design/play.md, "Which frame, when"; tools/harness/character_cycle.py): the frame within
-- the facing's 16-frame walk sequence, or 16 + the frame within the run sequence. The game's objects tick every other
-- frame; on the odd frames of a motion a walk or run adds 1 (8 a walk, 4 a run), a turn 4 up to 8, and a bump 1 on
-- every fourth frame (8 a bump). A push adds a walk's 8 in its first 16 frames (tools/harness/boulder_looks.py).
local RUNNING = 16
local HALF = 8  -- a walk sequence's half: a stride
local TURN_STEP, RUN_STEP = 4, 4  -- a turn's step through the walk sequence; a run keeps the stride by fours
local PUSH_STRIDE = 16  -- the frames of a push the player's feet move in
local BUMP_TICK = 4  -- a bump adds 1 on the last frame of every four

-- Standing: a walk keeps a whole half of its sequence; a run goes back to the walk's at its start
-- (tools/harness/character_cycle.py). A walk straight after a run takes the same rule, which is not measured (O31).
local function walking(cycle)
	if cycle >= RUNNING then return 0 end
	return cycle // HALF * HALF
end

local function odd(state) return state.frame % 2 == 1 end

local function stride(state)
	if odd(state) then
		local base = state.cycle - state.cycle % RUNNING
		state.cycle = base + (state.cycle + 1) % RUNNING
	end
end

-- Each motion's frame of the counter; a motion not here leaves it.
local ADVANCE = {
	[WALK] = stride,
	[RUN] = stride,
	[JUMP] = stride,
	[SLIDE] = stride,
	[SLOPE] = stride,
	[SPIN] = stride,
	[TURN] = function(state)
		if odd(state) and state.cycle < HALF then state.cycle = state.cycle + TURN_STEP end
	end,
	[BUMP] = function(state)
		if state.frame % BUMP_TICK == BUMP_TICK - 1 then state.cycle = (state.cycle + 1) % RUNNING end
	end,
	[PUSH] = function(state)
		if state.frame < PUSH_STRIDE then stride(state) end
	end,
}

local function from_walk(state)
	if state.cycle >= RUNNING then state.cycle = 0 end  -- the frame between two held steps keeps the stride
end

-- The counter as each motion begins; a motion not here keeps it (STAND among them).
local BEGIN = {
	[TURN] = function(state) state.cycle = 0 end,
	[RUN] = function(state)
		if state.cycle < RUNNING then state.cycle = RUNNING + state.cycle // RUN_STEP * RUN_STEP end  -- the stride kept
	end,
	[WALK] = from_walk,
	[BUMP] = from_walk,
	[PUSH] = from_walk,
}

local function advance(state)
	local f = ADVANCE[state.motion]
	if f then f(state) end
end

local function begin(state, motion, frames)
	local f = BEGIN[motion]
	if f then f(state) end
	state.motion = motion
	state.frame = 0
	state.length = frames
end

-- A bike's step from standing, by gear: the steady gear moves at one speed; the other starts slow and speeds up a level
-- a tile to the top (field-movement.md, The bicycle).
local function pedal(state)
	if state.gear == STEADY then
		state.speed = MOVING
		begin(state, WALK, FRAMES.bike)
	else
		begin(state, WALK, FRAMES.bike_speed[state.speed])
		state.speed = math.min(state.speed + 1, TOP_SPEED)
	end
end

-- No direction held on the bike: the speeding gear rolls on a tile a level, slowing, until it is below MOVING; the
-- steady gear stops at once.
local function coast(state, input)
	if state.gear == SPEEDING and state.speed >= MOVING then
		state.speed = state.speed - 1
		local tx, tz = state.x + DX[state.facing], state.z + DZ[state.facing]
		if not barred(state, tx, tz, input) and input["beside" .. state.facing] == NOBODY then
			begin(state, WALK, FRAMES.bike_speed[state.speed])
			return
		end
	end
	state.speed = 0
	state.cycle = walking(state.cycle)
end

-- What leaving a tile does to the slide count: 1 down its own slope, -1 up it, 0 when it is level, though the next
-- tile slopes (ice-and-snow.md, Rises).
local function fall(state)
	local up = rise(state.zone, state.x, state.z, state.y, state.facing)
	return up < 0 and 1 or up > 0 and -1 or 0
end

-- The ice's slide: on a tile the way the player faces, through a snowball with a count; back a tile where a rise is
-- barred or the count does not climb it. Returns whether it moved.
local function slide(state, input)
	local f = state.facing
	local tx, tz, bx, bz = state.x + DX[f], state.z + DZ[f], state.x - DX[f], state.z - DZ[f]
	local who = input["beside" .. f]
	local free = not barred(state, tx, tz, input) and (who == NOBODY or who == SNOWBALL and state.speed > 0)
	local change = fall(state)
	local count = state.speed + change
	state.speed = 0
	if free and count >= 0 then
		state.speed = math.min(count, MOST_COUNT)
		begin(state, ICE, FRAMES.ice[state.speed])
		return true
	end
	if change < 0 and not barred(state, bx, bz, input) and input["beside" .. OPPOSITE[f]] == NOBODY then
		begin(state, ICE_BACK, FRAMES.ice_back)
		return true
	end
	return false
end

local function spin(state, way)
	state.speed = way
	state.sliding = 1
	begin(state, SPIN, FRAMES.spin)
end

-- A frame of the push tiles' way, from the one after the step that landed on the first. Someone in the way, seen on a
-- tile's first frame, ends it there.
local function pushed(state, input)
	local way = state.speed
	if state.motion == CAUGHT then
		if state.frame < state.length then return end
		state.facing = way
		spin(state, way)
		return
	end
	if state.frame == 1 and input["beside" .. way] ~= NOBODY then
		state.facing, state.speed, state.sliding = way, 0, 0
		begin(state, STAND, 0)
		return
	end
	if SPIN_TURNS[state.frame] then state.facing = QUARTER[state.facing] end
	if state.frame < SPIN_LOOKS then return end
	local x, z = state.x, state.z
	state.x, state.z = x + DX[way], z + DZ[way]
	local next_way = PUSHES[behaviour(state.zone, state.x, state.z)] or way
	if state.frame == SPIN_LOOKS then
		if barred(state, state.x + DX[next_way], state.z + DZ[next_way], input) then
			state.sliding, state.facing = 0, next_way
		end
	elseif state.frame == state.length then
		settle(state, input)
		state.facing = next_way
		if state.sliding == 1 then
			spin(state, next_way)
		else
			state.speed = 0
			begin(state, STAND, 0)
		end
		return
	end
	state.x, state.z = x, z
end

-- The Cycling Road's pull: down a tile, or only facing down when the way is barred.
local function pull(state, input)
	state.facing = DOWN
	state.speed = 0
	if not barred(state, state.x, state.z + 1, input) and input["beside" .. DOWN] == NOBODY then
		begin(state, WALK, FRAMES.pull)
	end
end

-- On a slope's tile, before the pad: the carry down, the bike's climb, or the slide back. Returns whether it moved.
local function on_slope(state, input, dir)
	local f = state.facing
	local ahead_x, ahead_z = state.x + DX[f], state.z + DZ[f]
	local back_x, back_z = state.x - DX[f], state.z - DZ[f]
	if f == DOWN and not barred(state, ahead_x, ahead_z, input) then
		if state.ride == BIKE and state.gear == SPEEDING then state.speed = TOP_SPEED end
		begin(state, SLOPE, FRAMES.slope)
		return true
	end
	if f ~= UP then return false end
	if state.ride == BIKE and state.speed == TOP_SPEED and dir == UP and not barred(state, ahead_x, ahead_z, input) then
		begin(state, SLOPE, FRAMES.bike_speed[TOP_SPEED])
		return true
	end
	if barred(state, back_x, back_z, input) then return false end
	state.speed = 0
	begin(state, SLIDE, FRAMES.slide)
	return true
end

-- Held in deep mud: a direction the player does not face turns them and counts; the last one frees them with a hop on
-- the spot.
local function struggle(state, dir)
	if dir == nil or dir == state.facing then
		state.cycle = walking(state.cycle)
		return
	end
	state.facing = dir
	if state.mud < PRESSES_TO_FREE then
		state.mud = state.mud + 1
		begin(state, TURN, FRAMES.turn)
	else
		state.mud = 0
		begin(state, STRUGGLE, FRAMES.struggle)
	end
end

function step(state, input)
	state.frames = state.frames + 1
	if input.through == 1 then
		local w = (state.passing & WARP_WORD) - 1
		state.passing = 0
		follow(state, input, w)
		return
	end
	if state.ride == BIKE and input.shift == 1 and not KEEPS_GEAR[behaviour(state.zone, state.x, state.z)] then
		state.gear = 1 - state.gear
	end
	if state.motion == HOP and state.length == 0 then
		state.length = FRAMES.mount  -- the hop a script began (192)
	end
	if state.motion ~= STAND then
		state.frame = state.frame + 1
		advance(state)
		if state.motion == CAUGHT or state.motion == SPIN then
			pushed(state, input)
			return
		end
		if state.frame < state.length then return end
		local tiles = (state.motion == WALK or state.motion == RUN or state.motion == HOP or state.motion == SLOPE
			or state.motion == ICE) and 1
			or state.motion == JUMP and LEDGE_TILES or state.motion == LEAP and HOP_TILES or (state.motion == SLIDE or state.motion == ICE_BACK) and -1
			or 0
		local slid = state.motion == ICE
		begin(state, STAND, 0)
		if tiles ~= 0 then
			state.x = state.x + DX[state.facing] * tiles
			state.z = state.z + DZ[state.facing] * tiles
			arrive(state, input)
			local icy = behaviour(state.zone, state.x, state.z) == ICY
			state.sliding = (state.motion == STAND and tiles > 0 and state.ride ~= SURFING and icy) and 1 or 0
			if slid and not icy then state.speed = 0 end
			local push = PUSHES[behaviour(state.zone, state.x, state.z)]
			if push ~= nil and state.motion == STAND then
				state.speed = push
				begin(state, CAUGHT, FRAMES.caught)
			end
		end
		return
	end
	-- Off the water the frame after a hop to the bank ends.
	if state.ride == SURFING and not water(state, state.x, state.z) then
		state.ride = ON_FOOT
	end
	-- The field reads the pad every other frame (field-movement.md, Timings): a press held only on an odd frame is not
	-- seen. Motions last an even number of frames from decision to decision, so decisions stay on even frames.
	if state.frames % 2 == 1 then return end
	if state.sliding == 1 then
		state.sliding = 0
		if slide(state, input) then return end
	end
	local dir = direction(input)
	if state.mud > 0 and not DEEP_MUD[behaviour(state.zone, state.x, state.z)] then
		state.mud = 0  -- taken elsewhere, as by a lost battle
	end
	if state.mud > 0 then
		struggle(state, dir)
		return
	end
	if state.ride ~= SURFING and SLOPES[behaviour(state.zone, state.x, state.z)] and on_slope(state, input, dir) then
		return
	end
	if dir ~= nil and state.ride == BIKE and across(state, dir) then dir = nil end
	if dir == nil and state.ride == BIKE and input.slope_ride == 1 and state.on_bridge == 1 and PULLED[behaviour(state.zone, state.x, state.z)] then
		pull(state, input)
		return
	end
	if dir == nil and state.ride == BIKE then
		coast(state, input)
		return
	end
	if dir == nil then
		state.cycle = walking(state.cycle)
		return
	end
	-- A moving bike takes a new direction without stopping to turn.
	if state.ride == BIKE and state.speed > 0 then
		state.facing = dir
	end
	if dir ~= state.facing then
		state.facing = dir
		begin(state, TURN, FRAMES.turn)
		return
	end
	local w = warp_here(state, input)
	if w ~= NONE and EXITS[behaviour(state.zone, state.x, state.z)] == dir then
		take(state, input, w, false)
		return
	end
	local tx, tz = state.x + DX[dir], state.z + DZ[dir]
	-- A door is taken from the tile before it: it opens first (field-movement.md, Fades of a warp).
	if input.passages == 1 and dir == UP and behaviour(state.zone, tx, tz) == DOOR and input["trigger" .. dir] == NONE then
		local door = warp_on(state.zone, tx, tz, input)
		if door ~= NONE then
			take(state, input, door, true)
			return
		end
	end
	-- Who stands there (field-movement.md, Strength): a person blocks; a boulder moves on with Strength when the tile
	-- past it does not stop it (the field tests it: input beside0-beside3).
	local who = input["beside" .. dir]
	if who == BOULDER and input.strength == 1 and state.ride ~= SURFING then
		begin(state, PUSH, FRAMES.push)
		return
	end
	if who ~= NOBODY then
		state.speed = 0
		begin(state, BUMP, FRAMES.bump)
		return
	end
	if state.ride == SURFING then
		-- Surfing ignores the running shoes; a step onto land is the hop back to the bank.
		if blocked(state.zone, tx, tz, input, state.y) then
			begin(state, BUMP, FRAMES.bump)
		elseif water(state, tx, tz) then
			begin(state, WALK, FRAMES.surf)
		else
			begin(state, HOP, FRAMES.hop)
		end
	elseif input.distortion == 1 and HOPS[behaviour(state.zone, tx, tz)] == dir then
		begin(state, LEAP, HOP_FRAMES)
	elseif LEDGES[behaviour(state.zone, tx, tz)] == dir then
		-- On the bike the level changes as over open ground (pedal).
		if state.ride == BIKE then
			state.speed = state.gear == STEADY and MOVING or math.min(state.speed + 1, TOP_SPEED)
		end
		begin(state, JUMP, FRAMES.jump)
	elseif barred(state, tx, tz, input) then
		state.speed = 0
		begin(state, BUMP, FRAMES.bump)
	elseif state.ride == BIKE then
		pedal(state)
	elseif SNOW[behaviour(state.zone, state.x, state.z)] then
		begin(state, WALK, FRAMES[SNOW[behaviour(state.zone, state.x, state.z)]])
	elseif input.run == 1 then
		begin(state, RUN, FRAMES.run)
	else
		begin(state, WALK, FRAMES.walk)
	end
end
