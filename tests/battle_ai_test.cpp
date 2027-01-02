// The enemy's choices (docs/re/battle.md, The enemy's choice): the scores, the trainer's switch-out test and its next
// Pokémon, with the ROM's data when PT_ROM is set.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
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

// The trainer's bag items (docs/re/battle.md, The trainer's items), with synthetic party-use bytes: a Potion
// heals 20, a Full Restore all and every status, a Burn Heal cures a burn, an X Attack raises Attack by one.
void trainerItems() {
	constexpr std::uint16_t kPotion = 17, kBurnHeal = 19, kFullRestore = 23, kFullHeal = 27, kXAttack = 57, kGuardSpec = 55;
	Data d = data();
	d.partyUse.resize(468);
	d.partyUse[kPotion][5] = 0x04;
	d.partyUse[kPotion][13] = 20;
	d.partyUse[kFullRestore][0] = d.partyUse[kFullHeal][0] = 0x3F;
	d.partyUse[kFullRestore][5] = 0x04;
	d.partyUse[kFullRestore][13] = 255;
	d.partyUse[kBurnHeal][0] = 0x04;
	d.partyUse[kXAttack][1] = 0x10;
	d.partyUse[kXAttack][15] = d.partyUse[kXAttack][16] = 1;
	d.partyUse[kGuardSpec][0] = 0x80;
	const auto trainerWith = [](std::array<std::uint16_t, 4> items, std::uint16_t hp) {
		BattleState s = wild(1);
		s.kind = Kind::Trainer;
		s.battlers[1].maxHp = 200;
		s.battlers[1].hp = hp;
		s.trainerItems = items;
		s.trainerItemCount = 1;
		s.turns = 3;  // not the battler's first turn out
		return s;
	};
	// No draws, and two Potions alike both spent on one heal.
	BattleState s = trainerWith({kPotion, kPotion, 0, 0}, 170);
	const std::uint32_t seed = s.rng.state;
	auto used = trainerItem(s, d);
	PT_CHECK(used && *used == kPotion && s.trainerItems == (std::array<std::uint16_t, 4>{}) && s.rng.state == seed);
	const auto uses = [&](std::uint16_t item) { return trainerItem(s, d).value_or(std::uint16_t{0xFFFF}).value_or(0) == item; };
	// A Potion waits until more than 20 HP are missing.
	s = trainerWith({kPotion, 0, 0, 0}, 180);
	used = trainerItem(s, d);
	PT_CHECK(used && !*used && s.trainerItems[0] == kPotion);
	// The Full Restore only below a quarter.
	s = trainerWith({kFullRestore, 0, 0, 0}, 50);
	PT_CHECK(uses(0));
	s = trainerWith({kFullRestore, 0, 0, 0}, 49);
	s.battlers[1].status = kBurned;
	PT_CHECK(uses(kFullRestore));
	PT_CHECK(useItem(s.battlers[1], kFullRestore, d) && s.battlers[1].hp == 200 && s.battlers[1].status == 0);
	// A cure only for its status.
	s = trainerWith({kBurnHeal, 0, 0, 0}, 200);
	PT_CHECK(uses(0));
	s.battlers[1].status = kBurned;
	PT_CHECK(uses(kBurnHeal));
	// A Full Heal for sleep alone, the first of what it cures.
	for (const std::uint32_t status : {kSleepTurns, kPoisoned, kBurned, kParalysed}) {
		s = trainerWith({kFullHeal, 0, 0, 0}, 200);
		s.battlers[1].status = status;
		PT_CHECK(uses(status == kSleepTurns ? kFullHeal : std::uint16_t{0}));
	}
	// Slot 2 waits until the living are at most the items at the start - 1: with three, after one faint.
	s = trainerWith({0, 0, kPotion, 0}, 100);
	s.trainerItemCount = 3;
	s.reserves = 2;
	s.reserve[0].hp = s.reserve[1].hp = 10;
	PT_CHECK(uses(0));
	s.reserve[1].hp = 0;
	PT_CHECK(uses(kPotion));
	// Beside another trainer battler 3 has its own bag, count and party, and battler 1's stay as they are.
	s = trainerWith({kPotion, 0, 0, 0}, 100);
	s.battlers[3] = s.battlers[1];
	s.secondItems = {0, kPotion, 0, 0};
	s.secondItemCount = 1;
	s.secondReserves = 1;
	s.secondReserve[0].hp = 10;
	used = trainerItem(s, d, 3);
	PT_CHECK(used && !*used && s.secondItems[1] == kPotion);  // slot 1 waits for the last standing
	s.secondReserve[0].hp = 0;
	used = trainerItem(s, d, 3);
	PT_CHECK(used && *used == kPotion && s.secondItems[1] == 0 && s.trainerItems[0] == kPotion);
	// An X Attack on the battler's first turn out alone; Guard Spec. is refused.
	s = trainerWith({kXAttack, 0, 0, 0}, 200);
	PT_CHECK(uses(0));
	s.arrived[1] = s.turns;
	PT_CHECK(uses(kXAttack));
	s.battlers[1].friendship = 100;
	PT_CHECK(useItem(s.battlers[1], kXAttack, d) && s.battlers[1].stages[Attack] == kNeutralStage + 1 &&
	         s.battlers[1].friendship == 101);
	s.battlers[1].friendship = 200;  // the last band's step is 0
	PT_CHECK(useItem(s.battlers[1], kXAttack, d) && s.battlers[1].friendship == 200);
	s = trainerWith({kGuardSpec, 0, 0, 0}, 200);
	s.arrived[1] = s.turns;
	PT_CHECK(!trainerItem(s, d) && !trainerItemPlayed(kGuardSpec, d) && trainerItemPlayed(kXAttack, d));
}

