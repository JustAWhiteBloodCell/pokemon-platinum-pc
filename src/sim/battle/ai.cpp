#include "sim/battle/ai_internal.h"
#include "sim/battle/effects.h"
#include "sim/battle/play_on.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <vector>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

// Flag 7's Helping Hand at the AI's partner: a draw while the partner's HP is above half (battle-moves.md,
// Helping Hand).
constexpr std::uint8_t kHelpOdds = 64;
constexpr std::uint32_t kHelpHealthy = 50;

// Flag 7's Acupressure at the AI's partner: the HP bands and the second draw's threshold (battle.md,
// Acupressure).
constexpr std::uint32_t kPressLowHp = 51, kPressHighHp = 90;
constexpr std::uint8_t kPressOdds = 80;

// ORed into the trainer's flags in a double battle (battle-doubles.md, Double battles: the AI).
constexpr std::uint32_t kDoubleFlag = aiFlag::mask(aiFlag::Bit::Strongest);
// The values the AI draws before a target's scores and before each target's (battle-doubles.md, Double
// battles: the AI).
constexpr std::size_t kAiValues = 4;

Result<Aim> bestAgainst(BattleState &state, std::uint8_t battler, std::uint8_t i, const Data &data) {
	const Battler &self = state.battlers[battler];
	const std::uint8_t ally = battler ^ 2u;
	// The second battler of a one-trainer double reads no flags of the trainer's (battle-doubles.md, Double
	// battles: the AI); against two trainers each AI battler reads its own trainer's (battle-doubles.md, Multi
	// battles).
	const std::array<std::uint32_t, 4> trainerFlags{0, state.aiFlags, state.partnerFlags,
	                                                twoFoes(state) ? state.secondFlags : 0};
	const std::uint32_t flags = trainerFlags[battler] | kDoubleFlag;
	auto scored = scoreMoves(state.rng, self, state.battlers[i], flags, state.turns, data,
	                         standing(state, ally) ? &state.battlers[ally] : nullptr, &state.battlers[i ^ 2u],
	                         lastingFor(state, battler, i));
	if (!scored) {
		return std::unexpected(scored.error());
	}
	const int top = *std::max_element(scored->begin(), scored->end());
	std::array<std::uint8_t, 4> tied{};
	std::uint8_t count = 0;
	for (std::uint8_t s = 0; s < 4; ++s) {
		if ((*scored)[s] == top && self.moves[s] != 0) {
			tied[count++] = s;
		}
	}
	if (count == 0) {
		return fail("battle: the trainer's battler has no move");
	}
	if (top < 0) {
		// The game keeps each target's best as an unsigned byte (battle-doubles.md, Double battles: the AI).
		if (auto r = unmeasured(data, "battle: the trainer AI with a best score below 0 is not measured"); !r) {
			return std::unexpected(r.error());
		}
	}
	return Aim{.slot = tied[static_cast<std::size_t>(state.rng.next() % count)], .score = std::max(top, 0)};
}

// Flag 7's terms at the AI's own partner (battle.md: Helping Hand; Acupressure); any other move takes -30.
using AllyTerm = Result<int> (*)(Lcg &rng, const Battler &partner);

Result<int> helpTerm(Lcg &rng, const Battler &partner) {
	if (hpPercent(partner) <= kHelpHealthy) {
		return fail("battle: the trainer AI's Helping Hand at a partner at half its HP or less is not "
		            "measured");
	}
	return (rng.next() & kChanceMask) >= kHelpOdds ? score::kHelpWell : score::kHelpPoorly;
}

// Acupressure: -30 with a stage of the partner at +6; else by its HP: below 51%, -1; above 90%, one draw;
// between, a first draw that must pass before the second.
Result<int> pressTerm(Lcg &rng, const Battler &partner) {
	if (partner.ability == Ability::Simple) {
		return fail("battle: the trainer AI's Acupressure at a Simple partner is not measured");
	}
	const auto stages = std::span(partner.stages).subspan(Attack);
	if (std::ranges::any_of(stages, [](std::uint8_t st) { return st == kMaxStage; })) {
		return score::kAllyMove;
	}
	const std::uint32_t hp = hpPercent(partner);
	if (hp < kPressLowHp) {
		return score::kPressLow;
	}
	if (hp <= kPressHighHp && (rng.next() & kChanceMask) < kHalfOdds) {
		return 0;
	}
	return (rng.next() & kChanceMask) >= kPressOdds ? score::kPressWell : 0;
}

constexpr std::array<std::pair<MoveId, AllyTerm>, 2> kAllyTerms{
	{{MoveId::HelpingHand, helpTerm}, {MoveId::Acupressure, pressTerm}}};

