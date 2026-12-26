// The Distortion World in play (docs/design/distortion-world.md, Hooks in play's step), on the player's ROM.

#include <algorithm>
#include <cstdio>

#include "apps/game_audio.h"
#include "apps/play.h"
#include "apps/play_drawing.h"
#include "render/renderer.h"
#include "rom_fixture.h"
#include "script/state.h"

using namespace pt;
#include "play.h"

namespace pt::play_test {

// Zone 581's step trigger (distortion-world.md, The story's chain): at (84, 65, 76) of the shared space, its grid's
// (10, 44) with the zone's origin (74, 64, 32), while 0x4055 is 8 it starts zone script 4, waits for it, and sets
// 0x4055 to 9. Walked onto from (10, 43), the A pressed now and then for the script's messages.
void distortionTrigger(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 581, kProgress = 0x4055, kBefore = 8, kAfter = 9;
	constexpr std::int32_t kX = 10, kFromZ = 43, kTriggerZ = 44;
	apps::PlayOptions options = base;
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{kX, kFromZ};
	PT_CHECK(script::setVariable(options.scripts, kProgress, kBefore).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 581: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	for (int k = 0; k < 20; ++k) {
		PT_CHECK(g.step({}).has_value());
	}
	int reached = -1, set = -1;
	for (int k = 0; k < 3000 && set < 0; ++k) {
		const bool walking = reached < 0;
		auto stepped = g.step(walking ? sim::FieldInput{.dz = 1} : sim::FieldInput{}, !walking && k % 20 == 0);
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: zone 581: %s\n", stepped.error().message.c_str());
			return;
		}
		if (reached < 0 && g.state().z == kTriggerZ) {
			reached = k;
		}
		if (script::variable(g.scripts(), kProgress) == kAfter) {
			set = k;
		}
	}
	std::printf("play_test: zone 581's trigger: reached at %d, 0x4055 = 9 at %d\n", reached, set);
	PT_CHECK(reached >= 0 && set > reached);
}

// Zone 573's lift (distortion-world.md, Lifts; tools/harness/distortion_lift.py): a step down from (40, 289, 53) of
// the shared space, its grid's (19, 43) with the zone's origin (21, 288, 10), onto the lift at (40, 289, 54) rides it
// into zone 574 at (40, 257, 54), the zone changing 182 frames after the step ends and the ride ending at 307.
void distortionLift(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 573, kBelow = 574, kProgress = 0x4055, kAfterScene = 2;
	constexpr std::int32_t kX = 19, kFromZ = 43;
	apps::PlayOptions options = base;
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{kX, kFromZ};
	PT_CHECK(script::setVariable(options.scripts, kProgress, kAfterScene).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 573: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	PT_CHECK(g.state().y == sim::FieldWorld::kTileUnits);  // the map has no ground there
	for (int k = 0; k < 20; ++k) {
		PT_CHECK(g.step({}).has_value());
	}
	int rode = -1, below = -1, ended = -1;
	for (int k = 0; k < 600 && ended < 0; ++k) {
		auto stepped = g.step(k < 4 ? sim::FieldInput{.dz = 1} : sim::FieldInput{});
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: zone 573: %s\n", stepped.error().message.c_str());
			return;
		}
		const auto &ride = g.state().distortionField.ride;
		if (rode < 0 && ride) {
			rode = k;
		}
		if (below < 0 && g.state().zone == kBelow) {
			below = k;
		}
		if (rode >= 0 && !ride) {
			ended = k;
		}
	}
	// 574's origin is (0, 256, 35) (distortion-world.md, The data files).
	const sim::FieldState &f = g.state();
	const std::array<std::int32_t, 3> at{f.x, f.y / sim::FieldWorld::kTileUnits + 256, f.z + 35};
	std::printf("play_test: zone 573's lift: rode at %d, 574 at %d, ended at %d, zone %d at (%d, %d, %d)\n", rode,
				below, ended, f.zone, at[0], at[1], at[2]);
	PT_CHECK(rode >= 0 && below - rode == 182 && ended - rode == 307);
	PT_CHECK(f.zone == kBelow && at == (std::array<std::int32_t, 3>{40, 257, 54}));
}

// 190 onto a floating floor of zone 573, as the script that leads into the Distortion World asks it: the map has no
// ground there, and the player stands a tile high (distortion-world.md, Coordinates).
void distortionArrival(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 573;
	constexpr std::uint16_t kX = 34, kZ = 30;  // the zone's own tile of the shared space's (55, 40)
	apps::PlayOptions options = base;
	options.scripts.warpTo = script::WarpTo{kZone, kX, kZ, 1};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value() && (*game)->step({}).has_value());
	if (game) {
		const sim::FieldState &s = (*game)->state();
		PT_CHECK(s.zone == kZone && s.x == kX && s.z == kZ && s.y == sim::FieldWorld::kTileUnits);
	}
}

