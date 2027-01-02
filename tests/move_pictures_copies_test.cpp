// The Pokémon's copies, sizes and ways of docs/design/move-pictures.md that came with the copies in front, against
// positions read from the game's memory and steps seen in its pictures.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

#include "apps/move_pictures.h"
#include "apps/move_pictures_motion.h"
#include "apps/move_pictures_poses.h"
#include "rom_fixture.h"

using namespace pt;
using apps::MovePictures;
using formats::move_animation::Step;

namespace {

using At = std::array<std::int32_t, 2>;
constexpr std::uint16_t kPurple = 31764;

// Two frames a pass; the script's first commands run at the first.
MovePictures started(const std::vector<Step> &script, apps::MoveUse use) {
	PT_CHECK(MovePictures::whole(script));
	MovePictures p(script, {}, std::move(use));
	p.frame();
	return p;
}
void pass(MovePictures &p) {
	p.frame();
	p.frame();
}
int passesLeft(MovePictures &p) {
	constexpr int kMost = 500;
	int n = 0;
	for (; !p.ended() && n < kMost; ++n) {
		pass(p);
	}
	PT_CHECK(p.ended());
	return n;
}

// 75 shows a copy, 63 takes it to a colour a step a pass and back, 81 or 60 puts it away.
void copies() {
	const std::vector<Step> script{{45, {75, 5, 0, 81, 3, 0, 1}}, {45, {75, 5, 1, 80, 3, 0, 3}}, {45, {63, 6, 8, 0, 1, 0, 10, kPurple}}, {1, {}},
								   {45, {63, 6, 8, 0, 1, 10, 0, kPurple}}, {1, {}}, {60, {0}}, {0, {2}}, {4, {}}};
	for (const std::uint8_t user : {std::uint8_t{0}, std::uint8_t{1}}) {
		const auto target = static_cast<std::uint8_t>(1 - user);
		MovePictures p = started(script, {.attacker = user, .target = target});
		std::vector<int> strengths;
		for (int k = 0; k < 40 && !p.ended(); ++k) {
			const auto seen = p.doubles();
			if (!seen.empty()) {
				PT_CHECK(seen.size() == 1 && seen[0].battler == target && seen[0].own == 16 && seen[0].under == 0);
				PT_CHECK(seen[0].tint.strength == 0 || seen[0].tint.colour == kPurple);
				if (strengths.empty() || strengths.back() != seen[0].tint.strength) {
					strengths.push_back(seen[0].tint.strength);
				}
			}
			pass(p);
		}
		PT_CHECK(strengths == (std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1}));  // and goes at 0
		PT_CHECK(p.ended() && p.doubles().empty());
	}
	// A double battle's partners have theirs.
	PT_CHECK(started(script, {.attacker = 0, .target = 1, .doubles = true}).doubles().size() == 2);
	// 81 puts a 75's away.
	MovePictures p = started({{45, {75, 5, 0, 30, 3, 0, 0}}, {0, {2}}, {81, {0, 0}}, {0, {4}}, {4, {}}}, {.attacker = 0, .target = 1});
	PT_CHECK(p.doubles().size() == 1 && p.doubles()[0].battler == 0);
	passesLeft(p);
	PT_CHECK(p.doubles().empty());
}

// 74: the background without its colours, and with them again.
void greys() {
	MovePictures p = started({{45, {74, 1, 1}}, {0, {3}}, {45, {74, 1, 0}}, {0, {3}}, {4, {}}}, {.attacker = 0, .target = 1});
	PT_CHECK(!p.grey());
	int seen = 0;
	for (int k = 0; k < 40 && !p.ended(); ++k) {
		pass(p);
		seen += p.grey() ? 1 : 0;
	}
	PT_CHECK(seen >= 3 && seen <= 6 && !p.grey());
}

// 37: the target's copy is slanted one way, the other and further the first way, and the Pokémon is hidden meanwhile.
void slants() {
	const std::vector<Step> script{{31, {1, 0}}, {45, {37, 0}}, {1, {}}, {32, {0}}, {4, {}}};
	MovePictures p = started(script, {.attacker = 0, .target = 1});
	int hidden = 0, slanted = 0, sides = 0;
	const apps::SlantRows *last = nullptr;
	for (int k = 0; k < 100 && !p.ended(); ++k) {
		const auto seen = p.doubles();
		hidden += p.hidden(1).value_or(false) ? 1 : 0;
		PT_CHECK(!p.hidden(0).value_or(false) && seen.size() <= 1);
		if (!seen.empty() && seen[0].rows != nullptr) {
			slanted += 1;
			sides += seen[0].rows != last ? 1 : 0;
			last = seen[0].rows;
		}
		pass(p);
	}
	PT_CHECK(p.ended() && !p.hidden(1).value_or(false) && p.doubles().empty());
	PT_CHECK(hidden == 56 && slanted == 52 && sides == 3);
	// The head of the first goes right, of the second left; near the feet neither goes far.
	const apps::SlantRows &right = *apps::slantAt(3), &left = *apps::slantAt(21), &further = *apps::slantAt(39);
	PT_CHECK(right[14] >= 23 && right[14] <= 27 && left[14] <= -23 && left[14] >= -27 && further[8] >= 41 && further[8] <= 45);
	PT_CHECK(std::abs(right[58]) <= 2 && std::abs(left[58]) <= 2 && apps::slantAt(2) == nullptr && apps::slantAt(55) == nullptr);
}

