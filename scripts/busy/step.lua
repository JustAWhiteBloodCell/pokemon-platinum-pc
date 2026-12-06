-- The pattern's step with work of the kind rules do added to it, for measuring what Lua costs per step
-- (tools/bench.py --rules scripts/busy). The work changes nothing: rules hold no state.
local REACH = 64
local ROUNDS = 200

local function clamp(value, least, most)
	if value < least then return least end
	if value > most then return most end
	return value
end

-- Lookups in small tables, calls, integer arithmetic and a sort: a stand-in for an event command or a battle rule.
local function work(seed)
	local slots = {}
	for i = 1, 16 do
		slots[i] = { id = (seed * 31 + i * 7) % 1009, weight = (seed + i) % 13 }
	end
	table.sort(slots, function(a, b)
		if a.weight ~= b.weight then return a.weight < b.weight end
		return a.id < b.id
	end)
	local sum = 0
	for round = 1, ROUNDS do
		local slot = slots[round % 16 + 1]
		sum = (sum + slot.id * slot.weight + round) % 65536
	end
	return sum
end

function step(state, input)
	local checked = work(state.steps % 4096)
	if checked < 0 then error("never") end
	state.steps = state.steps + 1
	state.x = clamp(state.x + clamp(input.dx, -1, 1), -REACH, REACH)
	state.y = clamp(state.y + clamp(input.dy, -1, 1), -REACH, REACH)
end
