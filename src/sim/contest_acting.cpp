#include "sim/contest_acting.h"

#include <algorithm>
#include <format>

namespace pt::sim::contest::acting {

namespace {

constexpr std::size_t kBasePointsAt = 4;

// The voltage change a move's kind gives, by the contest's category (rows) and the kind (columns): up for the
// category's own kind, down for the two after the next.
constexpr std::array<std::array<std::int8_t, kCategories>, kCategories> kKindVoltage{{
	{10, 0, -10, -10, 0},
	{0, 10, 0, -10, -10},
	{-10, 0, 10, 0, -10},
	{-10, -10, 0, 10, 0},
	{0, -10, -10, 0, 10},
}};
constexpr int kFullBonus = 50, kSpecialFullBonus = 80;
// The bonus for sharing a judge with 0, 1, 2 or 3 others.
constexpr std::array<int, kEntrants> kShareBonus{30, 20, 10, 0};
// The order keys effects give: first and last before and after any appeal, and effect 14's drawn positions.
constexpr int kFirstKey = -30000, kLastKey = 29970;
constexpr std::array<int, kEntrants> kDrawnKeys{-10000, -500, 500, 10000};

// What an effect's handler may read and change: the turn as it is when the effect runs.
struct Context {
	Round &round;
	const std::array<Choice, kEntrants> &choices;
	std::uint8_t position;  // the performer's, 0-3
	std::uint8_t entrant;
	std::array<int, kEntrants> &appeal;
	std::array<int, kEntrants> &bonus;
	std::array<NextOrder, kEntrants> &next;
	std::array<int, kEntrants> &keys;
	std::array<bool, kEntrants> &noRise;  // effect 13 for the performers after it
	std::array<bool, kEntrants> &noFall;  // effect 19
	std::array<bool, kEntrants> &doubleNext;
	Draws &draws;
	const std::array<int, kEntrants> &shown;  // each appeal before the last effects

