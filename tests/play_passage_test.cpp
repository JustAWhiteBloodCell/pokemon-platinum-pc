// The passage of a walked warp (field-movement.md, Fades of a warp): each kind, in the player's ROM, on the warps
// tools/harness/field_warp_fades.py measured.

#include <array>
#include <cstdio>
#include <optional>
#include <utility>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "play.h"
#include "rom_fixture.h"

using namespace pt;

namespace pt::play_test {

namespace {

constexpr std::uint16_t kLeaves = 1539;

struct Case {
	const char *name;
	std::uint16_t zone;
	std::array<std::int32_t, 2> at;
	sim::Facing facing;
	std::uint16_t to;
	sim::PassageKind kind;
	std::uint16_t sound;
	sim::CoverShape out, in;
	bool white;
	bool walks;  // a tile after the arrival
};

// What a warp showed, frame by frame.
struct Seen {
	std::vector<std::uint16_t> sounds;
	std::optional<int> sound, cover, warp, back;  // frames: the first sound, the fade out and in, the change of zone
	std::vector<sim::Cover> out, in;
	std::array<std::int32_t, 2> arrived{};
	bool hiddenAfter = false;
};

sim::FieldInput push(sim::Facing way) {
	switch (way) {
	case sim::Facing::Up: return {.dz = -1};
	case sim::Facing::Down: return {.dz = 1};
	case sim::Facing::Left: return {.dx = -1};
	case sim::Facing::Right: return {.dx = 1};
	}
	return {};
}

Seen watch(apps::Game &g, sim::Facing way) {
	constexpr int kMost = 400;
	Seen seen;
	const std::uint16_t from = g.state().zone;
	bool begun = false;
	for (int k = 0; k < kMost && !(begun && !sim::passing(g.state())); ++k) {
		PT_CHECK(g.step(begun ? sim::FieldInput{} : push(way), begun).has_value());  // A does nothing on the way
		const sim::FieldState &s = g.state();
		begun = begun || s.passage;
		PT_CHECK(sim::load(sim::save(s)) == s);
		if (begun && !g.heard().sounds.empty()) {
			seen.sound = seen.sound.value_or(k);
			seen.sounds.insert(seen.sounds.end(), g.heard().sounds.begin(), g.heard().sounds.end());
		}
		if (!seen.warp && s.zone != from) {
			seen.warp = k;
			seen.arrived = {s.x, s.z};
		}
		if (const auto cover = sim::passageCover(s)) {
			auto &list = cover->in ? seen.in : seen.out;
			(cover->in ? seen.back : seen.cover) = (cover->in ? seen.back : seen.cover).value_or(k);
			if (list.empty() || list.back() != *cover) {
				list.push_back(*cover);
			}
		}
		seen.hiddenAfter = seen.hiddenAfter || (seen.warp && sim::hiddenInWarp(s));
	}
	PT_CHECK(begun && !sim::passing(g.state()));
	return seen;
}

}  // namespace

void warpPassages(const rom::Image &image, const apps::PlayOptions &base) {
	using enum sim::PassageKind;
	using enum sim::Facing;
	using enum sim::CoverShape;
	constexpr std::uint16_t kHouseDoorOpens = 1541, kHouseDoorShuts = 1543, kGlassDoorOpens = 1544, kEscalatorRuns = 1557;
	const std::array cases{
		Case{"out, down", 28, {13, 18}, Down, 3, Outdoors, kLeaves, Even, FromBottom, false, true},
		Case{"out, right", 110, {10, 7}, Right, 356, Outdoors, kLeaves, Even, FromRight, false, false},
		Case{"out, left", 109, {1, 7}, Left, 354, Outdoors, kLeaves, Even, FromLeft, false, false},
		Case{"out, up", 107, {5, 3}, Up, 253, Outdoors, kLeaves, Even, FromTop, false, false},
		Case{"out to a door", 4, {3, 11}, Down, 3, Outdoors, kLeaves, Even, Even, false, true},
		Case{"in at a door", 3, {180, 756}, Up, 24, Door, kHouseDoorOpens, Even, Even, false, false},
		Case{"in at a glass door", 418, {177, 843}, Up, 420, Door, kGlassDoorOpens, Even, Even, false, false},
		Case{"side stairs", 8, {6, 3}, Right, 9, Stairs, kLeaves, Even, Even, false, false},
		Case{"escalator", 6, {3, 10}, Left, 7, Escalator, kEscalatorRuns, Even, Even, false, false},
		Case{"into a cave", 45, {300, 795}, Down, 198, IntoCave, kLeaves, Circle, Even, false, true},
		Case{"out of a cave", 198, {11, 2}, Up, 45, OutOfCave, kLeaves, Even, Even, true, false},
		Case{"cave to cave", 199, {15, 2}, Up, 198, Plain, kLeaves, Even, Even, false, false},
	};
	for (const Case &c : cases) {
		apps::PlayOptions options = base;
		options.zone = c.zone;
		options.at = c.at;
		options.facing = c.facing;
		options.passages = true;
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game) {
			continue;
		}
		const Seen seen = watch(**game, c.facing);
		const sim::FieldState &s = (*game)->state();
		const auto facing = static_cast<int>(s.facing);
		std::printf("play_test: %s: sound %d, fade %d, warp %d, back %d; zone %d (%d, %d) facing %d\n", c.name,
					seen.sound.value_or(-1), seen.cover.value_or(-1), seen.warp.value_or(-1), seen.back.value_or(-1), s.zone,
					s.x, s.z, facing);
		PT_CHECK(s.zone == c.to && seen.sound && seen.cover && seen.warp && seen.back);
		if (!seen.sound || !seen.cover || !seen.warp || !seen.back) {
			continue;
		}
		PT_CHECK(!seen.sounds.empty() && seen.sounds.front() == c.sound);
		// The first step of the fade is seen two frames after it begins, and the zone changes 26 frames after that.
		PT_CHECK(*seen.warp - *seen.cover == sim::kLeaveFrames - sim::kPassageStepFrames);
		PT_CHECK(seen.out.size() == sim::kPassageFadeSteps && seen.in.size() == sim::kPassageFadeSteps);
		PT_CHECK(seen.out.back().steps == sim::kPassageFadeSteps && seen.in.front().steps == 0);
		PT_CHECK(seen.out.front().shape == c.out && seen.in.front().shape == c.in);
		PT_CHECK(seen.out.front().white == c.white && seen.in.front().white == c.white);
		PT_CHECK(s.z == seen.arrived[1] + (c.walks ? 1 : 0) && seen.hiddenAfter == c.walks);
		if (c.kind == Door) {
			// The glass door shuts without a sound. The fade began 48 frames after the sound, and 76 at the glass door.
			const bool glass = c.sound == kGlassDoorOpens;
			PT_CHECK(glass ? seen.sounds.size() == 1 : seen.sounds.size() == 2 && seen.sounds[1] == kHouseDoorShuts);
			PT_CHECK(*seen.cover - *seen.sound == (glass ? 76 : 48) + sim::kPassageStepFrames);
		} else if (c.kind == Stairs) {
			PT_CHECK(s.x == seen.arrived[0] + (s.facing == Left ? -1 : 1));  // from beside them onto their tile
		}
		if (c.in == Even && c.walks && c.kind == Outdoors) {
			PT_CHECK(seen.sounds.back() == kGlassDoorOpens || seen.sounds.size() > 1);  // the door outside
		}
	}
	// Without the option a warp is made at once, as tests and tools have it.
	apps::PlayOptions plain = base;
	plain.zone = 28;
	plain.at = std::array<std::int32_t, 2>{13, 18};
	plain.facing = Down;
	if (auto game = apps::Game::create(image, plain); game) {
		int k = 0;
		for (; k < 8 && (*game)->state().zone == 28; ++k) {
			PT_CHECK((*game)->step({.dz = 1}).has_value() && !(*game)->state().passage);
		}
		PT_CHECK((*game)->state().zone == 3);
	} else {
		PT_CHECK(false);
	}
	// The covers' pictures: what shows after two steps of each window, and the plain fade's levels.
	const auto alpha = [](const sim::Cover &cover, std::size_t x, std::size_t y) {
		const render::Picture p = apps::warpPicture(cover);
		return p.rgba.at((y * p.extent.width + x) * render::kRgbaBytes + render::kAlpha);
	};
	PT_CHECK(alpha({FromBottom, true, false, 2}, 0, 128) == 0 && alpha({FromBottom, true, false, 2}, 0, 127) == 255);
	PT_CHECK(alpha({FromTop, true, false, 2}, 0, 63) == 0 && alpha({FromTop, true, false, 2}, 0, 64) == 255);
	PT_CHECK(alpha({FromLeft, true, false, 2}, 84, 0) == 0 && alpha({FromLeft, true, false, 2}, 85, 0) == 255);
	PT_CHECK(alpha({FromRight, true, false, 2}, 170, 0) == 0 && alpha({FromRight, true, false, 2}, 169, 0) == 255);
	PT_CHECK(alpha({Circle, false, false, 5}, 128, 96) == 0 && alpha({Circle, false, false, 5}, 80, 96) == 255);
	PT_CHECK(alpha({Even, false, false, 6}, 0, 0) == 255 && alpha({Even, true, false, 5}, 0, 0) == (2 * 255 + 8) / 16);
}

