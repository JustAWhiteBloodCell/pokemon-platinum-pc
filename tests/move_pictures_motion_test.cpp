// The motions of docs/design/move-pictures.md that are a rule of the pass alone, against positions, angles and shakes
// read from the game's memory.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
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
	PT_CHECK(turned(0, false, 0) == (apps::MoveTurn{2730, -16, 51}) && turned(1, false, 1) == (apps::MoveTurn{-2730, 16, 51}));
	PT_CHECK(turned(0, true, 1) == (apps::MoveTurn{2730, -16, 51}) && turned(1, true, 0) == (apps::MoveTurn{-2730, 16, 51}));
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
	PT_CHECK(path({65, 9, 0, 0, 0, 0, 19, 64, 0, 0, 1}) && !path({65, 9, 0, 0, 0, 0, 20, 64, 0, 0, 1}) && !path({66, 7, 0, 0, 0, 0, 12, 32, 2}) && !path({66, 6, 0, 2000, 0, 0, 12, 32}));
	PT_CHECK(!path({25, 1, 2}));
}

// Psywave's emitter, where the game's memory had it at passes of its way and after it, by the player and by a foe.
void waves() {
	constexpr std::array<std::size_t, 9> kPasses{0, 1, 2, 5, 10, 18, 19, 20, 35};
	using Place = std::array<std::int32_t, 2>;
	struct Seen {
		apps::PathShape shape;
		std::array<Place, 9> at;
	};
	constexpr std::array<Seen, 2> kSeen{{
		{{{-59, -37}, {59, 17}, 19, 0, 0, 40, true},
		 {{{-10148, -6364}, {-9116, -4759}, {-8084, -3099}, {-4816, 140}, {516, -1548}, {8944, -2}, {9976, 1485}, {9976, 2752}, {9976, -1344}}}},
		{{{59, 17}, {-59, -37}, 19, 0, 0, 40, true},
		 {{{10148, 2924}, {8944, 3669}, {7912, 4297}, {4644, 4440}, {-688, -2064}, {-9116, -8430}, {-10148, -7631}, {-10148, -6364}, {-10148, -10460}}}},
	}};
	for (const Seen &seen : kSeen) {
		const auto path = apps::emitterPath(seen.shape);
		for (std::size_t k = 0; k < kPasses.size(); ++k) {
			PT_CHECK(path.at(kPasses[k]) == seen.at[k]);
		}
	}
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
std::array<double, 2> drawnAt(const formats::particles::Emitter &e, const apps::ParticleAim &aim, apps::ParticlePlay::Vector place, bool deep = false) {
	const formats::particles::Effect effect{{e}, {{{1, 1, {255, 255, 255, 255}}, {}}}};
	apps::ParticlePlay play(effect);
	if (deep) {
		play.deepen();
	}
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
		const auto at = drawnAt(stillDot(), {.eye = {.aslant = true}}, {-6568 + seen.off[0], -4000 + seen.off[1], 64 + seen.off[2]});
		PT_CHECK(std::abs(at[0] - seen.x) <= 1 && std::abs(at[1] - seen.y) <= 1);
	}
}

// Bubble's view from below: its two starts, and a dot one unit along each axis from the first.
void fromBelow() {
	struct Seen {
		apps::ParticlePlay::Vector place;
		double x, y;
	};
	constexpr std::array<Seen, 5> kSeen{{{{-5760, -4352, 0}, 97, 121}, {{9488, -1984, 0}, 180, 88}, {{-1664, -4352, 0}, 119, 114},
										 {{-5760, -256, 0}, 97, 106}, {{-5760, -4352, 4096}, 88, 104}}};
	for (const Seen &seen : kSeen) {
		const auto at = drawnAt(stillDot(), {.eye = {.fromBelow = true}}, seen.place);
		PT_CHECK(std::abs(at[0] - seen.x) <= 1.5 && std::abs(at[1] - seen.y) <= 1.5);
	}
}

