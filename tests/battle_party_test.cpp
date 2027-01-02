// Wild and trainer Pokémon, experience, loss money and the ball's shakes (docs/re/battle.md). With PT_ROM and
// PT_BATTLE_WILD (battle_wild.py), every recorded wild Pokémon is built again from the field's generator and must come
// out the same; with PT_BATTLE_TRAINER (battle_trainer.py), every recorded trainer's first Pokémon is built again from
// the ROM's trainer data.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <map>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

#include "battle_fixture.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle/ai.h"
#include "sim/battle/turn.h"
#include "sim/rng.h"

using namespace pt;
using namespace pt::test::battle;

namespace {

// The shakes' distribution (rng): over 20000 seeds a Poké Ball at threshold 0xC30B should pass each shake with
// probability 0xC30B / 65536 and stop at the first failure. Pearson's chi-square over 0-4 shakes, 4 degrees of
// freedom, below 18.47 (p = 0.001).
void shakeDistribution() {
	Data d = data();
	d.species.resize(400);
	d.species[396].catchRate = 255;
	std::array<double, 5> seen{};
	constexpr int runs = 20000;
	for (std::uint32_t k = 0; k < runs; ++k) {
		BattleState s = wild(0x2545F491u * k + 0x6A09E667u);
		s.battlers[1].species = 396;
		auto t = step(s, {.ball = kPokeBall}, d);
		PT_CHECK(t && t->thrown);
		if (t && t->thrown)
			seen[t->thrown->shakes] += 1;
	}
	const double p = 0xC30B / 65536.0;
	double chi = 0;
	for (int n = 0; n <= 4; ++n) {
		const double want = runs * (n < 4 ? std::pow(p, n) * (1 - p) : std::pow(p, 4));
		chi += (seen[std::size_t(n)] - want) * (seen[std::size_t(n)] - want) / want;
	}
	PT_CHECK(chi < 18.47);
	std::printf("battle_party_test: shakes over %d seeds: %.0f %.0f %.0f %.0f %.0f, chi-square %.2f\n", runs, seen[0], seen[1],
	            seen[2], seen[3], seen[4], chi);
}

// Experience from synthetic data (battle.md, Experience): yield × level / 7, × 3 / 2 for a trainer's, rounded down
// at each step; effort values within a total of 510; a level-up's stats, HP and moves.
void experience() {
	Data d = data();
	d.species.resize(3);
	d.learnsets.resize(3);
	d.species[1].baseStats = {50, 50, 50, 50, 50, 50};
	d.species[1].growthRate = 0;
	d.species[2].experienceYield = 65;
	d.species[2].effortYield = 2 << 6 | 1;  // speed 2, HP 1
	d.learnsets[1] = {{5, 10}, {7, 43}, {7, 45}};
	formats::ExperienceTable table{};
	for (std::size_t l = 2; l <= 100; ++l)
		table[l] = static_cast<std::uint32_t>(l * l * l);
	d.growth = {table};
	Battler me;
	me.species = 1;
	me.level = 4;
	me.experience = 64;
	me.moves = {33, 0, 0, 0};
	me.pp = {35, 0, 0, 0};
	me.personality = 0;  // nature 0: no change
	me.maxHp = me.hp = 20;
	Battler foe;
	foe.species = 2;
	foe.level = 3;
	Battler w = me;
	auto g = gain(w, foe, Kind::Wild, d);
	PT_CHECK(g && g->experience == 27 && g->levels == 0 && w.experience == 91 && w.level == 4 && w.hp == 20);
	PT_CHECK(w.effort == (std::array<std::uint8_t, 6>{1, 0, 0, 2, 0, 0}));
	Battler t = me;
	g = gain(t, foe, Kind::Trainer, d);
	PT_CHECK(g && g->experience == 40 && t.experience == 104);  // 27 × 3 / 2, not 65 × 3 × 1.5 / 7 = 41
	Battler traded = me;
	g = gain(traded, foe, Kind::Trainer, d, {.traded = true});
	PT_CHECK(g && g->experience == 60);  // traded: 40 × 3 / 2
	// A held Exp. Share takes half of the 27, split by its holders and the rest by the members that were out; a Lucky Egg
	// gives its holder half again, first (battle.md, Experience shared).
	d.holds.assign(4, {});
	d.holds[1] = {static_cast<std::uint8_t>(HoldEffect::ExpShare), 0};
	d.holds[2] = {static_cast<std::uint8_t>(HoldEffect::LuckyEgg), 0};
	const auto gained = [&](std::uint16_t item, const GainTerms &terms, Kind kind = Kind::Wild) {
		Battler b = me;
		b.item = item;
		auto out = gain(b, foe, kind, d, terms);
		return out ? out->experience : 0;
	};
	PT_CHECK(gained(0, {.holders = 1}) == 13 && gained(1, {.holders = 1, .wasOut = false}) == 13);
	PT_CHECK(gained(1, {.holders = 1}) == 26 && gained(1, {.out = 2, .holders = 3}) == 6 + 4);
	PT_CHECK(gained(2, {}) == 40 && gained(2, {.holders = 1}) == 19 && gained(2, {.traded = true}, Kind::Trainer) == 90);
	PT_CHECK(gained(1, {.holders = 200, .wasOut = false}) == 1);
	Battler bench = me;
	PT_CHECK(gains(bench, true, d) && !gains(bench, false, d));
	bench.item = 1;
	PT_CHECK(gains(bench, false, d));
	bench.level = kTopLevel;
	PT_CHECK(!gains(bench, true, d));
	bench = me;
	bench.hp = 0;
	PT_CHECK(!gains(bench, true, d));
	// Up two levels: stats again at 6, HP up by the maximum's rise, 10 learnt at 5, 43 and 45 at 7 not reached.
	Battler up = me;
	up.hp = 7;
	foe.level = 20;
	g = gain(up, foe, Kind::Wild, d);
	Battler want = me;
	want.level = 6;
	want.effort = {1, 0, 0, 2, 0, 0};
	PT_CHECK(g && g->experience == 185 && g->levels == 2 && up.level == 6 && up.experience == 249);
	PT_CHECK(g && g->stats.size() == 3 && g->stats[0][0] == 20 && g->stats[0][1] == me.attack && g->stats[1][0] < g->stats[2][0] &&
			 g->stats[2] == (std::array{up.maxHp, up.attack, up.defence, up.spAttack, up.spDefence, up.speed}));
	Battler shedinja = up;
	shedinja.species = kShedinja;
	setStats(shedinja, d.species[1]);
	PT_CHECK(shedinja.maxHp == 1 && shedinja.attack == up.attack);
	PT_CHECK(up.maxHp == (100 + 0) * 6 / 100 + 6 + 10 && up.attack == 100 * 6 / 100 + 5 && up.hp == 7 + up.maxHp - 20);
	PT_CHECK(g && g->learnt == (std::vector<Learnt>{{10, 5}}) && !g->waits && up.moves[1] == 10 && up.pp[1] == d.moves[10].pp);
	PT_CHECK(up.friendship == me.friendship + 10);  // +5 at each of the two levels, below 100
	// Friendship's bands (battle.md, Friendship): the step is by the value before it, and stops at 255.
	PT_CHECK(befriended(99, kLevelUpFriendship) == 104 && befriended(100, kLevelUpFriendship) == 103);
	PT_CHECK(befriended(199, kLevelUpFriendship) == 202 && befriended(200, kLevelUpFriendship) == 202);
	PT_CHECK(befriended(254, kLevelUpFriendship) == 255 && befriended(255, kLevelUpFriendship) == 255);
	// A rise gains 1 in a Luxury Ball and 1 at its egg's place; a fall gains nothing.
	Battler luxury = me;
	luxury.friendship = 50;
	luxury.ball = kLuxuryBall;
	luxury.eggPlace = 7;
	PT_CHECK(raised(luxury, kLevelUpFriendship, 3) == 56 && raised(luxury, kLevelUpFriendship, 7) == 57);
	PT_CHECK(raised(luxury, kFaintFriendship, 7) == 49);
	luxury.ball = kPokeBall;
	luxury.eggPlace = 0;
	PT_CHECK(raised(luxury, kLevelUpFriendship, 0) == 55);  // no egg place matches the place 0
	// A full move set keeps its four; the total of 510 effort values holds.
	Battler full = me;
	full.level = 6;
	full.experience = 300;
	full.moves = {33, 10, 52, 98};
	full.effort = {255, 254, 0, 0, 0, 0};
	foe.level = 30;
	g = gain(full, foe, Kind::Wild, d);
	PT_CHECK(g && full.level == 8 && g->learnt.empty() && full.moves == (std::array<std::uint16_t, 4>{33, 10, 52, 98}));
	PT_CHECK(full.effort == (std::array<std::uint8_t, 6>{255, 254, 0, 1, 0, 0}));
	// The first move of level 7 waits; from the next entry on the other one does, and with it known none.
	PT_CHECK(g && g->waits == (LearnPlace{7, 1}));
	std::vector<Learnt> learnt;
	auto waits = learnMoves(full, {7, 2}, d, learnt);
	PT_CHECK(waits && *waits == (LearnPlace{7, 2}) && learnt.empty());
	full.moves[3] = 45;
	waits = learnMoves(full, {7, 2}, d, learnt);
	PT_CHECK(waits && !*waits && learnt.empty());
	foe.species = 9;
	PT_CHECK(!gain(full, foe, Kind::Wild, d));
}

// A level from an item (items.md, Party use): the level's first experience, HP up with its maximum for a fainted one
// too, a free slot's move learnt, and a fifth one asked about, by its place in the learnset.
void itemLevel() {
	Data d = data();
	d.species.resize(2);
	d.learnsets.resize(2);
	d.species[1].baseStats = {50, 50, 50, 50, 50, 50};
	d.species[1].growthRate = 0;
	d.learnsets[1] = {{5, 10}, {5, 43}, {5, 45}, {6, 52}};
	formats::ExperienceTable table{};
	for (std::size_t l = 2; l <= kTopLevel; ++l) {
		table[l] = static_cast<std::uint32_t>(l * l * l);
	}
	d.growth = {table};
	Battler b;
	b.species = 1;
	b.level = 4;
	b.experience = 70;
	b.moves = {33, 98, 0, 0};
	setStats(b, d.species[1]);
	const std::uint16_t oldMax = b.maxHp;
	b.hp = 0;
	const Battler before = b;
	auto g = levelUp(b, d);
	PT_CHECK(g && b.level == 5 && b.experience == 125 && g->experience == 55 && b.maxHp > oldMax && b.hp == b.maxHp - oldMax);
	PT_CHECK(b.friendship == before.friendship && b.moves == (std::array<std::uint16_t, 4>{33, 98, 10, 43}));
	PT_CHECK(g && g->learnt == (std::vector<Learnt>{{10, 5}, {43, 5}}) && g->waits == (LearnPlace{5, 2}));
	std::vector<Learnt> learnt;
	Battler given = b;
	auto waits = answerMove(given, {5, 2}, std::uint8_t{1}, d, learnt);
	PT_CHECK(waits && !*waits && given.moves[1] == 45 && given.pp[1] == d.moves[45].pp && learnt.empty());
	waits = answerMove(given, {5, 2}, std::uint8_t{4}, d, learnt);
	PT_CHECK(!waits && given.moves[1] == 45 && !answerMove(given, {5, 9}, std::nullopt, d, learnt));
	waits = answerMove(b, {5, 2}, std::nullopt, d, learnt);
	PT_CHECK(waits && !*waits && b.moves == (std::array<std::uint16_t, 4>{33, 98, 10, 43}));
	b.level = kTopLevel;
	const Battler top = b;
	PT_CHECK(!levelUp(b, d) && b == top);
}

// The game's experience (battle.md, Experience): the player's Turtwig of wild-jit.dst and battle-jit.dst, as the harness
// saw it after each win.
void gamesExperience() {
	const char *rom = std::getenv("PT_ROM");
	if (rom == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(image.error()));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	auto turtwig = [&](std::uint32_t experience, std::uint8_t level, std::array<std::uint8_t, 6> effort) {
		Battler b;
		b.species = 387;
		b.level = level;
		b.ivs = 0x331CA991;
		b.personality = 0x8F5A81AF;
		b.experience = experience;
		b.effort = effort;
		b.moves = {33, 110, 0, 0};
		b.pp = {34, 40, 0, 0};
		return b;
	};
	auto foe = [](std::uint16_t species, std::uint8_t level) {
		Battler b;
		b.species = species;
		b.level = level;
		return b;
	};
	struct Case {
		Battler before, foe;
		Kind kind;
		bool traded;
		std::uint32_t experience;
		std::uint8_t level;
		std::array<std::uint16_t, 6> stats;  // HP, attack, defence, speed, special attack, special defence
		std::array<std::uint8_t, 6> effort;
		std::uint16_t hpBefore, hpAfter;
		std::uint16_t learnt;
	};
	const std::array<std::uint8_t, 6> speed1{0, 0, 0, 1, 0, 0}, speed2{0, 0, 0, 2, 0, 0}, many{100, 101, 102, 200, 104, 105};
	const std::vector<Case> cases{
		{turtwig(204, 6, speed1), foe(396, 3), Kind::Wild, false, 228, 6, {23, 14, 13, 9, 11, 13}, speed2, 23, 23, 0},
		{turtwig(204, 6, speed1), foe(396, 5), Kind::Wild, false, 244, 7, {25, 16, 14, 9, 12, 14}, speed2, 23, 25, 0},
		{turtwig(204, 6, speed1), foe(396, 10), Kind::Wild, false, 284, 7, {25, 16, 14, 9, 12, 14}, speed2, 10, 12, 0},
		{turtwig(200, 6, speed1), foe(396, 40), Kind::Wild, false, 520, 9, {30, 19, 17, 10, 14, 17}, speed2, 23, 30, 71},
		{turtwig(204, 6, many), foe(396, 10), Kind::Wild, false, 284, 7, {27, 18, 16, 12, 14, 16}, many, 23, 27, 0},
		{turtwig(135, 5, {}), foe(390, 5), Kind::Trainer, false, 204, 6, {23, 14, 13, 9, 11, 13}, speed1, 21, 23, 0},
		{turtwig(135, 5, {}), foe(390, 3), Kind::Trainer, false, 175, 5, {21, 13, 11, 8, 10, 11}, speed1, 21, 21, 0},
		{turtwig(135, 5, {}), foe(390, 6), Kind::Trainer, false, 217, 6, {23, 14, 13, 9, 11, 13}, speed1, 21, 23, 0},
		{turtwig(204, 6, speed1), foe(396, 3), Kind::Wild, true, 240, 7, {25, 16, 14, 9, 12, 14}, speed2, 23, 25, 0},
		{turtwig(204, 6, speed1), foe(396, 5), Kind::Wild, true, 264, 7, {25, 16, 14, 9, 12, 14}, speed2, 23, 25, 0},
		{turtwig(135, 5, {}), foe(390, 3), Kind::Trainer, true, 195, 6, {23, 14, 13, 9, 11, 13}, speed1, 21, 23, 0},
		// The first of a trainer's two fainting, before the next comes in (battle.md, Experience).
		{turtwig(135, 5, {}), foe(390, 8), Kind::Trainer, false, 246, 7, {25, 16, 14, 9, 12, 14},
		 speed1, 21, 25, 0},
		{turtwig(135, 5, {}), foe(390, 10), Kind::Trainer, false, 273, 7, {25, 16, 14, 9, 12, 14},
		 speed1, 21, 25, 0},
		{turtwig(135, 5, {}), foe(390, 12), Kind::Trainer, false, 301, 7, {25, 16, 14, 9, 12, 14},
		 speed1, 21, 25, 0},
	};
	int same = 0;
	for (const Case &c : cases) {
		Battler b = c.before;
		b.maxHp = static_cast<std::uint16_t>(c.level == b.level ? c.stats[0] : (c.before.level == 5 ? 21 : 23));
		b.hp = c.hpBefore;
		auto g = gain(b, c.foe, c.kind, *d, {.traded = c.traded});
		const bool ok = g && b.experience == c.experience && b.level == c.level && b.effort == c.effort &&
		                (b.level == c.before.level ||
		                 (b.maxHp == c.stats[0] && b.attack == c.stats[1] && b.defence == c.stats[2] &&
		                  b.speed == c.stats[3] && b.spAttack == c.stats[4] && b.spDefence == c.stats[5])) &&
		                b.hp == c.hpAfter && (c.learnt == 0 ? g->learnt.empty() : (g->learnt.size() == 1 && g->learnt[0].move == c.learnt));
		same += ok;
		if (!ok)
			std::printf("battle_party_test: experience from %u to %u (game %u), level %u (game %u), hp %u (game %u)\n",
			            c.before.experience, b.experience, c.experience, b.level, c.level, b.hp, c.hpAfter);
	}
	PT_CHECK(same == static_cast<int>(cases.size()));
	std::printf("battle_party_test: the game's experience: %d of %zu wins the same\n", same, cases.size());
}

// The game's losses (battle.md, Losing): the money each cost in the harness, from the ROM's rates.
void gamesLosses() {
	const char *rom = std::getenv("PT_ROM");
	if (rom == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(image.error()));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	PT_CHECK((d->lossRates == std::array<std::uint8_t, 9>{2, 4, 6, 9, 12, 16, 20, 25, 30}));
	auto at = [](std::uint8_t level) {
		Battler b;
		b.species = 387;
		b.level = level;
		return b;
	};
	struct Case {
		std::vector<Battler> party;
		std::uint8_t badges;
		std::uint32_t money, lost;
	};
	const std::vector<Case> cases{
		{{at(6)}, 0, 3500, 48},     {{at(20)}, 0, 3500, 160},  {{at(20)}, 0x03, 3500, 480},
		{{at(6)}, 0xFF, 3500, 720}, {{at(6)}, 0, 30, 30},      {{at(6), at(30)}, 0, 3500, 240},
	};
	for (const Case &c : cases)
		PT_CHECK(moneyLost(c.party, c.badges, c.money, *d) == c.lost);
	// The first rival battle (battle-jit.dst) paid 500: class 63's rate 25 × 4 × level 5.
	PT_CHECK(d->prizeRates.size() > 63 && d->prizeRates[63] == 25);
	int rivals = 0;
	for (std::uint16_t n = 1; n < d->trainers.size(); ++n) {
		const auto &party = d->parties[n];
		if (d->trainers[n].trainerClass == 63 && party.size() == 1 && party[0].species == 390 && party[0].level == 5) {
			++rivals;
			PT_CHECK(prize(n, *d) == 500u);
		}
	}
	PT_CHECK(rivals > 0);
	PT_CHECK(!prize(0, *d));
	// A double battle against one trainer pays twice, and an Amulet Coin held on the player's side twice that.
	constexpr std::uint16_t kCoin = 223, kPotion = 17;
	BattleState s;
	s.battlers[1].item = s.battlers[2].item = kCoin;
	PT_CHECK(!holdsCoin(s, *d));  // the foe's; and battler 2 is in no single battle
	s.battlers[0].item = kCoin;
	PT_CHECK(holdsCoin(s, *d));
	s.battlers[0].item = kPotion;
	s.count = kDoubleCount;
	PT_CHECK(holdsCoin(s, *d));
	s.battlers[2].item = kPotion;
	PT_CHECK(!holdsCoin(s, *d));
	PT_CHECK(prizeTimes(s, false) == 2 && prizeTimes(s, true) == 1);
	s.coined = true;
	PT_CHECK(prizeTimes(s, false) == 4 && prizeTimes(s, true) == 2);
	s.count = kSides;
	PT_CHECK(prizeTimes(s, false) == 2);
}

void wildBuild() {
	Data d = data();
	d.species.resize(3);
	d.learnsets.resize(3);
	d.species[2].baseStats = {40, 55, 30, 60, 30, 30};
	d.species[2].types = {0, 2};
	d.learnsets[2] = {{1, 33}, {1, 45}, {5, 10}, {7, 43}, {9, 52}, {9, 33}};
	for (std::uint32_t seed : {1u, 0x089A61E0u, 0xDEADBEEFu}) {
		Lcg field{seed};
		auto b = wildPokemon(field, 2, 9, d);
		PT_CHECK(b.has_value());
		if (!b)
			continue;
		// The same draws, by hand: nature, personality pairs until it has that nature, IVs, one more.
		Lcg r{seed};
		const std::uint32_t nature = r.next() / 0xA3Eu;
		std::uint32_t pid = 0;
		do {
			const std::uint32_t low = r.next();
			pid = low | std::uint32_t{r.next()} << 16;
		} while (pid % 25 != nature);
		const std::uint32_t ivs = (r.next() & 0x7FFFu) | (r.next() & 0x7FFFu) << 15;
		r.next();
		PT_CHECK(field == r && b->personality == pid && b->ivs == ivs);
		PT_CHECK(b->maxHp == (80 + (ivs & 31)) * 9 / 100 + 19 && b->hp == b->maxHp && b->types[1] == 2);
		// Moves 33, 45, 10, 43, 52 by level 9 (33 twice): the last four.
		PT_CHECK((b->moves == std::array<std::uint16_t, 4>{45, 10, 43, 52}) && b->pp[0] == 30);
	}
	Lcg field{1};
	PT_CHECK(!wildPokemon(field, 0, 5, d) && !wildPokemon(field, 2, 0, d) && !wildPokemon(field, 9, 5, d));
	{
		// Command 150's draws: the harness's seed 0x12345678 gave personality 0x84EA0B71 and IVs 0x3A70598A
		// (saves.md, A given Pokémon's entry), and the generator moved on four steps.
		Lcg given{0x12345678u};
		auto g = givenPokemon(given, 2, 9, d);
		Lcg four{0x12345678u};
		for (int i = 0; i < 4; ++i)
			four.next();
		PT_CHECK(g && g->personality == 0x84EA0B71u && g->ivs == 0x3A70598Au && given == four);
		PT_CHECK(g && (g->moves == std::array<std::uint16_t, 4>{45, 10, 43, 52}) && g->hp == g->maxHp);
		PT_CHECK(!givenPokemon(given, 0, 5, d) && !givenPokemon(given, 2, 0, d) && !givenPokemon(given, 9, 5, d));
	}
	{
		// An in-game trade's Pokémon: the personality and IVs kept, the stats filled.
		auto f = fixedPokemon(2, 9, 142, 0x3A70598Au, d);
		PT_CHECK(f && f->personality == 142 && f->ivs == 0x3A70598Au && f->maxHp > 0 && f->hp == f->maxHp);
		PT_CHECK(!fixedPokemon(0, 9, 142, 0, d) && !fixedPokemon(2, 0, 142, 0, d));
	}
}

void gamesWild() {
	const char *rom = std::getenv("PT_ROM"), *path = std::getenv("PT_BATTLE_WILD");
	if (rom == nullptr || path == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(image.error()));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	std::ifstream in(path);
	std::string line;
	int built = 0, same = 0;
	while (std::getline(in, line)) {
		std::istringstream words(line);
		std::string kind, seed, afterSlot, battleSeed, enemy;
		if (!(words >> kind >> seed >> afterSlot >> battleSeed >> enemy) || kind != "wild" || enemy.size() != 0x180)
			continue;
		std::vector<std::uint8_t> b(0xC0);
		for (std::size_t i = 0; i < b.size(); ++i)
			b[i] = static_cast<std::uint8_t>(std::stoul(enemy.substr(2 * i, 2), nullptr, 16));
		auto u16 = [&](std::size_t o) { return static_cast<std::uint16_t>(b[o] | b[o + 1] << 8); };
		auto u32 = [&](std::size_t o) { return static_cast<std::uint32_t>(u16(o) | std::uint32_t{u16(o + 2)} << 16); };
		std::uint32_t last = 0;  // the field generator after the draw returning to 0x02077F1F
		for (std::string draw; words >> draw;)
			if (draw.starts_with("02077f1f:"))
				last = static_cast<std::uint32_t>(std::stoul(draw.substr(9), nullptr, 16));
		Lcg field{static_cast<std::uint32_t>(std::stoul(afterSlot, nullptr, 16))};
		auto got = wildPokemon(field, u16(0), b[0x34], *d);
		++built;
		const bool ok = got && field.state == last && got->personality == u32(0x68) &&
		                got->ivs == (u32(0x14) & 0x3FFFFFFF) && got->maxHp == u16(0x50) && got->hp == u16(0x4C) &&
		                got->attack == u16(2) && got->defence == u16(4) && got->speed == u16(6) &&
		                got->spAttack == u16(8) && got->spDefence == u16(10) && got->types[0] == b[0x24] &&
		                got->types[1] == b[0x25] && got->ability == b[0x27] && [&] {
			                for (std::size_t i = 0; i < 4; ++i)
				                if (got->moves[i] != u16(0x0C + 2 * i) || got->pp[i] != b[0x2C + i])
					                return false;
			                return true;
		                }();
		same += ok;
		if (!ok)
			std::printf("battle_party_test: wild %s differs\n", seed.c_str());
	}
	PT_CHECK(built > 0 && same == built);
	std::printf("battle_party_test: the game's wild Pokémon: %d built, %d the same\n", built, same);
}

// A trainer's party from synthetic data: the personality from the seeded generator's class-number-th draw and the
// class's gender, the IVs from the difficulty, the party's own moves, and refusals.
void trainerBuild() {
	Data d = data();
	d.species.resize(3);
	d.learnsets.resize(3);
	d.species[2].baseStats = {40, 55, 30, 60, 30, 30};
	d.learnsets[2] = {{1, 33}, {1, 45}, {5, 10}};
	d.trainers.resize(8);
	d.parties.resize(8);
	d.classGenders = {0, 0, 0, 1};
	d.trainers[7].trainerClass = 3;
	formats::trainer::Member m;
	m.difficulty = 100;
	m.level = 9;
	m.species = 2;
	d.parties[7] = {m, m};
	d.parties[7][1].moves = std::array<std::uint16_t, 4>{43, 0, 0, 0};
	auto party = trainerParty(7, d);
	PT_CHECK(party && party->size() == 2);
	if (!party || party->size() != 2)
		return;
	Lcg r{100 + 9 + 2 + 7};
	r.next();
	r.next();
	const std::uint32_t drawn = r.next();
	const std::uint32_t iv = 100 * 31 / 255;
	PT_CHECK((*party)[0].personality == (drawn << 8 | 0x78) && (*party)[0].ivs == (iv | iv << 5 | iv << 10 | iv << 15 |
	         iv << 20 | iv << 25));
	PT_CHECK(((*party)[0].moves == std::array<std::uint16_t, 4>{33, 45, 10, 0}) && (*party)[1].moves[0] == 43 &&
	         (*party)[1].moves[1] == 0 && (*party)[1].pp[0] == 30);
	d.classGenders[3] = 2;  // a pair class: as a male one
	auto paired = trainerParty(7, d);
	PT_CHECK(paired && ((*paired)[0].personality & 0xFF) == 0x88);
	PT_CHECK(!trainerParty(8, d) && !trainerParty(0, d));
	d.parties[7][0].item = 5;
	auto holding = trainerParty(7, d);
	PT_CHECK(holding && (*holding)[0].item == 5);
	BattleState held = wild(3);
	held.battlers[1].item = 5;
	PT_CHECK(!step(held, {}, d));
	d.parties[7][0].item = 0;
	// a form builds as form 0, kept only for the picture (trainers.md, Forms); byte 1 is refused
	d.parties[7][0].form = 1;
	auto formed = trainerParty(7, d);
	PT_CHECK(formed && holding && (*formed)[0].form == 1 && (*formed)[0].attack == (*holding)[0].attack &&
	         (*formed)[0].types == (*holding)[0].types && (*formed)[0].personality == (*holding)[0].personality);
	d.parties[7][0].form = 0;
	// a difficulty past 255 (Volkner's Electivire): an IV past 31 kept to a byte, and past 31, drawn after the OT id
	d.parties[7][0].difficulty = 2500;
	auto randomIvs = trainerParty(7, d);
	PT_CHECK(randomIvs && (*randomIvs)[0].ivs != (*holding)[0].ivs && ((*randomIvs)[0].ivs >> 30) == 0);
	d.parties[7][0].difficulty = 100;
	d.trainers[7].trainerClass = 4;
	PT_CHECK(!trainerParty(7, d));
}

void gamesTrainers() {
	const char *rom = std::getenv("PT_ROM"), *path = std::getenv("PT_BATTLE_TRAINER");
	if (rom == nullptr || path == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(image.error()));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	std::ifstream in(path);
	std::string line;
	int built = 0, same = 0, refused = 0;
	while (std::getline(in, line)) {
		std::istringstream words(line);
		std::string kind;
		unsigned trainer = 0, v[17];
		std::string ivs, personality;
		if (!(words >> kind >> trainer))
			continue;
		// battle_trainer.py --party: one member's species, level, IVs and personality (trainers.md, Difficulty)
		if (unsigned k = 0, species = 0, level = 0; kind == "member" && (words >> k >> species >> level >> ivs >>
		                                                                  personality)) {
			++built;
			auto party = trainerParty(static_cast<std::uint16_t>(trainer), *d);
			const bool ok = party && k < party->size() && (*party)[k].species == species && (*party)[k].level == level &&
			                (*party)[k].ivs == std::stoul(ivs, nullptr, 16) &&
			                (*party)[k].personality == std::stoul(personality, nullptr, 16);
			same += ok;
			if (!ok)
				std::printf("battle_party_test: trainer %u member %u differs\n", trainer, k);
			continue;
		}
		if (kind != "trainer")
			continue;
		bool read = true;
		for (unsigned &x : v)
			read = read && static_cast<bool>(words >> x);
		if (!read || !(words >> ivs >> personality))
			continue;
		++built;
		auto party = trainerParty(static_cast<std::uint16_t>(trainer), *d);
		if (!party) {
			++refused;
			std::printf("battle_party_test: trainer %u refused: %s\n", trainer, party.error().message.c_str());
			continue;
		}
		const Battler &b = party->front();
		const std::array<unsigned, 17> got{b.species, b.level, b.attack, b.defence, b.speed, b.spAttack, b.spDefence,
		                                   b.hp, b.maxHp, b.moves[0], b.moves[1], b.moves[2], b.moves[3], b.pp[0],
		                                   b.pp[1], b.pp[2], b.pp[3]};
		bool ok = std::equal(got.begin(), got.end(), v) && b.ivs == std::stoul(ivs, nullptr, 16) &&
		          b.personality == std::stoul(personality, nullptr, 16);
		// the types and ability, in records that have them
		if (unsigned type1 = 0, type2 = 0, ability = 0; words >> type1 >> type2 >> ability) {
			ok = ok && b.types[0] == type1 && b.types[1] == type2 && b.ability == ability;
		}
		same += ok;
		if (!ok)
			std::printf("battle_party_test: trainer %u differs: species %u level %u attack %u personality %08x\n", trainer,
			            b.species, b.level, b.attack, b.personality);
	}
	PT_CHECK(built > 0 && same + refused == built && refused <= 2);
	std::printf("battle_party_test: the game's trainers: %d recorded, %d built the same, %d refused\n", built, same, refused);
}

// A generator whose first draws leave these remainders, each {modulus, value}.
Lcg drawing(std::initializer_list<std::array<unsigned, 2>> want) {
	for (std::uint32_t start = 0;; ++start) {
		Lcg rng{start};
		if (std::ranges::all_of(want, [&](const auto &w) { return rng.next() % w[0] == w[1]; })) {
			return {start};
		}
	}
}

// Items found after a battle, over made-up tables whose entries say their own place.
void findsItems() {
	constexpr std::uint16_t kCommon = 1000, kRare = 2000, kHeld = 17;
	Data d;
	d.finds.chances = {30, 40, 50, 60, 70, 80, 90, 94, 98};
	d.finds.honey = {5, 10, 15, 20, 25, 30, 35, 40, 45, 50};
	std::iota(d.finds.common.begin(), d.finds.common.end(), kCommon);
	std::iota(d.finds.rare.begin(), d.finds.rare.end(), kRare);
	const auto finder = [](Ability ability, std::uint8_t level) {
		return Battler{.species = 1, .level = level, .ability = static_cast<std::uint8_t>(ability)};
	};
	// The item one member finds by these draws, and that no more were made.
	const auto found = [&](Battler member, std::initializer_list<std::array<unsigned, 2>> want) {
		Lcg rng = drawing(want), after = rng;
		for (std::size_t k = 0; k < want.size(); ++k) {
			after.next();
		}
		findItems({&member, 1}, rng, d);
		PT_CHECK(rng == after);
		return member.item;
	};
	const Battler low = finder(Ability::Pickup, 10), next = finder(Ability::Pickup, 11), top = finder(Ability::Pickup, 100);
	PT_CHECK(found(low, {{10, 1}}) == 0);
	PT_CHECK(found(low, {{10, 0}, {100, 0}}) == kCommon && found(low, {{10, 0}, {100, 29}}) == kCommon);
	PT_CHECK(found(low, {{10, 0}, {100, 30}}) == kCommon + 1 && found(low, {{10, 0}, {100, 97}}) == kCommon + 8);
	PT_CHECK(found(low, {{10, 0}, {100, 98}}) == kRare + 1 && found(low, {{10, 0}, {100, 99}}) == kRare);
	PT_CHECK(found(next, {{10, 0}, {100, 0}}) == kCommon + 1 && found(top, {{10, 0}, {100, 97}}) == kCommon + 17);
	PT_CHECK(found(top, {{10, 0}, {100, 98}}) == kRare + 10);
	PT_CHECK(found(finder(Ability::HoneyGather, 10), {{100, 4}}) == kHoney);
	PT_CHECK(found(finder(Ability::HoneyGather, 10), {{100, 5}}) == 0);
	PT_CHECK(found(finder(Ability::HoneyGather, 100), {{100, 49}}) == kHoney);
	PT_CHECK(found(finder(Ability::Overgrow, 10), {}) == 0);
	Battler holding = low, egg = low;  // neither draws; a fallen member (low has no HP) did
	holding.item = kHeld;
	egg.egg = true;
	PT_CHECK(found(holding, {}) == kHeld && found(egg, {}) == 0);

	std::vector<std::uint8_t> overlay(kFindChancesOffset + 64);
	overlay[kRareFindsOffset + 2] = 0x34;
	overlay[kRareFindsOffset + 3] = 0x01;
	overlay[kCommonFindsOffset + 34] = 7;
	overlay[kFindChancesOffset] = 30;
	overlay[kHoneyChancesOffset + 9] = 50;
	const auto read = readFinds(overlay);
	PT_CHECK(read && read->rare[1] == 0x134 && read->common[17] == 7 && read->chances[0] == 30 && read->honey[9] == 50);
	overlay.resize(kHoneyChancesOffset + kFindRows - 1);
	PT_CHECK(!readFinds(overlay) && !readFinds({}));  // truncated
}

// What an item changed, as the screens are told (Turn::Aid).
void aided() {
	constexpr std::uint16_t kAntidote = 18, kFullHeal = 27, kXSpeed = 59;
	Data d = data();
	d.partyUse.resize(kXSpeed + 1u);
	d.partyUse[kAntidote][0] = 0x02;
	d.partyUse[kFullHeal][0] = 0x3F;
	Battler before{.hp = 20, .maxHp = 40};
	before.status = kPoisoned;
	before.condition = 3 | kInfatuatedBy;
	Battler after = before;
	after.status = 0;
	const Turn::Aid cured = aidOf(1, before, after, kAntidote, d);
	PT_CHECK(cured == (Turn::Aid{.item = kAntidote, .battler = 1, .hp = 20, .cured = kPoisoned}));
	after.condition = 0;
	const Turn::Aid all = aidOf(0, before, after, kFullHeal, d);
	PT_CHECK(all.calmed && all.unloved && all.broad && !all.heals && !all.focuses && all.raised == 0);
	after = before;
	after.condition |= kFocused;
	after.stages[Speed] += 1;
	const Turn::Aid raised = aidOf(0, before, after, kXSpeed, d);
	PT_CHECK(raised.raised == Speed && raised.focuses && raised.cured == 0 && !raised.broad);
}

}  // namespace

int main() {
	aided();
	findsItems();
	shakeDistribution();
	experience();
	itemLevel();
	gamesExperience();
	gamesLosses();
	wildBuild();
	trainerBuild();
	gamesWild();
	gamesTrainers();
	return test::finish("battle_party_test");
}