	[[nodiscard]] const Choice &own() const { return choices[entrant]; }
	[[nodiscard]] bool first() const { return position == 0; }
	[[nodiscard]] bool last() const { return position == kEntrants - 1; }
	[[nodiscard]] std::uint8_t previous() const { return round.order[position - 1]; }
	[[nodiscard]] int others() const {
		return static_cast<int>(std::ranges::count_if(choices, [&](const Choice &c) { return c.judge == own().judge; })) -
			   1;
	}
	[[nodiscard]] std::int8_t delta(std::uint8_t kind) const {
		return kKindVoltage[round.category % kCategories][kind % kCategories];
	}
};

// When an effect runs: in the performer's own step (most), after every performer (with the share bonus), or last,
// against everyone's appeal as it then is. The effects' routine pairs only pick messages and are not run.
enum class Phase : std::uint8_t { Own, AfterAll, Last };
struct Effect {
	Phase phase;
	int (*extra)(Context &);  // the appeal it adds
};

int none(Context &) { return 0; }
// Every performer to go first shares one key, so among them the later goes earlier (tools/harness/contest_acting.py,
// turns 1 and 3); the same for last.
int goesFirst(Context &c) {
	c.next[c.entrant] = NextOrder::First;
	c.keys[c.entrant] = kFirstKey;
	return 0;
}
int goesLast(Context &c) {
	c.next[c.entrant] = NextOrder::Last;
	c.keys[c.entrant] = kLastKey;
	return 0;
}
int perSharer(Context &c) { return 20 * c.others(); }
int ownKind(Context &c) { return c.delta(c.own().kind) > 0 && !c.noRise[c.entrant] ? 20 : 0; }
int alone(Context &c) { return c.others() == 0 ? 30 : 0; }
int keepsMove(Context &c) {
	c.round.repeatable[c.entrant] = c.own().move;
	return 0;
}
int judgesVoltage(Context &c) { return c.round.voltage[c.own().judge]; }
int allOnOne(Context &c) { return c.others() == kEntrants - 1 ? 150 : 0; }
int lowersAll(Context &c) {
	for (auto &v : c.round.voltage) {
		v = static_cast<std::int8_t>(std::max(0, v - kVoltageStep));
	}
	return 0;
}
int doublesNext(Context &c) {
	c.doubleNext[c.entrant] = true;
	return 0;
}
int previousBonus(Context &c) { return c.first() ? 0 : c.bonus[c.previous()]; }
int blocksRises(Context &c) {
	for (std::uint8_t p = c.position + 1; p < kEntrants; ++p) {
		c.noRise[c.round.order[p]] = true;
	}
	return 0;
}
int shuffles(Context &c) {
	const auto drawn = c.draws.positions();
	for (std::uint8_t k = 0; k < kEntrants; ++k) {
		c.next[k] = NextOrder::Drawn;
		c.keys[k] = kDrawnKeys[drawn[k]];
	}
	return 0;
}
int doublesIfLast(Context &c) { return c.last() ? c.appeal[c.entrant] : 0; }
int lowVoltage(Context &c) {
	constexpr std::array<int, 5> kByVoltage{40, 30, 20, 10, 0};
	const int at = c.round.voltage[c.own().judge] / kVoltageStep;
	return at < static_cast<int>(kByVoltage.size()) ? kByVoltage[static_cast<std::size_t>(at)] : 0;
}
int ifFirst(Context &c) { return c.first() ? 20 : 0; }
int ifLast(Context &c) { return c.last() ? 20 : 0; }
int blocksFalls(Context &c) {
	for (std::uint8_t p = c.position + 1; p < kEntrants; ++p) {
		c.noFall[c.round.order[p]] = true;
	}
	return 0;
}
int bothRise(Context &c) {
	if (c.first() || c.noRise[c.previous()] || c.noRise[c.entrant]) {
		return 0;
	}
	return c.delta(c.choices[c.previous()].kind) > 0 && c.delta(c.own().kind) > 0 ? 30 : 0;
}
int byPosition(Context &c) { return 10 * (c.position + 1); }
int afterFull(Context &c) { return !c.first() && c.bonus[c.previous()] > 0 ? 30 : 0; }
int lowest(Context &c) {
	const int own = c.shown[c.entrant];
	for (std::uint8_t k = 0; k < kEntrants; ++k) {
		if (k != c.entrant && c.shown[k] < own) {
			return 0;
		}
	}
	return 30;
}

// The 24 contest effects, by id (re/contest.md is to confirm them; design/contest.md, Acting).
constexpr std::array<Effect, kEffects> kHandlers{{
	{Phase::Own, none},           {Phase::Own, goesFirst},     {Phase::Own, goesLast},      {Phase::AfterAll, perSharer},
	{Phase::Own, ownKind},        {Phase::Own, none},          {Phase::AfterAll, alone},     {Phase::Own, keepsMove},
	{Phase::Own, judgesVoltage},  {Phase::AfterAll, allOnOne},  {Phase::Own, lowersAll},     {Phase::Own, doublesNext},
	{Phase::Own, previousBonus},  {Phase::Own, blocksRises},   {Phase::Own, shuffles},      {Phase::Own, doublesIfLast},
	{Phase::Own, lowVoltage},     {Phase::Own, ifFirst},       {Phase::Own, ifLast},        {Phase::Own, blocksFalls},
	{Phase::Own, bothRise},       {Phase::Own, byPosition},    {Phase::Own, afterFull},     {Phase::Last, lowest},
}};

}  // namespace

rom::Result<BasePoints> readBasePoints(rom::Bytes table) {
	if (table.size() < kEffects * kEffectRecord) {
		return std::unexpected(rom::Error{std::format("the contest effects: {} bytes, not {}", table.size(),
													  kEffects * kEffectRecord)});
	}
	BasePoints out{};
	for (std::size_t e = 0; e < kEffects; ++e) {
		out[e] = static_cast<std::int8_t>(table[e * kEffectRecord + kBasePointsAt]);
	}
	return out;
}

bool mayShow(const Round &round, std::uint8_t entrant, std::uint16_t move) {
	return entrant < kEntrants && (move != round.lastMove[entrant] || move == round.repeatable[entrant]);
}

rom::Result<Turn> playTurn(Round &round, const std::array<Choice, kEntrants> &choices, const BasePoints &base,
						   Draws &draws) {
	for (std::uint8_t k = 0; k < kEntrants; ++k) {
		const Choice &c = choices[k];
		if (c.judge >= kJudges || c.effect >= kEffects) {
			return std::unexpected(rom::Error{std::format("entrant {}: judge {} or effect {} past the table", k,
														  c.judge, c.effect)});
		}
		if (round.turn > 0 && !mayShow(round, k, c.move)) {
			return std::unexpected(rom::Error{std::format("entrant {} shows move {} again", k, c.move)});
		}
	}
	Round next = round;
	next.repeatable.fill(0);
	Turn out;
	std::array<NextOrder, kEntrants> order{};
	std::array<int, kEntrants> keys{};
	std::array<bool, kEntrants> noRise{}, noFall{}, doubleNext{};
	std::array<int, kEntrants> shown{};
	const auto context = [&](std::uint8_t position) {
		return Context{next, choices, position, next.order[position], out.appeal, out.voltageBonus, order, keys,
					   noRise, noFall, doubleNext, draws, shown};
	};
	for (std::uint8_t p = 0; p < kEntrants; ++p) {
		Context c = context(p);
		const std::uint8_t k = c.entrant;
		const Choice &own = choices[k];
		int &appeal = out.appeal[k];
		appeal = base[own.effect];
		if (kHandlers[own.effect].phase == Phase::Own) {
			appeal += kHandlers[own.effect].extra(c);
		}
		if (round.doubled[k]) {
			appeal *= 2;
		}
		// The judge's reaction: the voltage moves by the kind, unless an earlier effect stops it; a full judge stays
		// full until the turn ends (tools/harness/contest_acting.py, turn 3).
		std::int8_t &volts = next.voltage[own.judge];
		const std::int8_t delta = c.delta(own.kind);
		if (volts < kVoltageFull && ((delta > 0 && !noRise[k]) || (delta < 0 && !noFall[k]))) {
			volts = static_cast<std::int8_t>(std::clamp(volts + delta, 0, static_cast<int>(kVoltageFull)));
			if (volts == kVoltageFull) {
				out.voltageBonus[k] = own.judge == round.specialJudge ? kSpecialFullBonus : kFullBonus;
				appeal += out.voltageBonus[k];
			}
		}
	}
	for (std::uint8_t p = 0; p < kEntrants; ++p) {
		Context c = context(p);
		const Choice &own = choices[c.entrant];
		if (kHandlers[own.effect].phase == Phase::AfterAll) {
			out.appeal[c.entrant] += kHandlers[own.effect].extra(c);
		}
		out.appeal[c.entrant] += kShareBonus[static_cast<std::size_t>(c.others())];
	}
	shown = out.appeal;
	for (std::uint8_t p = 0; p < kEntrants; ++p) {
		Context c = context(p);
		if (kHandlers[choices[c.entrant].effect].phase == Phase::Last) {
			out.appeal[c.entrant] += kHandlers[choices[c.entrant].effect].extra(c);
		}
	}
	for (std::uint8_t k = 0; k < kEntrants; ++k) {
		next.total[k] += out.appeal[k];
		next.lastMove[k] = choices[k].move;
		if (order[k] == NextOrder::ByAppeal) {
			keys[k] = out.appeal[k];
		}
	}
	for (auto &v : next.voltage) {
		if (v >= kVoltageFull) {
			v = 0;
		}
	}
	// Lowest key first; on a tie, the one who showed later goes earlier.
	std::array<std::uint8_t, kEntrants> position{};
	for (std::uint8_t p = 0; p < kEntrants; ++p) {
		position[round.order[p]] = p;
	}
	std::ranges::sort(next.order, [&](std::uint8_t a, std::uint8_t b) {
		return keys[a] != keys[b] ? keys[a] < keys[b] : position[a] > position[b];
	});
	next.doubled = doubleNext;
	++next.turn;
	round = next;
	return out;
}

}  // namespace pt::sim::contest::acting
