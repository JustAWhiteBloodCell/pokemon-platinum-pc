// The field: warps, fades, doors, field moves and the healing machine: what the engine does for each command
// (docs/design/script-runner.md). What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <cstdlib>
#include <format>
#include <span>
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

// 107 (script-commands/100-199.md, Command 107): three values, x, y and z in sixteenths of a tile, read without a
// sign; the field shifts the player's drawing and the camera by them.
Result<Flow> onShiftPlayer(Machine &m) {
	std::array<std::uint16_t, 3> shift{};
	for (std::uint16_t &v : shift) {
		auto read = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!read) {
			return std::unexpected(read.error());
		}
		v = *read;
	}
	m.state().playerShift = shift;
	return Flow::Continue;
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

// 784 (script-commands/700-799.md, Commands 784 and 790): no operands. The Canalave Library's picture of the lake, on a
// screen of its own, holds the script this many frames and changes nothing.
Result<Flow> onLibraryFilm(Machine &m) {
	constexpr std::uint16_t kFilmFrames = 530;
	m.context().wait = kFilmFrames - 1;
	return Flow::Yield;
}

// 790: no operands; the script goes on in the next frame.
Result<Flow> onWaitFrame(Machine &) { return Flow::Yield; }

// 309, 310 and 699 (script-commands/300-399.md, Commands 309 and 310; 600-699.md, Command 699): a link's sync number
// (a value), the link's clear, and a link step. With no link, as play always has, 309 and 699 go on kLinkSyncFrames
// later and 310 does nothing.
Result<Flow> linkWait(Machine &m) {
	m.context().until = Until::Frames;
	m.context().wait = kLinkSyncFrames - 1;
	return Flow::Yield;
}

Result<Flow> onLinkSync(Machine &m) {
	auto number = values<1>(m);
	if (!number) {
		return std::unexpected(number.error());
	}
	return linkWait(m);
}

// 519 (script-commands/500-599.md, Command 519): a variable, which gets 0 with no link, as play always has; the script
// goes on in the next frame.
Result<Flow> onLinkPlayers(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto set = setVariable(m.state(), *out, 0);
	return set ? Result<Flow>(Flow::Yield) : std::unexpected(set.error());
}

