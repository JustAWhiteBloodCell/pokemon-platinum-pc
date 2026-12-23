// The Battle Arcade's commands and rules (docs/re/frontier-arcade.md) on synthetic sets and records built here.

#include <algorithm>
#include <vector>

#include "frontier/arcade.h"
#include "frontier/commands.h"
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

script::Input inputWith(std::uint8_t arcadeBits, std::uint16_t streak = 14) {
	script::Input input;
	input.facilityParty = partyOf();
	input.towerSets = script::Input::FacilitySets{crowded().trainers, crowded().sets};
	input.fieldSeed = kSeed;
	input.arcadeBits = arcadeBits;
	input.recordCaps = caps();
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
	for (const test::Blob &bad : {file({185, 0}), file({184, 1, 0, 0, 1, 3, 0x8008}),
								  file({184, 0, 2, 0, 1, 3, 0x8008}), file({184, 0, 0, 0, 1, 2, 0x8008}),
								  file({184, 0, 0, 0, 1, 4, 0x8008}), file({184, 0, 0, 0, 1, 3, 0x8008, 185, 1}),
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

}  // namespace

int main() {
	newChallenge();
	cases();
	lost();
	return test::finish("frontier_arcade_test");
}
