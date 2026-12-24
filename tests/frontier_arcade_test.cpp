// The Battle Arcade's commands and rules (docs/re/frontier-arcade.md) on synthetic sets and records built here.

#include <algorithm>
#include <vector>

#include "frontier/arcade.h"
#include "frontier/arcade_board.h"
#include "frontier/commands.h"
#include "frontier/facility.h"
#include "rom_fixture.h"

using namespace pt;
using formats::frontier::FacilitySet;
using formats::frontier::FacilityTrainer;

namespace {

constexpr std::uint32_t kSeed = 0x12345678u;
// The trainers the game drew for kSeed in a Castle's new set (tools/harness/frontier_castle_set.py): the Arcade draws
// them alike.
constexpr std::array<std::uint16_t, frontier::kArcadeTrainers> kTrainers{58, 69, 52, 21, 59, 60, 114,
																		 27, 65, 56, 71, 49, 95, 116};
constexpr std::uint8_t kSingle = 0;
constexpr std::uint8_t kBestId = 0x5E, kStreakId = 0x5F;
constexpr std::uint16_t kDahliaSilver = 311;
// 5 N V: a wait, so the scene and its work block are still there after the frame.
constexpr std::uint16_t kWait = 5, kWaitFrames = 100, kWaitVariable = 0x8008;
constexpr std::uint16_t kUnused = 0x800A;  // a case's variable that it does not write

// 320 trainers, each with sets 1-40; set n of species n % 10 + 1, item n % 7 + 1 and nature n % 25.
struct Crowded {
	std::vector<FacilitySet> sets;
	std::vector<FacilityTrainer> trainers;
	Crowded() : sets(41) {
		for (std::uint16_t n = 1; n < sets.size(); ++n) {
			sets[n] = {static_cast<std::uint16_t>(n % 10 + 1), 0, {n, 0, 0, 0}, 0x03,
					   static_cast<std::uint8_t>(n % 25), static_cast<std::uint16_t>(n % 7 + 1)};
		}
		FacilityTrainer t{1, {}};
		for (std::uint16_t n = 1; n <= 40; ++n) {
			t.sets.push_back(n);
		}
		trainers.assign(320, t);
	}
};
const Crowded &crowded() {
	static const Crowded kCrowded;
	return kCrowded;
}

// Four members: one with an item, a full one, an egg and a poisoned one.
std::vector<script::FacilityMember> partyOf() {
	constexpr std::uint32_t kPoison = 0x08;
	return {{.species = 1, .level = 50, .hp = 40, .maxHp = 100, .moves = {33, 45, 0, 0}, .pp = {30, 35, 0, 0},
			 .maxPp = {35, 40, 0, 0}, .item = 234},
			{.species = 4, .level = 50, .hp = 90, .maxHp = 90, .moves = {10, 0, 0, 0}, .pp = {35, 0, 0, 0},
			 .maxPp = {35, 0, 0, 0}},
			{.species = 7, .egg = true},
			{.species = 25, .level = 50, .hp = 70, .maxHp = 80, .moves = {84, 0, 0, 0}, .pp = {30, 0, 0, 0},
			 .maxPp = {30, 0, 0, 0}, .status = kPoison}};
}

const std::vector<std::uint32_t> &caps() {
	static const std::vector<std::uint32_t> kCaps(script::kRecordCount, 9999);
	return kCaps;
}

// Every species is plain, but for species 1, of type 3 (poison) and with ability 15 (Insomnia).
constexpr auto kTypes = [] {
	std::array<std::array<std::uint8_t, 2>, 30> t{};
	t[1] = {3, 3};
	return t;
}();
constexpr auto kAbilities = [] {
	std::array<std::array<std::uint8_t, 2>, 30> a{};
	a[1] = {15, 0};
	return a;
}();

// Every panel at any time but class 2's, which only come from the second set on; each class is as likely as the next.
const frontier::ArcadeTables &tables() {
	static const frontier::ArcadeTables kTables = [] {
		frontier::ArcadeTables t;
		t.setBits.fill(0x7F);
		std::fill(t.setBits.begin() + 18, t.setBits.begin() + 27, std::uint8_t{0x7E});
		t.battleBits.fill(0x3F);
		t.weights.fill({25, 25, 25, 25});
		t.scores = {20, 15, 10, 5};
		t.stepFrames = {20, 16, 8, 4, 3, 2, 1, 0};
		t.berries.fill({149, 150});
		t.items.fill({213, 214, 215});
		return t;
	}();
	return kTables;
}

script::Input inputWith(std::uint8_t arcadeBits, std::uint16_t streak = 14) {
	script::Input input;
	input.facilityParty = partyOf();
	input.towerSets = script::Input::FacilitySets{crowded().trainers, crowded().sets};
	input.fieldSeed = kSeed;
	input.arcadeBits = arcadeBits;
	input.recordCaps = caps();
	input.speciesTypes = kTypes;
	input.speciesAbilities = kAbilities;
	input.arcadeTables = &tables();
	input.frontierRecords = std::array<std::uint16_t, script::kFrontierRecordCount>{};
	(*input.frontierRecords)[kStreakId] = streak;
	(*input.frontierRecords)[kBestId] = 20;
	return input;
}

test::Blob file(std::initializer_list<std::uint16_t> words) {
	test::Blob b;
	test::append32(b, 4);
	test::append16(b, 0xFD13);
	test::append16(b, 0);
	for (const std::uint16_t v : words) {
		test::append16(b, v);
	}
	test::append16(b, frontier::command::kEnd);
	return b;
}

// 191 C A B V: the case is one byte.
void appendCase(test::Blob &f, std::uint8_t which, std::uint16_t a, std::uint16_t into) {
	test::append16(f, 191);
	f.push_back(which);
	test::append16(f, a);
	test::append16(f, 0);
	test::append16(f, into);
}

bool step(script::ScriptState &s, const test::Blob &f, const script::Input &input) {
	return frontier::stepScene(s, frontier::Commands::engine(), f, frontier::kCommandsPerFrame, &input).has_value();
}

std::optional<script::ScriptState> ran(const test::Blob &f, const script::Input &input) {
	script::ScriptState field;
	field.frontier = frontier::State{};
	if (auto stepped = frontier::stepScene(field, frontier::Commands::engine(), f, frontier::kCommandsPerFrame, &input);
		!stepped) {
		std::printf("frontier_arcade_test: refused: %s\n", stepped.error().message.c_str());
		return std::nullopt;
	}
	return field;
}

// 184 and 185 in a new challenge: with the save's bit clear the streak is 0; with it set the streak is kept and the
// sets cleared are the streak / 7, which picks the board's speed and, at 2 sets, Dahlia for the seventh battle. The
// copies hold nothing and the items they held are noted.
void newChallenge() {
	const test::Blob made = file({184, 0, kSingle, 0, 1, 3, 0x8008, 185, 0, kWait, kWaitFrames, kWaitVariable});
	auto fresh = ran(made, inputWith(0));
	PT_CHECK(fresh && fresh->frontier && fresh->frontier->arcade);
	if (fresh && fresh->frontier && fresh->frontier->arcade) {
		const frontier::ArcadeWork &w = *fresh->frontier->arcade;
		PT_CHECK(w.streak == 0 && w.setsCleared == 0 && w.speed == 3 && w.panel == frontier::kNoPanel &&
				 w.slots == (std::array<std::uint8_t, 3>{0, 1, 3}));
		const auto party = partyOf();
		PT_CHECK(w.party[0].item == 0 && w.party[0].hp == 40 && w.party[1] == party[1] && w.party[2] == party[3] &&
				 w.heldBefore == (std::array<std::uint16_t, 3>{234, 0, 0}));
		PT_CHECK(w.trainers == kTrainers);
		const auto &sets = crowded().sets;
		for (std::size_t k = 0; k < frontier::kArcadeTeam; ++k) {
			const FacilitySet &s = sets[w.foes[k]];
			PT_CHECK(w.foeMons[k].species == s.species && w.foeMons[k].ivs == 3 &&
					 w.foeMons[k].personality % 25 == s.nature);
			for (std::size_t j = 0; j < k; ++j) {
				PT_CHECK(sets[w.foes[j]].species != s.species && sets[w.foes[j]].item != s.item);
			}
		}
		auto reloaded = script::load(script::save(*fresh));
		PT_CHECK(reloaded && *reloaded == *fresh);
	}
	struct Kept {
		std::uint16_t streak, sets;
		std::uint8_t speed;
	};
	for (const Kept k : {Kept{14, 2, 3}, Kept{28, 4, 4}, Kept{50, 7, 5}}) {
		auto kept = ran(made, inputWith(1, k.streak));
		PT_CHECK(kept && kept->frontier && kept->frontier->arcade);
		if (kept && kept->frontier && kept->frontier->arcade) {
			const frontier::ArcadeWork &w = *kept->frontier->arcade;
			PT_CHECK(w.streak == k.streak && w.setsCleared == k.sets && w.speed == k.speed);
			PT_CHECK(k.sets != 2 || w.trainers[6] == kDahliaSilver);
		}
	}
	for (const test::Blob &bad : {file({185, 0}), file({184, 1, 0, 0, 1, 3, 0x8008, 188}),
								  file({184, 0, 2, 0, 1, 3, 0x8008}), file({184, 0, 0, 0, 1, 2, 0x8008}),
								  file({184, 0, 0, 0, 1, 4, 0x8008}), file({184, 0, 1, 0, 1, 3, 0x8008, 188}),
								  file({184, 0, 0, 0, 1, 3, 0x8008, 187}), file({184, 0, 0, 0, 1, 3, 0x8008, 197}),
								  file({184, 0, 0, 0, 1, 3, 0x8008, 198, 2, 0, 1})}) {
		PT_CHECK(!ran(bad, inputWith(0)));
	}
}

// 191's cases after a new challenge with the streak kept at 20: the streak raised and given, the battle raised,
// Dahlia's next battle (21), the notice once, the set cleared (22) storing the streak, the best and the save's
// bit, and the set's battle points; then 121's word, 73's record, 57's heal and 86's stop.
void cases() {
	test::Blob f = file({184, 0, kSingle, 0, 1, 3, 0x8008, 185, 0, 73, 0x43, 3, 57, 86, 1500, 121});
	f.resize(f.size() - 2);  // the end
	f.push_back(2);  // 121's slot is one byte
	test::append16(f, 221);
	appendCase(f, 48, 0, 0x8000);
	appendCase(f, 5, 0, kUnused);
	appendCase(f, 4, 0, 0x8001);
	appendCase(f, 14, 0, 0x8002);
	appendCase(f, 51, 0, 0x8003);
	appendCase(f, 51, 0, 0x8004);
	appendCase(f, 22, 0, kUnused);
	appendCase(f, 45, 0, 0x8005);
	appendCase(f, 16, 0, 0x8006);
	appendCase(f, 15, 0, 0x8007);
	for (const std::uint16_t h : {kWait, kWaitFrames, kWaitVariable, frontier::command::kEnd}) {
		test::append16(f, h);
	}
	auto s = ran(f, inputWith(1, 20));
	PT_CHECK(s && s->frontier && s->frontier->arcade && !s->frontier->contexts.empty());
	if (!s || !s->frontier || !s->frontier->arcade || s->frontier->contexts.empty()) {
		return;
	}
	const auto &l = s->frontier->contexts[0].locals;
	const frontier::ArcadeWork &w = *s->frontier->arcade;
	PT_CHECK(l[0] == 1 && l[1] == 21 && l[2] == 1 && l[3] == 0 && l[4] == 1 && l[5] == 20 &&
			 l[6] == frontier::kNoPanel && l[7] == 0);
	PT_CHECK(w.setWon && w.setsCleared == 3 && w.battle == 0 && s->frontierClears.values[kStreakId] == 21 &&
			 s->frontierClears.values[kBestId] == 21 && (s->frontierClears.arcadeSet & 1) != 0 &&
			 (s->frontierClears.arcade & 1) == 0);
	PT_CHECK(s->frontier->words[2] == (frontier::Word{frontier::WordKind::ItemName, 221, 0, 0}));
	PT_CHECK(s->records[0x43] == 3 && s->heal && s->soundsStopped == std::vector<std::uint16_t>{1500});
	auto reloaded = script::load(script::save(*s));
	PT_CHECK(reloaded && *reloaded == *s);
}

// A loss (191 21) after a set cleared in the same challenge: the streak stored and the save's bit cleared; the best
// is not lowered.
void lost() {
	test::Blob f = file({184, 0, kSingle, 0, 1, 3, 0x8008, 185, 0});
	f.resize(f.size() - 2);
	appendCase(f, 5, 0, kUnused);
	appendCase(f, 21, 0, kUnused);
	test::append16(f, frontier::command::kEnd);
	auto s = ran(f, inputWith(0));
	PT_CHECK(s && s->frontierClears.values[kStreakId] == 1 && !s->frontierClears.values[kBestId] &&
			 (s->frontierClears.arcade & 1) != 0 && (s->frontierClears.arcadeSet & 1) == 0);
	std::uint32_t seed = kSeed;
	frontier::ArcadeWork w{.mode = kSingle, .streak = 49};
	PT_CHECK(frontier::arcadeSetPoints(w) == 20);
	w.streak = 56;
	w.setsCleared = 8;
	PT_CHECK(frontier::arcadeSetPoints(w) == 6);
	w.battle = 7;
	const script::Input input = inputWith(0);
	PT_CHECK(!frontier::nextArcadeFoe(w, seed, *input.towerSets));
}

// The board: 34 draws, the first kept and the second the start cell; no class-2 panel in the first set, where panel 27
// stands for them; the cursor waits for the opening, then goes on a cell every 4 frames at speed 3; it stops by a touch
// or by itself, with the panel under it.
void board() {
	constexpr int kDraws = 34, kOpening = 82, kTimer = 900;
	frontier::ArcadeWork w;
	w.speed = 3;
	w.random = true;
	w.condition = 2;
	w.noEffect = true;
	std::uint32_t seed = kSeed, want = kSeed;
	const std::uint16_t first = frontier::fieldDraw(want);
	const std::uint8_t start = frontier::fieldDraw(want) % frontier::kBoardCells;
	for (int k = 2; k < kDraws; ++k) {
		(void)frontier::fieldDraw(want);
	}
	frontier::ArcadeBoard b = frontier::openBoard(w, seed, tables());
	PT_CHECK(seed == want && w.boardDraw == first && b.cursor == start && b.random && !w.random && w.condition == 0 &&
			 !w.noEffect);
	PT_CHECK(std::ranges::none_of(b.cells, [](std::uint8_t p) { return p >= 18 && p < 27; }) &&
			 std::ranges::contains(b.cells, 27));
	b.random = false;
	const frontier::ArcadeBoard opened = b;
	for (int k = 0; k < kOpening; ++k) {
		PT_CHECK(!frontier::stepBoard(b, w, true, seed));
	}
	PT_CHECK(b.cursor == start && !frontier::stepBoard(b, w, false, seed) && !frontier::stepBoard(b, w, false, seed) &&
			 !frontier::stepBoard(b, w, false, seed) && b.cursor == start);
	PT_CHECK(frontier::stepBoard(b, w, true, seed) && b.cursor == (start + 1) % frontier::kBoardCells &&
			 w.panel == b.cells[b.cursor] && seed == want);
	b = opened;
	b.random = true;
	int frames = 1;
	while (!frontier::stepBoard(b, w, false, seed) && frames < 2 * kTimer) {
		++frames;
	}
	for (int k = 0; k < kTimer / 4; ++k) {
		(void)frontier::fieldDraw(want);
	}
	PT_CHECK(frames == kOpening + kTimer && seed == want);
}

// 197 for each kind of panel, on a foe whose first member is immune to poison and to sleep.
void panels() {
	const script::Input input = inputWith(0);
	frontier::ArcadeWork clean{.speed = 7};
	const auto party = partyOf();
	clean.party = {party[0], party[1], party[1]};
	clean.party[0].status = 0;
	for (std::size_t k = 0; k < frontier::kArcadeTeam; ++k) {
		clean.foeMons[k].species = static_cast<std::uint16_t>(k + 1);
	}
	const auto with = [&](std::uint8_t panel, std::uint16_t draw) {
		frontier::ArcadeWork w = clean;
		w.panel = panel;
		w.boardDraw = draw;
		std::uint32_t seed = kSeed;
		PT_CHECK(frontier::applyPanel(w, seed, tables(), input).has_value());
		return std::pair{w, seed};
	};
	using Statuses = std::array<std::uint32_t, 3>;
	PT_CHECK(with(0, 0).first.foeSide.cut && with(8, 0).first.foeSide.raised);
	PT_CHECK(with(1, 0).first.foeSide.status == (Statuses{0, 8, 8}));
	PT_CHECK(with(2, 0).first.foeSide.status == (Statuses{0x40, 0x40, 0x40}));
	PT_CHECK(with(3, 0).first.foeSide.status == (Statuses{0x10, 0x10, 0x10}));
	std::uint32_t slept = kSeed;
	const std::uint32_t turns = (frontier::fieldDraw(slept) & 3u) + 2;
	const auto [sleep, after] = with(4, 3);  // the draw picks the first, who is immune: the next one sleeps
	PT_CHECK(sleep.foeSide.status == (Statuses{0, turns, 0}) && after == slept);
	PT_CHECK(with(5, 5).first.foeSide.status == (Statuses{0, 0, 0x20}) && with(5, 5).second == kSeed);
	PT_CHECK(with(6, 3).first.foeSide.items == (std::array<std::uint16_t, 3>{150, 150, 150}));
	const frontier::ArcadeWork held = with(16, 5).first;
	PT_CHECK(held.party[0].item == 215 && held.party[2].item == 215 && held.foeSide.items[0] == 0);
	PT_CHECK(with(9, 0).first.playerCut && with(17, 0).first.playerRaised && with(12, 0).first.party[1].status == 0x10);
	PT_CHECK(with(18, 0).first.condition == 0x3E9 && with(21, 0).first.condition == 5);
	PT_CHECK(with(24, 0).first.speed == 7 && with(25, 0).first.speed == 6 && with(26, 0).first.random);
	std::uint32_t seed = kSeed;
	frontier::ArcadeWork immune = clean;
	immune.panel = 13;
	for (script::FacilityMember &p : immune.party) {
		p.ability = 15;
	}
	PT_CHECK(frontier::applyPanel(immune, seed, tables(), input).has_value() && immune.noEffect && seed == kSeed);
	immune.panel = frontier::kNoPanel;
	PT_CHECK(!frontier::applyPanel(immune, seed, tables(), input));
}

// 187: the held items stay, the rest is healed; the score goes by who fainted, who is ill and the turns. After panel 27
// the player's copies get the items of the side they were on.
void takenBack() {
	frontier::ArcadeWork w;
	w.party = {partyOf()[0], partyOf()[1], partyOf()[3]};
	w.playerRaised = true;
	frontier::FacilityFought fought{.party = {w.party.begin(), w.party.end()}, .foeItems = {7, 8, 9}, .turns = 4};
	fought.party[0].hp = 0;
	fought.party[1].item = 150;
	frontier::takeArcadeBattle(w, fought, true);
	PT_CHECK(w.won && w.score == 4 + 6 + 6 && !w.playerRaised);  // one fainted, one poisoned, turns below 5
	PT_CHECK(w.party[0].hp == 100 && w.party[2].status == 0 && w.party[2].item == 0 && w.party[1].item == 150 &&
			 w.party[0].pp == w.party[0].maxPp);
	w.panel = frontier::kSwapPanel;
	fought.turns = 9;
	frontier::takeArcadeBattle(w, fought, false);
	PT_CHECK(!w.won && w.score == 4 + 6 && w.party[0].item == 7 && w.party[2].item == 9);
}

// The room in the scene: 195 waits until A stops the board, 197 applies its panel and 188 asks for the battle with both
// sides as the panel left them; 187 and 192 take it back.
void room() {
	test::Blob f = file({184, 0, kSingle, 0, 1, 3, 0x8008, 185, 0, 195, 197, 188, 187, 192, 0x8001, kWait, kWaitFrames,
						 kWaitVariable});
	script::Input input = inputWith(0);
	auto s = ran(f, input);
	PT_CHECK(s && s->frontier->arcadeBoard && s->frontier->contexts[0].until == frontier::Until::Board);
	if (!s || !s->frontier->arcadeBoard) {
		return;
	}
	auto reloaded = script::load(script::save(*s));
	PT_CHECK(reloaded && *reloaded == *s);
	input.fieldSeed.reset();
	s->frontier->arcadeBoard->cells.fill(17);
	input.pressed = script::pad::a;
	constexpr int kMost = 200;
	for (int k = 0; k < kMost && !s->frontier->battle; ++k) {
		PT_CHECK(step(*s, f, input));
	}
	PT_CHECK(s->frontier->battle && !s->frontier->arcadeBoard && s->frontier->arcade->panel == 17);
	if (!s->frontier->battle) {
		return;
	}
	const frontier::FacilityBattle asked = *s->frontier->battle;
	PT_CHECK(asked.membersRaised == 3 && asked.members == (std::vector<std::uint8_t>{0, 1, 3}) &&
			 asked.copies.size() == 3 && asked.foeLevels == (std::vector<std::uint8_t>{50, 50, 50}) && !asked.swapped);
	reloaded = script::load(script::save(*s));
	PT_CHECK(reloaded && *reloaded == *s);
	s->frontier->battle.reset();
	s->frontier->fought = {.party = asked.copies, .foeItems = {0, 0, 0}, .turns = 2};
	s->frontier->battleResult = frontier::BattleResult::Won;
	for (int k = 0; k < 3; ++k) {
		PT_CHECK(step(*s, f, input));
	}
	PT_CHECK(s->frontier->arcade->won && s->frontier->arcade->score == 6 + 6 + 10 &&
			 s->frontier->contexts[0].locals[1] == 1);
}

// Rest: 191 10 keeps the challenge, and 184 and 185 with 1 bring it back with the copies' items, but not the panel.
void rests() {
	test::Blob f = file({184, 0, kSingle, 0, 1, 3, 0x8008, 185, 0, 57});
	f.resize(f.size() - 2);
	appendCase(f, 14, 0, 0x8001);
	appendCase(f, 5, 0, kUnused);
	appendCase(f, 10, 0, kUnused);
	for (const std::uint16_t h : {kWait, kWaitFrames, kWaitVariable, frontier::command::kEnd}) {
		test::append16(f, h);
	}
	const script::Input input = inputWith(1, 29);
	auto s = ran(f, input);
	PT_CHECK(s && s->frontier->arcade);
	if (!s || !s->frontier->arcade) {
		return;
	}
	frontier::ArcadeWork kept = *s->frontier->arcade;
	kept.party[1].item = 150;
	kept.random = true;
	frontier::keepArcade(*s, kept);
	const test::Blob back = file({184, 1, 0, 0, 0, 0, 0x8008, 185, 1, kWait, kWaitFrames, kWaitVariable});
	s->frontier = frontier::State{};
	PT_CHECK(step(*s, back, input));
	PT_CHECK(s->frontier->arcade.has_value());
	if (s->frontier->arcade) {
		const frontier::ArcadeWork &w = *s->frontier->arcade;
		PT_CHECK(w.battle == 1 && w.streak == 30 && w.setsCleared == 4 && w.speed == 4 && w.random &&
				 w.slots == kept.slots && w.trainers == kept.trainers && w.foes == kept.foes && w.party[1].item == 150 &&
				 w.party[0].item == 0 && w.heldBefore == kept.heldBefore && w.panel == frontier::kNoPanel);
	}
	s->frontierChallenge[1] = 7;
	s->frontier = frontier::State{};
	PT_CHECK(!step(*s, back, input));
}

}  // namespace

int main() {
	newChallenge();
	cases();
	lost();
	board();
	panels();
	takenBack();
	room();
	rests();
	return test::finish("frontier_arcade_test");
}
