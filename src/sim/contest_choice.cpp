#include "sim/contest_choice.h"

#include <algorithm>
#include <format>

#include "rom/bytes.h"

namespace pt::sim::contest::acting {

namespace {

constexpr std::size_t kMoves = 4;
// Conditions 1 and 13 compare the turns played with 4, which in a round of four turns never holds: in
// tools/harness/contest_choice.py's last turn (3 played) no computer took their -1000.
constexpr std::uint8_t kLastTurn = kTurns;
constexpr std::int8_t kHigh = 40, kMid = 30, kLowish = 20, kLow = 10;
// The low byte under which a computer whose move pleases no judge turns from the player's judge, by rank.
constexpr std::array<std::uint8_t, 4> kAvoidOdds{230, 128, 51, 0};
constexpr int kAvoidPoints = -100;

using Mask = std::array<bool, kJudges>;

struct Facts {
	const Round &round;
	const Chooser &who;
	const std::array<Known, kMoves> &moves;
	std::uint8_t position;  // 1-4

	[[nodiscard]] bool hasEffect(std::uint8_t e) const {
		return std::ranges::any_of(moves, [&](const Known &m) { return m.move != 0 && m.effect == e; });
	}
	[[nodiscard]] bool hasOwnKind() const {
		return std::ranges::any_of(moves, [&](const Known &m) { return m.move != 0 && m.kind == round.category; });
	}
	[[nodiscard]] bool lowest() const {
		const int own = round.total[who.entrant];
		return std::ranges::all_of(round.total, [&](int t) { return own <= t; });
	}
	// Names the judges whose voltage passes `test`; true when any does.
	template <class Test>
	bool judges(Mask &mask, Test test) const {
		bool any = false;
		for (std::uint8_t j = 0; j < kJudges; ++j) {
			if (test(round.voltage[j])) {
				mask[j] = any = true;
			}
		}
		return any;
	}
	template <class Test>
	[[nodiscard]] int count(Test test) const {
		return static_cast<int>(std::ranges::count_if(round.voltage, test));
	}
};

using Condition = bool (*)(const Facts &, Mask &);
constexpr auto at = [](std::int8_t v) { return [v](std::int8_t x) { return x == v; }; };

bool lastTurn(const Facts &f, Mask &) { return f.round.turn == kLastTurn; }
bool doubled(const Facts &f, Mask &) { return f.round.doubled[f.who.entrant]; }
template <std::uint8_t E>
bool hasEffect(const Facts &f, Mask &) { return f.hasEffect(E); }
bool lowest(const Facts &f, Mask &) { return f.lowest(); }
bool lowestLast(const Facts &f, Mask &) { return f.lowest() && f.round.turn == kLastTurn; }
bool ownKindEffect4(const Facts &f, Mask &) {
	return std::ranges::any_of(f.moves, [&](const Known &m) {
		return m.move != 0 && m.effect == 4 && m.kind == f.round.category;
	});
}
bool ownKind(const Facts &f, Mask &) { return f.hasOwnKind(); }
template <std::int8_t V>
bool ownKindAndJudgeAt(const Facts &f, Mask &m) { return f.hasOwnKind() && f.judges(m, at(V)); }
template <std::int8_t V>
bool judgeAt(const Facts &f, Mask &m) { return f.judges(m, at(V)); }
bool judgeLow(const Facts &f, Mask &m) { return f.judges(m, [](std::int8_t v) { return v <= kLow; }); }
bool allAtLeast(const Facts &f, Mask &) { return f.count([](std::int8_t v) { return v >= kLowish; }) == kJudges; }
bool allAtMost(const Facts &f, Mask &) { return f.count([](std::int8_t v) { return v <= kLowish; }) == kJudges; }
bool oneAtMost(const Facts &f, Mask &m) {
	const auto test = [](std::int8_t v) { return v <= kLowish; };
	return f.count(test) == 1 && f.judges(m, test);
}
bool twoHigh(const Facts &f, Mask &m) { return f.count(at(kHigh)) == 2 && f.judges(m, at(kHigh)); }
bool oneEmpty(const Facts &f, Mask &m) { return f.count(at(0)) == 1 && f.judges(m, at(0)); }

// The conditions, by id 1-28 (index 0 unused).
constexpr std::array<Condition, 29> kConditions{
	nullptr,           lastTurn,          doubled,           hasEffect<5>,      hasEffect<9>,
	hasEffect<12>,     hasEffect<15>,     hasEffect<17>,     hasEffect<18>,     hasEffect<19>,
	hasEffect<20>,     hasEffect<21>,     lowest,            lowestLast,        ownKindEffect4,
	ownKind,           ownKindAndJudgeAt<kHigh>, ownKindAndJudgeAt<kMid>, hasEffect<8>, hasEffect<13>,
	judgeAt<kHigh>,    judgeAt<kMid>,     judgeLow,          allAtLeast,        allAtMost,
	oneAtMost,         twoHigh,           ownKindAndJudgeAt<kHigh>, oneEmpty,
};

bool targets(const Rule &r, const Known &m, const Round &round, const BasePoints &base) {
	if (r.target == kOwnKindMoves) {
		return m.kind == round.category;
	}
	if (r.target == kStrongMoves) {
		return base[m.effect % kEffects] >= kStrongBase;
	}
	return m.effect == r.target;
}

// The index of the highest value, ties to the larger draw.
template <std::size_t N>
std::size_t best(const std::array<int, N> &value, const std::array<std::uint16_t, N> &draw,
				 const std::array<bool, N> &open) {
	std::size_t out = N;
	for (std::size_t i = 0; i < N; ++i) {
		if (open[i] && (out == N || value[i] > value[out] || (value[i] == value[out] && draw[i] > draw[out]))) {
			out = i;
		}
	}
	return out;
}

}  // namespace

rom::Result<std::vector<Rule>> readRules(rom::Bytes table) {
	if (table.size() < kRules * kRuleRecord) {
		return std::unexpected(rom::Error{std::format("the contest rules: {} bytes, not {}", table.size(),
													  kRules * kRuleRecord)});
	}
	std::vector<Rule> out(kRules);
	for (std::size_t i = 0; i < kRules; ++i) {
		const std::size_t at = i * kRuleRecord;
		Rule &r = out[i];
		r.position = table[at];
		r.condition = table[at + 1];
		r.target = table[at + 2];
		r.judges = static_cast<std::int8_t>(table[at + 3]);
		for (std::size_t p = 0; p < r.points.size(); ++p) {
			r.points[p] = static_cast<std::int16_t>(rom::le16(table, at + 4 + 2 * p));
		}
	}
	return out;
}

rom::Result<std::array<MoveScore, 4>> scoreMoves(const Round &round, const Chooser &who,
												 const std::array<Known, 4> &moves, std::span<const Rule> rules,
												 const BasePoints &base) {
	if (who.entrant >= kEntrants) {
		return std::unexpected(rom::Error{std::format("entrant {} past the four", who.entrant)});
	}
	const auto place = std::ranges::find(round.order, who.entrant) - round.order.begin();
	const Facts facts{round, who, moves, static_cast<std::uint8_t>(place + 1)};
	std::array<MoveScore, kMoves> scored{};
	for (const Rule &r : rules) {
		if (r.position != facts.position) {
			continue;
		}
		if (r.condition == 0 || r.condition >= kConditions.size()) {
			return std::unexpected(rom::Error{std::format("contest rule condition {} past the table", r.condition)});
		}
		Mask mask{};
		if (!kConditions[r.condition](facts, mask)) {
			continue;
		}
		if (r.judges == 0) {
			mask = {};
		} else if (r.judges == 2 || r.judges == 3) {
			for (auto &b : mask) {
				b = !b;
			}
		}
		const int points = r.points[0] + (who.skill == 0 ? 0 : r.points[who.skill % r.points.size()]);
		for (std::size_t i = 0; i < kMoves; ++i) {
			if (moves[i].move == 0 || !targets(r, moves[i], round, base)) {
				continue;
			}
			scored[i].total += points;
			for (std::uint8_t j = 0; j < kJudges; ++j) {
				scored[i].judges[j] += mask[j] ? points : 0;
			}
		}
	}
	return scored;
}

rom::Result<Choice> computerChoice(const Round &round, const Chooser &who, const std::array<Known, 4> &moves,
								   std::span<const Rule> rules, const BasePoints &base, Draws &draws) {
	auto scoredOr = scoreMoves(round, who, moves, rules, base);
	if (!scoredOr) {
		return std::unexpected(scoredOr.error());
	}
	const auto &scored = *scoredOr;
	const auto drawn = draws.choice();
	std::array<int, kMoves> totals{};
	std::array<bool, kMoves> open{};
	for (std::size_t i = 0; i < kMoves; ++i) {
		totals[i] = scored[i].total;
		open[i] = moves[i].move != 0 && (round.turn == 0 || mayShow(round, who.entrant, moves[i].move));
	}
	const std::size_t pick = best(totals, drawn.moves, open);
	if (pick == kMoves) {
		return std::unexpected(rom::Error{std::format("entrant {} has no move it may show", who.entrant)});
	}
	std::array<int, kJudges> judges = scored[pick].judges;
	if (std::ranges::all_of(judges, [](int v) { return v == 0; }) &&
		draws.avoidance() < kAvoidOdds[std::min<std::size_t>(who.rank, kAvoidOdds.size() - 1)]) {
		judges[who.playerJudge % kJudges] += kAvoidPoints;
	}
	const std::size_t judge = best(judges, drawn.judges, {true, true, true});
	return Choice{.move = moves[pick].move, .effect = moves[pick].effect, .kind = moves[pick].kind,
				  .judge = static_cast<std::uint8_t>(judge)};
}

}  // namespace pt::sim::contest::acting
