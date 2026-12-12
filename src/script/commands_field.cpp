// The field: warps, fades, doors, field moves and the healing machine: what the engine does for each command
// (docs/design/script-runner.md). What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <cstdlib>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"

namespace pt::script {

namespace {

// 191, 192 and 193 (script-commands/100-199.md, Commands 191, 192 and 193): a climb waits on the field, the others
// `frames`.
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

// The sound a door's open (animation 0) or close makes, by the door's model (script-commands/300-399.md, Commands
// 360-364).
std::optional<std::uint16_t> doorSound(std::uint16_t model, std::uint8_t animation) {
	constexpr std::array<std::uint16_t, 6> kHeavy{70, 75, 298, 427, 456, 484};
	constexpr std::uint16_t kSliding = 442;
	constexpr std::uint16_t kHeavyOpens = 1544, kSlidingOpens = 1492, kOpens = 1541, kCloses = 1543;
	const bool isHeavy = std::ranges::contains(kHeavy, model);
	if (animation == kDoorOpens) {
		return isHeavy ? kHeavyOpens : model == kSliding ? kSlidingOpens : kOpens;
	}
	if (isHeavy || model == kSliding) {
		return std::nullopt;
	}
	return kCloses;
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

// 161 (script-commands/100-199.md, Command 161): the field map starts again after a screen.
Result<Flow> onRestartField(Machine &m) {
	m.state().fieldClosed = false;
	m.context().until = Until::Field;
	m.context().wait = kFieldRestartFrames - 1;
	return Flow::Yield;
}

// 504 (script-commands/500-599.md, Command 504): the field map closes. With it closed already the game calls its error
// routine, and the script goes on all the same.
Result<Flow> onCloseField(Machine &m) {
	const bool closed = m.state().fieldClosed;
	m.state().fieldClosed = true;
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>((closed ? kFieldClosedFrames : kFieldCloseFrames) - 1);
	return Flow::Yield;
}

// 337 (script-commands/300-399.md, Command 337).
Result<Flow> onBlankScreens(Machine &m) {
	m.state().screensBlank = true;
	return Flow::Continue;
}

// 645 (script-commands/600-699.md, Command 645): a and b, each a value; draws from the field generator as the game does.
Result<Flow> onPickWarps(Machine &m) {
	constexpr std::array<std::array<std::uint16_t, 6>, 3> kRows{{{271, 272, 273, 518, 519, 520},
																{521, 522, 523, 524, 525, 526},
																{527, 528, 529, 530, 531, 532}}};
	constexpr std::uint16_t kALimit = 3, kBLimit = 30, kAZone = 270, kBZone = 268, kDrawZone = 269;
	constexpr std::uint16_t kPercent = 100, kDrawBelow = 25;
	constexpr std::uint16_t kEdgeX = 11, kFarX = 20, kTopZ = 1, kBottomZ = 20;
	constexpr std::uint8_t kNoneKept = kWarpsChanged, kEdgeTopKept = 0, kFarKept = 1, kEdgeBottomKept = 2, kOtherKept = 3;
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
	if (a >= kALimit) {
		zone = kAZone;
	} else if (b >= kBLimit) {
		zone = kBZone;
	} else {
		auto first = fieldDraw(m, "645");
		if (!first) {
			return std::unexpected(first.error());
		}
		if (*first % kPercent < kDrawBelow) {
			zone = kDrawZone;
		} else {
			auto second = fieldDraw(m, "645");
			if (!second) {
				return std::unexpected(second.error());
			}
			zone = kRows.at(a).at(*second % kRows[0].size());
		}
	}
	const auto [x, z] = *at;
	const std::uint8_t edgeKept = z == kTopZ ? kEdgeTopKept : z == kBottomZ ? kEdgeBottomKept : kNoneKept;
	const std::uint8_t kept = x == kEdgeX ? edgeKept : x == kFarX ? kFarKept : kOtherKept;
	for (std::uint8_t i = 0; i < kWarpsChanged; ++i) {
		if (i != kept) {
			m.state().warpChanges.push_back(WarpChange{i, zone});
		}
	}
	return Flow::Continue;
}

// 190 (script-commands/100-199.md, Command 190): zone, an unused value, x, z and facing; waits until the field has
// warped.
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

// 812 (script-commands/800-899.md, Command 812): a mask variable, then a table, x and y, each a value.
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
	constexpr std::array<std::pair<std::uint16_t, Spots>, 3> kTables{{
		{588, {{{4, 7}, {5, 5}, {5, 9}, {7, 7}, {9, 5}, {9, 9}, {10, 7}}}},
		{590, {{{3, 7}, {5, 7}, {7, 5}, {7, 7}, {7, 9}, {9, 7}, {11, 7}}}},
		{592, {{{5, 5}, {5, 7}, {5, 9}, {7, 7}, {9, 5}, {9, 7}, {9, 9}}}},
	}};
	constexpr std::uint16_t kHitSound = 0x5CF, kAll = 0x7F, kDone = 0x104;
	const auto table = std::ranges::find(kTables, v[0], &std::pair<std::uint16_t, Spots>::first);
	if (table == kTables.end()) {
		return Flow::Continue;
	}
	const auto spot = std::ranges::find(table->second, std::array<std::uint16_t, 2>{v[1], v[2]});
	if (spot == table->second.end()) {
		return Flow::Continue;
	}
	if (auto asked = askSound(m, kHitSound); !asked) {
		return std::unexpected(asked.error());
	}
	auto held = variable(m.state(), *mask);
	if (!held) {
		return std::unexpected(held.error());
	}
	auto now = static_cast<std::uint16_t>(*held | (1u << (spot - table->second.begin())));
	if (now == kAll) {
		now = kDone;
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
	m.context().wait = kCutInFrames - 1;
	return Flow::Yield;
}

// 394 (script-commands/300-399.md, Command 394): the warp, x and z, values each.
Result<Flow> onMoveWarp(Machine &m) {
	auto read = values<3>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 3> v = *read;
	m.state().warpMoves.push_back(WarpMove{v[0], v[1], v[2]});
	return Flow::Continue;
}

// 395 (script-commands/300-399.md, Command 395): as 394, for a sign.
Result<Flow> onMoveSign(Machine &m) {
	auto read = values<3>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 3> v = *read;
	m.state().signMoves.push_back(WarpMove{v[0], v[1], v[2]});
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
	m.context().wait = static_cast<std::uint16_t>(kHealMachineFrames + kHealMachineBallFrames * count - 1);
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
	if (kind > kFadeIn) {
		return fail(std::format("188: fade kind {} is not run yet", kind));
	}
	bool white = m.state().fade && m.state().fade->white;
	if (colour == kFadeWhite) {
		white = true;
	} else if (colour != kFadeKeepColour) {
		white = false;
	}
	m.state().fade = Fade{kind == kFadeIn, white, steps, stepFrames, 0};
	m.state().screensBlank = false;
	return Flow::Continue;
}

Result<Flow> onWaitFade(Machine &m) {
	if (!m.state().fade || m.state().fade->elapsed >= fadeFrames(*m.state().fade)) {
		// With no fade running the game still takes kFadeTail frames.
		m.context().wait = kFadeTail - 1;
		return Flow::Yield;
	}
	m.context().until = Until::Fade;
	return Flow::Yield;
}

// 360-364 (script-commands/300-399.md, Commands 360-364): doors by their tag.
Result<Flow> onSetUpDoor(Machine &m) {
	constexpr std::size_t kFirstValue = 2;  // the block's x and z are numbers; the tile's x and z values
	std::array<std::uint16_t, 4> v{};
	for (std::size_t i = 0; i < v.size(); ++i) {
		auto got = m.u16();
		if (got && i >= kFirstValue) {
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
	constexpr std::uint32_t kBlockTiles = 32;
	const std::uint32_t x = v[0] * kBlockTiles + v[2], z = v[1] * kBlockTiles + v[3];
	constexpr std::uint32_t kMostTile = 0xFFFF;
	if (x > kMostTile || z > kMostTile) {
		return fail(std::format("360: tile ({}, {}) is past the map's reach", x, z));
	}
	if (*tag == 0 || m.state().doors.size() >= kMostDoors) {
		return fail(std::format("360: tag {} with {} doors set up", *tag, m.state().doors.size()));
	}
	if (!m.input().doorAt) {
		return fail("360 looks for a door, and no field is given here");
	}
	const auto model = m.input().doorAt(static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(z));
	if (model) {
		m.state().doors.push_back(Door{*tag, static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(z), *model,
									   kDoorStill, 0});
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

// 512 (script-commands/500-599.md, Commands 512 and 284): the zone the last map change left.
Result<std::uint16_t> previousZoneAnswer(Machine &m) { return m.input().previousZone; }

// 284: the floor of a lift's building that the return zone is, counted down to 0 at one end; 1 for any other zone.
struct Floor {
	std::uint16_t zone;
	std::uint8_t floor;
};
constexpr std::array<Floor, 18> kFloors{{{11, 3}, {12, 2}, {13, 1}, {14, 0}, {103, 1}, {104, 0}, {112, 1}, {113, 0},
										 {137, 4}, {138, 3}, {139, 2}, {140, 1}, {141, 0}, {150, 1}, {164, 0}, {461, 1},
										 {462, 0}, {566, 5}}};
constexpr std::uint8_t kOtherFloor = 1;

Result<std::uint16_t> floorFromAnswer(Machine &m) {
	const auto zone = m.input().returnZone;
	const auto *found = std::ranges::find(kFloors, zone, &Floor::zone);
	return std::uint16_t{found != kFloors.end() ? found->floor : kOtherFloor};
}

Result<std::uint16_t> zoneNumberAnswer(Machine &m) {
	if (!m.input().zone) {
		return fail("513 asks for the zone, and no field is given here");
	}
	return *m.input().zone;
}

// 670 (script-commands/600-699.md, Command 670): the kind is a value, the variable a variable.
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

// 195 and 196 (script-commands/100-199.md, Commands 195 and 196).
Result<Flow> onClearWeather(Machine &m) {
	m.state().clearWeather = true;
	return Flow::Yield;
}

// 369, 372 and 367 (script-commands/300-399.md, Commands 369, 367 and 372): the map block is zeroed and given a kind.
// 369's is the lift's and 372's kind 4, which nothing here reads: no lift is up and there is no water. 367's is the
// Pastoria Gym's, with the water at kStartingWaterLevel. Save section 10's map block, emptied: no kind holds it.
void emptyMapBlock(ScriptState &s) {
	s.liftUp = false;
	s.waterLevel.reset();
	s.rideLift.reset();
	s.tramStop.reset();
	s.tramRide.reset();
	s.walkways.reset();
	s.mapBlockBits.reset();
}

Result<Flow> onZeroMapBlock(Machine &m) {
	emptyMapBlock(m.state());
	return Flow::Continue;
}

Result<Flow> onResetWater(Machine &m) {
	emptyMapBlock(m.state());
	m.state().waterLevel = kStartingWaterLevel;
	return Flow::Continue;
}

// 371 (script-commands/300-399.md, Command 371): no operands. The map block is emptied and given kind 3, its data word
// 0 the ROM's table as bits (Input::mapBlockBits).
Result<Flow> onSetMapBlockBits(Machine &m) {
	if (!m.input().mapBlockBits) {
		return fail("371 asks for the ROM's table of bits, and none is given here");
	}
	emptyMapBlock(m.state());
	m.state().mapBlockBits = *m.input().mapBlockBits;
	return Flow::Continue;
}

// 525 (script-commands/500-599.md, Command 525): a mode byte and a variable. Modes 0 and 4 start effect 0 or 4 and give
// 0; 1 and 6 give 1 and end it once its frames are past, else 0. The script goes on at the next step. The ROM uses no
// other mode, and they are refused (2, 3, 5, 7-9 start or free effects not run here; above 9 the game halts).
Result<Flow> onScreenEffect(Machine &m) {
	enum Mode : std::uint8_t { StartZero = 0, PollZero = 1, StartFour = 4, PollFour = 6 };
	auto mode = m.u8();
	auto out = mode ? m.u16() : std::unexpected(mode.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	auto &effect = m.state().screenEffect;
	std::uint16_t result = 0;
	switch (*mode) {
	case StartZero:
	case StartFour:
		effect = ScreenEffect{*mode, 0};
		break;
	case PollZero:
	case PollFour: {
		const std::uint8_t kind = *mode == PollZero ? StartZero : StartFour;
		const std::uint16_t frames = kind == StartZero ? kEffectZeroFrames : kEffectFourFrames;
		if (effect && effect->kind == kind && effect->elapsed >= frames) {
			effect.reset();
			result = 1;
		}
		break;
	}
	default:
		return fail(std::format("525: mode {} is not used by the ROM and not run here", *mode));
	}
	if (auto set = setVariable(m.state(), *out, result); !set) {
		return std::unexpected(set.error());
	}
	m.context().until = Until::Frames;
	m.context().wait = 0;
	return Flow::Yield;
}

// 526 (script-commands/500-599.md, Commands 526 and 528): no operands. A map block of another kind becomes the tram's,
// at stop kStartingTramStop; the tram's own block is kept.
Result<Flow> onSetUpTram(Machine &m) {
	if (!m.state().tramStop) {
		emptyMapBlock(m.state());
		m.state().tramStop = kStartingTramStop;
	}
	return Flow::Continue;
}

// 528: a stop, as written, then a variable, which gets kAtStop if the tram is at the stop, else kNotAtStop.
Result<Flow> onTramAt(Machine &m) {
	constexpr std::uint16_t kAtStop = 5, kNotAtStop = 6;
	auto stop = m.u16();
	auto out = m.u16();
	if (!stop || !out) {
		return std::unexpected(!stop ? stop.error() : out.error());
	}
	if (!m.state().tramStop) {
		return fail("528: the map block holds no tram");
	}
	auto set = setVariable(m.state(), *out, *stop == *m.state().tramStop ? kAtStop : kNotAtStop);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 527 (script-commands/500-599.md, Command 527): a variable holding the stop asked for, then a mode as written: 3 the
// tram alone, 4 with the player aboard. The stop changes at once by kNextStop, which leaves the stop the tram is at
// even when asked for it; the script waits until the field has made the ride.
Result<Flow> onRideTram(Machine &m) {
	constexpr std::uint16_t kAlone = 3, kAboard = 4;
	// The next stop by the stop the tram is at and the one asked for (0, 1, or any other).
	constexpr std::array<std::array<std::uint8_t, kTramStops>, kTramStops> kNextStop{{{2, 1, 2}, {0, 2, 2}, {0, 1, 1}}};
	auto asked = m.u16().and_then([&](std::uint16_t o) { return variable(m.state(), o); });
	auto mode = asked ? m.u16() : std::unexpected(asked.error());
	if (!mode) {
		return std::unexpected(mode.error());
	}
	if (*mode != kAlone && *mode != kAboard) {
		return fail(std::format("527 with mode {}: only 3 and 4 are known", *mode));
	}
	if (!m.state().tramStop) {
		return fail("527: the map block holds no tram");
	}
	const std::uint8_t from = *m.state().tramStop;
	const std::uint8_t to = kNextStop[from][std::min<std::uint16_t>(*asked, kTramStops - 1)];
	m.state().tramStop = to;
	m.state().tramRide = TramRide{from, to, *mode == kAboard};
	m.context().until = Until::TramRide;
	return Flow::Yield;
}

// 573 (script-commands/500-599.md, Command 573): a kind and a facing, each a byte, then a zone, x and z as written. The
// script waits until the field has made the trip and left the player there. A kind that moves a prop (2 or 3) with that
// prop not near the player makes the game call its error routine: nothing moves, and the script goes on in the next
// frame.
Result<Flow> onSail(Machine &m) {
	constexpr std::uint8_t kFirstPropKind = 2;
	auto kind = m.u8();
	auto facing = kind ? m.u8() : std::unexpected(kind.error());
	auto zone = facing ? m.u16() : std::unexpected(facing.error());
	auto x = zone ? m.u16() : std::unexpected(zone.error());
	auto z = x ? m.u16() : std::unexpected(x.error());
	if (!z) {
		return std::unexpected(z.error());
	}
	if (*kind >= kSailKinds || *facing >= kFacings) {
		return fail(std::format("573 with kind {} and facing {}: only kinds 0-3 and facings 0-3 are known", *kind, *facing));
	}
	if (*kind >= kFirstPropKind) {
		if (!m.input().sailProps) {
			return fail("573 needs to know whether its prop is near the player");
		}
		if ((*m.input().sailProps >> *kind & 1) == 0) {
			m.context().until = Until::Frames;
			m.context().wait = 0;
			return Flow::Yield;
		}
	}
	m.state().sail = Sail{*kind, *facing, *zone, *x, *z};
	m.context().until = Until::Sail;
	return Flow::Yield;
}

// 373 (script-commands/300-399.md, Commands 373 and 374): a room, 0 to 2. The map block becomes the room's walkways, at
// the room's starting rotation, or at 0 with the player on the room's row kHomeZ.
Result<Flow> onSetUpWalkways(Machine &m) {
	constexpr std::array<std::uint8_t, kWalkwayRooms> kStartingRotation{2, 1, 0};
	constexpr std::array<std::uint16_t, kWalkwayRooms> kHomeZ{14, 21, 25};
	auto room = m.u8();
	if (!room) {
		return std::unexpected(room.error());
	}
	if (*room >= kWalkwayRooms) {
		return fail(std::format("373 names room {}; the game stops", *room));
	}
	if (!m.input().playerAt) {
		return fail("373 asks for the player's tile, and no field is given here");
	}
	emptyMapBlock(m.state());
	const bool home = (*m.input().playerAt)[1] == kHomeZ[*room];
	m.state().walkways = Walkways{*room, home ? std::uint8_t{0} : kStartingRotation[*room]};
	return Flow::Continue;
}

// 374: a turn, 0 to 2: a quarter turn on (0), a quarter turn back (1) or a half turn (2). The rotation changes at
// once, sound kWalkwayTurnSound is asked for, the turn starts for the drawing, and the script goes on when it ends.
Result<Flow> onTurnWalkways(Machine &m) {
	constexpr std::array<std::uint8_t, kWalkwayTurns> kSteps{1, kRotations - 1, 2};
	auto turn = m.u8();
	if (!turn) {
		return std::unexpected(turn.error());
	}
	if (*turn >= kSteps.size()) {
		return fail(std::format("374 turns by {}; the game stops", *turn));
	}
	auto &walkways = m.state().walkways;
	if (!walkways) {
		return fail("374: the map block holds no walkways");
	}
	walkways->rotation = static_cast<std::uint8_t>((walkways->rotation + kSteps[*turn]) % kRotations);
	walkways->turn = WalkwayTurn{*turn, 0};
	if (auto sound = askSound(m, kWalkwayTurnSound); !sound) {
		return std::unexpected(sound.error());
	}
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(walkwayTurnFrames(*turn) - 1);
	return Flow::Yield;
}

// 368 (script-commands/300-399.md, Command 368): the switch on the player's tile sets the Pastoria Gym's water level at
// once and holds the script while the switches turn and the water moves 1.0 a step to the new level, kLevelSteps for
// each level. The water at its level again takes one step out and back, but at level 1 none. No switch holds it
// kNoSwitchFrames. Nothing draws the switches or the water or plays sound 1626 yet (O115).
Result<Flow> onPressWaterSwitch(Machine &m) {
	constexpr std::uint16_t kNoSwitchFrames = 2, kSwitchFrames = 30, kStepFrames = 2, kEndFrames = 2, kLevelSteps = 32;
	constexpr std::uint8_t kMiddleLevel = 1;
	const auto &here = m.input().waterSwitch;
	if (!here) {
		return fail("368: no field to find a switch in");
	}
	auto &level = m.state().waterLevel;
	if (!level) {
		return fail("368: the map block holds no water level");
	}
	const auto found = std::ranges::find(kWaterSwitches, std::uint32_t{*here});
	std::uint16_t frames = kNoSwitchFrames;
	if (found != kWaterSwitches.end()) {
		const auto target = static_cast<std::uint8_t>(found - kWaterSwitches.begin());
		const int apart = std::abs(int{target} - int{*level});
		const int steps = apart != 0 ? apart * kLevelSteps : target != kMiddleLevel ? 1 : 0;
		frames = static_cast<std::uint16_t>(kSwitchFrames + (steps != 0 ? steps * kStepFrames + kEndFrames : 0));
		level = target;
	}
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(frames - 1);
	return Flow::Yield;
}
// 522 (script-commands/500-599.md, Command 522): the Vs. Seeker's check, a variable for the answer. Under a full charge
// (variable 0x4033) it gives kNotCharged; full, with no trainer near (Input::seekerTrainers 0) it gives kNobodyNear and
// the charge stays. Either way the script waits kFrames. Trainers near would react, which is not made (O175), so 522
// fails then, and with no count given.
Result<Flow> onVsSeeker(Machine &m) {
	constexpr std::uint16_t kCharge = 0x4033, kFull = 100, kNotCharged = 1, kNobodyNear = 2, kFrames = 7;
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	auto charge = variable(m.state(), kCharge);
	if (!charge) {
		return std::unexpected(charge.error());
	}
	std::uint16_t answer = kNotCharged;
	if (*charge >= kFull) {
		const auto &near = m.input().seekerTrainers;
		if (!near) {
			return fail("522 asks for the trainers near the player, and no field is given here");
		}
		if (*near != 0) {
			return fail("522: trainers near would react, which is not made (O175)");
		}
		answer = kNobodyNear;
	}
	if (auto set = setVariable(m.state(), *target, answer); !set) {
		return std::unexpected(set.error());
	}
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(kFrames - 1);
	return Flow::Yield;
}

// 603: no operands. The zone's lift, at floor 0 if the player arrived at its row's z, else at floor 1.
Result<Flow> onSetUpLift(Machine &m) {
	const auto &zone = m.input().zone;
	const auto &at = m.input().playerAt;
	if (!zone || !at) {
		return fail("603 asks for the zone and the player's tile, and no field is given here");
	}
	const auto row = std::ranges::find(kLifts, *zone, &LiftRow::zone);
	if (row == kLifts.end()) {
		return fail(std::format("603: zone {} has no lift", *zone));
	}
	emptyMapBlock(m.state());
	m.state().rideLift = ScriptState::Lift{static_cast<std::uint8_t>(row - kLifts.begin()),
									   static_cast<std::uint8_t>((*at)[1] == row->belowZ ? 0 : 1)};
	return Flow::Continue;
}

// 604: no operands. The lift rides to its other floor, which it takes at once, and the script waits kRideFrames and
// kStepFrames a step, a step 1 unit (2 the League's); the League's lift at floor 1 stays and the script waits
// kStayFrames.
Result<Flow> onRideLift(Machine &m) {
	constexpr std::uint16_t kStayFrames = 2, kRideFrames = 6, kStepFrames = 2, kLeagueStep = 2;
	auto &lift = m.state().rideLift;
	if (!lift) {
		return fail("604 rides a lift, and the map block holds none");
	}
	const LiftRow &row = kLifts[lift->row];
	std::uint16_t frames = kStayFrames;
	if (!row.league || lift->floor == 0) {
		const std::uint16_t units = row.height[1] - row.height[0], steps = row.league ? units / kLeagueStep : units;
		frames = static_cast<std::uint16_t>(kRideFrames + steps * kStepFrames);
		lift->floor = static_cast<std::uint8_t>(1 - lift->floor);
	}
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(frames - 1);
	return Flow::Yield;
}

// 332 (script-commands/300-399.md, Command 332): the respawn id (a value; a variable works in its place), written as it
// is.
Result<Flow> onSetRespawn(Machine &m) {
	auto read = values<1>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	m.state().respawnGiven = (*read)[0];
	return Flow::Continue;
}

// 717 (script-commands/700-799.md, Command 717): no operands. The drawn weather becomes effect 26; the script yields a
// frame.
Result<Flow> onDrawWeather(Machine &m) {
	constexpr std::uint8_t kEffect = 26;
	m.state().drawnWeather = kEffect;
	return Flow::Yield;
}

// 671 (script-commands/600-699.md, Command 671): a shake K (0 or 1) of the camera with sound 1749. The script waits the
// shake's frames from kShakeFrames; nothing shakes the camera or plays the sound yet (O116).
Result<Flow> onShake(Machine &m) {
	constexpr std::array<std::uint16_t, 2> kShakeFrames{131, 297};
	auto read = values<1>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::uint16_t shake = (*read)[0];
	if (shake >= kShakeFrames.size()) {
		return fail(std::format("671: shake {} of {}", shake, kShakeFrames.size()));
	}
	m.context().until = Until::Frames;
	m.context().wait = kShakeFrames[shake] - 1;
	return Flow::Yield;
}

// 572 (script-commands/500-599.md, Command 572): an animation A (0 or 1) and a set B (values; their low bytes) for the
// zone's prop of model 0x1F2, kept in `propAnimation` for whoever draws it. The script waits `propAnimationFrames(B)`;
// a set of 0, whose end sound would start before the first, is refused.
Result<Flow> onPropAnimation(Machine &m) {
	constexpr std::uint16_t kLowByte = 0xFF, kAnimations = 2;
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const auto animation = static_cast<std::uint8_t>((*read)[0] & kLowByte);
	if (animation >= kAnimations) {
		return fail(std::format("572: animation {} of a prop that has {}", animation, kAnimations));
	}
	const auto set = static_cast<std::uint8_t>((*read)[1] & kLowByte);
	if (set == 0) {
		return fail("572: a prop animation of set 0");
	}
	m.state().propAnimation = PropAnimation{animation, set, 0};
	m.context().until = Until::Frames;
	m.context().wait = propAnimationFrames(set) - 1;
	return Flow::Yield;
}

// 602 (script-commands/600-699.md, Command 602): a value, whose low byte V the game's prop animation takes (the
// League's level script gives the party's size). The engine draws no animation (O180) and waits as the game does
// in the room of its one use: kBaseFrames + kBallFrames per V, V 0 counted as 1.
Result<Flow> onLeagueProp(Machine &m) {
	constexpr std::uint16_t kLowByte = 0xFF, kBaseFrames = 140, kBallFrames = 34;
	auto read = values<1>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const auto balls = static_cast<std::uint16_t>(std::max<std::uint16_t>((*read)[0] & kLowByte, 1));
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(kBaseFrames + kBallFrames * balls - 1);
	return Flow::Yield;
}

// 606 (script-commands/600-699.md, Commands 606 and 607): no operands. Starts the zone prop's looping animation, unless
// one has started already; the script goes on at once.
Result<Flow> onStartPropRounds(Machine &m) {
	if (!m.state().propRounds) {
		m.state().propRounds = PropRounds{0, false, m.input().zone};
	}
	return Flow::Continue;
}

// 607: no operands. Waits for the end of the animation's first round at least kPropRoundMargin frames off and parks it
// there, or kPropParkedFrames once it is parked.
Result<Flow> onParkPropRounds(Machine &m) {
	auto &rounds = m.state().propRounds;
	if (!rounds) {
		return fail("607 with no animation that 606 started");
	}
	std::uint32_t frames = kPropParkedFrames;
	if (!rounds->parked) {
		const std::uint32_t from = rounds->elapsed + kPropRoundMargin;
		std::uint32_t end = kPropFirstRound;
		if (from > end) {
			end += (from - end + kPropRound - 1) / kPropRound * kPropRound;
		}
		frames = end - rounds->elapsed;
		rounds->parked = true;
	}
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(frames - 1);
	return Flow::Yield;
}

// 713 (script-commands/700-799.md, Commands 713 and 714): the game zeroes the gym's saved count, and the gym's set-up,
// which runs after it on every entry, copies kGymTurnVariable over it. The engine keeps only the variable, so nothing
// changes.
Result<Flow> onResetGym(Machine &) { return Flow::Continue; }

// 714: the next turn of the Eterna Gym, which the field shows; at the last turn, one pass and nothing else.
Result<Flow> onTurnGym(Machine &m) {
	auto count = variable(m.state(), kGymTurnVariable);
	if (!count) {
		return std::unexpected(count.error());
	}
	if (*count >= kGymTurns) {
		m.context().wait = 1;
		return Flow::Yield;
	}
	const auto next = static_cast<std::uint8_t>(*count + 1);
	if (auto set = setVariable(m.state(), kGymTurnVariable, next); !set) {
		return std::unexpected(set.error());
	}
	m.state().gymTurn = next;
	m.context().until = Until::GymTurn;
	return Flow::Yield;
}

}  // namespace

void addFieldCommands(Commands &c) {
	c.set(Command::CountDown, onCountDown);
	c.set(Command::RestartField, onRestartField);
	c.set(Command::CloseField, onCloseField);
	c.set(Command::BlankScreens, onBlankScreens);
	c.set(Command::SetRespawn, onSetRespawn);
	c.set(Command::DrawWeather, onDrawWeather);
	c.set(Command::PropAnimation, onPropAnimation);
	c.set(Command::LeagueProp, onLeagueProp);
	c.set(Command::StartPropRounds, onStartPropRounds);
	c.set(Command::ParkPropRounds, onParkPropRounds);
	c.set(Command::Shake, onShake);
	c.set(Command::ResetWater, onResetWater);
	c.set(Command::PressWaterSwitch, onPressWaterSwitch);
	c.set(Command::VsSeeker, onVsSeeker);
	c.set(Command::SetUpLift, onSetUpLift);
	c.set(Command::RideLift, onRideLift);
	c.set(Command::ClearMapBlock, onZeroMapBlock);
	c.set(Command::SetMapBlockBits, onSetMapBlockBits);
	c.set(Command::ScreenEffect, onScreenEffect);
	c.set(Command::SetUpTram, onSetUpTram);
	c.set(Command::TramAt, onTramAt);
	c.set(Command::RideTram, onRideTram);
	c.set(Command::Sail, onSail);
	c.set(Command::SetUpWalkways, onSetUpWalkways);
	c.set(Command::TurnWalkways, onTurnWalkways);
	c.set(Command::PickWarps, onPickWarps);
	c.set(Command::WarpPlayer, onWarpPlayer);
	c.set(Command::MarkSpot, onMarkSpot);
	c.set(Command::CutIn, onCutIn);
	c.set(Command::RockClimb, mount(Command::RockClimb, MountKind::Climb, 0));
	c.set(Command::Surf, mount(Command::Surf, MountKind::Surf, kMountFrames));
	c.set(Command::Waterfall, mount(Command::Waterfall, MountKind::Waterfall, kWaterfallFrames));
	c.set(Command::ResetGym, onResetGym);
	c.set(Command::ResetLift, onZeroMapBlock);
	c.set(Command::SetMapKindTen, onZeroMapBlock);  // kind 10 holds no state the engine keeps
	c.set(Command::TurnGym, onTurnGym);
	c.set(Command::Flash, onClearWeather);
	c.set(Command::Defog, onClearWeather);
	c.set(Command::StartBreak, onStartBreak);
	c.set(Command::MoveWarp, onMoveWarp);
	c.set(Command::MoveSign, onMoveSign);
	c.set(Command::ZoneNumber, given(Command::ZoneNumber, zoneNumberAnswer));
	c.set(Command::PreviousZone, given(Command::PreviousZone, previousZoneAnswer));
	c.set(Command::FloorFrom, given(Command::FloorFrom, floorFromAnswer));
	c.set(Command::HealMachine, onHealMachine);
	c.set(Command::StartFade, onStartFade);
	c.set(Command::WaitFade, onWaitFade);
	c.set(Command::SetUpDoor, onSetUpDoor);
	c.set(Command::OpenDoor, animate(Command::OpenDoor, kDoorOpens));
	c.set(Command::CloseDoor, animate(Command::CloseDoor, kDoorCloses));
	c.set(Command::WaitDoor, onWaitDoor);
	c.set(Command::FreeDoor, onFreeDoor);
}

}  // namespace pt::script
