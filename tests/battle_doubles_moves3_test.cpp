// Double battle moves, third part: Endure to Earthquake (docs/re/battle-doubles.md; battle-moves.md).

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "record_format.h"
#include "battle_doubles.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle.h"
#include "sim/battle/ai_internal.h"

using namespace pt;
using namespace pt::sim::battle;
using formats::move::Move;

// Endure (battle-moves.md, Endure): taken first, it leaves the user 1 HP through a hit that would knock it
// out.
void endure() {
	Data d = data();
	constexpr std::uint16_t kEndureMove = 80;  // not the ROM's number
	d.moves[kEndureMove] = mv(raw(Effect::Endure), raw(MoveKind::Status), 0, raw(Target::User), 3);
	BattleState s = four(20, 10, 19, 9, 0xE7D0);
	s.battlers[0].moves = {kEndureMove, 0, 0, 0};
	s.battlers[0].pp = {10, 0, 0, 0};
	s.battlers[0].hp = 1;
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].moves = s.battlers[3].moves = {33, 0, 0, 0};
	PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
	PT_CHECK(s.battlers[0].hp == 1);
}

// Leech Seed (battle-moves.md, Leech Seed): the mark and the seeder's battler on the target, an eighth of its
// maximum HP to the seeder at the turn's end, and a failure at a Grass target.
void leechSeed() {
	Data d = data();
	constexpr std::uint16_t kSeedMove = 79;  // not the ROM's number
	d.moves[kSeedMove] = mv(raw(Effect::LeechSeed), raw(MoveKind::Status), 0, raw(Target::Chosen));
	const auto run = [&](std::uint8_t type) {
		BattleState s = four(20, 10, 19, 9, 0x5EED);
		s.battlers[2].moves = {kSeedMove, 0, 0, 0};
		s.battlers[2].pp = {10, 0, 0, 0};
		s.battlers[2].hp = 50;
		s.battlers[0].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
		s.battlers[1].types = {type, type};
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		return t ? s : BattleState{};
	};
	const BattleState seeded = run(raw(Type::Normal)), grass = run(raw(Type::Grass));
	const Battler &foe = seeded.battlers[1];
	PT_CHECK(seeded.count == 4 && foe.moveEffects == (kSeeded | 2));
	PT_CHECK(foe.hp == foe.maxHp - foe.maxHp / kSeedShare && seeded.battlers[2].hp == 50 + foe.maxHp / kSeedShare);
	PT_CHECK(grass.count == 4 && grass.battlers[1].moveEffects == 0);
}

