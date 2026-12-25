// Wild and trainer battles on the synthetic world: Roar, respawns, the state's save and load, the Great
// Marsh, catching, healing items, the move survey and the bag's pockets.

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
#include "sim/wild.h"

using namespace pt;
using namespace pt::sim;
using battle::Battler;

// A trainer's Roar at the player in a single battle (battle-moves.md, Roar and Whirlwind): the battle holds
// the party's other members able to fight; the one Roar brings in fights on, and the one sent out keeps its
// HP.
void roared() {
	wild::World w = world();
	constexpr std::uint16_t kRoarMove = 46;
	constexpr std::int8_t kRoarPriority = -6;
	w.battle.moves.resize(kRoarMove + 1);
	w.battle.moves[kRoarMove] = mv(0);
	w.battle.moves[kRoarMove].kind = 2;
	w.battle.moves[kRoarMove].effect = battle::raw(battle::Effect::Roar);
	w.battle.moves[kRoarMove].priority = kRoarPriority;
	w.battle.trainers.resize(2);
	w.battle.parties.resize(2);
	w.battle.classGenders = {0, 0, 1};
	w.battle.trainers[1].trainerClass = 2;
	formats::trainer::Member m;
	m.level = 3;
	m.species = 2;
	w.battle.parties[1] = {m};
	w.battle.prizeRates = {0, 0, 25};
	wild::State s = walker(1);
	s.party = {member(1, 60), member(1, 50)};
	s.party[1].species = 2;
	s.battleSeed = 0x310CFF19;
	PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 1}) && s.battle);
	if (!s.battle)
		return;
	s.battle->battlers[1].moves = {kRoarMove, 0, 0, 0};
	s.battle->battlers[1].pp = {20, 0, 0, 0};
	for (int i = 0; i < 10 && s.battle && s.fighting == 0; ++i) {
		PT_CHECK(wild::choose(s, w, {}));
	}
	PT_CHECK(s.battle && s.fighting == 1 && s.battle->battlers[0].species == 2);
	PT_CHECK(s.battle && s.battle->playerMember == 1);
	PT_CHECK(s.party[0].hp == s.battle->playerBench[0].hp && s.party[0].pp == s.battle->playerBench[0].pp);
	PT_CHECK((s.participants & 3) == 3);
	auto back = wild::load(wild::save(s));
	PT_CHECK(back && *back == s);
}

// A rod (field-movement.md, Fishing): the bite's draws with the wild Pokémon built at once, the cast kept by a save,
// and a landed one's battle, which leaves the step counter.
void fishes() {
	wild::World w = world();
	formats::WaterTable &fish = w.records[0]->oldRod;
	const std::uint16_t zone = 0;
	wild::State s = walker(1);
	s.steps = 3;
	PT_CHECK(!wild::endCast(s, w, zone, 0));  // no rod is out
	wild::State none = s;
	PT_CHECK(wild::castRod(none, w, zone, fishing::Rod::Old) && none.cast && !none.cast->hooked && none.field == s.field);
	PT_CHECK(!wild::castRod(none, w, zone, fishing::Rod::Old));  // one is out
	auto over = wild::endCast(none, w, zone, 0);
	PT_CHECK(over && !*over && !none.battle && !none.cast);

	fish.rate = 100;
	fish.slots.fill({.maxLevel = 7, .minLevel = 7, .species = 2});
	PT_CHECK(wild::castRod(s, w, zone, fishing::Rod::Old) && s.cast && s.cast->hooked);
	if (!s.cast || !s.cast->hooked)
		return;
	PT_CHECK(s.cast->hooked->species == 2 && s.cast->hooked->level == 7);
	auto back = wild::load(wild::save(s));
	PT_CHECK(back && *back == s);
	wild::State lost = s;
	lost.cast->end = fishing::End::Late;
	over = wild::endCast(lost, w, zone, 0);
	PT_CHECK(over && !*over && !lost.battle);
	s.cast->end = fishing::End::Landed;
	const Battler hooked = *s.cast->hooked;
	const std::uint32_t seed = s.field.state;
	over = wild::endCast(s, w, zone, 0);
	PT_CHECK(over && *over && s.battle && !s.cast && s.battle->battlers[1].personality == hooked.personality);
	PT_CHECK(s.steps == 3);
	if (!s.battle)
		return;
	const auto fresh = battle::begin(battle::Kind::Wild, s.battle->battlers[0], hooked, seed, true, w.battle);
	PT_CHECK(s.battle->rng.state == fresh.rng.state);  // the field generator's state as it begins
}

