// The Battle Tower's foe teams (frontier::buildTowerFoeTeam, frontier-scripts.md, The Battle Tower's 132) on synthetic
// sets built here; and, when PT_ROM names the player's ROM, the teams tools/harness/frontier_tower_team.py saw the
// game make.

#include <algorithm>
#include <cstdlib>

#include "frontier/commands.h"
#include "script/tower_records.h"
#include "script/tower_team.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using formats::frontier::FacilitySet;
using formats::frontier::FacilityTrainer;

namespace {

constexpr std::uint16_t kFrustration = 218;

bool shiny(std::uint32_t id, std::uint32_t pid) {
	return ((id >> 16 ^ (id & 0xFFFF) ^ pid >> 16 ^ (pid & 0xFFFF)) & 0xFFFF) < 8;
}

// Trainer 150 has sets 1-5: species 10, 10 (a repeat), 11, 12, 13; items 7, 7 (on the repeat species), 7, 8, 0.
// A three-member team: three different species, no repeated non-zero item, natures and effort as the sets say.
void rules() {
	std::vector<FacilityTrainer> trainers(151);
	trainers[150] = {44, {1, 2, 3, 4, 5}};
	std::vector<FacilitySet> sets(6);
	sets[1] = {10, 0, {1, 0, 0, 0}, 0x01, 3, 7};
	sets[2] = {10, 0, {2, 0, 0, 0}, 0x03, 4, 9};
	sets[3] = {11, 0, {kFrustration, 0, 0, 0}, 0x07, 5, 7};
	sets[4] = {12, 1, {4, 0, 0, 0}, 0x00, 6, 8};
	sets[5] = {13, 0, {5, 0, 0, 0}, 0x3F, 24, 0};
	const script::Input::FacilitySets data{trainers, sets};
	for (std::uint32_t seed = 0; seed < 40; ++seed) {
		script::TowerWork w;
		w.mode = 0;
		w.partySize = 3;
		w.random = seed * 0x9E3779B9u;
		w.trainers[0] = 150;
		PT_CHECK(frontier::buildTowerFoeTeam(w, data).has_value());
		const script::TowerFoe &foe = w.foes[0];
		PT_CHECK(foe.trainer == 150 && foe.trainerClass == 44 && w.foes[1] == script::TowerFoe{});
		std::vector<std::uint16_t> species, items;
		for (std::size_t k = 0; k < 3; ++k) {
			const script::TowerFoeMon &p = foe.team[k];
			const auto set = std::ranges::find_if(sets, [&](const FacilitySet &s) { return s.moves == p.moves; });
			PT_CHECK(set != sets.end() && set->species == p.species && set->item == p.item && set->form == p.form);
			PT_CHECK(p.personality % 25 == set->nature && !shiny(p.trainerId, p.personality));
			PT_CHECK(p.trainerId == foe.team[0].trainerId && p.ivs == 12);
			const unsigned n = static_cast<unsigned>(std::popcount(set->effortStats));
			for (std::size_t stat = 0; stat < 6; ++stat) {
				PT_CHECK(p.effort[stat] == ((set->effortStats >> stat & 1) != 0 ? std::min(510u / n, 255u) : 0u));
			}
			PT_CHECK(p.friendship == (p.moves[0] == kFrustration ? 0 : 255));
			species.push_back(p.species);
			if (p.item != 0) {
				items.push_back(p.item);
			}
		}
		std::ranges::sort(species);
		std::ranges::sort(items);
		PT_CHECK(std::ranges::adjacent_find(species) == species.end() && std::ranges::adjacent_find(items) == items.end());
		PT_CHECK(foe.team[3] == script::TowerFoeMon{});
	}
}

// Four sets of different species all holding item 7, for a four-member team: after 50 redraws for the item every
// member holds the slot's replacement, 213, 157, 234 and 217.
void replacedItems() {
	std::vector<FacilityTrainer> trainers(1, FacilityTrainer{1, {1, 2, 3, 4}});
	std::vector<FacilitySet> sets(5);
	for (std::uint16_t i = 1; i <= 4; ++i) {
		sets[i] = {static_cast<std::uint16_t>(i + 20), 0, {i, 0, 0, 0}, 0, 0, 7};
	}
	script::TowerWork w;
	w.mode = 1;
	w.partySize = 4;
	w.trainers[0] = 0;
	PT_CHECK(frontier::buildTowerFoeTeam(w, {trainers, sets}).has_value());
	for (std::size_t k = 0; k < 4; ++k) {
		PT_CHECK(w.foes[0].team[k].item == (std::array<std::uint16_t, 4>{213, 157, 234, 217})[k]);
	}
	PT_CHECK(w.foes[0].team[0].ivs == 3);
}

void looks() {
	script::ClassLooks table{};
	table[0] = {5, 40};
	table[62] = {9, 41};
	PT_CHECK(script::classLook(table, 5) == 40 && script::classLook(table, 9) == 41 && script::classLook(table, 7) == 3);
}

// The set's end, its record and its points (tools/harness/frontier_tower_records.py): the harness's five cases.
void setEnd() {
	struct Case {
		std::uint8_t mode;
		std::uint16_t best, current, points, sets;
		std::uint8_t won, print;
		bool setWon;
		std::uint16_t bestAfter, currentAfter, pointsAfter, setsAfter, given;
		bool ribbon;
	};
	constexpr std::array<Case, 5> kCases{{
		{0, 30, 10, 100, 2, 3, 0, false, 30, 13, 100, 0, 0, false},
		{0, 30, 10, 100, 2, 7, 0, true, 30, 17, 104, 3, 4, false},
		{0, 5, 14, 9990, 0, 7, 1, true, 21, 21, 9999, 1, 20, false},
		{1, 40, 49, 0, 7, 7, 0, true, 56, 56, 7, 8, 7, true},
		{1, 40, 49, 0, 7, 3, 0, false, 52, 52, 0, 0, 0, true},
	}};
	const std::vector<std::uint32_t> caps(script::kRecordCount, 999'999);
	std::vector<std::uint16_t> score(51, 0);
	score[0xE] = 7;
	for (const Case &k : kCases) {
		script::Input in;
		in.recordCaps = caps;
		in.scorePoints = score;
		in.battlePoints = k.points;
		std::array<std::uint16_t, script::kFrontierRecordCount> records{};
		records[2 * k.mode] = k.best;
		records[2 * k.mode + 1u] = k.current;
		in.frontierRecords = records;
		script::TowerPoints p{};
		p[3] = 1;
		p[9] = static_cast<std::uint8_t>(1u << k.mode);  // flags + 8: bit 8 + mode
		p[0xA + 2u * k.mode] = static_cast<std::uint8_t>(k.sets);
		in.towerPoints = p;
		script::ScriptState s;
		script::TowerWork w;
		w.mode = k.mode;
		w.streak = k.current;
		w.won = k.won;
		w.setsPlayed = k.sets;
		w.flags = static_cast<std::uint8_t>(k.print << 1);
		PT_CHECK(script::endTowerSet(s, in, w, k.setWon, "test").has_value());
		auto given = script::giveSetPoints(s, in, w, "test");
		PT_CHECK(given && *given == k.given && s.pointsNow == k.pointsAfter);
		PT_CHECK(script::frontierRecordOf(s, in, static_cast<std::uint8_t>(2 * k.mode), "test") == k.bestAfter &&
				 script::frontierRecordOf(s, in, static_cast<std::uint8_t>(2 * k.mode + 1), "test") == k.currentAfter);
		PT_CHECK(s.towerPoints && script::setsPlayedOf(*s.towerPoints, k.mode) == k.setsAfter &&
				 script::streakRuns(*s.towerPoints, k.mode) == k.setWon);
		PT_CHECK(s.records[0xF] == 1 && s.records[0x1D] == (k.setWon ? 7u : k.won) && s.records[0x44] == k.given &&
				 s.score == (k.setWon ? 7u : 0u));
		PT_CHECK(((w.flags >> 4 & 1) != 0) == k.ribbon);
		PT_CHECK(script::load(script::save(s)) == s);
	}
	// The challenge record from the block, marked saved.
	script::ScriptState s;
	script::TowerWork w;
	w.mode = 1;
	w.battle = 3;
	w.random = 0x01020304;
	w.slots = {2, 0, 5, 0xFF};
	w.trainers[0] = 0x0102;
	script::keepTowerChallenge(s, w);
	PT_CHECK(s.frontierChallenge[0] == (1 << 2 | 2) && s.frontierChallenge[2] == 3 && s.frontierChallenge[8] == 2 &&
			 s.frontierChallenge[10] == 5 && s.frontierChallenge[0xC] == 2 && s.frontierChallenge[0xD] == 1 &&
			 s.frontierChallenge[0x28] == 4 && s.frontierChallenge[0x2B] == 1);
}

// The link room's rank (tools/harness/script_tower_rank.py): 477 9 after a lost set and 54 after a won one.
void ranks() {
	struct Loss {
		std::uint8_t counter, rank;
		bool running;
		std::uint16_t down;
		std::uint8_t counterAfter, rankAfter;
	};
	constexpr std::array<Loss, 5> kLosses{{{3, 3, true, 1, 0, 2},
										   {2, 3, true, 0, 3, 3},
										   {9, 3, false, 0, 1, 3},
										   {30, 1, true, 0, 31, 1},
										   {0, 10, true, 1, 0, 9}}};
	for (const Loss &k : kLosses) {
		script::Input in;
		script::TowerPoints p{};
		p[2] = k.counter;
		p[3] = k.rank;
		p[8] = k.running ? 0x10 : 0;
		p[9] = 1;
		in.towerPoints = p;
		script::ScriptState s;
		PT_CHECK(script::loseTowerRank(s, in, "test") == k.down);
		PT_CHECK(s.towerPoints && (*s.towerPoints)[2] == k.counterAfter && (*s.towerPoints)[3] == k.rankAfter &&
				 rom::le16(*s.towerPoints, 8) == (k.down != 0 ? 0x100 : 0x110));
	}
	struct Win {
		std::uint8_t rank;
		std::uint16_t up;
		std::uint8_t rankAfter;
		bool ribbon;
	};
	constexpr std::array<Win, 3> kWins{{{4, 1, 5, true}, {10, 0, 10, true}, {2, 1, 3, false}}};
	for (const Win &k : kWins) {
		script::Input in;
		script::TowerPoints p{};
		p[2] = 7;
		p[3] = k.rank;
		p[8] = 0x10;
		p[9] = 1;
		in.towerPoints = p;
		script::ScriptState s;
		script::TowerWork w;
		PT_CHECK(script::winTowerRank(s, in, w, "test") == k.up);
		PT_CHECK(s.towerPoints && (*s.towerPoints)[2] == 7 && (*s.towerPoints)[3] == k.rankAfter &&
				 rom::le16(*s.towerPoints, 8) == 0x100 && ((w.flags & 0x10) != 0) == k.ribbon);
	}
}

void refuses() {
	std::vector<FacilityTrainer> trainers(2, FacilityTrainer{1, {1}});
	trainers[1].sets.clear();
	std::vector<FacilitySet> sets(2);
	sets[1] = {1, 0, {}, 0, 0, 0};
	script::TowerWork w;
	w.partySize = 1;
	w.trainers[0] = 0;
	w.mode = 2;
	PT_CHECK(!frontier::buildTowerFoeTeam(w, {trainers, sets}));
	w.mode = 0;
	w.trainers[0] = 1;  // no sets
	PT_CHECK(!frontier::buildTowerFoeTeam(w, {trainers, sets}));
	w.trainers[0] = 9;  // past the trainers
	PT_CHECK(!frontier::buildTowerFoeTeam(w, {trainers, sets}));
	trainers[0].sets = {3};  // past the sets
	w.trainers[0] = 0;
	PT_CHECK(!frontier::buildTowerFoeTeam(w, {trainers, sets}));
	w.battle = 8;
	PT_CHECK(!frontier::buildTowerFoeTeam(w, {trainers, sets}));
}

// What the game made (tools/harness/frontier_tower_team.py): the generator before 0x28 and the trainer; each member's
// species and personality, and the generator after.
void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("frontier_tower_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	fs::Tree tree(*image);
	std::vector<FacilityTrainer> trainers;
	std::vector<FacilitySet> sets;
	for (std::size_t i = 0;; ++i) {
		auto m = tree.member("battle/b_pl_tower/pl_btdtr.narc", i);
		auto t = m ? formats::frontier::readFacilityTrainer(*m) : std::unexpected(m.error());
		if (!t) {
			break;
		}
		trainers.push_back(*t);
	}
	for (std::size_t i = 0;; ++i) {
		auto m = tree.member("battle/b_pl_tower/pl_btdpm.narc", i);
		auto s = m ? formats::frontier::readFacilitySet(*m) : std::unexpected(m.error());
		if (!s) {
			break;
		}
		sets.push_back(*s);
	}
	struct Case {
		std::uint8_t mode;
		std::uint32_t before;
		std::uint16_t trainer;
		std::array<std::uint16_t, 4> species;
		std::array<std::uint32_t, 4> personality;
		std::uint32_t trainerId, after;
	};
	const std::array<Case, 3> kCases{{
		{0, 4104009489u, 66, {315, 402, 47, 0}, {4083221515u, 4014099628u, 3042938063u, 0}, 3685132868u, 3042856194u},
		{0, 2224814163u, 76, {397, 458, 425, 0}, {1376872078u, 853527006u, 3514834415u, 0}, 2371431135u, 3514776130u},
		{1, 551232461u, 14, {439, 366, 425, 17}, {1848773080u, 1465299255u, 4257399315u, 3141264728u}, 1284273343u,
		 3141203169u},
	}};
	for (const Case &k : kCases) {
		script::TowerWork w;
		w.mode = k.mode;
		w.partySize = script::towerPartySize(k.mode);
		w.random = k.before;
		w.trainers[0] = k.trainer;
		PT_CHECK(frontier::buildTowerFoeTeam(w, {trainers, sets}).has_value());
		PT_CHECK(w.random == k.after);
		for (std::size_t i = 0; i < w.partySize; ++i) {
			PT_CHECK(w.foes[0].team[i].species == k.species[i] && w.foes[0].team[i].personality == k.personality[i] &&
					 w.foes[0].team[i].trainerId == k.trainerId);
		}
	}
	// 477 56's five partners in mode 2 (tools/harness/script_tower_partners.py): partner 0's team, and the generator
	// after all five, with and without the player's species and item taken.
	struct Partners {
		std::uint32_t before;
		std::array<std::uint16_t, 2> taken;
		std::array<std::uint16_t, 2> species;
		std::uint32_t personality, after;
	};
	constexpr std::array<Partners, 2> kPartners{{{1868348374u, {0, 0}, {488, 350}, 4083221515u, 2810962271u},
												  {390802779u, {423, 275}, {474, 196}, 992629265u, 3079957786u}}};
	for (const Partners &k : kPartners) {
		std::uint32_t random = k.before;
		const std::array<std::uint16_t, 1> species{k.taken[0]}, items{k.taken[1]};
		std::optional<script::TowerFoe> first;
		for (std::uint16_t i = 0; i < script::kTowerPartnerChoices; ++i) {
			auto team = script::buildTowerTeam(random, {trainers, sets}, static_cast<std::uint16_t>(300 + i), 2,
											   species, items, "test");
			PT_CHECK(team.has_value());
			if (team && i == 0) {
				first = *team;
			}
		}
		PT_CHECK(first && first->team[0].species == k.species[0] && first->team[1].species == k.species[1] &&
				 first->team[0].personality == k.personality && random == k.after);
	}
	// Their classes' looks, as 132 0x29 gave them; an empty foe entry (class 0) looks like 3.
	auto table = rom::codeAt(*image, rom::CodeTable{104, 0x115B8}, 4 * script::kClassLooks);
	PT_CHECK(table.has_value());
	if (table) {
		script::ClassLooks looks{};
		for (std::size_t i = 0; i < looks.size(); ++i) {
			looks[i] = {rom::le16(*table, 4 * i), rom::le16(*table, 4 * i + 2)};
		}
		PT_CHECK(script::classLook(looks, 36) == 13 && script::classLook(looks, 30) == 14 &&
				 script::classLook(looks, 32) == 62 && script::classLook(looks, 0) == 3);
	}
	std::printf("frontier_tower_test: three of the game's foe teams made again from the ROM\n");
}

}  // namespace

int main() {
	rules();
	replacedItems();
	refuses();
	looks();
	setEnd();
	ranks();
	playersRom();
	return test::finish("frontier_tower_test");
}
