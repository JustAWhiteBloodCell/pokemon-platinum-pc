// The battle's actions that are not moves (docs/re/battle.md, Running; Catching; Healing items) on
// synthetic battles, and with PT_ROM and PT_BATTLE_MARSH set, the recorded Great Marsh battles.

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <algorithm>
#include <map>
#include <optional>
#include <span>
#include <set>
#include <tuple>
#include <utility>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "battle_fixture.h"
#include "record_format.h"
#include "battle_turn.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle/balls.h"
#include "sim/battle/effects.h"
#include "sim/battle/party.h"
#include "sim/battle/turn.h"
#include "sim/rng.h"

using namespace pt;
using namespace pt::test::battle;

// A roamer's flight (battle.md): the turns of tools/harness/battle_roamer.py on a made battle, with their draws.
void roamerFlees() {
	const Data d = data();
	const auto met = [](std::uint16_t mine, std::uint16_t its) {
		BattleState s = wild(0x5A17C3E9);
		s.roamer = true;
		s.battlers[0].speed = mine;
		s.battlers[1].speed = its;
		s.battlers[1].moves = {33, 0, 0, 0};
		s.battlers[1].pp = {35, 0, 0, 0};
		return s;
	};
	constexpr int kChoice = 4, kOpening = 4;
	BattleState fast = met(5, 200);
	auto t = step(fast, {}, d);
	PT_CHECK(t && t->actions.empty() && fast.over && fast.ran && t->foeFled && fast.turns == 1);
	PT_CHECK(fast.rng.state == after(0x5A17C3E9, kChoice + kOpening));
	BattleState slow = met(200, 5);
	t = step(slow, {}, d);
	PT_CHECK(t && t->actions.size() == 1 && t->actions[0].battler == 0 && slow.over && slow.ran && t->foeFled);

	const auto stays = [&](BattleState s) {
		s.battlers[1].hp = s.battlers[1].maxHp;
		const auto turn = step(s, {}, d);
		return turn && turn->actions.size() == 2 && !s.ran && !turn->foeFled;
	};
	for (const std::uint32_t condition : {kHeld, kTrapTurn * 3}) {
		BattleState held = met(5, 200);
		held.battlers[1].condition = condition;
		PT_CHECK(stays(held));
	}
	BattleState shadow = met(5, 200);
	shadow.battlers[0].ability = raw(Ability::ShadowTag);
	PT_CHECK(stays(shadow));
	BattleState trap = met(5, 200);
	trap.battlers[0].ability = raw(Ability::ArenaTrap);
	PT_CHECK(stays(trap));
	trap.battlers[1].ability = raw(Ability::Levitate);
	PT_CHECK(step(trap, {}, d) && trap.ran);
	BattleState asleep = met(5, 200);
	asleep.battlers[1].status = 3;
	PT_CHECK(step(asleep, {}, d) && asleep.ran);

	BattleState failed = met(5, 200);  // the run fails, and then it flees
	t = step(failed, {.run = true}, d);
	constexpr int kRun = 1, kPair = 2;
	PT_CHECK(t && t->actions.empty() && failed.ran && t->foeFled && failed.escapes == 1);
	BattleState away = met(200, 5);  // the run works: the player left, not the roamer
	t = step(away, {.run = true}, d);
	PT_CHECK(t && away.ran && !t->foeFled);
	PT_CHECK(failed.rng.state == after(0x5A17C3E9, kChoice + kOpening + kRun + kPair));

	const auto loaded = load(save(met(1, 2)));
	PT_CHECK(loaded && loaded->roamer);
}

void running() {
	const Data d = data();
	auto slow = [](std::uint32_t seed) {
		BattleState s = wild(seed);
		s.battlers[0].speed = 50;
		s.battlers[1].speed = 100;
		s.battlers[1].moves = {33, 0, 0, 0};
		s.battlers[1].pp = {35, 0, 0, 0};
		return s;
	};
	auto drawing = [](std::uint16_t value) { return before(std::uint32_t{value} << 16 | 0x1234, 6); };
	BattleState s = slow(drawing(0x013F));  // 63: below 64
	auto t = step(s, {.run = true}, d);
	PT_CHECK(t && t->actions.empty() && s.over && s.ran && s.escapes == 1 && s.rng.state == (0x013Fu << 16 | 0x1234));
	PT_CHECK(!step(s, {.run = true}, d));  // over

	BattleState f = slow(drawing(0x0040));  // 64 fails: the enemy moves, then the closing pair
	t = step(f, {.run = true}, d);
	PT_CHECK(t && t->actions.size() == 1 && t->actions[0].battler == 1 && !f.ran && f.escapes == 1 && f.turns == 1);
	PT_CHECK(t && f.rng.state == after(0x0040u << 16 | 0x1234, 2 + 3 + (t->actions[0].hit ? 4 : 2) + 2));

	BattleState wrap = slow(drawing(0x0011));  // 64 + 30 × 7 = 274, 18 as a byte
	wrap.escapes = 7;
	PT_CHECK(step(wrap, {.run = true}, d) && wrap.ran);
	wrap = slow(drawing(0x0012));
	wrap.escapes = 7;
	PT_CHECK(step(wrap, {.run = true}, d) && !wrap.ran && wrap.escapes == 8);

	BattleState away = slow(0x5EED);
	away.battlers[0].ability = raw(Ability::RunAway);
	PT_CHECK(step(away, {.run = true}, d) && away.ran && away.escapes == 0 && away.rng.state == after(0x5EED, 5));
	BattleState fast = slow(0x5EED);
	fast.battlers[0].speed = 101;
	PT_CHECK(step(fast, {.run = true}, d) && fast.ran && fast.rng.state == after(0x5EED, 5));
	auto loaded = load(save(fast));
	PT_CHECK(loaded && *loaded == fast);

	BattleState tie = slow(0x5EED);
	tie.battlers[0].speed = 100;
	PT_CHECK(step(tie, {.run = true}, d) && tie.ran && tie.escapes == 0 && tie.rng.state == after(0x5EED, 6));
	BattleState staged = slow(0x5EED);  // the test compares the speeds with no stage
	staged.battlers[0].stages[Speed] = 12;
	PT_CHECK(step(staged, {.run = true}, d) && staged.escapes == 1);
	BattleState trainer = slow(0x5EED);
	trainer.kind = Kind::Trainer;
	PT_CHECK(!step(trainer, {.run = true}, d));
}

