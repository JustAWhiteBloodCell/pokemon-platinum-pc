-- How long each motion takes, in frames: from the frame that decides it to the frame it ends on. The next motion is
-- decided on the frame after, so a held walk takes 16 frames a tile, a run 8, a turn 6 and a bump 34, as the harness
-- shows (docs/re/field-movement.md, Timings; tools/harness/field_timing.py); a surfing step 8 and the hop between the
-- bank and the water 16 (field-movement.md, Surfing; tools/harness/script_surf.py). Tests take them from the state's length,
-- never as constants.
FRAMES = {
	turn = 5,
	walk = 15,
	run = 7,
	bump = 33,
	surf = 7,
	hop = 15,
	-- 192's hop onto the water, from the frame the field begins it: on the water 16 frames after the player's state
	-- turns 2, which is that frame.
	mount = 17,
	-- A push with Strength: the player stays while the boulder slides a tile (field-movement.md, Strength).
	push = 33,
	-- The hop on the spot that frees the player from deep mud (field-movement.md, Deep mud;
	-- tools/harness/field_mud.py).
	struggle = 17,
	-- The bike (field-movement.md, The bicycle; tools/harness/field_bike.py): the steady gear's step, 6 frames a tile;
	-- the other gear's by speed level 0-3, 12, 8, 6 and 4 frames a tile.
	bike = 5,
	bike_speed = { [0] = 11, 7, 5, 3 },
	-- A ledge's jump, two tiles in 32 frames, walking and on the bike at any level (field-movement.md, Ledges;
	-- tools/harness/field_ledge.py).
	jump = 31,
	-- Slopes (field-movement.md, Slopes; tools/harness/field_slopes.py): carried down 4 frames a tile, the slide back
	-- down 32.
	slope = 3,
	-- The Cycling Road's pull on the bike, 4 frames a tile (field-movement.md, The bicycle;
	-- tools/harness/field_slope_pull.py).
	pull = 3,
	-- Ice and deep snow (ice-and-snow.md; tools/harness/field_snow_ice.py): a slide 8, 6, 4 or 4 frames a tile
	-- by the slide count 0-3 (tools/harness/field_snowballs.py), and 32 back down a rise;
	-- a step begun on 0xA2 32 frames, on 0xA3 64 (on 0xA1 a walk's 16).
	ice = { [0] = 7, 5, 3, 3 },
	ice_back = 31,
	snow = 31,
	deep_snow = 63,
	slide = 31,
	-- Push tiles (field-movement.md, Push tiles; tools/harness/field_push_tiles.py): 2 frames on the tile stepped onto,
	-- then 16 a tile, each from the frame the last ends.
	caught = 2,
	spin = 16,
}
