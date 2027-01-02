// Double battle moves, first part: sorting, passes, Follow Me to Sunny Day (docs/re/battle-doubles.md;
// battle-moves.md).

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
#include "sim/battle/ai_constants.h"
#include "sim/battle/constants.h"
#include "sim/battle/effects.h"

using namespace pt;
using namespace pt::sim::battle;
using formats::move::Move;

void sorting() {
	BattleState s = four(10, 40, 20, 30, 7);
	auto order = sortBySpeed(s, {});
	PT_CHECK((order == std::array<std::uint8_t, 4>{1, 3, 2, 0}) && s.rng.state == 7);
	s.battlers[1].hp = 0;  // down: last, whatever its speed
	order = sortBySpeed(s, {});
	PT_CHECK((order == std::array<std::uint8_t, 4>{3, 2, 0, 1}) && s.rng.state == 7);
	for (std::uint32_t seed = 0; seed < 8; ++seed) {  // one tie: the later first on an odd draw
		BattleState t = four(40, 30, 10, 10, seed);
		sim::Lcg probe = t.rng;
		const bool odd = (probe.next() & 1) != 0;
		order = sortBySpeed(t, {});
		PT_CHECK(order[0] == 0 && order[1] == 1 && order[2] == (odd ? 3 : 2) && t.rng.state == probe.state);
	}
	BattleState three = four(9, 10, 9, 9, 1);  // the recorded battle's speeds: three ties, three draws
	sim::Lcg probe = three.rng;
	for (int i = 0; i < 3; ++i)
		probe.next();
	order = sortBySpeed(three, {});
	PT_CHECK(order[0] == 1 && three.rng.state == probe.state);
}

// The draws of a pass over `s`, up to eight.
int passDraws(BattleState s) {
	sim::Lcg probe = s.rng;
	pass(s);
	int n = 0;
	while (n < 8 && probe.state != s.rng.state) {
		probe.next();
		++n;
	}
	return n;
}

void passes() {
	BattleState s = four(1, 2, 3, 4, 0);
	PT_CHECK(passDraws(s) == 4);
	s.battlers[3].hp = 0;  // 0 and 2 lose a foe; 1 and 3, the down one too, still see two
	PT_CHECK(passDraws(s) == 2);
	s.battlers[2].hp = 0;  // neither side has both foes: the multi battle's records
	PT_CHECK(passDraws(s) == 0);
	s.battlers[2].hp = s.battlers[3].hp = 4;
	s.battlers[1].ability = static_cast<std::uint8_t>(Ability::Multitype);  // a foe Trace refuses
	PT_CHECK(passDraws(s) == 2);
	// Trace (battle.md, Trace): battler 0, second in the order, copies the foe its draw picks; the pass begins again.
	s.battlers[0].ability = static_cast<std::uint8_t>(Ability::Trace);
	s.battlers[1].ability = static_cast<std::uint8_t>(Ability::Static);
	s.battlers[3].ability = static_cast<std::uint8_t>(Ability::Intimidate);
	s.speedOrder = {2, 0, 1, 3};
	std::array<bool, 2> picked{};
	for (std::uint32_t seed = 0; seed < 8; ++seed) {
		BattleState t = s;
		t.rng.state = seed;
		sim::Lcg probe = t.rng;
		probe.next();  // battler 2's
		const bool odd = probe.next() % 2 == 1;
		PT_CHECK(passDraws(t) == 2 + 4);
		pass(t);
		const Ability taken = odd ? Ability::Static : Ability::Intimidate;
		PT_CHECK(t.battlers[0].ability == taken && t.battlers[2].ability == s.battlers[2].ability);
		PT_CHECK(t.shownAbility[0] == t.battlers[0].ability && t.shownAbility[odd ? 1 : 3] == t.battlers[0].ability);
		PT_CHECK(t.battlers[1].stages[Attack] == (odd ? 6 : 5) && t.battlers[3].stages[Attack] == (odd ? 6 : 5));
		picked[odd] = true;
	}
	PT_CHECK(picked[0] && picked[1]);
	// One foe Trace refuses: the other, with no draw of the holder's; both: nothing, and it keeps Trace.
	s.battlers[1].ability = static_cast<std::uint8_t>(Ability::Multitype);
	PT_CHECK(passDraws(s) == 2);  // the foes' picks of 0 and 2
	BattleState one = s;
	pass(one);
	PT_CHECK(one.battlers[0].ability == Ability::Intimidate);
	s.battlers[3].ability = static_cast<std::uint8_t>(Ability::Forecast);
	pass(s);
	PT_CHECK(s.battlers[0].ability == Ability::Trace);
}

