// The Pokémon's copies, sizes and ways of docs/design/move-pictures.md that came with the copies in front, against
// positions read from the game's memory and steps seen in its pictures.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

#include "apps/move_pictures.h"
#include "apps/move_pictures_motion.h"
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

void notWhole() {
	for (const Step &wrong :
		 {Step{81, {0, 0}}, Step{82, {2, 1, 1}}, Step{83, {1}}, Step{31, {1, 0}}, Step{32, {0}}, Step{17, {2, 1}}, Step{17, {1, 5000}}, Step{17, {1}},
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
	sizes();
	circles();
	speeds();
	notWhole();
	return test::finish("move_pictures_copies_test");
}