void choices() {
	const Data d = data();
	// Wild: one draw, the value mod the usable moves, in slot order.
	for (std::uint32_t seed : {1u, 0x12345678u, 0xF2A74DE4u}) {
		BattleState s = wild(seed);
		s.battlers[1].moves = {33, 45, 10, 43};
		s.battlers[1].pp = {30, 0, 30, 0};
		Lcg r{seed};
		const std::uint8_t want = (r.next() % 2) * 2;
		auto got = chooseEnemy(s, d);
		PT_CHECK(got && *got == want && s.rng.state == r.state);
	}
	// Trainer, flags 0x23 (0, 1, 5), moves 10, 43, 33, 45: four setup draws, a chance draw for 43 then 45 (low byte
	// >= 100 adds 2), and the tie-break among the top scores.
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		BattleState s = wild(seed * 0x9E3779B9u);
		s.kind = Kind::Trainer;
		s.aiFlags = 0x23;
		s.battlers[1].moves = {10, 43, 33, 45};
		s.battlers[1].pp = {30, 30, 30, 30};
		Lcg r{s.rng.state};
		for (int i = 0; i < 4; ++i)
			r.next();
		int score[4] = {100, 100, 100, 100};
		score[1] += (r.next() & 0xFF) >= 100 ? 2 : 0;
		score[3] += (r.next() & 0xFF) >= 100 ? 2 : 0;
		const int top = std::max(std::max(score[0], score[1]), std::max(score[2], score[3]));
		std::vector<std::uint8_t> tied;
		for (std::uint8_t i = 0; i < 4; ++i)
			if (score[i] == top)
				tied.push_back(i);
		const std::uint8_t want = tied[r.next() % tied.size()];
		auto got = chooseEnemy(s, d);
		PT_CHECK(got && *got == want && s.rng.state == r.state);
	}
	// Flag 0 with Roar beside Tackle (battle-moves.md, Roar and Whirlwind): -10 at a player with no member to
	// come in, so always Tackle; no term with one, so the tie-break picks either.
	{
		Data roaring = d;
		constexpr std::uint16_t kRoarMove = 46;
		constexpr std::int8_t kRoarPriority = -6;
		roaring.moves[kRoarMove] = mv(Effect::Roar, 2, 0, 0, 100, kRoarPriority);
		std::array<int, 2> picked{};
		for (std::uint8_t reserves : {std::uint8_t{0}, std::uint8_t{1}}) {
			for (std::uint32_t seed = 0; seed < 32; ++seed) {
				BattleState s = wild(seed * 0x9E3779B9u);
				s.kind = Kind::Trainer;
				s.aiFlags = 1;
				s.playerReserves = reserves;
				s.battlers[1].moves = {kRoarMove, 33, 0, 0};
				s.battlers[1].pp = {20, 30, 0, 0};
				auto got = chooseEnemy(s, roaring);
				PT_CHECK(got.has_value());
				if (got && *got == 0)
					picked[reserves] += 1;
			}
		}
		PT_CHECK(picked[0] == 0 && picked[1] > 0);
		// Flag 2 alone: -3 at a player in for 3 turns or fewer, so always Tackle; past 3 turns, two draws for
		// +2 each, so Roar at times (battle-moves.md, Roar and Whirlwind).
		std::array<int, 2> settled{};
		for (std::uint32_t turns : {3u, 4u}) {
			for (std::uint32_t seed = 0; seed < 32; ++seed) {
				BattleState s = wild(seed * 0x9E3779B9u);
				s.kind = Kind::Trainer;
				s.aiFlags = 1u << 2;
				s.playerReserves = 1;
				s.turns = turns;
				s.battlers[1].moves = {kRoarMove, 33, 0, 0};
				s.battlers[1].pp = {20, 30, 0, 0};
				auto got = chooseEnemy(s, roaring);
				PT_CHECK(got.has_value());
				if (got && *got == 0)
					settled[turns - 3] += 1;
			}
		}
		PT_CHECK(settled[0] == 0 && settled[1] > 0);
	}
	// Flag 2's Recover (battle-moves.md, Recover): never chosen faster than the target, as fast or at full HP; slower and at
	// half its HP, a draw for +2 picks it at times.
	{
		Data healing = data();
		constexpr std::uint16_t kSoftBoiled = 135;
		healing.moves[kSoftBoiled] = mv(Effect::Recover, 2, 0, 0, 0);
		healing.moves[kSoftBoiled].target = raw(Target::User);
		std::array<int, 4> healed{};  // faster at half HP, slower at full HP, slower at half HP, as fast at half HP
		for (std::size_t k = 0; k < healed.size(); ++k) {
			for (std::uint32_t seed = 0; seed < 32; ++seed) {
				BattleState s = wild(seed * 0x9E3779B9u);
				s.kind = Kind::Trainer;
				s.aiFlags = 1u << 2;
				s.battlers[1].moves = {kSoftBoiled, 33, 0, 0};
				s.battlers[1].pp = {10, 35, 0, 0};
				s.battlers[1].maxHp = 100;
				s.battlers[1].hp = k == 1 ? 100 : 50;
				s.battlers[1].speed = k == 0 ? 200 : k == 3 ? 100 : 1;
				s.battlers[0].speed = 100;
				auto got = chooseEnemy(s, healing);
				PT_CHECK(got.has_value());
				if (got && *got == 0)
					healed[k] += 1;
			}
		}
		PT_CHECK(healed[0] == 0 && healed[1] == 0 && healed[2] > 0 && healed[3] == 0);
	}
	// Flag 0 against a species of two abilities: two guesses for Tackle, three for Growl, one for Growl at the lowest
	// Attack stage, then the tie-break (battle.md, The AI's ability guess).
	struct Guess {
		std::array<std::uint16_t, 4> moves;
		std::uint8_t attack;  // the target's Attack stage
		int guesses;
	};
	for (const Guess &c : {Guess{{33, 0, 0, 0}, 6, 2}, Guess{{45, 0, 0, 0}, 6, 3}, Guess{{45, 0, 0, 0}, 0, 1}}) {
		for (std::uint16_t species : {std::uint16_t{0}, std::uint16_t{3}}) {
			BattleState g = wild(0x600DF00Du);
			g.kind = Kind::Trainer;
			g.aiFlags = 1;
			g.battlers[0].species = species;
			g.battlers[0].stages[Attack] = c.attack;
			g.battlers[1].moves = c.moves;
			g.battlers[1].pp = {30, 0, 0, 0};
			auto got = chooseEnemy(g, d);
			PT_CHECK(got && *got == 0 && g.rng.state == after(0x600DF00Du, 4 + (species == 3 ? c.guesses : 0) + 1));
		}
	}
	// Flag 0 scores Focus Energy useless when its user is focused, and Fake Out after its user's first turn.
	Data more = d;
	more.moves[130] = mv(Effect::FocusEnergy, 2, 0, 0, 0);
	more.moves[130].target = raw(Target::User);
	more.moves[132] = mv(Effect::FakeOut, 0, 40, 0, 100, 1);
	for (std::uint32_t seed = 0; seed < 16; ++seed) {
		BattleState f = wild(seed * 0x9E3779B9u);
		f.kind = Kind::Trainer;
		f.aiFlags = 1;
		f.battlers[1].moves = {130, 33, 0, 0};
		f.battlers[1].pp = {30, 30, 0, 0};
		f.battlers[1].condition = kFocused;
		auto got = chooseEnemy(f, more);
		PT_CHECK(got && *got == 1);
		f.battlers[1].moves = {132, 33, 0, 0};
		f.battlers[1].condition = 0;
		f.turns = 1;
		got = chooseEnemy(f, more);
		PT_CHECK(got && *got == 1);
	}
	// Flag 0 scores Mud Sport useless when its user carries the mark.
	more.moves[133] = mv(Effect::MudSport, 2, 0, 4, 0);
	more.moves[133].target = raw(Target::Field);
	for (std::uint32_t seed = 0; seed < 16; ++seed) {
		BattleState m = wild(seed * 0x9E3779B9u);
		m.kind = Kind::Trainer;
		m.aiFlags = 1;
		m.battlers[1].moves = {133, 33, 0, 0};
		m.battlers[1].pp = {15, 30, 0, 0};
		m.battlers[1].moveEffects = kMudSport;
		auto got = chooseEnemy(m, more);
		PT_CHECK(got && *got == 1);
	}
	BattleState leer = wild(1);  // Leer's guess has Clear Body's load, Calm Mind's only the common ones
	leer.kind = Kind::Trainer;
	leer.aiFlags = 1;
	leer.battlers[0].species = 3;
	leer.battlers[1].moves = {43, 0, 0, 0};
	leer.battlers[1].pp = {30, 0, 0, 0};
	BattleState calm = leer;
	PT_CHECK(chooseEnemy(leer, d).has_value());
	calm.battlers[1].moves = {112, 0, 0, 0};
	PT_CHECK(chooseEnemy(calm, d).has_value());
	// Flag 0 at the lowest stage, flag 9, and flags not measured.
	BattleState s = wild(7);
	s.kind = Kind::Trainer;
	s.aiFlags = 1;
	s.battlers[1].moves = {10, 43, 33, 45};
	s.battlers[1].pp = {30, 30, 30, 30};
	s.battlers[0].stages[Defence] = 0;
	for (int i = 0; i < 20; ++i) {
		auto got = chooseEnemy(s, d);
		PT_CHECK(got && *got != 1);
	}
	s.aiFlags = 1u << 11;
	PT_CHECK(!chooseEnemy(s, d));
	s.aiFlags = 1u << 29;
	PT_CHECK(!chooseEnemy(s, d));
	s.aiFlags = 0;
	s.battlers[1].moves[2] = 52;  // an effect the AI is not measured with
	PT_CHECK(!chooseEnemy(s, d));
	// Take Down (recoil) scores as plain damage under flags 0, 1 and 2 (battle-moves.md, Recoil).
	constexpr std::uint16_t kTakeDown = 36;
	Data recoil = d;
	recoil.moves[kTakeDown] = mv(48, 0, 90, 0, 85);
	s.aiFlags = 0x7;
	s.battlers[1].moves = {kTakeDown, 33, 0, 0};
	s.battlers[1].pp = {20, 35, 0, 0};
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	// Swift under flag 2 (battle-moves.md, Swift).
	constexpr std::uint16_t kSwift = 129;
	recoil.moves[kSwift] = mv(Effect::NeverMiss, 0, 60, 0, 0);
	s.battlers[1].moves[0] = kSwift;
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	// Hyper Beam under flag 2 (battle-moves.md, Recharge): at equal speeds a draw and the AI's own side first.
	constexpr std::uint16_t kHyperBeam = 63;
	recoil.moves[kHyperBeam] = mv(Effect::Recharge, 0, 150, 0, 90);
	s.battlers[1].moves[0] = kHyperBeam;
	s.battlers[0].speed = 50;
	s.battlers[1].speed = 80;
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	s.battlers[1].speed = 50;
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	// Confuse Ray under flag 2 (battle-moves.md, Swagger).
	constexpr std::uint16_t kConfuseRay = 109;
	recoil.moves[kConfuseRay] = mv(Effect::Confuse, 2, 0, 0, 100);
	s.battlers[1].moves[0] = kConfuseRay;
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	// Close Combat and Pursuit under flag 2 (battle-moves.md, Close Combat; Pursuit).
	constexpr std::uint16_t kCloseCombat = 370, kPursuit = 228;
	recoil.moves[kCloseCombat] = mv(Effect::LowerOwnDefences, 0, 120, 1, 100);
	recoil.moves[kPursuit] = mv(Effect::Pursuit, 1, 40, 17, 100);
	s.battlers[1].moves = {kCloseCombat, kPursuit, 33, 0};
	s.battlers[1].pp = {5, 20, 35, 0};
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	// Toxic under flag 2 (battle-moves.md, Toxic).
	constexpr std::uint16_t kToxic = 92;
	recoil.moves[kToxic] = mv(Effect::Toxic, 2, 0, 3, 90);
	s.battlers[1].moves = {kToxic, 33, 0, 0};
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	// Fake Out and Safeguard under flag 2 (battle-moves.md, Flag 2's simple blocks).
	constexpr std::uint16_t kFakeOut = 252, kSafeguard = 219;
	recoil.moves[kFakeOut] = mv(Effect::FakeOut, 0, 40, 0, 100, 3);
	recoil.moves[kSafeguard] = mv(Effect::Safeguard, 2, 0, 0, 0);
	s.battlers[1].moves = {kFakeOut, kSafeguard, 33, 0};
	s.battlers[1].pp = {10, 25, 35, 0};
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	// Growth, Harden, Agility and Swords Dance under flag 2 (battle-moves-2.md, Flag 2's raises); Tail Glow stays
	// refused.
	constexpr std::uint16_t kGrowth = 74, kHarden = 106, kAgility = 97, kSwordsDance = 14, kTailGlow = 294;
	recoil.moves[kGrowth] = mv(Effect::RaiseSpAttack, 2, 0, 0, 0);
	recoil.moves[kHarden] = mv(Effect::RaiseDefence, 2, 0, 0, 0);
	recoil.moves[kAgility] = mv(Effect::SharplyRaiseSpeed, 2, 0, 0, 0);
	recoil.moves[kSwordsDance] = mv(Effect::SharplyRaiseAttack, 2, 0, 0, 0);
	recoil.moves[kTailGlow] = mv(Effect::SharplyRaiseSpAttack, 2, 0, 0, 0);
	for (const std::uint16_t raise : {kGrowth, kHarden, kAgility, kSwordsDance}) {
		s.battlers[1].moves = {raise, 33, 0, 0};
		PT_CHECK(chooseEnemy(s, recoil).has_value());
	}
	s.battlers[1].moves = {kTailGlow, 33, 0, 0};
	PT_CHECK(!chooseEnemy(s, recoil).has_value());
	// Payback under flag 2 (battle-moves.md, Payback), at equal speeds too.
	constexpr std::uint16_t kPayback = 371;
	recoil.moves[kPayback] = mv(Effect::Payback, 0, 50, 0, 100);
	s.battlers[1].moves = {kPayback, 33, 0, 0};
	const auto speed = s.battlers[1].speed;
	s.battlers[1].speed = static_cast<std::uint16_t>(s.battlers[0].speed + 1);
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	s.battlers[1].speed = s.battlers[0].speed;
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	for (const Effect e : {Effect::WringOut, Effect::Memento, Effect::SpAttackFall, Effect::Dig, Effect::Bounce, Effect::MetalBurst, Effect::HarshlyLowerSpeed}) {
		recoil.moves[kPayback].effect = raw(e);  // the order test at equal speeds
		PT_CHECK(chooseEnemy(s, recoil).has_value());
	}
	s.battlers[1].speed = speed;
	// Revenge under flag 2 (battle-moves.md, Revenge and Avalanche).
	constexpr std::uint16_t kRevenge = 279;
	recoil.moves[kRevenge] = mv(Effect::Revenge, 0, 60, 0, 100, -4);
	s.battlers[1].moves = {kRevenge, 33, 0, 0};
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	// Protect under flag 2 (battle-moves.md, Protect and Detect, The trainer's AI), at a target knowing Feint; the
	// AI's decision adds the target's last move to its seen moves once (battle.md, The AI's seen moves).
	constexpr std::uint16_t kProtect = 182, kFeint = 364;
	recoil.moves[kProtect] = mv(Effect::Protect, 2, 0, 0, 0, 4);
	recoil.moves[kFeint] = mv(Effect::Feint, 0, 30, 0, 100, 2);
	s.battlers[1].moves = {kProtect, 33, 0, 0};
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	const auto before = s.battlers[0].moves;
	s.battlers[0].moves = {33, kFeint, 0, 0};
	s.used[0] = kFeint;
	PT_CHECK(chooseEnemy(s, recoil).has_value() && s.seen[0][0] == kFeint && s.seen[0][1] == 0);
	PT_CHECK(chooseEnemy(s, recoil).has_value() && s.seen[0][1] == 0);
	s.battlers[0].moves = before;
	s.used[0] = 0;
	s.seen[0] = {};
	// Growl under flag 2 at a target that knows a special move (battle.md, The last move's class).
	constexpr std::uint16_t kGrowl = 45, kEmber = 52;
	recoil.moves[kGrowl] = mv(Effect::LowerAttack, 2, 0, 0, 100);
	recoil.moves[kEmber] = mv(Effect::PlainDamage, 1, 40, 0, 100);
	const auto targetMoves = s.battlers[0].moves;
	s.battlers[0].moves = {kEmber, 33, 0, 0};
	s.battlers[1].moves = {kGrowl, 33, 0, 0};
	PT_CHECK(chooseEnemy(s, recoil).has_value());
	s.battlers[0].moves = targetMoves;
}