// Copycat (battle-moves.md, Copycat): it fails before any move is used, and later plays the last one used, by
// any battler.
void copycat() {
	Data d = data();
	constexpr std::uint16_t kCopycatMove = 78;  // not the ROM's number
	d.moves[kCopycatMove] = mv(raw(Effect::Copycat), raw(MoveKind::Status), 0, raw(Target::Varies));
	d.moves[kCopycatMove].accuracy = 0;
	BattleState s = four(1, 10, 19, 9, 0xC0CA);  // the slowest: the Growls come first
	s.battlers[0].moves = {kCopycatMove, 0, 0, 0};
	s.battlers[0].pp = {20, 0, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
	auto first = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(first.has_value());
	const bool copied = first && std::ranges::any_of(first->actions, [](const Action &a) {
		return a.battler == 0 && a.move == 45;
	});
	PT_CHECK(copied && s.battleLast != 0);
	BattleState fresh = s;  // the fastest, before any move this battle: it fails
	fresh.battleLast = 0;
	fresh.battlers[0].speed = 60;
	auto failed = step(fresh, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(failed && !failed->actions.empty() && failed->actions.front().battler == 0 &&
	         !failed->actions.front().hit);
}

// Assist (battle-moves-2.md, Assist): one draw picks a move of the partner's, which plays as if chosen; with
// none to pick it fails with no draw; a member in reserve lends its moves too, and so does one that fell; a party with a
// member the battle does not know is refused.
void assist() {
	Data d = data();
	constexpr std::uint16_t kAssistMove = 75;  // not the ROM's number
	d.moves[kAssistMove] = mv(raw(Effect::Assist), raw(MoveKind::Status), 0, raw(Target::Varies));
	d.moves[kAssistMove].accuracy = 0;
	d.uncallable = {kAssistMove};
	BattleState s = four(60, 10, 19, 9, 0xA551);  // the fastest: Assist comes first
	s.battlers[0].moves = {kAssistMove, 0, 0, 0};
	s.battlers[0].pp = {20, 0, 0, 0};
	s.battlers[2].moves = {45, kAssistMove, 0, 0};
	s.battlers[2].pp = {40, 20, 0, 0};
	s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
	BattleState barred = s;
	auto called = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(called && !called->actions.empty() && called->actions.front().battler == 0 &&
	         called->actions.front().move == 45);
	barred.battlers[2].moves = {kAssistMove, 0, 0, 0};
	barred.battlers[2].pp = {20, 0, 0, 0};
	BattleState reserve = barred;
	auto failed = step(barred, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(failed && !failed->actions.empty() && failed->actions.front().battler == 0 &&
	         !failed->actions.front().hit);
	reserve.playerReserves = 1;
	reserve.playerParty = 3;
	reserve.playerBench[0] = reserve.battlers[0];
	reserve.playerBench[0].moves = {45, 0, 0, 0};
	reserve.playerBenchMember[0] = 2;
	BattleState fallen = reserve;
	auto lent = step(reserve, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(lent && !lent->actions.empty() && lent->actions.front().move == 45);
	fallen.playerParty = 4;
	BattleState unknown = fallen;
	PT_CHECK(!step(unknown, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
	fallen.playerBench[0].moves = {kAssistMove, 0, 0, 0};
	fallen.fallen[0][3] = {45, 0, 0, 0};
	const auto kept = load(save(fallen));
	PT_CHECK(kept && kept->fallen == fallen.fallen);
	lent = step(fallen, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(lent && !lent->actions.empty() && lent->actions.front().move == 45);
}

// Mirror Move (battle-moves.md, Mirror Move): with no move aimed at the user it fails; after a foe's move
// with the mirror flag, aimed at it, it plays that move; one without the flag leaves it as it was.
void mirrorMove() {
	Data d = data();
	constexpr std::uint16_t kMirrorMove = 74, kPlainMove = 73;  // not the ROM's numbers
	constexpr std::uint8_t kMirrorFlag = 0x10;
	d.moves[kMirrorMove] = mv(raw(Effect::MirrorMove), raw(MoveKind::Status), 0, raw(Target::Varies));
	d.moves[kMirrorMove].accuracy = 0;
	d.moves[kPlainMove] = d.moves[45];
	d.moves[45].flags |= kMirrorFlag;
	d.moves[kPlainMove].flags = 0;
	BattleState s = four(60, 10, 19, 9, 0x3171);  // the fastest: Mirror Move comes first
	s.battlers[0].moves = {kMirrorMove, 0, 0, 0};
	s.battlers[0].pp = {20, 0, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].moves = {45, 0, 0, 0};
	s.battlers[3].moves = {kPlainMove, 0, 0, 0};
	auto first = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(first && !first->actions.empty() && first->actions.front().battler == 0 &&
	         !first->actions.front().hit);
	PT_CHECK(s.mirrored[0] == 45);
	auto second = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(second && !second->actions.empty() && second->actions.front().battler == 0 &&
	         second->actions.front().move == 45 && second->actions.front().calledBy == kMirrorMove);
	BattleState arrived = s;
	arrived.arrived[0] = 1;
	PT_CHECK(!step(arrived, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
}

// Stockpile, Spit Up and Swallow (battle.md): three counts with their stages, a fourth fails; Swallow at a count of
// 2 heals half the maximum HP and takes the count and its stages away.
void stockpile() {
	Data d = data();
	constexpr std::uint16_t kPileMove = 77, kSwallowMove = 76;  // not the ROM's numbers
	d.moves[kPileMove] = mv(raw(Effect::Stockpile), raw(MoveKind::Status), 0, raw(Target::User));
	d.moves[kSwallowMove] = mv(raw(Effect::Swallow), raw(MoveKind::Status), 0, raw(Target::User));
	BattleState s = four(20, 10, 19, 9, 0x5701);
	s.battlers[0].moves = {kPileMove, kSwallowMove, 0, 0};
	s.battlers[0].pp = {20, 10, 0, 0};
	s.battlers[0].hp = s.battlers[0].maxHp = 200;
	s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
	for (std::uint8_t use = 1; use <= kStockpileMost + 1; ++use) {
		PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
		const auto count = std::min<std::uint8_t>(use, kStockpileMost);
		PT_CHECK(s.stockpile[0] == count && s.battlers[0].stages[Defence] == kNeutralStage + count &&
		         s.battlers[0].stages[SpDefence] == kNeutralStage + count);
	}
	s.stockpile[0] = s.piledDefence[0] = s.piledSpDefence[0] = 2;
	s.battlers[0].stages[Defence] = s.battlers[0].stages[SpDefence] = kNeutralStage + 2;
	s.battlers[0].hp = 10;
	PT_CHECK(step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d).has_value());
	PT_CHECK(s.battlers[0].hp == 110 && s.stockpile[0] == 0 && s.battlers[0].stages[Defence] == kNeutralStage);
}

// Payback (battle-moves.md, Payback): double power at a target that has acted this turn, the plain power at
// one still to act.
void payback() {
	Data d = data();
	constexpr std::uint16_t kPaybackMove = 84, kFifty = 85, kHundred = 86;  // not the ROM's numbers
	d.moves[kPaybackMove] = mv(raw(Effect::Payback), raw(MoveKind::Physical), 50, raw(Target::Chosen));
	d.moves[kFifty] = mv(raw(Effect::PlainDamage), raw(MoveKind::Physical), 50, raw(Target::Chosen));
	d.moves[kHundred] = mv(raw(Effect::PlainDamage), raw(MoveKind::Physical), 100, raw(Target::Chosen));
	const auto damageAt = [&](std::uint16_t move, std::uint16_t speed) {
		BattleState s = four(speed, 10, 19, 9, 0xBAC0);
		s.battlers[0].moves = {move, 0, 0, 0};
		s.battlers[1].moves = s.battlers[2].moves = s.battlers[3].moves = {45, 0, 0, 0};
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		if (!t) {
			return std::uint16_t{0};
		}
		const auto a = std::ranges::find_if(t->actions, [](const Action &x) { return x.battler == 0; });
		return a != t->actions.end() ? a->damage : std::uint16_t{0};
	};
	PT_CHECK(damageAt(kPaybackMove, 5) == damageAt(kHundred, 5));
	PT_CHECK(damageAt(kPaybackMove, 30) == damageAt(kFifty, 30));
}

// Bug Bite and Knock Off with no item held (battle-moves.md, Bug Bite and Pluck; Knock Off): the plain hit of
// their power.
void itemless() {
	Data d = data();
	// Not the ROM's numbers.
	constexpr std::uint16_t kBiteMove = 84, kKnockMove = 85, kSixty = 86, kTwenty = 87;
	d.moves[kBiteMove] = mv(raw(Effect::BugBite), raw(MoveKind::Physical), 60, raw(Target::Chosen));
	d.moves[kKnockMove] = mv(raw(Effect::KnockOff), raw(MoveKind::Physical), 20, raw(Target::Chosen));
	d.moves[kSixty] = mv(raw(Effect::PlainDamage), raw(MoveKind::Physical), 60, raw(Target::Chosen));
	d.moves[kTwenty] = mv(raw(Effect::PlainDamage), raw(MoveKind::Physical), 20, raw(Target::Chosen));
	const auto played = [&](std::uint16_t move) {
		BattleState s = four(30, 10, 19, 9, 0xB17E);
		s.battlers[0].moves = {move, 0, 0, 0};
		s.battlers[1].moves = s.battlers[2].moves = s.battlers[3].moves = {45, 0, 0, 0};
		const bool ok = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value();
		const auto low = static_cast<std::uint16_t>(s.rng.state);
		return std::pair{ok, std::array{s.battlers[1].hp, s.battlers[3].hp, low}};
	};
	const auto [bit, bitten] = played(kBiteMove);
	const auto [hit, plain] = played(kSixty);
	PT_CHECK(bit && hit && bitten == plain);
	const auto [knocked, knock] = played(kKnockMove);
	const auto [struck, weak] = played(kTwenty);
	PT_CHECK(knocked && struck && knock == weak);
}

// Tickle (battle-moves.md, Tickle): the target's Attack and Defense one stage down each; with both at -6 it
// fails. What it notes for the screen (battle-view.md, Stat changes): of the two, only a first that stays.
void tickle() {
	Data d = data();
	constexpr std::uint16_t kTickleMove = 84;  // not the ROM's number
	d.moves[kTickleMove] = mv(raw(Effect::Tickle), raw(MoveKind::Status), 0, raw(Target::Chosen));
	using Notes = std::vector<StageNote>;
	using NoteKind = StageNote::Kind;
	Notes noted;
	const auto run = [&](std::uint8_t start, std::uint8_t defence, Ability ability = {}) {
		noted.clear();
		BattleState s = four(20, 10, 19, 9, 0x71C1);
		s.battlers[1].ability = raw(ability);
		s.battlers[0].moves = {kTickleMove, 0, 0, 0};
		s.battlers[2].moves = {61, 0, 0, 0};
		s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
		s.battlers[1].stages[Attack] = start;
		s.battlers[1].stages[Defence] = defence;
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		PT_CHECK(t.has_value());
		for (const Action &a : t ? t->actions : std::vector<Action>{}) {
			if (a.move == kTickleMove) {
				noted = a.stages;
			}
		}
		return s.battlers[1].stages;
	};
	const auto lowered = run(kNeutralStage, kNeutralStage);
	PT_CHECK((noted == Notes{{NoteKind::Moved, 1, Attack, -1}, {NoteKind::Moved, 1, Defence, -1}}));
	PT_CHECK(lowered[Attack] == kNeutralStage - 1 && lowered[Defence] == kNeutralStage - 1);
	const auto limited = run(kMinStage, kMinStage);
	PT_CHECK(limited[Attack] == kMinStage && limited[Defence] == kMinStage);
	PT_CHECK((noted == Notes{{NoteKind::BothLimit, 1, Attack, -1}}));
	(void)run(kMinStage, kNeutralStage);
	PT_CHECK((noted == Notes{{NoteKind::Limit, 1, Attack, -1}, {NoteKind::Moved, 1, Defence, -1}}));
	(void)run(kNeutralStage, kMinStage);
	PT_CHECK((noted == Notes{{NoteKind::Moved, 1, Attack, -1}}));
	const auto clear = run(kNeutralStage, kNeutralStage, Ability::ClearBody);
	PT_CHECK(clear[Attack] == kNeutralStage && clear[Defence] == kNeutralStage);
	PT_CHECK((noted == Notes{{NoteKind::Kept, 1, Attack, -1}}));
}

// Disable (battle-moves.md, Disable): the target's last move is barred for 3 to 6 turns, less the first
// turn's end; a target with no last move makes it fail; the player cannot choose a disabled move.
void disable() {
	Data d = data();
	constexpr std::uint16_t kDisableMove = 84;  // not the ROM's number
	d.moves[kDisableMove] = mv(raw(Effect::Disable), raw(MoveKind::Status), 0, raw(Target::Chosen));
	const auto run = [&](std::uint16_t last) {
		BattleState s = four(20, 10, 19, 9, 0xD15A);
		s.battlers[0].moves = {kDisableMove, 0, 0, 0};
		s.battlers[1].moves = {33, 45, 0, 0};
		s.battlers[1].pp = {35, 35, 0, 0};
		s.used[1] = last;
		s.battlers[2].moves = s.battlers[3].moves = {45, 0, 0, 0};
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		return t ? s : BattleState{};
	};
	const BattleState barred = run(45), fresh = run(0);
	PT_CHECK(barred.count == 4 && barred.disabled[1] == 45);
	PT_CHECK(barred.disableLeft[1] >= kDisableLeast - 1 && barred.disableLeft[1] <= kDisableMost - 1);
	PT_CHECK(fresh.count == 4 && fresh.disabled[1] == 0);
	BattleState s = four(20, 10, 19, 9, 0xD15B);
	s.battlers[2].moves = {45, 0, 0, 0};
	s.disabled[2] = 45;
	s.disableLeft[2] = 2;
	PT_CHECK(!step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
}

// Worry Seed (battle-moves-2.md, Worry Seed): the target's ability becomes Insomnia; at Multitype it fails.
void worrySeed() {
	Data d = data();
	constexpr std::uint16_t kSeedMove = 84;  // not the ROM's number
	d.moves[kSeedMove] = mv(raw(Effect::WorrySeed), raw(MoveKind::Status), 0, raw(Target::Chosen));
	const auto run = [&](Ability ability) {
		BattleState s = four(20, 10, 19, 9, 0x5EED);
		s.battlers[0].moves = {kSeedMove, 0, 0, 0};
		s.battlers[1].moves = s.battlers[2].moves = s.battlers[3].moves = {45, 0, 0, 0};
		s.battlers[1].ability = raw(ability);
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		PT_CHECK(t.has_value());
		return s.battlers[1].ability;
	};
	PT_CHECK(run(Ability::Overgrow) == raw(Ability::Insomnia));
	PT_CHECK(run(Ability::Multitype) == raw(Ability::Multitype));
}

// Helping Hand (battle-moves.md, Helping Hand): it helps a partner still to act; at a partner that has had
// its turn it fails.
void helpingHand() {
	Data d = data();
	constexpr std::uint16_t kHelpMove = 84;  // not the ROM's number
	d.moves[kHelpMove] = mv(raw(Effect::HelpingHand), raw(MoveKind::Status), 0, raw(Target::Ally), 5);
	d.moves[kHelpMove].accuracy = 0;
	constexpr std::uint16_t kFirstMove = 85;  // plain damage ahead of Helping Hand's priority
	d.moves[kFirstMove] = mv(raw(Effect::PlainDamage), raw(MoveKind::Physical), 40, raw(Target::Chosen), 6);
	const auto helped = [&](std::uint16_t partnerMove) {
		BattleState s = four(20, 10, 19, 9, 0x4E1B);
		s.battlers[0].moves = {kHelpMove, 0, 0, 0};
		s.battlers[2].moves = {partnerMove, 0, 0, 0};
		s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
		auto t = step(s, {.player = {Choice{0, 2}, Choice{0, 1}}}, d);
		if (!t) {
			return false;
		}
		const auto a = std::ranges::find_if(t->actions, [](const Action &x) { return x.battler == 0; });
		return a != t->actions.end() && a->target == 2 && a->hit;
	};
	PT_CHECK(helped(33));
	PT_CHECK(!helped(kFirstMove));
}

// Dragon Rage, Recover, Fury Cutter, Refresh and Acupressure (battle.md): 40 damage; half the maximum HP
// back, failing at full HP; the count rising on hits; the status cleared, failing asleep; one stage +2,
// failing with all at +6.
void survey2() {
	Data d = data();
	// Not the ROM's numbers.
	constexpr std::uint16_t kRage = 84, kRecover = 85, kCutter = 86, kRefresh = 87, kPress = 88;
	d.moves[kRage] = mv(raw(Effect::DragonRage), raw(MoveKind::Special), 1, raw(Target::Chosen));
	d.moves[kRecover] = mv(raw(Effect::Recover), raw(MoveKind::Status), 0, raw(Target::User));
	d.moves[kRecover].accuracy = 0;
	d.moves[kCutter] = mv(raw(Effect::FuryCutter), raw(MoveKind::Physical), 10, raw(Target::Chosen));
	d.moves[kRefresh] = mv(raw(Effect::Refresh), raw(MoveKind::Status), 0, raw(Target::User));
	d.moves[kRefresh].accuracy = 0;
	d.moves[kPress] = mv(raw(Effect::Acupressure), raw(MoveKind::Status), 0, raw(Target::UserOrAlly));
	d.moves[kPress].accuracy = 0;
	const auto start = [&](std::uint16_t move) {
		BattleState s = four(20, 10, 19, 9, 0x5A12);
		s.battlers[0].moves = {move, 0, 0, 0};
		s.battlers[2].moves = {61, 0, 0, 0};
		s.battlers[1].moves = s.battlers[3].moves = {33, 0, 0, 0};
		for (Battler &b : s.battlers) {
			b.hp = b.maxHp = 999;
		}
		return s;
	};
	const auto turn = [&](BattleState &s) { return step(s, {.player = {Choice{0, 1}, Choice{0, 2}}}, d); };
	BattleState rage = start(kRage);
	auto t = turn(rage);
	PT_CHECK(t && (rage.battlers[1].hp == 999 - kDragonRageDamage || !t->actions.front().hit));
	BattleState recover = start(kRecover);
	recover.battlers[0].hp = 31;
	auto healed = turn(recover);
	int struck = 0;  // the foes' Tackles at battler 0, all after the heal: it moves first
	for (const Action &a : healed ? healed->actions : std::vector<Action>{}) {
		struck += a.target == 0 && a.battler != 0 ? a.damage : 0;
	}
	PT_CHECK(healed && recover.battlers[0].hp + struck == 31 + 999 / 2);
	BattleState cutter = start(kCutter);
	for (int k = 0, want = 0; k < 6; ++k) {
		auto c = turn(cutter);
		const bool hit = c && c->actions.front().battler == 0 && c->actions.front().hit;
		want = hit ? std::min(want + 1, int{kFuryMost}) : 0;
		PT_CHECK(c && cutter.furyCuts[0] == want);
	}
	BattleState burned = start(kRefresh);
	burned.battlers[0].status = kBurned;
	PT_CHECK(turn(burned) && burned.battlers[0].status == 0);
	BattleState asleep = start(kRefresh);
	asleep.battlers[0].status = 2;
	auto slept = turn(asleep);
	PT_CHECK(slept && asleep.battlers[0].status != 0);
	BattleState press = start(kPress);
	auto p = turn(press);
	int raised = 0;
	for (Stage st : {Attack, Defence, Speed, SpAttack, SpDefence, Accuracy, Evasion}) {
		raised += press.battlers[0].stages[st] - kNeutralStage;
	}
	PT_CHECK(p && raised == kAcupressureRise);
	BattleState full = start(kPress);
	full.battlers[0].stages.fill(kMaxStage);
	auto f = turn(full);
	PT_CHECK(f && !f->actions.front().hit);
}

// Frustration and Return (battle.md): the power from the friendship, and the record's power where it comes to 0.
void friendship() {
	Move frustration = mv(raw(Effect::Frustration), raw(MoveKind::Physical), 1, raw(Target::Chosen));
	Move back = mv(raw(Effect::Return), raw(MoveKind::Physical), 1, raw(Target::Chosen));
	Battler b = fighter(10);
	b.friendship = 0;
	PT_CHECK(friendPower(b, frustration) == 102 && friendPower(b, back) == 1);
	b.friendship = 100;
	PT_CHECK(friendPower(b, frustration) == 62 && friendPower(b, back) == 40);
	b.friendship = 255;
	PT_CHECK(friendPower(b, frustration) == 1 && friendPower(b, back) == 102);
}

// Toxic (battle-moves.md, Toxic): the counter rises before each turn's end loss of 1/16 of the maximum HP
// times it; at Synchronize the user gets plain poison.
void toxic() {
	Data d = data();
	constexpr std::uint16_t kToxicMove = 91;  // not the ROM's number
	d.moves[kToxicMove] = mv(raw(Effect::Toxic), raw(MoveKind::Status), 0, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0x70C1);
	s.battlers[1].status = kBadlyPoisoned;
	s.battlers[0].moves = {45, 0, 0, 0};  // Growl: no damage to the poisoned foe
	s.battlers[2].moves = {45, 0, 0, 0};
	const int share = s.battlers[1].maxHp / kToxicShare;
	for (std::uint16_t turn = 1; turn <= 3; ++turn) {
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		PT_CHECK(t && t->residual[1] == share * turn && (s.battlers[1].status & kToxicCounter) >> kToxicShift == turn);
	}
	BattleState y = four(20, 10, 19, 9, 0x70C1);
	y.battlers[0].moves = {kToxicMove, 0, 0, 0};
	y.battlers[1].ability = raw(Ability::Synchronize);
	auto t = step(y, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && (y.battlers[1].status & kBadlyPoisoned) != 0 && y.battlers[0].status == kPoisoned);
}

// Held berries (battle-moves.md, Held items): a share of the maximum HP, or a flat heal, once, at half or
// less: after a move that brings the holder there, and at the turn's end. An item of hold effect 0 does
// nothing, and with Klutz no berry does; a hold effect the engine does not play is refused.
void heldItems() {
	Data d = data();
	constexpr std::uint16_t kShare = 1, kFlat = 2, kOther = 3, kInert = 4;  // not the ROM's numbers
	constexpr std::uint8_t kSitrusShare = 25, kOranHeal = 10, kUnplayed = 0xFF;  // no item of the game has it
	d.holds = {{0, 0}, {raw(HoldEffect::HealShare), kSitrusShare}, {raw(HoldEffect::HealFlat), kOranHeal},
	           {kUnplayed, 0}, {raw(HoldEffect::None), 0}};
	BattleState s = four(20, 10, 19, 9, 0xBE11);
	s.battlers[1].item = kShare;
	s.battlers[1].hp = 50;  // half: the turn's end heals 25
	s.battlers[3].item = kFlat;
	s.battlers[3].hp = 51;  // above half until a hit
	auto t = step(s, {.player = {Choice{0, 3}, Choice{0, 3}}}, d);
	PT_CHECK(t && s.battlers[1].item == 0 && s.battlers[3].item == 0);
	PT_CHECK(t && t->berried[1] == 25 && t->berried[3] == kOranHeal);
	BattleState o = four(20, 10, 19, 9, 0xBE11);
	o.battlers[1].item = kOther;
	PT_CHECK(!step(o, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
	BattleState plain = four(20, 10, 19, 9, 0xBE11), inert = plain;
	inert.battlers[0].item = inert.battlers[1].item = kInert;
	inert.battlers[0].ability = kKlutz;
	inert.battlers[0].hp = inert.battlers[1].hp = plain.battlers[0].hp = plain.battlers[1].hp = 50;
	const auto held = step(inert, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	const auto none = step(plain, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(held && none && inert.battlers[0].item == kInert && inert.battlers[1].item == kInert &&
	         inert.rng.state == plain.rng.state && inert.battlers[1].hp == plain.battlers[1].hp);
	BattleState klutz = four(20, 10, 19, 9, 0xBE11);
	klutz.battlers[0].item = kShare;
	klutz.battlers[0].ability = kKlutz;
	klutz.battlers[0].hp = 50;
	PT_CHECK(step(klutz, {.player = {Choice{0, 1}, Choice{0, 1}}}, d) && klutz.battlers[0].item == kShare);
}

// Earthquake (battle-moves.md, Earthquake): every other battler, the user's partner too.
void earthquake() {
	Data d = data();
	constexpr std::uint16_t kQuake = 92;  // not the ROM's number
	d.moves[kQuake] = mv(raw(Effect::Earthquake), raw(MoveKind::Physical), 100, raw(Target::AllOthers));
	d.moves[kQuake].type = raw(Type::Ground);
	d.types.rows = {{raw(Type::Ground), raw(Type::Flying), 0}};
	BattleState s = four(20, 10, 19, 9, 0xEA57);
	s.battlers[0].moves = {kQuake, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.battlers[2].hp < s.battlers[2].maxHp && s.battlers[3].hp < s.battlers[3].maxHp);
	// Levitate and a Flying type keep the move off (battle-doubles.md, Ground moves) but for Gravity;
	// a user with Mold Breaker is refused.
	for (const bool gravity : {false, true}) {
		BattleState l = four(20, 10, 19, 9, 0xEA57);
		l.battlers[0].moves = {kQuake, 0, 0, 0};
		l.battlers[2].ability = raw(Ability::Levitate);
		l.battlers[3].types = {raw(Type::Flying), raw(Type::Flying)};
		l.gravity = gravity ? 5 : 0;
		const BattleState before = l;
		auto turn = step(l, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		PT_CHECK(turn && turn->actions[0].battler == 0 && turn->actions[0].move == kQuake);
		if (!turn) {
			continue;
		}
		std::array<int, 4> lost{};
		for (const Action &a : turn->actions) {
			lost[a.target] += a.battler == 0 && a.move == kQuake ? a.damage : 0;
		}
		PT_CHECK(lost[1] > 0 && (lost[2] > 0) == gravity && (lost[3] > 0) == gravity);
		BattleState breaker = before;
		breaker.battlers[0].ability = raw(Ability::MoldBreaker);
		PT_CHECK(!step(breaker, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
	}
}

// Lightning Rod (battle-doubles.md, Lightning Rod): an Electric move at one foe goes to the battler with the ability,
// the user's own partner too; with Mold Breaker it does not.
void lightningRod() {
	Data d = data();
	constexpr std::uint16_t kShock = 91;  // not the ROM's number
	d.moves[kShock] = d.moves[33];
	d.moves[kShock].type = raw(Type::Electric);
	for (const std::uint8_t holder : {std::uint8_t{3}, std::uint8_t{2}}) {
		for (const bool breaks : {false, true}) {
			BattleState s = four(20, 10, 19, 9, 0x10D0);
			s.battlers[0].moves = {kShock, 0, 0, 0};
			s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
			s.battlers[holder].ability = raw(Ability::LightningRod);
			s.battlers[0].ability = breaks ? raw(Ability::MoldBreaker) : 0;
			auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
			const std::uint8_t struck = breaks ? 1 : holder;
			PT_CHECK(t && s.battlers[struck].hp < s.battlers[struck].maxHp);
			PT_CHECK(s.shownAbility[holder] == (breaks ? 0 : raw(Ability::LightningRod)));
		}
	}
}

// The trainer AI's Electric move beside the target's partner with Lightning Rod (battle-doubles.md, Lightning Rod):
// nothing until the AI has been shown the ability, then -1, and -8 more at a Ground partner.
void rodShown() {
	Data d = data();
	constexpr std::uint16_t kShock = 91;  // not the ROM's number
	d.moves[kShock] = d.moves[33];
	d.moves[kShock].type = raw(Type::Electric);
	const auto scored = [&](Type type, std::uint8_t shown) {
		BattleState s = four(20, 10, 19, 9, 0x10D1);
		s.battlers[1].moves = {kShock, 0, 0, 0};
		s.battlers[2].ability = raw(Ability::LightningRod);
		s.battlers[2].types = {raw(type), raw(type)};
		s.shownAbility[2] = shown;
		const auto aim = bestAgainst(s, 1, 0, d);
		PT_CHECK(aim.has_value());
		return aim ? aim->score : 0;
	};
	constexpr std::uint8_t kRod = raw(Ability::LightningRod);
	const int unseen = scored(Type::Normal, 0);
	PT_CHECK(scored(Type::Ground, 0) == unseen);
	PT_CHECK(scored(Type::Normal, kRod) == unseen - 1 && scored(Type::Ground, kRod) == unseen - 9);
}

// Synchronize on a battler that a touch ability gives a status (battle.md, Synchronize after a touch): the holder takes
// it too with no more draws, but for sleep, a status it has, or a type that cannot take it.
void touchReturned() {
	Data d = data();
	d.moves[33].flags |= kContact;
	constexpr std::uint32_t kSeeds = 60;
	const auto run = [&](std::uint32_t seed, Ability holder, Ability toucher, std::uint8_t type, std::uint32_t status) {
		BattleState s = four(20, 10, 19, 9, 0x70C40000 + seed * 0x1F3D);
		s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
		s.battlers[1].hp = s.battlers[1].maxHp = 999;
		s.battlers[1].types = {type, type};
		s.battlers[1].ability = raw(holder);
		s.battlers[1].status = status;
		s.battlers[0].ability = raw(toucher);
		PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
		return s;
	};
	constexpr std::uint8_t kPlain = raw(Type::Normal);
	std::uint32_t returned = 0;
	for (std::uint32_t seed = 0; seed < kSeeds; ++seed) {
		const BattleState burnt = run(seed, Ability::FlameBody, Ability::Synchronize, kPlain, 0);
		PT_CHECK(burnt.battlers[0].status == burnt.battlers[1].status);
		returned += burnt.battlers[1].status == kBurned ? 1u : 0u;
		const BattleState alone = run(seed, Ability::FlameBody, Ability::Overgrow, kPlain, 0);
		PT_CHECK(alone.battlers[1].status == 0 && alone.battlers[0].status == burnt.battlers[0].status);
		PT_CHECK(alone.rng.state == burnt.rng.state);
		PT_CHECK(run(seed, Ability::FlameBody, Ability::Synchronize, raw(Type::Fire), 0).battlers[1].status == 0);
		PT_CHECK(run(seed, Ability::PoisonPoint, Ability::Synchronize, raw(Type::Steel), 0).battlers[1].status == 0);
		PT_CHECK(run(seed, Ability::PoisonPoint, Ability::Synchronize, kPlain, kBurned).battlers[1].status == kBurned);
		const BattleState spored = run(seed, Ability::EffectSpore, Ability::Synchronize, kPlain, 0);
		PT_CHECK((spored.battlers[1].status & kSleepTurns) == 0);
	}
	PT_CHECK(returned > 0);
}

// A touch ability at a move of several strikes (battle.md, The touch at a move of several strikes): a draw for each strike
// until the user has the status.
void touchEachStrike() {
	Data d = data();
	constexpr std::uint16_t kTwice = 90;  // not the ROM's number
	constexpr std::uint32_t kSeeds = 60;
	d.moves[kTwice] = d.moves[33];
	d.moves[kTwice].effect = raw(Effect::DoubleHit);
	d.moves[kTwice].flags |= kContact;
	std::uint32_t touched = 0;
	for (std::uint32_t seed = 0; seed < kSeeds; ++seed) {
		const auto run = [&](Ability holder) {
			BattleState s = four(20, 10, 19, 9, 0x2B170000 + seed * 0x1F3D);
			s.battlers[0].moves = {kTwice, 0, 0, 0};
			s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
			s.battlers[1].hp = s.battlers[1].maxHp = 999;
			s.battlers[1].ability = raw(holder);
			PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
			return s;
		};
		const BattleState hurt = run(Ability::Static);
		touched += hurt.battlers[0].status == kParalysed ? 1u : 0u;
		PT_CHECK(run(Ability::Overgrow).battlers[0].status == 0);
	}
	// Two chances of 30 in 100: 51 in 100, where one alone gives 30.
	PT_CHECK(touched > kSeeds * 2 / 5 && touched < kSeeds * 7 / 10);
}

// A move whose last PP Spite took since it was chosen (battle-moves.md, Spite) does not run: nobody is hurt.
void spentBySpite() {
	Data d = data();
	constexpr std::uint16_t kSpiteMove = 92;  // not the ROM's number
	d.moves[kSpiteMove] = mv(raw(Effect::Spite), raw(MoveKind::Status), 0, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0x5B17);
	s.battlers[0].moves = {kSpiteMove, 0, 0, 0};
	s.battlers[2].moves = s.battlers[3].moves = {45, 0, 0, 0};
	s.battlers[1].moves = {33, 0, 0, 0};
	s.battlers[1].pp = {4, 0, 0, 0};
	s.used[1] = 33;
	const auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t.has_value() && s.battlers[1].pp[0] == 0 && s.used[1] == 0);
	PT_CHECK(s.battlers[0].hp == s.battlers[0].maxHp && s.battlers[2].hp == s.battlers[2].maxHp);
}

// Heal Bell by the player's partner in a multi battle (battle-doubles.md, Heal Bell): played with nobody to cure on its
// side, refused with one.
void partnersHealBell() {
	Data d = data();
	constexpr std::uint16_t kBell = 94;  // not the ROM's number
	d.moves[kBell] = mv(raw(Effect::HealBell), raw(MoveKind::Status), 0, raw(Target::UserSide));
	d.moves[kBell].accuracy = 0;
	for (const std::uint32_t status : {std::uint32_t{0}, kPoisoned}) {
		BattleState s = four(20, 10, 19, 9, 0xBE11);
		s.multi = true;
		s.aiFlags = s.partnerFlags = 0;
		s.battlers[2].moves = {kBell, 0, 0, 0};
		s.battlers[0].status = status;
		const auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		PT_CHECK(t.has_value() == (status == 0));
	}
}

// The AI's load of a species with one ability reads that one, not the battler's own (battle.md, Soundproof).
void speciesGuess() {
	Data d = data();
	constexpr std::uint16_t kGrowl = 45;
	const auto score = [&](Ability species, Ability own) {
		d.species[1].abilities = {raw(species), 0};
		BattleState s = four(20, 10, 19, 9, 0x50F7);
		s.aiFlags = aiFlag::mask(aiFlag::Bit::Basic);
		s.battlers[1].moves = {kGrowl, 0, 0, 0};
		s.battlers[0].species = 1;
		s.battlers[0].ability = raw(own);
		const auto aim = bestAgainst(s, 1, 0, d);
		PT_CHECK(aim.has_value());
		return aim ? aim->score : 0;
	};
	const int plain = score(Ability::Overgrow, Ability::Overgrow);
	PT_CHECK(score(Ability::Overgrow, Ability::Soundproof) == plain);
	PT_CHECK(score(Ability::Soundproof, Ability::Overgrow) == plain - 10);
}

// Dig in a double battle (battle-doubles.md, Bounce and Dig): the second turn strikes the target chosen on the
// first; a foe's Growl at the battler underground misses it.
void digDoubles() {
	Data d = data();
	constexpr std::uint16_t kDig = 89;  // not the ROM's number
	d.moves[kDig] = mv(raw(Effect::Dig), raw(MoveKind::Physical), 100, raw(Target::Chosen));
	d.moves[kDig].power = 80;
	BattleState s = four(20, 10, 19, 9, 0xD16);
	s.battlers[0].moves = {kDig, 0, 0, 0};
	s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
	auto first = step(s, {.player = {Choice{0, 3}, Choice{0, 1}}}, d);
	PT_CHECK(first && (s.battlers[0].moveEffects & kUnderground) != 0);
	PT_CHECK(s.battlers[0].stages[Attack] == kNeutralStage && s.battlers[2].stages[Attack] < kNeutralStage);
	const std::uint16_t before = s.battlers[3].hp;
	auto second = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(second && s.battlers[3].hp < before && (s.battlers[0].moveEffects & kUnderground) == 0);
}

// U-turn in a double battle (battle-moves.md, U-turn): the first foe's hit sends it back for its trainer's next
// member; the second foe's is refused.
void uTurnDoubles() {
	Data d = data();
	constexpr std::uint16_t kUTurn = 88;  // not the ROM's number
	constexpr std::uint16_t kNext = 7;    // the reserve's species
	d.moves[kUTurn] = mv(raw(Effect::UTurn), raw(MoveKind::Physical), 100, raw(Target::Chosen));
	d.moves[kUTurn].power = 70;
	bool switched = false, refused = false;
	for (std::uint32_t seed = 0; seed < 32; ++seed) {
		for (const std::uint8_t user : {std::uint8_t{1}, std::uint8_t{3}}) {
			BattleState s = four(9, 10, 9, 9, 0x07A0 + seed);
			s.battlers[user].moves = {kUTurn, 0, 0, 0};
			s.battlers[user].pp = {20, 0, 0, 0};
			Battler next = s.battlers[user];
			next.species = kNext;
			s.reserve[0] = next;
			s.reserveMember[0] = 1;
			s.reserves = 1;
			auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
			switched = switched || (user == 1 && t && s.battlers[1].species == kNext);
			refused = refused || (user == 3 && !t);
		}
	}
	PT_CHECK(switched && refused);
}

// Petal Dance in a double battle (battle-moves.md, Petal Dance): a foe drawn each turn, the user locked with no PP
// spent on its later turns.
void rampageDoubles() {
	Data d = data();
	constexpr std::uint16_t kPetal = 87;  // not the ROM's number
	d.moves[kPetal] = mv(raw(Effect::Rampage), raw(MoveKind::Special), 100, raw(Target::RandomFoe));
	d.moves[kPetal].power = 70;
	BattleState s = four(20, 10, 19, 9, 0x9E7A);
	s.battlers[0].moves = {kPetal, 0, 0, 0};
	s.battlers[0].pp = {20, 0, 0, 0};
	auto first = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(first && (s.battlers[0].condition & kRampageTurns) != 0 && s.battlers[0].pp[0] == 19);
	auto second = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(second && s.battlers[0].pp[0] == 19);
}

// Pressure in a double battle (battle-doubles.md, Pressure): one more PP at the foe with it, none at the other.
void pressureDoubles() {
	const Data d = data();
	for (const std::uint8_t target : {std::uint8_t{1}, std::uint8_t{3}}) {
		BattleState s = four(20, 10, 19, 9, 0x9E55);
		s.battlers[1].ability = raw(Ability::Pressure);
		s.battlers[0].pp = {30, 0, 0, 0};
		auto t = step(s, {.player = {Choice{0, target}, Choice{0, 1}}}, d);
		PT_CHECK(t && s.battlers[0].pp[0] == (target == 1 ? 28 : 29));
	}
}

// Surf in a double battle (battle-doubles.md, Surf): every other battler is hit, the partner too; the trainer's AI
// weighs its partner by ability, then type.
void surfDoubles() {
	Data d = data();
	d.moves[raw(MoveId::Surf)] = mv(raw(Effect::Surf), raw(MoveKind::Special), 100, 0x08);
	d.moves[raw(MoveId::Surf)].power = 40;
	d.moves[raw(MoveId::Surf)].type = raw(Type::Water);
	BattleState s = four(20, 10, 19, 9, 0x5A6F);
	s.battlers[0].moves = {raw(MoveId::Surf), 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	std::set<std::uint8_t> struck;
	for (std::size_t i = 0; t && i < t->actions.size(); ++i) {
		if (t->actions[i].battler == 0) {
			struck.insert(t->actions[i].target);
		}
	}
	PT_CHECK((struck == std::set<std::uint8_t>{1, 2, 3}));
	const auto term = [](Ability ability, Type type) {
		Battler partner;
		partner.ability = raw(ability);
		partner.types = {raw(type), raw(type)};
		return surfPartner(&partner).value_or(0);
	};
	PT_CHECK(term(Ability::WaterAbsorb, Type::Fire) == 3 && term(Ability::DrySkin, Type::Normal) == 3);
	PT_CHECK(term(Ability::KeenEye, Type::Fire) == -10 && term(Ability::KeenEye, Type::Ground) == -10);
	PT_CHECK(term(Ability::KeenEye, Type::Normal) == -3 && !surfPartner(nullptr));
}
