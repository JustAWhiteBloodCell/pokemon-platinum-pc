#include "sim/contest_stage.h"

#include <algorithm>
#include <format>

namespace pt::sim::contest {

namespace {

constexpr std::uint8_t kPlayer = 0, kHumans = 1, kPasses = 2, kMasterRank = 3;
// Acting's first order in practice: the player shows last (design/contest.md, Practice).
constexpr std::array<std::uint8_t, kEntrants> kPracticeActingFirst{3, 2, 1, 0};

std::size_t index(Round r) { return static_cast<std::size_t>(r); }

// The player's choice for the turn: the one asked for, or the next of its moves it may show.
acting::Choice playerChoice(const acting::Round &round, const StageEntrant &e, acting::Choice asked) {
	if (round.turn == 0 || acting::mayShow(round, kPlayer, asked.move)) {
		return asked;
	}
	for (const acting::Known &k : e.moves) {
		if (k.move != 0 && acting::mayShow(round, kPlayer, k.move)) {
			return {.move = k.move, .effect = k.effect, .kind = k.kind, .judge = asked.judge};
		}
	}
	return asked;
}

}  // namespace

std::uint8_t themeOf(std::uint8_t rank, std::uint16_t r) {
	// Normal's sets, then those Great adds, then Ultra's; Master draws from all twelve.
	constexpr std::array<std::uint8_t, 9> kSets{2, 3, 4, 0, 1, 5, 6, 7, 8};
	constexpr std::uint8_t kSetsPerRank = 3;
	if (rank >= kMasterRank) {
		return static_cast<std::uint8_t>(r % kThemes);
	}
	return kSets[r % (kSetsPerRank * (rank + 1u))];
}

rom::Result<std::vector<Design>> readDesigns(rom::Bytes member) {
	constexpr std::size_t kCountAt = 0x50, kLookAt = 0x51, kBackdropAt = 0x52, kEntryBytes = 4;
	if (member.size() % kDesignBytes != 0) {
		return std::unexpected(rom::Error{std::format("the dress-up designs: {} bytes is not whole designs", member.size())});
	}
	std::vector<Design> out;
	for (std::size_t at = 0; at < member.size(); at += kDesignBytes) {
		const std::uint8_t count = member[at + kCountAt];
		if (count > kWornAtMost) {
			return std::unexpected(rom::Error{std::format("dress-up design {}: {} accessories", out.size(), count)});
		}
		Design d{.accessories = {},
				 .look = static_cast<std::int8_t>(member[at + kLookAt]),
				 .backdrop = member[at + kBackdropAt]};
		for (std::size_t i = 0; i < count; ++i) {
			const std::size_t e = at + kEntryBytes * i;
			if (member[e] >= kAccessories) {
				return std::unexpected(rom::Error{std::format("dress-up design {}: accessory {}", out.size(), member[e])});
			}
			d.accessories.push_back({.id = member[e], .x = member[e + 1], .y = member[e + 2],
									 .layer = static_cast<std::int8_t>(member[e + 3])});
		}
		out.push_back(std::move(d));
	}
	return out;
}

rom::Result<int> dressUpValue(const Design &design, const ThemePoints &theme) {
	std::vector<std::uint8_t> worn;
	for (const Accessory &a : design.accessories) {
		worn.push_back(a.id);
	}
	return dressUpValue(theme, worn);
}

std::array<std::uint8_t, kEntrants> afterDance(const std::array<std::int16_t, kEntrants> &visual,
											   const std::array<std::int16_t, kEntrants> &dance) {
	std::array<std::uint8_t, kEntrants> order{0, 1, 2, 3};
	std::ranges::stable_sort(order, std::ranges::greater{}, [&](std::uint8_t k) { return visual[k] + dance[k]; });
	return order;
}

Stage::Stage(StageRules rules, const std::array<StageEntrant, kEntrants> &entrants, const StageOrders &orders,
			 std::uint32_t fieldWord)
	: rules_(std::move(rules)), entrants_(entrants), orders_(orders), draws_(fieldWord) {}

rom::Result<Stage> Stage::start(StageRules rules, const std::array<StageEntrant, kEntrants> &entrants,
								const StageOrders &orders, std::uint32_t fieldWord) {
	if ((rules.mode > 2 && !isPractice(rules.mode)) || rules.rank > kLinkRank || rules.category >= kCategories) {
		return std::unexpected(rom::Error{std::format("a contest stage of mode {}, rank {}, category {}", rules.mode,
													  rules.rank, rules.category)});
	}
	Stage s(std::move(rules), entrants, orders, fieldWord);
	for (std::size_t k = 0; k < kEntrants; ++k) {
		const int condition = conditionValue(s.entrants_[k].condition, s.rules_.category);
		s.result_.scores[index(Round::Visual)][k] =
			static_cast<std::int16_t>(visualScore(s.rules_.rank, condition, s.entrants_[k].dressUp));
		s.dancers_[k] = {.computer = s.entrants_[k].computer, .skill = s.entrants_[k].skill};
	}
	s.tempo_ = dance::tempo(s.rules_.dance, s.rules_.rank, s.rules_.category);
	s.phase_ = StagePhase::Dance;
	if (!hasRound(s.rules_.mode, Round::Dance)) {
		s.next();
	}
	return s;
}

std::uint8_t Stage::lead() const { return orders_.danceLeads[pass_ / kPasses % kEntrants]; }

// Moves on from the phase that has ended.
void Stage::next() {
	if (phase_ == StagePhase::Dance && hasRound(rules_.mode, Round::Acting)) {
		const auto first = hasRound(rules_.mode, Round::Dance)
							   ? afterDance(result_.scores[index(Round::Visual)], result_.scores[index(Round::Dance)])
							   : (isPractice(rules_.mode) ? kPracticeActingFirst : orders_.actingFirst);
		round_ = acting::Round{.category = rules_.category, .specialJudge = rules_.specialJudge, .order = first};
		phase_ = StagePhase::Acting;
		return;
	}
	phase_ = StagePhase::Done;
	if (isPractice(rules_.mode)) {
		// Only the player's place is written: the computers' stay 0.
		const Round round = hasRound(rules_.mode, Round::Dance)	   ? Round::Dance
							: hasRound(rules_.mode, Round::Acting) ? Round::Acting
																   : Round::Visual;
		const auto &scores = result_.scores[index(round)];
		for (std::size_t k = kHumans; k < kEntrants; ++k) {
			result_.places[kPlayer] = static_cast<std::uint8_t>(result_.places[kPlayer] + (scores[k] > scores[kPlayer]));
		}
		return;
	}
	result_.totals = totals(rules_.mode, result_.scores);
	result_.places = places(result_.totals, draws_.ties());
}

rom::Result<std::vector<dance::Step>> Stage::playDancePass(std::span<const dance::Press> presses) {
	if (phase_ != StagePhase::Dance) {
		return std::unexpected(rom::Error{"no Dance pass to play"});
	}
	if (pass_ % kPasses == 0) {
		const auto seeds = draws_.danceSeeds(kHumans);
		for (std::size_t k = 0; k < kEntrants; ++k) {
			lcgs_[k].state = seeds[k];
		}
	}
	auto steps = dance::playPass(rules_.dance, tempo_, rules_.rank, lead(), dancers_, lcgs_, presses);
	if (!steps) {
		return std::unexpected(steps.error());
	}
	auto &dance = result_.scores[index(Round::Dance)];
	for (const dance::Step &s : *steps) {
		dance[s.entrant % kEntrants] = static_cast<std::int16_t>(dance[s.entrant % kEntrants] + dance::points(s.value));
	}
	if (++pass_ == kPasses * kEntrants) {
		next();
	}
	return steps;
}

bool Stage::mayShow(std::uint16_t move) const { return round_.turn == 0 || acting::mayShow(round_, kPlayer, move); }

rom::Result<Stage::ActingTurn> Stage::playActingTurn(acting::Choice player) {
	if (phase_ != StagePhase::Acting) {
		return std::unexpected(rom::Error{"no Acting turn to play"});
	}
	ActingTurn out;
	out.choices[kPlayer] = playerChoice(round_, entrants_[kPlayer], player);
	for (std::uint8_t k = kHumans; k < kEntrants; ++k) {
		const acting::Chooser who{.entrant = k, .skill = entrants_[k].skill, .rank = rules_.rank,
								  .playerJudge = out.choices[kPlayer].judge};
		auto c = acting::computerChoice(round_, who, entrants_[k].moves, rules_.rules, rules_.base, draws_);
		if (!c) {
			return std::unexpected(c.error());
		}
		out.choices[k] = *c;
	}
	auto played = acting::playTurn(round_, out.choices, rules_.base, draws_);
	if (!played) {
		return std::unexpected(played.error());
	}
	out.turn = *played;
	for (std::size_t k = 0; k < kEntrants; ++k) {
		result_.scores[index(Round::Acting)][k] = static_cast<std::int16_t>(round_.total[k]);
	}
	if (round_.turn == acting::kTurns) {
		next();
	}
	return out;
}

rom::Result<StageResult> playStage(const StageRules &rules, const std::array<StageEntrant, kEntrants> &entrants,
								   const PlayerPlay &player, const StageOrders &orders, Draws &draws) {
	auto stage = Stage::start(rules, entrants, orders, draws.field());
	if (!stage) {
		return std::unexpected(stage.error());
	}
	while (stage->phase() == StagePhase::Dance) {
		if (auto pass = stage->playDancePass(player.dance[stage->dancePass()]); !pass) {
			return std::unexpected(pass.error());
		}
	}
	while (stage->phase() == StagePhase::Acting) {
		if (auto turn = stage->playActingTurn(player.acting[stage->acting().turn]); !turn) {
			return std::unexpected(turn.error());
		}
	}
	draws = Draws{stage->field()};
	return stage->result();
}

}  // namespace pt::sim::contest