// 613 and 614 (script-commands/600-699.md, Commands 613 and 614): no operands; flag 0x97C is set or cleared.
Commands::Meaning setsFlag97C(bool on) {
	return [on](Machine &m) -> Result<Flow> {
		constexpr std::uint16_t kFlag = 0x97C;
		auto set = setFlag(m.state(), kFlag, on);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
}

// 629 (script-commands/600-699.md, Command 629): a variable, which gets 1 when variable 0x4040 is kAtLeast or more,
// else 0.
Result<Flow> onVariable4040AtTen(Machine &m) {
	constexpr std::uint16_t kRead = 0x4040, kAtLeast = 10;
	auto out = m.u16();
	auto read = out.and_then([&](std::uint16_t) { return variable(m.state(), kRead); });
	if (!read) {
		return std::unexpected(read.error());
	}
	auto set = setVariable(m.state(), *out, *read >= kAtLeast ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 532 and 534 (script-commands/500-599.md): a variable, which gets variable kRead (0x403E or 0x403A).
template <std::uint16_t kRead> Result<Flow> onReadVariable(Machine &m) {
	auto out = m.u16();
	auto read = out.and_then([&](std::uint16_t) { return variable(m.state(), kRead); });
	if (!read) {
		return std::unexpected(read.error());
	}
	auto set = setVariable(m.state(), *out, *read);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 623 (script-commands/600-699.md, Command 623): no operands; variable 0x403E gets 0.
Result<Flow> onClearVariable403E(Machine &m) {
	constexpr std::uint16_t kCleared = 0x403E;
	auto set = setVariable(m.state(), kCleared, 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 533 (script-commands/500-599.md, Command 533): no operands; variable 0x403A gets 0.
Result<Flow> onClearVariable403A(Machine &m) {
	constexpr std::uint16_t kCleared = 0x403A;
	auto set = setVariable(m.state(), kCleared, 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

Result<Flow> onLinkClear(Machine &) { return Flow::Continue; }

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

// 645 (script-commands/600-699.md, Command 645): a and b, each a value; draws from the field generator as the game
// does.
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

// Into the Distortion World a warp's tile is the shared space's, the field's the zone grid's (distortion-world.md,
// Coordinates): the zone's origin is taken off. A tile before the origin is not in the zone.
Result<WarpTo> onZoneGrid(const Machine &m, WarpTo to, std::uint16_t command) {
	if (const auto origin = m.input().originOf ? m.input().originOf(to.zone) : std::nullopt) {
		if (to.x < origin->x || to.z < origin->z) {
			return fail(std::format("{}: ({}, {}) is not in zone {}'s grid", command, to.x, to.z, to.zone));
		}
		to.x = static_cast<std::uint16_t>(to.x - origin->x);
		to.z = static_cast<std::uint16_t>(to.z - origin->z);
	}
	return to;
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
	auto to = onZoneGrid(m, WarpTo{v[0], v[2], v[3], static_cast<std::uint8_t>(v[4])}, 190);
	if (!to) {
		return std::unexpected(to.error());
	}
	m.state().warpTo = *to;
	m.context().until = Until::Warp;
	return Flow::Yield;
}

// 516 (script-commands/500-599.md, Command 516): no operands; a warp to the return point (Input::returnPoint), the
// game's tile as the save keeps it, taken to the zone's grid as 190's; waits as 190 does until the field has made it.
Result<Flow> onWarpBack(Machine &m) {
	const std::optional<WarpTo> &back = m.input().returnPoint;
	if (!back) {
		return fail("516 warps to the return point, and none is given here");
	}
	auto to = onZoneGrid(m, *back, 516);
	if (!to) {
		return std::unexpected(to.error());
	}
	m.state().warpTo = *to;
	m.context().until = Until::Warp;
	return Flow::Yield;
}

// 515 (script-commands/500-599.md, Command 515): zone, an unused value, x, z and facing, as 190. The return point
// that 516 reads becomes the zone and tile the player is on, no warp, facing down; then the warp, waiting as 190 does.
Result<Flow> onTravel(Machine &m) {
	constexpr std::uint16_t kKeptFacing = 1;  // down, whatever the player faced
	auto read = values<5>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 5> v = *read;
	if (v[4] >= kFacings) {
		return fail(std::format("515: facing {} is not one of the four", v[4]));
	}
	if (!m.input().zone || !m.input().playerAt) {
		return fail("515 keeps the player's place, and no zone or tile is given here");
	}
	auto to = onZoneGrid(m, WarpTo{v[0], v[2], v[3], static_cast<std::uint8_t>(v[4])}, 515);
	if (!to) {
		return std::unexpected(to.error());
	}
	const auto [x, z] = *m.input().playerAt;
	m.state().returnPoint = ReturnPoint{*m.input().zone, kNoReturnWarp, x, z, kKeptFacing};
	m.state().warpTo = *to;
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
	if (kind != kFadeOut && kind != kFadeIn && kind != kFadeWedgeOut) {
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

// 587-589 (script-commands/500-599.md, Commands 587-589): the PC's prop under a tag, as a door's for 361 and 362.
Result<Flow> onSetUpPc(Machine &m) {
	auto tag = m.u8();
	if (!tag) {
		return std::unexpected(tag.error());
	}
	if (*tag == 0 || m.state().doors.size() >= kMostDoors) {
		return fail(std::format("587: tag {} with {} doors set up", *tag, m.state().doors.size()));
	}
	if (!m.input().pcProp) {
		return fail("587 looks for a PC, and no field is given here");
	}
	const auto pc = m.input().pcProp();
	if (!pc) {
		return fail("587: no PC model in the blocks around the player");
	}
	m.state().doors.push_back(Door{*tag, pc->x, pc->z, pc->model, kDoorStill, 0});
	return Flow::Continue;
}

// 588 and 589: the PC's screen switches on (animation 0) or off (1), with no sound.
Commands::Meaning switchPc(Command command, std::uint8_t animation) {
	return [=](Machine &m) -> Result<Flow> {
		auto pc = tagged(m, command);
		if (!pc) {
			return std::unexpected(pc.error());
		}
		(*pc)->animation = animation;
		(*pc)->elapsed = 0;
		return Flow::Continue;
	};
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

// 642 (script-commands/600-699.md, Command 642): 1 when the clock's month and day are the player's birthday.
Result<std::uint16_t> birthdayAnswer(Machine &m) {
	constexpr std::size_t kDay = 1, kMonth = 2;
	const auto &date = m.input().date;
	const auto &born = m.input().birthday;
	if (!date || !born) {
		return fail("642 asks for the clock and the save's birthday, and they are not given here");
	}
	const bool today = (*date)[kMonth] == (*born)[0] && (*date)[kDay] == (*born)[1];
	return static_cast<std::uint16_t>(today ? 1 : 0);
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

// 789 (script-commands/700-799.md, Command 789): a variable, which gets the zone's weather as the field holds it.
Result<Flow> onReadWeather(Machine &m) {
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	if (!m.input().weather) {
		return fail("789 reads the zone's weather, and no field is given here");
	}
	auto set = setVariable(m.state(), *target, *m.input().weather);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 694 (script-commands/600-699.md, Command 694): a person (a value; a variable works in its place) and a byte. The
// game sets or clears a status bit of the person that nothing reads (`likely`), so the engine keeps nothing; it fails
// where the person is not in the zone, as the game's lookup does.
Result<Flow> onHoldPerson(Machine &m) {
	auto who = values<1>(m);
	if (!who) {
		return std::unexpected(who.error());
	}
	if (auto byte = m.u8(); !byte) {
		return std::unexpected(byte.error());
	}
	const auto &movementOf = m.input().movementOf;
	if (!movementOf) {
		return fail("694 looks for a person, and no field is given here");
	}
	if (!movementOf((*who)[0])) {
		return fail(std::format("694: no person {} is in the zone", (*who)[0]));
	}
	return Flow::Continue;
}

// 529 (script-commands/500-599.md, Command 529): a byte, which sets (0) or clears (1) a hold on the player's own
// movement that the end of the script does not outlast in play; the engine keeps nothing and waits a frame, as the game
// does.
Result<Flow> onPlayerHold(Machine &m) {
	if (auto byte = m.u8(); !byte) {
		return std::unexpected(byte.error());
	}
	return Flow::Yield;
}

// The species of a garden pick (492, 493), 0 for none.
std::uint16_t gardenSpeciesOf(std::span<const std::uint16_t> species, std::uint16_t pick) {
	return pick < species.size() ? species[pick] : 0;
}

// 492 (script-commands/400-499.md, Commands 492 and 493): no operands. Today's pick becomes the previous, and today's
// is a field draw's top 4 bits, drawn again while its species is the old today's or the previous's. Goes on at once.
Result<Flow> onPickGardenSpecies(Machine &m) {
	constexpr std::size_t kSpecies = 16;
	constexpr unsigned kPickShift = 12;  // a draw's top 4 bits pick one of the 16
	const std::span<const std::uint16_t> species = m.input().gardenSpecies;
	auto &picks = m.state().gardenPicks;
	if (species.size() != kSpecies) {
		return fail("492 needs the garden's species");
	}
	const std::uint16_t today = gardenSpeciesOf(species, picks[0]), previous = gardenSpeciesOf(species, picks[1]);
	if (std::ranges::all_of(species, [&](std::uint16_t s) { return s == today || s == previous; })) {
		return fail("492: every garden species is today's or the previous; the game draws for ever");
	}
	std::uint16_t pick = 0;
	do {
		auto draw = fieldDraw(m, "492");
		if (!draw) {
			return std::unexpected(draw.error());
		}
		pick = static_cast<std::uint16_t>(*draw >> kPickShift);
	} while (species[pick] == today || species[pick] == previous);
	picks = {pick, picks[0]};
	return Flow::Continue;
}

// 493 (script-commands/400-499.md, Commands 492 and 493): a variable, which gets the species of today's pick. Goes on
// at once; with no pick the game stops.
Result<Flow> onGardenSpecies(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const std::uint16_t species = gardenSpeciesOf(m.input().gardenSpecies, m.state().gardenPicks[0]);
	if (species == 0) {
		return fail(std::format("493 with garden pick {:#x}: the game stops", m.state().gardenPicks[0]));
	}
	auto set = setVariable(m.state(), *out, species);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

}  // namespace

void addFieldCommands(Commands &c) {
	c.set(Command::ShiftPlayer, onShiftPlayer);
	c.set(Command::CountDown, onCountDown);
	c.set(Command::LibraryFilm, onLibraryFilm);
	c.set(Command::WaitFrame, onWaitFrame);
	c.set(Command::LinkSync, onLinkSync);
	c.set(Command::LinkClear, onLinkClear);
	c.set(Command::LinkStep, linkWait);
	c.set(Command::ClearVariable403A, onClearVariable403A);
	c.set(Command::ReadVariable403A, onReadVariable<0x403A>);
	c.set(Command::ReadVariable403E, onReadVariable<0x403E>);
	c.set(Command::ReadVariable403B, onReadVariable<0x403B>);
	c.set(Command::ClearVariable403E, onClearVariable403E);
	c.set(Command::LinkPlayers, onLinkPlayers);
	c.set(Command::Variable4040AtTen, onVariable4040AtTen);
	c.set(Command::SetFlag97C, setsFlag97C(true));
	c.set(Command::ClearFlag97C, setsFlag97C(false));
	c.set(Command::RestartField, onRestartField);
	c.set(Command::CloseField, onCloseField);
	c.set(Command::BlankScreens, onBlankScreens);
	c.set(Command::PickWarps, onPickWarps);
	c.set(Command::WarpPlayer, onWarpPlayer);
	c.set(Command::WarpBack, onWarpBack);
	c.set(Command::Travel, onTravel);
	c.set(Command::MarkSpot, onMarkSpot);
	c.set(Command::CutIn, onCutIn);
	c.set(Command::RockClimb, mount(Command::RockClimb, MountKind::Climb, 0));
	c.set(Command::Surf, mount(Command::Surf, MountKind::Surf, kMountFrames));
	c.set(Command::Waterfall, mount(Command::Waterfall, MountKind::Waterfall, kWaterfallFrames));
	c.set(Command::Flash, onClearWeather);
	c.set(Command::Defog, onClearWeather);
	c.set(Command::StartBreak, onStartBreak);
	c.set(Command::MoveWarp, onMoveWarp);
	c.set(Command::MoveSign, onMoveSign);
	c.set(Command::ZoneNumber, given(Command::ZoneNumber, zoneNumberAnswer));
	c.set(Command::Birthday, given(Command::Birthday, birthdayAnswer));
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
	c.set(Command::SetUpPc, onSetUpPc);
	c.set(Command::PcScreenOn, switchPc(Command::PcScreenOn, kDoorOpens));
	c.set(Command::PcScreenOff, switchPc(Command::PcScreenOff, kDoorCloses));
	c.set(Command::ReadWeather, onReadWeather);
	c.set(Command::HoldPerson, onHoldPerson);
	c.set(Command::PlayerHold, onPlayerHold);
	c.set(Command::PickGardenSpecies, onPickGardenSpecies);
	c.set(Command::GardenSpecies, onGardenSpecies);
}

}  // namespace pt::script
