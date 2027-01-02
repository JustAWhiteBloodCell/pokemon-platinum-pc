#include "apps/story_goals.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <iterator>
#include <limits>
#include <optional>

#include "script/state.h"
#include "sim/field.h"

namespace pt::apps {
namespace {

using rom::Error;
using rom::Result;
using sim::Facing;
using Numbers = std::vector<std::int32_t>;

// Tries of one goal: a battle lost sends the party to the grass for kLevelsAfterLoss levels first.
constexpr std::size_t kMostGo = 64;  // numbers of one line
constexpr int kGoalTries = 15, kNurseTrips = 60;
constexpr std::uint8_t kLevelsAfterLoss = 2;
constexpr std::string_view kWays = "udlr";  // sim::Facing's order

std::uint16_t word(std::int32_t n) { return static_cast<std::uint16_t>(n); }
std::uint8_t byte(std::int32_t n) { return static_cast<std::uint8_t>(n); }

struct Order {
	std::string_view name;
	std::size_t least, most;  // numbers
	StoryWalk::Ended (*run)(StoryWalk &, const Numbers &);
	bool kept = false;  // holds from then on: made too when a run begins with a later goal
};

StoryWalk::Ended at(StoryWalk &walk, const Numbers &n) {
	const auto went = walk.toTile(n[0], n[1]);
	return !went || *went != WalkEnd::Done || n.size() < 3 ? went : walk.step(static_cast<Facing>(n[2]));
}
StoryWalk::Ended teach(StoryWalk &walk, const Numbers &n) {
	const auto taught = walk.teach(word(n[0]), byte(n[1]), byte(n[2]));
	return taught ? StoryWalk::Ended(WalkEnd::Done) : std::unexpected(taught.error());
}
// The ball's item, then the species wanted.
StoryWalk::Ended caught(StoryWalk &walk, const Numbers &n) {
	std::vector<std::uint16_t> species;
	std::ranges::transform(n.begin() + 1, n.end(), std::back_inserter(species), word);
	return walk.catchOne(word(n[0]), species);
}
// The way's numbers with no tile, or the exit's tile and the step past it.
StoryWalk::Ended way(StoryWalk &walk, const Numbers &n) {
	const std::uint16_t from = word(n[0]);
	walk.setWay(from, word(n[1]), n.size() == 5 ? std::optional(WalkSpot{from, n[2], n[3], static_cast<Facing>(n[4])}) : std::nullopt);
	return WalkEnd::Done;
}
StoryWalk::Ended push(StoryWalk &walk, const Numbers &n) {
	walk.setPush({word(n[0]), n[2], n[3], static_cast<Facing>(n[4])}, word(n[1]));
	return WalkEnd::Done;
}
// A way and how many steps, as often as it takes.
StoryWalk::Ended go(StoryWalk &walk, const Numbers &n) {
	for (std::size_t k = 0; k + 1 < n.size(); k += 2) {
		if (const auto went = walk.go(static_cast<Facing>(n[k]), n[k + 1]); !went || *went != WalkEnd::Done) {
			return went;
		}
	}
	return WalkEnd::Done;
}
WalkSpot spot(const Numbers &n) { return {word(n[0]), n[1], n[2], static_cast<Facing>(n[3])}; }

constexpr std::array kOrders{
	Order{"to", 1, 1, [](StoryWalk &w, const Numbers &n) { return w.toZone(word(n[0])); }},
	Order{"at", 2, 3, at},
	Order{"go", 2, kMostGo, go},
	Order{"press", 0, 0, [](StoryWalk &w, const Numbers &) { return w.press(); }},
	Order{"talk", 1, 1, [](StoryWalk &w, const Numbers &n) { return w.talk(word(n[0])); }},
	Order{"wait", 1, 1, [](StoryWalk &w, const Numbers &n) { return w.wait(static_cast<std::uint32_t>(n[0])); }},
	Order{"heal", 0, 0, [](StoryWalk &w, const Numbers &) { return w.heal(); }},
	Order{"train", 1, 1, [](StoryWalk &w, const Numbers &n) { return w.train(byte(n[0])); }},
	Order{"teach", 3, 3, teach},
	Order{"buy", 2, 2, [](StoryWalk &w, const Numbers &n) { w.setWish(word(n[0]), word(n[1])); return StoryWalk::Ended(WalkEnd::Done); }},
	Order{"medicine", 1, 1, [](StoryWalk &w, const Numbers &n) { w.setMedicine(word(n[0])); return StoryWalk::Ended(WalkEnd::Done); }, true},
	Order{"mend", 0, 0, [](StoryWalk &w, const Numbers &) { return w.mend(); }},
	Order{"revive", 1, 1, [](StoryWalk &w, const Numbers &n) { return w.revive(word(n[0])); }},
	Order{"catch", 2, 5, caught},
	Order{"onward", 0, 0, [](StoryWalk &w, const Numbers &) { w.setOnward(true); return StoryWalk::Ended(WalkEnd::Done); }},
	Order{"ride", 0, 0, [](StoryWalk &w, const Numbers &) { return w.ride(); }},
	Order{"nurse", 4, 4, [](StoryWalk &w, const Numbers &n) { w.setNurse(spot(n)); return StoryWalk::Ended(WalkEnd::Done); }, true},
	Order{"grass", 4, 4, [](StoryWalk &w, const Numbers &n) { w.setGrass(spot(n)); return StoryWalk::Ended(WalkEnd::Done); }, true},
	Order{"untrained", 0, 0, [](StoryWalk &w, const Numbers &) { w.forgetGrass(); return StoryWalk::Ended(WalkEnd::Done); }, true},
	Order{"way", 2, 5, way, true},
	Order{"push", 5, 5, push, true},
	Order{"gate", 1, 1, [](StoryWalk &w, const Numbers &n) { w.setGate(word(n[0])); return StoryWalk::Ended(WalkEnd::Done); }, true},
};

struct Condition {
	std::string_view name;
	std::size_t numbers;
	bool (*holds)(const Game &, const Numbers &);
};
constexpr std::array kConditions{
	Condition{"flag", 1, [](const Game &g, const Numbers &n) { return script::flag(g.scripts(), word(n[0])).value_or(false); }},
	Condition{"var", 2, [](const Game &g, const Numbers &n) {
				  return script::variable(g.scripts(), word(n[0])).value_or(0) >= n[1];
			  }},
	Condition{"beat", 1, [](const Game &g, const Numbers &n) {
				  return script::flag(g.scripts(), word(sim::kFirstBeatenFlag + n[0])).value_or(false);
			  }},
	Condition{"badge", 1, [](const Game &g, const Numbers &n) { return (g.wild().badges >> n[0] & 1) != 0; }},
	Condition{"zone", 1, [](const Game &g, const Numbers &n) { return g.state().zone == n[0]; }},
	Condition{"party", 1, [](const Game &g, const Numbers &n) { return std::cmp_greater_equal(g.wild().party.size(), n[0]); }},
};

std::vector<std::string_view> wordsOf(std::string_view line) {
	line = line.substr(0, line.find('#'));
	std::vector<std::string_view> out;
	while (true) {
		const std::size_t from = line.find_first_not_of(" \t\r");
		if (from == std::string_view::npos) {
			return out;
		}
		line.remove_prefix(from);
		const std::size_t to = std::min(line.find_first_of(" \t\r"), line.size());
		out.push_back(line.substr(0, to));
		line.remove_prefix(to);
	}
}

std::optional<std::int32_t> numberOf(std::string_view text) {
	if (text.size() == 1 && kWays.contains(text[0])) {
		return static_cast<std::int32_t>(kWays.find(text[0]));
	}
	const bool hex = text.starts_with("0x");
	text.remove_prefix(hex ? 2 : 0);
	std::int32_t out = 0;
	const auto [end, bad] = std::from_chars(text.data(), text.data() + text.size(), out, hex ? 16 : 10);
	const bool whole = bad == std::errc{} && end == text.data() + text.size();
	return whole && out >= 0 && out <= std::numeric_limits<std::uint16_t>::max() ? std::optional(out) : std::nullopt;
}

// The way of the orders that end in one is a number under kWays' size.
bool wayRight(std::string_view name, const Numbers &n) {
	if (name == "way" && n.size() != 2 && n.size() != 5) {
		return false;
	}
	if (name == "go") {
		bool right = n.size() % 2 == 0;
		for (std::size_t k = 0; right && k < n.size(); k += 2) {
			right = std::cmp_less(n[k], kWays.size()) && n[k + 1] > 0;
		}
		return right;
	}
	const std::size_t place = name == "at" ? 2 : name == "nurse" || name == "grass" ? 3 : name == "way" || name == "push" ? 4 : n.size();
	return n.size() <= place || std::cmp_less(n[place], kWays.size());
}

template <class Table>
std::optional<std::size_t> kindOf(const Table &table, std::string_view name) {
	const auto found = std::ranges::find(table, name, [](const auto &row) { return row.name; });
	return found == table.end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - table.begin()));
}