// The trainer's switch-out test before its choice (battle.md, The trainer's switch-out test): with a reserve and a
// super-effective move, a draw % 3 and then a draw % 10 per such move until one is not 0; it ends in a stay.
void switchOut() {
	const Data d = data();
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		BattleState s = wild(seed * 0x9E3779B9u);
		s.kind = Kind::Trainer;
		s.battlers[0].types = {6, 6};  // Normal is super effective
		s.battlers[1].moves = {10, 43, 33, 45};
		s.battlers[1].pp = {30, 30, 30, 30};
		BattleState with = s;
		with.reserves = 1;
		with.reserve[0].ability = 66;
		with.reserve[0].hp = 10;
		Lcg r{s.rng.state};
		r.next();
		for (int m = 0; m < 4 && r.next() % 10 == 0; ++m) {
		}
		s.rng = r;
		auto want = chooseEnemy(s, d);
		auto got = chooseEnemy(with, d);
		PT_CHECK(want && got && *got == *want && with.rng.state == s.rng.state);
	}
	// No super-effective move: no draw.
	BattleState s = wild(5);
	s.kind = Kind::Trainer;
	s.battlers[1].moves = {10, 43, 33, 45};
	s.battlers[1].pp = {30, 30, 30, 30};
	BattleState none = s;
	none.reserves = 2;
	PT_CHECK(chooseEnemy(s, d) && chooseEnemy(none, d) && none.rng.state == s.rng.state);
	PT_CHECK(load(save(none)) == none);

	// Test h: the player's last move (Normal) has no effect on a reserve of type 7 whose Normal move is super
	// effective against type 6: a draw % 2, 0 switches (refused, not played); else the resist pass draws nothing.
	Data h = d;
	h.moves[60] = mv(0, 0, 40, 1, 100);  // a plain move of a type with no chart row
	BattleState base = wild(9);
	base.kind = Kind::Trainer;
	base.battlers[0].types = {6, 6};
	base.battlers[1].moves = {60, 0, 0, 0};
	base.battlers[1].pp = {30, 0, 0, 0};
	base.reserves = 1;
	base.reserve[0].ability = 1;
	base.reserve[0].types = {7, 7};
	base.reserve[0].moves = {10, 0, 0, 0};
	base.lastMove = 10;
	std::size_t switched = 0, stayed = 0;
	for (std::uint32_t seed = 0; seed < 32; ++seed) {
		BattleState t = base;
		t.rng = Lcg{seed * 0x9E3779B9u};
		Lcg r = t.rng;
		const bool goes = r.next() % 2 == 0;
		BattleState plain = t;
		plain.reserves = 0;
		plain.rng = r;
		auto got = chooseEnemy(t, h);
		auto want = chooseEnemy(plain, h);
		if (goes) {
			PT_CHECK(!got);
			++switched;
		} else {
			PT_CHECK(got && want && *got == *want && t.rng.state == plain.rng.state);
			++stayed;
		}
	}
	PT_CHECK(switched > 0 && stayed > 0);
	// step plays the switch: the reserve comes in, the one out takes its place, and the player's move follows.
	for (std::uint32_t seed = 0; seed < 8; ++seed) {
		BattleState t = base;
		t.rng = Lcg{seed * 0x9E3779B9u};
		t.reserve[0].species = 7;
		t.reserve[0].hp = t.reserve[0].maxHp = 30;
		t.reserve[0].speed = 3;
		t.reserve[0].defence = t.reserve[0].spDefence = 10;
		t.reserveMember[0] = 1;
		t.battlers[0].speed = 5;
		const Battler out = t.battlers[1];
		Lcg r = t.rng;
		if (r.next() % 2 != 0)
			continue;
		auto turn = step(t, {.player = {Choice{.slot = 0}}}, h);
		PT_CHECK(turn && turn->enemySwitched == 1 && t.battlers[1].species == 7 && t.enemyMember == 1);
		PT_CHECK(t.reserves == 1 && t.reserve[0].species == out.species && t.reserveMember[0] == 0 && t.lastMove != 0);
		PT_CHECK(turn && turn->actions.size() == 1 && turn->actions[0].battler == 0);
	}
	// No draw: with no last move, or test g with stages raised by 4.
	for (const auto change : {+[](BattleState &x) { x.lastMove = 0; },
	                          +[](BattleState &x) { x.battlers[1].stages[Attack] = 8, x.battlers[1].stages[Speed] = 8; }}) {
		BattleState t = base;
		change(t);
		BattleState plain = t;
		plain.reserves = 0;
		PT_CHECK(chooseEnemy(t, h) && chooseEnemy(plain, h) && t.rng.state == plain.rng.state);
	}
	// A Ground last move has no effect on a reserve with Levitate, so test h draws for it; with another
	// ability the chart's neutral row draws nothing (battle.md, The trainer's switch-out test).
	h.moves[61] = mv(0, 0, 40, raw(Type::Ground), 100);
	BattleState ground = base;
	ground.lastMove = 61;
	std::size_t lifted = 0;
	for (std::uint32_t seed = 0; seed < 16; ++seed) {
		BattleState t = ground;
		t.rng = Lcg{seed * 0x9E3779B9u};
		BattleState plain = t;
		plain.reserves = 0;
		PT_CHECK(chooseEnemy(t, h) && chooseEnemy(plain, h) && t.rng.state == plain.rng.state);
		t = ground;
		t.rng = Lcg{seed * 0x9E3779B9u};
		t.reserve[0].ability = raw(Ability::Levitate);
		Lcg r = t.rng;
		const bool goes = r.next() % 2 == 0;
		plain = t;
		plain.reserves = 0;
		plain.rng = r;
		auto got = chooseEnemy(t, h);
		auto want = chooseEnemy(plain, h);
		PT_CHECK(goes ? !got : (got && want && *got == *want && t.rng.state == plain.rng.state));
		lifted += goes;
	}
	PT_CHECK(lifted > 0);
	// Refused: the last move unknown after a switch, the player's Shadow Tag.
	BattleState unknown = base;
	unknown.lastMoveUnknown = true;
	PT_CHECK(!chooseEnemy(unknown, h));
	BattleState trapped = none;
	trapped.battlers[0].ability = 23;
	PT_CHECK(!chooseEnemy(trapped, d));
}

