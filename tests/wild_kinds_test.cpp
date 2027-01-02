// Wild and trainer battles on the synthetic world: the play time, a catch's terrain, double and multi
// battles, scripted battles, gifts and eggs.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "rom/rom.h"
#include "rom_fixture.h"
#include "wild_test.h"
#include "sim/form.h"
#include "sim/wild.h"

using namespace pt;
using namespace pt::sim;
using battle::Battler;

// A catch's terrain (saves.md, A caught Pokémon's entry): the behaviours with their own, water, then the background's.
// The play time (saves.md): 5,983 frames are 100 s and 59,826 are 1,000 s, as in the harness; it stops at 999:59:59.
void playTime() {
	wild::PlayTime t;
	wild::advance(t, 5983);
	PT_CHECK(t.hours == 0 && t.minutes == 1 && t.seconds == 40);
	wild::advance(t, 59826);
	PT_CHECK(t.hours == 0 && t.minutes == 18 && t.seconds == 20);
	wild::PlayTime u;
	for (int i = 0; i < 5983; ++i)
		wild::advance(u, 1);
	PT_CHECK(u.seconds == 40 && u.minutes == 1);
	wild::PlayTime last{999, 59, 58, 0};
	wild::advance(last, 300);
	PT_CHECK(last.hours == 999 && last.minutes == 59 && last.seconds == 59);
	wild::State s;
	s.playTime = {12, 34, 56, 1234};
	auto back = wild::load(wild::save(s));
	PT_CHECK(back && back->playTime == s.playTime);
	s.playTime.cycles = wild::cyclesPerSecond;
	PT_CHECK(!wild::load(wild::save(s)));
}

void terrains() {
	wild::World w;
	w.tiles[0x50] = wild::waterBit;
	for (std::size_t i = 0; i < w.backgroundTerrains.size(); ++i)
		w.backgroundTerrains[i] = static_cast<std::uint8_t>(i + 100);
	PT_CHECK(wild::terrainOf(w, 0x02, 4) == 2 && wild::terrainOf(w, 0x03, 4) == 2 && wild::terrainOf(w, 0x20, 4) == 8);
	PT_CHECK(wild::terrainOf(w, 0x21, 4) == 1 && wild::terrainOf(w, 0xA8, 4) == 6 && wild::terrainOf(w, 0xA6, 4) == 0x0A);
	PT_CHECK(wild::terrainOf(w, 0x08, 4) == 5 && wild::terrainOf(w, 0x50, 4) == 7);
	PT_CHECK(wild::terrainOf(w, 0x00, 4) == 104 && wild::terrainOf(w, 0x05, 22) == 122 && !wild::terrainOf(w, 0x05, 23));
}

