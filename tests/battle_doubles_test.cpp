// The double battle turn on synthetic moves built here (docs/re/battle-doubles.md, Double battles): the speed
// sort and its tie draws, the passes, the AI's draws and targets, refusals, and the state's save and load.
// With PT_ROM and PT_BATTLE_DOUBLES set (tools/harness/battle_doubles.py record writes the file), every
// recorded turn of the game's cases with the moves the engine plays is played from the same state and seed
// and must end the same.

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
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle.h"

using namespace pt;
using namespace pt::sim::battle;
using formats::move::Move;

namespace {

// The fields where two battlers differ, as "name got for want".
std::string fields(const Battler &got, const Battler &want) {
	std::string out;
	auto put = [&](const char *name, auto a, auto b) {
		if (a != b)
			out += std::format(" {} {} for {}", name, a, b);
	};
	put("level", got.level, want.level);
	put("hp", got.hp, want.hp);
	put("max hp", got.maxHp, want.maxHp);
	put("attack", got.attack, want.attack);
	put("defence", got.defence, want.defence);
	put("speed", got.speed, want.speed);
	put("sp. attack", got.spAttack, want.spAttack);
	put("sp. defence", got.spDefence, want.spDefence);
	put("experience", got.experience, want.experience);
	put("item", got.item, want.item);
	for (std::size_t i = 0; i < 4; ++i) {
		put(std::format("move{}", i).c_str(), got.moves[i], want.moves[i]);
		put(std::format("pp{}", i).c_str(), got.pp[i], want.pp[i]);
	}
	for (std::size_t i = 0; i < 8; ++i)
		put(std::format("stage{}", i).c_str(), got.stages[i], want.stages[i]);
	if (out.empty())
		out = " other fields";
	return out;
}

Move mv(std::uint16_t effect, std::uint8_t kind, std::uint8_t power, std::uint16_t target, std::int8_t priority = 0) {
	Move m;
	m.effect = effect;
	m.kind = kind;
	m.power = power;
	m.accuracy = 100;
	m.pp = 35;
	m.target = target;
	m.priority = priority;
	return m;
}

Data data() {
	Data d;
	d.moves.resize(100);
	d.moves[33] = mv(0, 0, 35, 0x00);
	d.moves[45] = mv(18, 2, 0, 0x04);
	d.moves[98] = mv(0, 0, 40, 0x00, 1);  // plain damage at priority +1
	d.moves[57] = mv(0, 1, 90, 0x02);     // plain damage at a foe at random: not played
	d.moves[58] = mv(0, 1, 90, 0x08);     // plain damage at every battler but the user
	d.moves[61] = mv(11, 2, 0, 0x10);     // the user's defence +1
	d.moves[61].accuracy = 0;
	d.moves[62] = mv(62, 2, 0, 0x00);     // one foe's special defence -2
	d.moves[63] = mv(11, 2, 0, 0x00);     // the user's stage, at a chosen battler: not played
	d.moves[95] = mv(1, 2, 0, 0x00);      // sleep at one foe
	constexpr std::int8_t kFollowPriority = 3;
	d.moves[96] = mv(raw(Effect::FollowMe), raw(MoveKind::Status), 0, raw(Target::User), kFollowPriority);  // Follow Me (not the ROM's number)
	d.moves[96].accuracy = 0;
	d.species.resize(2);
	d.learnsets.resize(2);
	d.species[1].baseStats = {50, 50, 50, 50, 50, 50};
	d.species[1].experienceYield = 64;
	formats::ExperienceTable table{};
	for (std::size_t l = 2; l <= 100; ++l)
		table[l] = static_cast<std::uint32_t>(l * l * l);
	d.growth = {table};
	return d;
}

Battler fighter(std::uint16_t speed, std::uint16_t move = 33) {
	Battler b;
	b.species = 1;
	b.level = 6;
	b.attack = b.defence = b.spAttack = b.spDefence = 10;
	b.speed = speed;
	b.hp = b.maxHp = 100;
	b.experience = 6 * 6 * 6;
	b.moves = {move, 0, 0, 0};
	b.pp = {35, 0, 0, 0};
	return b;
}

BattleState four(std::uint16_t s0, std::uint16_t s1, std::uint16_t s2, std::uint16_t s3, std::uint32_t seed) {
	BattleState s{.kind = Kind::Trainer, .count = 4};
	s.battlers = {fighter(s0), fighter(s1), fighter(s2), fighter(s3)};
	s.rng.state = seed;
	s.aiFlags = 1;
	return s;
}

void sorting() {
	BattleState s = four(10, 40, 20, 30, 7);
	auto order = sortBySpeed(s);
	PT_CHECK((order == std::array<std::uint8_t, 4>{1, 3, 2, 0}) && s.rng.state == 7);
	s.battlers[1].hp = 0;  // down: last, whatever its speed
	order = sortBySpeed(s);
	PT_CHECK((order == std::array<std::uint8_t, 4>{3, 2, 0, 1}) && s.rng.state == 7);
	for (std::uint32_t seed = 0; seed < 8; ++seed) {  // one tie: the later first on an odd draw
		BattleState t = four(40, 30, 10, 10, seed);
		sim::Lcg probe = t.rng;
		const bool odd = (probe.next() & 1) != 0;
		order = sortBySpeed(t);
		PT_CHECK(order[0] == 0 && order[1] == 1 && order[2] == (odd ? 3 : 2) && t.rng.state == probe.state);
	}
	BattleState three = four(9, 10, 9, 9, 1);  // the recorded battle's speeds: three ties, three draws
	sim::Lcg probe = three.rng;
	for (int i = 0; i < 3; ++i)
		probe.next();
	order = sortBySpeed(three);
	PT_CHECK(order[0] == 1 && three.rng.state == probe.state);
}

void passes() {
	BattleState s = four(1, 2, 3, 4, 0);
	PT_CHECK(passDraws(s) == 4);
	s.battlers[3].hp = 0;  // 0 and 2 lose a foe; 1 and 3, the down one too, still see two
	PT_CHECK(passDraws(s) == 2);
	s.battlers[2].hp = 0;  // neither side has both foes: the multi battle's records
	PT_CHECK(passDraws(s) == 0);
	s.battlers[2].hp = s.battlers[3].hp = 4;
	s.battlers[1].ability = static_cast<std::uint8_t>(Ability::Trace);  // a foe Trace refuses
	PT_CHECK(passDraws(s) == 2);
}

// Follow Me (battle-moves.md, Follow Me): the other side's moves at one foe go to its user for the rest of
// the turn.
void followMe() {
	const Data d = data();
	BattleState s = four(9, 10, 9, 9, 0x2468ACE0);
	s.battlers[1].moves = {96, 0, 0, 0};
	s.battlers[3].moves = {45, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 3}, Choice{0, 3}}}, d);
	PT_CHECK(t && s.battlers[3].hp == s.battlers[3].maxHp && s.battlers[1].hp < s.battlers[1].maxHp);
	PT_CHECK(s.followed[0] == kNoBattler && s.followed[1] == kNoBattler);  // cleared at the turn's end
}

// Metronome (battle-moves.md, Metronome): a pick until the move is neither the user's nor on the ROM's list,
// then the called move as if chosen; a called move at one foe goes to the other side's Follow Me user.
void metronome() {
	Data d = data();
	constexpr std::uint16_t kMetronome = 97;  // not the ROM's number
	constexpr std::uint16_t kCallable = 200;  // the one move the list leaves
	d.moves.resize(kMetronomeSpan + 1);
	for (std::size_t m = kMetronome + 3; m < d.moves.size(); ++m)
		d.moves[m] = d.moves[33];  // not the ROM's: every callable move plain damage
	d.moves[kMetronome] = mv(raw(Effect::Metronome), raw(MoveKind::Status), 0, raw(Target::Varies));
	d.moves[kMetronome].accuracy = 0;
	for (std::uint16_t m = 1; m <= kMetronomeSpan; ++m)
		if (m != kCallable)
			d.uncallable.push_back(m);
	BattleState s = four(20, 10, 9, 9, 0x13579BDF);
	s.battlers[0].moves = {kMetronome, 0, 0, 0};
	s.battlers[1].moves = {96, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 3}, Choice{0, 3}}}, d);
	std::uint16_t called = 0;
	for (const Action &a : t ? t->actions : std::vector<Action>{})
		called = a.battler == 0 && a.move != kMetronome ? a.move : called;
	PT_CHECK(t && called == kCallable);
	PT_CHECK(t && s.battlers[3].hp == s.battlers[3].maxHp && s.battlers[1].hp < s.battlers[1].maxHp);
}

// Reflect, Morning Sun and Feint (battle.md: Reflect and Light Screen; Morning Sun; Feint): the screen's five turns,
// counted down at the turn's end and failing while up; half the maximum HP back; Feint failing with no Protect.
void sideAndSelf() {
	Data d = data();
	constexpr std::uint16_t kReflectMove = 90, kMorningSunMove = 91, kFeintMove = 92;  // not the ROM's numbers
	constexpr std::int8_t kFeintPriority = 2;
	d.moves[kReflectMove] = mv(raw(Effect::Reflect), raw(MoveKind::Status), 0, raw(Target::UserSide));
	d.moves[kMorningSunMove] = mv(raw(Effect::MorningSun), raw(MoveKind::Status), 0, raw(Target::User));
	d.moves[kFeintMove] = mv(raw(Effect::Feint), raw(MoveKind::Physical), 50, raw(Target::Chosen), kFeintPriority);
	for (std::uint16_t m : {kReflectMove, kMorningSunMove})
		d.moves[m].accuracy = 0;
	BattleState s = four(20, 10, 19, 9, 0x0BADCAFE);
	s.battlers[0].moves = {kReflectMove, 0, 0, 0};
	s.battlers[2].moves = {kMorningSunMove, 0, 0, 0};
	s.battlers[2].hp = 40;
	s.battlers[3].moves = {kFeintMove, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.screens[0][kReflect] == kScreenTurns - 1 && s.screens[1][kReflect] == 0);
	const auto acted = [&](std::uint8_t b) {
		for (const Action &a : t ? t->actions : std::vector<Action>{})
			if (a.battler == b)
				return a.hit;
		return true;
	};
	PT_CHECK(t && acted(0) && acted(2) && !acted(3));
	PT_CHECK(s.battlers[2].hp >= 40 + 50 - 10);  // 50 back; Tackle at most 10 here under Reflect
	t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && !acted(0) && s.screens[0][kReflect] == kScreenTurns - 2);
}

// Gravity and Mimic (battle-moves.md, Gravity; Mimic): five field turns, counted down, failing while up, and
// a barred move refused; Mimic takes the target's last move into its slot with at most 5 PP and marks the
// slot.
void gravityAndMimic() {
	Data d = data();
	constexpr std::uint16_t kGravityMove = 93, kMimicMove = 94, kFly = 19;  // 93 and 94 not the ROM's numbers
	d.moves[kGravityMove] = mv(raw(Effect::Gravity), raw(MoveKind::Status), 0, raw(Target::Field));
	d.moves[kMimicMove] = mv(raw(Effect::Mimic), raw(MoveKind::Status), 0, raw(Target::Chosen));
	for (std::uint16_t m : {kGravityMove, kMimicMove})
		d.moves[m].accuracy = 0;
	d.moves[33].pp = 35;
	BattleState s = four(20, 10, 19, 9, 0x600DF00D);
	s.battlers[0].moves = {kGravityMove, 0, 0, 0};
	s.battlers[2].moves = {33, kMimicMove, 0, 0};
	s.battlers[2].pp = {35, 10, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{1, 1}}}, d);
	PT_CHECK(t && s.gravity == kGravityTurns - 1);
	t = step(s, {.player = {Choice{0, 1}, Choice{1, 1}}}, d);
	PT_CHECK(t && s.gravity == kGravityTurns - 2);
	s.battlers[0].moves = {kFly, 0, 0, 0};
	PT_CHECK(!step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));  // Fly is barred under Gravity

	d.moves[45].pp = 40;
	BattleState m = four(5, 10, 4, 9, 0x1234);  // the foes are faster: Growl is used before Mimic
	m.battlers[0].moves = {kMimicMove, 33, 0, 0};
	m.battlers[0].pp = {10, 35, 0, 0};
	m.battlers[1].moves = {45, 0, 0, 0};
	m.battlers[3].moves = {45, 0, 0, 0};
	auto r = step(m, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(r && m.battlers[0].moves[0] == 45 && m.battlers[0].pp[0] == kMimicPp &&
	         (m.battlers[0].counters & kMimicked) == kMimickedFirst);
	r = step(m, {.player = {Choice{1, 1}, Choice{0, 1}}}, d);
	PT_CHECK(r && m.battlers[0].moves[0] == 45);  // kept for the battle
}