// The trainer's next Pokémon (battle.md, The trainer's next Pokémon), with types numbered as the ROM's: 0 normal,
// 10 fire, 11 water, 12 grass.
void nextMembers() {
	Data d = data();
	d.types.rows.insert(d.types.rows.end(), {{10, 12, 20}, {12, 12, 5}, {11, 12, 5}, {12, 11, 20}, {10, 11, 5}, {10, 6, 20}});
	d.moves[111] = mv(0, 2, 0, 10, 100);  // a fire status move
	const auto member = [](std::uint8_t type, std::uint16_t move, std::uint16_t hp = 20) {
		Battler b;
		b.types = {type, type};
		b.moves = {move, 0, 0, 0};
		b.level = 50;
		b.attack = b.spAttack = b.defence = b.spDefence = 20;
		b.hp = b.maxHp = hp;
		return b;
	};
	Battler grass;
	grass.types = {12, 12};
	grass.defence = grass.spDefence = 20;
	Battler mixed = grass, weak = grass;
	mixed.types = {12, 11};
	weak.types = {12, 6};
	Battler out = member(0, 10, 0);  // the fainted one, whose stats and types the estimate uses
	using V = std::vector<Battler>;
	// Phase 1: the fire member, scoring 160, has Ember, super effective.
	PT_CHECK(nextMember(V{member(0, 33), member(10, 52)}, out, grass, d) == 1u);
	PT_CHECK(nextMember(V{member(0, 33), member(10, 111)}, out, grass, d) == 1u);  // a status move counts by its type
	// Four times: 320 is kept in a byte and reads 64, below the neutral member's 80.
	PT_CHECK(nextMember(V{member(10, 52), member(0, 52)}, out, weak, d) == 1u);
	// Struck out with no super-effective move: phase 2, the most damage by the fainted one's stats, the earlier on a tie.
	PT_CHECK(nextMember(V{member(10, 33), member(0, 10)}, out, grass, d) == 1u);
	PT_CHECK(nextMember(V{member(10, 10), member(0, 10)}, out, grass, d) == 0u);
	// ×2 then ×0.5 is not super effective; damage then picks Scratch, with its same-type bonus, over Ember's 40 × 1.
	PT_CHECK(nextMember(V{member(0, 10), member(10, 52)}, out, mixed, d) == 0u);
	// The estimate is kept in a byte: with Attack 200, Scratch's 178 × 1.5 = 267 wraps to 11, below Tackle's 234.
	Battler strong = out;
	strong.attack = 200;
	PT_CHECK(nextMember(V{member(0, 10), member(0, 33)}, strong, grass, d) == 1u);
	PT_CHECK(nextMember(V{member(0, 10), member(0, 33)}, out, grass, d) == 0u);
	// Fainted members are passed over; with no damaging move, the first that can fight.
	PT_CHECK(nextMember(V{member(10, 52, 0), member(0, 43), member(0, 45)}, out, grass, d) == 1u);
	PT_CHECK(!nextMember(V{member(0, 10, 0)}, out, grass, d));
	PT_CHECK(!nextMember(V{member(0, 500)}, out, grass, d));
}

