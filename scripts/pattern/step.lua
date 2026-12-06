-- The test pattern's step (src/apps/pattern.cpp has the same in C++): the step count goes on, and the input moves the
-- triangle within reach of the middle.
local REACH = 64

local function clamp(value, least, most)
	if value < least then return least end
	if value > most then return most end
	return value
end

function step(state, input)
	state.steps = state.steps + 1
	state.x = clamp(state.x + clamp(input.dx, -1, 1), -REACH, REACH)
	state.y = clamp(state.y + clamp(input.dy, -1, 1), -REACH, REACH)
end