// 20: Spite's see-through copy over the target, which stays; its light as the game's blending had it, by the pass.
void haunts() {
	constexpr std::int32_t kTop = 8;
	const auto lights = [&](std::int32_t pass) {
		const auto now = apps::hauntAt(pass, kTop);
		return now ? std::array<int, 2>{now->own, now->under} : std::array<int, 2>{-1, -1};
	};
	using Lights = std::array<int, 2>;
	PT_CHECK(lights(1) == (Lights{-1, -1}) && lights(2) == (Lights{0, 15}) && lights(5) == (Lights{1, 14}) && lights(23) == (Lights{7, 8}));
	PT_CHECK(lights(59) == (Lights{7, 8}) && lights(63) == (Lights{6, 9}) && lights(81) == (Lights{0, 15}) && lights(86) == (Lights{-1, -1}));
	const auto a = apps::hauntAt(31, kTop), later = apps::hauntAt(32, kTop), lower = apps::hauntAt(31, kTop + 1);
	PT_CHECK(a && later && lower && later->rows == lower->rows && a->rows[43] == 4 && a->rows[69] == 0 && std::ranges::max(a->rows) == 5 && std::ranges::min(a->rows) == -5);
	const std::vector<Step> script{{82, {1, 1, 0}}, {45, {20, 0}}, {31, {1, 0}}, {1, {}}, {32, {0}}, {83, {1}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script) && !MovePictures::whole(std::vector<Step>{{82, {1, 1, 0}}, {4, {}}}));
	apps::MoveUse use{.attacker = 0, .target = 1};
	use.middles[1] = {192, 48};
	MovePictures p = started(script, use);
	int seen = 0;
	for (int k = 0; k < 120 && !p.ended(); ++k) {
		const auto now = p.doubles();
		PT_CHECK(!p.hidden(1).value_or(false) && now.size() <= 1 && (now.empty() || (now[0].battler == 1 && now[0].rows != nullptr)));
		seen += now.empty() ? 0 : 1;
		pass(p);
	}
	PT_CHECK(p.ended() && seen == 84 && !MovePictures::whole(std::vector<Step>{{31, {1, 0}}, {4, {}}}));
}

// 12: Acid Armor's user melts, goes and is back; its light as the game's blending had it, by the pass.
void melts() {
	const auto light = [](std::int32_t pass) {
		const auto now = apps::meltAt(pass);
		return now ? std::array<int, 2>{now->own, now->under} : std::array<int, 2>{-1, -1};
	};
	using Light = std::array<int, 2>;
	PT_CHECK(light(4) == (Light{-1, -1}) && light(5) == (Light{16, 0}) && light(28) == (Light{16, 0}) && light(36) == (Light{15, 15}) && light(44) == (Light{0, 16}));
	PT_CHECK(light(55) == (Light{1, 16}) && light(70) == (Light{16, 0}) && light(72) == (Light{-1, -1}));
	const auto stands = apps::meltAt(6), melted = apps::meltAt(32), back = apps::meltAt(60);
	PT_CHECK(stands && melted && back && stands->high == 256 && stands->rows == apps::SlantRows{} && back->high == 256 && back->rows == apps::SlantRows{});
	PT_CHECK(melted->high == 179 && melted->down == 16 && melted->rows[12] == 7 && melted->rows[42] == -30 && melted->rows[60] == -38);
	const std::vector<Step> script{{31, {0, 0}}, {45, {12, 0}}, {1, {}}, {32, {0}}, {4, {}}};
	MovePictures p = started(script, {.attacker = 0, .target = 1});
	int hidden = 0;
	for (int k = 0; k < 120 && !p.ended(); ++k) {
		PT_CHECK(p.hidden(0).value_or(false) == (p.doubles().size() == 1) && !p.hidden(1).value_or(false));
		hidden += p.hidden(0).value_or(false) ? 1 : 0;
		pass(p);
	}
	PT_CHECK(p.ended() && hidden == 67 && !p.hidden(0).value_or(false));
}