namespace {

constexpr std::uint16_t kRepel = 79;
constexpr std::size_t kItems = 0;  // the bag's pocket

// What each walked step counts (field-movement.md, Friendship by walking): the repel, the egg cycle, friendship and the
// variable 534 reads.
struct StepCounts {
	int repel = 0, egg = 0, friendship = 0, walked = 0;
	bool operator==(const StepCounts &) const = default;
};
StepCounts stepCounts(const apps::Game &g) {
	constexpr std::uint16_t kWalkedSteps = 0x403A;
	return {g.wild().repel, g.eggSteps(), g.wild().friendshipSteps, script::variable(g.scripts(), kWalkedSteps).value_or(0)};
}
// A lead and an egg, a repel at work, and counts that no step here ends.
void countSteps(apps::PlayOptions &options) {
	sim::battle::Battler lead;
	lead.species = 393;
	lead.level = 6;
	lead.hp = lead.maxHp = 23;
	options.party = {lead};
	options.bag[kItems] = {{kRepel, 2}};
	options.eggSteps = 7;
	options.friendshipSteps = 7;
}
// One walked step, of a player who stands, moves every count.
void nextStepCounts(apps::Game &g, sim::FieldInput way) {
	const StepCounts was = stepCounts(g);
	const auto tile = std::pair{g.state().x, g.state().z};
	for (int k = 0; k < 60 && (std::pair{g.state().x, g.state().z} == tile || g.state().motion != sim::Motion::Stand); ++k) {
		PT_CHECK(g.step(std::pair{g.state().x, g.state().z} == tile ? way : sim::FieldInput{}).has_value());
	}
	PT_CHECK((stepCounts(g) == StepCounts{was.repel - 1, was.egg + 1, was.friendship + 1, was.walked + 1}));
}

}  // namespace

