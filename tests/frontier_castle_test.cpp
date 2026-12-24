// The Battle Castle's commands and rules (docs/re/frontier-castle.md) on synthetic sets and records built here; and,
// when PT_ROM names the player's ROM, the set tools/harness/frontier_castle_set.py saw the game draw.

#include <algorithm>
#include <cstdlib>

#include "frontier/castle.h"
#include "frontier/castle_screens.h"
#include "frontier/commands.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using formats::frontier::FacilitySet;
using formats::frontier::FacilityTrainer;

namespace {

constexpr std::uint32_t kSeed = 0x12345678u;
// The trainers the game drew for kSeed in a new set (tools/harness/frontier_castle_set.py), as the Factory's.
constexpr std::array<std::uint16_t, frontier::kCastleTrainers> kTrainers{58, 69, 52, 21, 59, 60, 114,
																		 27, 65, 56, 71, 49, 95, 116};
constexpr std::uint8_t kSingle = 0;
constexpr std::uint8_t kPointsId = 0x46 + 2, kUsedId = 0x46 + 3, kStreakId = 0x46 + 1, kBestId = 0x46;
constexpr std::uint8_t kHealRankId = 0x46 + 5, kRentRankId = 0x46 + 6;
// 5 N V: a wait, so the scene and its work block are still there after the frame.
constexpr std::uint16_t kWait = 5, kWaitFrames = 100, kWaitVariable = 0x8008;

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

// Four members: a hurt one with an item and used PP, a full one, an egg and a poisoned one.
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

script::Input inputWith(std::uint8_t castleBits) {
	script::Input input;
	input.facilityParty = partyOf();
	input.towerSets = script::Input::FacilitySets{crowded().trainers, crowded().sets};
	input.fieldSeed = kSeed;
	input.castleBits = castleBits;
	input.frontierRecords = std::array<std::uint16_t, script::kFrontierRecordCount>{};
	(*input.frontierRecords)[kStreakId] = 14;
	(*input.frontierRecords)[kPointsId] = 30;
	(*input.frontierRecords)[kHealRankId] = 3;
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

std::optional<script::ScriptState> ran(const test::Blob &f, const script::Input &input) {
	script::ScriptState field;
	field.frontier = frontier::State{};
	if (auto stepped = frontier::stepScene(field, frontier::Commands::engine(), f, frontier::kCommandsPerFrame, &input);
		!stepped) {
		std::printf("frontier_castle_test: refused: %s\n", stepped.error().message.c_str());
		return std::nullopt;
	}
	return field;
}

// 151 and 152 in a new challenge: with the save's bit clear the streak is 0, the CP 0 + 10 and the ranks 1; with it
// set the streak and CP are kept (CP + 10) and the sets cleared are the streak / 7. The trainers as the game's, the
// foe's three from the trainer's list with no species or item twice.
void newChallenge() {
	const test::Blob made = file({151, 0, kSingle, 0, 1, 3, 0x8008, 152, 0, kWait, kWaitFrames, kWaitVariable});
	auto fresh = ran(made, inputWith(0));
	PT_CHECK(fresh && fresh->frontier && fresh->frontier->castle);
	if (fresh && fresh->frontier && fresh->frontier->castle) {
		const frontier::CastleWork &w = *fresh->frontier->castle;
		const auto &v = fresh->frontierClears.values;
		PT_CHECK(w.streak == 0 && w.setsCleared == 0 && w.pointsBefore == 0 && v[kPointsId] == 10 &&
				 v[kHealRankId] == 1 && w.slots == (std::array<std::uint8_t, 3>{0, 1, 3}));
		const auto party = partyOf();
		PT_CHECK(w.party[0].item == 0 && w.party[0].hp == 40 && w.party[1] == party[1] && w.party[2] == party[3]);
		PT_CHECK(w.ppBefore[0] == party[0].pp && w.ppBefore[2] == party[3].pp);
		PT_CHECK(w.trainers == kTrainers);
		const auto &sets = crowded().sets;
		for (std::size_t k = 0; k < frontier::kCastleTeam; ++k) {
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
	auto kept = ran(made, inputWith(1));
	PT_CHECK(kept && kept->frontier && kept->frontier->castle && kept->frontier->castle->streak == 14 &&
			 kept->frontier->castle->setsCleared == 2 && kept->frontier->castle->pointsBefore == 30 &&
			 kept->frontierClears.values[kPointsId] == 40 && !kept->frontierClears.values[kHealRankId]);
	for (const test::Blob &bad : {file({152, 0}),
								  file({151, 0, 2, 0, 1, 3, 0x8008}),
								  file({151, 0, 0, 0, 1, 2, 0x8008}), file({151, 0, 0, 0, 1, 4, 0x8008}),
								  file({80, 80}), file({81})}) {
		PT_CHECK(!ran(bad, inputWith(0)));
	}
}

// 160's cases after a new challenge: the streak raised and given, the battle raised, the CP spent (167) and read
// (166), the set cleared (22) storing the streak and the best and setting the save's bit, the set's battle points
// and Darach's next battle.
void cases() {
	const auto c = [](std::uint8_t which, std::uint8_t a, std::uint16_t into) {
		return std::array<std::uint16_t, 4>{160, static_cast<std::uint16_t>(which | a << 8), 0, into};
	};
	test::Blob f = file({151, 0, kSingle, 0, 1, 3, 0x8008, 152, 0, 167, kSingle, 25, 166, kSingle, 0x8000});
	f.resize(f.size() - 2);  // the end
	for (const auto &words : {c(5, 0, 0x8001), c(4, 0, 0x8001), c(14, 0, 0x8002), c(22, 0, 0x8003),
							  c(38, 0, 0x8004), c(40, 0, 0x8005), c(43, 0, 0x8006), c(43, 0, 0x8007)}) {
		test::append16(f, words[0]);
		f.push_back(static_cast<std::uint8_t>(words[1] & 0xFF));
		f.push_back(static_cast<std::uint8_t>(words[1] >> 8));
		f.push_back(0);
		test::append16(f, words[3]);
	}
	for (const std::uint16_t h : {kWait, kWaitFrames, kWaitVariable, frontier::command::kEnd}) {
		test::append16(f, h);
	}
	auto s = ran(f, inputWith(0));
	PT_CHECK(s && s->frontier && s->frontier->castle && !s->frontier->contexts.empty());
	if (!s || !s->frontier || !s->frontier->castle || s->frontier->contexts.empty()) {
		return;
	}
	const auto &l = s->frontier->contexts[0].locals;
	const frontier::CastleWork &w = *s->frontier->castle;
	PT_CHECK(l[0] == 0 && s->frontierClears.values[kUsedId] == 25);  // 10 CP less 25: 0
	PT_CHECK(l[1] == 1 && l[2] == 1 && l[4] == 3 && l[5] == 0 && l[6] == 0 && l[7] == 1);
	PT_CHECK(w.setWon && w.setsCleared == 1 && w.battle == 0 && s->frontierClears.values[kStreakId] == 1 &&
			 s->frontierClears.values[kBestId] == 1 && (s->frontierClears.castleSet & 1) != 0);
}

// The award, 160 28 and the screens' rules on a made challenge with 100 CP and every rank 1.
void battleAndScreens() {
	auto made = ran(file({151, 0, kSingle, 0, 1, 3, 0x8008, 152, 0, 5, 100, 0x8008}), inputWith(0));
	PT_CHECK(made && made->frontier && made->frontier->castle);
	if (!made || !made->frontier || !made->frontier->castle) {
		return;
	}
	script::ScriptState &s = *made;
	frontier::CastleWork &w = *s.frontier->castle;
	const script::Input input = inputWith(0);
	const auto cp = [&] { return s.frontierClears.values[kPointsId]; };
	s.frontierClears.values[kPointsId] = 100;
	using frontier::Bought;
	// Healing: the PP need rank 2; a full copy is not changed; HP 10 CP.
	PT_CHECK(frontier::castleHeal(s, &input, w, 0, frontier::Heal::Pp) == Bought::RankLow);
	PT_CHECK(frontier::castleHeal(s, &input, w, 1, frontier::Heal::Hp) == Bought::NoEffect && cp() == 100);
	PT_CHECK(frontier::castleHeal(s, &input, w, 0, frontier::Heal::Hp) == Bought::Done && cp() == 90 &&
			 w.party[0].hp == 100 && w.party[0].pp[0] == 30);
	// Ranks: healing 100 from rank 1, short at 90; the foe's moves need information rank 2.
	PT_CHECK(frontier::castleRankUp(s, &input, kSingle, frontier::CastleRank::Heal) == Bought::PointsShort);
	PT_CHECK(frontier::castleFoeAction(s, &input, w, 0, frontier::FoeAction::Moves) == Bought::RankLow);
	PT_CHECK(frontier::castleRankUp(s, &input, kSingle, frontier::CastleRank::Info) == Bought::Done && cp() == 40 &&
			 s.frontierClears.values[0x46 + 7] == 2);
	PT_CHECK(frontier::castleRankUp(s, &input, kSingle, frontier::CastleRank::Info) == Bought::AtTop);
	// The foe: a look once, a level raised (1) and back down (15), then raised again; the summary twice.
	PT_CHECK(frontier::castleFoeAction(s, &input, w, 0, frontier::FoeAction::Check) == Bought::Done && cp() == 39);
	PT_CHECK(frontier::castleFoeAction(s, &input, w, 0, frontier::FoeAction::Check) == Bought::Done && cp() == 39);
	PT_CHECK(frontier::castleFoeAction(s, &input, w, 1, frontier::FoeAction::Raise) == Bought::Done && cp() == 38);
	PT_CHECK(frontier::castleFoeAction(s, &input, w, 1, frontier::FoeAction::Raise) == Bought::NoEffect);
	PT_CHECK(frontier::castleFoeAction(s, &input, w, 1, frontier::FoeAction::Lower) == Bought::Done && cp() == 23 &&
			 w.looks.level[1] == frontier::FoeLevel::Normal);
	PT_CHECK(frontier::castleFoeAction(s, &input, w, 1, frontier::FoeAction::Raise) == Bought::Done && cp() == 22);
	PT_CHECK(frontier::castleFoeAction(s, &input, w, 2, frontier::FoeAction::Summary) == Bought::Done && cp() == 20);
	PT_CHECK(frontier::castleFoeAction(s, &input, w, 2, frontier::FoeAction::Moves) == Bought::Done && cp() == 15);
	PT_CHECK(s.frontierClears.values[kUsedId] == 85);
	// Rentals: a berry at rank 1 (the list's first 2), a held item refused at rank 1, then at rank 2 the second item
	// (15) to copy 1, replacing the berry it was given; CP short for it at 14.
	const frontier::CastleRentals rentals{{{221, 10}, {217, 15}}, {{149, 2}, {157, 5}}, {1, 2, 2}, {2, 2, 2}};
	using frontier::RentalList;
	const std::optional<std::uint16_t> kept = cp(), keptUsed = s.frontierClears.values[kUsedId];
	constexpr std::uint16_t before = 100;
	s.frontierClears.values[kPointsId] = before;
	PT_CHECK(frontier::castleRent(s, &input, w, 1, RentalList::Berries, 1, rentals) == Bought::Done &&
			 w.party[1].item == 157 && cp() == before - 5u);
	PT_CHECK(frontier::castleRent(s, &input, w, 1, RentalList::Items, 0, rentals) == Bought::RankLow);
	PT_CHECK(!frontier::castleRent(s, &input, w, 1, RentalList::Berries, 2, rentals));
	s.frontierClears.values[kRentRankId] = 2;
	PT_CHECK(frontier::castleRent(s, &input, w, 1, RentalList::Items, 1, rentals) == Bought::Done &&
			 w.party[1].item == 217 && cp() == before - 20u);
	s.frontierClears.values[kPointsId] = 14;
	PT_CHECK(frontier::castleRent(s, &input, w, 1, RentalList::Items, 1, rentals) == Bought::PointsShort);
	s.frontierClears.values[kPointsId] = kept;
	s.frontierClears.values[kUsedId] = keptUsed;
	w.party[1].item = 0;
	// After a battle: copy 0 standing at full with 6 PP used, copy 1 fainted, copy 2 poisoned at 70 of 80:
	// 3 + 3 + 1, 3 + 2, 6 for the PP and 7 for the raised foe.
	w.party[0].pp = {26, 33, 0, 0};
	w.party[1].hp = 0;
	auto award = frontier::awardCastlePoints(s, &input, w);
	PT_CHECK(award && *award == 25 && cp() == 40 && w.fainted);
	frontier::afterCastleBattle(w);
	PT_CHECK(w.party[1].hp == 1 && w.party[2].status == 0 && w.ppBefore[0] == w.party[0].pp &&
			 w.looks == frontier::CastleFoeLooks{});
	auto reloaded = script::load(script::save(s));
	PT_CHECK(reloaded && *reloaded == s);
	// Half is the most HP halved and rounded down: 58 of 117 is half (tools/harness/frontier_castle_award.py), so
	// 3 + 2 + 1 for copy 0, nothing for the fainted, and 8 for no PP used.
	w.party[0].hp = 58;
	w.party[0].maxHp = 117;
	w.party[1].hp = 0;
	w.party[2].hp = 0;
	auto half = frontier::awardCastlePoints(s, &input, w);
	PT_CHECK(half && *half == 14);
	// With every copy fainted and over 15 PP used the award is still 1.
	for (auto &c : w.party) {
		c.hp = 0;
		c.pp = {};
	}
	auto least = frontier::awardCastlePoints(s, &input, w);
	PT_CHECK(least && *least == 1);
}

// `words` run as a scene on `s`, with its castle's work block; false when refused.
bool goesOn(script::ScriptState &s, const test::Blob &f, const script::Input &input) {
	auto done = frontier::stepScene(s, frontier::Commands::engine(), f, frontier::kCommandsPerFrame, &input);
	if (!done) {
		std::printf("frontier_castle_test: refused: %s\n", done.error().message.c_str());
	}
	return done.has_value();
}

void append160(test::Blob &f, std::uint8_t which, std::uint16_t into) {
	test::append16(f, 160);
	f.push_back(which);
	f.push_back(0);
	f.push_back(0);
	test::append16(f, into);
}

// 169 0 shows entry 3 x the battle's trainer; 156 asks for the copies as they are, the foe's levels as bought and the
// AI flags by the sets cleared, and waits; 155 takes back the copies the battle left and the result, which 161 gives.
// 155 with no battle over and 156 in the double mode are refused.
void fights() {
	auto made = ran(file({151, 0, kSingle, 0, 1, 3, 0x8008, 152, 0, 5, 100, 0x8008}), inputWith(0));
	PT_CHECK(made && made->frontier && made->frontier->castle);
	if (!made || !made->frontier || !made->frontier->castle) {
		return;
	}
	script::ScriptState s;
	s.frontier = frontier::State{};
	s.frontier->castle = made->frontier->castle;
	frontier::CastleWork &w = *s.frontier->castle;
	w.party[1].hp = 7;
	w.party[1].item = 234;
	w.looks.level = {frontier::FoeLevel::Raised, frontier::FoeLevel::Lowered, frontier::FoeLevel{}};
	w.setsCleared = 2;
	const script::Input input = inputWith(0);
	const script::ScriptState before = s;
	test::Blob f = file({169});
	f.resize(f.size() - 2);
	f.push_back(0);
	for (const std::uint16_t h : {std::uint16_t{156}, std::uint16_t{155}, std::uint16_t{161}, std::uint16_t{0x8009},
								  kWait, kWaitFrames, kWaitVariable, frontier::command::kEnd}) {
		test::append16(f, h);
	}
	PT_CHECK(goesOn(s, f, input) && s.frontier->text &&
			 s.frontier->text->entry == 3 * kTrainers[0] && s.frontier->text->bank == 614);
	PT_CHECK(goesOn(s, f, input) && s.frontier->battle);
	if (!s.frontier->battle) {
		return;
	}
	const frontier::FacilityBattle asked = *s.frontier->battle;
	PT_CHECK((asked.members == std::vector<std::uint8_t>{0, 1, 3}) && asked.foes.size() == 3 && asked.aiFlags == 1);
	PT_CHECK(asked.copies.size() == 3 && asked.copies[1].hp == 7 && asked.copies[1].item == 234);
	PT_CHECK((asked.foeLevels == std::vector<std::uint8_t>{55, 45, 50}));
	s.frontier->fought = {.party = asked.copies, .foeItems = {5, 0}, .turns = 9};  // to save both lists
	auto back = script::load(script::save(s));
	PT_CHECK(back && *back == s);
	s.frontier->battle.reset();
	s.frontier->battleResult = frontier::BattleResult::Won;
	s.frontier->fought.party[0].hp = 0;
	s.frontier->fought.party[1].item = 0;
	PT_CHECK(goesOn(s, f, input) && s.frontier->castle && s.frontier->castle->won && s.frontier->fought.party.empty() &&
			 s.frontier->castle->party[0].hp == 0 && s.frontier->castle->party[1].item == 0 &&
			 s.frontier->castle->party[1].hp == 7 && s.frontier->shared[1] == 1);
	script::ScriptState early = before;
	PT_CHECK(!goesOn(early, file({155}), input));
	script::ScriptState doubles = before;
	doubles.frontier->castle->mode = 1;
	PT_CHECK(!goesOn(doubles, file({156}), input));
}

// Rest and a resume (tools/harness/frontier_castle_rest.py): 160 10 keeps the challenge and the streak, 9 tells it is
// kept, and 151 1 and 152 1 make it again, with no PP noted; 39 gives 0 at the first visit and 1 after; 34 and 35 give
// 0 with no partner, and 31 leaves its variable; 7 restarts the game and nothing of the scene runs after it.
void restsAndResumes() {
	script::Input input = inputWith(0);
	auto made = ran(file({151, 0, kSingle, 0, 1, 3, 0x8008, 152, 0, 5, 100, 0x8008}), input);
	PT_CHECK(made && made->frontier && made->frontier->castle);
	if (!made || !made->frontier || !made->frontier->castle) {
		return;
	}
	script::ScriptState s = *made;
	s.frontier->contexts.clear();
	s.frontier = frontier::State{};
	s.frontier->castle = made->frontier->castle;
	frontier::CastleWork &w = *s.frontier->castle;
	w.battle = 3;
	w.streak = 17;
	w.setsCleared = 2;
	w.party[0].hp = 21;
	w.party[0].pp = {3, 1, 0, 0};
	w.party[1].item = 234;
	s.frontier->shared.fill(5);
	test::Blob f;
	test::append32(f, 4);
	test::append16(f, 0xFD13);
	test::append16(f, 0);
	std::uint16_t into = 0x8008;
	for (const std::uint8_t which : std::initializer_list<std::uint8_t>{31, 34, 35, 9, 10, 9, 39, 39}) {
		append160(f, which, into++);
	}
	append160(f, 7, into);
	append160(f, 14, into);
	test::append16(f, frontier::command::kEnd);
	const frontier::CastleWork kept = w;
	PT_CHECK(goesOn(s, f, input) && s.screen == script::Screen::Reset && s.frontier && s.frontier->castle == kept);
	if (!s.frontier) {
		return;
	}
	const auto &v = s.frontier->shared;
	PT_CHECK(v[0] == 5 && v[1] == 0 && v[2] == 0 && v[3] == 0 && v[4] == 5 && v[5] == 1 && v[6] == 0 && v[7] == 1);
	const auto &r = s.frontierChallenge;
	PT_CHECK(r[0] == 8 && r[1] == 3 && r[5] == 3 && r[6] == kTrainers[0] && r[0x22] == 21 && r[0x2A] == 3 &&
			 r[0x3C + 8] == 8 && r[0x4C + 2] == 234 && r[0x54] == (kept.foes[0] & 0xFF));
	auto reloaded = script::load(script::save(s));
	PT_CHECK(reloaded && *reloaded == s);

	script::ScriptState again;
	again.frontier = frontier::State{};
	again.frontierChallenge = s.frontierChallenge;
	(*input.frontierRecords)[kStreakId] = 17;
	input.castleVisited = true;
	test::Blob resume = file({151, 1, 0, 0, 0, 0, 0x8008, 152, 1});
	resume.resize(resume.size() - 2);
	append160(resume, 39, 0x8009);
	for (const std::uint16_t h : {kWait, kWaitFrames, kWaitVariable, frontier::command::kEnd}) {
		test::append16(resume, h);
	}
	PT_CHECK(goesOn(again, resume, input) && again.frontier && again.frontier->castle);
	if (!again.frontier || !again.frontier->castle) {
		return;
	}
	const frontier::CastleWork &back = *again.frontier->castle;
	PT_CHECK(back.battle == 3 && back.streak == 17 && back.setsCleared == 2 && back.slots == kept.slots &&
			 back.trainers == kept.trainers && back.foes == kept.foes && back.party == kept.party);
	PT_CHECK(back.ppBefore == decltype(back.ppBefore){} && again.frontier->shared[1] == 1);
	PT_CHECK(!again.frontierClears.values[kPointsId]);  // a resume gives no 10 CP
	for (const auto &[at, value] : {std::pair{0, 2}, std::pair{1, 7}, std::pair{3, 6}}) {  // the mode, battle and slot
		script::ScriptState bad;
		bad.frontier = frontier::State{};
		bad.frontierChallenge = s.frontierChallenge;
		bad.frontierChallenge[static_cast<std::size_t>(at)] = static_cast<std::uint8_t>(value);
		PT_CHECK(!goesOn(bad, resume, input));
	}
	script::ScriptState bad;
	bad.frontier = frontier::State{};
	bad.frontierChallenge = s.frontierChallenge;
	bad.frontierChallenge[0x55] = 0xFF;  // a foe set past the table
	PT_CHECK(!goesOn(bad, resume, input));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("frontier_castle_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	fs::Tree tree(*image);
	std::vector<FacilitySet> sets;
	std::vector<FacilityTrainer> trainers;
	for (std::size_t i = 0;; ++i) {
		auto m = tree.member("battle/b_pl_tower/pl_btdpm.narc", i);
		auto s = m ? formats::frontier::readFacilitySet(*m) : std::unexpected(m.error());
		if (!s) {
			break;
		}
		sets.push_back(*s);
	}
	for (std::size_t i = 0;; ++i) {
		auto m = tree.member("battle/b_pl_tower/pl_btdtr.narc", i);
		auto t = m ? formats::frontier::readFacilityTrainer(*m) : std::unexpected(m.error());
		if (!t) {
			break;
		}
		trainers.push_back(*t);
	}
	const script::Input::FacilitySets data{trainers, sets};
	struct Case {
		std::uint32_t seed;
		std::array<std::uint16_t, 3> foes;
		std::array<std::uint32_t, 3> personality;
	};
	constexpr std::array<Case, 3> kCases{{{0x12345678u, {139, 82, 6}, {4060292340u, 1653390515u, 1742197728u}},
										  {0x0BADF00Du, {122, 106, 134}, {4084641725u, 313856413u, 1379678690u}},
										  {0x77777777u, {40, 104, 74}, {1410072403u, 1783133578u, 1251362483u}}}};
	for (const Case &c : kCases) {
		frontier::CastleWork w;
		std::uint32_t seed = c.seed;
		PT_CHECK(frontier::newCastleSet(w, seed, data).has_value());
		PT_CHECK(c.seed != kSeed || w.trainers == kTrainers);
		PT_CHECK(w.foes == c.foes);
		for (std::size_t k = 0; k < frontier::kCastleTeam; ++k) {
			PT_CHECK(w.foeMons[k].personality == c.personality[k] && w.foeMons[k].ivs == 3);
		}
	}
	std::printf("frontier_castle_test: the game's three new sets drawn as the harness saw them\n");
	// The rentals as overlay 107's tables give them (frontier-castle.md, Rentals).
	auto rentals = frontier::readCastleRentals(*image);
	PT_CHECK(rentals && rentals->items.size() == 27 && rentals->berries.size() == 32 &&
			 rentals->itemsShown == (std::array<std::uint16_t, 3>{12, 12, 27}) &&
			 rentals->berriesShown == (std::array<std::uint16_t, 3>{8, 8, 32}) &&
			 rentals->items[0] == (frontier::Rental{221, 10}) && rentals->berries[6] == (frontier::Rental{157, 5}));
}

}  // namespace

int main() {
	newChallenge();
	cases();
	battleAndScreens();
	fights();
	restsAndResumes();
	playersRom();
	return test::finish("frontier_castle_test");
}
