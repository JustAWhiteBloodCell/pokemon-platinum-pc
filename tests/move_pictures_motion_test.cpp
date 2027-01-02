// The motions of docs/design/move-pictures.md that are a rule of the pass alone, against positions, angles and shakes
// read from the game's memory.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include "apps/move_pictures.h"
#include "apps/move_pictures_motion.h"
#include "rom_fixture.h"

using namespace pt;
using apps::MovePictures;
using formats::move_animation::Step;

namespace {

using Dots = std::vector<std::array<std::int32_t, 2>>;
constexpr int kTick = 2;  // frames

Dots inDots(const apps::EmitterPath &path) {
	constexpr std::int32_t kUnitsADot = 172;
	Dots out;
	for (const auto &[x, y] : path) {
		out.push_back({x / kUnitsADot, y / kUnitsADot});
	}
	return out;
}

// Recorded paths: 51 by a foe in a single battle and by the player's first in a double one, 140, 384's under the line.
void paths() {
	PT_CHECK(inDots(apps::emitterPath({.from = {59, 17}, .to = {-59, -37}, .passes = 8, .height = 64, .last = 8})) ==
			 (Dots{{59, 17}, {44, 34}, {29, 48}, {14, 55}, {0, 54}, {-15, 42}, {-30, 21}, {-45, -7}, {-59, -37}}));
	PT_CHECK(inDots(apps::emitterPath({.from = {-89, -36}, .to = {40, 23}, .passes = 8, .height = 64, .last = 8})) ==
			 (Dots{{-89, -36}, {-73, -5}, {-57, 23}, {-41, 45}, {-25, 57}, {-9, 59}, {7, 53}, {23, 39}, {40, 23}}));
	PT_CHECK(inDots(apps::emitterPath({.from = {-59, -37}, .to = {59, 17}, .passes = 15, .height = 64, .last = 15})) ==
			 (Dots{{-59, -37}, {-52, -21}, {-44, -5}, {-36, 10}, {-28, 24}, {-20, 36}, {-12, 44}, {-4, 51},
				   {3, 54}, {11, 55}, {19, 54}, {27, 49}, {35, 43}, {43, 35}, {51, 26}, {59, 17}}));
	PT_CHECK(inDots(apps::emitterPath({.from = {59, 17}, .to = {-59, -37}, .passes = 12, .height = -32, .last = 8})) ==
			 (Dots{{59, 17}, {49, 3}, {39, -8}, {29, -20}, {19, -29}, {9, -37}, {0, -42}, {-10, -46}, {-20, -47}}));
	// A part of the way.
	PT_CHECK(inDots(apps::emitterPath({.from = {59, 17}, .to = {-59, -37}, .passes = 8, .first = 4, .last = 5})) ==
			 (Dots{{0, -10}, {-15, -17}}));
}

void tilts() {
	// Steps of 5 degrees, by pass from the third, in 204 and 321.
	constexpr std::array<std::int32_t, 31> kSteps{1, 2, 3, 3, 2, 1, 0, 0, -1, -2, -3, -3, -2, -1, 0, 0,
												  1, 2, 3, 3, 2, 1, 0, 0, -1, -2, -3, -3, -2, -1, 0};
	PT_CHECK(apps::tiltAt(2).steps == 0);
	for (std::size_t k = 0; k < kSteps.size(); ++k) {
		PT_CHECK(apps::tiltAt(static_cast<std::int32_t>(k) + 3).steps == kSteps[k]);
	}
	PT_CHECK(apps::tiltAt(3).down == 0 && apps::tiltAt(4).down == 1 && apps::tiltAt(5).down == 2 && apps::tiltAt(6).down == 2);

	// The player's use leans right first and a foe's left, whichever Pokémon is turned.
	const auto turned = [](std::uint8_t attacker, bool other, std::uint8_t battler) {
		const std::vector<Step> script{{45, other ? std::vector<std::int32_t>{25, 1, 1} : std::vector<std::int32_t>{25, 0}}, {1, {}}, {4, {}}};
		PT_CHECK(MovePictures::whole(script));
		MovePictures p(script, {}, {.attacker = attacker, .target = static_cast<std::uint8_t>(1 - attacker)});
		for (int k = 0; k < 6 * kTick; ++k) {
			p.frame();
		}
		const apps::MoveTurn out = p.turned(battler);
		PT_CHECK(p.turned(battler ^ 1) == apps::MoveTurn{} && (out.angle == 0 || p.moved(battler)[1] == 2));
		for (int k = 0; k < 40 * kTick; ++k) {
			p.frame();
		}
		PT_CHECK(p.ended() && p.turned(battler) == apps::MoveTurn{} && p.moved(battler)[1] == 0);
		return out;
	};
	PT_CHECK(turned(0, false, 0) == (apps::MoveTurn{2730, -16}) && turned(1, false, 1) == (apps::MoveTurn{-2730, 16}));
	PT_CHECK(turned(0, true, 1) == (apps::MoveTurn{2730, -16}) && turned(1, true, 0) == (apps::MoveTurn{-2730, 16}));
}

void quakes() {
	using apps::Quake;
	constexpr int kFirst = 13, kStage = 21;
	PT_CHECK(apps::quakeAt(3) == Quake{} && apps::quakeAt(4).strength == 2 && apps::quakeAt(5).strength == 2);
	PT_CHECK(apps::quakeAt(6).strength == 4 && apps::quakeAt(11).strength == 8);
	PT_CHECK(apps::quakeAt(12) == (Quake{.ground = -12, .strength = 10}));
	PT_CHECK(apps::quakeAt(13) == (Quake{.pokemon = 12, .strength = 10}));
	PT_CHECK(apps::quakeAt(14) == (Quake{.ground = 12, .strength = 10}));
	PT_CHECK(apps::quakeAt(15) == (Quake{.pokemon = -12}) && apps::quakeAt(16) == (Quake{.ground = -12}));
	constexpr std::array<std::int32_t, 7> kDots{12, 10, 8, 6, 4, 2, 1};
	for (int k = 0; k < 7; ++k) {
		const int start = kFirst + kStage * k;
		const std::int32_t dots = kDots[static_cast<std::size_t>(k)];
		const Quake shakes = apps::quakeAt(start);
		PT_CHECK(shakes.pokemon == dots && shakes.strength == 10 && shakes.white == (k % 2 == 1));
		PT_CHECK(apps::quakeAt(start + 1).ground == dots && apps::quakeAt(start + 1).strength == 10);
		PT_CHECK(apps::quakeAt(start + 2) == Quake{.pokemon = -dots});
		PT_CHECK(apps::quakeAt(start + 18).pokemon == -dots && apps::quakeAt(start + 19) == Quake{});
	}
	PT_CHECK(apps::quakeAt(apps::kQuakePasses) == Quake{});

	const std::vector<Step> script{{45, {24, 1, 0}}, {1, {}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script));
	MovePictures p(script, {}, {.attacker = 1, .target = 0});
	for (int k = 0; k < (kFirst + 1) * kTick; ++k) {
		p.frame();
	}
	PT_CHECK(p.moved(0)[0] == 12 && p.moved(1)[0] == 12 && p.ground() == 0 && p.backdrop() == (apps::MoveTint{0, 10}));
	for (int k = 0; k < 160 * kTick; ++k) {
		p.frame();
	}
	PT_CHECK(p.ended() && p.moved(0)[0] == 0 && p.ground() == 0 && p.backdrop().strength == 0);
}

// A dot of one particle a step, which stays where it is born, sent along a path.
void travels() {
	formats::particles::Emitter e;
	e.burst = formats::particles::kOne;
	e.emits = 30;
	e.life = 12;
	e.size = 2 * 172;
	e.widthRatio = formats::particles::kOne;
	e.colour = 0x7FFF;
	e.alpha = 31;
	e.endsItself = true;
	const formats::particles::Effect effect{{e, e}, {{{1, 1, {255, 255, 255, 255}}, {}}}};
	const MovePictures::Files files{{9, std::make_shared<formats::particles::Effect>(effect)}};
	// The kept number, not the last emitter, is the one that goes.
	const std::vector<Step> script{{51, {0, 9}}, {47, {0, 3, 0, 3}}, {46, {0, 1, 3}}, {45, {66, 6, 3, 8, -3, 0, 12, 64}}, {1, {}}, {53, {0}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script));
	apps::ParticlePlay play(effect);
	const std::uint32_t kept = play.start(0, {5, 6, 7}), plain = play.start(1, {5, 6, 7});
	PT_CHECK(kept != plain);
	play.follow(kept, {{172, 0}, {344, 172}});
	for (int k = 0; k < 6; ++k) {
		play.step();
	}
	for (const auto &of : play.emitters()) {
		const auto newest = of.particles.front().home, oldest = of.particles.back().home;
		if (of.id == kept) {
			PT_CHECK(oldest == (apps::ParticlePlay::Vector{172, 0, 7}) && newest == (apps::ParticlePlay::Vector{344, 172, 7}));
		} else {
			PT_CHECK(oldest == (apps::ParticlePlay::Vector{5, 6, 7}) && newest == oldest);
		}
	}
	play.follow(99, {{0, 0}});	// none of that id
	// It bears for 30 steps; the one on the path goes with all it bore when its first particle does.
	const auto has = [&](std::uint32_t id) { return std::ranges::contains(play.emitters(), id, &apps::ParticlePlay::Emitter::id); };
	for (int k = 6; k < 2 + e.life; ++k) {
		play.step();
	}
	PT_CHECK(has(kept) && has(plain));
	play.step();
	PT_CHECK(!has(kept) && has(plain));

	MovePictures p(script, files, {});
	int frame = 0;
	while (!p.ended() && frame < 200) {
		p.frame();
		++frame;
	}
	PT_CHECK(p.ended() && frame > 12 * kTick);

	// Words that no move has leave it to its sounds.
	const auto path = [](std::vector<std::int32_t> words) { return MovePictures::whole(std::vector<Step>{{45, std::move(words)}, {4, {}}}); };
	PT_CHECK(path({65, 6, 0, 0, 0, 0, 8, 64}) && path({65, 8, 0, 0, 0, 0, 8, 64, 0, 2 << 16 | 3}) && path({66, 7, 0, 0, 0, 0, 12, 32, 1}));
	PT_CHECK(!path({65, 6, 0, 0, 0, 0, 0, 64}) && !path({65, 6, 0, 0, 0, 0, 1025, 64}) && !path({65, 6, 0, 0, 0, 5, 8, 64}));
	PT_CHECK(!path({65, 8, 0, 0, 0, 0, 8, 64, 0, 3 << 16 | 2}) && !path({65, 8, 0, 0, 0, 0, 8, 64, 0, 9}) && !path({65, 8, 0, 0, 0, 0, 8, 64, 0, -1}));
	PT_CHECK(!path({65, 9, 0, 0, 0, 0, 19, 64, 0, 0, 1}) && !path({66, 7, 0, 0, 0, 0, 12, 32, 2}) && !path({66, 6, 0, 2000, 0, 0, 12, 32}));
	PT_CHECK(!path({25, 1, 2}));
}

// The middle of all that is drawn, in dots.
std::array<double, 2> middleOf(const apps::ParticlePlay &play) {
	formats::Image out{256, 192, std::vector<std::uint8_t>(std::size_t{256} * 192 * 4)};
	apps::drawParticles(out, play);
	double x = 0, y = 0, n = 0;
	for (std::size_t k = 0; k < out.rgba.size() / 4; ++k) {
		if (out.rgba[4 * k + 3] != 0) {
			x += static_cast<double>(k % 256) + 0.5;
			y += static_cast<double>(k / 256) + 0.5;
			++n;
		}
	}
	return {x / n, y / n};
}

// Where the one dot of a still effect is drawn: its middle, in dots.
std::array<double, 2> drawnAt(const formats::particles::Emitter &e, const apps::ParticleAim &aim, apps::ParticlePlay::Vector place) {
	const formats::particles::Effect effect{{e}, {{{1, 1, {255, 255, 255, 255}}, {}}}};
	apps::ParticlePlay play(effect);
	play.start(0, place, aim);
	for (int k = 0; k < 4; ++k) {
		play.step();
	}
	return middleOf(play);
}

formats::particles::Emitter stillDot() {
	formats::particles::Emitter e;
	e.burst = formats::particles::kOne;
	e.emits = 1;
	e.life = 20;
	e.size = 4 * 172;
	e.widthRatio = formats::particles::kOne;
	e.colour = 0x7FFF;
	e.alpha = 31;
	return e;
}

// The slant view of 109: a dot at these distances from its emitter, and where the game showed the dot's middle.
void slant() {
	struct Seen {
		apps::ParticlePlay::Vector off;
		double x, y;
	};
	constexpr std::array<Seen, 7> kSeen{{{{0, 0, 0}, 106, 137}, {{8000, 0, 0}, 139, 114}, {{16000, 0, 0}, 172, 90},
										 {{0, 8000, 0}, 106, 104}, {{0, 0, 8000}, 72.5, 114}, {{0, 0, 16000}, 40, 90},
										 {{8000, 4000, 6000}, 114, 80}}};
	for (const Seen &seen : kSeen) {
		const auto at = drawnAt(stillDot(), {.aslant = true}, {-6568 + seen.off[0], -4000 + seen.off[1], 64 + seen.off[2]});
		PT_CHECK(std::abs(at[0] - seen.x) <= 1 && std::abs(at[1] - seen.y) <= 1);
	}
}

// One that stays with its emitter is drawn where the path's next step has put it; any other where it was born.
void carried() {
	constexpr int kSteps = 9, kShownAfter = 2, kADot = 172, kStepDots = 10;
	for (const bool stays : {true, false}) {
		formats::particles::Emitter e = stillDot();
		e.particlesStay = stays;
		const formats::particles::Effect effect{{e}, {{{1, 1, {255, 255, 255, 255}}, {}}}};
		apps::ParticlePlay play(effect);
		apps::EmitterPath path;
		for (int k = 0; k < 2 * kSteps; ++k) {
			path.push_back({k * kStepDots * kADot, 0});
		}
		play.follow(play.start(0, {0, 0, 0}, {}), path);
		for (int k = 0; k < kSteps; ++k) {
			play.step();
		}
		const double right = middleOf(play)[0] - 128;
		PT_CHECK(std::abs(right - (stays ? kStepDots * (kSteps - kShownAfter - 1) : 0)) < 0.6);
	}
}

// A square whose middle is moved down its own height, turned by a quarter: it goes to the side.
void movedMiddle() {
	formats::particles::Emitter e = stillDot();
	e.middle = {0, -formats::particles::kOne};
	const auto upright = drawnAt(e, {}, {0, 0, 0});
	PT_CHECK(std::abs(upright[0] - 128) < 0.1 && std::abs(upright[1] - 100) < 0.1);
	e.firstAngle = 0xC000;
	const auto turned = drawnAt(e, {}, {0, 0, 0});
	PT_CHECK(std::abs(turned[0] - 124) < 0.6 && std::abs(turned[1] - 96) < 0.6);
}

}  // namespace

int main() {
	paths();
	tilts();
	quakes();
	travels();
	slant();
	movedMiddle();
	carried();
	return test::finish("move_pictures_motion_test");
}
