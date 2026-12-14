#include "sim/contest_stage.h"

#include <algorithm>
#include <format>

namespace pt::sim::contest {

namespace {

constexpr std::uint8_t kPlayer = 0, kHumans = 1, kPasses = 2, kMasterRank = 3;

std::size_t index(Round r) { return static_cast<std::size_t>(r); }

rom::Result<std::array<std::int16_t, kEntrants>> danceScores(const StageRules &rules,
															 const std::array<StageEntrant, kEntrants> &entrants,
															 const PlayerPlay &player, const StageOrders &orders,
															 Draws &draws) {
	const dance::Tempo tempo = dance::tempo(rules.dance, rules.rank, rules.category);
	std::array<dance::Dancer, kEntrants> dancers{};
	for (std::size_t k = 0; k < kEntrants; ++k) {
		dancers[k] = {.computer = entrants[k].computer, .skill = entrants[k].skill};
	}
	std::array<std::int16_t, kEntrants> out{};
	for (std::size_t turn = 0; turn < kEntrants; ++turn) {
		const auto seeds = draws.danceSeeds(kHumans);
		std::array<dance::DancerLcg, kEntrants> lcgs{};
		for (std::size_t k = 0; k < kEntrants; ++k) {
			lcgs[k].state = seeds[k];
		}
		for (std::size_t pass = 0; pass < kPasses; ++pass) {
			auto steps = dance::playPass(rules.dance, tempo, rules.rank, orders.danceLeads[turn], dancers, lcgs,
										 player.dance[turn * kPasses + pass]);
			if (!steps) {
				return std::unexpected(steps.error());
			}
			for (const dance::Step &s : *steps) {
				out[s.entrant % kEntrants] = static_cast<std::int16_t>(out[s.entrant % kEntrants] + dance::points(s.value));
			}
		}
	}
	return out;
}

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

rom::Result<std::array<std::int16_t, kEntrants>> actingScores(const StageRules &rules,
															  const std::array<StageEntrant, kEntrants> &entrants,
															  const PlayerPlay &player,
															  const std::array<std::uint8_t, kEntrants> &first, Draws &draws) {
	acting::Round round{.category = rules.category, .specialJudge = rules.specialJudge, .order = first};
	for (std::size_t turn = 0; turn < acting::kTurns; ++turn) {
		std::array<acting::Choice, kEntrants> choices{};
		choices[kPlayer] = playerChoice(round, entrants[kPlayer], player.acting[turn]);
		for (std::uint8_t k = kHumans; k < kEntrants; ++k) {
			const acting::Chooser who{.entrant = k, .skill = entrants[k].skill, .rank = rules.rank,
									  .playerJudge = choices[kPlayer].judge};
			auto c = acting::computerChoice(round, who, entrants[k].moves, rules.rules, rules.base, draws);
			if (!c) {
				return std::unexpected(c.error());
			}
			choices[k] = *c;
		}
		if (auto played = acting::playTurn(round, choices, rules.base, draws); !played) {
			return std::unexpected(played.error());
		}
	}
	std::array<std::int16_t, kEntrants> out{};
	for (std::size_t k = 0; k < kEntrants; ++k) {
		out[k] = static_cast<std::int16_t>(round.total[k]);
	}
	return out;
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

rom::Result<StageResult> playStage(const StageRules &rules, const std::array<StageEntrant, kEntrants> &entrants,
								   const PlayerPlay &player, const StageOrders &orders, Draws &draws) {
	if (rules.mode > 2 || rules.rank > kLinkRank || rules.category >= kCategories) {
		return std::unexpected(rom::Error{std::format("a contest stage of mode {}, rank {}, category {}", rules.mode,
													  rules.rank, rules.category)});
	}
	StageResult out;
	for (std::size_t k = 0; k < kEntrants; ++k) {
		const int condition = conditionValue(entrants[k].condition, rules.category);
		out.scores[index(Round::Visual)][k] =
			static_cast<std::int16_t>(visualScore(rules.rank, condition, entrants[k].dressUp));
	}
	if (hasRound(rules.mode, Round::Dance)) {
		auto d = danceScores(rules, entrants, player, orders, draws);
		if (!d) {
			return std::unexpected(d.error());
		}
		out.scores[index(Round::Dance)] = *d;
	}
	if (hasRound(rules.mode, Round::Acting)) {
		const auto first = hasRound(rules.mode, Round::Dance)
							   ? afterDance(out.scores[index(Round::Visual)], out.scores[index(Round::Dance)])
							   : orders.actingFirst;
		auto a = actingScores(rules, entrants, player, first, draws);
		if (!a) {
			return std::unexpected(a.error());
		}
		out.scores[index(Round::Acting)] = *a;
	}
	out.totals = totals(rules.mode, out.scores);
	out.places = places(out.totals, draws.ties());
	return out;
}

}  // namespace pt::sim::contest