// The first picture at 573's arrival has its listed person, though the load of a near warp's far side starts with it.
void distortionFirstPicture(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 573, kStory = 0x4055, kArrived = 1, kPerson = 129;
	apps::PlayOptions options = base;
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{19, 43};
	PT_CHECK(script::setVariable(options.scripts, kStory, kArrived).has_value());
	auto game = apps::Game::create(image, options);
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	PT_CHECK(game.has_value() && renderer.has_value());
	if (!game || !renderer) {
		return;
	}
	const auto verticesOf = [&](bool hidden) {
		sim::FieldState state = (*game)->state();
		const auto person = std::ranges::find(state.people, kPerson, &sim::Person::id);
		PT_CHECK(person != state.people.end());
		if (person != state.people.end()) {
			person->hidden = hidden;
		}
		auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
		auto scene = drawing ? (*drawing)->at(state, 4.0f / 3) : std::unexpected(drawing.error());
		PT_CHECK(scene.has_value());
		return scene ? scene->vertices.size() : 0;
	};
	PT_CHECK(verticesOf(false) > verticesOf(true));
}

// Zone 573's hop (distortion-world.md, The hop on 0x5A-0x5D): facing down at grid (19, 39), a press hops over the
// 0x5B tiles (19, 40) and (19, 41) to (19, 42), the zone's first trigger, which while 0x4055 is 1 starts a scene.
void distortionHop(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 573, kProgress = 0x4055, kBefore = 1;
	constexpr std::int32_t kX = 19, kFromZ = 39, kTriggerZ = 42;
	apps::PlayOptions options = base;
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{kX, kFromZ};
	options.facing = sim::Facing::Down;
	PT_CHECK(script::setVariable(options.scripts, kProgress, kBefore).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 573's hop: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	for (int k = 0; k < 20; ++k) {
		PT_CHECK(g.step({}).has_value());
	}
	apps::AudioCues cues({}, nullptr);
	int leapt = -1, landed = -1, scene = -1, silent = -1;
	std::vector<std::uint16_t> heard;  // from the leap's start to a frame after it
	for (int k = 0; k < 600 && scene < 0; ++k) {
		auto stepped = g.step(k < 2 ? sim::FieldInput{.dz = 1} : sim::FieldInput{});
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: zone 573's hop: %s\n", stepped.error().message.c_str());
			return;
		}
		const auto sounds = cues.next(g, true).sounds;
		const bool leaps = g.state().motion == sim::Motion::Leap;
		if (leaps || (leapt >= 0 && silent < 0)) {
			heard.insert(heard.end(), sounds.begin(), sounds.end());
		}
		if (!leaps && leapt >= 0 && silent < 0) {
			silent = k;
		}
		if (leapt < 0 && leaps) {
			leapt = k;
		}
		if (landed < 0 && g.state().z == kTriggerZ) {
			landed = k;
		}
		if (landed >= 0 && !g.scripts().contexts.empty()) {
			scene = k;
		}
	}
	std::printf("play_test: zone 573's hop: leapt at %d, on (%d, %d) at %d, a script at %d, 0x4055 = %d\n", leapt,
				g.state().x, g.state().z, landed, scene, script::variable(g.scripts(), kProgress).value_or(0));
	PT_CHECK(heard == std::vector<std::uint16_t>{apps::kLandingSound});
	PT_CHECK(leapt >= 0 && landed - leapt == sim::distortion::kHopFrames && g.state().x == kX && scene >= landed);
}