// A copied ability goes as its holder leaves: the trainer's Pokémon is on the bench with its species' own.
void leaving() {
	BattleState s = four(1, 2, 3, 4, 0);
	s.count = 2;
	s.battlers[1].ability = static_cast<std::uint8_t>(Ability::Trace);
	s.reserve[0] = s.battlers[1];
	s.reserves = 1;
	s.reserveMember[0] = 1;
	s.reserve[0].ability = static_cast<std::uint8_t>(Ability::Guts);
	giveAbility(s, 1, static_cast<std::uint8_t>(Ability::Static));
	giveAbility(s, 1, static_cast<std::uint8_t>(Ability::Insomnia));  // Worry Seed's after it
	swapIn(s, 1, 0, Data{});
	PT_CHECK(s.battlers[1].ability == Ability::Guts && s.reserve[0].ability == Ability::Trace);
	PT_CHECK(s.ownAbility[1] == 0);
}

// The opening (battle-doubles.md, Double battles: the opening): a sort, the pass, the leads' abilities from the fastest, a
// sort; so the slower holder's weather stays, and a Trace copies before the others act.
void openings() {
	for (const bool rainLast : {false, true}) {
		BattleState s = four(40, 10, 20, 30, 5);
		s.battlers[0].ability = static_cast<std::uint8_t>(rainLast ? Ability::SandStream : Ability::Drizzle);
		s.battlers[1].ability = static_cast<std::uint8_t>(rainLast ? Ability::Drizzle : Ability::SandStream);
		s.battlers[3].ability = static_cast<std::uint8_t>(Ability::Intimidate);
		sim::Lcg probe = s.rng;
		openBattle(s, Data{});
		PT_CHECK(s.weather == (rainLast ? Weather::Rain : Weather::Sand) && s.weatherLeft == kWeatherEndless);
		PT_CHECK(s.battlers[0].stages[Attack] == 5 && s.battlers[2].stages[Attack] == 5 && s.battlers[1].stages[Attack] == 6);
		for (int i = 0; i < 4; ++i) {
			probe.next();
		}
		PT_CHECK(s.rng.state == probe.state);
	}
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
	for (const Action &a : t ? t->actions : std::vector<Action>{}) {
		called = a.battler == 0 && a.move != kMetronome ? a.move : called;
		PT_CHECK(a.calledBy == (a.battler == 0 && a.move != kMetronome ? kMetronome : 0));
	}
	PT_CHECK(t && called == kCallable);
	PT_CHECK(t && s.battlers[3].hp == s.battlers[3].maxHp && s.battlers[1].hp < s.battlers[1].maxHp);
}