// 35, 17 and 18, seen by the pass.
void sizes() {
	const auto wide = [](apps::DoubleKind kind, std::int32_t pass) {
		const apps::DoublesShown now = apps::doublesAt(kind, 1, pass);
		return now.doubles.empty() ? 0 : static_cast<int>(now.doubles[0].wide);
	};
	using apps::DoubleKind;
	PT_CHECK(wide(DoubleKind::GrowsByHalf, 2) == 0 && wide(DoubleKind::GrowsByHalf, 3) == 256 && wide(DoubleKind::GrowsByHalf, 12) == 384);
	PT_CHECK(wide(DoubleKind::GrowsByHalf, 14) == 384 && wide(DoubleKind::GrowsByHalf, 15) < 384 && wide(DoubleKind::GrowsByHalf, 24) == 256);
	PT_CHECK(wide(DoubleKind::GrowsByHalf, 25) == 0 && wide(DoubleKind::GrowsByFifth, 12) == 307);
	PT_CHECK(apps::doublesAt(DoubleKind::GrowsByFifth, 1, 5).doubles.at(0).fromFoot);
	const auto light = [](std::int32_t pass) {
		const apps::PokemonDouble d = apps::doublesAt(DoubleKind::Looms, 0, pass).doubles.at(0);
		return std::array<int, 2>{d.own, d.under};
	};
	PT_CHECK(wide(DoubleKind::Looms, 0) == 0 && wide(DoubleKind::Looms, 1) == 358 && wide(DoubleKind::Looms, 42) == 358);
	PT_CHECK(wide(DoubleKind::Looms, 43) == 345 && wide(DoubleKind::Looms, 51) == 0);
	PT_CHECK(light(1) == (std::array{4, 16}) && light(2) == (std::array{6, 16}) && light(7) == (std::array{16, 15}) && light(40) == (std::array{16, 15}));

	PT_CHECK(apps::darkenedAt(1) == apps::Darkened{} && apps::darkenedAt(2) == (apps::Darkened{1, 0}) && apps::darkenedAt(3) == (apps::Darkened{2, 4}));
	PT_CHECK(apps::darkenedAt(4).right == 1 && apps::darkenedAt(5).right == -4 && apps::darkenedAt(6).right == -1 && apps::darkenedAt(7).right == 4);
	PT_CHECK(apps::darkenedAt(17).strength == 16);
	PT_CHECK(apps::darkenedAt(18).strength == 16 && apps::darkenedAt(19).strength == 15 && apps::darkenedAt(34) == (apps::Darkened{0, -1}));
	PT_CHECK(apps::darkenedAt(apps::kDarkenedPasses) == apps::Darkened{});
}

// 66's two go round an ellipse; 233's user goes round, pushes and steps back, and its target flies after. Dots from the
// game's memory, a pass each.
void circles() {
	constexpr std::array<At, 10> kPlayers{{{-19, 1}, {-31, 5}, {-31, 10}, {-19, 14}, {-1, 16}, {18, 14}, {30, 10}, {30, 5}, {18, 1}, {0, 0}}};
	constexpr std::array<At, 10> kFoes{{{18, 1}, {30, 5}, {30, 10}, {18, 14}, {0, 16}, {-19, 14}, {-31, 10}, {-31, 5}, {-19, 1}, {-1, 0}}};
	MovePictures p = started({{45, {10, 3, 7, 10, 2}}, {45, {10, 3, 7, 10, 8}}, {1, {}}, {4, {}}}, {.attacker = 0, .target = 1});
	pass(p);
	pass(p);
	for (std::size_t k = 0; k < 70; ++k) {
		pass(p);
		PT_CHECK(p.moved(0) == kPlayers[k % 10] && p.moved(1) == kFoes[k % 10]);
	}
	pass(p);
	PT_CHECK(p.moved(0) == At{} && p.moved(1) == At{});
	passesLeft(p);

	for (const std::uint8_t user : {std::uint8_t{0}, std::uint8_t{1}}) {
		const std::int32_t way = user == 0 ? 1 : -1;
		MovePictures thrown = started({{45, {30, 0}}, {1, {}}, {4, {}}}, {.attacker = user, .target = static_cast<std::uint8_t>(1 - user)});
		std::int32_t most = 0, far = 0, low = 0;
		while (!thrown.ended()) {
			pass(thrown);
			most = std::max(most, thrown.moved(user)[0] * way);
			low = std::max(low, thrown.moved(user)[1]);
			far = std::max(far, thrown.moved(1 - user)[0] * way);
		}
		PT_CHECK(most == 32 && far == 32 && low == 16 && thrown.moved(user) == At{} && thrown.moved(1 - user) == At{});
	}
	PT_CHECK(apps::thrownAt(4).ring == 1 && apps::thrownAt(67).ring == 64 && apps::thrownAt(68).ring == 0);
	PT_CHECK(apps::thrownAt(68).user == 16 && apps::thrownAt(69).user == 32 && apps::thrownAt(73).user == 32 && apps::thrownAt(74).user == 28 && apps::thrownAt(81).user == 0);
	PT_CHECK(apps::thrownAt(71).target == 16 && apps::thrownAt(72).target == 32 && apps::thrownAt(82).target == 32 && apps::thrownAt(83).target == 28 && apps::thrownAt(90).target == 0);
}