// Stairs walk the player off themselves (field-movement.md, Warps), which counts for nothing: from the friend's
// house (zone 412) up to their room.
void stairsCountNoStep(const rom::Image &image, const apps::PlayOptions &base) {
	apps::PlayOptions options = base;
	options.zone = 412;
	options.at = std::array<std::int32_t, 2>{2, 3};
	options.facing = sim::Facing::Right;
	options.passages = true;
	countSteps(options);
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::Game &g = **game;
	PT_CHECK(g.useRepel(kRepel).has_value());
	const StepCounts before = stepCounts(g);
	const auto rests = [&g] { return g.state().motion == sim::Motion::Stand && !sim::passing(g.state()); };
	for (int k = 0; k < 400 && (g.state().zone == 412 || !rests()); ++k) {
		PT_CHECK(g.step(g.state().zone == 412 ? sim::FieldInput{.dx = 1, .passages = true}
											  : sim::FieldInput{.passages = true}).has_value());
	}
	PT_CHECK(g.state().zone == 413 && rests() && stepCounts(g) == before);
}

// The walk out of a door (field-movement.md, Out of a door): out of the Pokémon Center onto its door in zone 418, the
// player is hidden on the door, walks one tile down on the field's frames while the pad is not read, and is free at
// kExitEnd; arriving inside on the mat starts no walk.
void walksOutOfDoor(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kTown = 418;
	constexpr std::int32_t kDoorX = 177, kDoorZ = 842;
	apps::PlayOptions options = base;
	options.zone = kTown;
	options.at = std::array<std::int32_t, 2>{kDoorX, kDoorZ + 1};
	options.facing = sim::Facing::Up;
	countSteps(options);
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	apps::Game &g = **game;
	PT_CHECK(g.useRepel(kRepel).has_value());
	for (int k = 0; k < 120 && g.state().zone == kTown; ++k) {
		PT_CHECK(g.step({.dz = -1}).has_value());
	}
	PT_CHECK(g.state().zone != kTown && !g.state().doorExit);
	for (int k = 0; k < 120 && g.state().zone != kTown; ++k) {
		PT_CHECK(g.step({.dz = 1}).has_value());
	}
	const sim::FieldState &s = g.state();
	PT_CHECK(s.zone == kTown && s.x == kDoorX && s.z == kDoorZ && s.doorExit && s.facing == sim::Facing::Down);
	PT_CHECK(sim::hiddenInWarp(s));
	if (!s.doorExit)
		return;
	// The Pokémon Center's door is a heavy one: 1544 as it opens, nothing as it closes (the harness heard the same).
	constexpr std::uint16_t kHeavyOpens = 1544;
	PT_CHECK(g.heard().sounds == std::vector<std::uint16_t>{kHeavyOpens});
	PT_CHECK(script::doorSound(s.doorExit->model, script::kDoorCloses) == std::nullopt);
	const StepCounts counted = stepCounts(g);
	std::uint16_t was = s.doorExit->elapsed;
	bool walked = false;
	for (int k = 0; k < sim::kExitEnd && g.state().doorExit; ++k) {
		PT_CHECK(g.step({.dx = 1}).has_value());  // not read: the player goes only down
		const sim::FieldState &now = g.state();
		if (!now.doorExit)
			break;
		was = now.doorExit->elapsed;
		PT_CHECK(sim::hiddenInWarp(now) == (was < sim::kExitShown));
		PT_CHECK(now.x == kDoorX && now.z == (was < sim::kExitClose ? kDoorZ : kDoorZ + 1));
		walked = walked || now.motion == sim::Motion::Walk;
	}
	PT_CHECK(walked && was + 1 == sim::kExitEnd && !g.state().doorExit);
	PT_CHECK(g.state().x == kDoorX && g.state().z == kDoorZ + 1 && g.state().motion == sim::Motion::Stand);
	for (int k = 0; k < 4; ++k) {  // the pad is read again: right turns the player
		PT_CHECK(g.step({.dx = 1}).has_value());
	}
	PT_CHECK(g.state().facing == sim::Facing::Right && stepCounts(g) == counted);
	for (int k = 0; k < 40 && g.state().motion != sim::Motion::Stand; ++k) {
		PT_CHECK(g.step({}).has_value());
	}
	nextStepCounts(g, {.dz = 1});
}