// Catching (battle.md, Catching): the catch value and the shake threshold as the harness measured them, a draw a
// shake until one fails, a Master Ball that catches whatever its draws, and no draw at a value of 255 or more.
void catching() {
	Data d = data();
	d.species.resize(400);
	d.species[396].catchRate = 255;
	Battler foe;
	foe.species = 396;
	foe.maxHp = 16;
	const auto tenths = [](std::uint16_t ball, const BattleState &state = {}, const ThrowAt &at = {}) {
		const auto t = ballTenths(state, ball, at);
		return t ? *t : 0u;
	};
	auto value = [&](std::uint16_t hp, std::uint16_t ball, std::uint32_t status = 0) {
		foe.hp = hp;
		auto v = catchValue(foe, tenths(ball), 255, status);
		return v ? *v : 0xFFFFFFFFu;
	};
	PT_CHECK(value(16, kPokeBall) == 85 && value(8, kPokeBall) == 170 && value(1, kPokeBall) == 244);
	PT_CHECK(value(13, kGreatBall) == 175 && value(12, kUltraBall) == 255 && value(16, kUltraBall) == 170);
	PT_CHECK(value(12, kPokeBall, 1) == 2 * 127 && value(16, kPokeBall, kFreezeBit) == 170 && value(16, kPokeBall, 0x40) == 127);
	foe.hp = 14;
	auto onix = catchValue(foe, tenths(kGreatBall), 45, 0);  // 45 × 15 ÷ 10 = 67 first: 67 × 20 ÷ 48 = 27, not 28
	PT_CHECK(onix && *onix == 27 && shakeThreshold(27) == 0x9248);
	foe.maxHp = 0;
	PT_CHECK(!catchValue(foe, tenths(kPokeBall), 255, 0));
	PT_CHECK(shakeThreshold(85) == 0xC30B && shakeThreshold(170) == 0xF0F0 && shakeThreshold(233) == 0xFFFF);
	PT_CHECK(shakeThreshold(95) == 0xCCCC && shakeThreshold(116) == 0xD793 && shakeThreshold(138) == 0xE38D);
	PT_CHECK(shakeThreshold(1) == 0x4103 && shakeThreshold(0) == 0x4103);

	auto ready = [&](std::uint32_t seed) {
		BattleState s = wild(seed);
		s.battlers[1].species = 396;
		return s;
	};
	// The shakes after the choice and the four opening draws: the sixth draw on.
	auto shakesFrom = [](std::uint32_t seed, std::uint16_t below) {
		Lcg r{after(seed, 5)};
		int n = 0;
		while (n < 4 && r.next() < below)
			++n;
		return n;
	};
	int caught = 0, failed = 0;
	for (std::uint32_t k = 0; k < 64; ++k) {
		const std::uint32_t seed = 0x9E3779B9u * (k + 1);
		BattleState s = ready(seed);
		auto t = step(s, {.ball = kPokeBall}, d);
		const int want = shakesFrom(seed, 0xC30B);
		PT_CHECK(t && t->thrown && t->thrown->shakes == want && t->thrown->caught == (want == 4) && s.caught == (want == 4));
		if (!t || !t->thrown)
			continue;
		if (want == 4) {
			++caught;
			PT_CHECK(s.over && t->actions.empty() && s.rng.state == after(seed, 9) && s.turns == 1);
			PT_CHECK(!step(s, {.ball = kPokeBall}, d));
		} else {
			++failed;
			PT_CHECK(!s.over && t->actions.size() == 1 && t->actions[0].battler == 1 && s.turns == 1);
		}
	}
	PT_CHECK(caught > 0 && failed > 0);

	BattleState master = ready(before(0xFFFF0000, 6));  // its first shake fails
	auto t = step(master, {.ball = kMasterBall}, d);
	PT_CHECK(t && t->thrown && t->thrown->shakes == 0 && t->thrown->caught && master.caught && master.over);
	PT_CHECK(master.rng.state == 0xFFFF0000);
	auto loaded = load(save(master));
	PT_CHECK(loaded && *loaded == master);

	BattleState instant = ready(0x5EED);
	instant.battlers[1].hp = 1;
	t = step(instant, {.ball = kUltraBall}, d);  // 244 × 2 = 488
	PT_CHECK(t && t->thrown && t->thrown->shakes == 4 && instant.caught && instant.rng.state == after(0x5EED, 5));

	BattleState trainer = ready(0x5EED);
	trainer.kind = Kind::Trainer;
	PT_CHECK(!step(trainer, {.ball = kPokeBall}, d));
	BattleState both = ready(0x5EED);
	PT_CHECK(!step(both, {.run = true, .ball = kPokeBall}, d));
	BattleState tie = ready(0x5EED);
	tie.battlers[0].speed = tie.battlers[1].speed;
	t = step(tie, {.ball = kMasterBall}, d);  // the sort before the ball draws at the tie
	PT_CHECK(t && t->thrown && tie.rng.state == after(0x5EED, 7 + (t->thrown->shakes < 4 ? t->thrown->shakes : 3)));
	BattleState none = ready(0x5EED);
	PT_CHECK(!step(none, {.ball = kLastBall + 1}, d) && none == ready(0x5EED));
}

