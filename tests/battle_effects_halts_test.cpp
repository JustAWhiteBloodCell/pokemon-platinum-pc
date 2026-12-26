// What the turn keeps of why a battler does not move (docs/design/battle-view.md, Halts), against what the turn did.

#include "battle_effects_test.h"
#include "battle_fixture.h"
#include "rom_fixture.h"
#include "sim/battle/turn.h"

#include <algorithm>
#include <optional>
#include <set>
#include <vector>

using namespace pt;
using namespace pt::test::battle;

namespace {

using HaltKind = Halt::Kind;

struct Played {
	std::vector<HaltKind> kinds;  // battler 0's, in order
	bool moved = false;
	Turn turn;
	BattleState after;
};

Played playedOn(std::uint32_t seed, std::uint32_t status, std::uint32_t condition, const Data &d) {
	BattleState s = wild(seed);
	s.battlers[0].hp = s.battlers[0].maxHp = s.battlers[1].hp = s.battlers[1].maxHp = 200;
	s.battlers[0].status = status;
	s.battlers[0].condition = condition;
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t.has_value());
	Played out;
	if (!t) {
		return out;
	}
	for (const Halt &h : t->halts) {
		PT_CHECK(h.battler == 0 && h.before <= t->actions.size());
		out.kinds.push_back(h.kind);
	}
	out.moved = std::ranges::contains(t->actions, std::uint8_t{0}, &Action::battler);
	out.turn = *t;
	out.after = s;
	return out;
}

}  // namespace

void haltsKept() {
	const Data d = data();
	constexpr std::uint32_t kLoves1 = kInfatuatedBy << 1;
	struct Case {
		std::uint32_t status, condition;
		std::vector<HaltKind> moves, stays;  // what is kept where it then moves, and where not
	};
	const std::vector<Case> cases{
		{0, 0, {}, {}},
		{kFreezeBit, 0, {HaltKind::Thaws}, {HaltKind::Frozen}},
		{kParalysed, 0, {}, {HaltKind::Paralysed}},
		{3, 0, {}, {HaltKind::Sleeps}},
		{1, 0, {HaltKind::Wakes}, {}},
		{0, 4, {HaltKind::Dazed}, {HaltKind::Dazed, HaltKind::HurtsItself}},
		{0, 1, {HaltKind::ClearsUp}, {}},
		{0, kLoves1, {HaltKind::InLove}, {HaltKind::InLove, HaltKind::HeldByLove}},
		{0, kRecharging, {}, {HaltKind::Recharges}},
	};
	constexpr std::uint32_t kSeeds = 32;
	for (const Case &c : cases) {
		std::set<bool> seen;
		for (std::uint32_t seed = 0; seed < kSeeds; ++seed) {
			const Played p = playedOn(seed, c.status, c.condition, d);
			PT_CHECK(p.kinds == (p.moved ? c.moves : c.stays));
			seen.insert(p.moved);
			for (const Halt &h : p.turn.halts) {
				PT_CHECK(h.kind != HaltKind::HurtsItself || (h.hp < 200 && h.hp >= p.after.battlers[0].hp));
				PT_CHECK(h.kind != HaltKind::InLove || h.other == 1);
			}
		}
		PT_CHECK(seen.size() == (c.moves.empty() || c.stays.empty() ? (c.status == kParalysed ? 2u : 1u) : 2u));
	}
}

// What a move came to (docs/design/battle-view.md, Statuses and failures), on synthetic moves of accuracy 0 or 100.
void outcomesKept() {
	Data d = data();
	constexpr std::uint16_t kMade = 138;  // not the ROM's number
	struct Case {
		Effect effect;
		std::uint32_t status;  // the target's before it
		bool safeguarded;
		Outcome outcome;
		std::optional<Ailment> brings, has;
	};
	const std::vector<Case> cases{
		{Effect::PutToSleep, 0, false, Outcome::Lands, Ailment::Sleep, {}},
		{Effect::WillOWisp, 0, false, Outcome::Lands, Ailment::Burn, {}},
		{Effect::Poison, 0, false, Outcome::Lands, Ailment::Poison, {}},
		{Effect::Toxic, 0, false, Outcome::Lands, Ailment::BadPoison, {}},
		{Effect::Confuse, 0, false, Outcome::Lands, Ailment::Confusion, {}},
		{Effect::PutToSleep, 0, true, Outcome::Safeguarded, {}, {}},
		{Effect::WillOWisp, kBurned, false, Outcome::Already, {}, Ailment::Burn},
		{Effect::Toxic, kPoisoned, false, Outcome::Already, {}, Ailment::BadPoison},
		{Effect::PutToSleep, kBurned, false, Outcome::Fails, {}, {}},
	};
	for (const Case &c : cases) {
		d.moves[kMade] = mv(c.effect, raw(MoveKind::Status), 0, raw(Type::Normal), 100);
		BattleState s = wild(5);
		s.battlers[0].moves = {kMade, 0, 0, 0};
		s.battlers[0].pp = {10, 0, 0, 0};
		s.battlers[0].speed = 200;
		s.battlers[1].status = c.status;
		s.safeguard[1] = c.safeguarded ? 3 : 0;
		auto t = step(s, {.enemySlot = 0}, d);
		const auto a = t ? std::ranges::find(t->actions, kMade, &Action::move) : std::vector<Action>::iterator{};
		PT_CHECK(t && a != t->actions.end());
		if (!t || a == t->actions.end()) {
			continue;
		}
		PT_CHECK(a->outcome == c.outcome && a->given.size() == (c.brings ? 1u : 0u));
		PT_CHECK(!c.brings || (a->given[0].ailment == *c.brings && a->given[0].battler == 1 && a->given[0].by == kNoBattler));
		PT_CHECK(a->has == c.has);
	}
	// Static's paralysis is its holder's doing, and a miss is told from a failure.
	std::size_t touched = 0, missed = 0;
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		d.moves[kMade] = mv(Effect::PlainDamage, raw(MoveKind::Physical), 40, raw(Type::Normal), 50);
		d.moves[kMade].flags = kContact;
		BattleState s = wild(seed);
		s.battlers[0].moves = {kMade, 0, 0, 0};
		s.battlers[0].pp = {10, 0, 0, 0};
		s.battlers[1].hp = s.battlers[1].maxHp = 200;
		s.battlers[1].ability = raw(Ability::Static);
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t.has_value());
		for (const Action &a : t ? t->actions : std::vector<Action>{}) {
			if (a.move != kMade) {
				continue;
			}
			PT_CHECK(a.outcome == (a.hit ? Outcome::Lands : Outcome::Misses));
			missed += !a.hit;
			for (const Given &g : a.given) {
				PT_CHECK((g == Given{Ailment::Paralysis, 0, 1}));
				++touched;
			}
		}
	}
	PT_CHECK(touched > 0 && missed > 0);
}