// Where a loss wakes the player, and entering a zone that changes it.
void respawns() {
	const wild::World w = world();
	wild::State s;
	auto home = wild::respawnOf(s, w);
	PT_CHECK(home && home->zone == 414 && home->x == 8 && home->z == 8);
	wild::entered(s, w, 420);
	PT_CHECK(s.respawn == 2);
	wild::entered(s, w, 393);  // not allowed
	wild::entered(s, w, 342);  // no entry
	PT_CHECK(s.respawn == 2);
	wild::entered(s, w, 414);
	PT_CHECK(s.respawn == 1);
	for (const std::uint16_t bad : {std::uint16_t{0}, std::uint16_t{4}}) {
		s.respawn = bad;
		PT_CHECK(!wild::respawnOf(s, w));
	}
}

void saveAndLoad() {
	const wild::World w = world();
	wild::State s = walker(seedWhere(true));
	s.party.push_back(member(5, 5));
	PT_CHECK(wild::arrive(s, w, 0, grass, {12}));
	s.battleSeed = 0x1234;
	s.last = wild::Outcome::Lost;
	s.trainerId = 0xC8CE7175;
	s.party[0].nickname = {0x13E, 0xFFFF};
	s.party[0].trainerId = 0xC8CE7175;
	s.money = 123456;
	s.badges = 0x81;
	s.respawn = 7;
	s.bag[0] = {{17, 21}, {17, 4}};
	s.bag[7] = {{428, 1}};
	s.boxes.current = 5;
	s.boxes.slots[0] = sim::boxes::Saved{12};
	s.boxes.slots[539] = s.party[0];
	s.caught = {{0x1234, 4, 16, 2, 5}, {0x5678, 1, 17, std::nullopt, 9}};
	s.dexCaught[49] = 0x08;
	s.dexSeen[63] = 0x80;
	s.battlePlace = 16;
	s.battleTerrain = 2;
	const auto bytes = wild::save(s);
	auto back = wild::load(bytes);
	PT_CHECK(back && *back == s);
	wild::State none;
	auto empty = wild::load(wild::save(none));
	PT_CHECK(empty && *empty == none);
	for (std::size_t n = 0; n < bytes.size(); ++n) {
		PT_CHECK(!wild::load(std::span(bytes).first(n)));
	}
	for (std::size_t at : {std::size_t{4}, std::size_t{9}, bytes.size() / 2, bytes.size() - 1}) {
		auto bad = bytes;
		bad[at] ^= 0x10;
		PT_CHECK(!wild::load(bad));
	}
	wild::State full;
	full.bag[2].assign(formats::pocketSlots[2] + 1, {4, 1});  // one more than the Poké Balls pocket holds
	PT_CHECK(!wild::load(wild::save(full)));
	wild::State twice;  // one save's slot in two places
	twice.boxes.slots[4] = twice.boxes.slots[5] = sim::boxes::Saved{4};
	PT_CHECK(!wild::load(wild::save(twice)));
	twice.boxes.slots[5] = sim::boxes::Saved{540};
	PT_CHECK(!wild::load(wild::save(twice)));
	twice.boxes.slots[5] = sim::boxes::Saved{5};
	PT_CHECK(wild::load(wild::save(twice)));
	wild::State farBox;
	farBox.boxes.current = 18;
	PT_CHECK(!wild::load(wild::save(farBox)));
}