// The poses, in values read from the game's memory pass by pass.
void poses() {
	using apps::Pose;
	using apps::poseAt;
	using apps::PoseKind;
	const auto angles = [](PoseKind kind, std::initializer_list<std::int32_t> passes) {
		std::vector<std::int32_t> out;
		for (const std::int32_t pass : passes) {
			out.push_back(poseAt(kind, pass).angle);
		}
		return out;
	};
	PT_CHECK(angles(PoseKind::Pecked, {2, 3, 4, 5, 6, 7}) == (std::vector<std::int32_t>{0, 910, 1820, 1820, 910, 0}));
	PT_CHECK(poseAt(PoseKind::Pecked, 4).about == -40 && poseAt(PoseKind::Pecked, 4).lower == 40 && poseAt(PoseKind::Pecked, 7) == Pose{});
	PT_CHECK(angles(PoseKind::Drills, {6, 7, 8, 14, 54, 55, 56, 57, 58}) == (std::vector<std::int32_t>{0, 455, 910, 3640, 3640, 2730, 1820, 910, 0}));
	PT_CHECK(poseAt(PoseKind::Drills, 3).at[0] == -11 && poseAt(PoseKind::Drills, 5).at[0] == -33 && poseAt(PoseKind::Drills, 18).at[0] == -33);
	PT_CHECK(poseAt(PoseKind::Drills, 19).at[0] == -17 && poseAt(PoseKind::Drills, 20).at[0] == 0);

	std::vector<int> whites, sizes;
	for (std::int32_t pass = 2; pass < 35; ++pass) {
		whites.push_back(poseAt(PoseKind::Calls, pass).strength);
		sizes.push_back(static_cast<int>(poseAt(PoseKind::Calls, pass).high));
	}
	PT_CHECK(whites == (std::vector<int>{0, 1, 2, 3, 4, 5, 6, 6, 6, 5, 4, 3, 2, 1, 0, 0, 0, 1, 2, 3, 4, 5, 6, 6, 6, 5, 4, 3, 2, 1, 0, 0, 0}));
	PT_CHECK(sizes[1] == 256 && sizes[2] == 262 && sizes[7] == 293 && sizes[9] == 293 && sizes[10] == 287 && sizes[15] == 256 && sizes[18] == 262);

	PT_CHECK(poseAt(PoseKind::Bends, 3) == Pose{} && poseAt(PoseKind::Bends, 4) == (Pose{.at = {0, 2}, .wide = 272, .high = 240}));
	PT_CHECK(poseAt(PoseKind::Bends, 11) == (Pose{.at = {0, 16}, .wide = 384, .high = 128}) && poseAt(PoseKind::Bends, 17) == Pose{});
	PT_CHECK(poseAt(PoseKind::Bends, 21) == (Pose{.at = {0, -16}, .wide = 128, .high = 384}) && poseAt(PoseKind::Bends, 31) == Pose{});
	PT_CHECK(poseAt(PoseKind::Vanishes, 3) == Pose{} && poseAt(PoseKind::Vanishes, 13) == (Pose{.at = {0, -25}, .wide = 24, .high = 459}));
	PT_CHECK(poseAt(PoseKind::Vanishes, 22).at[1] == -120 && poseAt(PoseKind::Vanishes, 27) == (Pose{.at = {0, -160}, .wide = 25, .high = 0}));
	PT_CHECK(angles(PoseKind::Butts, {2, 3, 12, 13, 14, 22, 23}) == (std::vector<std::int32_t>{0, 272, 2729, 2729, 2456, 272, 0}) && poseAt(PoseKind::Butts, 9).lower == 64);
	const auto red = [](std::int32_t pass) { return int{poseAt(PoseKind::Strains, pass).strength}; };
	PT_CHECK(red(13) == 0 && red(14) == 1 && red(23) == 10 && red(24) == 10 && red(25) == 9 && red(34) == 0 && red(37) == 1 && red(83) == 0 && red(105) == 0);
	PT_CHECK(poseAt(PoseKind::Strains, 3).at == (std::array{2, 0}) && poseAt(PoseKind::Strains, 3).onFoot && poseAt(PoseKind::Strains, 5).at[0] == 0 && poseAt(PoseKind::Strains, 50).wide == 179);
	PT_CHECK(poseAt(PoseKind::Strains, 87).wide == 307 && poseAt(PoseKind::Strains, 89).wide == 256);
	const auto squeezed = [](std::int32_t pass) { return poseAt(PoseKind::Squeezes, pass).wide; };
	PT_CHECK(squeezed(2) == 256 && squeezed(3) == 248 && squeezed(12) == 179 && squeezed(29) == 179 && squeezed(30) == 204 && squeezed(35) == 307 && squeezed(36) == 256);

	for (const std::int32_t from : {0, 22, 44}) {
		PT_CHECK(poseAt(PoseKind::Splashes, from + 4) == (Pose{.at = {0, 4}, .wide = 266, .high = 245}));
		PT_CHECK(poseAt(PoseKind::Splashes, from + 10) == (Pose{.at = {0, 21}, .wide = 306, .high = 204}));
		PT_CHECK(poseAt(PoseKind::Splashes, from + 15) == (Pose{.at = {0, -6}, .wide = 256, .high = 307}));
		PT_CHECK(poseAt(PoseKind::Splashes, from + 18) == (Pose{.at = {0, -5}, .wide = 256, .high = 296}));
		PT_CHECK(poseAt(PoseKind::Splashes, from + 22) == Pose{} && poseAt(PoseKind::Splashes, from + 25) == Pose{});
	}
	const auto at = [](PoseKind kind, std::int32_t pass) { return poseAt(kind, pass).at; };
	PT_CHECK(at(PoseKind::Sways, 3) == At{} && at(PoseKind::Sways, 4) == (At{4, 0}) && at(PoseKind::Sways, 18) == (At{-4, 0}) && at(PoseKind::Sways, 20) == At{});
	PT_CHECK(at(PoseKind::Charges, 2) == (At{10, -1}) && at(PoseKind::Charges, 5) == (At{40, -7}) && at(PoseKind::Charges, 16) == (At{30, -5}) && at(PoseKind::Charges, 19) == At{});
	PT_CHECK(at(PoseKind::Charged, 4) == (At{10, -4}) && at(PoseKind::Charged, 8) == (At{40, -16}) && at(PoseKind::Charged, 9) == (At{44, -16}));
	PT_CHECK(at(PoseKind::Charged, 11) == (At{40, -16}) && at(PoseKind::Charged, 26) == (At{30, -12}) && at(PoseKind::Charged, 29) == At{});

	// A foe's goes the other way, and every one ends with nothing left of it.
	for (const std::int32_t task : {9, 13, 19, 47, 48}) {
		for (const std::uint8_t user : {std::uint8_t{0}, std::uint8_t{1}}) {
			MovePictures p = started({{45, {task, 0}}, {1, {}}, {4, {}}}, {.attacker = user, .target = static_cast<std::uint8_t>(1 - user)});
			std::int32_t side = 0;
			while (!p.ended()) {
				pass(p);
				side = side == 0 ? p.moved(user)[0] : side;
			}
			PT_CHECK(task == 13 || task == 19 ? side == 0 : (side > 0) == ((task == 9) == (user == 1)));
			for (const std::size_t b : {0u, 1u}) {
				PT_CHECK(p.moved(b) == At{} && p.stretched(b) == (std::pair{256u, 256u}) && p.turned(b) == apps::MoveTurn{} && p.tint(b).strength == 0);
				PT_CHECK(!p.stretchedAboutMiddle(b));
			}
		}
	}
}

