// The Battle Castle's commands and rules (docs/re/frontier-castle.md) on synthetic sets and records built here; and,
// when PT_ROM names the player's ROM, the set tools/harness/frontier_castle_set.py saw the game draw.

#include <algorithm>
#include <cstdlib>

#include "frontier/castle.h"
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
constexpr std::uint8_t kHealRankId = 0x46 + 5;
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

script::Input inputWith(std::uint8_t castleBits) {
	script::Input input;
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
	const test::Blob made = file({151, 0, kSingle, 0, 1, 2, 0x8008, 152, 0, kWait, kWaitFrames, kWaitVariable});
	auto fresh = ran(made, inputWith(0));
	PT_CHECK(fresh && fresh->frontier && fresh->frontier->castle);
	if (fresh && fresh->frontier && fresh->frontier->castle) {
		const frontier::CastleWork &w = *fresh->frontier->castle;
		const auto &v = fresh->frontierClears.values;
		PT_CHECK(w.streak == 0 && w.setsCleared == 0 && w.pointsBefore == 0 && v[kPointsId] == 10 &&
				 v[kHealRankId] == 1 && w.slots == (std::array<std::uint8_t, 3>{0, 1, 2}));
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
	for (const test::Blob &bad : {file({152, 0}), file({151, 1, 0, 0, 1, 2, 0x8008}), file({151, 0, 2, 0, 1, 2, 0x8008}),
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
	test::Blob f = file({151, 0, kSingle, 0, 1, 2, 0x8008, 152, 0, 167, kSingle, 25, 166, kSingle, 0x8000});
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
}

}  // namespace

int main() {
	newChallenge();
	cases();
	playersRom();
	return test::finish("frontier_castle_test");
}
