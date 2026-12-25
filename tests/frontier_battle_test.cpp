// A Battle Frontier facility's battle (frontier-scripts.md, The Frontier's battles; frontier-scripts.md, The Battle
// Tower's battle) on synthetic data built here. The sim (sim::wild::beginFacility): the party set aside while its
// copies fight, the foes in turn, no experience, money or Pokédex marks, RUN as a forfeit, a loss as Lost, the party
// back as it was, save and load, and refusals; a draw needs a move that faints both sides, which this world has none
// of, and is not run. The Tower's commands 133-138: the foe's line, the battle 135 asks for and waits on, 136's result,
// 134.

#include <vector>

#include "frontier/commands.h"
#include "rom_fixture.h"
#include "script/state.h"
#include "sim/wild.h"

using namespace pt;
using namespace pt::sim;
using battle::Battler;

namespace {

constexpr std::uint16_t kTackle = 10, kFoeSpecies = 2, kOwnSpecies = 1, kPotion = 17;
constexpr std::uint32_t kAi = 7;

wild::World world() {
	wild::World w;
	battle::Data &d = w.battle;
	d.moves.resize(20);
	d.moves[kTackle].kind = 0;
	d.moves[kTackle].power = 40;
	d.moves[kTackle].accuracy = 100;
	d.moves[kTackle].pp = 30;
	d.types.split = 3;
	d.species.resize(3);
	d.learnsets.resize(3);
	d.species[kOwnSpecies].types = {1, 1};
	d.species[kFoeSpecies].baseStats = {20, 20, 20, 20, 20, 20};
	d.species[kFoeSpecies].experienceYield = 50;
	formats::ExperienceTable table{};
	for (std::size_t l = 2; l <= 100; ++l) {
		table[l] = static_cast<std::uint32_t>(1000 * l);
	}
	d.growth = {table};
	d.lossRates = {2, 4, 6, 9, 12, 16, 20, 25, 30};
	return w;
}

Battler fighter(std::uint16_t species, std::uint16_t attack, std::uint16_t hp, std::uint8_t level) {
	Battler b;
	b.species = species;
	b.level = level;
	b.attack = b.spAttack = attack;
	b.defence = b.spDefence = 40;
	b.speed = 60;
	b.hp = b.maxHp = hp;
	b.moves = {kTackle, 0, 0, 0};
	b.pp = {30, 0, 0, 0};
	return b;
}

wild::State player() {
	wild::State s;
	s.field.state = 1;
	s.party = {fighter(kOwnSpecies, 200, 60, 60), fighter(kOwnSpecies, 150, 50, 30)};
	s.party[0].experience = 60000;
	s.money = 1000;
	return s;
}

wild::FacilityStart start(std::uint16_t attack, std::uint16_t hp, std::uint16_t foeAttack) {
	wild::FacilityStart f;
	f.party = {fighter(kOwnSpecies, attack, hp, 50), fighter(kOwnSpecies, attack, hp, 30)};
	f.foes = std::vector<Battler>(3, fighter(kFoeSpecies, foeAttack, 30, 50));
	f.aiFlags = kAi;
	return f;
}

// Begun: the party set aside, the copies in its place, the foe trainer with no record, items or SHIFT's question.
void begins() {
	const wild::World w = world();
	wild::State s = player();
	s.shift = true;
	const wild::State before = s;
	const wild::FacilityStart f = start(200, 60, 1);
	PT_CHECK(wild::beginFacility(s, w, f));
	PT_CHECK(s.battle && s.keptParty && *s.keptParty == before.party && s.party == f.party);
	PT_CHECK(s.trainer == wild::kFacilityTrainer && s.battle->aiFlags == kAi && s.battle->reserves == 2);
	PT_CHECK(s.battle->trainerItems == (std::array<std::uint16_t, 4>{}) && !s.shift && s.fighting == 0);
	PT_CHECK(s.dexSeen == before.dexSeen);
	auto back = wild::load(wild::save(s));
	PT_CHECK(back && *back == s);
	const wild::State on = s;
	PT_CHECK(!wild::beginFacility(s, w, f) && s == on);  // a battle is on
	PT_CHECK(!wild::choose(s, w, {.kind = wild::Choice::Kind::Item, .item = kPotion}) && s == on);  // no bag
	wild::State none = before;
	wild::FacilityStart empty = f;
	empty.foes.clear();
	PT_CHECK(!wild::beginFacility(none, w, empty) && none == before);
	wild::FacilityStart fainted = f;
	for (Battler &b : fainted.party) {
		b.hp = 0;
	}
	PT_CHECK(!wild::beginFacility(none, w, fainted) && none == before);
	fainted.party[1].hp = 10;  // the first copy fainted: the next able one fights
	PT_CHECK(wild::beginFacility(none, w, fainted) && none.fighting == 1);
}

// Won: the three foes come in turn; no experience, prize or Pokédex mark, and no move asked about, though each level
// brings one and four are known; the party comes back as it was.
void won() {
	wild::World w = world();
	for (std::uint8_t level = 1; level <= 100; ++level) {
		w.battle.learnsets[kOwnSpecies].push_back({level, 5});
	}
	wild::State s = player();
	const wild::State before = s;
	wild::FacilityStart f = start(200, 60, 1);
	for (Battler &b : f.party) {
		b.moves = {kTackle, 1, 2, 3};
	}
	PT_CHECK(wild::beginFacility(s, w, f));
	std::uint8_t seen = 0;
	std::size_t gains = 0;
	for (int i = 0; i < 60 && s.battle; ++i) {
		auto turn = wild::choose(s, w, {});
		PT_CHECK(turn);
		if (turn) {
			gains += turn->gains.size() + (turn->prize ? 1 : 0);
		}
		seen = static_cast<std::uint8_t>(seen | 1u << s.enemyMember);
	}
	PT_CHECK(!s.battle && s.last == wild::Outcome::Won && seen == 7 && gains == 0 && s.learning.empty());
	PT_CHECK(!s.keptParty && s.party == before.party && s.money == before.money && s.dexSeen == before.dexSeen);
	PT_CHECK(s.trainer == 0 && s.participants == 0);
}

// RUN forfeits at once, as a loss; a lost battle costs no money and wakes nobody; the party comes back.
void lost() {
	const wild::World w = world();
	wild::State s = player();
	const wild::State before = s;
	PT_CHECK(wild::beginFacility(s, w, start(200, 60, 1)));
	PT_CHECK(wild::choose(s, w, {.kind = wild::Choice::Kind::Run}));
	PT_CHECK(!s.battle && s.last == wild::Outcome::Lost && !s.keptParty && s.party == before.party);
	PT_CHECK(s.foughtParty.size() == 2);  // the copies, for the Castle to take back
	auto lostBack = wild::load(wild::save(s));
	PT_CHECK(lostBack && *lostBack == s);
	PT_CHECK(s.money == before.money);
	wild::State beaten = player();
	PT_CHECK(wild::beginFacility(beaten, w, start(1, 1, 200)));
	for (int i = 0; i < 20 && beaten.battle; ++i) {
		const wild::Choice next = wild::waiting(beaten) ? wild::Choice{.kind = wild::Choice::Kind::Switch, .member = 1}
		                                                : wild::Choice{};
		PT_CHECK(wild::choose(beaten, w, next));
	}
	PT_CHECK(!beaten.battle && beaten.last == wild::Outcome::Lost && beaten.money == before.money);
	PT_CHECK(beaten.party == before.party && !beaten.keptParty);
	PT_CHECK(beaten.foughtParty.size() == 2 && beaten.foughtParty[0].hp == 0 && beaten.foughtParty[1].hp == 0);
}

// A scene file of words: the header for entry 0 at 8, then the bytes given.
test::Blob scene(std::initializer_list<std::uint8_t> bytes) {
	test::Blob b;
	test::append32(b, 4);
	test::append16(b, 0xFD13);
	test::append16(b, 0);
	b.insert(b.end(), bytes.begin(), bytes.end());
	return b;
}

script::ScriptState towerField(std::uint8_t mode) {
	script::ScriptState field;
	field.frontier = frontier::State{};
	script::TowerWork w;
	w.mode = mode;
	w.partySize = 3;
	w.slots = {1, 0, 2, script::kNoTowerSlot};
	w.foes[0].trainer = 20;
	for (std::size_t k = 0; k < 3; ++k) {
		w.foes[0].team[k].species = static_cast<std::uint16_t>(300 + k);
	}
	field.tower = w;
	return field;
}

// 133 0 shows foe 0's line, bank 614 entry 3 × 20, and yields; 135 asks for the picks in their order against the
// foe's three with AI flags 7 and waits while the battle is on; 136 gives 1 for a win and 0 for a loss; 134 frees
// the work block. 136 with no battle over, 135 outside mode 0, and 137 and 138 are refused.
void towerCommands() {
	const frontier::Commands commands = frontier::Commands::engine();
	// 133 0, 135, 136 0x8008, 134, then 5 100 0x8009: a wait, so the scene is still there after the frame.
	const test::Blob file = scene({133, 0, 0, 135, 0, 136, 0, 0x08, 0x80, 134, 0, 5, 0, 100, 0, 0x09, 0x80, 1, 0});
	for (const auto result : {frontier::BattleResult::Won, frontier::BattleResult::Lost}) {
		script::ScriptState field = towerField(0);
		auto stepped = frontier::stepScene(field, commands, file, frontier::kCommandsPerFrame, nullptr);
		PT_CHECK(stepped && field.frontier && field.frontier->text &&
				 field.frontier->text->entry == 60 && field.frontier->text->bank == 614);
		PT_CHECK(stepped && frontier::stepScene(field, commands, file, frontier::kCommandsPerFrame, nullptr));
		PT_CHECK(field.frontier && field.frontier->battle);
		if (!field.frontier || !field.frontier->battle) {
			return;
		}
		const frontier::FacilityBattle &asked = *field.frontier->battle;
		PT_CHECK((asked.members == std::vector<std::uint8_t>{1, 0, 2}) && asked.foes.size() == 3 &&
				 asked.foes[2].species == 302 && asked.aiFlags == 7);
		auto back = script::load(script::save(field));
		PT_CHECK(back && *back == field);
		PT_CHECK(frontier::stepScene(field, commands, file, frontier::kCommandsPerFrame, nullptr));
		PT_CHECK(field.frontier && field.frontier->battle && field.tower);  // still waiting
		field.frontier->battle.reset();
		field.frontier->battleResult = result;
		PT_CHECK(frontier::stepScene(field, commands, file, frontier::kCommandsPerFrame, nullptr));
		PT_CHECK(!field.tower && field.frontier && field.frontier->shared[0] == static_cast<std::uint16_t>(result));
	}
	script::ScriptState none = towerField(0);
	const test::Blob early = scene({136, 0, 0x08, 0x80, 1, 0});
	PT_CHECK(!frontier::stepScene(none, commands, early, frontier::kCommandsPerFrame, nullptr));
	script::ScriptState doubles = towerField(1);
	PT_CHECK(!frontier::stepScene(doubles, commands, scene({135, 0, 1, 0}), frontier::kCommandsPerFrame, nullptr));
	script::ScriptState link = towerField(0);
	PT_CHECK(!frontier::stepScene(link, commands, scene({138, 0, 0, 0, 0x08, 0x80, 1, 0}),
								  frontier::kCommandsPerFrame, nullptr));
}

}  // namespace

int main() {
	begins();
	won();
	lost();
	towerCommands();
	return test::finish("frontier_battle_test");
}