// With PT_ROM: the cases of tools/harness/battle_next.py, whose answers the game gave (the reserves' types and moves).
void gamesNextMembers() {
	const char *rom = std::getenv("PT_ROM");
	if (rom == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(image.error()));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	struct Case {
		std::vector<std::pair<std::uint16_t, std::array<std::uint16_t, 4>>> reserves;
		std::array<std::uint8_t, 2> opponent;
		std::uint16_t sent;
	};
	const std::array<std::uint8_t, 2> grass{12, 12}, ground{4, 4}, grassWater{12, 11}, fightPoison{1, 3},
		fight{1, 1}, grassBug{12, 6}, iceBug{15, 6};
	const Case cases[] = {
		{{{1, {10, 43}}, {4, {10, 43}}}, grass, 1},   {{{4, {10, 43}}, {1, {10, 43}}}, grass, 4},
		{{{1, {10, 43}}, {4, {52, 43}}}, grass, 4},   {{{4, {52, 43}}, {1, {10, 43}}}, grass, 4},
		{{{1, {52, 43}}, {4, {52, 43}}}, grass, 4},   {{{1, {52, 43}}, {4, {10, 43}}}, grass, 1},
		{{{1, {33}}, {4, {34}}}, grass, 4},           {{{1, {34}}, {4, {33}}}, grass, 1},
		{{{1, {43, 45}}, {4, {39}}}, grass, 1},       {{{1, {10, 43}}, {4, {33}}, {7, {34}}}, grass, 7},
		{{{19, {55}}, {170, {55}}}, ground, 19},      {{{170, {55}}, {19, {55}}}, ground, 170},
		{{{19, {33}}, {4, {241}}}, grass, 4},         {{{19, {34}}, {1, {52}}}, grassWater, 19},
		{{{19, {33}}, {1, {1}}}, grass, 1},           {{{1, {1}}, {19, {33}}}, grass, 1},
		{{{64, {60}}, {19, {64}}}, fightPoison, 19},   {{{19, {64}}, {64, {60}}}, fightPoison, 19},
		{{{64, {60}}, {19, {64}}}, fight, 64},         {{{4, {52}}, {19, {52}}}, grassBug, 19},
		{{{219, {52}}, {19, {52}}}, iceBug, 19},      {{{6, {52}}, {19, {52}}}, iceBug, 6},
		{{{1, {52}}, {219, {52}}}, iceBug, 219},
	};
	std::size_t same = 0;
	for (const Case &c : cases) {
		std::vector<Battler> party;
		for (const auto &[species, moves] : c.reserves) {
			Battler b;
			b.species = species;
			b.types = d->species[species].types;
			b.moves = moves;
			b.hp = b.maxHp = 19;
			party.push_back(b);
		}
		// The fainted Chimchar and the player's Turtwig as the battle's first turn left them: Turtwig's defence one
		// stage down from Leer (battle.md, The trainer's next Pokémon).
		Battler fainted;
		fainted.types = {10, 10};
		fainted.level = 2;
		fainted.attack = 9;
		fainted.spAttack = 10;
		Battler opponent;
		opponent.types = c.opponent;
		opponent.defence = opponent.spDefence = 11;
		opponent.stages[Defence] = 5;
		auto pick = nextMember(party, fainted, opponent, *d);
		const bool ok = pick && party[*pick].species == c.sent;
		same += ok;
		if (!ok) std::printf("battle_ai_test: next: %u expected, %u picked\n", c.sent, pick ? party[*pick].species : 0u);
	}
	PT_CHECK(same == std::size(cases));
	std::printf("battle_ai_test: the trainer's next Pokémon: %zu of %zu as the game picked\n", same, std::size(cases));
	// battle_turns.py's pick-level cases: the Turtwig rose from level 5 (both defences 11) on the first faint, and the
	// game's pick is the one its new stats give; its old stats give the other (battle.md, The trainer's next Pokémon).
	struct Risen {
		std::uint8_t level;
		std::uint16_t attack, spAttack, risenDefences, sent, other;
	};
	constexpr std::uint16_t kRattata = 19, kSquirtle = 7, kTackle = 33, kSwift = 129, kOldDefences = 11;
	const Risen risen[] = {{5, 14, 10, 13, kRattata, kSquirtle}, {5, 16, 11, 13, kSquirtle, kRattata},
	                       {8, 16, 11, 14, kRattata, kSquirtle}, {8, 19, 12, 14, kSquirtle, kRattata}};
	std::size_t risenSame = 0;
	for (const Risen &c : risen) {
		std::vector<Battler> party(2);
		party[0].species = kRattata;
		party[0].moves = {kTackle, 0, 0, 0};
		party[1].species = kSquirtle;
		party[1].moves = {kSwift, 0, 0, 0};
		for (Battler &b : party) {
			b.types = d->species[b.species].types;
			b.hp = b.maxHp = 19;
		}
		Battler fainted;
		fainted.types = {10, 10};
		fainted.level = c.level;
		fainted.attack = c.attack;
		fainted.spAttack = c.spAttack;
		Battler opponent;
		opponent.types = {12, 12};
		opponent.defence = opponent.spDefence = c.risenDefences;
		Battler old = opponent;
		old.defence = old.spDefence = kOldDefences;
		auto pick = nextMember(party, fainted, opponent, *d);
		auto before = nextMember(party, fainted, old, *d);
		const bool ok = pick && before && party[*pick].species == c.sent && party[*before].species == c.other;
		risenSame += ok;
	}
	PT_CHECK(risenSame == std::size(risen));
	std::printf("battle_ai_test: after a level-up: %zu of %zu as the game picked\n", risenSame, std::size(risen));
}