// The player's Healing Wish and Baton Pass with the member picked (battle-moves-4.md, Healing Wish): in the battle and in the party.
void passedIn() {
	constexpr std::uint16_t kWish = 361, kPass = 226;
	wild::World w = world();
	w.battle.moves.resize(std::max<std::size_t>(w.battle.moves.size(), kWish + 1));
	w.battle.moves[kWish] = {.effect = std::to_underlying(battle::Effect::HealingWish), .kind = 2, .pp = 10, .target = 0x10};
	w.battle.moves[kPass] = {.effect = std::to_underlying(battle::Effect::BatonPass), .kind = 2, .pp = 40, .target = 0x10};
	w.battle.trainers.resize(2);
	w.battle.parties.resize(2);
	w.battle.classGenders = {0, 0, 1};
	w.battle.prizeRates = {0, 0, 25};
	formats::trainer::Member m;
	m.level = 3;
	m.species = 2;
	w.battle.trainers[1].trainerClass = 2;
	w.battle.trainers[1].aiFlags = 1;
	w.battle.parties[1] = {m, m};
	wild::State start = walker(1);
	start.party = {member(200, 60), member(200, 60), member(200, 60), member(200, 60)};
	start.party[2].hp = 7;
	start.party[2].status = battle::kBurned;
	const auto gives = [](battle::Battler &b, std::uint16_t move) {
		b.moves = {move, 0, 0, 0};
		b.pp = {10, 0, 0, 0};
		b.speed = 1;  // after the foes
	};
	wild::State one = start;
	PT_CHECK(wild::beginTrainer(one, w, {.enemy1 = 1}) && one.battle);
	if (one.battle) {
		gives(one.battle->battlers[0], kWish);
		const auto t = wild::choose(one, w, {.passTo = 2});
		PT_CHECK(t && one.fighting == 2 && one.party[0].hp == 0 && one.battle);
		PT_CHECK(one.battle && one.battle->battlers[0].hp == one.party[2].maxHp && one.battle->battlers[0].status == 0);
	}
	// A foe that Pursuit fells as it leaves gives its experience, and who came in for it is the next to share
	// (battle-moves.md, Pursuit). Perish Song makes it leave.
	constexpr std::uint16_t kChase = 228;
	w.battle.moves[kChase] = {.effect = battle::raw(battle::Effect::Pursuit), .power = 40, .accuracy = 100, .pp = 20};
	wild::State chase = start;
	PT_CHECK(wild::beginTrainer(chase, w, {.enemy1 = 1}) && chase.battle);
	if (chase.battle) {
		gives(chase.battle->battlers[0], kChase);
		chase.battle->battlers[1].hp = 1;
		chase.battle->battlers[1].moveEffects |= battle::kPerishing;
		const std::uint32_t before = chase.party[0].experience;
		const auto t = wild::choose(chase, w, {});
		PT_CHECK(t && t->enemySwitched == 1 && chase.enemyMember == 1 && chase.participants == 1 && chase.party[0].experience > before);
		PT_CHECK(chase.battle && chase.battle->reserves == 0 && chase.battle->battlers[1].hp > 0);
	}
	w.battle.trainers[1].battleKind = 2;
	wild::State two = start;
	PT_CHECK(wild::beginTrainer(two, w, {.enemy1 = 1}) && two.doubles);
	if (!two.doubles) {
		return;
	}
	gives(two.doubles->battlers[0], kWish);
	gives(two.doubles->battlers[2], kPass);
	two.doubles->battlers[0].speed = 3;
	// Both pick the third: the first to act has it, and for the other the next able comes in, the fourth.
	const auto t = wild::chooseDouble(two, w, {battle::Choice{.slot = 0, .target = 1, .passTo = 2}, battle::Choice{.slot = 0, .target = 1, .passTo = 2}});
	PT_CHECK(t && two.doubles && two.party[0].hp == 0 && two.party[1].hp > 0);
	PT_CHECK((two.doublesMembers == std::array<std::uint8_t, 2>{2, 3}) && (two.participants & 0b1100) == 0b1100);
	if (two.doubles && two.doublesMembers[0] == 2) {
		PT_CHECK(two.doubles->battlers[0].hp == two.party[2].maxHp && two.doubles->battlers[0].status == 0);
	}
	PT_CHECK(two.party[1].pp[0] == 9);  // what it spent, back in the party
	const auto saved = wild::load(wild::save(two));
	PT_CHECK(saved && *saved == two);
}