// 32's double of the user, and the target's after it: sizes and places of the game's objects.
// 44 and 45: the water comes to its full light and goes at its time; a foe's comes down.
void water() {
	using apps::WaterKind;
	const auto at = [](WaterKind kind, bool foe, std::int32_t pass) { return apps::waterAt(kind, foe, pass).value_or(apps::WaterShown{{}, 0, 0}); };
	PT_CHECK(!apps::waterAt(WaterKind::Surf, false, -1));
	PT_CHECK(at(WaterKind::Surf, false, 0) == (apps::WaterShown{{-6, -166}, 2, 16}) && at(WaterKind::Surf, true, 0) == (apps::WaterShown{{6, 166}, 2, 16}));
	PT_CHECK(at(WaterKind::Surf, false, 9).under == 11 && at(WaterKind::Surf, false, 30) == (apps::WaterShown{{-186, 14}, 16, 7}));
	PT_CHECK(at(WaterKind::Surf, false, 32) == (apps::WaterShown{{-198, 26}, 16, 11}) && at(WaterKind::Surf, false, 41).own == 2 && !apps::waterAt(WaterKind::Surf, false, 42));
	PT_CHECK(at(WaterKind::Mud, false, 1) == (apps::WaterShown{{-12, -160}, 4, 12}) && at(WaterKind::Mud, true, 13).under == 4 && at(WaterKind::Mud, true, 14).own == 14);
	PT_CHECK(at(WaterKind::Mud, true, 20).own == 2 && !apps::waterAt(WaterKind::Mud, true, 21));

	const std::vector<Step> script{{79, {0, 0, 0, 0, 0, 0, 0, 0}}, {79, {0, 1, 0, 0, 0, 0, 0, 0}}, {45, {49, 1, 0}}, {1, {}}, {80, {0}}, {45, {44, 8, 48, 0, 256, -6, 6, 1, 20, 45}}, {1, {}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script) && MovePictures::backgroundsOf(script) == std::vector<std::int32_t>{48} && MovePictures::flatsOf(script).size() == 2);
	PT_CHECK(!MovePictures::whole(std::vector<Step>{script[2], {4, {}}}) && !MovePictures::whole(std::vector<Step>{script[0], {4, {}}}));
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{45, {44, 8, 57, 0, 256, -6, 6, 1, 20, 45}}, {4, {}}}));
	const auto picture = std::make_shared<const formats::Image>(formats::Image{1, 1, {1, 2, 3, 255}});
	apps::MoveUse use{.attacker = 0, .target = 1};
	use.backgrounds[48] = {picture, picture};
	MovePictures p(script, {}, use);
	int seen = 0;
	while (!p.ended()) {
		p.frame();
		seen += p.water().shown() && p.water().picture() ? 1 : 0;
	}
	PT_CHECK(seen == 2 * 42);
	MovePictures none(script, {}, {});	// without its picture the script goes on
	for (int frame = 0; frame < 300; ++frame) {
		none.frame();
	}
	PT_CHECK(none.ended());
}

