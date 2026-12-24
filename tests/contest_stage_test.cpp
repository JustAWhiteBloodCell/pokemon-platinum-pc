// The whole stage (docs/design/contest.md): the rounds a mode has, then the results, from the ROM's tables. The draws
// are the sim's sequence (O229), so the checks are the rules' shape: places a ranking of the totals, rounds a mode
// lacks score nothing, the same state and play give the same results, practice's place, and a refused mode fails.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "rom_fixture.h"
#include "sim/contest_stage.h"

using namespace pt;
using test::failures;

namespace {

namespace sc = sim::contest;
namespace sa = sim::contest::acting;
namespace sd = sim::contest::dance;

constexpr std::uint32_t kWord = 0x0954397A;

std::array<sc::StageEntrant, sc::kEntrants> entrants() {
	std::array<sc::StageEntrant, sc::kEntrants> e{};
	// Moves 33 (Tackle) and 45 (Growl) for the player; the computers the moves of entrant records 0 and 2.
	e[0] = {.condition = {}, .dressUp = 0, .moves = {{{33, 0, 0}, {45, 0, 0}, {}, {}}}, .skill = 0, .computer = false};
	e[1] = {.condition = {{3, 1, 3, 1, 2}, 30}, .dressUp = 6, .moves = {{{84, 1, 0}, {98, 5, 0}, {21, 1, 0}, {85, 11, 0}}},
			.skill = 3};
	e[2] = {.condition = {{3, 2, 3, 1, 2}, 20}, .dressUp = 6, .moves = {{{98, 5, 0}, {97, 17, 0}, {332, 1, 0}, {283, 13, 0}}},
			.skill = 3};
	e[3] = {.condition = {{3, 1, 3, 1, 2}, 30}, .dressUp = 6, .moves = {{{209, 1, 0}, {268, 5, 0}, {422, 1, 0}, {84, 1, 0}}},
			.skill = 3};
	return e;
}

void stage(const sc::StageRules &base) {
	sc::PlayerPlay play;
	for (std::size_t t = 0; t < sa::kTurns; ++t) {
		play.acting[t] = {.move = 33, .effect = 0, .kind = 0, .judge = static_cast<std::uint8_t>(t % sa::kJudges)};
	}
	play.dance[1].push_back({.entrant = 0, .frame = 135, .direction = 2});
	for (std::uint8_t mode = 0; mode <= 2; ++mode) {
		sc::StageRules rules = base;
		rules.mode = mode;
		sc::Draws d1{kWord}, d2{kWord};
		auto a = sc::playStage(rules, entrants(), play, {}, d1);
		auto b = sc::playStage(rules, entrants(), play, {}, d2);
		PT_CHECK(a && b && *a == *b && d1.field() == d2.field());
		if (!a) {
			std::printf("mode %u: %s\n", mode, a.error().message.c_str());
			continue;
		}
		std::array<std::uint8_t, sc::kEntrants> sorted = a->places;
		std::ranges::sort(sorted);
		PT_CHECK((sorted == std::array<std::uint8_t, sc::kEntrants>{0, 1, 2, 3}));
		for (std::size_t i = 0; i < sc::kEntrants; ++i) {
			for (std::size_t j = 0; j < sc::kEntrants; ++j) {
				PT_CHECK(a->totals[i] <= a->totals[j] || a->places[i] < a->places[j]);
			}
		}
		// Visual: the player's empty condition scores 0, the computers' 1 + the thresholds they reach.
		PT_CHECK(a->scores[0][0] == 0 && a->scores[0][1] > 0);
		const bool dance = mode != 0, acting = mode != 1;
		PT_CHECK(dance || std::ranges::all_of(a->scores[1], [](std::int16_t s) { return s == 0; }));
		PT_CHECK(acting || std::ranges::all_of(a->scores[2], [](std::int16_t s) { return s == 0; }));
		PT_CHECK(!dance || std::ranges::any_of(a->scores[1], [](std::int16_t s) { return s > 0; }));
		PT_CHECK(!acting || std::ranges::any_of(a->scores[2], [](std::int16_t s) { return s > 0; }));
	}
	// Played a step at a time: out of turn refused, and the same results as playStage.
	{
		sc::StageRules rules = base;
		rules.mode = 2;
		sc::Draws d{kWord};
		auto whole = sc::playStage(rules, entrants(), play, {}, d);
		auto stage = sc::Stage::start(rules, entrants(), {}, kWord);
		PT_CHECK(whole && stage && stage->phase() == sc::StagePhase::Dance && !stage->playActingTurn({}));
		while (stage && stage->phase() == sc::StagePhase::Dance) {
			PT_CHECK(stage->playDancePass(play.dance[stage->dancePass()]).has_value());
		}
		PT_CHECK(stage && stage->phase() == sc::StagePhase::Acting && !stage->playDancePass({}));
		while (stage && stage->phase() == sc::StagePhase::Acting) {
			PT_CHECK(stage->playActingTurn(play.acting[stage->acting().turn]).has_value());
		}
		PT_CHECK(stage && whole && stage->result() == *whole && stage->field() == d.field());
	}
	// Practice (design/contest.md, Practice): one round, no results' draws, and the player's place is how many
	// computers scored more in it; Acting starts with the player last. A link mode is refused.
	for (const std::uint8_t mode : {std::uint8_t{3}, std::uint8_t{5}, std::uint8_t{7}}) {
		sc::StageRules practice = base;
		practice.mode = mode;
		auto stage = sc::Stage::start(practice, entrants(), {}, kWord);
		PT_CHECK(stage.has_value());
		if (!stage) {
			continue;
		}
		PT_CHECK(mode != 7 || (stage->phase() == sc::StagePhase::Acting &&
							   stage->acting().order == std::array<std::uint8_t, sc::kEntrants>{3, 2, 1, 0}));
		PT_CHECK(mode != 3 || stage->phase() == sc::StagePhase::Done);
		sc::Draws d{kWord};
		auto a = sc::playStage(practice, entrants(), play, {}, d);
		PT_CHECK(a.has_value());
		if (!a) {
			continue;
		}
		const std::size_t round = mode == 3 ? 0 : mode == 5 ? 1 : 2;
		const auto &scores = a->scores[round];
		const auto above = [&](std::int16_t v) { return v > scores[0]; };
		const auto higher = std::ranges::count_if(std::span(scores).subspan(1), above);
		PT_CHECK(a->places[0] == higher && (a->totals == std::array<int, sc::kEntrants>{}));
		std::printf("practice mode %u: round scores %d %d %d %d, the player's place %u\n", mode, scores[0], scores[1],
					scores[2], scores[3], a->places[0]);
	}
	// A tie goes to the player: in Visual practice the player as entrant 1 scores as 1 and 3, and above 2.
	sc::StageRules visual = base;
	visual.mode = 3;
	auto even = entrants();
	even[0] = even[1];
	even[0].computer = false;
	auto tied = sc::Stage::start(visual, even, {}, kWord);
	PT_CHECK(tied && tied->result().places[0] == 0);
	sc::StageRules link = base;
	link.mode = 4;
	sc::Draws d{kWord};
	PT_CHECK(!sc::playStage(link, entrants(), play, {}, d));
}

// The theme from 250's first draw, the designs' layout and Acting's order after a Dance, on synthetic input.
void rules() {
	PT_CHECK(sc::themeOf(0, 0) == 2 && sc::themeOf(0, 5) == 4 && sc::themeOf(1, 4) == 1 && sc::themeOf(2, 8) == 8);
	PT_CHECK(sc::themeOf(3, 23) == 11 && sc::themeOf(3, 12) == 0);
	std::vector<std::uint8_t> designs(2 * sc::kDesignBytes, 0);
	designs[0] = 7, designs[1] = 10, designs[2] = 20, designs[3] = 0xFF;
	designs[4] = 99;
	designs[0x50] = 2, designs[0x51] = 0xFE, designs[0x52] = 4;
	auto read = sc::readDesigns(designs);
	PT_CHECK(read && read->size() == 2 && (*read)[1].accessories.empty());
	if (read && read->size() == 2) {
		const sc::Design &d = (*read)[0];
		PT_CHECK(d.accessories.size() == 2 && (d.accessories[0] == sc::Accessory{7, 10, 20, -1}) && d.look == -2 &&
				 d.backdrop == 4);
		sc::ThemePoints points{};
		points[7] = 3, points[99] = 2;
		PT_CHECK(sc::dressUpValue(d, points) == 5);
	}
	designs[0x50] = 21;
	PT_CHECK(!sc::readDesigns(designs));
	designs[0x50] = 2, designs[4] = 100;
	PT_CHECK(!sc::readDesigns(designs));
	PT_CHECK(!sc::readDesigns(std::span(designs).first(sc::kDesignBytes - 1)));
	// Visual + Dance 5, 9, 9, 2: entrant 1 before 2 on the tie.
	PT_CHECK((sc::afterDance({1, 3, 4, 2}, {4, 6, 5, 0}) == std::array<std::uint8_t, sc::kEntrants>{1, 2, 0, 3}));
}

}  // namespace