// A trainer of battle kind 2 with two Pokémon: a double battle (battle-doubles.md, Double battles), played to
// its end.
void doubles() {
	wild::World w = world();
	w.battle.trainers.resize(6);
	w.battle.parties.resize(6);
	w.battle.classGenders = {0, 0, 1};
	w.battle.prizeRates = {0, 0, 25};
	formats::trainer::Member m;
	m.level = 3;
	m.species = 2;
	w.battle.trainers[4].trainerClass = 2;
	w.battle.trainers[4].aiFlags = 1;
	w.battle.trainers[4].battleKind = 2;
	w.battle.parties[4] = {m, m};
	w.battle.trainers[5] = w.battle.trainers[4];
	w.battle.parties[5] = {m, m, m};
	wild::State s = walker(1);
	s.party.push_back(member(200, 60));
	s.party.push_back(member(200, 60));
	s.party[0].hp = 0;  // the first two able to fight go out: members 1 and 2
	s.battleSeed = 0x2468ACE0;
	s.money = 100;
	const wild::State before = s;
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 5}) && s == before);  // three Pokémon: replacements not played
	PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 4}) && s.doubles && !s.battle && s.trainer == 4);
	if (!s.doubles)
		return;
	PT_CHECK((s.doublesMembers == std::array<std::uint8_t, 2>{1, 2}));
	// Past the draws of its start (battle-doubles.md, Double battles: the opening): four as it is set up, and the opening's.
	battle::BattleState opened = *s.doubles;
	battle::seed(opened, 0x2468ACE0);
	battle::openBattle(opened, w.battle);
	PT_CHECK(s.doubles->rng.state == opened.rng.state);
	PT_CHECK(s.doubles->criticals && s.doubles->aiFlags == 1 && s.doubles->battlers[1].species == 2);
	PT_CHECK(s.party[1].friendship == before.party[1].friendship);  // class 2: no rise
	// A leader's class raises every member's friendship as the battle starts, the battler's copy too (battle.md,
	// Friendship); an egg keeps its count.
	wild::State leader = before;
	leader.party[1].friendship = 99;
	leader.party[2].friendship = 200;
	leader.party[0].egg = true;
	leader.party[0].friendship = 10;
	wild::World leaders = w;
	leaders.battle.trainers[4].trainerClass = battle::kLeaderClasses.front();
	leaders.battle.classGenders.resize(battle::kLeaderClasses.front() + 1u);
	leaders.battle.prizeRates.resize(battle::kLeaderClasses.front() + 1u);
	auto begun = wild::beginTrainer(leader, leaders, {.enemy1 = 4});
	PT_CHECK(begun && leader.doubles);
	PT_CHECK(leader.party[1].friendship == 102 && leader.party[2].friendship == 201 && leader.party[0].friendship == 10);
	PT_CHECK(leader.doubles && leader.doubles->battlers[0].friendship == 102);
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 4}));
	PT_CHECK(!wild::choose(s, w, {}));  // not the single battle's menu
	auto saved = wild::load(wild::save(s));
	PT_CHECK(saved && *saved == s);
	{  // items (battle-doubles.md, Items from the bag): one by each, given before the foes' moves; a ball is refused
		constexpr std::uint16_t kPotion = 17;
		constexpr std::size_t kKinds = 5, kHp = 13;
		wild::World bag = w;
		bag.itemPockets.assign(20, 1);
		bag.itemPockets[battle::kPokeBall] = 2;
		bag.items.resize(20);
		bag.items[kPotion].partyUse = 1;
		bag.items[kPotion].partyParameters[kKinds] = 4;
		bag.items[kPotion].partyParameters[kHp] = 20;
		wild::State hurt = s;
		hurt.bag[1] = {{kPotion, 2}};
		hurt.bag[2] = {{battle::kPokeBall, 5}};
		hurt.doubles->battlers[0].hp = 10;
		hurt.doubles->battlers[2].hp = 30;
		const auto use = [](std::uint16_t id, std::uint8_t who) {
			return battle::Choice{.use = battle::Choice::Use{.item = id, .member = who}};
		};
		const auto gives = wild::given(hurt, bag, *use(kPotion, 2).use);
		PT_CHECK(gives && gives->battler == 2 && gives->hp == 20 && !wild::given(hurt, bag, *use(battle::kPokeBall, 1).use));
		wild::State both = hurt;
		const auto t = wild::chooseDouble(both, bag, {use(kPotion, 1), use(kPotion, 2)});
		PT_CHECK(t && t->used[0] == 20 && t->used[1] == 20 && both.bag[1].empty() && both.doubles);
		std::array<int, 4> lost{};
		for (const battle::Action &action : t ? t->actions : std::vector<battle::Action>{}) {
			PT_CHECK(action.battler % 2 == 1);
			lost[action.target & 3] += action.damage;
		}
		PT_CHECK(both.doubles && both.doubles->battlers[0].hp == 30 - lost[0] && both.doubles->battlers[2].hp == 50 - lost[2]);
		wild::State other = hurt;  // the second's Potion for the first, which moves
		const auto o = wild::chooseDouble(other, bag, {battle::Choice{0, 1}, use(kPotion, 1)});
		PT_CHECK(o && o->used[0] == 20 && !o->used[1] && other.bag[1][0].count == 1);
		// The last one is gone by the second's choice; a ball at a trainer's; a member not hurt: nothing is taken.
		wild::State one = hurt;
		one.bag[1][0].count = 1;
		wild::State same = one;
		PT_CHECK(!wild::chooseDouble(same, bag, {use(kPotion, 1), use(kPotion, 2)}) && same == one);
		same = hurt;
		PT_CHECK(!wild::chooseDouble(same, bag, {use(battle::kPokeBall, 1), battle::Choice{0, 1}}) && same == hurt);
		same = s;
		same.bag = hurt.bag;
		const wild::State whole = same;
		PT_CHECK(!wild::chooseDouble(same, bag, {use(kPotion, 1), battle::Choice{0, 1}}) && same == whole);
	}
	const std::uint32_t experience = s.party[1].experience;
	for (int i = 0; i < 20 && s.doubles; ++i) {
		auto t = wild::chooseDouble(s, w, {battle::Choice{0, 1}, battle::Choice{0, 3}});
		PT_CHECK(t.has_value());
		if (!t)
			return;
	}
	PT_CHECK(!s.doubles && s.last == wild::Outcome::Won && s.trainer == 0 && s.money > 100);
	PT_CHECK(s.party[1].experience > experience && s.party[2].experience > experience && s.party[0].experience == 0);
	PT_CHECK(!wild::chooseDouble(s, w, {}));

	wild::State three = walker(1);  // member 1 falls and member 2 comes in for it
	three.party.push_back(member(2, 60));
	three.party.push_back(member(2, 60));
	three.party[0].attack = 2;
	three.party[0].hp = 1;
	three.battleSeed = 0x13579BDF;
	PT_CHECK(wild::beginTrainer(three, w, {.enemy1 = 4}) && three.doubles && three.doubles->playerReserves == 1);
	auto aim = [&] {  // at a standing foe
		const std::uint8_t foe = three.doubles->battlers[1].hp > 0 ? 1 : 3;
		return std::array<battle::Choice, 2>{battle::Choice{0, foe}, battle::Choice{0, foe}};
	};
	for (int i = 0; i < 20 && three.doubles && three.doubles->replacing == 4; ++i)
		PT_CHECK(wild::chooseDouble(three, w, aim()));
	PT_CHECK(three.doubles && three.doubles->replacing == 0);
	if (!three.doubles || three.doubles->replacing != 0)
		return;
	{  // a switch by choice: the one that leaves is in the party as it was, the other out and counted as out
		wild::State swap = walker(1);
		swap.party.push_back(member(2, 60));
		swap.party.push_back(member(2, 60));
		swap.party.push_back(member(2, 60));
		PT_CHECK(wild::beginTrainer(swap, w, {.enemy1 = 4}) && swap.doubles);
		if (!swap.doubles)
			return;
		swap.doubles->battlers[0].hp -= 1;
		const wild::State unswapped = swap;
		const auto to = [](std::uint8_t place) { return battle::Choice{.switchTo = place}; };
		for (const std::uint8_t refused : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{9}})
			PT_CHECK(!wild::chooseDouble(swap, w, {to(refused), battle::Choice{0, 1}}) && swap == unswapped);
		PT_CHECK(!wild::chooseDouble(swap, w, {to(2), to(0)}) && swap == unswapped);
		PT_CHECK(wild::chooseDouble(swap, w, {to(2), battle::Choice{0, 1}}).has_value());
		PT_CHECK(swap.doublesMembers[0] == 2 && swap.party[0].hp == unswapped.doubles->battlers[0].hp && (swap.participants & 7) == 7);

		// Struck by Pursuit as it leaves, it keeps the damage in the party (battle-doubles.md, A switch by choice).
		constexpr std::uint16_t kChase = 228;
		wild::World chasing = w;
		chasing.battle.moves.resize(std::max<std::size_t>(chasing.battle.moves.size(), kChase + 1u));
		chasing.battle.moves[kChase] = {.effect = battle::raw(battle::Effect::Pursuit), .power = 1, .accuracy = 100, .pp = 20};
		wild::State chased = unswapped;
		for (const std::size_t foe : {std::size_t{1}, std::size_t{3}}) {
			chased.doubles->battlers[foe].moves = {kChase, 0, 0, 0};
			chased.doubles->battlers[foe].pp = {20, 0, 0, 0};
		}
		const auto left = wild::chooseDouble(chased, chasing, {to(2), battle::Choice{0, 1}});
		PT_CHECK(left && left->leftWith[0] && *left->leftWith[0] < unswapped.doubles->battlers[0].hp);
		PT_CHECK(left && left->leftWith[0] && chased.doublesMembers[0] == 2 && chased.party[0].hp == *left->leftWith[0]);
	}
	const wild::State waiting = three;
	PT_CHECK(!wild::chooseDouble(three, w, {}) && three == waiting);
	PT_CHECK(!wild::replaceDouble(three, w, 0) && !wild::replaceDouble(three, w, 1) && !wild::replaceDouble(three, w, 9));
	PT_CHECK(wild::replaceDouble(three, w, 2) && three.party[0].hp == 0 && three.doublesMembers[0] == 2);
	PT_CHECK(three.doubles->battlers[0].hp == three.party[2].hp && three.doubles->playerReserves == 0);
	PT_CHECK(!wild::replaceDouble(three, w, 2));
	for (int i = 0; i < 30 && three.doubles; ++i)
		PT_CHECK(wild::chooseDouble(three, w, aim()));
	PT_CHECK(!three.doubles && three.last.has_value());

	wild::State one = walker(1);  // one able to fight: refused
	one.party.push_back(member(200, 60));
	one.party[1].hp = 0;
	PT_CHECK(!wild::beginTrainer(one, w, {.enemy1 = 4}) && !one.doubles);
}