// Revenge (battle-moves.md, Revenge and Avalanche): double power at a target that dealt the user damage
// earlier this turn.
void revenge() {
	Data d = data();
	constexpr std::uint16_t kRevengeMove = 90;  // not the ROM's number
	constexpr std::int8_t kLast = -4;
	d.moves[kRevengeMove] = mv(raw(Effect::Revenge), raw(MoveKind::Physical), 60, raw(Target::Chosen), kLast);
	const auto dealt = [&](std::uint16_t foeMove) {
		BattleState s = four(20, 10, 19, 9, 0x2E7E);
		s.battlers[0].moves = {kRevengeMove, 0, 0, 0};
		s.battlers[2].moves = {45, 0, 0, 0};
		s.battlers[1].moves = s.battlers[3].moves = {foeMove, 0, 0, 0};
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		const auto a = t ? std::ranges::find_if(t->actions, [](const Action &x) { return x.battler == 0; })
		                 : std::vector<Action>::const_iterator{};
		return t && a != t->actions.end() ? int(a->damage) : -1;
	};
	const int struck = dealt(33), spared = dealt(45);  // the foes' Tackle at battler 0 or 2, or Growl
	PT_CHECK(spared > 0 && struck > spared);
}

// The action battler `who` took in turn `t`, or none.
std::optional<Action> actionBy(const Result<Turn> &t, std::uint8_t who) {
	if (!t) {
		return std::nullopt;
	}
	const auto a = std::ranges::find_if(t->actions, [&](const Action &x) { return x.battler == who; });
	return a == t->actions.end() ? std::nullopt : std::optional<Action>(*a);
}

// Sucker Punch (battle-moves.md, Sucker Punch): it strikes only a target that has chosen a damaging move and
// not used it.
void suckerPunch() {
	Data d = data();
	constexpr std::uint16_t kSuckerMove = 92;  // not the ROM's number
	constexpr std::int8_t kFirst = 1;
	d.moves[kSuckerMove] = mv(raw(Effect::SuckerPunch), raw(MoveKind::Physical), 80, raw(Target::Chosen), kFirst);
	const auto punched = [&](std::uint16_t foeMove) {
		BattleState s = four(20, 10, 19, 9, 0x5C4E);
		s.battlers[0].moves = {kSuckerMove, 0, 0, 0};
		s.battlers[2].moves = {45, 0, 0, 0};
		s.battlers[1].moves = s.battlers[3].moves = {foeMove, 0, 0, 0};
		const auto a = actionBy(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d), 0);
		return a && a->hit && a->damage > 0;
	};
	PT_CHECK(punched(33) && !punched(45));  // the foes' Tackle, or Growl
	// The AI estimates it at 0, so beside Tackle it is never the strongest: Tackle wins its 1 in 2 and half the rest.
	int sucker = 0;
	for (std::uint32_t seed = 0; seed < 200; ++seed) {
		BattleState t = four(9, 10, 9, 9, seed * 7919u);
		t.battlers[1].moves = {kSuckerMove, 33, 0, 0};
		t.battlers[1].pp = {5, 35, 0, 0};
		t.battlers[3].moves = {45, 0, 0, 0};
		auto e = chooseEnemy(t, 1, d);
		PT_CHECK(e.has_value());
		sucker += e && e->slot == 0;
	}
	PT_CHECK(sucker > 20 && sucker < 80);
}

// Swagger (battle-moves.md, Swagger): the target's Attack two stages up, then confusion; at +6 only the
// confusion, and it fails at +6 on a confused target.
void swagger() {
	Data d = data();
	constexpr std::uint16_t kSwaggerMove = 93;  // not the ROM's number
	d.moves[kSwaggerMove] = mv(raw(Effect::Swagger), raw(MoveKind::Status), 0, raw(Target::Chosen));
	const auto swaggered = [&](std::uint8_t stage, std::uint16_t confusion) {
		BattleState s = four(20, 10, 19, 9, 0x5A66);
		s.battlers[0].moves = {kSwaggerMove, 0, 0, 0};
		s.battlers[2].moves = {33, 0, 0, 0};  // Tackle: Growl would lower the target's Attack too
		s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
		s.battlers[1].stages[Attack] = stage;
		s.battlers[1].condition |= confusion;
		const auto a = actionBy(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d), 0);
		return std::pair{a ? std::optional<Action>(*a) : std::nullopt, s.battlers[1].stages[Attack]};
	};
	constexpr std::uint16_t kLong = 5;
	const auto [fresh, raised] = swaggered(kNeutralStage, 0);
	PT_CHECK(fresh && fresh->hit && fresh->confusedTarget && raised == kNeutralStage + kSwaggerStages);
	const auto [confused, upOnly] = swaggered(kNeutralStage, kLong);
	PT_CHECK(confused && confused->hit && !confused->confusedTarget && upOnly == kNeutralStage + kSwaggerStages);
	const auto [top, topped] = swaggered(kMaxStage, 0);
	PT_CHECK(top && top->hit && top->confusedTarget && topped == kMaxStage);
	const auto [failed, still] = swaggered(kMaxStage, kLong);
	PT_CHECK(failed && !failed->hit && still == kMaxStage);
}

// A recharge move (battle-moves.md, Recharge): a hit marks the user, a miss does not; the next action is
// spent with no draw and no PP, and a recharging foe is not asked.
void recharge() {
	Data d = data();
	constexpr std::uint16_t kBeamMove = 94;  // not the ROM's number
	d.moves[kBeamMove] = mv(raw(Effect::Recharge), raw(MoveKind::Physical), 150, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0x8EA4);
	s.battlers[0].moves = {kBeamMove, 33, 0, 0};
	s.battlers[0].pp = {5, 35, 0, 0};
	s.battlers[2].moves = {33, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && (s.battlers[0].condition & kRecharging) != 0 && s.battlers[0].pp[0] == 4);
	t = step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d);  // Tackle asked for: the turn is spent
	const auto spent = actionBy(t, 0);
	PT_CHECK(t && t->recharged[0] && !spent && s.battlers[0].pp == (std::array<std::uint8_t, 4>{4, 35, 0, 0}));
	PT_CHECK((s.battlers[0].condition & kRecharging) == 0);
	BattleState g = four(20, 10, 19, 9, 0x8EA4);
	g.battlers[0].moves = {kBeamMove, 0, 0, 0};
	Data missing = d;
	missing.moves[kBeamMove].accuracy = 1;  // a miss: no mark
	PT_CHECK(step(g, {.player = {Choice{0, 1}, Choice{0, 1}}}, missing) && (g.battlers[0].condition & kRecharging) == 0);
	BattleState f = four(20, 10, 19, 9, 0x8EA4);
	f.battlers[1].moves = {33, kBeamMove, 0, 0};
	f.battlers[1].condition |= kRecharging;
	t = step(f, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && t->recharged[1] && t->enemy[0].slot == 1);
}

// A freeze chance (battle.md, Freeze): after a hit, below the chance; not at an Ice type.
void freezeChance() {
	Data d = data();
	constexpr std::uint16_t kBeamMove = 95;  // not the ROM's number
	d.moves[kBeamMove] = mv(raw(Effect::FreezeChance), raw(MoveKind::Special), 40, raw(Target::Chosen));
	d.moves[kBeamMove].effectChance = 100;
	const auto frozen = [&](std::uint8_t type) {
		BattleState s = four(20, 10, 19, 9, 0x1CE5);
		s.battlers[0].moves = {kBeamMove, 0, 0, 0};
		s.battlers[2].moves = {45, 0, 0, 0};
		s.battlers[1].types = {type, type};
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		return t && (s.battlers[1].status & kFreezeBit) != 0;
	};
	PT_CHECK(frozen(raw(Type::Normal)) && !frozen(raw(Type::Ice)));
}

// Will-O-Wisp (battle-moves.md, Will-O-Wisp): a burn; Synchronize passes it back; a Fire type is refused.
void willOWisp() {
	Data d = data();
	constexpr std::uint16_t kWispMove = 96;  // not the ROM's number
	d.moves[kWispMove] = mv(raw(Effect::WillOWisp), raw(MoveKind::Status), 0, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0x3157);
	s.battlers[0].moves = {kWispMove, 0, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].ability = raw(Ability::Synchronize);
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.battlers[1].status == kBurned && s.battlers[0].status == kBurned);
	BattleState f = four(20, 10, 19, 9, 0x3157);
	f.battlers[0].moves = {kWispMove, 0, 0, 0};
	f.battlers[1].types = {raw(Type::Fire), raw(Type::Fire)};
	PT_CHECK(!step(f, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
}

// Safeguard (battle-moves.md, Safeguard): five turns on the side, failing while up; a status move and a
// secondary chance at the side give nothing.
void safeguard() {
	Data d = data();
	constexpr std::uint16_t kGuardMove = 97, kChanceMove = 98;  // not the ROM's numbers
	d.moves[kGuardMove] = mv(raw(Effect::Safeguard), raw(MoveKind::Status), 0, raw(Target::UserSide));
	d.moves[kChanceMove] = mv(raw(Effect::FreezeChance), raw(MoveKind::Special), 40, raw(Target::Chosen));
	d.moves[kChanceMove].effectChance = 100;
	BattleState s = four(20, 10, 19, 9, 0x5AFE);
	s.battlers[0].moves = {kGuardMove, 45, 0, 0};
	s.battlers[0].pp = {5, 35, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].moves = s.battlers[3].moves = {kChanceMove, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.safeguard[0] == kSafeguardTurns - 1 && (s.battlers[0].status & kFreezeBit) == 0 &&
	         (s.battlers[2].status & kFreezeBit) == 0);
	t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);  // again while up: it fails
	const auto again = actionBy(t, 0);
	PT_CHECK(again && !again->hit && s.safeguard[0] == kSafeguardTurns - 2);
	for (int turn = 0; turn < 3; ++turn) {
		t = step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d);
	}
	PT_CHECK(t && s.safeguard[0] == 0);
}

// Tailwind (battle-moves.md, Tailwind): the side's speed doubled in the turn order for three turn ends,
// failing while up.
void tailwind() {
	Data d = data();
	constexpr std::uint16_t kWindMove = 97;  // not the ROM's number
	d.moves[kWindMove] = mv(raw(Effect::Tailwind), raw(MoveKind::Status), 0, raw(Target::UserSide));
	BattleState s = four(10, 40, 30, 35, 0x3171D);
	s.battlers[0].moves = {kWindMove, 45, 0, 0};
	s.battlers[0].pp = {5, 35, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.tailwind[0] == kTailwindTurns - 1 && turnSpeed(s, 2) == 60 &&
	         (sortBySpeed(s) == std::array<std::uint8_t, 4>{2, 1, 3, 0}));
	t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);  // again while up: it fails
	const auto again = actionBy(t, 0);
	PT_CHECK(again && !again->hit && s.tailwind[0] == kTailwindTurns - 2);
	t = step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.tailwind[0] == 0 && (sortBySpeed(s) == std::array<std::uint8_t, 4>{1, 3, 2, 0}));
}