// An action that is not a move (battle.md, An action that is not a move): a sleeping player's battler acts with no draw
// for it, the foe's poison acts at the turn's end, and a battler held by its own move is not asked.
void actionsBesideStatus() {
	const Data d = data();
	const auto ready = [] {
		BattleState s = wild(0x5EED);
		s.battlers[0].hp = 10;
		s.battlers[1].maxHp = s.battlers[1].hp = 80;
		return s;
	};
	BattleState plain = ready(), ailing = ready();
	ailing.battlers[0].status = 3;
	ailing.battlers[1].status = kPoisoned;
	const auto was = step(plain, {.heal = 0}, d), is = step(ailing, {.heal = 0}, d);
	PT_CHECK(was && is && ailing.rng.state == plain.rng.state && ailing.battlers[0].status == 3);
	PT_CHECK(is && is->residual[1] == 10 && ailing.battlers[1].hp == 70);
	BattleState bench = ready();  // a trainer's battle takes the switch too
	bench.kind = Kind::Trainer;
	Battler next = bench.battlers[0];
	next.hp = next.maxHp;
	PT_CHECK(step(bench, {.switchTo = next}, d).has_value());
	BattleState held = ready();
	held.battlers[0].condition = kRampageTurn;
	held.battlers[0].moves[0] = 80;
	PT_CHECK(!step(held, {.heal = 0}, d));
}

// A faint at the turn's end in a single battle (battle.md, A faint at the turn's end): there is no
// closing pair, and the battle is over or waits for the member with no `replacing`, a double battle's.
void faintsAtTheEnd() {
	const Data d = data();
	for (const std::uint8_t who : {std::uint8_t{0}, std::uint8_t{1}}) {
		for (const Kind kind : {Kind::Wild, Kind::Trainer}) {
			BattleState up = wild(0x5EED);
			up.kind = kind;
			up.playerReserves = 1;
			for (Battler &b : up.battlers) {
				b.maxHp = b.hp = 160;
			}
			up.battlers[who].status = kPoisoned;
			BattleState down = up;
			down.battlers[who].hp = 20;  // an eighth of 160
			PT_CHECK(step(up, {}, d) && step(down, {}, d));
			PT_CHECK(!up.over && down.over && down.battlers[who].hp == 0 && down.replacing == kNoBattler);
			Lcg closed = down.rng;  // the closing pair is for two that stand
			closed.next();
			closed.next();
			PT_CHECK(closed == up.rng && down.turns == up.turns);
			if (who == 0) {
				Battler next = up.battlers[0];
				next.status = 0;
				PT_CHECK(sendIn(down, next, d) && !down.over && step(down, {}, d));
			}
		}
	}
	// Both would fall (battle.md, The turn's end): the faster goes first. After poison the fall that ends the battle
	// spares the slower; sand hurts both before that.
	const auto left = [&](bool foeFaster, std::uint8_t reserves, Weather w, std::uint32_t seeded) {
		BattleState s = wild(0x5EED);
		s.playerReserves = reserves;
		s.battlers[foeFaster ? 1 : 0].speed = 90;
		s.weather = w;
		s.weatherLeft = 5;
		for (std::uint8_t b = 0; b < 2; ++b) {
			s.battlers[b].moves = {45, 0, 0, 0};  // Growl
			s.battlers[b].hp = 1;
			s.battlers[b].status = w == Weather::None && seeded == 0 ? kPoisoned : 0u;
			s.battlers[b].moveEffects = seeded == 0 ? 0u : seeded | (1u - b);
		}
		PT_CHECK(step(s, {}, d) && s.over);
		return std::pair<int, int>{s.battlers[0].hp, s.battlers[1].hp};
	};
	PT_CHECK(left(true, 0, Weather::None, 0) == std::pair(1, 0) && left(true, 1, Weather::None, 0) == std::pair(1, 0));
	PT_CHECK(left(false, 0, Weather::None, 0) == std::pair(0, 1) && left(false, 1, Weather::None, 0) == std::pair(0, 0));
	PT_CHECK(left(true, 0, Weather::None, kSeeded) == std::pair(2, 0) && left(false, 0, Weather::None, kSeeded) == std::pair(0, 2));
	PT_CHECK(left(true, 0, Weather::Sand, 0) == std::pair(0, 0) && left(false, 1, Weather::Sand, 0) == std::pair(0, 0));
	// The foe's fall in the sand ends the battle before the standing one's poison.
	BattleState stands = wild(0x5EED);
	stands.weather = Weather::Sand;
	stands.weatherLeft = 5;
	for (Battler &b : stands.battlers) {
		b.moves = {45, 0, 0, 0};
	}
	stands.battlers[0].status = kPoisoned;
	stands.battlers[1].hp = 1;
	const auto fell = step(stands, {}, d);
	PT_CHECK(fell && stands.over && stands.battlers[1].hp == 0 && stands.battlers[0].hp == 23 - 23 / 16);
	// The turn tells each step in its order, the weather's own first.
	using Kind = Turn::EndStep::Kind;
	const std::uint8_t first = fell && fell->ends.size() == 3 ? fell->ends[1].battler : 0;
	PT_CHECK(fell && fell->ends.size() == 3 && fell->ends[0].kind == Kind::WeatherOn && fell->ends[1].kind == Kind::Sand &&
			 fell->ends[2] == (Turn::EndStep{.kind = Kind::Sand, .battler = static_cast<std::uint8_t>(1 - first),
											 .hp = stands.battlers[1 - first].hp}));
	// Rain that goes on and sun that stops; then a hold with its move, one that lets go, and a perish count.
	Data more = d;
	constexpr std::uint16_t kTackle = 33, kBind = 20, kWrap = 35;
	more.moves[kBind] = more.moves[kWrap] = d.moves[kTackle];
	more.moves[kBind].effect = more.moves[kWrap].effect = raw(Effect::Trap);
	const auto told = [&](BattleState s) {
		s.battlers[0].moves = s.battlers[1].moves = {45, 0, 0, 0};
		const auto t = step(s, {.enemySlot = std::uint8_t{0}}, more);
		return t ? t->ends : std::vector<Turn::EndStep>{};
	};
	BattleState calm = wild(0x5EED);
	calm.weather = Weather::Rain;
	calm.weatherLeft = 2;
	PT_CHECK(told(calm) == (std::vector<Turn::EndStep>{{.kind = Kind::WeatherOn, .weather = std::to_underlying(Weather::Rain)}}));
	calm.weather = Weather::Sun;
	calm.weatherLeft = 1;
	PT_CHECK(told(calm) == (std::vector<Turn::EndStep>{{.kind = Kind::WeatherOff, .weather = std::to_underlying(Weather::Sun)}}));
	calm.weather = Weather::None;
	calm.weatherLeft = 0;
	calm.battlers[0].condition = 2 * kTrapTurn;
	calm.trapper[0] = 1;
	calm.trapMove[0] = kWrap;
	const auto held = static_cast<std::uint16_t>(calm.battlers[0].hp - 1);  // a sixteenth of 23
	PT_CHECK(told(calm) == (std::vector<Turn::EndStep>{{.kind = Kind::Hold, .hp = held, .move = kWrap}}));
	calm.battlers[0].condition = kTrapTurn;
	PT_CHECK(told(calm) == (std::vector<Turn::EndStep>{{.kind = Kind::LetGo, .hp = calm.battlers[0].hp, .move = kWrap}}));
	// Of two holding moves, the one used is kept.
	BattleState holder = wild(0x5EED);
	holder.battlers[0].hp = holder.battlers[0].maxHp = 200;
	holder.battlers[0].moves = {45, 0, 0, 0};
	holder.battlers[1].moves = {kBind, kWrap, 0, 0};
	const auto wrapped = step(holder, {.enemySlot = std::uint8_t{1}}, more);
	PT_CHECK(wrapped && holder.trapper[0] == 1 && holder.trapMove[0] == kWrap && wrapped->ends.size() == 1 &&
			 wrapped->ends[0].kind == Kind::Hold && wrapped->ends[0].move == kWrap);
	calm.battlers[0].condition = 0;
	calm.battlers[0].moveEffects = kPerishing;
	calm.perish[0] = 3;
	PT_CHECK(told(calm) == (std::vector<Turn::EndStep>{{.kind = Kind::Perish, .hp = calm.battlers[0].hp, .count = 3}}));
}