// Balls from the bag (battle.md, Catching): usable's refusals, one ball taken a throw, and a catch that ends
// the battle with the wild Pokémon in the party as the player's, or in a box when the party is full. The
// Great Marsh's battle (battle.md, The Great Marsh's battle): beginMarsh starts it with the visit's balls and
// the wild Pokémon's first flee test; its menu takes only a ball, bait, mud or a run; a catch is a Safari
// Ball's.
void marsh() {
	wild::World w = world();
	wild::State s = walker(seedWhere(true));
	auto r = wild::beginMarsh(s, w, 0, grass, {12}, 3);
	PT_CHECK(r && *r && s.battle && s.battle->marsh && s.battle->balls == 3);
	if (!s.battle)
		return;
	wild::State normal = walker(seedWhere(true));
	PT_CHECK(wild::arrive(normal, w, 0, grass, {12}) && normal.battle && !normal.battle->marsh);
	if (!normal.battle)
		return;
	Lcg fleeTest = normal.battle->rng;  // as arrive's start, then one draw
	fleeTest.next();
	PT_CHECK(s.battle->rng == fleeTest && s.battle->marshCatch == battle::kMarshStart);
	const wild::State before = s;
	PT_CHECK(!wild::choose(s, w, {.kind = wild::Choice::Kind::Move}) && s == before);
	const wild::Choice pokeBall{.kind = wild::Choice::Kind::Item, .item = battle::kPokeBall};
	PT_CHECK(!wild::choose(s, w, pokeBall) && s == before);

	wild::State ran = s;
	auto t = wild::choose(ran, w, {.kind = wild::Choice::Kind::Run});
	PT_CHECK(t && t->marsh && t->marsh->balls == 3 && !ran.battle && ran.last == wild::Outcome::Ran);

	wild::State fed = s;
	t = wild::choose(fed, w, {.kind = wild::Choice::Kind::Bait});
	PT_CHECK(t && t->marsh && (!fed.battle || fed.battle->marshCatch == battle::kMarshStart + 1));

	w.battle.species[2].catchRate = 255;
	std::uint16_t left = 3;
	while (s.battle) {
		t = wild::choose(s, w, {.kind = wild::Choice::Kind::Ball});
		PT_CHECK(t && t->marsh && t->marsh->balls == --left);
		if (!t || !t->marsh)
			break;
	}
	PT_CHECK(s.last == wild::Outcome::Caught || s.last == wild::Outcome::Ran);
	if (s.last == wild::Outcome::Caught)
		PT_CHECK(!s.caught.empty() && s.caught.back().ball == battle::kSafariBall);
}