// Beside a companion a step meets two wild Pokémon (encounters.md, Beside a companion): one pair of rate checks, then a
// slot draw and a Pokémon twice. No prize; a run by battler 1's speed; experience without a trainer battle's half more.
void wildPair() {
	constexpr std::uint16_t kCompanion = 3;
	wild::World w = world();
	w.battle.trainers.resize(4);
	w.battle.parties.resize(4);
	w.battle.classGenders = {0, 0, 1};
	w.battle.trainers[kCompanion].trainerClass = 2;
	formats::trainer::Member m;
	m.level = 3;
	m.species = 2;
	w.battle.parties[kCompanion] = {m};
	const wild::When beside{.hour = 12, .partner = kCompanion};
	wild::State s = walker(seedWhere(true));
	s.money = 100;
	const auto met = wild::arrive(s, w, 0, grass, beside);
	PT_CHECK(met && *met && s.doubles && !s.battle);
	if (!s.doubles) {
		return;
	}
	Lcg field{seedWhere(true)};
	field.next();
	field.next();
	std::array<Battler, 2> foes;
	for (Battler &foe : foes) {
		field.next();
		foe = battle::wildPokemon(field, 2, 3, w.battle).value_or(Battler{});
	}
	PT_CHECK(s.field == field && s.doubles->battlers[1] == foes[0] && s.doubles->battlers[3] == foes[1]);
	PT_CHECK(s.doubles->kind == battle::Kind::Wild && s.doubles->multi && s.partner == kCompanion && s.trainer == 0);
	const auto saved = wild::load(wild::save(s));
	PT_CHECK(saved && *saved == s);

	const battle::Choice run{.run = true};
	wild::State fast = s;
	fast.doubles->battlers[0].speed = 50;
	fast.doubles->battlers[1].speed = 40;
	fast.doubles->battlers[3].speed = 100;
	PT_CHECK(wild::chooseDouble(fast, w, {run, {}}) && !fast.doubles && fast.last == wild::Outcome::Ran);
	bool stayed = false, away = false;
	for (std::uint32_t seed = 0; seed < 32; ++seed) {
		wild::State slow = s;
		slow.doubles->battlers[0].speed = 40;
		slow.doubles->battlers[1].speed = 100;
		slow.doubles->battlers[3].speed = 1;
		slow.doubles->rng.state = seed * 0x01234567u;
		const auto turn = wild::chooseDouble(slow, w, {run, {}});
		PT_CHECK(turn && turn->ran == !slow.doubles);
		if (!turn) {
			return;
		}
		PT_CHECK(turn->ran || slow.doubles->escapes == 1);
		PT_CHECK(turn->ran == turn->actions.empty());
		(turn->ran ? away : stayed) = true;
	}
	PT_CHECK(stayed && away);

	{  // a ball only at the last one standing, whichever it is; the catch ends the battle
		wild::World bag = w;
		bag.itemPockets.assign(20, 2);
		bag.items.resize(20);
		const battle::Choice ball{.use = battle::Choice::Use{.item = battle::kMasterBall}};
		wild::State two = s;
		two.bag[2] = {{battle::kMasterBall, 2}};
		const wild::State unthrown = two;
		PT_CHECK(!wild::chooseDouble(two, bag, {ball, {}}) && two == unthrown);
		for (const std::uint8_t down : {std::uint8_t{1}, std::uint8_t{3}}) {
			wild::State last = two;
			last.doubles->battlers[down].hp = 0;
			const Battler left = last.doubles->battlers[down ^ 2];
			const auto t = wild::chooseDouble(last, bag, {ball, {}});
			PT_CHECK(t && t->thrown && t->thrown->caught && t->actions.empty() && !last.doubles);
			PT_CHECK(last.last == wild::Outcome::Caught && last.party.size() == 2 && last.bag[2][0].count == 1);
			PT_CHECK(last.party.back().personality == left.personality && last.caught.size() == 1);
		}
	}
	const std::uint32_t before = s.party[0].experience;
	wild::State won = s;
	for (int i = 0; i < 20 && won.doubles; ++i) {
		const std::uint8_t foe = won.doubles->battlers[1].hp > 0 ? 1 : 3;
		PT_CHECK(wild::chooseDouble(won, w, {battle::Choice{0, foe}, {}}));
	}
	// Each foe's yield is halved for the two who were out against it, but the companion takes none of the player's.
	const std::uint32_t whole = w.battle.species[2].experienceYield * 3u / 7u;
	const std::uint32_t gained = won.party[0].experience - before;
	PT_CHECK(!won.doubles && won.last == wild::Outcome::Won && won.money == 100 && gained > 0 && gained <= 2 * whole);
}