// A trainer battle one Tackle from a faint: battler `falls` has 1 HP and is the slower, the other 160.
BattleState nearFaint(std::uint8_t falls) {
	BattleState s = wild(0x5EED);
	s.kind = Kind::Trainer;
	for (Battler &b : s.battlers) {
		b.maxHp = b.hp = 160;
		b.moves = {33, 0, 0, 0};
		b.pp = {30, 0, 0, 0};
		b.speed = 90;
	}
	s.battlers[falls].hp = 1;
	s.battlers[falls].speed = 1;
	return s;
}

// A knock-out that leaves the fallen side a member (battle.md, Fainting): the turn's end still comes for the one left
// standing, after one draw and a fallen foe's experience. With no member left it does not come.
void endsAfterAFaint() {
	const Data d = data();
	using Step = Turn::EndStep::Kind;
	for (const std::uint8_t falls : {std::uint8_t{0}, std::uint8_t{1}}) {
		const auto stays = static_cast<std::uint8_t>(1 - falls);
		BattleState well = nearFaint(falls);
		(falls == 0 ? well.playerReserves : well.reserves) = 1;
		well.weather = Weather::Rain;
		well.weatherLeft = 3;
		BattleState poisoned = well, dies = well, last = well;
		poisoned.battlers[stays].status = dies.battlers[stays].status = last.battlers[stays].status = kPoisoned;
		dies.battlers[stays].hp = 20;  // an eighth of 160
		last.playerReserves = last.reserves = 0;
		int fell = 0;
		std::uint16_t before = 0;
		const TurnInput input{.foeFell = [&](BattleState &now, Turn &) -> Result<void> {
			++fell;
			before = now.battlers[0].hp;
			return {};
		}};
		PT_CHECK(step(well, input, d) && well.over && well.battlers[stays].hp == 160 && well.weatherLeft == 2);
		PT_CHECK(fell == (falls == 1 ? 1 : 0));
		const auto t = step(poisoned, input, d);
		PT_CHECK(t && poisoned.over && poisoned.battlers[stays].hp == 140 && poisoned.rng == well.rng);
		PT_CHECK(falls == 0 || before == 160);
		PT_CHECK(t && t->ends.size() == (falls == 1 ? 3u : 2u) && t->ends.back().kind == Step::Poison &&
				 (falls == 0 || t->ends.front().kind == Step::Gains));
		PT_CHECK(step(dies, input, d) && dies.over && dies.battlers[stays].hp == 0 && dies.rng == well.rng);
		Lcg pair = dies.rng;  // one for both newcomers
		pair.next();
		pair.next();
		const Battler next = well.battlers[stays];
		dies.reserves = 1;
		dies.reserve[0] = next;
		PT_CHECK(!sendIn(dies, next, d) && sendInNext(dies, d) && dies.over && sendIn(dies, next, d) && !dies.over);
		PT_CHECK(dies.rng == pair);
		const auto ended = step(last, input, d);
		PT_CHECK(ended && last.over && last.battlers[stays].hp == 160 && ended->ends.empty() && last.weatherLeft == 3);
	}
}