bool met(const StoryGoal &goal, const Game &game) {
	return std::ranges::all_of(goal.until,
							   [&](const StoryWord &c) { return kConditions.at(c.kind).holds(game, c.numbers); });
}

// The goal's orders, from the first again after each trip to the nurse or lost battle. The walk first goes back to the
// zone it was in, as a player does: the orders may name a place whose way is known only from there.
Result<void> play(StoryWalk &walk, const StoryGoal &goal) {
	int tries = 0, trips = 0;
	bool lost = false;
	std::size_t out = 0;  // the orders before this one that are played only once are done
	const std::uint16_t begun = walk.game().state().zone;
	std::optional<std::uint16_t> back;
	walk.setOnward(false);
	while (tries < kGoalTries && trips < kNurseTrips) {
		WalkEnd end = WalkEnd::Done;
		std::uint16_t zone = begun;
		bool returned = true;
		if (back) {
			// Where no way leads back, the orders may still find theirs.
			end = walk.toZone(*back).value_or(WalkEnd::Done);
			returned = end == WalkEnd::Done;
			zone = *back;
		}
		for (std::size_t k = 0; k < goal.orders.size(); ++k) {
			const StoryWord &order = goal.orders[k];
			if (end != WalkEnd::Done) {
				break;
			}
			if (order.when == (lost ? StoryWhen::First : StoryWhen::Again) || (order.when == StoryWhen::First && k < out)) {
				continue;
			}
			zone = walk.game().state().zone;
			const auto ran = kOrders.at(order.kind).run(walk, order.numbers);
			if (!ran) {
				return std::unexpected(Error{std::format("{}: {}", kOrders.at(order.kind).name, ran.error().message)});
			}
			end = *ran;
			out = end == WalkEnd::Done ? std::max(out, k + 1) : out;
			// A goal met is met, however weak it left the party.
			if (end != WalkEnd::Done || (!goal.until.empty() && met(goal, walk.game()))) {
				break;
			}
		}
		if (goal.until.empty() ? end == WalkEnd::Done : met(goal, walk.game())) {
			return {};
		}
		if (end == WalkEnd::Weak) {
			++trips;
			// Weak on the way back: still to the same zone.
			back = returned ? walk.game().state().zone : *back;
			const auto healed = walk.heal();
			if (!healed) {
				return std::unexpected(healed.error());
			}
			lost = lost || *healed == WalkEnd::Lost;
			continue;
		}
		++tries;
		lost = lost || end == WalkEnd::Lost;
		walk.setOnward(false);
		// The League is taken from its first room again, and a place the goal only leads out of is left.
		const bool left = std::ranges::contains(goal.orders, StoryWhen::First, &StoryWord::when);
		back = end == WalkEnd::Lost && !StoryWalk::inLeague(zone) && !left ? std::optional(zone) : std::nullopt;
		if (end == WalkEnd::Lost && walk.hasGrass() && !walk.game().wild().party.empty()) {
			const auto level = byte(walk.game().wild().party.front().level + kLevelsAfterLoss);
			if (const auto trained = walk.train(level); !trained) {
				return std::unexpected(trained.error());
			}
			if (const auto healed = walk.heal(); !healed) {
				return std::unexpected(healed.error());
			}
		}
	}
	return std::unexpected(Error{std::format("not met after {} tries and {} trips to the nurse", tries, trips)});
}

}  // namespace