// The eye of 62 and of 16: the view and the projection the game had in memory in 16, by the player and by a foe, put places
// here on the screen.
void depth() {
	using Matrix = std::array<std::array<std::int32_t, 3>, 4>;	// x, y and z of a place in each row, then the eye's
	constexpr Matrix kFront{{{4096, 0, 0}, {0, 4096, 0}, {0, 0, 4096}, {0, 0, -16384}}};
	constexpr Matrix kPlayers{{{3772, -419, 1541}, {0, 3953, 1074}, {-1597, -989, 3640}, {6388, 3956, -14560}}};
	constexpr Matrix kFoes{{{3582, -563, -1904}, {0, 3928, -1161}, {1985, 1015, 3436}, {-7940, -4060, -13744}}};
	struct Eye {
		std::array<std::int32_t, 2> looksAt;
		Matrix view;
	};
	const std::array<Eye, 3> eyes{{{{0, 0}, kFront}, {{-6936, -4832}, kPlayers}, {{9080, 5536}, kFoes}}};
	for (const Eye &eye : eyes) {
		for (const apps::ParticlePlay::Vector &place : {apps::ParticlePlay::Vector{0, 0, 0}, {3000, 1000, 2000}, {2000, -3000, -5248}}) {
			std::array<double, 3> at{};
			for (std::size_t axis = 0; axis < at.size(); ++axis) {
				at[axis] = eye.view[3][axis];
				for (std::size_t k = 0; k < place.size(); ++k) {
					at[axis] += place[k] * eye.view[k][axis] / 4096.0;
				}
			}
			const auto seen = drawnAt(stillDot(), {.eye = {.looksAt = eye.looksAt}}, place, true);
			PT_CHECK(std::abs(seen[0] - (128 - 96 * at[0] / at[2])) <= 1 && std::abs(seen[1] - (96 + 96 * at[1] / at[2])) <= 1);
		}
	}
	// One unit from the eye and nearer there is nothing, but in the flat view there is.
	PT_CHECK(std::isnan(drawnAt(stillDot(), {}, {0, 0, 12500}, true)[0]) && !std::isnan(drawnAt(stillDot(), {}, {0, 0, 12500})[0]));
	PT_CHECK(MovePictures::whole(std::vector<Step>{{62, {0, 0}}, {4, {}}}) && !MovePictures::whole(std::vector<Step>{{62, {0, 1}}, {4, {}}}) &&
			 !MovePictures::whole(std::vector<Step>{{62, {0}}, {4, {}}}));
}

// A piece that lies flat (239's rings): level with the eye it is a line, above it an ellipse, and turned a quarter about y an
// upright one is a line too.
void flatPieces() {
	const auto reach = [](const formats::particles::Emitter &e, apps::ParticlePlay::Vector place, bool deep) {
		const formats::particles::Effect effect{{e}, {{{1, 1, {255, 255, 255, 255}}, {}}}};
		apps::ParticlePlay play(effect);
		if (deep) {
			play.deepen();
		}
		play.start(0, place, {});
		for (int k = 0; k < 4; ++k) {
			play.step();
		}
		formats::Image out{256, 192, std::vector<std::uint8_t>(std::size_t{256} * 192 * 4)};
		apps::drawParticles(out, play);
		std::array<int, 4> reached{256, -1, 192, -1};
		for (int k = 0; k < 256 * 192; ++k) {
			if (out.rgba[static_cast<std::size_t>(4 * k + 3)] != 0) {
				reached = {std::min(reached[0], k % 256), std::max(reached[1], k % 256), std::min(reached[2], k / 256), std::max(reached[3], k / 256)};
			}
		}
		return std::array{reached[1] - reached[0] + 1, reached[3] - reached[2] + 1};
	};
	formats::particles::Emitter e = stillDot();
	e.size = 4096;	// 24 dots each way at the screen
	e.facing = formats::particles::Facing::Flat;
	PT_CHECK(reach(e, {0, 0, 0}, false) == (std::array{48, 48}));
	e.flatInXZ = true;
	PT_CHECK(reach(e, {0, 0, 0}, true)[1] <= 1);
	// Its near side is 3 units from the eye and its far one 5, 32 and 19.2 dots from the middle: 96 over each.
	const auto above = reach(e, {0, 4096, 0}, true);
	PT_CHECK(std::abs(above[0] - 63) <= 1 && std::abs(above[1] - 13) <= 1);
	PT_CHECK(reach(e, {0, 0, 12000}, true)[1] <= 0);  // a side of it is behind the eye
	e.flatInXZ = false;
	e.firstAngle = 16384;
	PT_CHECK(reach(e, {0, 0, 0}, false)[0] <= 1);
}