// Command 672's multi battle: the player's one out and a partner against two trainers of one Pokémon each (battle.md,
// Multi battles), played to its end.
void multis() {
	wild::World w = world();
	w.battle.trainers.resize(7);
	w.battle.parties.resize(7);
	w.battle.classGenders = {0, 0, 1};
	w.battle.prizeRates = {0, 0, 25};
	formats::trainer::Member m;
	m.level = 3;
	m.species = 2;
	for (std::size_t t = 4; t <= 6; ++t) {
		w.battle.trainers[t].trainerClass = 2;
		w.battle.trainers[t].aiFlags = static_cast<std::uint32_t>(t);
		w.battle.parties[t] = {m};
	}
	w.battle.parties[3] = {m, m};
	w.battle.trainers[3].aiFlags = 3;
	wild::State s = walker(1);
	s.party.push_back(member(200, 60));
	s.battleSeed = 0x2468ACE0;
	s.money = 100;
	const wild::State before = s;
	// A partner with two Pokémon keeps the second for its replacement (battle-doubles.md, Multi battles: the
	// partner's replacement).
	PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 4, .partner = 3, .enemy2 = 6}) && s.doubles &&
	         s.doubles->partnerReserves == 1 && s.doubles->partnerReserveMember[0] == 1);
	s = before;
	PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 4, .partner = 5, .enemy2 = 6}) && s.doubles && s.trainer == 4 &&
	         s.secondTrainer == 6 && s.partner == 5);
	if (!s.doubles)
		return;
	PT_CHECK(s.doubles->multi && s.doubles->aiFlags == 4 && s.doubles->partnerFlags == 5 && s.doubles->secondFlags == 6);
	PT_CHECK(s.doubles->battlers[2].species == 2 && s.doubles->battlers[2].trainerId == 0 && s.doubles->playerReserves == 1);
	s.traded.push_back({.personality = 0x1234u, .trainerName = {0x12B, 0xFFFF}, .trainerGender = 1, .language = 2,
	                    .level = 9, .contest = {1, 2, 3, 4, 5}});
	auto saved = wild::load(wild::save(s));
	PT_CHECK(saved && *saved == s && saved->traded.size() == 1);
	const std::uint32_t experience = s.party[0].experience;
	for (int i = 0; i < 20 && s.doubles; ++i) {
		const std::uint8_t foe = s.doubles->battlers[1].hp > 0 ? 1 : 3;
		auto t = wild::chooseDouble(s, w, {battle::Choice{0, foe}, battle::Choice{3, 9}});  // the second is not read
		PT_CHECK(t.has_value() && t->partner.has_value());
		if (!t)
			return;
	}
	PT_CHECK(!s.doubles && s.last == wild::Outcome::Won && s.trainer == 0 && s.secondTrainer == 0 && s.partner == 0);
	PT_CHECK(s.party[0].experience > experience && s.party[1].experience == before.party[1].experience);
	auto one = battle::prize(4, w.battle);
	PT_CHECK(one && s.money == 100 + 2 * *one);
	// Two trainers with no partner (battle-doubles.md, Two single trainers): both of the player's battlers are asked,
	// each foe is replaced from its own trainer's party, and both prizes are paid once both parties are out.
	s = before;
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 4, .enemy2 = 4}) && s == before);  // a single trainer twice
	// Each of the two has its own bag (battle-doubles.md, The foes' bag items); beside a partner neither has one.
	wild::World bags = w;
	bags.battle.trainers[4].items = {17, 0, 23, 0};
	bags.battle.trainers[3].items = {57, 0, 0, 0};
	PT_CHECK(wild::beginTrainer(s, bags, {.enemy1 = 4, .enemy2 = 3}) && s.doubles &&
	         s.doubles->trainerItems == bags.battle.trainers[4].items && s.doubles->trainerItemCount == 2 &&
	         s.doubles->secondItems == bags.battle.trainers[3].items && s.doubles->secondItemCount == 1);
	auto carried = wild::load(wild::save(s));
	PT_CHECK(carried && *carried == s);
	s = before;
	PT_CHECK(wild::beginTrainer(s, bags, {.enemy1 = 4, .partner = 5, .enemy2 = 3}) && s.doubles &&
	         s.doubles->trainerItemCount == 0 && s.doubles->secondItems == (std::array<std::uint16_t, 4>{}));
	s = before;
	PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 4, .enemy2 = 3}) && s.doubles && s.trainer == 4 &&
	         s.secondTrainer == 3 && s.partner == 0);
	if (!s.doubles)
		return;
	PT_CHECK(!s.doubles->multi && s.doubles->twoTrainers && s.doubles->aiFlags == 4 && s.doubles->secondFlags == 3);
	PT_CHECK(s.doubles->reserves == 0 && s.doubles->secondReserves == 1 && s.doubles->playerReserves == 0);
	PT_CHECK(s.doublesMembers[0] == 0 && s.doublesMembers[1] == 1 && s.participants == 3);
	auto pair = wild::load(wild::save(s));
	PT_CHECK(pair && *pair == s);
	bool replaced = false, firstAloneOut = false;
	for (int i = 0; i < 40 && s.doubles; ++i) {
		const std::uint8_t foe = s.doubles->battlers[1].hp > 0 ? 1 : 3;
		auto t = wild::chooseDouble(s, w, {battle::Choice{0, foe}, battle::Choice{0, foe}});
		PT_CHECK(t.has_value() && !t->partner.has_value());
		if (!t) {
			std::printf("wild_kinds_test: two trainers: %s\n", t.error().message.c_str());
			return;
		}
		if (s.doubles) {
			replaced = replaced || s.doubles->secondReserves == 0;
			firstAloneOut = firstAloneOut || s.doubles->battlers[1].hp == 0;
		}
	}
	PT_CHECK(!s.doubles && s.last == wild::Outcome::Won && s.secondTrainer == 0 && replaced && firstAloneOut);
	auto other = battle::prize(3, w.battle);
	PT_CHECK(one && other && s.money == 100 + *one + *other);
}

