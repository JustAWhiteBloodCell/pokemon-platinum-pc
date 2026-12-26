// The double battle turn on synthetic moves built here (docs/re/battle-doubles.md, Double battles): the
// speed sort and its tie draws, the passes, the AI's draws and targets, refusals, multi battles and the
// state's save and load. The moves' cases are in battle_doubles_moves*_test.cpp, the replay of recorded
// turns in battle_doubles_record_test.cpp; one executable.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "battle_doubles.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle.h"

using namespace pt;
using namespace pt::sim::battle;
using formats::move::Move;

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
	put("status", got.status, want.status);
	put("condition", got.condition, want.condition);
	put("move effects", got.moveEffects, want.moveEffects);
	put("friendship", got.friendship, want.friendship);
	for (std::size_t i = 0; i < 6; ++i)
		put(std::format("effort{}", i).c_str(), got.effort[i], want.effort[i]);
	if (out.empty())
		out = " other fields";
	return out;
}

Move mv(std::uint16_t effect, std::uint8_t kind, std::uint8_t power, std::uint16_t target, std::int8_t priority) {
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

Battler fighter(std::uint16_t speed, std::uint16_t move) {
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

// The draws from `before` to `after`, at most `limit`; -1 past it.
int drawsBetween(sim::Lcg before, const sim::Lcg &after, int limit) {
	for (int n = 0; n <= limit; ++n, before.next())
		if (before.state == after.state)
			return n;
	return -1;
}

// Flag 7's Sandstorm block counts a fallen partner's type, its Hail block not its Blizzard (battle-moves-3.md, Sandstorm;
// Rain Dance and Hail), and a move with a test of its own gains nothing by a partner's Helping Hand (battle-moves.md, Helping Hand).
void flagSevenPartner() {
	constexpr std::uint16_t kStorm = 201, kHail = 258, kEmber = 52, kHelp = 270, kBlizzard = 59, kPlain = 33;
	Data d = data();
	d.moves.resize(std::max<std::size_t>(d.moves.size(), kHelp + 1u));
	d.moves[kStorm] = mv(raw(Effect::Sandstorm), raw(MoveKind::Status), 0, raw(Target::Field));
	d.moves[kHail] = mv(raw(Effect::Hail), raw(MoveKind::Status), 0, raw(Target::Field));
	d.moves[kHelp] = mv(raw(Effect::HelpingHand), raw(MoveKind::Status), 0, raw(Target::User));
	d.moves[kEmber] = d.moves[kPlain];
	d.moves[kEmber].type = raw(Type::Fire);
	const auto scored = [&](std::uint16_t move, const Battler &partner, bool fallen) {
		sim::Lcg rng{1};
		const Battler self = fighter(10, move);
		Lasting lasting;
		lasting.fallenPartner = fallen ? &partner : nullptr;
		return scoreMoves(rng, self, fighter(9), aiFlag::mask(aiFlag::Bit::Strongest), 1, d, fallen ? nullptr : &partner, nullptr, lasting);
	};
	const Battler plain = fighter(5);
	Battler rock = plain, icy = plain, helper = plain;
	rock.types = {raw(Type::Rock), raw(Type::Rock)};
	icy.moves[1] = kBlizzard;
	helper.moves[1] = kHelp;
	for (const bool fallen : {false, true}) {
		const auto base = scored(kStorm, plain, fallen), sheltered = scored(kStorm, rock, fallen);
		PT_CHECK(base && sheltered && (*sheltered)[0] == (*base)[0] + 2);
		const auto hail = scored(kHail, plain, fallen), knows = scored(kHail, icy, fallen);
		PT_CHECK(hail && knows && (*knows)[0] == (*hail)[0] + (fallen ? 0 : 2));
	}
	const auto tackle = scored(kPlain, plain, false), helped = scored(kPlain, helper, false);
	PT_CHECK(tackle && helped && (*helped)[0] == (*tackle)[0] + 1);
	const auto ember = scored(kEmber, plain, false), same = scored(kEmber, helper, false);
	PT_CHECK(ember && same && (*same)[0] == (*ember)[0]);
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

// A tormented AI battler's last move is scored as any, with its draws, and left out after (battle-moves.md, Torment).
void tormentAi() {
	const Data d = data();
	for (std::uint32_t seed = 0; seed < 16; ++seed) {
		const auto choose = [&](bool tormented) {
			BattleState t = four(9, 10, 9, 9, 0xD00D0000 + seed);
			t.battlers[1].moves = {33, 45, 0, 0};
			t.battlers[1].pp = {35, 40, 0, 0};
			t.used[1] = 33;
			if (tormented) {
				t.battlers[1].condition |= kTormented;
			}
			const sim::Lcg before = t.rng;
			auto c = chooseEnemy(t, 1, d);
			return std::pair{c ? static_cast<int>(c->slot) : -1, drawsBetween(before, t.rng)};
		};
		const auto [slot, draws] = choose(true);
		PT_CHECK(slot == 1 && draws == choose(false).second);
	}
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

// A move played in single battles only (effects_internal.h, Battles): Assurance in singles, Copycat and a plain hit in
// both, an unknown move in neither, and Assurance refused in a double battle with nothing changed.
void battleKinds() {
	Data d = data();
	constexpr std::uint16_t kCopycat = 90, kAssurance = 91;
	d.moves[kCopycat] = mv(raw(Effect::Copycat), raw(MoveKind::Status), 0, raw(Target::Varies));
	d.moves[kAssurance] = mv(raw(Effect::Assurance), raw(MoveKind::Special), 95, raw(Target::BothFoes));
	PT_CHECK(playedIn(kCopycat, d, true) && playedIn(kCopycat, d, false));
	PT_CHECK(playedIn(kAssurance, d, false) && !playedIn(kAssurance, d, true));
	PT_CHECK(playedIn(33, d, true) && playedIn(33, d, false) && !playedIn(100, d, false));
	BattleState s = four(30, 20, 10, 5, 0x1234);
	s.battlers[0].moves[0] = kAssurance;
	const BattleState before = s;
	PT_CHECK(!step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d) && s == before);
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
		// The wait comes before the second closing sort.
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
	BattleState both = four(30, 20, 10, 5, 0x55);  // both player battlers down with members left
	both.battlers[0].hp = both.battlers[2].hp = 1;
	both.battlers[0].speed = both.battlers[2].speed = 1;
	both.battlers[1].attack = both.battlers[3].attack = 200;
	for (const std::uint8_t left : {std::uint8_t{1}, std::uint8_t{2}}) {
		BattleState t = both;
		t.playerReserves = left;
		PT_CHECK(step(t, {.player = {Choice{0, 1}, Choice{0, 1}}}, d) && !t.over && t.replacing == 0 && t.battlers[2].hp == 0);
		PT_CHECK(replace(t, 0, fighter(30), d) && t.replacing == (left == 2 ? 2 : kNoBattler));
		// The second is asked for once the first is in; with nobody left its place stays empty.
		PT_CHECK((left == 2) == replace(t, 2, fighter(30), d).has_value());
		PT_CHECK((t.battlers[2].hp > 0) == (left == 2) && t.playerReserves == 0);
		PT_CHECK(step(t, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
	}
	PT_CHECK(step(both, {.player = {Choice{0, 1}, Choice{0, 1}}}, d) && both.over);  // with none left
}

// Two single trainers: the second player battler's move finds both foes down, foe 1 felled before it with a member
// left. It takes its PP and fells nobody again (battle-doubles.md, Two single trainers).
void noFoeLeft() {
	const Data d = data();
	bool fell = false;
	for (std::uint32_t seed = 0; seed < 64 && !fell; ++seed) {
		BattleState s = four(30, 20, 10, 5, seed);
		s.twoTrainers = true;
		s.secondFlags = 1;
		s.battlers[3].hp = 0;
		s.battlers[1].hp = 1;
		s.reserve[0] = fighter(20);
		s.reserveMember[0] = 1;
		s.reserves = 1;
		const std::uint8_t pp = s.battlers[2].pp[0];
		auto turn = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		PT_CHECK(turn.has_value());
		if (!turn || turn->actions.empty() || !turn->actions[0].hit) {
			continue;
		}
		fell = true;
		PT_CHECK(turn->gains.size() == 2 && s.battlers[2].pp[0] == pp - 1 && s.reserves == 0 && !s.over);
		PT_CHECK(std::ranges::none_of(turn->actions, [](const Action &a) { return a.battler == 2 && a.hit; }));
	}
	PT_CHECK(fell);
}

// A side out by poison at the turn's end (battle-doubles.md, A side out at the turn's end): the battle ends as the first
// side falls, so the slower side's losses do not come and no sort follows the first.
void sideOutAtTheEnd() {
	constexpr std::uint16_t kLittle = 1, kGrowl = 45;  // HP that a loss takes; a move that hurts nobody
	const Data d = data();
	const auto play = [&](std::initializer_list<std::size_t> sick, std::uint16_t mine, std::uint16_t foes, bool multi,
	                      bool hail = false) {
		BattleState s = four(mine, foes, mine, foes, 0x1234);
		s.multi = multi;
		s.partnerFlags = s.secondFlags = 1;
		for (Battler &b : s.battlers) {
			b.moves[0] = kGrowl;
		}
		for (const std::size_t b : sick) {
			s.battlers[b].hp = kLittle;
			s.battlers[b].status = hail ? 0 : kPoisoned;
		}
		if (hail) {
			s.weather = Weather::Hail;
			s.weatherLeft = 3;
		}
		auto t = step(s, {.player = {Choice{0, 1}, multi ? Choice{} : Choice{0, 1}}}, d);
		PT_CHECK(t.has_value());
		return std::pair{s, t ? *t : Turn{}};
	};
	const auto [won, win] = play({0, 1, 2, 3}, 10, 30, false);
	PT_CHECK(won.over && won.battlers[1].hp == 0 && won.battlers[3].hp == 0 && won.battlers[0].hp >= kLittle &&
	         won.battlers[2].hp >= kLittle && win.residual[0] == 0 && win.residual[2] == 0 && win.gains.size() == 4);
	const auto [gone, loss] = play({0, 1, 2, 3}, 30, 10, false);
	PT_CHECK(gone.over && gone.battlers[0].hp == 0 && gone.battlers[2].hp == 0 && gone.battlers[1].hp == kLittle &&
	         gone.battlers[3].hp == kLittle && loss.gains.empty());
	// Hail hurts all four before the end is judged: with nobody left on either side it is lost.
	const auto [frozen, hailed] = play({0, 1, 2, 3}, 10, 30, false, true);
	PT_CHECK(frozen.over && std::ranges::none_of(frozen.battlers, [](const Battler &b) { return b.hp > 0; }));
	PT_CHECK(hailed.ends.size() == 5);  // the hail, then each battler's loss
	// A multi battle ends as the player's own falls with no member left, the partner standing; not as the partner does.
	const auto [own, alone] = play({0}, 30, 10, true);
	PT_CHECK(own.over && own.battlers[2].hp > 0 && alone.gains.empty());
	const auto [on, partner] = play({2}, 30, 10, true);
	PT_CHECK(!on.over && on.battlers[2].hp == 0 && partner.gains.empty());
}

// Two single trainers' bag items (battle-doubles.md, The foes' bag items): each heals its own battler before any move,
// the faster first, and makes no move; the other foe chooses one as it does alone.
void foesItems() {
	constexpr std::uint16_t kPotion = 17;
	Data d = data();
	d.partyUse.resize(kPotion + 1);
	d.partyUse[kPotion][5] = 0x04;
	d.partyUse[kPotion][13] = 20;
	BattleState s = four(30, 20, 40, 5, 0x1234);
	s.twoTrainers = true;
	s.secondFlags = 1;
	for (std::uint8_t foe : {std::uint8_t{1}, std::uint8_t{3}}) {
		s.battlers[foe].hp = 60;
		s.battlers[foe].maxHp = 100;
	}
	BattleState multi = s;
	s.trainerItems = s.secondItems = {kPotion, 0, 0, 0};
	s.trainerItemCount = s.secondItemCount = 1;
	BattleState one = s;
	one.secondItems = {};
	const std::array<Choice, 2> mine{Choice{0, 1}, Choice{0, 1}};
	auto both = step(s, {.player = mine}, d);
	PT_CHECK(both && both->trainerItem == (std::array<std::uint16_t, 4>{0, kPotion, 0, kPotion}));
	PT_CHECK(both && std::ranges::all_of(both->actions, [](const Action &a) { return a.battler % 2 == 0; }));
	PT_CHECK(s.battlers[3].hp == 80 && s.trainerItems[0] == 0 && s.secondItems[0] == 0);
	auto alone = step(one, {.player = mine}, d);
	PT_CHECK(alone && alone->trainerItem[1] == kPotion && alone->trainerItem[3] == 0 && one.battlers[3].hp <= 60);
	PT_CHECK(alone && std::ranges::any_of(alone->actions, [](const Action &a) { return a.battler == 3; }));
	// Beside a partner the foes have none, whatever the state says.
	multi.twoTrainers = false;
	multi.multi = true;
	multi.trainerItems = {kPotion, 0, 0, 0};
	multi.trainerItemCount = 1;
	auto beside = step(multi, {.player = mine}, d);
	PT_CHECK(beside && beside->trainerItem == (std::array<std::uint16_t, 4>{}));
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

	// A foe's replacement (battle-doubles.md, Multi battles: a foe's replacement): the last foe falls with a member
	// left, which comes in at the turn's end; the battle goes on until both foes' parties are spent.
	bool replaced = false;
	for (std::uint32_t seed = 0; seed < 64 && !replaced; ++seed) {
		BattleState t = multi(seed);
		t.battlers[3].hp = 0;
		t.battlers[1].hp = 1;
		Battler next = t.battlers[1];
		next.species = 7;
		next.hp = next.maxHp;
		t.reserve[0] = next;
		t.reserveMember[0] = 1;
		t.reserves = 1;
		auto turn = step(t, {.player = {Choice{0, 1}, {}}}, d);
		PT_CHECK(turn.has_value());
		if (turn && t.battlers[1].species == 7) {
			replaced = true;
			PT_CHECK(!t.over && t.reserves == 0 && t.battlers[1].hp == next.maxHp && t.replacing == 4);
		}
	}
	PT_CHECK(replaced);

	// The switch-out check (battle-doubles.md, Multi battles: the switch-out check): no draw without a member
	// left; with one, and a move super effective against the opponent, a draw for the absorbing test and one per
	// such move, which keeps the foe in 9 times in 10.
	constexpr std::uint8_t kWeakType = 12;
	constexpr std::uint8_t kDouble = 20;  // the chart's factor in tenths
	Data charted = d;
	charted.types.rows = {{0, kWeakType, kDouble}};
	std::size_t stayed = 0;
	for (std::uint32_t seed = 0; seed < 32; ++seed) {
		BattleState t = multi(seed);
		t.battlers[0].types = {kWeakType, kWeakType};
		t.battlers[1].moves = {33, 0, 0, 0};
		PT_CHECK(multiSwitchCheck(t, 1, charted).has_value() && t.rng.state == seed);
		t.reserve[0] = t.battlers[3];
		t.reserves = 1;
		PT_CHECK(multiSwitchCheck(t, 1, charted).has_value());
		sim::Lcg two{seed};
		two.next();
		two.next();
		stayed += t.rng.state == two.state ? 1 : 0;
	}
	// Hidden Power counts by its real type, Fighting with every IV 0, and not as the Normal of its record.
	constexpr std::uint16_t kHiddenMove = 81;  // not the ROM's number
	charted.moves[kHiddenMove] = mv(raw(Effect::HiddenPower), raw(MoveKind::Special), 1, raw(Target::Chosen));
	for (const auto type : {Type::Normal, Type::Fighting}) {
		charted.types.rows = {{raw(type), kWeakType, kDouble}};
		BattleState t = multi(1);
		t.battlers[0].types = {kWeakType, kWeakType};
		t.battlers[1].moves = {kHiddenMove, 0, 0, 0};
		t.battlers[1].ivs = 0;
		t.reserve[0] = t.battlers[3];
		t.reserves = 1;
		PT_CHECK(multiSwitchCheck(t, 1, charted).has_value() && (t.rng.state != 1) == (type == Type::Fighting));
	}
	PT_CHECK(stayed >= 16);
}

int main() {
	sorting();
	battleKinds();
	passes();
	leaving();
	openings();
	followMe();
	lightningRod();
	rodShown();
	touchReturned();
	touchEachStrike();
	spentBySpite();
	struggling();
	ghostsUntouched();
	partnersHealBell();
	speciesGuess();
	digDoubles();
	uTurnDoubles();
	rampageDoubles();
	pressureDoubles();
	metronome(), metronomeUnderGravity();
	sideAndSelf();
	gravityAndMimic();
	flagSevenPartner();
	gravityAi();
	tormentAi();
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
	flagsPerFoe(), aiFourTimesStatus(), aiInfatuated(), aiTouchesNone();
	turns();
	statMoves();
	replacements();
	switchesByChoice();
	noFoeLeft();
	sideOutAtTheEnd();
	foesItems();
	multis(), trainersSwitch();
	allOthers(), surfDoubles();
	menuChecks();
	saveAndLoad();
	heldUntilReplaced();
	gamesTurns();
	gamesOpenings();
	trainersSurvey();
	return test::finish("battle_doubles_test");
}