// A step of the pad over a border, both ways: the zone changes on its second frame and the field then stands still
// (field-movement.md, A step over a border; tools/harness/field_border.py).
static void borderStepped(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kRoute = 342, kTown = 411, kStep = 16, kStandstill = 3;
	constexpr std::int32_t kX = 112, kBorder = 864;  // the town's first row
	for (const bool north : {true, false}) {
		apps::PlayOptions options = base;
		options.zone = north ? kTown : kRoute;
		options.at = std::array<std::int32_t, 2>{kX, north ? kBorder : kBorder - 1};
		const auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game) {
			continue;
		}
		apps::Game &g = **game;
		const sim::FieldState &s = g.state();
		const sim::FieldInput on{.dz = static_cast<std::int8_t>(north ? -1 : 1)};
		const std::int32_t from = s.z;
		for (int k = 0; k < 40 && s.motion != sim::Motion::Walk; ++k) {
			PT_CHECK(g.step(on).has_value());
		}
		PT_CHECK(s.frame == 0 && s.zone == options.zone);
		PT_CHECK(g.step(on).has_value());
		PT_CHECK(s.zone == (north ? kRoute : kTown) && s.z == from && s.frame == 1 && s.standstill == kStandstill);
		const sim::FieldState entered = s;
		int frames = 2;  // the step's two so far
		for (int k = 0; k < kStandstill; ++k, ++frames) {
			PT_CHECK(g.step({}).has_value() && s.frame == entered.frame && s.people == entered.people);
		}
		for (; frames < 40 && s.z == from; ++frames) {
			PT_CHECK(g.step({}).has_value());
		}
		PT_CHECK(frames == kStep + kStandstill && s.motion == sim::Motion::Stand && s.zone != options.zone);
	}
}

