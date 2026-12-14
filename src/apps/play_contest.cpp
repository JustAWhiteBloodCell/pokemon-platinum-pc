// The contest's stage in play (docs/design/contest.md): 257 opens it, and play serves it with the sim's stage.

#include <algorithm>
#include <format>

#include "apps/play.h"
#include "script/contest.h"

namespace pt::apps {

namespace {

namespace sc = sim::contest;
using rom::Error;

constexpr std::uint8_t kPlayerRecord = 0;

// The entrant record r (1-3) is 250's computer entrants[r - 1].
rom::Result<sc::StageEntrant> computerEntrant(const std::vector<script::ComputerEntrant> &table, std::uint16_t row,
											  const sim::battle::Data &data) {
	if (row >= table.size()) {
		return std::unexpected(Error{std::format("the contest entrants' table has no row {}", row)});
	}
	const script::ComputerEntrant &e = table[row];
	sc::StageEntrant out{.condition = {.stats = e.stats, .sheen = e.sheen, .heldItem = 0},
						 .dressUp = 0,
						 .skill = script::skillOf(e),
						 .computer = true};
	for (std::size_t m = 0; m < e.moves.size(); ++m) {
		const std::uint16_t move = e.moves[m];
		if (move >= data.moves.size()) {
			return std::unexpected(Error{std::format("contest entrant row {}: no move {}", row, move)});
		}
		out.moves[m] = {.move = move, .effect = data.moves[move].contestEffect, .kind = data.moves[move].contestKind};
	}
	return out;
}

}  // namespace

rom::Result<sc::StageRules> readContestRules(const rom::Image &image) {
	namespace sd = sc::dance;
	namespace sa = sc::acting;
	auto songs = rom::codeAt(image, sd::kSongTable, sd::kSongs * sd::kSongRecord);
	auto choice = rom::codeAt(image, sd::kSongChoiceTable, std::size_t{sd::kRanks} * sc::kCategories * sd::kSongChoiceRecord);
	auto kinds = rom::codeAt(image, sd::kKindTable, sd::kKinds * sd::kKindRecord);
	auto dancers = rom::codeAt(image, sd::kDancerTable, sd::kDancerTableBytes);
	if (!songs || !choice || !kinds || !dancers) {
		return std::unexpected(Error{"the Dance's tables are not in the ROM's overlay 17"});
	}
	auto tables = sd::readTables(*songs, *choice, *kinds, *dancers);
	auto rules = rom::codeAt(image, sa::kRulesTable, sa::kRules * sa::kRuleRecord).and_then(sa::readRules);
	auto base = rom::codeAt(image, sa::kEffectTable, sa::kEffects * sa::kEffectRecord).and_then(sa::readBasePoints);
	if (!tables || !rules || !base) {
		return std::unexpected(Error{"the contest's stage tables: " +
									 (!tables ? tables.error() : !rules ? rules.error() : base.error()).message});
	}
	return sc::StageRules{.dance = *tables, .rules = std::move(*rules), .base = *base};
}

sc::PlayerPlay defaultContestPlay(const sim::wild::State &wild, const script::ScriptState &scripts) {
	sc::PlayerPlay play;
	if (!scripts.contest || scripts.contest->slot >= wild.party.size()) {
		return play;
	}
	const auto &moves = wild.party[scripts.contest->slot].moves;
	const auto first = std::ranges::find_if(moves, [](std::uint16_t m) { return m != 0; });
	for (sc::acting::Choice &c : play.acting) {
		c.move = first == moves.end() ? 0 : *first;
	}
	return play;
}

rom::Result<void> Game::playContestStage(script::ScriptState &scripts, const sc::PlayerPlay &play) const {
	if (scripts.screen != script::Screen::ContestStage || !scripts.contest) {
		return std::unexpected(Error{"no contest stage is open"});
	}
	script::ScriptState::Contest &contest = *scripts.contest;
	if (contest.slot >= wild_.party.size()) {
		return std::unexpected(Error{std::format("the contest's party slot {} is past the party", contest.slot)});
	}
	const sim::battle::Data &data = wildWorld_->battle;
	std::array<sc::StageEntrant, sc::kEntrants> entrants{};
	// The player's Pokémon: its moves; its contest stats and the dressing are not kept by play yet (O231).
	const sim::battle::Battler &b = wild_.party[contest.slot];
	entrants[kPlayerRecord].computer = false;
	for (std::size_t m = 0; m < b.moves.size(); ++m) {
		const std::uint16_t move = b.moves[m];
		if (move != 0 && move < data.moves.size()) {
			entrants[kPlayerRecord].moves[m] = {.move = move, .effect = data.moves[move].contestEffect,
												.kind = data.moves[move].contestKind};
		}
	}
	for (std::size_t r = 1; r < sc::kEntrants; ++r) {
		auto e = computerEntrant(contestEntrants_, contest.entrants[r - 1], data);
		if (!e) {
			return std::unexpected(e.error());
		}
		entrants[r] = *e;
	}
	sc::StageRules rules = contestRules_;
	rules.rank = contest.rank;
	rules.category = contest.category;
	rules.mode = contest.mode;
	sc::Draws draws{scripts.fieldSeed.value_or(0)};
	auto played = sc::playStage(rules, entrants, play, {}, draws);
	if (!played) {
		return std::unexpected(Error{"the contest's stage: " + played.error().message});
	}
	contest.places = played->places;
	scripts.fieldSeed = draws.field();
	scripts.screen.reset();
	return {};
}

rom::Result<void> Game::closeContestStage(const sc::PlayerPlay &play) { return playContestStage(scripts_, play); }

}  // namespace pt::apps