// Flag 2's Gravity (battle-moves.md, Gravity): one draw at a target that floats; none at a grounded one with the AI's
// own HP below 60%; one or two at a grounded one otherwise.
void gravityExpert() {
	Data d = data();
	constexpr std::uint16_t kGravityMove = 356;
	d.moves[kGravityMove] = mv(Effect::Gravity, 2, 0, 0, 0);
	const auto draws = [&](std::uint8_t type, std::uint16_t ownHp, std::uint32_t seed) {
		BattleState s = wild(seed);
		s.kind = Kind::Trainer;
		s.aiFlags = aiFlag::mask(aiFlag::Bit::Expert);
		s.battlers[1].moves = {kGravityMove, 0, 0, 0};
		s.battlers[1].pp = {5, 0, 0, 0};
		s.battlers[1].hp = ownHp;
		s.battlers[0].types = {type, type};
		const std::uint32_t from = s.rng.state;
		PT_CHECK(chooseEnemy(s, d).has_value());
		Lcg r{from};
		int n = 0;
		while (r.state != s.rng.state && n < 32) {
			r.next();
			++n;
		}
		return n;
	};
	for (std::uint32_t seed = 0; seed < 16; ++seed) {
		const int low = draws(raw(Type::Normal), 1, seed);
		PT_CHECK(draws(raw(Type::Flying), 1, seed) == low + 1);
		const int full = draws(raw(Type::Normal), 999, seed);
		PT_CHECK(full == low + 1 || full == low + 2);
	}
}

