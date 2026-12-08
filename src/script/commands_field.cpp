// The field: warps, fades, doors, field moves and the healing machine: what the engine does for each command (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"

namespace pt::script {

namespace {

// 191, 192 and 193 (game-scripts.md, Commands 191, 192 and 193): a climb waits on the field, the others `frames`.
Commands::Meaning mount(Command command, MountKind kind, std::uint16_t frames) {
	return [command, kind, frames](Machine &m) -> Result<Flow> {
		auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!slot) {
			return std::unexpected(slot.error());
		}
		if (!m.input().partySpecies || *slot >= m.input().partySpecies->size()) {
			return fail(std::format("{} on party slot {}, past the party", command, *slot));
		}
		m.state().mount = Mount{static_cast<std::uint8_t>(*slot), (*m.input().partySpecies)[*slot], 0, kind};
		if (kind == MountKind::Climb) {
			m.context().until = Until::Mount;
		} else {
			m.context().until = Until::Frames;
			m.context().wait = static_cast<std::uint16_t>(frames - 1);
		}
		return Flow::Yield;
	};
}

Result<Door *> tagged(Machine &m, Command command) {
	auto tag = m.u8();
	if (!tag) {
		return std::unexpected(tag.error());
	}
	const auto found = std::ranges::find(m.state().doors, *tag, &Door::tag);
	if (found == m.state().doors.end()) {
		return fail(std::format("{}: no door has tag {}", command, *tag));
	}
	return &*found;
}

// The sound a door's open (animation 0) or close makes, by the door's model (game-scripts.md, Commands 360-364).
std::optional<std::uint16_t> doorSound(std::uint16_t model, std::uint8_t animation) {
	constexpr std::array<std::uint16_t, 6> heavy{70, 75, 298, 427, 456, 484};
	constexpr std::uint16_t sliding = 442;
	constexpr std::uint16_t heavyOpens = 1544, slidingOpens = 1492, opens = 1541, closes = 1543;
	const bool isHeavy = std::ranges::contains(heavy, model);
	if (animation == doorOpens) {
		return isHeavy ? heavyOpens : model == sliding ? slidingOpens : opens;
	}
	if (isHeavy || model == sliding) {
		return std::nullopt;
	}
	return closes;
}

Commands::Meaning animate(Command command, std::uint8_t animation) {
	return [=](Machine &m) -> Result<Flow> {
		auto door = tagged(m, command);
		if (!door) {
			return std::unexpected(door.error());
		}
		(*door)->animation = animation;
		(*door)->elapsed = 0;
		if (const auto sound = doorSound((*door)->model, animation)) {
			if (auto asked = askSound(m, *sound); !asked) {
				return std::unexpected(asked.error());
			}
		}
		return Flow::Continue;
	};
}

Result<Flow> onCountDown(Machine &m) {
	auto ops = pair(m);
	if (!ops) {
		return std::unexpected(ops.error());
	}
	if (auto set = setVariable(m.state(), ops->second, ops->first); !set) {
		return fail(std::format("3: {}", set.error().message));
	}
	m.context().answer = ops->second;
	m.context().until = Until::Count;
	return Flow::Yield;
}

// 161 (game-scripts.md, Command 161): the field map starts again after a screen.
Result<Flow> onRestartField(Machine &m) {
	m.context().until = Until::Field;
	m.context().wait = fieldRestartFrames - 1;
	return Flow::Yield;
}

// 337 (game-scripts.md, Command 337).
Result<Flow> onBlankScreens(Machine &m) {
	m.state().screensBlank = true;
	return Flow::Continue;
}

// 645 (game-scripts.md, Command 645): a and b, each a value; draws from the field generator as the game does.
Result<Flow> onPickWarps(Machine &m) {
	constexpr std::array<std::array<std::uint16_t, 6>, 3> rows{{{271, 272, 273, 518, 519, 520},
																{521, 522, 523, 524, 525, 526},
																{527, 528, 529, 530, 531, 532}}};
	constexpr std::uint16_t aLimit = 3, bLimit = 30, aZone = 270, bZone = 268, drawZone = 269;
	constexpr std::uint16_t percent = 100, drawBelow = 25;
	constexpr std::uint16_t edgeX = 11, farX = 20, topZ = 1, bottomZ = 20;
	constexpr std::uint8_t noneKept = kWarpsChanged, edgeTopKept = 0, farKept = 1, edgeBottomKept = 2, otherKept = 3;
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 2> v = *read;
	const auto at = m.input().playerAt;
	if (!at) {
		return fail("645 needs the player's tile");
	}
	const auto [a, b] = v;
	std::uint16_t zone = 0;
	if (a >= aLimit) {
		zone = aZone;
	} else if (b >= bLimit) {
		zone = bZone;
	} else {
		auto first = fieldDraw(m, "645");
		if (!first) {
			return std::unexpected(first.error());
		}
		if (*first % percent < drawBelow) {
			zone = drawZone;
		} else {
			auto second = fieldDraw(m, "645");
			if (!second) {
				return std::unexpected(second.error());
			}
			zone = rows.at(a).at(*second % rows[0].size());
		}
	}
	const auto [x, z] = *at;
	const std::uint8_t edgeKept = z == topZ ? edgeTopKept : z == bottomZ ? edgeBottomKept : noneKept;
	const std::uint8_t kept = x == edgeX ? edgeKept : x == farX ? farKept : otherKept;
	for (std::uint8_t i = 0; i < kWarpsChanged; ++i) {
		if (i != kept) {
			m.state().warpChanges.push_back(WarpChange{i, zone});
		}
	}
	return Flow::Continue;
}

// 190 (game-scripts.md, Command 190): zone, an unused value, x, z and facing; waits until the field has warped.
Result<Flow> onWarpPlayer(Machine &m) {
	auto read = values<5>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 5> v = *read;
	if (v[4] >= kFacings) {
		return fail(std::format("190: facing {} is not one of the four", v[4]));
	}
	m.state().warpTo = WarpTo{v[0], v[2], v[3], static_cast<std::uint8_t>(v[4])};
	m.context().until = Until::Warp;
	return Flow::Yield;
}

// 812 (game-scripts.md, Command 812): a mask variable, then a table, x and y, each a value.
Result<Flow> onMarkSpot(Machine &m) {
	auto mask = m.u16();
	if (!mask) {
		return std::unexpected(mask.error());
	}
	auto read = values<3>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 3> v = *read;
	using Spots = std::array<std::array<std::uint16_t, 2>, 7>;
	constexpr std::array<std::pair<std::uint16_t, Spots>, 3> tables{{
		{588, {{{4, 7}, {5, 5}, {5, 9}, {7, 7}, {9, 5}, {9, 9}, {10, 7}}}},
		{590, {{{3, 7}, {5, 7}, {7, 5}, {7, 7}, {7, 9}, {9, 7}, {11, 7}}}},
		{592, {{{5, 5}, {5, 7}, {5, 9}, {7, 7}, {9, 5}, {9, 7}, {9, 9}}}},
	}};
	constexpr std::uint16_t hitSound = 0x5CF, all = 0x7F, done = 0x104;
	const auto table = std::ranges::find(tables, v[0], &std::pair<std::uint16_t, Spots>::first);
	if (table == tables.end()) {
		return Flow::Continue;
	}
	const auto spot = std::ranges::find(table->second, std::array<std::uint16_t, 2>{v[1], v[2]});
	if (spot == table->second.end()) {
		return Flow::Continue;
	}
	if (auto asked = askSound(m, hitSound); !asked) {
		return std::unexpected(asked.error());
	}
	auto held = variable(m.state(), *mask);
	if (!held) {
		return std::unexpected(held.error());
	}
	auto now = static_cast<std::uint16_t>(*held | (1u << (spot - table->second.begin())));
	if (now == all) {
		now = done;
	}
	if (auto set = setVariable(m.state(), *mask, now); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

Result<Flow> onCutIn(Machine &m) {
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!slot) {
		return std::unexpected(slot.error());
	}
	if (!m.input().partySpecies || *slot >= m.input().partySpecies->size()) {
		return fail(std::format("197 shows party slot {}, past the party", *slot));
	}
	m.state().cutIn = CutIn{static_cast<std::uint8_t>(*slot), (*m.input().partySpecies)[*slot], 0};
	m.context().until = Until::Frames;
	m.context().wait = cutInFrames - 1;
	return Flow::Yield;
}

// 394 (game-scripts.md, Command 394): the warp, x and z, values each.
Result<Flow> onMoveWarp(Machine &m) {
	auto read = values<3>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 3> v = *read;
	m.state().warpMoves.push_back(WarpMove{v[0], v[1], v[2]});
	return Flow::Continue;
}

Result<Flow> onHealMachine(Machine &m) {
	auto operand = m.u16();
	auto balls = operand.and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!balls) {
		return std::unexpected(balls.error());
	}
	const auto count = static_cast<std::uint8_t>(*balls);
	m.state().healMachine = count;
	m.context().wait = static_cast<std::uint16_t>(healMachineFrames + healMachineBallFrames * count - 1);
	return Flow::Yield;
}

Result<Flow> onStartFade(Machine &m) {
	std::array<std::uint16_t, 4> ops{};
	for (auto &o : ops) {
		auto v = m.u16();
		if (!v) {
			return std::unexpected(v.error());
		}
		o = *v;
	}
	const auto [steps, stepFrames, kind, colour] = ops;
	if (steps == 0 || stepFrames == 0) {
		return fail("188: a fade needs at least one step of at least one frame");
	}
	if (kind > fadeIn) {
		return fail(std::format("188: fade kind {} is not run yet", kind));
	}
	bool white = m.state().fade && m.state().fade->white;
	if (colour == fadeWhite) {
		white = true;
	} else if (colour != fadeKeepColour) {
		white = false;
	}
	m.state().fade = Fade{kind == fadeIn, white, steps, stepFrames, 0};
	m.state().screensBlank = false;
	return Flow::Continue;
}

Result<Flow> onWaitFade(Machine &m) {
	if (!m.state().fade || m.state().fade->elapsed >= fadeFrames(*m.state().fade)) {
		// With no fade running the game still takes fadeTail frames.
		m.context().wait = fadeTail - 1;
		return Flow::Yield;
	}
	m.context().until = Until::Fade;
	return Flow::Yield;
}

// 360-364 (game-scripts.md, Commands 360-364): doors by their tag.
Result<Flow> onSetUpDoor(Machine &m) {
	constexpr std::size_t firstValue = 2;  // the block's x and z are numbers; the tile's x and z values
	std::array<std::uint16_t, 4> v{};
	for (std::size_t i = 0; i < v.size(); ++i) {
		auto got = m.u16();
		if (got && i >= firstValue) {
			got = value(m.state(), *got);
		}
		if (!got) {
			return std::unexpected(got.error());
		}
		v[i] = *got;
	}
	auto tag = m.u8();
	if (!tag) {
		return std::unexpected(tag.error());
	}
	constexpr std::uint32_t blockTiles = 32;
	const std::uint32_t x = v[0] * blockTiles + v[2], z = v[1] * blockTiles + v[3];
	constexpr std::uint32_t mostTile = 0xFFFF;
	if (x > mostTile || z > mostTile) {
		return fail(std::format("360: tile ({}, {}) is past the map's reach", x, z));
	}
	if (*tag == 0 || m.state().doors.size() >= mostDoors) {
		return fail(std::format("360: tag {} with {} doors set up", *tag, m.state().doors.size()));
	}
	if (!m.input().doorAt) {
		return fail("360 looks for a door, and no field is given here");
	}
	const auto model = m.input().doorAt(static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(z));
	if (model) {
		m.state().doors.push_back(Door{*tag, static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(z), *model,
									   doorStill, 0});
	}
	return Flow::Continue;
}

Result<Flow> onWaitDoor(Machine &m) {
	auto door = tagged(m, Command::WaitDoor);
	if (!door) {
		return std::unexpected(door.error());
	}
	m.context().answer = (*door)->tag;
	m.context().until = Until::Door;
	return Flow::Yield;
}

Result<Flow> onFreeDoor(Machine &m) {
	auto door = tagged(m, Command::FreeDoor);
	if (!door) {
		return std::unexpected(door.error());
	}
	m.state().doors.erase(m.state().doors.begin() + (*door - m.state().doors.data()));
	return Flow::Continue;
}

Result<std::uint16_t> zoneNumberAnswer(Machine &m) {
	if (!m.input().zone) {
		return fail("513 asks for the zone, and no field is given here");
	}
	return *m.input().zone;
}

// 670 (game-scripts.md, Command 670): the kind is a value, the variable a variable.
Result<Flow> onStartBreak(Machine &m) {
	auto kind = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	auto done = m.u16();
	if (!kind || !done) {
		return std::unexpected(!kind ? kind.error() : done.error());
	}
	if (*kind >= breakKinds) {
		return fail(std::format("670 starts break kind {}, past the {} known", *kind, breakKinds));
	}
	if (auto set = setVariable(m.state(), *done, 0); !set) {
		return fail(std::format("670: {}", set.error().message));
	}
	m.state().breakEffect = Break{static_cast<std::uint8_t>(*kind), *done, 0};
	return Flow::Yield;
}

// 195 and 196 (game-scripts.md, Commands 195 and 196).
Result<Flow> onClearWeather(Machine &m) {
	m.state().clearWeather = true;
	return Flow::Yield;
}

}  // namespace