// 83: the layer's place and the blending registers by pass, as 106, 231, 232 and 334 had them.
void shine() {
	using apps::Shine;
	using apps::shineAt;
	PT_CHECK(!shineAt(0) && !shineAt(2) && shineAt(3) == (Shine{-12, 12, 4}) && shineAt(25) == (Shine{-144, 12, 4}));
	PT_CHECK(shineAt(26) == (Shine{-150, 11, 5}) && shineAt(36) == (Shine{-210, 1, 15}) && !shineAt(37) && !shineAt(38));
	const std::vector<Step> script{{45, {83, 2, 3, 0}}, {1, {}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script) && MovePictures::shines(script) && !MovePictures::shines(std::vector<Step>{{1, {}}, {4, {}}}));
	MovePictures p(script, {}, {});
	p.frame();
	for (int pass = 1; pass <= 38; ++pass) {
		PT_CHECK(!p.ended());
		p.frame();
		p.frame();
		PT_CHECK(p.shine() == shineAt(pass));
	}
	PT_CHECK(p.ended() && !p.shine());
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

// The doubles of 98, 185 and 94 as the game's sprites had them, by either side.
// Double Team's pairs, by the game's objects; the user is seen every other pass.
void spreads() {
	const auto pairs = [](std::int32_t pass) {
		const auto shown = apps::doublesAt(apps::DoubleKind::Spreads, 0, pass).doubles;
		PT_CHECK(shown.size() == 4 && shown[0].at[0] == -shown[1].at[0] && shown[2].at[0] == -shown[3].at[0]);
		return std::array{shown.at(3).at[0], shown.at(1).at[0]};  // the fast pair's, the slow one's
	};
	using Two = std::array<std::int32_t, 2>;
	constexpr std::array<Two, 11> kOut{{{4, 3}, {9, 6}, {13, 9}, {18, 12}, {22, 16}, {27, 19}, {32, 22}, {32, 25}, {32, 28}, {32, 32}, {32, 32}}};
	for (std::size_t k = 0; k < kOut.size(); ++k) {
		PT_CHECK(pairs(static_cast<std::int32_t>(k) + 1) == kOut[k]);
	}
	PT_CHECK(pairs(17) == (Two{0, 11}) && pairs(20) == (Two{0, 0}) && pairs(22) == (Two{5, 3}) && pairs(73) == (Two{10, 5}) && pairs(78) == (Two{32, 32}));
	// The dark pair is on top: a foe's is the slow one.
	const auto foes = apps::doublesAt(apps::DoubleKind::Spreads, 1, 2).doubles, players = apps::doublesAt(apps::DoubleKind::Spreads, 0, 2).doubles;
	PT_CHECK(foes.at(3).at[0] == 6 && foes.at(3).grey == 128 && foes.at(1).at[0] == 9 && foes.at(1).grey == 196);
	PT_CHECK(players.at(3).at[0] == 9 && players.at(3).grey == 128 && players.at(0).grey == 196);
	const auto light = [](std::int32_t pass) {
		const apps::PokemonDouble now = apps::doublesAt(apps::DoubleKind::Spreads, 0, pass).doubles.at(0);
		return std::pair<int, int>{now.own, now.under};
	};
	PT_CHECK(light(78) == std::pair(8, 6) && light(79) == std::pair(7, 7) && light(83) == std::pair(3, 11) && light(86) == std::pair(0, 14));
	PT_CHECK(apps::doublesAt(apps::DoubleKind::Spreads, 0, 90).doubles.empty());

	const std::vector<Step> script{{45, {7, 1, 0}}, {45, {50, 2, 50, 0}}, {1, {}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script) && !MovePictures::whole(std::vector<Step>{{45, {50, 2, 0, 0}}, {4, {}}}));
	MovePictures p(script, {}, {});
	std::vector<bool> hidden;
	for (int frame = 0; frame < 300 && !p.ended(); ++frame) {
		p.frame();
		hidden.push_back(p.hidden(0).value_or(false));
	}
	const auto first = static_cast<std::size_t>(std::ranges::find(hidden, true) - hidden.begin());
	for (std::size_t k = first; k < hidden.size(); ++k) {
		PT_CHECK(hidden[k] == ((k - first) / 2 % 2 == 0 && k - first < 200));
	}
	PT_CHECK(hidden.size() >= first + 198 && p.hidden(0) == false);
}

// Fake Out's sides and its white, and the one it startles.
void fakesOut() {
	PT_CHECK(apps::shutterAt(0) == apps::Shutter{} && apps::shutterAt(11) == (apps::Shutter{16, 0}) && apps::shutterAt(14) == (apps::Shutter{64, 6}));
	PT_CHECK(apps::shutterAt(18) == (apps::Shutter{128, 14}) && apps::shutterAt(19) == (apps::Shutter{0, 16}) && apps::shutterAt(21) == (apps::Shutter{0, 16}));
	PT_CHECK(apps::shutterAt(23) == (apps::Shutter{0, 12}) && apps::shutterAt(29) == apps::Shutter{} && apps::shutterAt(60) == apps::Shutter{});
	constexpr std::array<apps::Startle, 10> kStartled{{{}, {}, {236, 384, 2}, {217, 512, 0}, {198, 640, -2}, {179, 768, 0}, {179, 768, 2}, {204, 597, 0}, {230, 426, -2}, {256, 256, 0}}};
	for (std::size_t k = 0; k < kStartled.size(); ++k) {
		PT_CHECK(apps::startleAt(static_cast<std::int32_t>(k) + 1) == kStartled[k]);
	}
	const std::vector<Step> fake{{45, {41, 0}}, {45, {43, 0}}, {1, {}}, {4, {}}};
	PT_CHECK(MovePictures::whole(fake));
	MovePictures f(fake, {}, {});
	std::int32_t shut = 0;
	std::uint32_t tall = 0;
	for (int frame = 0; frame < 200 && !f.ended(); ++frame) {
		f.frame();
		shut = std::max(shut, f.shut());
		tall = std::max(tall, f.stretched(1).second);
	}
	PT_CHECK(f.ended() && shut == 128 && tall == 768 && f.shut() == 0 && f.backdrop().strength == 0 && f.stretched(1).second == 256);
}

// Flail's user and the one it hits, and Swagger's user, by their records in the game's memory.
void flailsAndGrows() {
	constexpr std::array<std::int32_t, 29> kTurns{-1213, 1213, 3640, 3640, 1213,  -1213, -3640, -3640, -910, 910, 2730, 2730, 910,	-910, -2730,
												  -2730, 0,	   1820, 1820, 0,	  -1820, -1820, 0,	   910,	 910, 0,	-910, -910, 0};
	for (std::size_t k = 0; k < kTurns.size(); ++k) {
		PT_CHECK(std::abs(apps::flailAt(static_cast<std::int32_t>(k) + 1) - kTurns[k]) <= 1);
	}
	PT_CHECK(apps::flailAt(0) == 0 && apps::flailedAt(1) == 0 && apps::flailedAt(2) == 2 && apps::flailedAt(4) == 0 && apps::flailedAt(18) == 2);
	PT_CHECK(apps::flailedAt(20) == 0 && apps::flailedAt(22) == 0);
	PT_CHECK(apps::grownAt(0) == 256 && apps::grownAt(1) == 272 && apps::grownAt(8) == 384 && apps::grownAt(14) == 384 && apps::grownAt(15) == 368);
	PT_CHECK(apps::grownAt(21) == 272 && apps::grownAt(22) == 256 && apps::grownAt(40) == 256);

	const std::vector<Step> script{{45, {27, 1, 0}}, {1, {}}, {45, {27, 5, 1, 2, 0, 0, 5}}, {1, {}}, {45, {31, 0}}, {1, {}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script) && !MovePictures::whole(std::vector<Step>{{45, {27, 5, 1, 2, 0, 0, 6}}, {4, {}}}));
	for (const std::uint8_t user : {std::uint8_t{0}, std::uint8_t{1}}) {
		MovePictures p(script, {}, {.attacker = user, .target = static_cast<std::uint8_t>(1 - user)});
		std::int32_t most = 0, side = 0, first = 0;
		std::uint32_t size = 0;
		for (int frame = 0; frame < 300 && !p.ended(); ++frame) {
			p.frame();
			most = std::max(most, p.turned(user).angle);
			first = first != 0 ? first : p.turned(user).angle;
			side = std::max(side, p.moved(1 - user)[0]);
			size = std::max(size, p.stretched(user).second);
			PT_CHECK(p.turned(1 - user) == apps::MoveTurn{} && p.moved(user)[0] == 0);
		}
		PT_CHECK(first < 0 && most == 3640 && side == 2 && size == 384 && p.turned(user).angle == 0 && p.stretched(user).first == 256);
	}
}

void doubles() {
	using At = std::array<std::int32_t, 2>;
	using apps::DoubleKind;
	constexpr std::array<At, 10> kRound{{{18, 1}, {30, 5}, {30, 10}, {18, 14}, {0, 16}, {-19, 14}, {-31, 10}, {-31, 5}, {-19, 1}, {-1, 0}}};
	constexpr std::array<At, 10> kFoesRound{{{-19, 1}, {-31, 5}, {-31, 10}, {-19, 14}, {-1, 16}, {18, 14}, {30, 10}, {30, 5}, {18, 1}, {0, 0}}};
	for (const std::uint8_t user : {std::uint8_t{0}, std::uint8_t{1}}) {
		const std::vector<Step> script{{82, {2, 0, 4}}, {45, {8, 0}}, {1, {}}, {83, {0}}, {4, {}}};
		PT_CHECK(MovePictures::whole(script));
		MovePictures p(script, {}, {.attacker = user, .target = static_cast<std::uint8_t>(1 - user)});
		for (int frame = 0; frame < 5; ++frame) {
			p.frame();	 // two passes with nothing to see
		}
		const auto placeAt = [&](std::size_t k) { return k < 1 || k > 10 ? At{} : user == 0 ? kRound[k - 1] : kFoesRound[k - 1]; };
		for (std::size_t pass = 1; pass <= 14; ++pass) {
			PT_CHECK(!p.ended());
			p.frame();
			p.frame();
			PT_CHECK(p.moved(user) == placeAt(pass) && p.moved(1 - user) == At{});
			std::vector<apps::PokemonDouble> seen;
			for (const std::size_t behind : {2u, 4u}) {
				if (pass > behind && pass <= behind + 10) {
					seen.push_back({.battler = user, .at = placeAt(pass - behind), .under = 5});
				}
			}
			PT_CHECK(p.doubles() == seen);
		}
		PT_CHECK(p.ended());
		p.frame();
		p.frame();
		PT_CHECK(p.doubles().empty());
	}

	// 185's: a turn in sixteen passes; away after the 32nd, back from the 50th at the same place.
	constexpr std::array<At, 9> kFades{{{0, 0}, {12, 0}, {22, 2}, {29, 4}, {32, 7}, {29, 11}, {22, 13}, {12, 15}, {0, 16}}};
	for (std::size_t k = 0; k < kFades.size(); ++k) {
		PT_CHECK(apps::doublesAt(DoubleKind::FadesAway, 0, static_cast<std::int32_t>(k)).doubles.at(0).at == kFades[k]);
	}
	PT_CHECK(apps::doublesAt(DoubleKind::FadesAway, 1, 1).doubles.at(0).at == (At{-13, 0}));
	const auto light = [](std::int32_t pass) {
		const apps::DoublesShown now = apps::doublesAt(DoubleKind::FadesAway, 0, pass);
		PT_CHECK(now.hidden);
		return now.doubles.empty() ? std::array{-1, -1} : std::array<int, 2>{now.doubles[0].own, now.doubles[0].under};
	};
	PT_CHECK(light(0) == (std::array{15, 0}) && light(1) == (std::array{15, 1}) && light(2) == (std::array{14, 1}));
	PT_CHECK(light(31) == (std::array{0, 16}) && light(32) == (std::array{0, 16}) && light(33)[0] == -1 && light(49)[0] == -1);
	PT_CHECK(light(50) == (std::array{0, 15}) && light(51) == (std::array{1, 15}) && light(81) == (std::array{16, 0}));
	PT_CHECK(apps::doublesAt(DoubleKind::FadesAway, 0, 60).doubles.at(0).at == (At{-1, 0}));
	PT_CHECK(!apps::doublesAt(DoubleKind::FadesAway, 0, apps::doublePasses(DoubleKind::FadesAway) + 1).hidden);

	// 94's: the sizes the game's sprites had, in the hardware's steps (256 over the size), within two.
	constexpr std::array<At, 13> kSizes{{{227, 239}, {268, 224}, {216, 211}, {252, 199}, {206, 188}, {239, 179}, {197, 171}, {233, 171},
										 {205, 186}, {256, 204}, {223, 227}, {284, 256}, {232, 256}}};
	for (std::size_t k = 0; k < kSizes.size(); ++k) {
		const apps::PokemonDouble d = apps::doublesAt(DoubleKind::Swells, 1, static_cast<std::int32_t>(k) + 2).doubles.at(0);
		constexpr std::array<std::int32_t, 4> kSways{2, 0, -2, 0};
		PT_CHECK(d.battler == 1 && d.at == (At{kSways[k % 4], 0}) && d.own == 16 && d.under == 15);
		PT_CHECK(std::abs(65536 / static_cast<std::int32_t>(d.wide) - kSizes[k][0]) <= 2 && std::abs(65536 / static_cast<std::int32_t>(d.high) - kSizes[k][1]) <= 2);
	}
	PT_CHECK(apps::doublesAt(DoubleKind::Swells, 1, 1).doubles.empty() && apps::doublesAt(DoubleKind::Swells, 1, 15).doubles.empty());

	for (const Step &wrong : {Step{81, {0, 0}}, Step{82, {1, 1, 0}}, Step{82, {2, 0}}, Step{83, {1}}, Step{83, {}}}) {
		PT_CHECK(!MovePictures::whole(std::vector<Step>{wrong, {4, {}}}));
	}
}

// 77: the battler's places to the side in the game's memory, by pass: out, and in again a dot short; a foe's the other way.
void stepsAside() {
	constexpr std::array<std::int32_t, 10> kOut{-15, -29, -44, -58, -72, -87, -101, -116, -130, -144}, kFoesOut{14, 28, 43, 57, 71, 86, 100, 115, 129, 143};
	for (const std::uint8_t user : {std::uint8_t{0}, std::uint8_t{1}}) {
		const std::vector<Step> out{{45, {77, 5, 1, 2, 10, 0, 0}}, {1, {}}, {4, {}}}, in{{45, {77, 5, 0, 2, 10, 0, 0}}, {1, {}}, {68, {2}}, {4, {}}};
		PT_CHECK(MovePictures::whole(out) && MovePictures::whole(in) && !MovePictures::whole(std::vector<Step>{{45, {77, 5, 2, 2, 10, 0, 0}}, {4, {}}}));
		MovePictures leaves(out, {}, {.attacker = user, .target = user}), comes(in, {}, {.attacker = user, .target = user});
		PT_CHECK(leaves.moved(user)[0] == 0 && std::abs(comes.moved(user)[0]) == 144 && !comes.bringsDoll());
		std::vector<std::int32_t> seen;
		for (int frame = 0; frame < 30; ++frame) {
			leaves.frame();
			comes.frame();
			const std::int32_t at = leaves.moved(user)[0];
			if (at != 0 && (seen.empty() || seen.back() != at)) {
				seen.push_back(at);
			}
		}
		PT_CHECK(std::ranges::equal(seen, user == 0 ? kOut : kFoesOut) && comes.ended() && std::abs(comes.moved(user)[0]) <= 1 && comes.bringsDoll());
	}
}

// The places of 37's user, seen in the game, either side's; 80's turn takes ten passes. And 68's shakes.
void ringsAndShakes() {
	constexpr std::array<std::array<std::int32_t, 2>, 12> kSeen{{{7, 4}, {13, 5}, {16, 7}, {13, 9}, {8, 11}, {0, 12}, {-8, 11},
																 {-14, 10}, {-16, 8}, {-14, 6}, {-9, 4}, {-1, 4}}};
	for (const std::uint8_t user : {std::uint8_t{0}, std::uint8_t{1}}) {
		MovePictures p({{45, {60, 3, 2, 1, 12}}, {1, {}}, {4, {}}}, {}, {.attacker = user, .target = static_cast<std::uint8_t>(1 - user)});
		for (int frame = 0; frame < 5; ++frame) {
			p.frame();	 // two passes with nothing to see
		}
		for (const auto &seen : kSeen) {
			PT_CHECK(p.moved(user) == (std::array{0, 0}) || seen != kSeen[0]);
			p.frame();
			p.frame();
			PT_CHECK(p.moved(user) == seen);
		}
		p.frame();
		p.frame();
		PT_CHECK(p.moved(user) == (std::array{0, 0}) && p.ended());	 // it had let the script go a pass before
	}
	PT_CHECK(apps::ringAt(1, {.passes = 10}) == (std::array{9, 4}) && apps::ringAt(6, {.passes = 10}) == (std::array{-10, 11}));

	// Eruption's, four runs of four with a pass of rest between.
	const std::vector<Step> runs{{45, {68, 5, 0, 5, 0, 4, 3}}, {1, {}}, {4, {}}};
	PT_CHECK(MovePictures::whole(runs) && MovePictures::whole(std::vector<Step>{{45, {56, 2, 0, 0}}, {4, {}}}));
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{45, {56, 2, 1, 0}}, {4, {}}}));
	MovePictures again(runs, {}, {});
	again.frame();
	again.frame();
	again.frame();
	for (int pass = 0; pass < 67; ++pass) {
		again.frame();
		again.frame();
		const int part = pass % 17;
		PT_CHECK(!again.ended() && again.background().at() == (std::array{0, part == 16 ? 0 : part % 4 < 2 ? 5 : -5}));
	}

	MovePictures p({{45, {68, 5, 8, 5, 0, 2, 0}}, {1, {}}, {4, {}}}, {}, {});
	p.frame();
	p.frame();
	p.frame();
	for (int pass = 0; pass < 8; ++pass) {
		p.frame();
		p.frame();
		const std::int32_t way = pass % 4 < 2 ? 1 : -1;
		PT_CHECK(!p.ended() && p.background().at() == (std::array{8 * way, 5 * way}));
	}
	p.frame();
	p.frame();
	PT_CHECK(!p.ended() && p.background().at() == (std::array{0, 0}));
	p.frame();
	p.frame();
	PT_CHECK(p.ended());
	for (const Step &wrong : {Step{45, {68, 5, 8, 5, 2, 2, 0}}, Step{45, {68, 5, 8, 5, 0, 0, 0}}, Step{45, {68, 5, 8, 5, 0, 2, 1}},
							  Step{45, {60, 3, 2, 1, 0}}, Step{45, {60, 3, 2, 0, 12}}}) {
		PT_CHECK(!MovePictures::whole(std::vector<Step>{wrong, {4, {}}}));
	}
}