// Flag 2's Mirror Move (battle-moves.md, Mirror Move): no draw when the target's last move is on its list and the
// target moves first; one when the AI's battler does, and one when the move is not on the list.
void mirrorExpert() {
	Data d = data();
	constexpr std::uint16_t kMirrorMove = 119, kListed = 245, kUnlisted = 33;
	d.moves.resize(std::max<std::size_t>(d.moves.size(), kListed + 1));
	d.moves[kMirrorMove] = mv(Effect::MirrorMove, 2, 0, 1, 0);
	d.moves[kListed] = mv(Effect::PriorityDamage, 0, 80, 0, 100, 1);
	const auto after = [&](std::uint16_t last, std::uint16_t ownSpeed, std::uint32_t seed) {
		BattleState s = wild(seed);
		s.kind = Kind::Trainer;
		s.aiFlags = aiFlag::mask(aiFlag::Bit::Expert);
		s.battlers[1].moves = {kMirrorMove, 0, 0, 0};
		s.battlers[1].pp = {20, 0, 0, 0};
		s.battlers[0].speed = 50;
		s.battlers[1].speed = ownSpeed;
		s.used[0] = last;
		PT_CHECK(chooseEnemy(s, d).has_value());
		return s.rng.state;
	};
	for (std::uint32_t seed = 0; seed < 16; ++seed) {
		Lcg one{after(kListed, 5, seed)};
		one.next();
		PT_CHECK(after(kListed, 200, seed) == one.state);
		PT_CHECK(after(kUnlisted, 5, seed) == one.state);
		PT_CHECK(after(kUnlisted, 200, seed) == one.state);
	}
}