// A Ghost's Curse at half its HP or less takes what is left (battle-moves.md, Curse): its user falls, the target is
// cursed and with a member to come loses a quarter at that turn's end; then the target's own action is lost, its PP
// spent, and kept when the battle ends.
void cursesToDeath() {
	Data d = data();
	constexpr std::uint16_t kCurse = 174;
	d.moves.resize(std::max<std::size_t>(d.moves.size(), kCurse + 1));
	d.moves[kCurse] = mv(raw(Effect::Curse), raw(MoveKind::Status), 0, 0, 0);
	for (const std::uint8_t reserves : {std::uint8_t{0}, std::uint8_t{1}}) {
		for (const std::uint16_t hp : {std::uint16_t{80}, std::uint16_t{1}}) {
			BattleState s = nearFaint(0);
			s.playerReserves = reserves;
			s.battlers[0].hp = hp;
			s.battlers[0].speed = 200;
			s.battlers[0].types = {raw(Type::Ghost), raw(Type::Ghost)};
			s.battlers[0].moves = {kCurse, 0, 0, 0};
			s.battlers[0].stages[Attack] = 4;
			PT_CHECK(step(s, {}, d) && s.over && s.battlers[0].hp == 0 && s.battlers[0].stages[Attack] == kNeutralStage);
			PT_CHECK((s.battlers[1].condition & kCursed) != 0);
			PT_CHECK(s.battlers[1].hp == (reserves == 0 ? 160 : 120));
			PT_CHECK(s.battlers[1].pp[0] == (reserves == 0 ? 30 : 29));
		}
	}
}

// Aftermath (battle.md, Aftermath): the holder's fall to a move that touches takes a quarter of the mover's HP, which
// may take it down too; not with Damp or Magic Guard, nor from a move that does not touch.
void aftermath() {
	Data d = data();
	const auto left = [&](bool touches, Ability mine, std::uint16_t hp) {
		d.moves[33].flags = touches ? kContact : std::uint8_t{0};
		BattleState s = nearFaint(1);
		s.battlers[0].hp = hp;
		s.battlers[0].ability = raw(mine);
		s.battlers[1].ability = raw(Ability::Aftermath);
		PT_CHECK(step(s, {}, d) && s.over && s.battlers[1].hp == 0);
		return s.battlers[0].hp;
	};
	const auto plain = static_cast<Ability>(0);
	PT_CHECK(left(true, plain, 160) == 120 && left(true, plain, 40) == 0 && left(true, plain, 1) == 0);
	PT_CHECK(left(false, plain, 160) == 160);
	PT_CHECK(left(true, Ability::Damp, 160) == 160 && left(true, Ability::MagicGuard, 160) == 160);
}

// Each ball's factor in tenths (battle.md, Catching), as the harness measured it.
void ballFactors() {
	constexpr std::uint16_t kNet = 6, kDive = 7, kNest = 8, kRepeat = 9, kTimer = 10, kPremier = 12, kDusk = 13,
							kQuick = 15;
	constexpr std::uint8_t kGrass = 2, kCave = 5, kWater = 7;
	BattleState s;
	s.count = 2;
	s.terrain = kGrass;
	const auto tenths = [&](std::uint16_t ball, const ThrowAt &at = {}) {
		const auto t = ballTenths(s, ball, at);
		return t ? *t : 0u;
	};
	for (const std::uint16_t plain : {kPokeBall, kLuxuryBall, kPremier, kHealBall, kLastBall}) {
		PT_CHECK(tenths(plain) == 10);
	}
	PT_CHECK(tenths(kGreatBall) == 15 && tenths(kSafariBall) == 15 && tenths(kUltraBall) == 20);
	PT_CHECK(tenths(0) == 0 && tenths(kLastBall + 1) == 0);

	s.battlers[1].types = {raw(Type::Rock), raw(Type::Ground)};
	PT_CHECK(tenths(kNet) == 10);
	s.battlers[1].types[1] = raw(Type::Bug);
	PT_CHECK(tenths(kNet) == 30);
	s.battlers[1].types = {raw(Type::Water), raw(Type::Bug)};
	PT_CHECK(tenths(kNet) == 30);  // once for both

	PT_CHECK(tenths(kDive) == 10 && tenths(kRepeat) == 10 && tenths(kRepeat, {.caughtBefore = true}) == 30);
	for (const auto &[level, factor] : {std::pair{1, 39}, {20, 20}, {29, 11}, {30, 10}, {40, 10}, {60, 10}}) {
		s.battlers[1].level = static_cast<std::uint8_t>(level);
		PT_CHECK(tenths(kNest) == static_cast<std::uint32_t>(factor));
	}
	for (const auto &[hour, factor] : {std::pair{0, 35}, {3, 35}, {4, 10}, {19, 10}, {20, 35}, {23, 35}}) {
		PT_CHECK(tenths(kDusk, {.hour = static_cast<std::uint8_t>(hour)}) == static_cast<std::uint32_t>(factor));
	}
	PT_CHECK(tenths(kQuick) == 40 && tenths(kTimer) == 10);
	s.turns = 1;
	PT_CHECK(tenths(kQuick) == 10 && tenths(kTimer) == 11);
	s.turns = 60;
	PT_CHECK(tenths(kTimer) == 40);
	s.terrain = kCave;
	PT_CHECK(tenths(kDusk) == 35);
	s.terrain = kWater;
	PT_CHECK(tenths(kDive) == 35 && tenths(kDusk) == 10);
}

