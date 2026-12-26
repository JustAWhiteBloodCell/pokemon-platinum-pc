// What the turn keeps of why a battler does not move (docs/design/battle-view.md, Halts), against what the turn did.

#include "battle_effects_test.h"
#include "battle_fixture.h"
#include "rom_fixture.h"
#include "sim/battle/turn.h"

#include <algorithm>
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
