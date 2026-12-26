// A status that ends by a held berry, by Shed Skin or by Hydration (docs/re/battle-moves.md, Held items; battle.md, Shed Skin
// and Hydration).

#include "battle_effects_test.h"
#include "battle_fixture.h"
#include "rom_fixture.h"
#include "sim/battle/cures.h"
#include "sim/battle/turn.h"

using namespace pt;
using namespace pt::test::battle;

namespace {

constexpr std::uint16_t kGrowl = 45, kCure = 1;  // kCure: not the ROM's number
using End = Turn::EndStep::Kind;

// Both only growl, the player first, and battler `b` holds an item of `effect`.
BattleState holding(std::uint8_t b, std::uint32_t status, std::uint32_t condition = 0) {
	BattleState s = wild(9);
	for (Battler &x : s.battlers) {
		x.moves = {kGrowl, 0, 0, 0};
		x.pp = {40, 0, 0, 0};
		x.hp = x.maxHp = 200;
	}
	s.battlers[0].speed = 999;
	s.battlers[b].item = kCure;
	s.battlers[b].status = status;
	s.battlers[b].condition = condition;
	return s;
}

Data withBerry(HoldEffect effect) {
	Data d = data();
	d.holds = {{0, 0}, {raw(effect), 0}};
	return d;
}

// Each berry ends its own status and no other; the one for all ends every one, and confusion with it.
void berries() {
	struct Row {
		HoldEffect effect;
		std::uint32_t status;
	};
	constexpr std::array kRows{Row{HoldEffect::CureParalysis, kParalysed}, Row{HoldEffect::CurePoison, kPoisoned},
	                           Row{HoldEffect::CurePoison, kBadlyPoisoned | kToxicStep}, Row{HoldEffect::CureBurn, kBurned},
	                           Row{HoldEffect::CureFreeze, kFreezeBit}, Row{HoldEffect::CureSleep, 3}};
	for (const Row &held : kRows) {
		for (const Row &has : kRows) {
			const Data d = withBerry(held.effect);
			BattleState s = holding(1, has.status);
			Turn turn;
			eatCures(s, d, turn);
			const bool cures = held.effect == has.effect;
			PT_CHECK(s.battlers[1].status == (cures ? 0 : has.status) && s.battlers[1].item == (cures ? 0 : kCure));
			PT_CHECK(turn.halts.size() == (cures ? 1u : 0u) && s.usedItem[1] == (cures ? kCure : 0));
		}
		BattleState s = holding(1, held.status, 3);
		Turn turn;
		eatCures(s, withBerry(HoldEffect::CureAll), turn);
		PT_CHECK(s.battlers[1].status == 0 && s.battlers[1].condition == 0 && turn.halts.at(0).calmed);
		PT_CHECK(turn.halts.at(0).kind == Halt::Kind::Eats && turn.halts.at(0).cured == held.status);
	}
	Turn turn;
	BattleState embargoed = holding(1, kPoisoned), down = embargoed;
	embargoed.battlers[1].counters = kEmbargoTurn;
	down.battlers[1].hp = 0;
	eatCures(embargoed, withBerry(HoldEffect::CurePoison), turn);
	eatCures(down, withBerry(HoldEffect::CurePoison), turn);
	PT_CHECK(turn.halts.empty() && embargoed.battlers[1].item == kCure && down.battlers[1].item == kCure);
}

// In a turn it is eaten after the first action, whoever acted: before the holder's own move, and with no draw.
void eatenInTurn() {
	const Data d = withBerry(HoldEffect::CureFreeze);
	BattleState s = holding(1, kFreezeBit), well = holding(1, 0);
	const auto t = step(s, {.enemySlot = 0}, d), none = step(well, {.enemySlot = 0}, d);
	PT_CHECK(t && none && s.battlers[1].status == 0 && s.battlers[1].item == 0 && s.battlers[1].pp[0] == 39);
	PT_CHECK(t && t->halts.size() == 1 && t->halts[0].before == 1 && t->halts[0].battler == 1 && s.rng.state == well.rng.state);
	// After a switch too.
	BattleState out = holding(1, kFreezeBit);
	Battler next = out.battlers[0];
	next.item = 0;
	const auto after = step(out, {.enemySlot = 0, .switchTo = next}, d);
	PT_CHECK(after && after->halts.size() == 1 && after->halts[0].before == 0 && out.battlers[1].pp[0] == 39);
}

// Shed Skin: one draw a turn with a status, 3 in 10, before the poison hurts; none with no status.
void shedSkin() {
	const Data d = data();
	constexpr std::uint32_t kSeeds = 400;
	std::uint32_t cured = 0;
	for (std::uint32_t seed = 0; seed < kSeeds; ++seed) {
		BattleState s = holding(1, kPoisoned);
		s.battlers[1].item = 0;
		s.battlers[1].ability = raw(Ability::ShedSkin);
		s.rng.state = seed * 0x10001u + 7;
		const auto t = step(s, {.enemySlot = 0}, d);
		const bool gone = s.battlers[1].status == 0;
		cured += gone ? 1u : 0u;
		PT_CHECK(t && t->ends.size() == 1 && t->ends[0].kind == (gone ? End::Cured : End::Poison));
		PT_CHECK(s.battlers[1].hp == (gone ? 200 : 175) && (!gone || t->ends[0].cured == kPoisoned));
	}
	PT_CHECK(cured > kSeeds / 5 && cured < kSeeds * 2 / 5);
	BattleState s = holding(1, 0);
	const Lcg before = s.rng;
	Turn turn;
	s.battlers[1].ability = raw(Ability::ShedSkin);
	cureByAbility(s, 1, Ability::ShedSkin, turn);
	PT_CHECK(s.rng.state == before.state && turn.ends.empty());
}

// Hydration: in rain alone, with no draw, before the poison hurts.
void hydration() {
	const Data d = data();
	for (const Weather w : {Weather::Rain, Weather::None}) {
		BattleState s = holding(1, kPoisoned);
		s.battlers[1].item = 0;
		s.battlers[1].ability = raw(Ability::Hydration);
		s.weather = w;
		s.weatherLeft = w == Weather::None ? std::uint8_t{0} : std::uint8_t{4};
		const auto t = step(s, {.enemySlot = 0}, d);
		const bool rain = w == Weather::Rain;
		PT_CHECK(t && s.battlers[1].status == (rain ? 0 : kPoisoned) && s.battlers[1].hp == (rain ? 200 : 175));
		PT_CHECK(t && t->ends.back().kind == (rain ? End::Cured : End::Poison));
	}
}

}  // namespace

void cures() {
	berries();
	eatenInTurn();
	shedSkin();
	hydration();
}