// Metronome picks again at a move Gravity bars (battle-moves.md, Metronome).
void metronomeUnderGravity() {
	Data d = data();
	constexpr std::uint16_t kMetronome = 97, kPlain = 200;  // not the ROM's numbers
	constexpr std::uint16_t kBarred = kGrounded[0];
	d.moves.resize(kMetronomeSpan + 1);
	d.moves[kMetronome] = mv(raw(Effect::Metronome), raw(MoveKind::Status), 0, raw(Target::Varies));
	d.moves[kMetronome].accuracy = 0;
	for (std::size_t m = kPlain; m < d.moves.size(); ++m) {
		d.moves[m] = d.moves[33];
	}
	d.moves[kBarred] = d.moves[33];
	for (std::uint16_t m = 1; m < kPlain; ++m) {
		if (m != kBarred) {
			d.uncallable.push_back(m);
		}
	}
	const auto barredCalls = [&](std::uint8_t gravity) {
		int barred = 0;
		for (std::uint32_t seed = 0; seed < 2000; ++seed) {
			BattleState s = four(20, 10, 9, 9, seed * 0x9E3779B9u);
			s.gravity = gravity;
			s.battlers[0].moves = {kMetronome, 0, 0, 0};
			auto t = step(s, {.player = {Choice{0, 3}, Choice{0, 3}}}, d);
			PT_CHECK(t.has_value());
			barred += t && std::ranges::contains(t->actions, kBarred, &Action::move);
		}
		return barred;
	};
	PT_CHECK(barredCalls(0) > 0 && barredCalls(5) == 0);
}

// Flag 1 at a status move whose type hits the target for four times: the strongest move's draw (battle.md, Flag 1's
// type reading), +2 above the tied move beside it.
void aiFourTimesStatus() {
	Data d = data();
	constexpr std::uint16_t kStatusMove = 90;  // not the ROM's number
	constexpr std::uint8_t kSuper = 20;        // tenths
	d.moves[kStatusMove] = mv(raw(Effect::PutToSleep), raw(MoveKind::Status), 0, raw(Target::Chosen));
	d.moves[kStatusMove].type = raw(Type::Fire);
	d.types.rows = {{raw(Type::Fire), raw(Type::Grass), kSuper}, {raw(Type::Fire), raw(Type::Bug), kSuper}};
	const auto chosen = [&](std::array<std::uint8_t, 2> types) {
		int status = 0, draws = 0;
		for (std::uint32_t seed = 0; seed < 200; ++seed) {
			BattleState t = four(9, 10, 9, 9, seed * 7919u);
			t.battlers[0].types = types;
			t.battlers[2].hp = 0;
			t.battlers[1].moves = {kStatusMove, 45, 0, 0};
			t.battlers[1].pp = {15, 40, 0, 0};
			t.aiFlags = aiFlag::mask(aiFlag::Bit::Basic) | aiFlag::mask(aiFlag::Bit::Attack);
			const sim::Lcg before = t.rng;
			auto c = chooseEnemy(t, 1, d);
			PT_CHECK(c.has_value());
			status += c && c->slot == 0;
			draws = drawsBetween(before, t.rng);
		}
		return std::pair{status, draws};
	};
	const auto [twice, twiceDraws] = chosen({raw(Type::Grass), raw(Type::Grass)});
	const auto [four4, fourDraws] = chosen({raw(Type::Grass), raw(Type::Bug)});
	PT_CHECK(twice > 60 && twice < 140 && four4 > twice + 30 && four4 < 200);
	PT_CHECK(fourDraws == twiceDraws + 1);
	// A weather move too.
	d.moves[kStatusMove] = mv(raw(Effect::SunnyDay), raw(MoveKind::Status), 0, raw(Target::Field));
	d.moves[kStatusMove].type = raw(Type::Fire);
	const int sunTwice = chosen({raw(Type::Grass), raw(Type::Grass)}).second, sunFour = chosen({raw(Type::Grass), raw(Type::Bug)}).second;
	PT_CHECK(sunFour == sunTwice + 1);
}

// Flag 2 at an infatuated target: scored as at any other but for the effects that read it (battle.md, Infatuation).
void aiInfatuated() {
	Data d = data();
	constexpr std::uint16_t kHold = 90;  // not the ROM's number
	d.moves[kHold] = mv(raw(Effect::MeanLook), raw(MoveKind::Status), 0, raw(Target::Chosen));
	BattleState s = four(9, 10, 9, 9, 0xF00D);
	s.aiFlags = aiFlag::mask(aiFlag::Bit::Basic) | aiFlag::mask(aiFlag::Bit::Expert);
	BattleState loved = s;
	loved.battlers[0].condition |= kInfatuatedBy << 1;
	BattleState held = loved;
	held.battlers[1].moves = {33, kHold, 0, 0};
	held.battlers[1].pp = {35, 5, 0, 0};
	const auto plain = chooseEnemy(s, 1, d), beside = chooseEnemy(loved, 1, d);
	PT_CHECK(plain && beside && *plain == *beside && s.rng.state == loved.rng.state);
	PT_CHECK(!chooseEnemy(held, 1, d));
}

