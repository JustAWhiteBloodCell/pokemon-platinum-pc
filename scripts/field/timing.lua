-- How long each motion takes, in frames: from the frame that decides it to the frame it ends on. The next motion is
-- decided on the frame after, so a held walk takes 16 frames a tile, a run 8, a turn 6 and a bump 34, as the harness
-- shows (docs/re/field-movement.md, Timings; tools/harness/field_timing.py). Tests take them from the state's length,
-- never as constants.
FRAMES = {
	turn = 5,
	walk = 15,
	run = 7,
	bump = 33,
}