Result<std::vector<StoryGoal>> readStoryGoals(std::string_view text) {
	std::vector<StoryGoal> goals;
	std::uint16_t stretch = 0;
	for (std::size_t line = 1; !text.empty(); ++line) {
		const std::size_t end = std::min(text.find('\n'), text.size());
		auto words = wordsOf(text.substr(0, end));
		text.remove_prefix(std::min(end + 1, text.size()));
		const auto refuse = [line](std::string_view why) {
			return std::unexpected(Error{std::format("goal list, line {}: {}", line, why)});
		};
		const auto numbersIn = [&](std::size_t from, std::size_t to) -> std::optional<Numbers> {
			Numbers out;
			for (std::size_t k = from; k < to; ++k) {
				const auto n = numberOf(words[k]);
				if (!n) {
					return std::nullopt;
				}
				out.push_back(*n);
			}
			return out;
		};
		if (words.empty()) {
			continue;
		}
		if (words[0] == "stretch") {
			if (words.size() != 1) {
				return refuse("a stretch has no number: they are counted");
			}
			++stretch;
			continue;
		}
		if (words[0] == "goal") {
			if (stretch == 0) {
				return refuse("a goal before the first stretch");
			}
			StoryGoal goal{line, stretch, {}, {}};
			for (std::size_t k = 1; k < words.size();) {
				const auto kind = kindOf(kConditions, words[k]);
				if (!kind) {
					return refuse(std::format("no condition is called {}", words[k]));
				}
				const std::size_t last = k + 1 + kConditions.at(*kind).numbers;
				auto numbers = last <= words.size() ? numbersIn(k + 1, last) : std::nullopt;
				if (!numbers) {
					return refuse(std::format("{} takes {} numbers", words[k], kConditions.at(*kind).numbers));
				}
				goal.until.push_back({*kind, std::move(*numbers)});
				k = last;
			}
			goals.push_back(std::move(goal));
			continue;
		}
		const StoryWhen when = words[0] == "again" ? StoryWhen::Again : words[0] == "first" ? StoryWhen::First : StoryWhen::Always;
		if (when != StoryWhen::Always) {
			const std::string_view word = words[0];
			words.erase(words.begin());
			if (words.empty()) {
				return refuse(std::format("{} wants an order", word));
			}
		}
		const auto kind = kindOf(kOrders, words[0]);
		if (!kind) {
			return refuse(std::format("no order is called {}", words[0]));
		}
		if (goals.empty()) {
			return refuse("an order before the first goal");
		}
		const Order &order = kOrders.at(*kind);
		const std::size_t count = words.size() - 1;
		auto numbers = count >= order.least && count <= order.most ? numbersIn(1, words.size()) : std::nullopt;
		if (!numbers || !wayRight(order.name, *numbers)) {
			return refuse(std::format("{} takes {} to {} numbers, a way as u, d, l or r", order.name, order.least, order.most));
		}
		goals.back().orders.push_back({*kind, std::move(*numbers), when});
	}
	if (goals.empty()) {
		return std::unexpected(Error{"goal list: no goal"});
	}
	return goals;
}