// Sky Uppercut (battle-moves-2.md, Sky Uppercut) strikes a target up in Bounce; a plain hit misses it.
void reachAloft() {
	Data d = data();
	constexpr std::uint16_t kUppercut = 327, kBounce = 340;
	d.moves[kUppercut] = mv(Effect::SkyUppercut, 0, 85, 0, 100);
	const auto lost = [&](std::uint16_t move) {
		BattleState s = wild(3);
		s.battlers[0].moves = {move, 0, 0, 0};
		s.battlers[0].pp = {15, 0, 0, 0};
		s.battlers[0].speed = 1;
		s.battlers[1].moves = {kBounce, 0, 0, 0};
		s.battlers[1].pp = {5, 0, 0, 0};
		s.battlers[1].speed = 200;
		s.battlers[1].maxHp = s.battlers[1].hp = 400;
		PT_CHECK(step(s, {}, d).has_value());
		PT_CHECK(airborne(s.battlers[1], d));
		return 400 - s.battlers[1].hp;
	};
	PT_CHECK(lost(kUppercut) > 0);
	PT_CHECK(lost(10) == 0);
}

// Fly and Shadow Force (battle-moves-2.md): away for a turn with the PP spent then, back with the strike. Nothing reaches
// Shadow Force's user, which strikes through a protection; a status move at a hidden battler misses.
void hiddenBattlers() {
	Data d = data();
	constexpr std::uint16_t kFly = 19, kShadowForce = 467, kGust = 16, kScreech = 103, kTackle = 33, kLook = 121;
	d.moves.resize(kShadowForce + 1);
	d.moves[kFly] = mv(Effect::Fly, 0, 90, 2, 100);
	d.moves[kFly].flags = kProtectable;
	d.moves[kShadowForce] = mv(Effect::ShadowForce, 0, 120, 0, 100);
	d.moves[kGust] = mv(Effect::Gust, 1, 40, 2, 100);
	d.moves[kScreech] = mv(Effect::Paralyse, 2, 0, 0, 100);  // not the ROM's: a status move of a family of its own
	const auto away = [&](std::uint16_t move, std::uint16_t foes) {
		BattleState s = wild(3);
		s.battlers[0].moves = {move, 0, 0, 0};
		s.battlers[0].pp = {5, 0, 0, 0};
		s.battlers[0].speed = 200;
		s.battlers[1].moves = {foes, 0, 0, 0};
		s.battlers[1].pp = {15, 0, 0, 0};
		s.battlers[1].speed = 1;
		s.battlers[1].maxHp = s.battlers[1].hp = 400;
		PT_CHECK(step(s, {}, d).has_value());
		PT_CHECK(s.battlers[1].hp == 400 && s.battlers[0].pp[0] == 4);
		return s;
	};
	for (const std::uint16_t move : {kFly, kShadowForce}) {
		const bool fly = move == kFly;
		for (const std::uint16_t foes : {kTackle, kScreech, kLook}) {
			BattleState s = away(move, foes);
			PT_CHECK(s.battlers[0].hp == s.battlers[0].maxHp && s.battlers[0].status == 0);
			PT_CHECK((s.battlers[0].condition & kHeld) == 0);
			PT_CHECK(airborne(s.battlers[0], d) == fly && vanished(s.battlers[0], d) == !fly);
			PT_CHECK(step(s, {}, d).has_value());
			PT_CHECK(s.battlers[1].hp < 400 && s.battlers[0].pp[0] == 4);
			PT_CHECK(!airborne(s.battlers[0], d) && !vanished(s.battlers[0], d));
		}
		const BattleState gusted = away(move, kGust);
		PT_CHECK((gusted.battlers[0].hp < gusted.battlers[0].maxHp) == fly);
	}
	// With the foe hidden: a ball is refused with nothing changed, and an item or a switch lets the foe strike.
	for (const std::uint16_t move : {kFly, kShadowForce}) {
		BattleState s = wild(3);
		s.battlers[1].moves = {move, 0, 0, 0};
		s.battlers[1].pp = {5, 0, 0, 0};
		s.battlers[0].maxHp = 400;
		s.battlers[0].hp = 300;
		PT_CHECK(step(s, {}, d).has_value());
		PT_CHECK(airborne(s.battlers[1], d) || vanished(s.battlers[1], d));
		const BattleState hidden = s;
		PT_CHECK(!step(s, {.ball = std::uint16_t{4}}, d).has_value());
		PT_CHECK(s == hidden);
		PT_CHECK(step(s, {.heal = std::uint16_t{20}}, d).has_value());
		PT_CHECK(s.battlers[0].hp < hidden.battlers[0].hp + 20);
		PT_CHECK(!airborne(s.battlers[1], d) && !vanished(s.battlers[1], d));
		s = hidden;
		PT_CHECK(step(s, {.switchTo = hidden.battlers[0]}, d).has_value());
		PT_CHECK(s.battlers[0].hp < hidden.battlers[0].hp);
	}
	// Future Sight landing at the end of the turn that Fly's user goes away in misses; a turn later it is back and hit.
	BattleState foreseen = wild(3);
	foreseen.battlers[0].moves = {kFly, 0, 0, 0};
	foreseen.battlers[0].speed = 200;
	foreseen.battlers[0].hp = foreseen.battlers[0].maxHp = 400;
	foreseen.battlers[1].moves = {kScreech, 0, 0, 0};
	foreseen.battlers[1].speed = 1;
	foreseen.battlers[1].hp = foreseen.battlers[1].maxHp = 400;
	constexpr std::uint16_t kStored = 50;
	for (const std::uint16_t taken : {std::uint16_t{0}, kStored}) {
		foreseen.foreseen[0] = 1;
		foreseen.foreseenBy[0] = 1;
		foreseen.foreseenMove[0] = kTackle;
		foreseen.foreseenDamage[0] = kStored;
		PT_CHECK(step(foreseen, {.enemySlot = 0}, d).has_value());
		PT_CHECK(foreseen.foreseen[0] == 0 && foreseen.battlers[0].hp == 400 - taken);
	}
	// Beside Dig, the mark says which of the two holds the lock; beside Bounce nothing does, so it is refused.
	BattleState two = away(kFly, kTackle);
	two.battlers[0].moves = {91, kFly, 0, 0};
	two.battlers[0].pp = {10, 4, 0, 0};
	PT_CHECK(lockedSlot(two.battlers[0], d) == 1);
	BattleState both = wild(3);
	both.battlers[0].moves = {kFly, 340, 0, 0};
	both.battlers[0].pp = {5, 5, 0, 0};
	PT_CHECK(!step(both, {}, d).has_value());
}