void catching() {
	wild::World w = world();
	w.battle.species[2].catchRate = 255;
	w.itemPockets.assign(20, 0);
	w.items.resize(20);
	for (std::uint16_t ball = battle::kMasterBall; ball <= battle::kLastBall; ++ball)
		w.itemPockets[ball] = 2;
	w.itemPockets[17] = 1;
	wild::State s = walker(seedWhere(true));
	s.trainerId = 0xC8CE7175;
	s.bag[1] = {{17, 2}};
	s.bag[2] = {{battle::kPokeBall, 30}, {battle::kMasterBall, 1}};
	PT_CHECK(!wild::usable(s, w, battle::kPokeBall));  // no battle
	PT_CHECK(wild::arrive(s, w, 0, grass, {12}));
	PT_CHECK(wild::usable(s, w, battle::kPokeBall) && wild::usable(s, w, battle::kMasterBall));
	PT_CHECK(!wild::usable(s, w, battle::kGreatBall));  // none in the bag
	PT_CHECK(!wild::usable(s, w, 17));                 // no party use in its record
	PT_CHECK(!wild::usable(s, w, 19));                 // no pocket
	const wild::State before = s;
	PT_CHECK(!wild::choose(s, w, {.kind = wild::Choice::Kind::Item, .item = battle::kGreatBall}) && s == before);

	wild::State poke = s;
	int thrown = 0;
	for (; thrown < 30 && poke.battle; ++thrown) {
		auto t = wild::choose(poke, w, {.kind = wild::Choice::Kind::Item, .item = battle::kPokeBall});
		PT_CHECK(t && t->thrown && t->thrown->ball == battle::kPokeBall);
		if (!t)
			break;
	}
	PT_CHECK(!poke.battle && poke.last == wild::Outcome::Caught && poke.bag[2][0].count == 30 - thrown);
	Lcg field = s.field;  // two draws a throw, one more each time the Pokémon broke free
	for (int i = 0; i < 2 * thrown + (thrown - 1); ++i)
		field.next();
	PT_CHECK(poke.field == field);

	wild::State master = s;
	const Battler foe = s.battle->battlers[1];
	auto t = wild::choose(master, w, {.kind = wild::Choice::Kind::Item, .item = battle::kMasterBall});
	PT_CHECK(t && t->thrown && t->thrown->caught && !master.battle && master.last == wild::Outcome::Caught);
	PT_CHECK(master.bag[2].size() == 1 && master.party.size() == 2 && master.participants == 0);
	PT_CHECK(master.caught.size() == 1 && master.caught[0].ball == battle::kMasterBall &&
	         master.caught[0].personality == foe.personality && master.caught[0].terrain == 2 &&
	         master.caught[0].level == foe.level && master.caught[0].place == s.battlePlace);
	const auto bit = [&](const wild::DexBits &bits) { return bits[(foe.species - 1u) / 8] >> ((foe.species - 1u) % 8) & 1; };
	PT_CHECK(bit(master.dexCaught) == 1 && bit(master.dexSeen) == 1 && bit(s.dexCaught) == 0 && bit(s.dexSeen) == 1);
	PT_CHECK(bit(before.dexSeen) == 1);  // seen as the battle began, caught or not
	wild::State healBall = s;  // a Heal Ball's catch comes with full HP and no status
	healBall.bag[2] = {{battle::kHealBall, 1}};
	healBall.battle->battlers[1].hp = 1;
	healBall.battle->battlers[1].status = 3;
	w.battle.species[healBall.battle->battlers[1].species].catchRate = 255;
	auto healed = wild::choose(healBall, w, {.kind = wild::Choice::Kind::Item, .item = battle::kHealBall});
	PT_CHECK(healed && healed->thrown && healed->thrown->caught && healBall.party.size() == 2);
	PT_CHECK(healBall.party[1].hp == healBall.party[1].maxHp && healBall.party[1].status == 0);

	const Battler &got = master.party[1];
	PT_CHECK(got.species == foe.species && got.hp == foe.hp && got.pp == foe.pp && got.trainerId == 0xC8CE7175);
	PT_CHECK(got.experience == w.battle.growth[0][foe.level] && got.level == foe.level);
	auto reloaded = wild::load(wild::save(master));
	PT_CHECK(reloaded && *reloaded == master);

	// A full party sends the catch to the first empty slot from the current box on (saves.md, Boxes).
	wild::State full = s;
	full.party.assign(6, member(200, 60));
	full.boxes.current = 3;
	full.boxes.slots[90] = sim::boxes::Saved{0};
	full.boxes.slots[91] = sim::boxes::Saved{1};
	full.boxes.slots[93] = sim::boxes::Saved{2};
	PT_CHECK(wild::choose(full, w, {.kind = wild::Choice::Kind::Item, .item = battle::kMasterBall}));
	PT_CHECK(full.party.size() == 6 && full.boxes.current == 3 &&
	         std::holds_alternative<battle::Battler>(full.boxes.slots[92]) &&
	         std::get<battle::Battler>(full.boxes.slots[92]) == got);
	reloaded = wild::load(wild::save(full));
	PT_CHECK(reloaded && *reloaded == full);
	// From the last box, full, it wraps to the first, which becomes the current box.
	wild::State wraps = s;
	wraps.party.assign(6, member(200, 60));
	wraps.boxes.current = 17;
	for (std::uint16_t i = 17 * 30; i < sim::boxes::kSlotCount; ++i) {
		wraps.boxes.slots[i] = sim::boxes::Saved{i};
	}
	PT_CHECK(wild::choose(wraps, w, {.kind = wild::Choice::Kind::Item, .item = battle::kMasterBall}));
	PT_CHECK(wraps.boxes.current == 0 && std::holds_alternative<battle::Battler>(wraps.boxes.slots[0]));
	// No room anywhere: the ball is refused.
	wild::State noRoom = s;
	noRoom.party.assign(6, member(200, 60));
	for (std::uint16_t i = 0; i < sim::boxes::kSlotCount; ++i) {
		noRoom.boxes.slots[i] = sim::boxes::Saved{i};
	}
	const wild::State noRoomBefore = noRoom;
	PT_CHECK(!wild::usable(noRoom, w, battle::kMasterBall));
	PT_CHECK(!wild::choose(noRoom, w, {.kind = wild::Choice::Kind::Item, .item = battle::kMasterBall}) &&
	         noRoom == noRoomBefore);

	wild::State trainer = s;
	trainer.battle->kind = battle::Kind::Trainer;
	PT_CHECK(!wild::usable(trainer, w, battle::kPokeBall));
}