// 28: the Pokémon go as far as the number says and the ground the other way.
void magnitude() {
	const std::vector<Step> script{{45, {28, 1, 1}}, {1, {}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script));
	for (const auto &[number, across, down] : {std::array{9, 7, 5}, {6, 4, 2}, {4, 2, 0}}) {
		MovePictures p(script, {}, {.told = static_cast<std::uint8_t>(number)});
		std::array<std::int32_t, 2> most{};
		std::int32_t pokemon = 0;
		while (!p.ended()) {
			p.frame();
			pokemon = std::max(pokemon, p.moved(1)[0]);
			PT_CHECK(p.moved(0) == p.moved(1));
			for (const std::size_t k : {0u, 1u}) {
				most[k] = std::max(most[k], p.background().at()[k]);
			}
		}
		PT_CHECK(pokemon == across && most == (std::array{across, down}));
	}
}

// 22: three doubles shrink in turn, three times, and grow back; the user is out of sight.
void dwindles() {
	const auto sizes = [](std::int32_t pass) {
		std::vector<std::uint32_t> out;
		for (const apps::PokemonDouble &d : apps::doublesAt(apps::DoubleKind::Dwindles, 0, pass).doubles) {
			out.push_back(d.high);
		}
		return out;
	};
	using Sizes = std::vector<std::uint32_t>;
	PT_CHECK(sizes(2).empty() && sizes(3) == (Sizes{256, 256, 256}) && sizes(6) == (Sizes{256, 256, 207}) && sizes(12) == (Sizes{256, 158, 11}));
	PT_CHECK(sizes(21) == (Sizes{11, 11, 11}) && sizes(23) == (Sizes{256, 256, 256}) && sizes(27) == (Sizes{256, 256, 207}) && sizes(42) == (Sizes{11, 11, 11}));
	PT_CHECK(sizes(65) == (Sizes{11, 11, 11}) && sizes(67) == (Sizes{60, 60, 60}) && sizes(71) == (Sizes{256, 256, 256}) && sizes(73).empty());
	const auto shown = apps::doublesAt(apps::DoubleKind::Dwindles, 0, 10);
	PT_CHECK(shown.hidden && shown.doubles[0].own == 12 && shown.doubles[0].under == 6 && shown.doubles[0].fromFoot);
	PT_CHECK(apps::doublesAt(apps::DoubleKind::Dwindles, 0, 68).doubles[0].own == 16);
	PT_CHECK(MovePictures::whole(std::vector<Step>{{45, {22, 1, 0}}, {1, {}}, {4, {}}}) && !MovePictures::whole(std::vector<Step>{{45, {22, 1, 1}}, {4, {}}}));
}

// 59: the user darts out and back, two grey doubles behind it.
void lunges() {
	const auto at = [](std::uint8_t battler, std::int32_t pass) {
		const apps::DoublesShown now = apps::doublesAt(apps::DoubleKind::Lunges, battler, pass);
		return now.doubles.size() == 2 ? std::array{now.moved[0], now.doubles[0].at[0], now.doubles[1].at[0]} : std::array{-1, -1, -1};
	};
	using Three = std::array<std::int32_t, 3>;
	PT_CHECK(at(0, 2) == (Three{-1, -1, -1}) && at(0, 3) == (Three{0, 0, 0}) && at(0, 4) == (Three{16, 6, 8}) && at(0, 6) == (Three{48, 18, 24}));
	PT_CHECK(at(0, 13) == (Three{48, 48, 48}) && at(0, 14) == (Three{32, 42, 40}) && at(0, 16) == (Three{0, 32, 24}) && at(0, 22) == (Three{0, 0, 0}));
	PT_CHECK(at(0, 24) == (Three{-1, -1, -1}) && at(1, 5) == at(0, 5));
	const auto one = apps::doublesAt(apps::DoubleKind::Lunges, 0, 5).doubles.at(0);
	PT_CHECK(one.behind && one.grey == 196 && one.own == 8 && one.under == 8);
	PT_CHECK(MovePictures::whole(std::vector<Step>{{45, {59, 1, 0}}, {4, {}}}) && !MovePictures::whole(std::vector<Step>{{45, {59, 1, 1}}, {4, {}}}));
}