// The AI's best move at its own partner (battle.md: Double battles: the AI; Helping Hand): each slot at 100
// with flag 7's term, slot by slot, then the tie-break. With no move of its own term there, no draw but the
// tie-break and no best kept. A best below 100 is not kept.
Result<Aim> allyBest(BattleState &state, std::uint8_t battler) {
	const Battler &self = state.battlers[battler];
	const Battler &partner = state.battlers[battler ^ 2u];
	const auto termOf = [](std::uint16_t move) {
		return std::ranges::find_if(kAllyTerms, [&](const auto &row) { return move == raw(row.first); });
	};
	if (std::ranges::none_of(self.moves, [&](std::uint16_t m) { return termOf(m) != kAllyTerms.end(); })) {
		state.rng.next();  // the tie-break
		return Aim{.slot = 0, .score = score::kEmpty};
	}
	const std::array<std::uint32_t, 4> trainerFlags{0, state.aiFlags, state.partnerFlags,
	                                                twoFoes(state) ? state.secondFlags : 0};
	if ((trainerFlags[battler] & ~aiFlag::mask(aiFlag::Bit::Basic)) != 0 || state.taunted[battler] != 0 ||
	    state.disabled[battler] != 0) {
		return fail("battle: the trainer AI at its partner is not measured past flags 0 and 7");
	}
	std::array<int, 4> scores{};
	for (std::size_t s = 0; s < scores.size(); ++s) {
		if (self.moves[s] == 0) {
			scores[s] = score::kEmpty;
			continue;
		}
		const auto *term = termOf(self.moves[s]);
		if (term == kAllyTerms.end()) {
			scores[s] = score::kUsable + score::kAllyMove;
			continue;
		}
		auto change = term->second(state.rng, partner);
		if (!change) {
			return std::unexpected(change.error());
		}
		scores[s] = score::kUsable + *change;
	}
	const int top = *std::max_element(scores.begin(), scores.end());
	std::array<std::uint8_t, 4> tied{};
	std::uint8_t count = 0;
	for (std::uint8_t s = 0; s < 4; ++s) {
		if (scores[s] == top && self.moves[s] != 0) {
			tied[count++] = s;
		}
	}
	const auto pick = tied[static_cast<std::size_t>(state.rng.next() % count)];
	return Aim{.slot = pick, .score = top >= score::kUsable ? top : score::kEmpty};
}

// A wild battler's choice beside another (battle-doubles.md, Two wild Pokémon beside a companion): its slot, then for a
// move at one chosen battler a foe drawn as Metronome's is.
Result<Choice> chooseWild(BattleState &state, std::uint8_t battler, const Data &data) {
	const auto slot = wildSlot(state, battler, data);
	if (!slot) {
		return std::unexpected(slot.error());
	}
	const std::uint16_t move = *slot == kStruggleSlot ? std::uint16_t{0} : state.battlers[battler].moves[*slot];
	const Target aim = move != 0 && move < data.moves.size() ? static_cast<Target>(data.moves[move].target) : Target::User;
	switch (aim) {
	case Target::Chosen:
		return Choice{.slot = *slot, .target = pickFoe(state, battler)};
	case Target::User:
	case Target::UserSide:
	case Target::UserOrAlly:
	case Target::Field:
	case Target::Varies:
		return Choice{.slot = *slot, .target = battler};
	default:
		return Choice{.slot = *slot, .target = standing(state, 2) ? std::uint8_t{2} : std::uint8_t{0}};
	}
}

Result<Choice> chooseEnemy(BattleState &state, std::uint8_t battler, const Data &data) {
	const bool partner = state.multi && battler == 2;
	if (state.count != 4 || (battler % 2 == 0 && !partner) || !standing(state, battler)) {
		return fail(std::format("battle: battler {} is not a standing AI battler", battler));
	}
	if (auto r = unblocked(state, battler); !r && !past(data, r.error())) {
		return std::unexpected(r.error());
	}
	if (state.kind == Kind::Wild && !partner) {
		return chooseWild(state, battler, data);
	}
	if (struggles(state.battlers[battler]) || heldToSpent(state.battlers[battler], state.chosen[battler], data.holds)) {
		return Choice{.slot = kStruggleSlot, .target = 0};  // no draw; its foe is drawn as it moves (battle-moves.md, Struggle)
	}
	state.rng.next();  // the foe pick; the choice does not read it
	for (std::size_t i = 0; i < kAiValues; ++i) {
		state.rng.next();
	}
	std::array<int, 4> best{score::kEmpty, score::kEmpty, score::kEmpty, score::kEmpty};
	std::array<std::uint8_t, 4> bestSlot{};
	for (std::uint8_t i = 0; i < 4; ++i) {
		if (i == battler || !standing(state, i)) {
			continue;
		}
		for (std::size_t k = 0; k < kAiValues; ++k) {
			state.rng.next();
		}
		if (i == (battler ^ 2u)) {
			auto aim = allyBest(state, battler);
			if (!aim && !past(data, aim.error())) {
				return std::unexpected(aim.error());
			}
			bestSlot[i] = aim ? aim->slot : std::uint8_t{0};
			best[i] = aim ? aim->score : score::kEmpty;
			continue;
		}
		auto aim = bestAgainst(state, battler, i, data);
		if (!aim) {
			return std::unexpected(aim.error());
		}
		bestSlot[i] = aim->slot;
		best[i] = aim->score;
	}
	const int top = *std::max_element(best.begin(), best.end());
	std::array<std::uint8_t, 4> tied{};
	std::uint8_t count = 0;
	for (std::uint8_t i = 0; i < 4; ++i) {
		if (best[i] == top && top >= 0) {
			tied[count++] = i;
		}
	}
	if (count == 0) {
		return fail("battle: the trainer's battler has no foe standing");
	}
	const std::uint8_t target = tied[static_cast<std::size_t>(state.rng.next() % count)];
	if (target % 2 != battler % 2) {
		see(state, target);  // after the pick, and only a foe's (battle.md, The AI's seen moves)
	}
	const std::uint16_t chosen = state.battlers[battler].moves[bestSlot[target]];
	const bool self = chosen < data.moves.size() && selfAimed(state.battlers[battler], data.moves[chosen]);
	// A move at the user or its partner, picked at a foe, is aimed at the user (battle-moves.md,
	// Acupressure).
	const bool foeAimed = chosen < data.moves.size() && data.moves[chosen].target == Target::UserOrAlly &&
	                      target % 2 != battler % 2;
	return Choice{.slot = bestSlot[target], .target = self || foeAimed ? battler : target};
}

}  // namespace pt::sim::battle
