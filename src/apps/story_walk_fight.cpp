// The walk's battles (docs/design/story-walk.md, Battles): one rule picks every move, from what the player sees.
#include <algorithm>
#include <format>
#include <limits>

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

// By what a player sees: the foe's species gives its types; its stats are not looked at.
double StoryWalk::score(const sim::battle::Battler &user, const sim::battle::Battler &foe, std::size_t slot) const {
	const auto &data = game_->battleData();
	const std::uint16_t move = user.moves.at(slot);
	if (move == 0 || move >= data.moves.size() || user.pp.at(slot) == 0) {
		return -1;
	}
	const auto &m = data.moves[move];
	const double hit = m.kind == 1 ? user.spAttack : user.attack;
	return powerOf(m) * sureOf(m) * (std::ranges::contains(user.types, m.type) ? kSameType : 1.0) * hit *
		   sim::battle::typeScore(m.type, foe.types, data.types, kPlainScore) / kPlainScore;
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

// A choice the battle refuses is not made again in that turn: the next best is tried, then another member, then
// running. When none is taken, only something not made can be the cause, and play leaves the battle, as pt_play does.
Result<void> StoryWalk::fight() {
	const auto &wild = game_->wild();
	std::vector<sim::wild::Choice> choices;
	const auto switches = [&] {
		for (std::uint8_t m = 0; m < wild.party.size(); ++m) {
			if (m != wild.fighting && sim::battle::able(wild.party[m])) {
				choices.push_back({.kind = sim::wild::Choice::Kind::Switch, .member = m});
			}
		}
	};
	if (sim::wild::waiting(wild)) {
		switches();
	} else {
		const auto &me = wild.battle->battlers.at(0), &foe = wild.battle->battlers.at(1);
		const bool run = wild.trainer == 0 && weak();
		if (run) {
			choices.push_back({.kind = sim::wild::Choice::Kind::Run});
		}
		std::array<std::uint8_t, 4> slots{0, 1, 2, 3};
		std::ranges::stable_sort(slots, std::greater{}, [&](std::uint8_t slot) { return score(me, foe, slot); });
		for (const std::uint8_t slot : slots) {
			choices.push_back({.slot = slot});
		}
		switches();
		if (wild.trainer == 0 && !run) {
			choices.push_back({.kind = sim::wild::Choice::Kind::Run});
		}
	}
	std::string why = "no choice";
	for (std::size_t k = 0; k < choices.size(); ++k) {
		auto turn = game_->choose(choices[k]);
		if (turn) {
			return {};
		}
		if (k == 0) {
			why = turn.error().message;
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
				out.push_back({score(state.battlers.at(mine), state.battlers.at(foe), slot), choice});
			}
		}
		std::ranges::stable_sort(out, std::greater{}, &Pick::score);
		return out;
	};
	const auto first = picks(0), second = picks(2);
	std::string why = "no choice";
	for (const Pick &a : first) {
		for (const Pick &b : second) {
			auto turn = game_->chooseDouble({a.choice, b.choice});
			if (turn) {
				return {};
			}
			why = turn.error().message;
		}
	}
	note("double battle left: " + why);
	return game_->leaveBattle();
}

}  // namespace pt::apps
