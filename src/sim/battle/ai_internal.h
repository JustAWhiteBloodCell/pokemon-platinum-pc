#pragma once

// The trainer AI's own parts, shared by ai*.cpp and by nothing else (ai.h is the interface).

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "sim/battle/ai.h"

namespace pt::sim::battle {

using formats::move::Move;
using formats::move::TypeTable;

using Decision = std::optional<std::size_t>;

// What a flag's unit reads and writes: the battlers, the moves and their estimates, and the scores.
struct Scoring {
	Lcg &rng;
	const Battler &self, &target;
	const Battler *partner, *targetPartner;
	const Battler *fallenPartner;
	std::uint32_t turn;
	const Data &data;
	bool chanting, targetLocked, foreseeing, settled;
	std::uint32_t targetTurnsIn, selfTurnsIn;
	std::uint32_t sports;
	std::array<bool, 2> screened;
	Screens targetScreens;
	bool gravity;
	bool guarded, targetGuarded;
	bool misted;
	std::array<bool, 2> winds;
	Weather weather, acting;  // as Lasting has them
	bool targetRocks;
	std::uint8_t targetSpikes, targetPlainSpikes;
	bool targetEncored;
	bool targetDisabled;
	bool targetTaunted;
	std::uint16_t targetLast;
	std::uint16_t selfUsed;
	std::uint8_t selfProtects, targetProtects;
	std::array<std::uint16_t, 4> targetSeen;
	std::uint8_t targetShown, targetPartnerShown;
	bool nothingUsed;
	std::uint8_t stockpile;
	std::uint16_t usedItem;
	std::size_t usedMoves;
	std::uint8_t selfReserves, targetReserves;
	std::span<const Battler> selfBench;
	bool selfFallen;
	std::uint32_t selfSpeed, targetSpeed, partnerSpeed;
	std::array<const Move *, 4> moves{};
	std::array<Move, 4> own{};  // each slot's move as the AI reads it: Hidden Power's type and power (battle.md)
	std::array<std::uint16_t, 4> estimated{};
	std::uint16_t best = 0, strongest = 0;
	std::array<int, 4> score{};