// Sandstorm (battle-moves.md, Sandstorm): five turn ends, failing while up; a sixteenth lost at each but by
// Rock, Ground, Steel and Sand Veil; a Rock defender's Special Defence x 1.5; Sand Veil's accuracy x 0.8;
// Cloud Nine stops it.
void sandstorm() {
	Data d = data();
	constexpr std::uint16_t kSandMove = 97;  // not the ROM's number
	d.moves[kSandMove] = mv(raw(Effect::Sandstorm), raw(MoveKind::Status), 0, raw(Target::Field));
	BattleState s = four(20, 10, 19, 9, 0x5A4D);
	s.battlers[0].moves = {kSandMove, 45, 0, 0};
	s.battlers[0].pp = {5, 35, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].types = {raw(Type::Rock), raw(Type::Rock)};
	s.battlers[3].ability = raw(Ability::SandVeil);
	auto t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.weather == Weather::Sand && s.weatherLeft == kWeatherTurns - 1 &&
	         t->sanded[0] == 100 / kSandShare && t->sanded[1] == 0 && t->sanded[3] == 0);
	PT_CHECK(braced(s, 1).spDefence == 15 && braced(s, 2).spDefence == 10 && veiled(s, 0, 3) &&
	         !veiled(s, 0, 1));
	t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);  // again while up: it fails
	const auto again = actionBy(t, 0);
	PT_CHECK(again && !again->hit && s.weatherLeft == kWeatherTurns - 2);
	s.battlers[2].ability = raw(Ability::CloudNine);
	PT_CHECK(weatherAt(s) == Weather::None && braced(s, 1).spDefence == 10 && !veiled(s, 0, 3));
	s.battlers[2].ability = 0;
	for (int turn = 0; turn < 3; ++turn) {
		t = step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d);
	}
	PT_CHECK(t && s.weather == Weather::None && s.weatherLeft == 0 && t->sanded[0] == 0);
}