// The switch-out test of moves that touch no opponent (battle.md, The trainer's switch-out test): it reads battlers 0
// and 2, and one that is out counts as touched, so nothing is drawn.
void aiTouchesNone() {
	Data d = data();
	constexpr std::uint16_t kOne = 90, kOther = 91;  // not the ROM's numbers
	d.moves[kOne] = d.moves[kOther] = d.moves[33];
	d.moves[kOne].type = d.moves[kOther].type = raw(Type::Psychic);
	d.types.rows = {{raw(Type::Psychic), raw(Type::Dark), 0}};
	const auto start = [&] {
		BattleState s = four(30, 20, 10, 5, 0xBEEF);
		s.multi = true;
		s.partnerFlags = s.secondFlags = 1;
		s.reserves = 1;
		s.reserve[0] = fighter(8);
		s.battlers[1].moves = {kOne, kOther, 45, 0};  // Growl is chosen: the other two touch nothing
		s.battlers[1].pp = {35, 35, 40, 0};
		s.battlers[0].types = s.battlers[2].types = {raw(Type::Dark), raw(Type::Dark)};
		return s;
	};
	const TurnInput input{.player = {Choice{0, 1}, Choice{}}};
	BattleState both = start();
	PT_CHECK(!step(both, input, d));  // neither is touched: the game's draws for a switch are not played
	BattleState touched = start();
	touched.battlers[2].types = {};
	PT_CHECK(step(touched, input, d).has_value());
	BattleState out = start();
	out.battlers[2].hp = 0;
	PT_CHECK(step(out, input, d).has_value());
	// The partner's test reads its own side too.
	BattleState partner = start();
	partner.battlers[1].moves = {45, 0, 0, 0};
	partner.battlers[1].pp = {40, 0, 0, 0};
	partner.battlers[1].types = partner.battlers[3].types = {raw(Type::Dark), raw(Type::Dark)};
	partner.battlers[0].types = partner.battlers[2].types = {};
	partner.battlers[2].moves = {kOne, kOther, 45, 0};
	partner.battlers[2].pp = {35, 35, 40, 0};
	partner.partnerReserves = 1;
	partner.partnerReserve[0] = fighter(8);
	PT_CHECK(step(partner, input, d).has_value());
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

// Will-O-Wisp (battle-moves.md, Will-O-Wisp): a burn; Synchronize passes it back, and Thunder Wave's paralysis; a Fire type
// is refused.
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
	d.moves[kWispMove].effect = raw(Effect::Paralyse);
	for (const std::uint32_t own : {0u, kBurned}) {
		BattleState w = four(20, 10, 19, 9, 0x3157);
		w.battlers[0].moves = {kWispMove, 0, 0, 0};
		w.battlers[0].status = own;
		w.battlers[2].moves = {45, 0, 0, 0};
		w.battlers[1].ability = raw(Ability::Synchronize);
		PT_CHECK(step(w, {.player = {Choice{0, 1}, Choice{0, 1}}}, d) && w.battlers[1].status == kParalysed);
		PT_CHECK(w.battlers[0].status == (own != 0 ? own : kParalysed));
	}
	d.moves[kWispMove].effect = raw(Effect::WillOWisp);
	BattleState f = four(20, 10, 19, 9, 0x3157);
	f.battlers[0].moves = {kWispMove, 0, 0, 0};
	f.battlers[1].types = {raw(Type::Fire), raw(Type::Fire)};
	PT_CHECK(step(f, {.player = {Choice{0, 1}, Choice{0, 1}}}, d) && f.battlers[1].status == 0);  // a Fire type is not burned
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
	PT_CHECK(t && s.tailwind[0] == kTailwindTurns - 1 && turnSpeed(s, 2, {}) == 60 &&
	         (sortBySpeed(s, {}) == std::array<std::uint8_t, 4>{2, 1, 3, 0}));
	t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);  // again while up: it fails
	const auto again = actionBy(t, 0);
	PT_CHECK(again && !again->hit && s.tailwind[0] == kTailwindTurns - 2);
	t = step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.tailwind[0] == 0 && (sortBySpeed(s, {}) == std::array<std::uint8_t, 4>{1, 3, 2, 0}));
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
	PT_CHECK(braced(s, 0, 1).spDefence == 15 && braced(s, 0, 2).spDefence == 10 && veiled(s, 0, 3) &&
	         !veiled(s, 0, 1));
	t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);  // again while up: it fails
	const auto again = actionBy(t, 0);
	PT_CHECK(again && !again->hit && s.weatherLeft == kWeatherTurns - 2);
	s.battlers[1].ability = raw(Ability::SnowCloak);  // hail's, as Sand Veil in sand (battle-moves-2.md, Snow Cloak)
	PT_CHECK(!veiled(s, 0, 1));
	s.weather = Weather::Hail;
	PT_CHECK(veiled(s, 0, 1) && !veiled(s, 0, 3));
	s.weather = Weather::Sand;
	s.battlers[2].ability = raw(Ability::CloudNine);
	PT_CHECK(weatherAt(s) == Weather::None && braced(s, 0, 1).spDefence == 10 && !veiled(s, 0, 3));
	s.battlers[2].ability = 0;
	for (int turn = 0; turn < 3; ++turn) {
		t = step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d);
	}
	PT_CHECK(t && s.weather == Weather::None && s.weatherLeft == 0 && t->sanded[0] == 0);
}

