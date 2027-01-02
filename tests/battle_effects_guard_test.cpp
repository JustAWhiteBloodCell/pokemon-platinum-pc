// What the trainers past the League use and choose (docs/re/battle-moves-4.md, Triple Kick; Blaze Kick; What the trainers past the League
// choose).

#include "battle_effects_test.h"
#include "battle_fixture.h"
#include "rom_fixture.h"
#include "sim/battle/ai.h"
#include "sim/battle/turn.h"

#include <cstdint>
#include <functional>
#include <set>

using namespace pt;
using namespace pt::test::battle;

namespace {

constexpr std::uint16_t kMove = 200, kSplash = 150, kHit = 33;
constexpr std::uint16_t kFull = 200;
constexpr std::uint32_t kSeeds = 200;
constexpr int kUsable = 100;

Data plain() {
	Data d = data();
	d.moves[kSplash] = mv(Effect::Splash, 2, 0, raw(Type::Normal), 0);
	d.moves[kSplash].target = raw(Target::User);
	return d;
}

Battler whole() {
	Battler b = wild(3).battlers[1];
	b.hp = b.maxHp = kFull;
	b.ability = 0;
	b.moves = {kMove, kHit, 0, 0};
	b.pp = {10, 10, 0, 0};
	b.types = {raw(Type::Normal), raw(Type::Normal)};
	b.speed = 50;
	return b;
}

// What flag 2 adds to the move of `effect`, over many seeds.
struct Setup {
	Battler self = whole(), target = whole();
	Lasting lasting{};
};
std::set<int> added(const Move &move, const std::function<void(Setup &)> &edit = {}) {
	Data d = plain();
	d.moves[kMove] = move;
	Setup s;
	s.self.speed = 60;  // the AI first
	if (edit) {
		edit(s);
	}
	std::set<int> out;
	for (std::uint32_t seed = 1; seed <= kSeeds; ++seed) {
		Lcg rng{.state = seed * 0x10001u};
		const auto r = scoreMoves(rng, s.self, s.target, aiFlag::mask(aiFlag::Bit::Expert), 1, d, nullptr, nullptr, s.lasting);
		PT_CHECK(r.has_value());
		if (r) {
			out.insert((*r)[0] - kUsable);
		}
	}
	return out;
}

std::set<int> status(Effect e, const std::function<void(Setup &)> &edit = {}) { return added(mv(e, 2, 0, raw(Type::Normal), 0), edit); }

void chooses() {
	using Set = std::set<int>;
	const auto own = [](std::uint16_t hp) { return [hp](Setup &s) { s.self.hp = hp; }; };
	const auto slow = [](std::uint16_t hp) { return [hp](Setup &s) { s.self.hp = hp; s.target.speed = 90; }; };
	PT_CHECK(status(Effect::DestinyBond, own(kFull)) == (Set{-1}) && status(Effect::DestinyBond, own(120)) == (Set{-1, 0}));
	PT_CHECK(status(Effect::DestinyBond, own(50)) == (Set{-1, 0, 1, 2, 3}) && status(Effect::DestinyBond, slow(50)) == (Set{-1}));
	PT_CHECK(status(Effect::SharplyRaiseSpAttack, own(kFull)) == (Set{0, 2}) && status(Effect::SharplyRaiseSpAttack, own(60)) == (Set{-2}));
	PT_CHECK(status(Effect::Roost, slow(100)) == (Set{0, 2}) && status(Effect::Roost, own(100)) == (Set{-8}));
	// Encore at a target that danced, that hit, and that moves first.
	const auto last = [](std::uint16_t move, std::uint16_t speed) { return [=](Setup &s) { s.lasting.targetLast = move; s.target.speed = speed; }; };
	PT_CHECK(status(Effect::Encore, last(kSplash, 20)) == (Set{0, 3}) && status(Effect::Encore, last(kHit, 20)) == (Set{-2}));
	PT_CHECK(status(Effect::Encore, last(kSplash, 90)) == (Set{-2}));
	PT_CHECK(status(Effect::MagnetRise) == (Set{0, 1}) && status(Effect::MagnetRise, own(90)) == (Set{0}));
	PT_CHECK(status(Effect::MagnetRise, [](Setup &s) { s.target.types = {raw(Type::Ground), raw(Type::Ground)}; }) == (Set{1}));
	const Move spout = mv(Effect::Spout, 1, 150, raw(Type::Fire), 100);
	const auto theirs = [](std::uint16_t hp, std::uint16_t speed) { return [=](Setup &s) { s.target.hp = hp; s.target.speed = speed; }; };
	PT_CHECK(added(spout, theirs(120, 20)) == (Set{0}) && added(spout, theirs(120, 90)) == (Set{-1}) && added(spout, theirs(90, 20)) == (Set{-1}));
}

// Each of the three kicks is stronger than the last, and aims by itself: a miss ends them.
void kicksThrice() {
	Data d = plain();
	d.moves[kMove] = mv(Effect::TripleKick, 0, 10, raw(Type::Fighting), 70);
	std::set<std::uint32_t> counts;
	for (std::uint32_t seed = 1; seed <= kSeeds; ++seed) {
		BattleState s = wild(seed);
		s.battlers[0].moves = {kMove, 0, 0, 0};
		s.battlers[0].pp = {10, 0, 0, 0};
		s.battlers[1].moves = {kSplash, 0, 0, 0};
		s.battlers[0].attack = 200;
		s.battlers[1].hp = s.battlers[1].maxHp = 900;
		s.battlers[0].ability = s.battlers[1].ability = 0;
		const auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t.has_value());
		for (const Action &a : t ? t->actions : std::vector<Action>{}) {
			if (a.move != kMove) {
				continue;
			}
			counts.insert(a.strikes);
			PT_CHECK(a.hit == (a.strikes != 0));
			for (std::size_t k = 1; k < a.blows.size(); ++k) {
				PT_CHECK(a.blows[k].damage > a.blows[k - 1].damage || a.blows[k - 1].critical);
			}
		}
	}
	PT_CHECK((counts == std::set<std::uint32_t>{0, 1, 2, 3}));
}

// Blaze Kick burns at its chance, never a Fire type.
void blazes() {
	Data d = plain();
	d.moves[kMove] = mv(Effect::BlazeKick, 0, 20, raw(Type::Fire), 100);
	d.moves[kMove].effectChance = 50;
	const auto burnt = [&](Type type) {
		int burns = 0;
		for (std::uint32_t seed = 1; seed <= kSeeds; ++seed) {
			BattleState s = wild(seed);
			s.battlers[0].moves = {kMove, 0, 0, 0};
			s.battlers[0].pp = {10, 0, 0, 0};
			s.battlers[1] = whole();
			s.battlers[1].moves = {kSplash, 0, 0, 0};
			s.battlers[1].types = {raw(type), raw(type)};
			PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
			burns += (s.battlers[1].status & kBurned) != 0 ? 1 : 0;
		}
		return burns;
	};
	PT_CHECK(burnt(Type::Normal) > 50 && burnt(Type::Fire) == 0);
}

}  // namespace

void guardRules() {
	chooses();
	kicksThrice();
	blazes();
}
