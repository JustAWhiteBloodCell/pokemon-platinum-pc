// The heal at a Pokémon Center (docs/design/overworld-view.md, At a Pokémon Center): after a lost battle and by a talk.
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "apps/play.h"
#include "apps/play_drawing.h"
#include "play.h"
#include "render/renderer.h"
#include "rom_fixture.h"

namespace pt::play_test {
namespace {

constexpr std::uint16_t kCenter = 420, kCentreScript = 0x7E5;
constexpr std::uint16_t kFrame = 180, kBallFrames = 34;  // script_center.py: 571 waits 180 + 34 a ball

std::vector<sim::battle::Battler> partyOf(const std::vector<bool> &eggs) {
	std::vector<sim::battle::Battler> out;
	for (const bool egg : eggs) {
		sim::battle::Battler b;
		b.species = 387;
		b.level = 5;
		b.maxHp = 20;
		b.hp = egg ? 20 : 1;
		b.egg = egg;
		out.push_back(b);
	}
	return out;
}

// What the nurse's script showed: the frames 571's machine worked, its balls, their sounds, whether the player's look
// and the nurse's bow came, and the party healed.
struct Healed {
	int frames = 0, sounds = 0, bows = 0, poses = 0;
	std::uint8_t balls = 0;
	bool healed = false;
	bool operator==(const Healed &) const = default;
};

Healed heal(const rom::Image &image, apps::PlayOptions options, const std::vector<bool> &eggs, bool afterLoss) {
	options.zone = kCenter;
	options.at = std::array<std::int32_t, 2>{8, 6};
	options.facing = sim::Facing::Up;
	options.party = partyOf(eggs);
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	Healed out;
	if (!made) {
		return out;
	}
	apps::Game &g = **made;
	if (afterLoss) {
		PT_CHECK(g.startScript(kCentreScript).has_value());
	}
	constexpr int kMost = 4000, kPressEvery = 8;
	bool started = afterLoss;
	for (int frame = 0; frame < kMost && (!started || !g.scripts().contexts.empty()); ++frame) {
		// A second press after the end would start a talk again.
		PT_CHECK(g.step({}, frame % kPressEvery == 0 && (started || frame == 0), false));
		const script::ScriptState &s = g.scripts();
		started = started || !s.contexts.empty();
		if (s.healMachine) {
			++out.frames;
			out.balls = s.healMachine->balls;
		}
		for (const std::uint16_t sound : g.heard().sounds) {
			out.sounds += sound == script::kHealBallSound ? 1 : 0;
		}
		const auto picture = apps::handOverPicture(g.state().scripted);
		constexpr std::size_t kArmsDown = 5;
		out.poses += s.handingOver && picture && *picture != kArmsDown ? 1 : 0;
		for (const sim::Person &p : g.state().people) {
			constexpr std::size_t kNursePictures = 17;
			out.bows += apps::bowPicture(g.state().scripted, p.index, kNursePictures) ? 1 : 0;
		}
	}
	PT_CHECK(g.scriptError().empty() && !g.scripts().handingOver && !g.scripts().healMachine);
	out.healed = std::ranges::all_of(g.wild().party, [](const sim::battle::Battler &b) { return b.hp == b.maxHp; });
	return out;
}

}  // namespace

void atTheCenter(const rom::Image &image, const apps::PlayOptions &base) {
	// A ball for each Pokémon that is not an egg, from the party as play keeps it, and the wait by the balls.
	for (const bool afterLoss : {true, false}) {
		for (const auto &[eggs, balls] : {std::pair{std::vector<bool>{false}, 1}, {std::vector<bool>(6, false), 6},
										  {std::vector<bool>{false, true, false}, 2}}) {
			const Healed got = heal(image, base, eggs, afterLoss);
			PT_CHECK(got.balls == balls && got.sounds == balls && got.healed);
			PT_CHECK(got.frames == kFrame + kBallFrames * balls);
			PT_CHECK(got.bows == 16 && got.poses == 2 * 38);
		}
	}
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	apps::PlayOptions options = base;
	options.zone = kCenter;
	options.at = std::array<std::int32_t, 2>{8, 6};
	options.facing = sim::Facing::Up;
	auto game = apps::Game::create(image, options);
	auto drawing = renderer ? apps::PlayDrawing::create(*renderer, image, tree, nullptr, options)
							: std::unexpected(rom::Error{"no renderer"});
	PT_CHECK(renderer.has_value() && game.has_value() && drawing.has_value());
	if (!renderer || !game || !drawing) {
		return;
	}
	const auto triangles = [&](std::optional<script::HealMachine> machine, bool handingOver) {
		(*drawing)->showHealing(machine, handingOver);
		auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
		PT_CHECK(scene.has_value());
		std::size_t count = 0;
		for (const auto &batch : scene ? scene->main.batches : std::vector<render::Batch>{}) {
			count += batch.count / 3;
		}
		return count;
	};
	const std::size_t none = triangles(std::nullopt, false);
	PT_CHECK(triangles(std::nullopt, true) == none);
	using script::HealMachine;
	PT_CHECK(triangles(HealMachine{6, 3}, false) == none);
	const std::size_t one = triangles(HealMachine{6, 4}, false), six = triangles(HealMachine{6, 174}, false);
	PT_CHECK(one > none && six - none == 6 * (one - none));
	PT_CHECK(triangles(HealMachine{6, 222}, false) == six && triangles(HealMachine{6, 380}, false) == six);
}

}  // namespace pt::play_test