StoryRunEnd runStory(StoryWalk &walk, const std::vector<StoryGoal> &goals, const StoryRunOptions &options) {
	StoryRunEnd end;
	end.goals = std::min(options.first, goals.size());
	const auto keepOrders = [&](const StoryGoal &goal) {
		for (const StoryWord &order : goal.orders) {
			if (kOrders.at(order.kind).kept) {
				(void)kOrders.at(order.kind).run(walk, order.numbers);  // sets a spot, which cannot fail
			}
		}
	};
	std::for_each_n(goals.begin(), end.goals, keepOrders);
	for (std::size_t k = end.goals; k < goals.size() && goals[k].stretch <= options.lastStretch; ++k) {
		const StoryGoal &goal = goals[k];
		if (options.untrained) {
			keepOrders(goal);  // a battle lost on the goal's way finds them made
			const auto to = std::ranges::find(goal.orders, "to", [](const StoryWord &o) { return kOrders.at(o.kind).name; });
			const auto next = to != goal.orders.end() ? std::optional(word(to->numbers[0])) : std::nullopt;
			if (auto can = walk.canTrain(next); !can) {
				options.untrained(k, can.error().message);
			}
		}
		if (auto done = play(walk, goal); !done) {
			end.stopped = std::format("goal {} (line {}): {}", k, goal.line, done.error().message);
			return end;
		}
		end.goals = k + 1;
		if (options.reached) {
			if (auto kept = options.reached(k); !kept) {
				end.stopped = kept.error().message;
				return end;
			}
		}
		if (k + 1 == goals.size() || goals[k + 1].stretch != goal.stretch) {
			end.stretch = goal.stretch;
		}
	}
	return end;
}

}  // namespace pt::apps