// Command 701's wild battle (battle.md, A scripted wild battle): the wild Pokémon's draws from the field generator,
// the battle against the first member able to fight, and the step counter kept.
void scripted() {
	wild::World w = world();
	w.zonePlaces = {7, 9};
	wild::State s = walker(1);
	s.party.push_back(member(200, 60));
	s.party[0].hp = 0;
	s.field.state = 0x12345678u;
	s.steps = 3;
	s.battleSeed = 0x3A0C5E8Eu;
	const wild::State before = s;
	PT_CHECK(!wild::beginScripted(s, w, 1, 0, 0, 15) && s == before);  // no species 0
	s.party[0].ability = 28;  // Synchronize at slot 0, fainted: its draws are not played
	PT_CHECK(!wild::beginScripted(s, w, 1, 0, 2, 15));
	s.party[0].ability = before.party[0].ability;
	PT_CHECK(wild::beginScripted(s, w, 1, 0, 2, 15) && s.battle && s.fighting == 1 && s.steps == 3);
	if (!s.battle)
		return;
	// The draws as the harness saw for seed 0x12345678: personality 0x768710E8, IVs 0x1211185A, 16 in all.
	Lcg field{0x12345678u};
	auto want = battle::wildPokemon(field, 2, 15, w.battle);
	PT_CHECK(want && s.battle->battlers[1] == *want && s.field.state == field.state);
	PT_CHECK(s.battle->battlers[1].personality == 0x768710E8u && s.battle->battlers[1].ivs == 0x1211185Au);
	PT_CHECK(s.battle->kind == battle::Kind::Wild && s.battle->criticals && s.battlePlace == 9 && !s.battleSeed);
	PT_CHECK(!wild::beginScripted(s, w, 1, 0, 2, 15));  // a battle already on
	// In a form: the same draws and moves, the form's stats, types and ability, at full HP; none with no
	// record.
	wild::State formed = before;
	formed.party[0].ability = before.party[0].ability;
	formats::SpeciesRecord record = w.battle.species[2];
	record.abilities = {26, 0};
	record.types = {7, 16};
	record.baseStats[1] = static_cast<std::uint8_t>(record.baseStats[1] + 40);
	PT_CHECK(!wild::beginScripted(formed, w, 1, 0, 2, 15, wild::WildForm{1, nullptr}) && formed == before);
	PT_CHECK(wild::beginScripted(formed, w, 1, 0, 2, 15, wild::WildForm{1, &record}) && formed.battle);
	if (!formed.battle)
		return;
	const battle::Battler &foe = formed.battle->battlers[1];
	PT_CHECK(foe.form == 1 && foe.ability == 26 && foe.types == record.types && foe.hp == foe.maxHp);
	PT_CHECK(foe.personality == want->personality && foe.moves == want->moves && foe.attack > want->attack);
	PT_CHECK(formed.field.state == s.field.state);
}