// Sunny Day (battle-moves.md, Sunny Day): five turn ends, failing while up, hurting nobody; Sandstorm puts
// sand in its place; a Fire move's damage x 15 / 10 and a Water move's / 2 before the 2 added; Cloud Nine
// stops it.
void sunnyDay() {
	Data d = data();
	constexpr std::uint16_t kSunMove = 97, kSandMove = 98;  // not the ROM's numbers
	d.moves[kSunMove] = mv(raw(Effect::SunnyDay), raw(MoveKind::Status), 0, raw(Target::Field));
	d.moves[kSandMove] = mv(raw(Effect::Sandstorm), raw(MoveKind::Status), 0, raw(Target::Field));
	BattleState s = four(20, 10, 19, 9, 0x5D41);
	s.battlers[0].moves = {kSunMove, kSandMove, 45, 0};
	s.battlers[0].pp = {5, 5, 35, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.weather == Weather::Sun && s.weatherLeft == kWeatherTurns - 1 &&
	         std::ranges::all_of(t->sanded, [](std::uint16_t x) { return x == 0; }));
	t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);  // again while up: it fails
	const auto again = actionBy(t, 0);
	PT_CHECK(again && !again->hit && s.weatherLeft == kWeatherTurns - 2);
	Move fire = mv(0, raw(MoveKind::Special), 40, raw(Target::Chosen)), water = fire, plain = fire;
	fire.type = raw(Type::Fire);
	water.type = raw(Type::Water);
	const auto dealt = [&](const Move &m, Weather w) {
		auto x =
			damage(s.battlers[0], s.battlers[1], m, d.types, false, kRandomTop, false, Screened::None, w);
		return x ? int(*x) - int(kFormulaBase) : -1;
	};
	const int base = dealt(fire, Weather::None);
	PT_CHECK(base > 0 && base == dealt(water, Weather::None) && dealt(fire, Weather::Sun) == base * 15 / 10 &&
	         dealt(water, Weather::Sun) == base / 2 && dealt(water, Weather::Sand) == base &&
	         dealt(plain, Weather::Sun) == dealt(plain, Weather::None));
	s.battlers[2].ability = raw(Ability::CloudNine);
	PT_CHECK(weatherAt(s) == Weather::None);
	s.battlers[2].ability = 0;
	t = step(s, {.player = {Choice{1, 0}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.weather == Weather::Sand && s.weatherLeft == kWeatherTurns - 1);
}

// Roar and Whirlwind (battle-moves.md, Roar and Whirlwind): with no member on the target's side to come in,
// it fails after its accuracy draw; with one, the switch it forces is refused, and in a wild battle the end
// it makes.
void roar() {
	Data d = data();
	constexpr std::uint16_t kRoarMove = 96;  // not the ROM's number
	d.moves[kRoarMove] = mv(raw(Effect::Roar), raw(MoveKind::Status), 0, raw(Target::Chosen));
	d.moves[kRoarMove].accuracy = 100;
	BattleState s = four(20, 10, 19, 9, 0x2A0A);
	s.battlers[0].moves = {kRoarMove, 0, 0, 0};
	s.battlers[0].pp = {20, 0, 0, 0};
	BattleState reserve = s;
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	const auto roared = actionBy(t, 0);
	PT_CHECK(roared && !roared->hit && s.battlers[1].hp > 0 && !s.over);
	reserve.reserves = 1;
	PT_CHECK(!step(reserve, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
	BattleState wild = reserve;
	wild.kind = Kind::Wild;
	wild.reserves = 0;
	PT_CHECK(!step(wild, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
	// The trainer's Roar at a player battler with a third member on the bench: the pick draws until it lands
	// on the bench's place, and the member comes in, the one going out on the bench in its place.
	int switched = 0;
	for (std::uint32_t seed = 1; seed < 40; ++seed) {
		BattleState at = four(20, 10, 19, 9, seed);
		at.battlers[1].moves = {kRoarMove, 0, 0, 0};
		at.battlers[1].pp = {20, 0, 0, 0};
		at.playerBench[0] = at.battlers[2];
		at.playerBench[0].species = 390;
		at.playerBenchMember[0] = 2;
		at.playerReserves = 1;
		at.playerMember = 0;
		at.partnerMember = 1;
		at.playerParty = 3;
		const std::array<std::uint16_t, 2> before{at.battlers[0].species, at.battlers[2].species};
		t = step(at, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		PT_CHECK(t.has_value());
		if (!t || !t->playerForcedIn)
			continue;
		switched += 1;
		const std::uint8_t in = at.battlers[0].species == 390 ? 0 : 2;
		PT_CHECK(*t->playerForcedIn == 2 && at.battlers[in].species == 390);
		PT_CHECK((in == 0 ? at.playerMember : at.partnerMember) == 2);
		PT_CHECK(at.playerBench[0].species == before[in / 2] && at.playerBenchMember[0] == in / 2);
	}
	PT_CHECK(switched > 0);
}

// Rain Dance and Hail (battle-moves.md, Rain Dance and Hail): rain makes a Water move's damage x 15 / 10 and
// a Fire move's / 2; hail takes a sixteenth of the maximum HP from all but Ice types; each fails while up and
// puts itself in place of the other.
void rainAndHail() {
	Data d = data();
	constexpr std::uint16_t kRainMove = 97, kHailMove = 98;  // not the ROM's numbers
	d.moves[kRainMove] = mv(raw(Effect::RainDance), raw(MoveKind::Status), 0, raw(Target::Field));
	d.moves[kHailMove] = mv(raw(Effect::Hail), raw(MoveKind::Status), 0, raw(Target::Field));
	BattleState s = four(20, 10, 19, 9, 0x4A11);
	s.battlers[0].moves = {kHailMove, kRainMove, 45, 0};
	s.battlers[0].pp = {5, 5, 35, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].types = {raw(Type::Ice), raw(Type::Ice)};
	auto t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.weather == Weather::Hail && t->sanded[0] == 100 / kSandShare && t->sanded[1] == 0);
	t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);  // again while up: it fails
	const auto again = actionBy(t, 0);
	PT_CHECK(again && !again->hit && s.weatherLeft == kWeatherTurns - 2);
	t = step(s, {.player = {Choice{1, 0}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.weather == Weather::Rain && t->sanded[0] == 0);
	Move fire = mv(0, raw(MoveKind::Special), 40, raw(Target::Chosen)), water = fire;
	fire.type = raw(Type::Fire);
	water.type = raw(Type::Water);
	const auto dealt = [&](const Move &m, Weather w) {
		auto x =
			damage(s.battlers[0], s.battlers[2], m, d.types, false, kRandomTop, false, Screened::None, w);
		return x ? int(*x) - int(kFormulaBase) : -1;
	};
	const int base = dealt(water, Weather::None);
	PT_CHECK(base > 0 && dealt(water, Weather::Rain) == base * 15 / 10 &&
	         dealt(fire, Weather::Rain) == base / 2 && dealt(water, Weather::Hail) == base);
}

// Chatter (battle-moves.md, Chatter): plain damage by a battler that is not Chatot; the player's Chatot is
// refused, and a foe Chatot draws for its confusion chance.
void chatter() {
	Data d = data();
	constexpr std::uint16_t kChatterMove = 97;  // not the ROM's number
	d.moves[kChatterMove] = mv(raw(Effect::Chatter), raw(MoveKind::Special), 60, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0xC4A7);
	s.battlers[0].moves = {kChatterMove, 0, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	BattleState chatot = s;
	const auto a = actionBy(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d), 0);
	PT_CHECK(a && a->hit && a->damage > 0 && s.battlers[1].condition == 0);
	BattleState foe = chatot;
	chatot.battlers[0].species = kChatot;
	PT_CHECK(!step(chatot, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
	// A foe Chatot draws once more than another foe, for its confusion chance.
	foe.battlers[1].moves = {kChatterMove, 0, 0, 0};
	BattleState other = foe;
	foe.battlers[1].species = kChatot;
	PT_CHECK(step(foe, {.player = {Choice{0, 1}, Choice{0, 1}}}, d) &&
	         step(other, {.player = {Choice{0, 1}, Choice{0, 1}}}, d) && foe.rng != other.rng);
}

// Uproar (battle-moves.md, Uproar): its first hit sets 3 to 6 turns, which lock the user with no PP spent;
// each turn's end lowers them by 1.
void uproar() {
	Data d = data();
	constexpr std::uint16_t kUproarMove = 97;  // not the ROM's number
	d.moves[kUproarMove] = mv(raw(Effect::Uproar), raw(MoveKind::Physical), 50, raw(Target::RandomFoe));
	BattleState s = four(20, 10, 19, 9, 0x0B0A);
	s.battlers[0].moves = {kUproarMove, 45, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	const std::uint32_t turns = (s.battlers[0].condition & kUproarTurns) >> kUproarShift;
	PT_CHECK(t && turns >= kUproarLeast - 1 && turns <= kUproarLeast + kUproarSpread - 2);
	const auto pp = s.battlers[0].pp[0];
	t = step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d);  // the slot asked for is not the one used
	const auto locked = actionBy(t, 0);
	PT_CHECK(locked && locked->move == kUproarMove && s.battlers[0].pp[0] == pp &&
	         (s.battlers[0].condition & kUproarTurns) >> kUproarShift == turns - 1);
}

// Stealth Rock (battle-moves.md, Stealth Rock): rocks on the foes' side, failing while there; a member coming
// in there loses its maximum HP over 8 at a neutral Rock score, over 2 at four times; nothing with Magic
// Guard.
void stealthRock() {
	Data d = data();
	constexpr std::uint16_t kRockMove = 97;  // not the ROM's number
	d.moves[kRockMove] = mv(raw(Effect::StealthRock), raw(MoveKind::Status), 0, raw(Target::FoeSide));
	BattleState s = four(20, 30, 19, 9, 0x5704);
	s.battlers[1].moves = {kRockMove, 0, 0, 0};
	s.battlers[1].pp = {5, 0, 0, 0};
	s.battlers[3].moves = {45, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.rocks[0] && !s.rocks[1]);
	s.battlers[0].hp = 0;
	s.replacing = 0;
	s.playerReserves = 2;
	PT_CHECK(replace(s, 0, fighter(9), d) && s.battlers[0].hp == 100 - 100 / 8);
	constexpr std::uint8_t kSuper = 20;  // the chart's factor in tenths
	d.types.rows = {{raw(Type::Rock), raw(Type::Fire), kSuper}, {raw(Type::Rock), raw(Type::Flying), kSuper}};
	Battler weak = fighter(9);
	weak.types = {raw(Type::Fire), raw(Type::Flying)};
	s.battlers[0].hp = 0;
	s.replacing = 0;
	PT_CHECK(replace(s, 0, weak, d) && s.battlers[0].hp == 100 / 2);
	Battler guarded = fighter(9);
	guarded.ability = raw(Ability::MagicGuard);
	s.battlers[0].hp = 0;
	s.replacing = 0;
	s.playerReserves = 1;
	PT_CHECK(replace(s, 0, guarded, d) && s.battlers[0].hp == 100);
}

// Flail and Reversal (battle-moves.md, Flail and Reversal): the less HP the user has left, the more power.
void flail() {
	Data d = data();
	constexpr std::uint16_t kFlailMove = 99;  // not the ROM's number
	d.moves[kFlailMove] = mv(raw(Effect::Flail), raw(MoveKind::Physical), 1, raw(Target::Chosen));
	const auto dealt = [&](std::uint16_t hp) {
		BattleState s = four(20, 10, 19, 9, 0xF1A1);
		for (Battler &b : s.battlers) {
			b.maxHp = 300;
			b.hp = 300;
		}
		s.battlers[0].hp = hp;
		s.battlers[0].moves = {kFlailMove, 0, 0, 0};
		s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
		const auto a = actionBy(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d), 0);
		return a ? int(a->damage) : -1;
	};
	// 64ths of 300: 4 HP gives 0, raised to 1 (200); 20 gives 4 (150); 100 gives 21 (80); 300 gives 64 (20).
	const int least = dealt(4), low = dealt(20), mid = dealt(100), full = dealt(300);
	PT_CHECK(full > 0 && mid > full && low > mid && least > low);
}

// Protect and Detect (battle-moves.md, Protect and Detect): a protected battler is missed by a move that
// respects it; each use in a row halves the chance, and a failure starts the count again; the last to act
// fails; Feint lifts it.
void protect() {
	Data d = data();
	constexpr auto kProtectMove = static_cast<std::uint16_t>(MoveId::Protect);
	constexpr std::uint16_t kFeintMove = 94;  // not the ROM's number
	constexpr std::int8_t kProtectPriority = 3, kFeintPriority = 2;
	d.moves.resize(kProtectMove + 1u);
	d.moves[kProtectMove] = mv(raw(Effect::Protect), raw(MoveKind::Status), 0, raw(Target::User), kProtectPriority);
	d.moves[kFeintMove] = mv(raw(Effect::Feint), raw(MoveKind::Physical), 50, raw(Target::Chosen), kFeintPriority);
	d.moves[33].flags = kProtectable;
	BattleState s = four(20, 10, 19, 9, 0x9707);
	s.battlers[0].moves = {kProtectMove, 0, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].moves = s.battlers[3].moves = {33, 0, 0, 0};
	std::uint8_t uses = 0;
	bool failed = false;
	for (int turn = 0; turn < 8; ++turn) {
		const std::uint16_t hp = s.battlers[0].hp;
		auto t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);
		const auto a = actionBy(t, 0);
		PT_CHECK(a.has_value());
		if (!a) {
			return;
		}
		failed = failed || !a->hit;
		uses = a->hit ? static_cast<std::uint8_t>(std::min(uses + 1, 3)) : 0;
		PT_CHECK(s.protects[0] == uses && (!a->hit || s.battlers[0].hp == hp));
	}
	PT_CHECK(failed);
	BattleState last = four(20, 10, 19, 9, 0x9707);
	for (Battler &b : last.battlers) {
		b.moves = {kProtectMove, 0, 0, 0};
	}
	auto t = step(last, {.player = {Choice{0, 0}, Choice{0, 2}}}, d);
	const auto slowest = actionBy(t, 3);
	PT_CHECK(slowest && !slowest->hit && last.protects[3] == 0);
	BattleState feint = four(20, 10, 19, 9, 0x9707);
	feint.battlers[0].moves = feint.battlers[2].moves = {kProtectMove, 0, 0, 0};
	feint.battlers[1].moves = feint.battlers[3].moves = {kFeintMove, 0, 0, 0};
	t = step(feint, {.player = {Choice{0, 0}, Choice{0, 2}}}, d);
	const auto struck = actionBy(t, 1);  // the faster foe's Feint meets a protection, whichever it aims at
	PT_CHECK(struck && struck->hit && struck->damage > 0);
}

// Taunt (battle-moves.md, Taunt): 3 to 5 turns, counting the turn's end of the use; it fails at a target
// already taunted; a taunted battler's move of power 0 is barred as it comes, and cannot be chosen.
void taunt() {
	Data d = data();
	constexpr std::uint16_t kTauntMove = 93;  // not the ROM's number
	constexpr std::int8_t kTauntPriority = 1;  // so it comes before the foes' Growl
	d.moves[kTauntMove] = mv(raw(Effect::Taunt), raw(MoveKind::Status), 0, raw(Target::Chosen), kTauntPriority);
	BattleState s = four(20, 10, 19, 9, 0x7A07);
	s.battlers[0].moves = {kTauntMove, 33, 0, 0};
	s.battlers[2].moves = {33, 0, 0, 0};
	s.battlers[1].moves = {45, 0, 0, 0};  // Growl alone: barred once taunted
	s.battlers[3].moves = {33, 0, 0, 0};
	s.battlers[1].pp = {35, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 3}}}, d);
	PT_CHECK(t && t->barred[1] && s.taunted[1] >= kTauntLeast - 1 && s.taunted[1] <= kTauntMost - 1 &&
	         s.battlers[1].pp[0] == 35);
	const std::uint8_t left = s.taunted[1];
	PT_CHECK(!step(s, {.player = {Choice{0, 1}, Choice{1, 3}}}, d));  // the AI's only move is barred
	BattleState again = four(20, 10, 19, 9, 0x7A07);
	again.battlers[0].moves = {kTauntMove, 0, 0, 0};
	again.battlers[1].moves = again.battlers[3].moves = again.battlers[2].moves = {33, 0, 0, 0};
	again.taunted[1] = left;
	t = step(again, {.player = {Choice{0, 1}, Choice{0, 3}}}, d);
	const auto failed = actionBy(t, 0);
	PT_CHECK(failed && !failed->hit && again.taunted[1] == left - 1);
	BattleState chosen = four(20, 10, 19, 9, 0x7A07);
	chosen.battlers[0].moves = {45, 33, 0, 0};
	chosen.battlers[0].pp = {35, 35, 0, 0};
	chosen.battlers[2].moves = chosen.battlers[1].moves = chosen.battlers[3].moves = {33, 0, 0, 0};
	chosen.taunted[0] = kTauntLeast;
	PT_CHECK(!step(chosen, {.player = {Choice{0, 1}, Choice{0, 3}}}, d));
	PT_CHECK(step(chosen, {.player = {Choice{1, 1}, Choice{0, 3}}}, d) && chosen.taunted[0] == kTauntLeast - 1);
}

// Curse (battle-moves.md, Curse): another user's Speed down, Attack and Defence up; a Ghost pays half its
// maximum HP to curse the target, which loses a quarter at each turn's end, and fails at a target already
// cursed.
void curse() {
	Data d = data();
	constexpr std::uint16_t kCurseMove = 92;  // not the ROM's number
	d.moves[kCurseMove] = mv(raw(Effect::Curse), raw(MoveKind::Status), 0, raw(Target::Chosen));
	d.moves[kCurseMove].accuracy = 0;
	BattleState s = four(20, 10, 19, 9, 0xC025);
	s.battlers[0].moves = {kCurseMove, 0, 0, 0};
	s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {33, 0, 0, 0};  // Tackle: no stage change
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.battlers[0].stages[Speed] == kNeutralStage - 1 && s.battlers[0].stages[Attack] == kNeutralStage + 1 &&
	         s.battlers[0].stages[Defence] == kNeutralStage + 1);
	BattleState g = four(20, 10, 19, 9, 0xC025);
	g.battlers[0].types = {raw(Type::Ghost), raw(Type::Ghost)};
	g.battlers[0].moves = {kCurseMove, 0, 0, 0};
	g.battlers[2].moves = g.battlers[1].moves = g.battlers[3].moves = {45, 0, 0, 0};
	const std::uint16_t full = g.battlers[0].hp, foeMax = g.battlers[1].maxHp, foeHp = g.battlers[1].hp;
	t = step(g, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && (g.battlers[1].condition & kCursed) != 0 && g.battlers[0].hp == full - g.battlers[0].maxHp / 2 &&
	         t->cursed[1] == foeMax / 4 && g.battlers[1].hp == foeHp - foeMax / 4);
	const std::uint16_t paid = g.battlers[0].hp;
	t = step(g, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);  // already cursed: it fails, and costs nothing
	const auto again = actionBy(t, 0);
	PT_CHECK(again && !again->hit && g.battlers[0].hp == paid);
}

// Spite (battle-moves.md, Spite): the target's last move loses 4 PP, or what it has left; with no last move
// it fails.
void spite() {
	Data d = data();
	constexpr std::uint16_t kSpiteMove = 91;  // not the ROM's number
	constexpr std::uint8_t kLow = 2;
	d.moves[kSpiteMove] = mv(raw(Effect::Spite), raw(MoveKind::Status), 0, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0x5917);
	s.battlers[0].moves = {kSpiteMove, 0, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].moves = s.battlers[3].moves = {33, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);  // battler 1 has not moved yet: it fails
	const auto first = actionBy(t, 0);
	PT_CHECK(first && !first->hit && s.used[1] == 33);
	const std::uint8_t pp = s.battlers[1].pp[0];
	t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	const auto second = actionBy(t, 0);
	PT_CHECK(second && second->hit && s.battlers[1].pp[0] == pp - kSpitePp - 1);  // its own use takes 1 too
	s.battlers[1].pp[0] = kLow;
	s.battlers[1].speed = 30;  // first now: its Tackle leaves 1, and Spite takes that
	t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	const auto third = actionBy(t, 0);
	PT_CHECK(third && third->hit && s.battlers[1].pp[0] == 0);
}

// Gust (battle.md, Gust) is plain damage while no battler is in the air; Splash (battle.md, Splash) does nothing.
void gustAndSplash() {
	Data d = data();
	constexpr std::uint16_t kGustMove = 90, kSplashMove = 89;  // not the ROM's numbers
	d.moves[kGustMove] = mv(raw(Effect::Gust), raw(MoveKind::Physical), 35, raw(Target::Chosen));
	d.moves[kSplashMove] = mv(raw(Effect::Splash), raw(MoveKind::Status), 0, raw(Target::User));
	d.moves[kSplashMove].accuracy = 0;
	const auto run = [&](std::uint16_t move) {
		BattleState s = four(20, 10, 19, 9, 0x6057);
		s.battlers[0].moves = {move, 0, 0, 0};
		s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		return t ? s : BattleState{};
	};
	const BattleState gust = run(kGustMove), tackle = run(33), splash = run(kSplashMove);
	PT_CHECK(gust.count == 4 && gust.battlers[1].hp == tackle.battlers[1].hp && gust.battlers[1].hp < 100);
	PT_CHECK(splash.count == 4 && splash.battlers[1].hp == 100 && splash.battlers[0].stages == tackle.battlers[0].stages);
}

// Charge (battle-moves.md, Charge): the mark, sp. def +1 even at a repeat, an Electric move at double power,
// and the mark gone after the next turn's end.
void charge() {
	Data d = data();
	constexpr std::uint16_t kChargeMove = 88, kSparkMove = 87;  // not the ROM's numbers
	d.moves[kChargeMove] = mv(raw(Effect::Charge), raw(MoveKind::Status), 0, raw(Target::User));
	d.moves[kChargeMove].accuracy = 0;
	d.moves[kChargeMove].type = raw(Type::Electric);
	d.moves[kSparkMove] = mv(raw(Effect::PlainDamage), raw(MoveKind::Physical), 40, raw(Target::Chosen));
	d.moves[kSparkMove].type = raw(Type::Electric);
	BattleState s = four(20, 10, 19, 9, 0xC4A6);
	s.battlers[0].moves = {kChargeMove, kSparkMove, 0, 0};
	s.battlers[0].pp = {20, 20, 0, 0};
	s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
	PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
	PT_CHECK((s.battlers[0].moveEffects & kCharged) != 0 && s.charged[0] == 1 && s.battlers[0].stages[SpDefence] == 7);
	PT_CHECK(charged(d.moves[kSparkMove], s.battlers[0]).power == 80);
	PT_CHECK(charged(d.moves[33], s.battlers[0]).power == 35);
	PT_CHECK(step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d).has_value());
	PT_CHECK((s.battlers[0].moveEffects & kCharged) == 0 && s.charged[0] == 0 && s.battlers[1].hp < 100);
	s.battlers[0].stages[SpDefence] = kMaxStage;
	PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
	PT_CHECK((s.battlers[0].moveEffects & kCharged) != 0 && s.battlers[0].stages[SpDefence] == kMaxStage);
}

// Magnitude (battle-moves.md, Magnitude): its bands, and one use that strikes every other battler.
void magnitude() {
	PT_CHECK(kMagnitudeBands.front().second == 10 && kMagnitudeBands.back().first == kMagnitudeSpan &&
	         kMagnitudeBands.back().second == 150);
	Data d = data();
	constexpr std::uint16_t kMagnitudeMove = 86;  // not the ROM's number
	d.moves[kMagnitudeMove] = mv(raw(Effect::Magnitude), raw(MoveKind::Physical), 1, raw(Target::AllOthers));
	d.moves[kMagnitudeMove].type = raw(Type::Ground);
	BattleState s = four(20, 10, 19, 9, 0x3A61);
	s.battlers[0].moves = {kMagnitudeMove, 0, 0, 0};
	s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t.has_value() && s.battlers[1].hp < 100 && s.battlers[2].hp < 100 && s.battlers[3].hp < 100);
	PT_CHECK(s.battlers[0].hp == 100);
}