void memento() {
	using apps::DoubleKind;
	const auto one = [](DoubleKind kind, std::int32_t pass) { return apps::doublesAt(kind, 1, pass).doubles.at(0); };
	PT_CHECK(one(DoubleKind::Leaves, 2).own == 16 && one(DoubleKind::Leaves, 10).own == 8 && one(DoubleKind::Leaves, 10).under == 8 && one(DoubleKind::Leaves, 12).high == 256);
	PT_CHECK(one(DoubleKind::Leaves, 12).tint.strength == 0 && one(DoubleKind::Leaves, 13).tint.strength == 8 && one(DoubleKind::Lands, 0).tint.strength == 8);
	PT_CHECK(one(DoubleKind::Leaves, 13).high == 288 && one(DoubleKind::Leaves, 20).high == 512 && one(DoubleKind::Leaves, 19).wide == 256);
	PT_CHECK(one(DoubleKind::Leaves, 20).wide == 198 && one(DoubleKind::Leaves, 21).wide == 140 && one(DoubleKind::Leaves, 22).wide == 82 && one(DoubleKind::Leaves, 23).wide == 25);
	PT_CHECK(apps::doublesAt(DoubleKind::Leaves, 1, 24).doubles.empty());
	PT_CHECK(one(DoubleKind::Lands, 0).at == (At{0, -96}) && one(DoubleKind::Lands, 7).at == (At{0, -40}) && one(DoubleKind::Lands, 7).wide == 51 && one(DoubleKind::Lands, 7).high == 512);
	PT_CHECK(one(DoubleKind::Lands, 8).wide == 76 && one(DoubleKind::Lands, 8).high == 480 && one(DoubleKind::Lands, 15).wide == 256 && one(DoubleKind::Lands, 15).at == At{});
	PT_CHECK(one(DoubleKind::Lands, 16).own == 7 && one(DoubleKind::Lands, 16).under == 9 && one(DoubleKind::Lands, 23).own == 0);

	MovePictures p = started({{82, {2, 1, 2}}, {82, {3, 1, 3}}, {45, {32, 0}}, {1, {}}, {83, {1}}, {4, {}}}, {.attacker = 1, .target = 0});
	std::vector<int> whose;
	while (!p.ended()) {
		pass(p);
		const int now = p.doubles().empty() ? -1 : p.doubles()[0].battler;
		if (whose.empty() || whose.back() != now) {
			whose.push_back(now);
		}
	}
	PT_CHECK(whose == (std::vector<int>{1, -1, 0, -1}) || whose == (std::vector<int>{-1, 1, -1, 0, -1}));
}

// 17 changes how fast a background of the move's own scrolls.
void speeds() {
	constexpr std::int32_t kScrolls = 0x20001;
	const auto picture = std::make_shared<const formats::Image>(formats::Image{1, 1, {1, 2, 3, 255}});
	apps::MoveUse use{.attacker = 0, .target = 1};
	use.backgrounds[51] = {picture, picture};
	MovePictures p = started({{12, {1, 22}}, {16, {51, kScrolls}}, {19, {}}, {0, {10}}, {17, {1, -6}}, {0, {10}}, {4, {}}}, use);
	std::vector<std::int32_t> steps;
	for (std::int32_t last = 0; !p.ended();) {
		pass(p);
		const std::int32_t now = p.background().at()[1];
		if (now != last && (steps.empty() || steps.back() != now - last) && std::abs(now - last) < 100) {
			steps.push_back(now - last);
		}
		last = now;
	}
	PT_CHECK(steps == (std::vector<std::int32_t>{22, -6}));
}

// ExtremeSpeed's push: the target is eight dots to its side at pass 4 and stays there, and two more add to it.
void nudges() {
	const std::vector<Step> script{{45, {51, 3, 1, 8, 264}}, {1, {}}, {45, {51, 3, 1, 8, 264}}, {1, {}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script) && !MovePictures::whole(std::vector<Step>{{45, {51, 3, 2, 8, 264}}, {4, {}}}));
	for (const std::uint8_t user : {std::uint8_t{0}, std::uint8_t{1}}) {
		apps::MoveUse use;
		use.attacker = user;
		use.target = static_cast<std::uint8_t>(1 - user);
		MovePictures p(script, {}, use);
		const int way = user == 0 ? -1 : 1;	 // toward the user
		std::vector<std::int32_t> at;
		for (int n = 0; n < 40; ++n) {
			pass(p);
			at.push_back(p.moved(use.target)[0] * way);
			PT_CHECK(p.moved(user)[0] == 0);
		}
		const auto first = std::ranges::find(at, 8), second = std::ranges::find(at, 16);
		PT_CHECK(at.front() == 0 && second - first == 6 && at.back() == 16);
	}
}

// Dig's first turn: eight dots lower every ten passes from pass 12 on, and its strike's way up, every two.
void sinks() {
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{45, {67, 5, 2, 0, 0, 8, 0}}, {4, {}}}));
	for (const auto &[words, gap, rises] : {std::tuple{std::vector<std::int32_t>{67, 5, 2, 0, 0, 8, 10}, 10, false}, {{67, 5, 2, 0, 0, -8, 2}, 2, true}}) {
		MovePictures p(std::vector<Step>{{45, words}, {1, {}}, {4, {}}}, {}, {});
		std::vector<std::int32_t> at;
		for (int n = 0; n < 10 * gap + 6; ++n) {
			pass(p);
			at.push_back(rises ? p.risen(0).value_or(-1) : p.sunk(0));
			PT_CHECK(p.sunk(1) == 0 && !p.risen(1) && p.risen(0).has_value() == (rises && at.back() >= 0));
		}
		const auto from = std::ranges::find(at, 8), then = std::ranges::find(at, 16);
		PT_CHECK(then - from == gap && at.back() == (rises ? -1 : 0));
	}
}