// Giratina's battle to the way out (distortion-world.md, Listed people at a field start): in 582 with 0x4055 at 13,
// A below Giratina at (15, 13) starts its battle; after the win the field's start sets 0x4055 to 14 and puts up the
// way out, person 0x83 where Giratina stood. A on it and A for YES leads to zone 267, whose scene sets 0x40AA to 2.
void distortionExit(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 582, kOutside = 267, kProgress = 0x4055, kBeforeBattle = 13, kAfter = 14;
	constexpr std::uint16_t kExitPerson = 0x83, kScene = 0x40AA, kSceneDone = 2;
	constexpr int kFrames = 20000, kPressEvery = 10;
	apps::PlayOptions options = base;
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{15, 14};
	options.facing = sim::Facing::Up;
	sim::battle::Battler member;
	member.species = 387;
	member.level = 100;
	member.hp = member.maxHp = 400;
	member.attack = member.defence = member.speed = member.spAttack = member.spDefence = 300;
	member.moves = {44, 0, 0, 0};  // Bite: a Normal move does nothing to a Ghost
	member.pp = {25, 0, 0, 0};
	options.party = {member};
	PT_CHECK(script::setVariable(options.scripts, kProgress, kBeforeBattle).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 582: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	bool fought = false, exitUp = false;
	int frame = 0;
	for (; frame < kFrames && g.state().zone == kZone; ++frame) {
		if (g.battle()) {
			fought = true;
			auto turn = g.choose({});
			PT_CHECK(turn.has_value());
			if (!turn) {
				std::printf("play_test: Giratina's battle: %s\n", turn.error().message.c_str());
				return;
			}
			continue;
		}
		exitUp = exitUp || std::ranges::any_of(g.state().people, [](const sim::Person &p) { return p.id == kExitPerson; });
		// The scene after the battle leaves the player facing person 0x84, below; the way out is above.
		sim::FieldInput pad;
		const bool turning = exitUp && g.scripts().contexts.empty() && g.state().facing != sim::Facing::Up;
		pad.dz = turning ? -1 : 0;
		auto stepped = g.step(pad, !turning && frame % kPressEvery == 0);
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: zone 582: %s\n", stepped.error().message.c_str());
			return;
		}
	}
	for (int k = 0; k < kFrames && g.state().zone == kOutside && script::variable(g.scripts(), kScene) != kSceneDone;
		 ++k) {
		PT_CHECK(g.step({}, k % kPressEvery == 0).has_value());
	}
	const auto value = [&](std::uint16_t id) { return script::variable(g.scripts(), id).value_or(0); };
	std::printf("play_test: Giratina to outside: fought %d, way out up %d, zone %u at %d, 0x4055 %u, 0x40AA %u\n",
				fought, exitUp, g.state().zone, frame, value(kProgress), value(kScene));
	PT_CHECK(fought && exitUp && g.state().zone == kOutside && g.scriptError().empty());
	PT_CHECK(value(kProgress) == kAfter && value(kScene) == kSceneDone);
}