// Endeavor (battle-moves.md, Endeavor): the target's HP down to the user's; no change at a target with no
// more.
void endeavor() {
	Data d = data();
	constexpr std::uint16_t kEndeavorMove = 85;  // not the ROM's number
	d.moves[kEndeavorMove] = mv(raw(Effect::Endeavor), raw(MoveKind::Physical), 1, raw(Target::Chosen));
	const auto run = [&](std::uint16_t own) {
		BattleState s = four(20, 10, 19, 9, 0xE4DE);
		s.battlers[0].moves = {kEndeavorMove, 0, 0, 0};
		s.battlers[0].pp = {5, 0, 0, 0};
		s.battlers[0].hp = own;
		s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		return t ? s : BattleState{};
	};
	const BattleState low = run(30), even = run(100);
	PT_CHECK(low.count == 4 && (low.battlers[1].hp == 30 || low.battlers[1].hp == 100));
	PT_CHECK(even.count == 4 && even.battlers[1].hp == 100);
}

// Rage (battle-moves.md, Rage): a hit leaves the mark, each later hit on the user raises its attack, and the
// mark goes as it acts with another move; the attack it gained stays.
void rage() {
	Data d = data();
	constexpr std::uint16_t kRageMove = 84;  // not the ROM's number
	d.moves[kRageMove] = mv(raw(Effect::Rage), raw(MoveKind::Physical), 20, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0x2A6E);
	s.battlers[0].moves = {kRageMove, 33, 0, 0};
	s.battlers[0].pp = {20, 35, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].moves = s.battlers[3].moves = {33, 0, 0, 0};
	s.battlers[1].speed = s.battlers[3].speed = 5;  // the foes strike after the Rage
	PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
	const std::uint8_t raised = s.battlers[0].stages[Attack];
	PT_CHECK((s.battlers[0].condition & kRaging) != 0 && raised > kNeutralStage && s.battlers[0].hp < 100);
	// wiped as the raging battler chooses another move (battle-moves.md, Rage)
	s.battlers[0].condition |= kCurled;
	PT_CHECK(step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d).has_value());
	PT_CHECK(s.battlers[0].condition == 0 && s.battlers[0].stages[Attack] >= raised);
}

// Hidden Power (battle-moves.md, Hidden Power): its type and power from the IVs.
void hiddenPower() {
	Move m = mv(raw(Effect::HiddenPower), raw(MoveKind::Special), 1, raw(Target::Chosen));
	Battler b = fighter(10);
	b.ivs = 0;
	PT_CHECK(hidden(m, b).power == 30 && hidden(m, b).type == 1);
	b.ivs = 0x3FFFFFFF;  // every IV 31
	PT_CHECK(hidden(m, b).power == 70 && hidden(m, b).type == raw(Type::Dark));
	b.ivs = 2u << 25;  // only sp. def's second bit
	PT_CHECK(hidden(m, b).power == 50 && hidden(m, b).type == 1);
	b.ivs = 0x0F0F0F0F;
	PT_CHECK(hidden(mv(0, 0, 35, 0x00), b).power == 35);
}

// Encore (battle-moves.md, Encore): it holds the target to its last move for 3 to 7 counts, and fails at a
// target that has not moved.
void encore() {
	Data d = data();
	constexpr std::uint16_t kEncoreMove = 83;  // not the ROM's number
	d.moves[kEncoreMove] = mv(raw(Effect::Encore), raw(MoveKind::Status), 0, raw(Target::Chosen));
	const auto run = [&](std::uint16_t last) {
		BattleState s = four(20, 10, 19, 9, 0xE7C0);
		s.battlers[0].moves = {kEncoreMove, 0, 0, 0};
		s.battlers[0].pp = {5, 0, 0, 0};
		s.battlers[1].moves = {33, 45, 0, 0};
		s.battlers[1].pp = {35, 35, 0, 0};
		s.used[1] = last;
		s.battlers[2].moves = s.battlers[3].moves = {45, 0, 0, 0};
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		return t ? s : BattleState{};
	};
	const BattleState held = run(45), fresh = run(0);
	PT_CHECK(held.count == 4 && held.encored[1] == 45 && held.encoreSlot[1] == 1);
	PT_CHECK(held.encoreLeft[1] >= kEncoreLeast - 1 && held.encoreLeft[1] <= kEncoreMost - 1);
	PT_CHECK(fresh.count == 4 && fresh.encored[1] == 0);
}

