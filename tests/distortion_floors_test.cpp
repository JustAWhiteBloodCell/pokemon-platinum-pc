// The Distortion World's floating floors, lifts and platforms (docs/re/distortion-world.md, Floating floors) on synthetic
// data.

#include <cstdint>
#include <utility>
#include <vector>

#include "rom_fixture.h"
#include "script/state.h"
#include "sim/distortion.h"

using namespace pt;
using namespace pt::sim;
using namespace pt::sim::distortion;

namespace {

constexpr std::int16_t kHeight = 10;

FieldState at(Tile t) {
	FieldState f;
	f.x = t.x;
	f.y = t.y * FieldWorld::kTileUnits;
	f.z = t.z;
	return f;
}

Op op(std::uint8_t number) {
	Op o;
	o.number = number;
	return o;
}

const Op kEnd = op(kOpEnd);

// The floating floors: three groups, the first shown; areas of a press; ops 15 and 16; and where each is drawn.
void floors() {
	constexpr std::uint32_t kGroups = 4;
	Zone z;
	z.data.shownFloors = 1;
	for (std::uint32_t group = 0; group < kGroups; ++group) {
		z.data.floors.push_back({group, 1, {static_cast<std::int16_t>(5 + group), kHeight, 4}});
	}
	z.data.floorAreas = {{0, static_cast<std::int16_t>(Facing::Up), false, {5, kHeight, 4}, {1, 0, 0}},
						 {2, static_cast<std::int16_t>(Facing::Up), true, {5, kHeight, 4}, {1, 0, 0}}};
	script::ScriptState scripts;
	FieldState f = at({6, kHeight, 4});
	State &s = f.distortionField;
	const auto shown = [&] {
		std::uint32_t bits = 0;
		for (std::uint32_t group = 0; group < kGroups; ++group) {
			bits |= floorsShown(z, s, group) ? 1u << group : 0;
		}
		return bits;
	};
	pressFloors(z, f, s, scripts, Facing::Down);
	PT_CHECK(shown() == 0b0001 && scripts.sounds.empty());
	pressFloors(z, at({7, kHeight, 4}), s, scripts, Facing::Up);  // past the box
	PT_CHECK(shown() == 0b0001);
	pressFloors(z, f, s, scripts, Facing::Up);
	PT_CHECK(shown() == 0b0100 && scripts.sounds == (std::vector<std::uint16_t>{kFloorSound, kFloorSound}));
	pressFloors(z, f, s, scripts, Facing::Up);  // as they are already
	PT_CHECK(shown() == 0b0100 && scripts.sounds.size() == 2);

	// The two ops, a group at a time, 96 frames apart (tools/harness/distortion_floors.py).
	constexpr int kShown = 71, kHidden = 31;
	Tables tables;
	tables.sequences = {{op(15), kEnd}, {op(16), kEnd}};
	s = {};
	const StartScript none = [](std::uint16_t) -> Result<void> { return {}; };
	std::vector<std::pair<int, std::uint32_t>> changes;
	const auto play = [&](std::uint16_t sequence) {
		s.sequence = Running{sequence};
		std::uint32_t last = shown();
		changes.clear();
		for (int n = 1; s.sequence && n < 1000; ++n) {
			PT_CHECK(frame(tables, z, f, s, scripts, none).has_value());
			if (shown() != last) {
				changes.emplace_back(n, last = shown());
			}
		}
	};
	using Changes = std::vector<std::pair<int, std::uint32_t>>;
	play(0);
	PT_CHECK(changes == (Changes{{kShown, 0b0011}, {kShown + 96, 0b0111}, {kShown + 192, 0b1111}}));
	play(1);
	PT_CHECK(changes == (Changes{{kHidden, 0b0111}, {kHidden + 96, 0b0011}, {kHidden + 192, 0b0001}}));

	// Drawn: at the tile's middle with the kind's offset; a lift under its rider.
	constexpr std::uint16_t kZone = 573, kBelowIt = 574;
	z.data.floors.push_back({0, 22, {5, kHeight, 9}});
	tables.zones = {{kZone, z}, {kBelowIt, Zone{}}};
	tables.zones.at(kBelowIt).data.floors.push_back({0, 0, {}});
	tables.lifts[kZone] = {Lift{0, {6, kHeight, 4}, 0, LiftKind::Down, 0, 2, kLiftAlways}, Lift{1, {9, kHeight, 9}, 0, LiftKind::Up, 0, 8, 4},
						   Lift{2, {1, kHeight, 1}, 0, LiftKind::Platform, 0, 5, kLiftAlways}};
	s = {};
	auto drawn = floating(tables, kZone, f, scripts);
	PT_CHECK(drawn.size() == 9);
	if (drawn.size() == 9) {
		PT_CHECK(drawn[1].kind == 1 && drawn[1].bobs && drawn[1].trodden && !drawn[1].shown && drawn[0].shown);
		PT_CHECK(drawn[1].at == (std::array<std::int32_t, 3>{6 * 16 + 8, kHeight * 16 + 8 - 25, 4 * 16 + 8 - 6}));
		PT_CHECK(!drawn[4].bobs && drawn[5].kind == 2 && drawn[5].shown && drawn[6].kind == 8 && !drawn[6].shown);
		PT_CHECK(drawn[7].kind == 5 && drawn[7].shown && drawn[8].kind == 24 && drawn[8].loops && drawn[8].shown);
	}
	const std::int32_t rest = drawn.at(5).at[1];
	s.ride = distortion::Ride{kZone, 0, 0, 0};
	f.y -= 3 * FieldWorld::kTileUnits;
	drawn = floating(tables, kZone, f, scripts);
	PT_CHECK(drawn.at(5).at[1] == rest - 3 * 16);
	PT_CHECK(floating(tables, 1, f, scripts).empty());
	// 582's way out is there once the story's variable is 14.
	constexpr std::uint16_t kLast = 582, kStory = 0x4055;
	tables.zones[kLast] = Zone{};
	PT_CHECK(script::setVariable(scripts, kStory, 13) && !floating(tables, kLast, f, scripts).at(0).shown);
	PT_CHECK(script::setVariable(scripts, kStory, 14) && floating(tables, kLast, f, scripts).at(0).shown);
	// 580's lift 1 is drawn, slowly, once its flag is on, even under its rider (its lift 0 always).
	constexpr std::uint16_t kLate = 580, kLateFlag = 0x977;
	tables.zones[kLate] = z;
	tables.lifts[kLate] = {Lift{0, {9, kHeight, 9}, 0, LiftKind::Up, 0, 18, kLiftAlways},
						   Lift{1, {6, kHeight, 4}, 0, LiftKind::Down, 0, 19, kLiftAlways}};
	const auto late = [&] { return floating(tables, kLate, f, scripts); };
	PT_CHECK(late().at(5).shown && !late().at(5).slow && !late().at(6).shown && late().at(6).slow);
	s.ride = distortion::Ride{kLate, 1, 0, 0};
	PT_CHECK(!late().at(6).shown);
	const script::ScriptState before = scripts;
	PT_CHECK(script::setFlag(scripts, kLateFlag, true) && late().at(6).shown);
	PT_CHECK(lateLiftComes(kLate, before, scripts) && !lateLiftComes(kLate, scripts, scripts));
	PT_CHECK(!lateLiftComes(kZone, before, scripts));
	// A platform moves with op 1 and is back once the sequence has ended.
	s = {};
	Op out = op(kPlatformOp), home = op(kPlatformOp);
	out.object = home.object = 2;
	out.move = {0, 0, 2};
	out.speed = {0, 0, 2 << 12};
	home.move = {0, 0, -2};
	home.speed = {0, 0, -2 << 12};
	tables.sequences.push_back({out, home, kEnd});
	const std::int32_t still = drawn.at(7).at[2];
	const auto platformAt = [&](Running running) {
		s.sequence = running;
		return floating(tables, kZone, f, scripts).at(7).at[2] - still;
	};
	PT_CHECK(platformAt({2, 0, 1, 5}) == 0 && platformAt({2, 0, kPlatformTravel, 5}) == 10);
	PT_CHECK(platformAt({2, 1, 0, 0}) == 32 && platformAt({2, 1, kPlatformTravel, 5}) == 22);
	s = {};

	// The zone below as its file has it first, whatever changed here, at its place in the shared space.
	tables.zones.at(kBelowIt).origin = {-2, -32, 3};
	s.changedFloors = 1;
	const auto under = floatingBelow(tables, kZone, f, scripts);
	PT_CHECK(under.size() == 1 && under[0].shown == floorsShown(tables.zones.at(kBelowIt), State{}, 0) && !under[0].trodden);
	const auto own = floating(tables, kBelowIt, f, scripts).at(0).at;
	PT_CHECK(under[0].at == (std::array{own[0] - 2 * 16, own[1] - 32 * 16, own[2] + 3 * 16}));
	PT_CHECK(floatingBelow(tables, kLast, f, scripts).empty() && zoneBelow(kZone) == kBelowIt && !zoneBelow(kLast));
	s = {};

	// The draws: the zone's bobbing floors and those of the zone below; a ride down puts up only the next zone below.
	PT_CHECK(floorDraws(tables, kZone) == 5 && floorDraws(tables, kBelowIt) == 1);
	PT_CHECK(floorDraws(tables, kBelowIt, kZone) == 0 && floorDraws(tables, kZone, kBelowIt) == 4);
}

}  // namespace

int main() {
	floors();
	return test::finish("distortion_floors_test");
}
