// The walk's battles (docs/design/story-walk.md, Battles): one rule picks every move, from what the player sees.
#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <utility>

#include "apps/story_walk.h"
#include "sim/battle/damage.h"
#include "sim/evolution.h"
#include "sim/wild.h"

namespace pt::apps {
namespace {

using rom::Error;
using rom::Result;

constexpr double kSameType = 1.5;
constexpr double kUnknownPower = 40;  // a move whose power the battle works out has power 1 in its record
constexpr std::uint32_t kPlainScore = 10;  // sim::battle::typeScore's start: tenths
// Cut, Fly, Surf, Strength, Waterfall, Rock Smash, Rock Climb and Defog, by move number: the way on needs them.
constexpr std::array<std::uint16_t, 8> kFieldMoves{15, 19, 57, 70, 127, 249, 431, 432};
constexpr double kFieldMoveWorth = 1000;
constexpr int kHurtPart = 2;  // the leader takes medicine with less than 1 of this many parts of its HP
constexpr double kTurnWorth = 10000;  // shared among the turns a move takes: one turn fewer is more than any PP
constexpr double kLeastRoll = 0.85;  // of the damage's draw (battle.md, Damage)
constexpr std::size_t kBaseDefence = 2, kBaseSpDefence = 5;  // in SpeciesRecord::baseStats
constexpr int kFarAbove = 20;  // levels over the foe at which any move the foe does not resist will do
constexpr double kNotResisted = 100;  // more than any move's PP

constexpr std::uint8_t kKeptPp = 5;  // of the one move that touches a Ghost, kept for a Ghost
constexpr double kKeptWorth = 0.01;

double powerOf(const formats::move::Move &move) { return move.power == 1 ? kUnknownPower : move.power; }
double sureOf(const formats::move::Move &move) { return move.accuracy == 0 ? 1.0 : move.accuracy / 100.0; }

}  // namespace

double StoryWalk::worth(const sim::battle::Battler &user, std::uint16_t move) const {
	const auto &moves = game_->battleData().moves;
	if (move == 0 || move >= moves.size()) {
		return 0;
	}
	if (std::ranges::contains(kFieldMoves, move)) {
		return kFieldMoveWorth;
	}
	const auto &m = moves[move];
	return powerOf(m) * sureOf(m) * (std::ranges::contains(user.types, m.type) ? kSameType : 1.0);
}

// By what a player sees: the foe's level, its HP bar, its types by its species and that it floats, not its stats.
double StoryWalk::score(const sim::battle::Battler &user, const sim::battle::Battler &foe, std::size_t slot,
						bool trainers) const {
	const auto &data = game_->battleData();
	const std::uint16_t move = user.moves.at(slot);
	if (move == 0 || move >= data.moves.size() || user.pp.at(slot) == 0) {
		return -1;
	}
	const auto &m = data.moves[move];
	if (m.type == sim::battle::Type::Ground && foe.ability == sim::battle::Ability::Levitate) {
		return 0;
	}
	const double hit = m.kind == 1 ? user.spAttack : user.attack;
	const std::uint32_t against = sim::battle::typeScore(m.type, foe.types, data.types, kPlainScore);
	const double strength =
		powerOf(m) * sureOf(m) * (std::ranges::contains(user.types, m.type) ? kSameType : 1.0) * hit * against / kPlainScore;
	if (strength > 0 && trainers) {
		// They come in a row: the fewest turns by the species' own defence, then the most PP.
		const auto &base = data.species.at(foe.species).baseStats;
		const double defence = 2.0 * base.at(m.kind == 1 ? kBaseSpDefence : kBaseDefence) * foe.level / 100 + 5;
		const double aTurn = ((2.0 * user.level / 5 + 2) * strength / defence / 50 + 2) * kLeastRoll;
		const double worth = kTurnWorth / std::max(1.0, std::ceil(foe.hp / aTurn)) + user.pp.at(slot);
		return user.pp.at(slot) <= kKeptPp && onlyForGhosts(user, slot) ? worth * kKeptWorth : worth;
	}
	if (strength <= 0 || user.level < foe.level + kFarAbove) {
		return strength;
	}
	// The strong move, with its few PP, is kept for a foe that needs it.
	return user.pp.at(slot) + (against >= kPlainScore ? kNotResisted : 0);
}

// Whether of the user's moves only this one touches a Ghost.
bool StoryWalk::onlyForGhosts(const sim::battle::Battler &user, std::size_t slot) const {
	const auto &data = game_->battleData();
	constexpr std::array kGhost{std::to_underlying(sim::battle::Type::Ghost), std::to_underlying(sim::battle::Type::Ghost)};
	const auto touchesGhosts = [&](std::uint16_t move) {
		return move != 0 && data.moves.at(move).power != 0 &&
			   sim::battle::typeScore(data.moves.at(move).type, kGhost, data.types, kPlainScore) != 0;
	};
	return touchesGhosts(user.moves.at(slot)) && std::ranges::count_if(user.moves, touchesGhosts) == 1;
}

bool StoryWalk::touches(const sim::battle::Battler &user, const sim::battle::Battler &foe) const {
	return std::ranges::any_of(std::array<std::size_t, 4>{0, 1, 2, 3}, [&](std::size_t slot) { return score(user, foe, slot, false) > 0; });
}

std::optional<std::uint8_t> StoryWalk::slotFor(const sim::battle::Battler &member, std::uint16_t move) const {
	std::size_t least = 0;
	for (std::size_t slot = 1; slot < member.moves.size(); ++slot) {
		if (worth(member, member.moves[slot]) < worth(member, member.moves[least])) {
			least = slot;
		}
	}
	if (worth(member, move) <= worth(member, member.moves[least])) {
		return std::nullopt;
	}
	return static_cast<std::uint8_t>(least);
}

Result<void> StoryWalk::evolve() {
	if (auto done = game_->evolve(); !done) {
		return done;
	}
	for (;;) {
		auto offer = game_->evolutionMove();
		if (!offer) {
			return std::unexpected(offer.error());
		}
		if (!*offer) {
			return game_->endEvolution();
		}
		if (!(*offer)->learnt) {
			const auto &wild = game_->wild();
			const auto &member = wild.party.at(wild.evolving->member);
			if (auto done = game_->answerEvolutionMove(slotFor(member, (*offer)->move)); !done) {
				return done;
			}
		}
	}
}

// A turn against a trainer, for the log, before it is played.
std::string StoryWalk::toldTurn(const sim::wild::Choice &choice) const {
	const auto &me = game_->wild().battle->battlers.at(0), &foe = game_->wild().battle->battlers.at(1);
	const std::string what = choice.kind == sim::wild::Choice::Kind::Switch ? std::format("member {} in", choice.member)
							 : choice.kind == sim::wild::Choice::Kind::Item ? std::format("item {}", choice.item)
																			: std::format("move {}", me.moves.at(choice.slot));
	return std::format("    turn: species {}, HP {}/{}, against {}, level {}, HP {}/{}: {}", me.species, me.hp, me.maxHp, foe.species,
					   foe.level, foe.hp, foe.maxHp, what);
}

// A choice the battle refuses is not made again in that turn: the next best is tried, then another member, then
// running. When none is taken, only something not made can be the cause, and play leaves the battle, as pt_play does.
Result<void> StoryWalk::fight() {
	const auto &wild = game_->wild();
	std::vector<sim::wild::Choice> choices;
	// The members that can come in; with a foe, only those with a move that does something to it.
	const auto switches = [&](const sim::battle::Battler *against) {
		for (std::uint8_t m = 0; m < wild.party.size(); ++m) {
			if (m != wild.fighting && sim::battle::able(wild.party[m]) && (against == nullptr || touches(wild.party[m], *against))) {
				choices.push_back({.kind = sim::wild::Choice::Kind::Switch, .member = m});
			}
		}
	};
	if (sim::wild::waiting(wild)) {
		switches(nullptr);
	} else {
		const auto &me = wild.battle->battlers.at(0), &foe = wild.battle->battlers.at(1);
		const bool run = wild.trainer == 0 && weak();
		if (run) {
			choices.push_back({.kind = sim::wild::Choice::Kind::Run});
		}
		if (wild.trainer != 0 && wild.fighting == 0 && me.hp * kHurtPart < me.maxHp && holds(medicine_)) {
			choices.push_back({.kind = sim::wild::Choice::Kind::Item, .member = 0, .item = medicine_});
		}
		if (wild.trainer == 0 && std::ranges::contains(prey_, foe.species) && holds(ball_)) {
			choices.insert(choices.begin(), {.kind = sim::wild::Choice::Kind::Item, .item = ball_});
		}
		std::array<std::uint8_t, 4> slots{0, 1, 2, 3};
		std::ranges::stable_sort(slots, std::greater{}, [&](std::uint8_t slot) { return score(me, foe, slot, wild.trainer != 0); });
		if (score(me, foe, slots[0], wild.trainer != 0) <= 0) {
			switches(&foe);
		}
		for (const std::uint8_t slot : slots) {
			choices.push_back({.slot = slot});
		}
		switches(nullptr);
		if (wild.trainer == 0 && !run) {
			choices.push_back({.kind = sim::wild::Choice::Kind::Run});
		}
	}
	std::string why = "no choice";
	for (std::size_t k = 0; k < choices.size(); ++k) {
		const std::string told = wild.trainer != 0 ? toldTurn(choices[k]) : std::string();
		const std::uint32_t turnsBefore = wild.battle->turns;
		auto turn = game_->choose(choices[k]);
		// Held by Mean Look or a trapping ability, a run takes no turn, and the same choice would be asked for ever.
		const bool barred = choices[k].kind == sim::wild::Choice::Kind::Run && wild.battle && wild.battle->turns == turnsBefore;
		if (turn && !barred) {
			if (!told.empty()) {
				say(told);
			}
			return {};
		}
		if (k == 0) {
			why = turn ? "the run is barred" : turn.error().message;
		}
	}
	note("battle left: " + why);
	return game_->leaveBattle();
}

Result<void> StoryWalk::fightDouble() {
	const auto &state = *game_->doubles();
	if (state.replacing != sim::battle::kNoBattler) {
		for (std::uint8_t m = 0; m < game_->wild().party.size(); ++m) {
			if (game_->replaceDouble(m)) {
				return {};
			}
		}
		return std::unexpected(Error{"a double battle waits for a member and takes none"});
	}
	struct Pick {
		double score;
		sim::battle::Choice choice;
	};
	const auto picks = [&](std::size_t mine) {
		std::vector<Pick> out;
		for (const std::uint8_t foe : {std::uint8_t{1}, std::uint8_t{3}}) {
			if (state.battlers.at(foe).hp == 0) {
				continue;
			}
			for (std::uint8_t slot = 0; slot < 4; ++slot) {
				sim::battle::Choice choice{};
				choice.slot = slot;
				choice.target = foe;
				out.push_back({score(state.battlers.at(mine), state.battlers.at(foe), slot, game_->wild().trainer != 0), choice});
			}
		}
		std::ranges::stable_sort(out, std::greater{}, &Pick::score);
		if (!out.empty() && out.front().score <= 0) {
			const auto &party = game_->wild().party;
			for (std::uint8_t m = 0; m < party.size(); ++m) {
				const bool can = std::ranges::any_of(std::array{1, 3}, [&](int foe) {
					const auto &them = state.battlers.at(static_cast<std::size_t>(foe));
					return them.hp != 0 && touches(party[m], them);
				});
				if (sim::battle::able(party[m]) && can) {
					sim::battle::Choice in{};
					in.switchTo = m;  // refused for a member that is out already
					out.insert(out.begin(), {0, in});
				}
			}
		}
		return out;
	};
	auto first = picks(0);
	const auto second = picks(2);
	if (state.kind == sim::battle::Kind::Wild) {
		first.insert(weak() ? first.begin() : first.end(), {0, {.run = true}});
	}
	const auto told = [](const sim::battle::Choice &c) {
		return c.run ? "runs" : c.switchTo ? std::format("member {} in", *c.switchTo) : std::format("move {} at {}", c.slot, c.target);
	};
	const bool alone = state.multi;  // battler 2 is the companion's; the turn may end the battle and `state` with it
	std::string why = "no choice";
	for (const Pick &a : first) {
		for (const Pick &b : second) {
			auto turn = game_->chooseDouble({a.choice, b.choice});
			if (turn) {
				say(std::format("    turn: {}{}", told(a.choice), alone ? "" : "; " + told(b.choice)));
				return {};
			}
			why = turn.error().message;
		}
	}
	note("double battle left: " + why);
	return game_->leaveBattle();
}

}  // namespace pt::apps