// Zone 582 walked into from below (distortion-world.md, Listed people at a field start;
// tools/harness/distortion_582_walk.py): from (15, 25) with 0x4055 at 10, up held and A pressed for the scene's
// messages. The scene on the way sets 0x4055 to 13; the one person 0x80 is Giratina (look 230) at (15, 13), none of
// zone 583's; A below it at (15, 14) starts the battle.
void distortionWalkIn(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 582, kProgress = 0x4055, kBefore = 10, kAtBattle = 13;
	constexpr std::uint16_t kShadow = 0x80, kGiratinaLook = 230;
	constexpr std::int32_t kX = 15, kFromZ = 25, kBelowZ = 14, kGiratinaZ = 13;
	constexpr int kFrames = 6000, kPressEvery = 8;
	apps::PlayOptions options = base;
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{kX, kFromZ};
	options.facing = sim::Facing::Up;
	sim::battle::Battler member;  // Giratina's battle asks for one able to fight
	member.species = 387;
	member.level = 100;
	member.hp = member.maxHp = 400;
	member.attack = member.defence = member.speed = member.spAttack = member.spDefence = 300;
	member.moves = {44, 0, 0, 0};
	member.pp = {25, 0, 0, 0};
	options.party = {member};
	PT_CHECK(script::setVariable(options.scripts, kProgress, kBefore).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 582's walk: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	int below = -1, began = -1, shadows = 0, others = 0;
	for (int k = 0; k < kFrames && began < 0; ++k) {
		if (g.battle()) {
			began = k;
			break;
		}
		for (const sim::Person &p : g.state().people) {
			if (p.id == kShadow) {
				++(p.x == kX && p.z == kGiratinaZ && p.look == kGiratinaLook ? shadows : others);
			}
		}
		auto stepped = g.step(sim::FieldInput{.dz = -1}, k % kPressEvery == 0);
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: zone 582's walk: %s\n", stepped.error().message.c_str());
			return;
		}
		if (below < 0 && g.state().z == kBelowZ) {
			below = k;
		}
	}
	const auto progress = script::variable(g.scripts(), kProgress).value_or(0);
	std::printf("play_test: zone 582's walk: (15, 14) at %d, battle at %d, Giratina %d, other 0x80 %d, 0x4055 %u\n", below,
				began, shadows, others, progress);
	PT_CHECK(below >= 0 && began > below && shadows > 0 && others == 0 && progress == kAtBattle);
}

// Giratina's battle lost (distortion-world.md, Listed people at a field start): the script that asked for it goes on
// at once, its 236 and 235 white the player out to zone 414; 0x4055 stays 13 and the field's start in 582 does not run.
void distortionLoss(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 582, kWokeIn = 414, kProgress = 0x4055, kBeforeBattle = 13, kExitPerson = 0x83;
	constexpr int kFrames = 20000, kPressEvery = 10;
	apps::PlayOptions options = base;
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{15, 14};
	options.facing = sim::Facing::Up;
	sim::battle::Battler member;
	member.species = 387;
	member.level = 1;
	member.hp = member.maxHp = 1;
	member.attack = member.defence = member.speed = member.spAttack = member.spDefence = 1;
	member.moves = {44, 0, 0, 0};
	member.pp = {25, 0, 0, 0};
	options.party = {member};
	PT_CHECK(script::setVariable(options.scripts, kProgress, kBeforeBattle).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: Giratina lost: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	bool fought = false, exitUp = false;
	int frame = 0;
	for (; frame < kFrames && g.state().zone == kZone; ++frame) {
		if (g.battle()) {
			fought = true;
			auto turn = g.choose({});
			PT_CHECK(turn.has_value());
			if (!turn) {
				std::printf("play_test: Giratina lost: %s\n", turn.error().message.c_str());
				return;
			}
			continue;
		}
		const auto isExit = [](const sim::Person &p) { return p.id == kExitPerson; };
		exitUp = exitUp || std::ranges::any_of(g.state().people, isExit);
		auto stepped = g.step({}, frame % kPressEvery == 0);
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: Giratina lost: %s\n", stepped.error().message.c_str());
			return;
		}
	}
	const auto progress = script::variable(g.scripts(), kProgress).value_or(0);
	std::printf("play_test: Giratina lost: fought %d, way out up %d, zone %u at %d, 0x4055 %u\n", fought, exitUp,
				g.state().zone, frame, progress);
	PT_CHECK(fought && !exitUp && g.state().zone == kWokeIn && progress == kBeforeBattle && g.scriptError().empty());
}

}  // namespace pt::play_test