// The bag's medicine (battle.md, Healing items): usable's member checks, what each part of an item does to the fighter
// and to another member, one item taken each time, and nothing taken when it has no effect.
void healingItems() {
	constexpr std::uint16_t kPotion = 17, kAntidote = 18, kFullRestore = 23, kMaxPotion = 24, kRevive = 28,
							kRoot = 35, kEther = 38, kElixir = 40, kGuardSpec = 55, kDireHit = 56, kXAttack = 57,
							kPpUp = 51;
	constexpr std::size_t kCures = 0, kRaises = 1, kFocus = 4, kKinds = 5, kFriendship = 6, kHp = 13, kPp = 14;
	wild::World w = world();
	w.itemPockets.assign(60, 1);
	w.items.resize(60);
	const auto item = [&](std::uint16_t id, std::initializer_list<std::pair<std::size_t, std::uint8_t>> bytes) {
		w.items[id].partyUse = 1;
		for (const auto &[at, value] : bytes)
			w.items[id].partyParameters[at] = value;
	};
	item(kPotion, {{kKinds, 4}, {kHp, 20}});
	item(kAntidote, {{kCures, 2}});
	item(kFullRestore, {{kCures, 0x3F}, {kKinds, 4}, {kHp, 255}});
	item(kMaxPotion, {{kKinds, 4}, {kHp, 255}});
	item(kRevive, {{kRaises, 1}, {kKinds, 4}, {kHp, 254}});
	item(kRoot, {{kKinds, 4}, {kFriendship, 0x0E}, {kHp, 200}, {15, 0xF6}, {16, 0xF6}, {17, 0xF1}});
	item(kEther, {{kKinds, 1}, {kPp, 10}});
	item(kElixir, {{kKinds, 2}, {kPp, 10}});
	item(kGuardSpec, {{kCures, 0x80}});
	item(kDireHit, {{kFocus, 0x10}});
	item(kXAttack, {{kRaises, 0x10}});
	item(kPpUp, {{kKinds, 0x10}});

	wild::State s = walker(seedWhere(true));
	s.party.push_back(member(5, 30));
	s.party[1].hp = 4;
	for (std::uint16_t id = kPotion; id < 60; ++id)
		if (w.items[id].partyUse != 0)
			s.bag[1].push_back({id, 2});
	PT_CHECK(wild::arrive(s, w, 0, grass, {12}));
	if (!s.battle)
		return;
	const auto use = [&](wild::State &on, std::uint16_t id, std::uint8_t who, std::uint8_t slot = 0) {
		return wild::choose(on, w, {.kind = wild::Choice::Kind::Item, .slot = slot, .member = who, .item = id});
	};
	const auto refused = [&](const wild::State &from, std::uint16_t id, std::uint8_t who, std::uint8_t slot = 0) {
		wild::State on = from;
		return !use(on, id, who, slot) && on == from;
	};
	PT_CHECK(!wild::usable(s, w, kPotion, 0));  // the fighter is at full HP
	PT_CHECK(wild::usable(s, w, kPotion, 1) && wild::usable(s, w, kPotion) && !wild::usable(s, w, kPotion, 2));
	PT_CHECK(!wild::usable(s, w, 26, 1) && !wild::usable(s, w, kPpUp, 1));  // none in the bag; not played
	PT_CHECK(refused(s, kPotion, 0) && refused(s, kAntidote, 1) && refused(s, kRevive, 1) && refused(s, kXAttack, 1));

	wild::State other = s;
	auto t = use(other, kPotion, 1);
	PT_CHECK(t && t->healed == 20 && other.party[1].hp == 24 && other.bag[1][0].count == 1 && other.battle);
	PT_CHECK(t && t->actions.size() == 1 && t->actions[0].battler == 1);

	const auto left = [](const auto &turn) { return turn->actions.empty() ? 0 : turn->actions[0].damage; };
	wild::State fighter = s;
	fighter.battle->battlers[0].hp = 10;
	t = use(fighter, kMaxPotion, 0);
	PT_CHECK(t && t->healed == 50 && fighter.battle && fighter.battle->battlers[0].hp == 60 - left(t));

	// A cure is in both copies; a Full Restore cures one at full HP, and confusion only while out.
	wild::State ill = s;
	ill.party[1].status = battle::kPoisoned;
	t = use(ill, kAntidote, 1);
	PT_CHECK(t && t->healed == 0 && ill.party[1].status == 0 && ill.party[1].hp == 4);
	ill.battle->battlers[0].status = ill.party[0].status = battle::kPoisoned;
	t = use(ill, kFullRestore, 0);
	PT_CHECK(t && ill.battle && ill.battle->battlers[0].status == 0 && ill.party[0].status == 0);

	wild::State fallen = s;
	fallen.party[1].hp = 0;
	PT_CHECK(refused(fallen, kPotion, 1));
	t = use(fallen, kRevive, 1);
	PT_CHECK(t && fallen.party[1].hp == fallen.party[1].maxHp / 2);

	wild::State bitter = s;
	bitter.party[1].friendship = 100;
	PT_CHECK(use(bitter, kRoot, 1) && bitter.party[1].friendship == 90);

	// PP: an Ether for the move named, an Elixir for all, up to the move's own.
	wild::State tired = s;
	const std::uint8_t most = w.battle.moves[s.party[0].moves[0]].pp;
	tired.party[0].pp[0] = tired.battle->battlers[0].pp[0] = 1;
	PT_CHECK(refused(tired, kEther, 0, 3));
	t = use(tired, kEther, 0);
	PT_CHECK(t && tired.battle && tired.battle->battlers[0].pp[0] == std::min<int>(most, 11));
	tired.party[1].pp[0] = 0;
	PT_CHECK(use(tired, kElixir, 1) && tired.party[1].pp[0] == std::min<int>(w.battle.moves[s.party[1].moves[0]].pp, 10));

	// The battle pocket's are for the fighter; a second Guard Spec. or Dire Hit does nothing.
	wild::State ready = s;
	t = use(ready, kXAttack, 0);
	PT_CHECK(t && ready.battle && ready.battle->battlers[0].stages[battle::Attack] == battle::kNeutralStage + 1);
	PT_CHECK(use(ready, kDireHit, 0) && ready.battle && (ready.battle->battlers[0].condition & battle::kFocused) != 0);
	PT_CHECK(refused(ready, kDireHit, 0));
	PT_CHECK(use(ready, kGuardSpec, 0) && ready.battle && ready.battle->mist[0] > 0 && refused(ready, kGuardSpec, 0));
}