// Flower Gift (battle-moves-2.md, Flower Gift): its holder's Attack and Special Defence x 15 / 10 in sun, but not the
// second at Mold Breaker's move, nor either beside Cloud Nine. Refused in a double battle.
void flowerGift() {
	BattleState s = four(20, 10, 19, 9, 0x5A4D);
	s.battlers[0].ability = raw(Ability::FlowerGift);
	s.battlers[0].attack = 11;
	s.battlers[0].spDefence = 21;
	PT_CHECK(striking(s, 0).attack == 11 && braced(s, 1, 0).spDefence == 21);
	s.weather = Weather::Sun;
	PT_CHECK(striking(s, 0).attack == 16 && striking(s, 1).attack == s.battlers[1].attack);
	PT_CHECK(braced(s, 1, 0).spDefence == 31 && braced(s, 0, 1).spDefence == s.battlers[1].spDefence);
	s.battlers[1].ability = raw(Ability::MoldBreaker);
	PT_CHECK(braced(s, 1, 0).spDefence == 21);
	s.battlers[1].ability = raw(Ability::CloudNine);
	PT_CHECK(striking(s, 0).attack == 11 && braced(s, 1, 0).spDefence == 21);
	PT_CHECK(!weatherRefused(Weather::Sun, raw(Ability::FlowerGift), false) &&
	         weatherRefused(Weather::Sun, raw(Ability::FlowerGift), true) &&
	         weatherRefused(Weather::Sun, raw(Ability::SolarPower), false));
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

// Perish Song in a double battle (battle-doubles.md, Moves played as in a single battle): every battler but those with
// Soundproof falls at the fourth turn's end, and the battle ends there with a side out.
void perishDoubles() {
	Data d = data();
	constexpr std::uint16_t kSong = 92;
	constexpr int kTurnsToFall = 4;
	d.moves[kSong] = mv(raw(Effect::PerishSong), raw(MoveKind::Status), 0, raw(Target::Field));
	d.moves[kSong].accuracy = 0;
	for (const bool foesDeaf : {false, true}) {
		BattleState s = four(40, 30, 20, 10, 0x51F2);
		for (std::uint8_t b = 0; b < s.count; ++b) {
			s.battlers[b].hp = s.battlers[b].maxHp = 999;
			s.battlers[b].ability = (b % kSides == 1) == foesDeaf ? raw(Ability::Soundproof) : s.battlers[b].ability;
		}
		s.battlers[0].moves = {kSong, 45, 0, 0};
		s.battlers[0].pp = {5, 40, 0, 0};
		for (int k = 0; k < kTurnsToFall; ++k) {
			PT_CHECK(!s.over);
			const auto slot = static_cast<std::uint8_t>(k == 0 ? 0 : 1);
			PT_CHECK(step(s, {.player = {Choice{slot, 1}, Choice{0, 1}}}, d));
		}
		const std::uint8_t out = foesDeaf ? 0 : 1, in = foesDeaf ? 1 : 0;
		PT_CHECK(s.over && !standing(s, out) && !standing(s, out + 2) && standing(s, in) && standing(s, in + 2));
	}
}

// Destiny Bond in a double battle (battle-moves.md, Destiny Bond): the one that knocks its holder out falls too, its own
// side's other battler stands, and the pass after the hit still draws as if it stood, the move's last pass not.
void bondDoubles() {
	const Data d = data();
	std::array<int, 2> draws{};
	for (const bool bond : {false, true}) {
		BattleState s = four(40, 30, 20, 10, 0x51F2);
		s.battlers[1].hp = 1;
		s.battlers[1].condition = bond ? kDestinyBond : 0;
		Turn turn;
		const sim::Lcg before = s.rng;
		PT_CHECK(act(s, 0, Choice{0, 1}, d, {0, 1, 2, 3}, turn));
		PT_CHECK(!standing(s, 1) && standing(s, 0) == !bond && standing(s, 2) && standing(s, 3));
		draws[bond] = drawsBetween(before, s.rng);
	}
	constexpr int kLastPass = 2;  // one each for the two whose foes both stand
	PT_CHECK(draws[0] == draws[1] + kLastPass);
}

// Assurance in a double battle (battle-moves.md, Assurance): doubled at a target the user's partner has hit this turn,
// healed since or not.
void assuranceDoubles() {
	Data d = data();
	constexpr std::uint16_t kAssurance = 91;
	d.moves[kAssurance] = mv(raw(Effect::Assurance), raw(MoveKind::Physical), 50, raw(Target::Chosen));
	std::vector<int> damage;
	for (const bool struck : {false, true}) {
		BattleState s = four(40, 30, 20, 10, 0x51F2);
		s.battlers[1].hp = s.battlers[1].maxHp = 999;
		s.battlers[0].moves[0] = kAssurance;
		Turn turn;
		turn.opened[1] = 999;
		if (struck) {
			turn.actions.push_back({.battler = 2, .target = 1, .hit = true, .damage = 1});
		}
		PT_CHECK(act(s, 0, Choice{0, 1}, d, {0, 1, 2, 3}, turn));
		damage.push_back(999 - s.battlers[1].hp);
	}
	PT_CHECK(damage[1] > damage[0] + damage[0] / 2);
}

// A wild battler's move at the field, or at a target that varies, records itself (battle-doubles.md, Two wild Pokémon
// beside a companion).
void wildFieldChoice() {
	Data d = data();
	constexpr std::uint16_t kSong = 92;
	for (const Target aim : {Target::Field, Target::Varies}) {
		d.moves[kSong] = mv(raw(Effect::PerishSong), raw(MoveKind::Status), 0, raw(aim));
		BattleState s = four(40, 30, 20, 10, 0x51F2);
		s.kind = Kind::Wild;
		s.multi = true;
		s.battlers[3].moves = {kSong, 0, 0, 0};
		const auto chosen = chooseEnemy(s, 3, d);
		PT_CHECK(chosen && chosen->target == 3);
	}
}