// Brave Bird's: the double's light goes out by two a pass, and comes back.
void fades() {
	const std::vector<Step> script{{82, {2, 0, 4}}, {45, {38, 6, 1, 16, 0, 0, 16, 8}}, {45, {40, 2, 2, 1}}, {1, {}}, {81, {0, 0}}, {81, {4, 0}},
								   {81, {0, 1}},	{81, {4, 1}}, {45, {38, 6, 1, 0, 16, 16, 0, 8}}, {83, {0}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script) && !MovePictures::whole(std::vector<Step>{{45, {38, 6, 1, 16, 0, 0, 16, 7}}, {4, {}}}));
	for (const auto kind : {apps::DoubleKind::FadesOut, apps::DoubleKind::FadesIn}) {
		const bool in = kind == apps::DoubleKind::FadesIn;
		for (std::int32_t k = 0; k <= apps::doublePasses(kind); ++k) {
			const auto shown = apps::doublesAt(kind, 0, k);
			const int own = std::clamp(in ? 2 * k : 14 - 2 * k, 0, 16);
			PT_CHECK(shown.doubles.size() == 1 && shown.doubles[0].own == own && shown.doubles[0].under == 16 - own && !shown.hidden);
		}
	}
	auto p = started(script, {});
	pass(p);
	PT_CHECK(!p.doubles().empty() && passesLeft(p) > 0 && p.hidden(0) == true);
	// Thunder's white: the sky it shows takes it, and the battle's background does not.
	apps::MoveUse sky;
	sky.backgrounds[19] = {std::make_shared<const formats::Image>(), std::make_shared<const formats::Image>()};
	for (const bool shows : {true, false}) {
		std::vector<Step> white{{16, {19, 131073}}, {20, {}}, {45, {33, 5, 2, -4, 0, 12, 32767}}, {1, {}}, {0, {30}}, {4, {}}};
		white.erase(white.begin(), white.begin() + (shows ? 0 : 2));
		auto lit = started(white, sky);
		int most = 0;
		for (int n = 0; n < 50; ++n) {
			pass(lit);
			most = std::max<int>(most, lit.backdrop().colour == 0x7FFF ? lit.backdrop().strength : 0);
		}
		PT_CHECK(most == (shows ? 12 : 0));
	}
	// Its shake of six words: nothing moves.
	auto thunder = started({{45, {68, 6, 3, 0, 1, 1, 0, 1}}, {0, {5}}, {4, {}}}, {});
	for (int n = 0; n < 6; ++n) {
		pass(thunder);
		PT_CHECK(thunder.background().at() == (std::array<std::int32_t, 2>{}));
	}
}

void notWhole() {
	for (const Step &known : {Step{45, {4, 6, 65535, 68265, 10, 1, 0, 64}}, Step{45, {4, 4, 65535, 68265, 10, 1}}, Step{45, {5, 4, 70, 120, 10, 5}},
							  Step{45, {14, 0}}, Step{45, {15, 0}}}) {
		PT_CHECK(MovePictures::whole(std::vector<Step>{known, {4, {}}}));
	}
	for (const Step &wrong :
		 {Step{81, {0, 0}}, Step{82, {2, 1, 1}}, Step{83, {1}}, Step{31, {1, 0}}, Step{32, {0}}, Step{17, {2, 1}}, Step{17, {1, 5000}}, Step{17, {1}},
		  Step{82, {2, 1, 2}}, Step{82, {3, 1, 3}}, Step{45, {4, 6, 65535, 68265, 9, 1, 0, 64}}, Step{45, {5, 4, 70, 120, 9, 5}}, Step{45, {14, 1, 0}}, Step{45, {4, 3, 65535, 63714, 3}},
		  Step{45, {75, 5, 0, 30, 3, 0}}, Step{45, {75, 5, 2, 30, 3, 0, 0}}, Step{45, {75, 5, 0, 30, 3, 0, 4}}, Step{45, {74, 1, 2}}, Step{45, {74, 1}},
		  Step{45, {63, 6, 2, 0, 1, 0, 10, 31764}}, Step{45, {63, 6, 8, 0, 1, 0, 17, 31764}}, Step{45, {63, 6, 8, 0, 1, -1, 10, 31764}},
		  Step{45, {35, 8, 0, 8, 10, 20, 10, 1, 0x90009, 0}}, Step{45, {10, 3, 0, 10, 2}}, Step{45, {10, 3, 7, 0, 2}}, Step{45, {10, 3, 2000, 10, 2}}}) {
		PT_CHECK(!MovePictures::whole(std::vector<Step>{wrong, {4, {}}}));
	}
}

}  // namespace

int main() {
	copies();
	greys();
	slants();
	haunts();
	melts();
	sizes();
	circles();
	poses();
	memento();
	lunges();
	dwindles();
	water();
	magnitude();
	speeds();
	nudges();
	sinks();
	fades();
	notWhole();
	return test::finish("move_pictures_copies_test");
}