// With PT_ROM: 793's Giratina (battle.md, A scripted wild battle), from field seed 0x12345678 at level 47,
// in its Origin form. The harness's (792 the same in the Altered form): personality 0x768710E8, IVs
// 0x1211185A, HP 210/210, stats 129, 90, 90, 118, 103, Ghost and Dragon, ability 26, moves 466, 246, 337
// and 467.
void giratinaOrigin() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		return;
	}
	auto image = rom::Image::load(path);
	auto w = image ? wild::readWorld(*image) : rom::Result<wild::World>(std::unexpected(image.error()));
	auto forms =
		image ? form::readRecords(*image) : rom::Result<form::Records>(std::unexpected(image.error()));
	PT_CHECK(w && forms);
	if (!w || !forms) {
		return;
	}
	constexpr std::uint16_t kGiratina = 487;
	wild::State s = walker(1);
	s.field.state = 0x12345678u;
	const auto *record = form::recordOf(kGiratina, form::kOrigin, w->battle.species, *forms);
	const wild::WildForm origin{form::kOrigin, record};
	PT_CHECK(record != nullptr && wild::beginScripted(s, *w, 1, 0, kGiratina, 47, origin) && s.battle);
	if (!s.battle) {
		return;
	}
	const Battler &b = s.battle->battlers[1];
	using Stats = std::array<std::uint16_t, 7>;
	PT_CHECK((Stats{b.hp, b.maxHp, b.attack, b.defence, b.speed, b.spAttack, b.spDefence}) ==
	         (Stats{210, 210, 129, 90, 90, 118, 103}));
	PT_CHECK(b.personality == 0x768710E8u && b.ivs == 0x1211185Au);
	PT_CHECK(b.ability == 26 && b.form == form::kOrigin);
	PT_CHECK(b.types == (std::array<std::uint8_t, 2>{7, 16}));
	PT_CHECK(b.moves == (std::array<std::uint16_t, 4>{466, 246, 337, 467}));
	std::printf("wild_test: 793's Giratina in its Origin form as the harness saw it\n");
}