void addFieldCommands(Commands &c) {
	c.set(Command::CountDown, onCountDown);
	c.set(Command::RestartField, onRestartField);
	c.set(Command::BlankScreens, onBlankScreens);
	c.set(Command::PickWarps, onPickWarps);
	c.set(Command::WarpPlayer, onWarpPlayer);
	c.set(Command::MarkSpot, onMarkSpot);
	c.set(Command::CutIn, onCutIn);
	c.set(Command::RockClimb, mount(Command::RockClimb, MountKind::Climb, 0));
	c.set(Command::Surf, mount(Command::Surf, MountKind::Surf, mountFrames));
	c.set(Command::Waterfall, mount(Command::Waterfall, MountKind::Waterfall, waterfallFrames));
	c.set(Command::Flash, onClearWeather);
	c.set(Command::Defog, onClearWeather);
	c.set(Command::StartBreak, onStartBreak);
	c.set(Command::MoveWarp, onMoveWarp);
	c.set(Command::ZoneNumber, given(Command::ZoneNumber, zoneNumberAnswer));
	c.set(Command::HealMachine, onHealMachine);
	c.set(Command::StartFade, onStartFade);
	c.set(Command::WaitFade, onWaitFade);
	c.set(Command::SetUpDoor, onSetUpDoor);
	c.set(Command::OpenDoor, animate(Command::OpenDoor, doorOpens));
	c.set(Command::CloseDoor, animate(Command::CloseDoor, doorCloses));
	c.set(Command::WaitDoor, onWaitDoor);
	c.set(Command::FreeDoor, onFreeDoor);
}

}  // namespace pt::script