	// A chance step on slot `s`: one draw, and `change` when it passes.
	bool chance(std::size_t s, std::uint8_t threshold, int change) {
		const bool passed = (rng.next() & kChanceMask) >= threshold;
		if (passed) {
			score[s] += change;
		}
		return passed;
	}
};

// The abilities the AI always knows: a load reads them with no draw (battle.md, The AI's ability guess).
inline constexpr std::array<Ability, 3> kAlwaysKnown{Ability::ShadowTag, Ability::MagnetPull, Ability::ArenaTrap};

using FlagUnit = Result<void> (*)(Scoring &, std::size_t slot, const Move &m);

// One foe's best move for a double battle's enemy battler: the top score, with ties broken by a draw.
struct Aim {
	std::uint8_t slot = 0;
	int score = 0;
};

using PartnerTerm = Result<int> (*)(const Battler *partner);

// Flag 7's status moves with a block of their own (battle.md: Follow Me; Gravity; Sandstorm; Sunny Day; Rain
// Dance and Hail).
using StatusTerm = Result<void> (*)(Scoring &, std::size_t slot);

// Flag 0's moves that cannot work, each with the test that says so and what it loses (battle.md: Teleport; Lucky
// Chant; Lock-On; Foresight; Mean Look; Haze; Future Sight; Imprison; Magnet Rise; Captivate). Future Sight's test comes after the chart's, which ends
// flag 0 at a type it cannot touch.
using UselessTest = bool (*)(const Scoring &, const Move &);

struct Useless {
	Effect effect;
	UselessTest test;
	int change = score::kUseless;
};

// The parts the AI files share (each is described where it is defined).
Result<std::uint16_t> estimate(const Battler &attacker, const Battler &defender, const Move &m,
                               const Data &data, const Screens &screens, Weather weather, bool doubles);
bool foresees(const Move &m);
bool aiDamaging(const Move &m);
bool fixedAmount(const Move &m);
std::uint32_t moveScore(const Scoring &c, const Move &m);
std::uint32_t boostedScore(const Scoring &c, const Move &m);
bool seedless(const Battler &b);
bool unestimated(const Move &m);
Result<std::uint16_t> aiEstimate(const Battler &attacker, const Battler &defender, const Move &m,
                                 const Data &data, std::uint32_t attackerSpeed, std::uint32_t defenderSpeed,
                                 const Screens &screens, Weather weather, bool doubles = false);
Result<void> switchMeasured(const Battler &self, const Battler &target, std::span<const Battler> reserves,
                            const Data &data);
Result<std::array<bool, 4>> effectiveMoves(const Battler &self, const Battler &target, const Data &data);
std::unexpected<Error> afterPlayerSwitch();
Result<Decision> absorbTest(BattleState &state, const Battler &self, std::span<const Battler> reserves,
                            const Move *last, bool any);
bool staysIn(BattleState &state, const Battler &self, const std::vector<bool> &effective);
std::uint8_t reserveFlags(const Move &last, const Battler &reserve, const Data &data);
Result<Decision> resistTest(BattleState &state, const Battler &target, std::span<const Battler> reserves, const Move *last,
                            const Data &data);
Result<Decision> switchTest(BattleState &state, const Data &data);
Result<void> unblocked(const BattleState &state, std::uint8_t battler);
Lasting lastingFor(const BattleState &state, std::uint8_t self, std::uint8_t target);
// The AI's decision adds `target`'s last move to the moves it has seen it use (battle.md, The AI's seen moves).
void see(BattleState &state, std::uint8_t target);
// The class of the target's last used move, physical for none (battle.md, The last move's class).
MoveKind lastKind(const Scoring &c);
// Flag 2's blocks of ai_expert_turns.cpp.
Result<void> scoreExpertTurns(Scoring &c, std::size_t s, const Move &m);
// Flag 2's blocks of ai_expert_moves.cpp: Lucky Chant, Flail, Miracle Eye, Foresight and Worry Seed.
Result<void> scoreMoveBlocks(Scoring &c, std::size_t s, const Move &m);
// Flag 2's order test: whether the target moves first (battle-moves.md, Payback).
bool targetFirst(Scoring &c, std::uint8_t first);
// Psycho Shift with no status of its own, or at a target that has one or cannot take it, its ability aside.
bool shiftWasted(const Scoring &c);
Result<void> scoreUTurn(Scoring &c, std::size_t s, const Move &m);
Result<void> scoreHealingWish(Scoring &c, std::size_t s);
std::uint32_t matchupEstimate(const Battler &attacker, const Battler &defender, const Move &move,
                              const TypeTable &types);
std::optional<std::size_t> bestMatchup(std::span<const Battler> party, const std::vector<std::size_t> &left,
                                       const Battler &opponent, const Data &data);
std::size_t mostDamage(std::span<const Battler> party, const std::vector<std::size_t> &left,
                       const Battler &fainted, const Battler &opponent, const Data &data);
std::uint32_t hpPercent(const Battler &b);
// Swift Swim or Hydration: flag 0's Rain Dance goes straight to its rain test (battle-moves.md, Rain Dance and Hail).
inline bool rainAbility(const Battler &b) {
	return b.ability == Ability::SwiftSwim || b.ability == Ability::Hydration;
}
std::uint32_t aiSpeed(const Battler &b, bool wind);
Result<void> measured(const Battler &self, const Battler &target, std::uint16_t id, const Move &m,
                      std::uint32_t flags, const Data &data, const Lasting &lasting);
Result<void> measuredStatMove(const Battler &self, const Battler &target, const Move &m, std::uint32_t flags);
bool hazeChangesNothing(const Scoring &c);
// Whether a penalty of the guess ended flag 0 for the move; and whether the target's species has two abilities.
Result<bool> guessAbilities(Scoring &c, std::size_t s, const Move &m);
bool twoAbilities(const Scoring &c);
Ability undrawnAbility(const Scoring &c);
void drawEstimates(Scoring &c, const Move &m);
Result<void> scoreBasic(Scoring &c, std::size_t s, const Move &m);
Result<void> scoreAttack(Scoring &c, std::size_t s, const Move &m);
void scoreWringOut(Scoring &c, std::size_t s, const Move &m);
void scoreMemento(Scoring &c, std::size_t s);
Result<void> scoreExpert(Scoring &c, std::size_t s, const Move &m);
Result<void> scoreSetup(Scoring &c, std::size_t s, const Move &m);
bool setupListed(std::uint16_t effect);  // in flag 3's list (battle.md, Flag 3)
bool riskyListed(std::uint16_t effect);  // in flag 4's list (battle.md, Flag 4)
Result<void> scoreStatus(Scoring &c, std::size_t s, const Move &m);
Result<int> dischargePartner(const Battler *partner);
Result<int> futureSightPartner(const Battler *partner);
Result<int> quakePartner(const Battler *partner);
Result<int> surfPartner(const Battler *partner);
Result<void> partnerTerm(Scoring &c, std::size_t s);
std::size_t followBand(const Battler *b);
Result<void> followTerm(Scoring &c, std::size_t s);
Result<bool> floats(const Scoring &c, const Battler *b, bool foe);
Result<void> gravityTerm(Scoring &c, std::size_t s);
Result<void> sandTerm(Scoring &c, std::size_t s);
Result<void> weatherTerm(Scoring &c, std::size_t s);
Result<void> scoreStrongest(Scoring &c, std::size_t s, const Move &m);
Result<void> scoreFlag9(Scoring &c, std::size_t s, const Move &);
Result<void> scoreSetupList(Scoring &c, std::size_t s, const Move &m);
Result<void> scoreNothing(Scoring &, std::size_t, const Move &);
Result<void> estimateAll(Scoring &c, const Battler *partner, std::uint32_t flags);
Result<Aim> bestAgainst(BattleState &state, std::uint8_t battler, std::uint8_t i, const Data &data);
Result<int> helpTerm(Lcg &rng, const Battler &partner);
Result<int> pressTerm(Lcg &rng, const Battler &partner);
Result<Aim> allyBest(BattleState &state, std::uint8_t battler);
constexpr std::array<std::pair<MoveId, PartnerTerm>, 5> kPartnerTerms{{{MoveId::Discharge, dischargePartner},
                                                                       {MoveId::FutureSight, futureSightPartner},
                                                                       {MoveId::Earthquake, quakePartner},
                                                                       {MoveId::Magnitude, quakePartner},
                                                                       {MoveId::Surf, surfPartner}}};

// The score steps of flags 2, 3, 5 and 10 (battle.md, Flag 2; Flag 3; Flag 5; Flag 10).
constexpr int kFavour = 2, kDisfavour = -2, kSlowerDrop = -3;
constexpr std::uint8_t kHalfOdds = 128, kFlag2Odds = 50, kSpeedOdds = 70, kAccuracyHurtOdds = 70, kAccuracyOdds = 100, kOwnAccuracyOdds = 80,
                       kSetupOdds = 80, kStatusOdds = 100, kResistedOdds = 64, kQuickOdds = 50, kSuperOdds = 100,
                       kFourTimesOdds = 64;


}  // namespace pt::sim::battle