void gifts() {
	wild::World w = world();
	w.zonePlaces = {7, 9};
	wild::State s;
	s.field.state = 0x12345678u;
	s.trainerId = 0xC8CE7175u;
	s.party = {member(50, 30)};
	w.battle.species[2].friendship = 70;  // the species' base, which a gift starts with
	auto got = wild::receive(s, w, 1, 2, 5, 0);
	PT_CHECK(got && *got && s.party.size() == 2);
	if (s.party.size() == 2) {
		const Battler &b = s.party[1];
		PT_CHECK(b.species == 2 && b.level == 5 && b.personality == 0x84EA0B71u && b.ivs == 0x3A70598Au);
		PT_CHECK(b.trainerId == 0xC8CE7175u && b.experience == 5000 && b.hp == b.maxHp && b.moves[0] == 33);
		PT_CHECK(b.friendship == 70);
	}
	PT_CHECK(s.caught.size() == 1 && s.caught[0] == (wild::Catch{0x84EA0B71u, 4, 9, 24, 5}));
	PT_CHECK((s.dexCaught[0] & 2) != 0 && (s.dexSeen[0] & 2) != 0);

	// Six in the party: the four draws, nothing added.
	wild::State full = s;
	full.party.resize(6, member(50, 30));
	full.dexCaught = full.dexSeen = {};
	Lcg after = full.field;
	for (int i = 0; i < 4; ++i)
		after.next();
	got = wild::receive(full, w, 1, 2, 5, 0);
	PT_CHECK(got && !*got && full.party.size() == 6 && full.field == after && full.caught.size() == 1);
	PT_CHECK(full.dexCaught[0] == 0 && full.dexSeen[0] == 0);

	// Refused, with nothing drawn: a zone past the World's, no species.
	const Lcg before = s.field;
	PT_CHECK(!wild::receive(s, w, 2, 2, 5, 0) && !wild::receive(s, w, 1, 9, 5, 0));
	PT_CHECK(s.field == before && s.party.size() == 2);
	// A held item goes with it (tools/harness/save_gift.py, held).
	got = wild::receive(s, w, 1, 2, 5, 17);
	PT_CHECK(got && *got && s.party.size() == 3 && s.party.back().item == 17);
}

// Command 151's egg (script-commands/100-199.md, Command 151; tools/harness/script_egg.py): the four draws as
// for 150, at level 1, an egg with its species' cycles as friendship, no Pokédex bit; nothing with six in the
// party. An egg never fights: the battle sends in the first member that is not one.
void eggs() {
	wild::World w = world();
	wild::State s;
	s.field.state = 0x12345678u;
	s.trainerId = 0xC8CE7175u;
	s.party = {member(50, 30)};
	w.battle.species[2].eggCycles = 10;
	auto got = wild::receiveEgg(s, w, 2, 2011);
	PT_CHECK(got && *got && s.party.size() == 2);
	if (s.party.size() == 2) {
		const Battler &b = s.party[1];
		PT_CHECK(b.egg && b.species == 2 && b.level == 1 && b.personality == 0x84EA0B71u && b.ivs == 0x3A70598Au);
		PT_CHECK(b.trainerId == 0xC8CE7175u && b.friendship == 10 && b.hp == b.maxHp);
		PT_CHECK(!battle::able(b) && battle::able(s.party[0]));
	}
	PT_CHECK(s.caught.size() == 1 && s.caught[0] == (wild::Catch{0x84EA0B71u, 4, 0, 0, 0, 2011}));
	PT_CHECK(s.dexCaught == wild::DexBits{} && s.dexSeen == wild::DexBits{});
	s.friendshipSteps = 0x7F;
	PT_CHECK(wild::load(wild::save(s)) == s);

	wild::State full = s;
	full.party.resize(6, member(50, 30));
	const wild::State before = full;
	got = wild::receiveEgg(full, w, 2, 2011);
	PT_CHECK(got && !*got && full == before);
	PT_CHECK(!wild::receiveEgg(s, w, 9, 2011) && s.party.size() == 2);

	// The egg first, a member able to fight second: the battle sends in the second.
	wild::State lead = walker(1);
	lead.party = {s.party[1], member(200, 60)};
	lead.field.state = 0x12345678u;
	PT_CHECK(wild::beginScripted(lead, w, 1, 0, 2, 15) && lead.fighting == 1);
	wild::State eggOnly = walker(1);
	eggOnly.party = {s.party[1]};
	PT_CHECK(!wild::beginScripted(eggOnly, w, 1, 0, 2, 15));
}