// An item on the fighter (battle.md, Healing items): healed at once within its maximum, then the four opening draws,
// a pair, the enemy's move and the closing pair (their draws: the replay of the game's turns); 0 for an item used on
// another member.
void healing() {
	const Data d = data();
	BattleState s = wild(0x5EED);
	s.battlers[0].hp = 10;
	auto t = step(s, {.heal = 20}, d);
	PT_CHECK(t && t->healed == 13 && t->actions.size() == 1 && t->actions[0].battler == 1 && s.turns == 1);
	PT_CHECK(t && s.battlers[0].hp == 23 - t->actions[0].damage);
	BattleState other = wild(0x5EED);
	t = step(other, {.heal = 0}, d);  // the fighter at full HP: the item went to another member
	PT_CHECK(t && t->healed == 0 && other.turns == 1);
	BattleState full = wild(0x5EED);
	PT_CHECK(!step(full, {.heal = 20}, d) && full == wild(0x5EED));
	BattleState both = wild(0x5EED);
	both.battlers[0].hp = 10;
	PT_CHECK(!step(both, {.ball = kPokeBall, .heal = 20}, d));
	BattleState tie = wild(0x5EED);
	tie.battlers[0].hp = 10;
	tie.battlers[0].speed = tie.battlers[1].speed;
	PT_CHECK(step(tie, {.heal = 20}, d).has_value());
	BattleState trainer = wild(0x5EED);  // items are played in trainer battles too
	trainer.kind = Kind::Trainer;
	trainer.battlers[0].hp = 10;
	PT_CHECK(step(trainer, {.heal = 20}, d).has_value());
}

// Protect, Endure and Magic Coat work before the other side's move, and fail after its item, ball, run or switch: the
// user is the last to act then (battle-moves.md, Protect and Detect; battle-moves-2.md, Magic Coat).
void lastToAct() {
	Data d = data();
	constexpr std::uint16_t kGuard = 182;
	d.moves.resize(kGuard + 1);
	for (const Effect effect : {Effect::Protect, Effect::Endure, Effect::MagicCoat}) {
		d.moves[kGuard] = mv(raw(effect), raw(MoveKind::Status), 0, 0, 0);
		d.moves[kGuard].target = effect == Effect::MagicCoat ? raw(Target::Varies) : raw(Target::User);
		const auto works = [&](const TurnInput &input) {
			BattleState s = wild(0x5EED);
			s.battlers[0].hp = 10;
			s.battlers[0].speed = 1;
			s.battlers[1].speed = 200;
			s.battlers[1].moves = {kGuard, 0, 0, 0};
			s.battlers[1].pp = {10, 0, 0, 0};
			const auto t = step(s, input, d);
			PT_CHECK(t.has_value());
			const auto foes = t ? std::ranges::find(t->actions, 1, &Action::battler) : std::vector<Action>::const_iterator{};
			PT_CHECK(t && foes != t->actions.end());
			PT_CHECK(s.battlers[1].pp[0] == 9);
			return t && foes != t->actions.end() && foes->hit;
		};
		const Battler member = wild(0x5EED).battlers[0];
		PT_CHECK(works({}));
		PT_CHECK(!works({.heal = 0}));
		PT_CHECK(!works({.switchTo = member}));
	}
}