// The player walks from Route 201 into Twinleaf Town while a person walks too, by a script's lists and by the pad
// (field-movement.md, A script's walk over a border; tools/harness/script_border.py).
void borderWalked(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kRoute = 342, kTown = 411, kPlayer = 255, kDown = 13, kLeft = 14, kSteps = 12, kPlayerSteps = 6;
	borderStepped(image, base);
	constexpr std::uint16_t kBoth = 3, kRouteOnly = 2, kTownOnly = 4, kTownFlag = 372;
	constexpr std::int32_t kX = 111, kZ = 861, kBorder = 864;
	struct Case {
		std::uint16_t who;  // walks 12 tiles left
		bool kept, stays;
		std::int32_t x, z;  // where they start
	};
	for (const Case &c : {Case{kBoth, false, true, 109, 856}, Case{kRouteOnly, true, true, 112, 855},
						  Case{kRouteOnly, false, false, 112, 855}}) {
		apps::PlayOptions options = base;
		options.zone = kRoute;
		options.at = std::array<std::int32_t, 2>{kX, kZ};
		options.scripts.moves = {{c.who, {{kLeft, kSteps}}}, {kPlayer, {{kDown, kPlayerSteps}}}};
		options.scripts.moving = 2;
		options.scripts.keeps = {{c.who, c.kept}};
		PT_CHECK(script::setFlag(options.scripts, kTownFlag, true).has_value());
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game) {
			continue;
		}
		const sim::FieldState &s = (*game)->state();
		const auto person = [&](std::uint16_t id) { return std::ranges::find(s.people, id, &sim::Person::id); };
		// By the look too: Twinleaf Town has a person of its own with the id of the one both zones list.
		const std::uint16_t look = person(c.who)->look;
		const auto walker = [&] {
			return std::ranges::find_if(s.people, [&](const sim::Person &p) { return p.id == c.who && p.look == look; });
		};
		std::uint16_t zone = kRoute;
		for (int frame = 0; frame < 300 && (frame < 2 || (*game)->scripts().moving > 0); ++frame) {
			PT_CHECK((*game)->step({}).has_value());
			if (std::exchange(zone, s.zone) != s.zone) {
				// As the step over the border begins, and the person is on the third tile of their own walk.
				PT_CHECK(s.zone == kTown && s.z == kBorder - 1 && s.motion == sim::Motion::Walk && s.frame == 1);
				PT_CHECK(person(kTownOnly) != s.people.end() && (walker() != s.people.end()) == c.stays);
				PT_CHECK(!c.stays || (walker()->x == c.x - 2 && walker()->z == c.z && walker()->frame == 1));
				PT_CHECK(sim::load(sim::save(s)) == s);
			}
		}
		PT_CHECK(zone == kTown && s.x == kX && s.z == kZ + kPlayerSteps && (*game)->scripts().moving == 0 && s.scripted.empty());
		PT_CHECK(!c.stays || (walker() != s.people.end() && walker()->x == c.x - kSteps && walker()->z == c.z));
	}
	// By the pad, a person both zones list stays where they had walked to. The town's event for them has no script and
	// the route's number in its flag word, and the flag of that number does not hide them (script_zone_flag.py).
	apps::PlayOptions options = base;
	PT_CHECK(script::setFlag(options.scripts, kRoute, true).has_value());
	options.zone = kRoute;
	options.at = std::array<std::int32_t, 2>{kX, kBorder - 1};
	options.scripts.moves = {{kBoth, {{kLeft, 2}}}};
	options.scripts.moving = 1;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	const sim::FieldState &s = (*game)->state();
	const std::uint16_t look = std::ranges::find(s.people, kBoth, &sim::Person::id)->look;
	for (int frame = 0; frame < 120 && s.zone == kRoute; ++frame) {
		PT_CHECK((*game)->step(frame < 40 ? sim::FieldInput{} : sim::FieldInput{0, 1}).has_value());
	}
	const auto who = std::ranges::find_if(
		s.people, [&](const sim::Person &p) { return p.id == kBoth && p.look == look; });
	PT_CHECK(s.zone == kTown && who != s.people.end() && who->x == 107 && who->z == 856 && who->scriptless);
}

}  // namespace pt::play_test