// With PT_ROM: which move effects the early game uses (battle.md, Move effects), ranked. A Pokémon counts once per
// effect among its moves: each grass slot of level 15 or less as a wild Pokémon of that level, its last four moves,
// and each Pokémon of a trainer whose Pokémon are all level 22 or less, as battle::trainerParty builds it.
void moveSurvey() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		return;
	}
	auto image = rom::Image::load(path);
	auto w = image ? wild::readWorld(*image) : rom::Result<wild::World>(std::unexpected(image.error()));
	PT_CHECK(w.has_value());
	if (!w) {
		return;
	}
	const battle::Data &d = w->battle;
	std::map<std::uint16_t, std::pair<int, std::uint16_t>> wildUse, trainerUse;  // effect: count, a move
	const auto count = [&](auto &use, const std::array<std::uint16_t, 4> &moves) {
		std::set<std::uint16_t> seen;
		for (const std::uint16_t m : moves) {
			if (m != 0 && m < d.moves.size() && seen.insert(d.moves[m].effect).second) {
				auto &[n, move] = use[d.moves[m].effect];
				++n;
				move = move == 0 ? m : move;
			}
		}
	};
	int wildCount = 0, trainerCount = 0;
	for (const auto &r : w->records) {
		for (const formats::GrassSlot &g : r ? r->grass : std::array<formats::GrassSlot, 12>{}) {
			if (r->grassRate == 0 || g.level > 15 || g.species == 0 || g.species >= d.learnsets.size()) {
				continue;
			}
			std::vector<std::uint16_t> known;
			for (const formats::LearnedMove &l : d.learnsets[g.species]) {
				if (l.level <= g.level && std::find(known.begin(), known.end(), l.move) == known.end()) {
					known.push_back(l.move);
				}
			}
			std::array<std::uint16_t, 4> last{};
			for (std::size_t i = 0; i < 4 && i < known.size(); ++i) {
				last[i] = known[known.size() - std::min<std::size_t>(known.size(), 4) + i];
			}
			count(wildUse, last);
			++wildCount;
		}
	}
	for (std::size_t t = 1; t < d.trainers.size(); ++t) {
		auto party = battle::trainerParty(static_cast<std::uint16_t>(t), d);
		if (!party || party->empty() ||
		    std::ranges::any_of(*party, [](const battle::Battler &b) { return b.level > 22; })) {
			continue;
		}
		for (const battle::Battler &b : *party) {
			count(trainerUse, b.moves);
			++trainerCount;
		}
	}
	std::vector<std::tuple<int, std::uint16_t, int, int, std::uint16_t>> ranked;  // total, effect, wild, trainers, move
	std::set<std::uint16_t> effects;
	for (const auto &[e, v] : wildUse) {
		effects.insert(e);
	}
	for (const auto &[e, v] : trainerUse) {
		effects.insert(e);
	}
	for (const std::uint16_t e : effects) {
		const int a = wildUse.contains(e) ? wildUse[e].first : 0, b = trainerUse.contains(e) ? trainerUse[e].first : 0;
		ranked.emplace_back(a + b, e, a, b, a ? wildUse[e].second : trainerUse[e].second);
	}
	std::ranges::sort(ranked, std::greater{});
	std::printf("wild_test: move effects of %d early wild and %d early trainers' Pokémon\n", wildCount, trainerCount);
	for (const auto &[total, e, a, b, m] : ranked) {
		std::printf("wild_test:   effect %3u: %4d (wild %4d, trainers %3d), e.g. move %u\n", e, total, a, b, m);
	}
	int damage = 0, stat = 0, confusing = 0, statusMoves = 0, fixed = 0, multi = 0, bides = 0, chants = 0;  // battle.md, Move coverage
	int marks = 0, foreseen = 0, imprisons = 0, rises = 0;
	int records = 0;
	for (std::size_t m = 1; m < d.moves.size(); ++m) {
		records += d.moves[m].pp > 0;
		damage += battle::damaging(d.moves[m]);
		stat += battle::statChange(d.moves[m]).has_value();
		confusing += d.moves[m].effect == battle::Effect::Confuse;
		statusMoves += d.moves[m].effect == battle::Effect::PutToSleep || d.moves[m].effect == battle::Effect::Paralyse ||
		               d.moves[m].effect == battle::Effect::Poison || d.moves[m].effect == battle::Effect::Toxic;
		fixed += d.moves[m].effect == battle::Effect::LevelDamage || d.moves[m].effect == battle::Effect::SonicBoom;
		multi += d.moves[m].effect == battle::Effect::MultiHit && d.moves[m].kind < 2;
		bides += d.moves[m].effect == battle::Effect::Bide;
		chants += d.moves[m].effect == battle::Effect::LuckyChant || d.moves[m].effect == battle::Effect::LockOn ||
		          d.moves[m].effect == battle::Effect::Teleport || d.moves[m].effect == battle::Effect::FocusEnergy ||
		          d.moves[m].effect == battle::Effect::MudSport || d.moves[m].effect == battle::Effect::AquaRing ||
		          d.moves[m].effect == battle::Effect::FollowMe;
		marks += d.moves[m].effect == battle::Effect::Foresight || d.moves[m].effect == battle::Effect::MeanLook ||
		         d.moves[m].effect == battle::Effect::Haze;
		foreseen += d.moves[m].effect == battle::Effect::FutureSight;
		imprisons += d.moves[m].effect == battle::Effect::Imprison;
		rises += d.moves[m].effect == battle::Effect::MagnetRise;
	}
	std::printf("wild_test: single battles play %d of %d move records: %d damaging, %d stat-stage, %d confusing, %d "
	            "putting to sleep, paralysing or poisoning, %d of fixed damage, %d multi-hit, %d Bide, %d Lucky Chant, Lock-On, "
	            "Teleport, Focus Energy, Mud Sport, Aqua Ring or Follow Me, %d Foresight, Mean Look or Haze, %d Future Sight, %d Imprison, %d Magnet Rise\n",
	            damage + stat + confusing + statusMoves + fixed + multi + bides + chants + marks + foreseen + imprisons + rises, records, damage,
	            stat, confusing, statusMoves, fixed, multi, bides, chants, marks, foreseen, imprisons, rises);
	PT_CHECK(wildCount > 0 && trainerCount > 0);
}