// Self-Destruct (battle-moves.md, Self-Destruct): the user faints and every other battler, the ally too,
// takes a hit; Damp on the field is refused.
void selfdestruct() {
	Data d = data();
	constexpr std::uint16_t kBlastMove = 82;  // not the ROM's number
	d.moves[kBlastMove] = mv(raw(Effect::Selfdestruct), raw(MoveKind::Physical), 200, raw(Target::AllOthers));
	const auto start = [&] {
		BattleState s = four(20, 10, 19, 9, 0x5D17);
		s.battlers[0].moves = {kBlastMove, 0, 0, 0};
		s.battlers[0].pp = {5, 0, 0, 0};
		s.battlers[1].moves = s.battlers[2].moves = s.battlers[3].moves = {45, 0, 0, 0};
		return s;
	};
	BattleState s = start();
	PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
	PT_CHECK(s.battlers[0].hp == 0 && s.battlers[1].hp < 100 && s.battlers[2].hp < 100 && s.battlers[3].hp < 100);
	BattleState damp = start();
	damp.battlers[3].ability = raw(Ability::Damp);
	PT_CHECK(!step(damp, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
}

// Rollout (battle-moves.md, Rollout): the lock for five uses, PP spent on the first only, and the chain's end
// at the fifth.
void rollout() {
	Data d = data();
	constexpr std::uint16_t kRolloutMove = 81;  // not the ROM's number
	d.moves[kRolloutMove] = mv(raw(Effect::Rollout), raw(MoveKind::Physical), 30, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0x7011);
	s.battlers[0].moves = {kRolloutMove, 33, 0, 0};
	s.battlers[0].pp = {20, 35, 0, 0};
	s.battlers[1].moves = s.battlers[2].moves = s.battlers[3].moves = {45, 0, 0, 0};
	for (std::uint8_t b : {std::uint8_t{1}, std::uint8_t{3}}) {
		s.battlers[b].hp = s.battlers[b].maxHp = 999;
	}
	for (std::uint8_t use = 1; use <= kRolloutUses; ++use) {
		// Tackle chosen after the first use: the lock takes the slot.
		const std::uint8_t chosen = use == 1 ? 0 : 1;
		PT_CHECK(step(s, {.player = {Choice{chosen, 1}, Choice{0, 1}}}, d).has_value());
		const bool last = use == kRolloutUses;
		PT_CHECK(s.rolls[0] == kRolloutUses - use && ((s.battlers[0].condition & kRollLock) != 0) == !last);
	}
	PT_CHECK(s.battlers[0].pp[0] == 19 && s.battlers[0].pp[1] == 35);
}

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

// Assist (battle-moves.md, Assist): one draw picks a move of the partner's, which plays as if chosen; with
// none to pick it fails with no draw; a side with a member in reserve is refused.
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
	PT_CHECK(!step(reserve, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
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
	         second->actions.front().move == 45);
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
// fails.
void tickle() {
	Data d = data();
	constexpr std::uint16_t kTickleMove = 84;  // not the ROM's number
	d.moves[kTickleMove] = mv(raw(Effect::Tickle), raw(MoveKind::Status), 0, raw(Target::Chosen));
	const auto run = [&](std::uint8_t start) {
		BattleState s = four(20, 10, 19, 9, 0x71C1);
		s.battlers[0].moves = {kTickleMove, 0, 0, 0};
		s.battlers[2].moves = {61, 0, 0, 0};
		s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
		s.battlers[1].stages[Attack] = s.battlers[1].stages[Defence] = start;
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		PT_CHECK(t.has_value());
		return s.battlers[1].stages;
	};
	const auto lowered = run(kNeutralStage);
	PT_CHECK(lowered[Attack] == kNeutralStage - 1 && lowered[Defence] == kNeutralStage - 1);
	const auto limited = run(kMinStage);
	PT_CHECK(limited[Attack] == kMinStage && limited[Defence] == kMinStage);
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

// Worry Seed (battle-moves.md, Worry Seed): the target's ability becomes Insomnia; at Multitype it fails.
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
// nothing, with Klutz too; another hold effect, or a berry with Klutz, is refused.
void heldItems() {
	Data d = data();
	constexpr std::uint16_t kShare = 1, kFlat = 2, kOther = 3, kInert = 4;  // not the ROM's numbers
	constexpr std::uint8_t kSitrusShare = 25, kOranHeal = 10, kUnplayed = 0x0A;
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
	PT_CHECK(!step(klutz, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
}

// Earthquake (battle-moves.md, Earthquake): every other battler, the user's partner too; refused beside
// Levitate.
void earthquake() {
	Data d = data();
	constexpr std::uint16_t kQuake = 92;  // not the ROM's number
	d.moves[kQuake] = mv(raw(Effect::Earthquake), raw(MoveKind::Physical), 100, raw(Target::AllOthers));
	d.moves[kQuake].type = raw(Type::Ground);
	BattleState s = four(20, 10, 19, 9, 0xEA57);
	s.battlers[0].moves = {kQuake, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.battlers[2].hp < s.battlers[2].maxHp && s.battlers[3].hp < s.battlers[3].maxHp);
	BattleState l = four(20, 10, 19, 9, 0xEA57);
	l.battlers[0].moves = {kQuake, 0, 0, 0};
	l.battlers[2].ability = raw(Ability::Levitate);
	PT_CHECK(!step(l, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
}

// The draws from `before` to `after`, at most `limit`; -1 past it.
int drawsBetween(sim::Lcg before, const sim::Lcg &after, int limit = 200) {
	for (int n = 0; n <= limit; ++n, before.next())
		if (before.state == after.state)
			return n;
	return -1;
}

// Flag 7's Gravity block (battle-moves.md, Gravity): one draw for each foe that floats, in each target's
// walk; none for the AI's own side; a fainted slot refused.
void gravityAi() {
	Data d = data();
	constexpr std::uint16_t kGravityMove = 93;  // not the ROM's number
	d.moves[kGravityMove] = mv(raw(Effect::Gravity), raw(MoveKind::Status), 0, raw(Target::Field));
	d.moves[kGravityMove].accuracy = 0;
	const auto draws = [&](auto edit) {
		BattleState t = four(9, 10, 9, 9, 0xC0FFEE);
		t.battlers[1].moves = {kGravityMove, 33, 0, 0};
		t.battlers[1].pp = {5, 35, 0, 0};
		edit(t);
		const sim::Lcg before = t.rng;
		auto c = chooseEnemy(t, 1, d);
		return c ? drawsBetween(before, t.rng) : -1;
	};
	const int plain = draws([](BattleState &) {});
	const auto flying = std::array<std::uint8_t, 2>{raw(Type::Flying), raw(Type::Flying)};
	PT_CHECK(plain > 0 && draws([&](BattleState &t) { t.battlers[0].types = flying; }) == plain + 2);
	PT_CHECK(draws([&](BattleState &t) { t.battlers[3].types = flying; }) == plain);
	PT_CHECK(draws([](BattleState &t) { t.gravity = 1; }) == plain);
	PT_CHECK(draws([](BattleState &t) { t.battlers[2].hp = 0; }) == -1);
}

void ai() {
	const Data d = data();
	BattleState s = four(9, 10, 9, 9, 0x12345678);
	sim::Lcg before = s.rng;
	auto c = chooseEnemy(s, 1, d);
	// The pick, four values; each foe four values, flag 7's chance and a tie-break; the ally four and a tie-break;
	// the target's tie-break: 23 draws.
	for (int i = 0; i < 23; ++i)
		before.next();
	PT_CHECK(c && c->slot == 0 && (c->target == 0 || c->target == 2) && s.rng.state == before.state);
	int to0 = 0, to2 = 0;
	for (std::uint32_t seed = 0; seed < 200; ++seed) {
		BattleState t = four(9, 10, 9, 9, seed * 7919u);
		auto e = chooseEnemy(t, 3, d);
		PT_CHECK(e && e->target != 1);
		to0 += e && e->target == 0;
		to2 += e && e->target == 2;
	}
	PT_CHECK(to0 > 50 && to2 > 50);
	s.battlers[0].hp = 0;  // one foe left: always it
	auto only = chooseEnemy(s, 1, d);
	PT_CHECK(only && only->target == 2);
	PT_CHECK(!chooseEnemy(s, 0, d));
}

// Only the first foe scores with the trainer's flags: flag 0 takes 10 from a sleep move at a battler with a status for
// battler 1 alone (battle-doubles.md, Double battles: each foe's flags).
void flagsPerFoe() {
	const Data d = data();
	int sleeps1 = 0, sleeps3 = 0;
	for (std::uint32_t seed = 0; seed < 200; ++seed) {
		BattleState t = four(9, 10, 9, 9, seed * 7919u);
		t.battlers[0].status = t.battlers[2].status = 2;
		for (const std::uint8_t b : {std::uint8_t{1}, std::uint8_t{3}}) {
			t.battlers[b].moves = {95, 33, 0, 0};
			t.battlers[b].pp = {15, 35, 0, 0};
		}
		auto first = chooseEnemy(t, 1, d);
		auto second = chooseEnemy(t, 3, d);
		PT_CHECK(first && second);
		sleeps1 += first && first->slot == 0;
		sleeps3 += second && second->slot == 0;
	}
	PT_CHECK(sleeps1 == 0 && sleeps3 > 20);
}

void turns() {
	const Data d = data();
	BattleState s = four(30, 20, 10, 5, 99);
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 3}}}, d);
	PT_CHECK(t && t->actions.size() == 4 && t->actions[0].battler == 0 && t->actions[3].battler == 3 && s.turns == 1);
	PT_CHECK(s.battlers[0].pp[0] == 34 && s.battlers[3].pp[0] == 34);

	BattleState growl = four(30, 20, 10, 5, 99);  // both foes, in speed order
	growl.battlers[0].moves[0] = 45;
	auto g = step(growl, {.player = {Choice{0, 1}, Choice{0, 3}}}, d);
	PT_CHECK(g && g->actions.size() == 5 && g->actions[0].target == 1 && g->actions[1].target == 3);
	PT_CHECK(g && growl.battlers[1].stages[Attack] == 5 && growl.battlers[3].stages[Attack] == 5);

	BattleState retarget = four(30, 20, 10, 5, 3);  // aimed at a foe that is down: the other
	retarget.battlers[1].hp = 0;
	auto r = step(retarget, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(r && r->actions[0].target == 3);

	BattleState ally = four(30, 20, 10, 5, 3);
	PT_CHECK(!step(ally, {.player = {Choice{0, 2}, Choice{0, 1}}}, d));
	BattleState quick = four(30, 20, 10, 5, 3);  // the slowest with priority +1 moves first
	quick.battlers[3].moves[0] = 98;
	auto first = step(quick, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(first && !first->actions.empty() && first->actions[0].battler == 3);
	BattleState spread = four(30, 20, 10, 5, 3);
	spread.battlers[2].moves[0] = 57;
	PT_CHECK(!step(spread, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
	BattleState two = four(30, 20, 10, 5, 3);
	two.battlers[1].hp = two.battlers[2].hp = two.battlers[3].hp = 0;
	PT_CHECK(!step(two, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
	BattleState speed = four(30, 20, 10, 5, 3);
	speed.battlers[0].stages[Speed] = 0;  // 30 × 10 / 40 = 7: after battler 2's 10 (battle.md, Stages)
	auto slowed = step(speed, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(slowed && slowed->actions.size() == 4 && slowed->actions[2].battler == 0);

	BattleState last = four(30, 20, 10, 5, 3);  // the last foe falls: over
	last.battlers[3].hp = 0;
	last.battlers[1].hp = 1;
	auto end = step(last, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(end && last.over && last.battlers[1].hp == 0 && !step(last, {}, d));
	// 64 × 6 / 7 = 54, shared by two: 27, × 3 / 2 in a trainer battle: 40 each (battle-doubles.md, Double
	// battles).
	PT_CHECK(end && end->gains.size() == 2 && end->gains[0].battler == 0 && end->gains[1].battler == 2 &&
	         end->gains[0].gain.experience == 40 && last.battlers[2].experience == 256);
}

// Stat-stage moves on the user and on one chosen foe, and a fainted battler's stages back to neutral.
void statMoves() {
	const Data d = data();
	PT_CHECK(played(61, d) && played(62, d) && !played(63, d));
	BattleState s = four(30, 20, 10, 5, 0x1234);
	s.battlers[0].moves[0] = 61;
	s.battlers[2].moves[0] = 62;
	s.battlers[1].stages[Attack] = 4;
	s.battlers[3].stages[Attack] = 4;
	s.battlers[3].hp = 1;
	auto t = step(s, {.player = {Choice{0, 0}, Choice{0, 3}}}, d);
	PT_CHECK(t && s.battlers[0].stages[Defence] == 7 && s.battlers[0].pp[0] == 34);
	PT_CHECK(t && s.battlers[3].stages[SpDefence] == 4 && s.battlers[1].stages[Attack] == 4);
	BattleState top = four(30, 20, 10, 5, 0x1234);
	top.battlers[0].moves[0] = 61;
	top.battlers[0].stages[Defence] = 12;  // at the limit: no change, the PP still spent
	auto u = step(top, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);
	PT_CHECK(u && top.battlers[0].stages[Defence] == 12 && top.battlers[0].pp[0] == 34);
	BattleState scored = four(30, 20, 10, 5, 0x1234);  // flag 7 beside a damaging move; alone, refused (O90)
	scored.battlers[1].moves = {33, 62, 0, 0};
	scored.battlers[1].pp = {35, 35, 0, 0};
	PT_CHECK(chooseEnemy(scored, 1, d));
	scored.battlers[1].moves = {62, 0, 0, 0};
	PT_CHECK(!chooseEnemy(scored, 1, d));
	BattleState fall = four(30, 20, 10, 5, 0x1234);
	fall.battlers[1].hp = 1;
	fall.battlers[1].stages[Attack] = 4;
	auto v = step(fall, {.player = {Choice{0, 1}, Choice{0, 3}}}, d);
	PT_CHECK(v && fall.battlers[1].hp == 0 && fall.battlers[1].stages[Attack] == kNeutralStage);
}

// A fainted player battler with a member left waits after the turn; replace brings the member in.
void replacements() {
	const Data d = data();
	BattleState s = four(30, 20, 10, 5, 0x55);
	s.playerReserves = 1;
	s.battlers[0].hp = 1;
	s.battlers[1].moves[0] = s.battlers[3].moves[0] = 33;
	BattleState none = s;
	none.playerReserves = 0;
	bool fell = false;
	for (std::uint32_t seed = 0; seed < 64 && !fell; ++seed) {
		BattleState t = s;
		t.rng.state = seed;
		BattleState u = none;
		u.rng.state = seed;
		auto turn = step(t, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		auto plain = step(u, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		if (!turn || !plain || t.battlers[0].hp != 0)
			continue;
		fell = true;
		// Two more sorts, then the wait: no closing pass or sort yet.
		PT_CHECK(t.replacing == 0 && u.replacing == 4 && !step(t, {}, d));
		Battler fresh = fighter(30);
		PT_CHECK(!replace(t, 2, fresh, d));
		fresh.hp = 0;
		PT_CHECK(!replace(t, 0, fresh, d));
		fresh.hp = 77;
		PT_CHECK(replace(t, 0, fresh, d) && t.battlers[0].hp == 77 && t.playerReserves == 0 &&
		         t.replacing == 4);
		PT_CHECK(!replace(t, 0, fresh, d) && step(t, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
	}
	PT_CHECK(fell);
	BattleState both = four(30, 20, 10, 5, 0x55);  // both player battlers down with a member left: refused
	both.playerReserves = 1;
	both.battlers[0].hp = both.battlers[2].hp = 1;
	both.battlers[0].speed = both.battlers[2].speed = 1;
	both.battlers[1].attack = both.battlers[3].attack = 200;
	PT_CHECK(!step(both, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
}

// A move at every battler but the user hits each standing one in speed order, the ally too, with the 3/4 while at
// least 2 battlers other than the target stand, the user counted (battle-doubles.md, Discharge).
void allOthers() {
	const Data d = data();
	BattleState s = four(30, 20, 40, 5, 0x1234);
	s.aiFlags = 0;
	s.battlers[0].moves[0] = 58;
	s.criticals = false;
	BattleState lone = s;
	lone.battlers[2].hp = lone.battlers[3].hp = 0;  // only the user and one foe: full damage
	auto turn = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	auto alone = step(lone, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(turn && alone);
	std::vector<std::uint8_t> hit;
	std::uint16_t spread = 0;
	for (const Action &a : turn->actions) {
		if (a.battler == 0) {
			hit.push_back(a.target);
			spread = a.target == 1 ? a.damage : spread;
		}
	}
	PT_CHECK((hit == std::vector<std::uint8_t>{2, 1, 3}));
	std::uint16_t full = 0;
	for (const Action &a : alone->actions) {
		full = a.battler == 0 && a.target == 1 ? a.damage : full;
	}
	PT_CHECK(spread > 0 && full > spread);
}

// What a menu may offer, and the choices chooseDouble takes before a turn.
void menuChecks() {
	const Data d = data();
	PT_CHECK(played(33, d) && played(45, d));
	PT_CHECK(played(98, d) && !played(57, d) && !played(0, d) && !played(500, d));
	BattleState s = four(30, 20, 10, 5, 99);
	PT_CHECK(aimed(s, 0, Choice{0, 1}, d) && aimed(s, 2, Choice{0, 3}, d));
	PT_CHECK(!aimed(s, 0, Choice{0, 2}, d) && !aimed(s, 0, Choice{1, 1}, d));
	s.battlers[3].hp = 0;
	PT_CHECK(!aimed(s, 2, Choice{0, 3}, d) && aimed(s, 2, Choice{0, 1}, d));
	s.battlers[0].moves[0] = 45;  // both foes: the target is not used
	PT_CHECK(aimed(s, 0, Choice{0, 3}, d));
	s.battlers[0].moves[0] = 57;
	PT_CHECK(!aimed(s, 0, Choice{0, 1}, d));
}

// A hold ends when its trapper's place is filled (battle-moves.md, Wrap and Bind); others' holds stay.
void heldUntilReplaced() {
	BattleState s = four(9, 10, 9, 9, 0x1234);
	s.battlers[0].hp = 0;
	s.replacing = 0;
	s.playerReserves = 1;
	s.battlers[1].condition = 3u << 13;
	s.trapper[1] = 0;
	s.battlers[3].condition = 2u << 13;
	s.trapper[3] = 2;
	PT_CHECK(replace(s, 0, fighter(9), data()).has_value());
	PT_CHECK(s.battlers[1].condition == 0 && s.trapper[1] == 4);
	PT_CHECK(s.battlers[3].condition == 2u << 13 && s.trapper[3] == 2);
}

void saveAndLoad() {
	BattleState s = four(9, 10, 9, 9, 0xDEADBEEF);
	s.turns = 3;
	s.criticals = false;
	s.playerId = 0x12345678;
	s.battlers[2].stages[Defence] = 4;
	s.playerReserves = 2;
	s.replacing = 2;
	s.trapper = {4, 0, 4, 2};
	s.chant = {0, 5};
	s.safeguard = {3, 0};
	s.tailwind = {0, 2};
	s.weather = Weather::Sand;
	s.weatherLeft = 4;
	s.rocks = {false, true};
	s.battlers[1].form = 1;
	s.locked = {0, 2, 0, 0};
	s.lockedBy = {4, 2, 4, 4};
	auto bytes = save(s);
	auto back = load(bytes);
	PT_CHECK(back && *back == s);
	bytes[10] ^= 1;
	PT_CHECK(!load(bytes));
	PT_CHECK(!load(std::vector<std::uint8_t>(bytes.begin(), bytes.end() - 1)));
}

// The record battle_doubles.py writes: per case, the four battlers, then per turn the generator before it, the slots
// and targets chosen, its draws and the four battlers after.
struct Recorded {
	struct After {
		std::uint32_t rng = 0;
		std::array<std::uint8_t, 4> slots{}, targets{};
		std::array<Battler, 4> battlers{};
	};
	std::string name;
	std::vector<std::uint32_t> money;  // the player's at the case's start and end, in records made since multi battles
	std::array<Battler, 4> start{};
	std::vector<After> turns;
};

bool readBattler(std::istringstream &in, Battler &b) {
	unsigned v[40];
	for (unsigned &x : v)
		if (!(in >> x))
			return false;
	b.species = std::uint16_t(v[0]);
	b.types = {std::uint8_t(v[1]), std::uint8_t(v[2])};
	b.level = std::uint8_t(v[3]);
	b.attack = std::uint16_t(v[4]);
	b.defence = std::uint16_t(v[5]);
	b.speed = std::uint16_t(v[6]);
	b.spAttack = std::uint16_t(v[7]);
	b.spDefence = std::uint16_t(v[8]);
	b.hp = std::uint16_t(v[9]);
	b.maxHp = std::uint16_t(v[10]);
	for (std::size_t i = 0; i < 4; ++i) {
		b.moves[i] = std::uint16_t(v[11 + i]);
		b.pp[i] = std::uint8_t(v[15 + i]);
	}
	for (std::size_t i = 0; i < 8; ++i)
		b.stages[i] = std::uint8_t(v[19 + i]);
	b.ability = std::uint8_t(v[27]);
	b.status = v[28];
	b.condition = v[29];
	b.personality = v[30];
	b.ivs = v[31];
	b.experience = v[32];
	for (std::size_t i = 0; i < 6; ++i)
		b.effort[i] = std::uint8_t(v[33 + i]);
	b.trainerId = v[39];
	if (unsigned effects = 0; in >> effects)  // the move-effect word, in records made since Imprison
		b.moveEffects = effects;
	// The counter word, in records made since Magnet Rise: its bits 10-12 hold a counter the engine does not play.
	if (unsigned counters = 0; in >> counters)
		b.counters = counters & (kRiseTurns | kMimicked);
	if (unsigned item = 0; in >> item)  // the held item, in records made since the berries
		b.item = std::uint16_t(item);
	if (unsigned friendship = 0; in >> friendship)  // in records made since Frustration
		b.friendship = std::uint8_t(friendship);
	return true;
}

// The record's format (tools/harness/battle_doubles.py, FORMAT): a file of another kind or version is refused
// rather than misread.
constexpr std::string_view kFormat = "format battle_doubles 1";

std::vector<Recorded> readRecord(const char *path) {
	std::vector<Recorded> out;
	std::ifstream file(path);
	std::string line;
	if (!pt::test::recordFormat(file, kFormat, path)) {
		PT_CHECK(false);
		return out;
	}
	while (std::getline(file, line)) {
		std::istringstream in(line);
		std::string word;
		in >> word;
		if (word == "case") {
			out.emplace_back();
			in >> out.back().name;
		} else if (word == "money" && !out.empty()) {
			std::uint32_t m = 0;
			in >> m;
			out.back().money.push_back(m);
		} else if (word == "battler" && !out.empty()) {
			unsigned i = 0;
			in >> i;
			PT_CHECK(i < 4 && readBattler(in, out.back().start[i & 3]));
		} else if (word == "turn" && !out.empty()) {
			Recorded::After a;
			std::string label;
			in >> std::hex >> a.rng >> std::dec >> label;
			for (auto &x : a.slots) {
				unsigned v = 0;
				in >> v;
				x = std::uint8_t(v);
			}
			in >> label;
			for (auto &x : a.targets) {
				unsigned v = 0;
				in >> v;
				x = std::uint8_t(v);
			}
			out.back().turns.push_back(a);
		} else if (word == "end" && !out.empty() && !out.back().turns.empty()) {
			unsigned i = 0;
			in >> i;
			PT_CHECK(i < 4 && readBattler(in, out.back().turns.back().battlers[i & 3]));
		}
	}
	return out;
}

constexpr std::uint16_t kMultiPartner = 613;
constexpr std::array<std::uint16_t, 2> kMultiFoes{414, 415};

void gamesTurns() {
	const char *rom = std::getenv("PT_ROM"), *path = std::getenv("PT_BATTLE_DOUBLES");
	if (rom == nullptr || path == nullptr)
		return;
	auto image = rom::Image::load(rom);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	auto d = readData(*image);
	PT_CHECK(d.has_value() && d->trainers.size() > kMultiPartner);
	if (!d || d->trainers.size() <= kMultiPartner)
		return;
	std::size_t played = 0, same = 0, refused = 0, levels = 0, choices = 0, retargets = 0, spread = 0, misses = 0, criticals = 0,
	            faints = 0, threes = 0, replacements = 0, unrecordedReplacements = 0,
	            paralyses = 0, fullyParalysed = 0, confused = 0, hurt = 0, drains = 0, flinches = 0, statuses = 0, residuals = 0, squeezes = 0, drops = 0, bides = 0, inflicted = 0, strikes = 0, slept = 0, frozen = 0;
	for (const Recorded &r : readRecord(path)) {
		if (r.name.starts_with("natural"))
			continue;  // their moves have effects the engine does not play
		// battle_doubles.py's multi battle: trainer 613 beside the player against 414 and 415, the player's second
		// member in reserve unless the case put it down.
		const bool multi = r.name.starts_with("multi");
		// The cases recorded from STATE3, with a third member (battle_doubles.py, `three`).
		const bool three = r.name.starts_with("replace") || r.name.starts_with("rocks-foes") ||
		                   r.name.starts_with("roar-three");
		std::uint8_t reserves = three || (multi && !r.name.starts_with("multi-lose")) ? 1 : 0;
		// A roar-three case's third member, for Roar's pick: as it first comes in, found by its party's
		// maximum HP where the battlers out have the case's (battle_doubles.py, BIG).
		std::optional<Battler> third;
		for (std::size_t k = 0; k < r.turns.size() && r.name.starts_with("roar-three") && !third; ++k) {
			for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
				if (!third && r.turns[k].battlers[b].maxHp != r.start[b].maxHp) {
					third = r.turns[k].battlers[b];
					third->hp = third->maxHp;
				}
			}
		}
		// What the record does not hold, from the engine's last turn: the holds, Bide's stores, Lucky Chant,
		// the screens, the last moves used, Gravity, Safeguard, Protect's counters, Taunt's, Charge's,
		// Encore's and Disable's turns, Lock-On, Future Sight, the compared speeds, the turn count, when each
		// battler came in and the moves Mirror Move reads.
		BattleState carried{.kind = Kind::Trainer, .count = 4};
		for (std::size_t k = 0; k < r.turns.size(); ++k) {
			const auto &want = r.turns[k];
			BattleState s{.kind = Kind::Trainer, .count = 4};
			s.trapper = carried.trapper;
			s.stored = carried.stored;
			s.struckBy = carried.struckBy;
			s.chant = carried.chant;
			s.screens = carried.screens;
			s.used = carried.used;
			s.gravity = carried.gravity;
			s.safeguard = carried.safeguard;
			s.protects = carried.protects;
			s.taunted = carried.taunted;
			s.charged = carried.charged;
			s.encored = carried.encored;
			s.encoreSlot = carried.encoreSlot;
			s.encoreLeft = carried.encoreLeft;
			s.aimedAt = carried.aimedAt;
			s.rolls = carried.rolls;
			s.battleLast = carried.battleLast;
			s.mirrored = carried.mirrored;
			s.stockpile = carried.stockpile;
			s.piledDefence = carried.piledDefence;
			s.piledSpDefence = carried.piledSpDefence;
			s.disabled = carried.disabled;
			s.disableLeft = carried.disableLeft;
			s.furyCuts = carried.furyCuts;
			s.tailwind = carried.tailwind;
			s.weather = carried.weather;
			s.weatherLeft = carried.weatherLeft;
			s.rocks = carried.rocks;
			s.locked = carried.locked;
			s.lockedBy = carried.lockedBy;
			s.foreseen = carried.foreseen;
			s.foreseenBy = carried.foreseenBy;
			s.foreseenMove = carried.foreseenMove;
			s.foreseenDamage = carried.foreseenDamage;
			s.foreseeing = carried.foreseeing;
			s.compared = carried.compared;
			s.turns = carried.turns;
			s.arrived = carried.arrived;
			s.battlers = k == 0 ? r.start : r.turns[k - 1].battlers;
			if (k == 0)
				noteSpeeds(s);  // the sorts as the battle opens; the cases do not change a speed
			s.rng.state = want.rng;
			s.aiFlags = d->trainers[multi ? kMultiFoes[0] : 368].aiFlags;
			if (multi) {
				s.multi = true;
				s.partnerFlags = d->trainers[kMultiPartner].aiFlags;
				s.secondFlags = d->trainers[kMultiFoes[1]].aiFlags;
			}
			s.playerId = r.start[0].trainerId;
			s.playerReserves = reserves;
			if (third && k == 0) {
				s.playerBench[0] = *third;
				s.playerBenchMember[0] = 2;
				s.playerMember = 0;
				s.partnerMember = 1;
				s.playerParty = 3;
			} else if (third) {
				s.playerReserves = carried.playerReserves;
				s.playerBench = carried.playerBench;
				s.playerBenchMember = carried.playerBenchMember;
				s.playerMember = carried.playerMember;
				s.partnerMember = carried.partnerMember;
				s.playerParty = carried.playerParty;
			}
			std::uint8_t down = 0;
			for (std::uint8_t b = 0; b < 4; ++b)
				down += s.battlers[b].hp == 0;
			threes += down == 1;
			const std::array<std::uint16_t, 4> was{s.battlers[0].hp, s.battlers[1].hp, s.battlers[2].hp, s.battlers[3].hp};
			// A foe's target is not compared in Bide's turns or recharging, where the game's record keeps an
			// old one (battle-moves.md, Bide; Recharge), nor for Metronome, Copycat or Assist, which pick
			// their own and write it there (battle-moves.md, Metronome; Copycat; Assist).
			const auto aimless = [&](std::uint8_t b) {
				const std::uint16_t chosen = s.battlers[b].moves[want.slots[b] % 4];
				const bool calls = chosen < d->moves.size() &&
				                   std::ranges::contains(std::array{raw(Effect::Metronome), raw(Effect::Copycat),
				                                                    raw(Effect::Assist)},
				                                         d->moves[chosen].effect);
				return (s.battlers[b].condition & (kBideTurns | kRecharging)) != 0 || calls;
			};
			const std::array<bool, 4> locked{false, aimless(1), false, aimless(3)};
			auto t = step(s, {.player = {Choice{want.slots[0], want.targets[0]},
			                             multi ? Choice{} : Choice{want.slots[2], want.targets[2]}}},
			              *d);
			carried = s;
			++played;
			if (!t) {
				++refused;
				std::printf("battle_doubles_test: %s turn %zu refused: %s\n", r.name.c_str(), k + 1,
				            t.error().message.c_str());
				continue;
			}
			bool ok = true;
			std::string why;
			// A player battler down after the turn and standing in the record was replaced; the member is the record's.
			// The harness records no multi battle turn after a replacement (open item O106): the member is not in the record.
			const bool unrecorded = s.replacing != 4 && k + 1 == r.turns.size() && want.battlers[s.replacing].hp == 0;
			unrecordedReplacements += unrecorded;
			if (s.replacing != 4 && !unrecorded) {
				++replacements;
				reserves = 0;
				// The harness's third member comes in at full HP (battle_doubles.py): before Stealth Rock, it
				// had all.
				Battler member = want.battlers[s.replacing];
				if (s.rocks[s.replacing % kSides]) {
					member.hp = member.maxHp;
				}
				if (auto in = replace(s, s.replacing, member, *d); !in) {
					ok = false;
					why += " replacement refused: " + in.error().message + ";";
				}
			}
			for (std::uint8_t e : {std::uint8_t{1}, std::uint8_t{3}}) {
				if (was[e] > 0) {
					++choices;
					if (t->enemy[e / 2].slot != want.slots[e] || (!locked[e] && t->enemy[e / 2].target != want.targets[e])) {
						ok = false;
						why += std::format(" enemy {} chose {}>{} for {}>{};", e, t->enemy[e / 2].slot,
						                   t->enemy[e / 2].target, want.slots[e], want.targets[e]);
					}
				}
			}
			if (multi && s.over && !(s.battlers[0].hp == 0) && r.money.size() == 2) {
				// A win pays both foes' prizes (battle-doubles.md, Multi battles).
				auto one = prize(kMultiFoes[0], *d), two = prize(kMultiFoes[1], *d);
				if (!one || !two || r.money[1] - r.money[0] != *one + *two) {
					ok = false;
					why += std::format(" prize {} for {};", one && two ? *one + *two : 0, r.money[1] - r.money[0]);
				}
			}
			if (multi && was[2] > 0) {
				++choices;
				if (!t->partner || t->partner->slot != want.slots[2] || t->partner->target != want.targets[2]) {
					ok = false;
					why += std::format(" partner chose {}>{} for {}>{};", t->partner ? t->partner->slot : 9,
					                   t->partner ? t->partner->target : 9, want.slots[2], want.targets[2]);
				}
			}
			// After the battle the record's battlers are memory the game has freed: only that it ended is compared.
			if (s.over && k + 1 < r.turns.size()) {
				ok = false;
				why += " over before the record's last turn;";
			}
			for (std::uint8_t b = 0; b < 4 && !s.over; ++b) {
				const Battler &got = s.battlers[b], &end = want.battlers[b];
				if (!(got == end)) {
					ok = false;
					why += std::format(" battler {}:{};", b, fields(got, end));
				}
			}
			for (std::uint8_t b = 0; b < 4; ++b)
				faints += was[b] > 0 && s.battlers[b].hp == 0;
			for (const auto &g : t->gains)
				levels += g.gain.levels;
			if (!s.over && k + 1 < r.turns.size() && s.rng.state != r.turns[k + 1].rng) {
				ok = false;
				why += std::format(" generator {:08x} for {:08x};", s.rng.state, r.turns[k + 1].rng);
			}
			for (const Action &a : t->actions) {
				retargets += a.move == 33 && a.target != want.targets[a.battler];
				spread += a.move != 33;
				misses += !a.hit;
				criticals += a.critical;
				paralyses += a.paralysedTarget;
				confused += a.confusedTarget;
				drains += a.drained > 0;
				statuses += a.statusTarget;
				drops += a.lowered;
				bides += a.move == 117 && a.damage > 0;
				inflicted += a.inflicted;
				strikes += a.strikes;
			}
			for (std::uint16_t lost : t->residual)
				residuals += lost > 0;
			for (std::uint16_t lost : t->squeezed)
				squeezes += lost > 0;
			for (bool f : t->fullyParalysed)
				fullyParalysed += f;
			for (bool h : t->hurtItself)
				hurt += h;
			for (bool f : t->flinched)
				flinches += f;
			for (bool z : t->slept)
				slept += z;
			for (bool z : t->frozen)
				frozen += z;
			same += ok;
			if (!ok)
				std::printf("battle_doubles_test: %s turn %zu differs:%s\n", r.name.c_str(), k + 1, why.c_str());
		}
	}
	std::printf("battle_doubles_test: %zu of %zu recorded turns the same, %zu refused; %zu levels gained, "
	            "%zu enemy choices, %zu "
	            "retargets, %zu spread hits, %zu misses, %zu critical hits, %zu faints, %zu turns with a battler down, "
	            "%zu replacements (%zu not recorded), %zu kParalysed, %zu fully kParalysed, %zu confused, %zu hurt in confusion, %zu drains, %zu flinch chances passed, %zu kBurned or kPoisoned, %zu losses to poison or a burn, %zu to a hold, %zu stat drops by chance, %zu Bide releases, %zu put to sleep, kParalysed or confused by a status move, %zu strikes of multi-hit moves, %zu turns asleep, %zu turns frozen\n",
	            same, played, refused, levels, choices, retargets, spread, misses, criticals, faints, threes,
	            replacements, unrecordedReplacements, paralyses, fullyParalysed, confused, hurt, drains, flinches, statuses, residuals, squeezes, drops, bides, inflicted, strikes, slept, frozen);
	PT_CHECK(played > 0 && same == played);
}

// With PT_ROM: what each trainer of battle kind 2 uses that a double battle does not play (battle-doubles.md,
// Double battles: the ROM's trainers).
void trainersSurvey() {
	const char *rom = std::getenv("PT_ROM");
	if (rom == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(Error{"no ROM"}));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	std::map<std::string, int> blockers;
	int doubles = 0, playable = 0;
	for (std::uint16_t t = 1; t < d->trainers.size(); ++t) {
		if (d->trainers[t].battleKind != 2)
			continue;
		++doubles;
		auto party = trainerParty(t, *d);
		std::set<std::string> why;
		if (!party) {
			why.insert(party.error().message);
		} else {
			if (party->size() != 2)
				why.insert("not two Pokémon");
			for (const Battler &b : *party) {
				for (std::uint16_t m : b.moves) {
					if (m == 0)
						continue;
					if (auto ok = played(m, *d); !ok)
						why.insert(std::format("effect {}", d->moves[m].effect));
				}
				if (b.item != 0)
					why.insert("a held item");
			}
			if (why.empty()) {  // the AI's first choices, against two plain stand-ins
				BattleState st{.kind = Kind::Trainer, .count = 4};
				st.battlers = {fighter(9), (*party)[0], fighter(9), (*party)[1]};
				st.aiFlags = d->trainers[t].aiFlags;
				noteSpeeds(st);  // the sorts as the battle opens
				for (std::uint8_t e : {std::uint8_t{1}, std::uint8_t{3}}) {
					if (auto c = chooseEnemy(st, e, *d); !c)
						why.insert(c.error().message);
				}
			}
		}
		for (const std::string &w : why)
			++blockers[w];
		playable += why.empty();
		std::string list;
		for (const std::string &w : why)
			list += " " + w + ";";
		std::printf("battle_doubles_test: trainer %u flags %#x:%s\n", t, d->trainers[t].aiFlags,
		            why.empty() ? " plays" : list.c_str());
	}
	std::printf("battle_doubles_test: %d trainers of battle kind 2, %d with only what is played\n", doubles, playable);
	for (const auto &[w, n] : blockers)
		std::printf("battle_doubles_test:   %3d %s\n", n, w.c_str());
}

}  // namespace

// A multi battle (battle-doubles.md, Multi battles): the AI chooses for the partner, only battler 0 gains or
// is replaced, the battle is lost when battler 0 is down with no member left, and a fallen ally's moves still
// count for the strongest.
void multis() {
	const Data d = data();
	auto multi = [](std::uint32_t seed) {
		BattleState s = four(30, 20, 10, 5, seed);
		s.multi = true;
		s.partnerFlags = 1;
		s.secondFlags = 1;
		return s;
	};
	BattleState last = multi(3);  // the last foe falls beside the standing partner: battler 0 gains alone
	last.battlers[3].hp = 0;
	last.battlers[1].hp = 1;
	auto end = step(last, {.player = {Choice{0, 1}, Choice{3, 9}}}, d);  // the second choice is not read
	PT_CHECK(end && end->partner.has_value() && last.over);
	// 64 × 6 / 7 = 54, for one: 54, × 3 / 2 in a trainer battle: 81.
	PT_CHECK(end && end->gains.size() == 1 && end->gains[0].battler == 0 && end->gains[0].gain.experience == 81 &&
	         last.battlers[2].experience == 216);

	bool lost = false, waited = false, partnerFell = false;
	for (std::uint32_t seed = 0; seed < 128; ++seed) {
		for (std::uint8_t reserves : {std::uint8_t{0}, std::uint8_t{1}}) {
			BattleState t = multi(seed);
			t.playerReserves = reserves;
			t.battlers[0].hp = (seed & 1) != 0 ? 1 : 100;  // odd seeds: battler 0 may fall; even: only the partner
			t.battlers[2].hp = 1;
			auto turn = step(t, {.player = {Choice{0, 1}, {}}}, d);
			PT_CHECK(turn.has_value());
			if (!turn)
				continue;
			if (t.battlers[2].hp == 0 && t.battlers[0].hp > 0) {
				partnerFell = true;  // no member comes in for the partner
				PT_CHECK(!t.over && t.replacing == 4);
			}
			if (t.battlers[0].hp == 0 && reserves == 0) {
				lost = true;
				PT_CHECK(t.over);
			}
			if (t.battlers[0].hp == 0 && reserves == 1 && !t.over) {
				waited = true;
				PT_CHECK(t.replacing == 0);
			}
		}
	}
	PT_CHECK(lost);
	PT_CHECK(waited);
	PT_CHECK(partnerFell);

	// Foe 1's Tackle beside a fallen ally: with the ally's stronger Tackle there is no strongest-move draw (one per
	// target), with a weaker one there is.
	std::array<std::uint32_t, 2> after{};
	for (std::size_t k = 0; k < 2; ++k) {
		BattleState t = multi(0x77);
		t.battlers[3].hp = 0;
		t.battlers[3].attack = k == 0 ? 200 : 1;
		PT_CHECK(chooseEnemy(t, 1, d).has_value());
		after[k] = t.rng.state;
	}
	sim::Lcg probe{after[0]};
	probe.next();
	probe.next();
	PT_CHECK(probe.state == after[1]);
}

int main() {
	sorting();
	passes();
	followMe();
	metronome();
	sideAndSelf();
	gravityAndMimic();
	gravityAi();
	earthquake();
	heldItems();
	toxic();
	revenge();
	suckerPunch();
	swagger();
	recharge();
	freezeChance();
	willOWisp();
	safeguard();
	tailwind();
	sandstorm();
	sunnyDay();
	rainAndHail();
	roar();
	chatter();
	uproar();
	stealthRock();
	itemless();
	protect();
	taunt();
	curse();
	spite();
	gustAndSplash();
	charge();
	magnitude();
	endeavor();
	rage();
	hiddenPower();
	encore();
	selfdestruct();
	rollout();
	endure();
	leechSeed();
	copycat();
	assist();
	mirrorMove();
	stockpile();
	friendship();
	payback();
	tickle();
	disable();
	worrySeed();
	helpingHand();
	survey2();
	flail();
	ai();
	flagsPerFoe();
	turns();
	statMoves();
	replacements();
	multis();
	allOthers();
	menuChecks();
	saveAndLoad();
	heldUntilReplaced();
	gamesTurns();
	trainersSurvey();
	return test::finish("battle_doubles_test");
}