// With PT_ROM and PT_BATTLE_MARSH set (tools/harness/battle_marsh.py writes the file), each recorded Great
// Marsh battle plays from its start: after each action the generator has made the recorded draws, the catch
// and flee bytes and the balls are as the next action found them, and the battle ends where the record does.
void gamesMarsh() {
	const char *rom = std::getenv("PT_ROM"), *path = std::getenv("PT_BATTLE_MARSH");
	if (rom == nullptr || path == nullptr)
		return;
	auto image = rom::Image::load(rom);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	auto d = readData(*image);
	PT_CHECK(d.has_value());
	if (!d)
		return;
	std::ifstream in(path);
	if (!pt::test::recordFormat(in, "format battle_marsh 1", path)) {
		PT_CHECK(false);
		return;
	}
	struct Step {
		char action = 0;
		std::vector<std::array<unsigned, 4>> draws;  // return address, catch byte, flee byte, balls
	};
	struct Case {
		std::string name;
		std::uint32_t seed = 0;
		unsigned species = 0, level = 0, hp = 0, maxHp = 0, balls = 0, catchByte = 0, fleeByte = 0;
		std::vector<Step> steps;
		bool over = false;
	};
	std::vector<Case> cases;
	for (std::string line; std::getline(in, line);) {
		std::istringstream l(line);
		std::string word;
		l >> word;
		if (word == "case") {
			cases.emplace_back();
			l >> cases.back().name;
		} else if (cases.empty()) {
			continue;
		} else if (word == "seed") {
			l >> std::hex >> cases.back().seed;
		} else if (word == "foe") {
			l >> cases.back().species >> cases.back().level >> cases.back().hp >> cases.back().maxHp;
		} else if (word == "start") {
			l >> cases.back().balls >> cases.back().catchByte >> cases.back().fleeByte;
		} else if (word == "action") {
			Step st;
			l >> st.action;
			for (std::string draw; l >> draw;) {
				std::array<unsigned, 4> v{};
				if (std::sscanf(draw.c_str(), "%x:%u:%u:%u", &v[0], &v[1], &v[2], &v[3]) == 4)
					st.draws.push_back(v);
			}
			cases.back().steps.push_back(st);
		} else if (word == "over") {
			int over = 0;
			l >> over;
			cases.back().over = over == 1;
		}
	}
	const std::map<char, MarshAction> actions{
		{'b', MarshAction::Ball}, {'t', MarshAction::Bait}, {'m', MarshAction::Mud}, {'r', MarshAction::Run}};
	std::size_t played = 0, same = 0, caught = 0, fled = 0, out = 0, ran = 0;
	for (const Case &c : cases) {
		BattleState s{.kind = Kind::Wild};
		s.marsh = true;
		s.balls = static_cast<std::uint16_t>(c.balls);
		s.marshCatch = static_cast<std::uint8_t>(c.catchByte);
		s.marshFlee = static_cast<std::uint8_t>(c.fleeByte);
		s.battlers[0] = s.battlers[1];
		// The lead's speed and the wild Pokemon's in battle_marsh.py's state; a tie case makes them equal.
		constexpr std::uint16_t kLeadSpeed = 9, kWildSpeed = 6;
		s.battlers[0].speed = kLeadSpeed;
		s.battlers[0].hp = s.battlers[0].maxHp = 1;  // standing, so the sorts compare it
		s.battlers[1].speed = c.name.starts_with("marsh-tie") ? kLeadSpeed : kWildSpeed;
		s.battlers[1].species = static_cast<std::uint16_t>(c.species);
		s.battlers[1].level = static_cast<std::uint8_t>(c.level);
		s.battlers[1].hp = static_cast<std::uint16_t>(c.hp);
		s.battlers[1].maxHp = static_cast<std::uint16_t>(c.maxHp);
		s.rng.state = c.seed;
		Lcg want{c.seed};
		for (std::size_t k = 0; k < c.steps.size(); ++k) {
			const Step &st = c.steps[k];
			++played;
			std::string why;
			if (!st.draws.empty() && (st.draws[0][1] != s.marshCatch || st.draws[0][2] != s.marshFlee ||
			                          st.draws[0][3] != s.balls))
				why += std::format(" bytes {} {} balls {} for {} {} {}", s.marshCatch, s.marshFlee, s.balls,
				                   st.draws[0][1], st.draws[0][2], st.draws[0][3]);
			auto t = step(s, {.marsh = actions.at(st.action)}, *d);
			if (!t) {
				std::printf("battle_turn_test: %s action %zu refused: %s\n", c.name.c_str(), k + 1,
				            t.error().message.c_str());
				break;
			}
			for (std::size_t i = 0; i < st.draws.size(); ++i)
				want.next();
			if (s.rng.state != want.state)
				why += std::format(" generator {:08x} for {:08x}", s.rng.state, want.state);
			// The battle ended in the case's last action when no touch after it drew, or when the action did
			// not end with the next menu's flee draw.
			constexpr unsigned kMenuFleeDraw = 0x02260B47;
			const bool last = k + 1 == c.steps.size();
			const bool ended = last && (c.over || st.draws.empty() || st.draws.back()[0] != kMenuFleeDraw);
			if (s.over != ended)
				why += std::format(" over {} for {}", s.over, ended);
			caught += s.caught;
			ran += s.ran;
			const auto action = actions.at(st.action);
			const bool throws = action == MarshAction::Bait || action == MarshAction::Mud;
			PT_CHECK(t->marsh && t->marsh->threw == (throws ? std::optional(action) : std::nullopt));
			fled += t->marsh && t->marsh->fled;
			out += t->marsh && t->marsh->ballsOut;
			same += why.empty();
			if (!why.empty())
				std::printf("battle_turn_test: %s action %zu differs:%s\n", c.name.c_str(), k + 1,
				            why.c_str());
			if (s.over)
				break;
		}
	}
	std::printf("battle_turn_test: %zu of %zu Great Marsh actions the same; %zu caught, %zu fled, "
	            "%zu out of balls, %zu ran\n",
	            same, played, caught, fled, out, ran);
	PT_CHECK(played > 0 && same == played);
}