// With PT_ROM: the pockets of a few items whose bag tab is known from play (items.md, Bag pocket).
void itemPockets() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		return;
	}
	auto image = rom::Image::load(path);
	auto w = image ? wild::readWorld(*image) : rom::Result<wild::World>(std::unexpected(image.error()));
	PT_CHECK(w.has_value());
	if (!w) {
		std::fprintf(stderr, "wild_test: %s\n", w.error().message.c_str());
		return;
	}
	PT_CHECK(w->itemPockets.size() == 468 && w->items.size() == 468);
	PT_CHECK(w->items[17].price == 300 && w->items[4].price == 200);  // Potion, Poké Ball
	// Route 201: place 16, background 0; the terrain table as the harness read it (saves.md).
	PT_CHECK(w->zonePlaces.size() > 342 && w->zonePlaces[342] == 16 && w->zoneBackgrounds[342] == 0);
	PT_CHECK((std::array<std::uint8_t, 6>{w->backgroundTerrains[0], w->backgroundTerrains[1], w->backgroundTerrains[2],
	                                      w->backgroundTerrains[3], w->backgroundTerrains[4], w->backgroundTerrains[5]} ==
	          std::array<std::uint8_t, 6>{0, 7, 9, 2, 4, 6}));
	const std::pair<std::uint16_t, std::uint8_t> known[] = {{17, 1}, {4, 2}};  // Potion: Medicine, Poké Ball: Poké Balls
	for (const auto &[item, pocket] : known) {
		PT_CHECK(w->itemPockets.size() > item && w->itemPockets[item] == pocket);
	}
	// TM01, TM02, HM01 and HM08 (items 328, 329, 420, 427): items.md, TMs' moves.
	const auto &m = w->machineMoves;
	PT_CHECK(m[0] == 264 && m[1] == 337 && m[92] == 15 && m[99] == 431);
}