int main() {
	rules();
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("contest_stage_test: PT_ROM not set, the player's ROM not read\n");
		return test::finish("contest_stage_test");
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (image) {
		sc::StageRules rules;
		auto songs = rom::codeAt(*image, sd::kSongTable, sd::kSongs * sd::kSongRecord);
		auto choice = rom::codeAt(*image, sd::kSongChoiceTable, std::size_t{sd::kRanks} * sc::kCategories * sd::kSongChoiceRecord);
		auto kinds = rom::codeAt(*image, sd::kKindTable, sd::kKinds * sd::kKindRecord);
		auto dancers = rom::codeAt(*image, sd::kDancerTable, sd::kDancerTableBytes);
		auto tables = songs && choice && kinds && dancers ? sd::readTables(*songs, *choice, *kinds, *dancers)
														  : std::unexpected(rom::Error{"no Dance tables"});
		auto ruled = rom::codeAt(*image, sa::kRulesTable, sa::kRules * sa::kRuleRecord).and_then(sa::readRules);
		auto base = rom::codeAt(*image, sa::kEffectTable, sa::kEffects * sa::kEffectRecord).and_then(sa::readBasePoints);
		PT_CHECK(tables && ruled && base);
		if (tables && ruled && base) {
			rules.dance = *tables;
			rules.rules = *ruled;
			rules.base = *base;
			stage(rules);
		}
	}
	return test::finish("contest_stage_test");
}