// Psywave's estimate (battle-moves-2.md, Psywave's estimate): beside another damaging move it draws twice for each of
// the two under flag 0.
void psywaveEstimates() {
	Data d = data();
	constexpr std::uint16_t kPsywave = 149, kFixed = 49;
	d.moves[kPsywave] = mv(Effect::Psywave, 1, 1, raw(Type::Psychic), 80);
	d.moves[kFixed] = mv(Effect::SonicBoom, 1, 1, raw(Type::Psychic), 80);
	const auto drawn = [&](std::uint16_t move, Type target, std::uint32_t seed) {
		BattleState s = wild(seed);
		s.kind = Kind::Trainer;
		s.aiFlags = aiFlag::mask(aiFlag::Bit::Basic);
		s.battlers[1].moves = {move, 33, 0, 0};
		s.battlers[1].pp = {15, 35, 0, 0};
		s.battlers[0].types = {raw(target), raw(target)};
		PT_CHECK(chooseEnemy(s, d).has_value());
		return s.rng.state;
	};
	for (std::uint32_t seed = 0; seed < 8; ++seed) {
		PT_CHECK(drawn(kPsywave, Type::Normal, seed) == after(drawn(kFixed, Type::Normal, seed), 4));
	}
}

// Flag 2's Heal Bell (battle-moves.md, Heal Bell): never the choice beside Tackle with no status to cure.
void healBellExpert() {
	Data d = data();
	constexpr std::uint16_t kHealBell = 215;
	d.moves[kHealBell] = mv(Effect::HealBell, 2, 0, 0, 0);
	const auto chosen = [&](std::uint32_t status) {
		int n = 0;
		for (std::uint32_t seed = 0; seed < 32; ++seed) {
			BattleState s = wild(seed * 0x10001);
			s.kind = Kind::Trainer;
			s.aiFlags = aiFlag::mask(aiFlag::Bit::Expert);
			s.battlers[1].moves = {kHealBell, 33, 0, 0};
			s.battlers[1].pp = {5, 35, 0, 0};
			s.battlers[1].status = status;
			const auto slot = chooseEnemy(s, d);
			PT_CHECK(slot.has_value());
			n += slot && *slot == 0;
		}
		return n;
	};
	constexpr std::uint32_t kPoisoned = 8;
	PT_CHECK(chosen(0) == 0);
	PT_CHECK(chosen(kPoisoned) > 0);
}

}  // namespace

int main() {
	trainerItems();
	nextMembers();
	switchOut();
	gamesNextMembers();
	choices();
	gravityExpert();
	mirrorExpert();
	psywaveEstimates();
	healBellExpert();
	return test::finish("battle_ai_test");
}