// 16 and 18: eight passes out, the swap, eight back, and 20 waits for twenty. The scroll begins with the swap and ends
// with the next; the numbers are the game's palette and scroll by pass, in 59 (move-animations.md, Backgrounds).
void backgrounds() {
	const auto picture = [] { return std::make_shared<const formats::Image>(formats::Image{1, 1, {0, 0, 0, 255}}); };
	const apps::BackgroundPlay::Picture plain = picture(), foes = picture();
	constexpr std::int32_t kScrolls = 0x20001, kStops = 0x40001, kStill = 1;
	constexpr std::uint16_t kWhite = 0x7FFF;
	const std::vector<Step> script{{12, {0, -20}}, {12, {1, 8}}, {12, {6, 1}}, {12, {7, 1}}, {16, {50, kScrolls}}, {20, {}}, {0, {1}},
								   {12, {4, 1}},   {18, {50, kStops}}, {20, {}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script) && MovePictures::backgroundsOf(script) == std::vector<std::int32_t>{50});
	const auto play = [&](std::uint8_t attacker, std::vector<Step> steps) {
		apps::MoveUse use{.attacker = attacker, .target = static_cast<std::uint8_t>(1 - attacker)};
		use.backgrounds[50] = {plain, foes};
		return MovePictures(std::move(steps), {}, std::move(use));
	};
	for (const std::uint8_t attacker : {std::uint8_t{0}, std::uint8_t{1}}) {
		MovePictures p = play(attacker, script);
		const std::int32_t way = attacker == 0 ? 1 : -1;
		p.frame();	// the commands' own
		for (int pass = 1; pass <= 20; ++pass) {
			p.frame();
			p.frame();
			const int strength = pass <= 3 ? 0 : pass <= 11 ? 2 * (pass - 3) : 16 - 2 * (pass - 12);
			PT_CHECK(p.backdrop().strength == strength && (strength == 0 || p.backdrop().colour == 0));
			PT_CHECK(p.background().picture() == (pass < 12 ? nullptr : attacker == 0 ? plain : foes));
			const std::int32_t moved = std::max(pass - 11, 0) * way;
			PT_CHECK(p.background().at() == (std::array{-20 * moved, 8 * moved}));
		}
		bool white = false;
		int frames = 0;
		for (; !p.ended() && frames < 200; ++frames) {
			p.frame();
			white = white || p.backdrop() == apps::MoveTint{kWhite, 16};
		}
		PT_CHECK(p.ended() && white && p.background().picture() == nullptr && p.backdrop().strength == 0);
	}

	// A still one does not scroll; a task's words take the place of those set before it, here with the white one.
	MovePictures still = play(0, {{12, {0, -20}}, {45, {36, 5, 1, 0, 1, 2, 264}}, {16, {50, kStill}}, {20, {}}, {4, {}}});
	for (int k = 0; k < 15 * kTick; ++k) {
		still.frame();
	}
	PT_CHECK(still.background().picture() == plain && still.background().at() == (std::array{0, 0}));
	PT_CHECK(still.backdrop().colour == kWhite && still.backdrop().strength != 0);
	// A task's words are kept within 12's limit, so none runs over as a speed.
	constexpr std::int32_t kLeast = std::numeric_limits<std::int32_t>::min(), kMost = std::numeric_limits<std::int32_t>::max();
	const std::vector<Step> huge{{45, {78, 7, kLeast, kMost, 0, 0, 0, 0, 1}}, {16, {50, kScrolls}}, {20, {}}, {0, {10}}, {4, {}}};
	PT_CHECK(MovePictures::whole(huge));
	MovePictures fast = play(1, huge);
	for (int k = 0; k < 14 * kTick; ++k) {
		fast.frame();
	}
	const auto reached = fast.background().at();
	PT_CHECK(reached[0] > 0 && reached[0] % 1024 == 0 && reached[1] == -reached[0]);
	// 19 waits for eleven passes, and 76 bends the rows from four passes on, for 2 less than it says: the game's own list
	// of rows, read at the first pass and the eleventh.
	MovePictures water = play(0, {{16, {50, kScrolls}}, {19, {}}, {45, {76, 1, 50}}, {20, {}}, {1, {}}, {4, {}}});
	PT_CHECK(MovePictures::whole(std::vector<Step>{{19, {}}, {45, {76, 1, 50}}, {4, {}}}));
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{45, {76, 1, 5000}}, {4, {}}}));
	const auto rows = [&](std::array<std::size_t, 5> of) {
		std::array<std::int32_t, 5> out{};
		std::ranges::transform(of, out.begin(), [&](std::size_t row) { return water.background().bentAt(row); });
		return out;
	};
	constexpr std::array<std::size_t, 5> kRows{1, 10, 27, 91, 160};
	water.frame();
	for (int pass = 1; pass <= 64; ++pass) {
		water.frame();
		water.frame();
		PT_CHECK(pass != 14 || rows(kRows) == (std::array{0, 0, 0, 0, 0}));
		PT_CHECK(pass != 15 || rows(kRows) == (std::array{0, 4, 13, 32, 11}));
		PT_CHECK(pass != 25 || rows(kRows) == (std::array{10, 15, 23, 30, 0}));
		PT_CHECK(pass != 62 || rows(kRows)[1] != 0);
		PT_CHECK(pass < 63 || rows(kRows) == (std::array{0, 0, 0, 0, 0}));
		PT_CHECK(water.ended() == (pass >= 63));
	}
	// A tint of the ground (33) leaves it as it is.
	MovePictures tinted = play(0, {{16, {50, kStill}}, {20, {}}, {45, {33, 5, 0, 1, 0, 12, 0}}, {0, {40}}, {4, {}}});
	for (int k = 0; k < 50 * kTick; ++k) {
		tinted.frame();
	}
	PT_CHECK(tinted.background().picture() == plain && tinted.backdrop().strength == 0);
	// 67 clears them all: no white after the task's, and no scroll.
	MovePictures cleared = play(0, {{12, {0, -20}}, {45, {36, 5, 1, 0, 1, 2, 264}}, {67, {}}, {16, {50, kScrolls}}, {20, {}}, {4, {}}});
	for (int k = 0; k < 15 * kTick; ++k) {
		cleared.frame();
	}
	PT_CHECK(cleared.background().picture() == plain && cleared.background().at() == (std::array{0, 0}));
	PT_CHECK(cleared.backdrop().colour == 0 && cleared.backdrop().strength != 0);

	for (const Step &wrong : {Step{16, {58, kStill}}, Step{16, {-1, kStill}}, Step{16, {5, 0}}, Step{16, {5, kStops}}, Step{18, {5, kScrolls}},
							  Step{16, {5}}, Step{12, {10, 1}}, Step{12, {-1, 1}}, Step{12, {0, 5000}}}) {
		PT_CHECK(!MovePictures::whole(std::vector<Step>{wrong, {4, {}}}));
	}
}

}  // namespace

int main() {
	paths();
	tilts();
	quakes();
	travels();
	waves();
	slant();
	fromBelow();
	depth();
	flatPieces();
	shine();
	movedMiddle();
	carried();
	backgrounds();
	stepsAside();
	ringsAndShakes();
	doubles();
	spreads();
	flailsAndGrows();
	fakesOut();
	return test::finish("move_pictures_motion_test");
}
