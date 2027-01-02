// Trainer AI: the trainer's switch-out tests and its next Pokémon (battle.md, The trainer's switch-out
// test; The trainer's next Pokémon).

#include "sim/battle/ai_internal.h"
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

// The switch-out test's numbers (battle.md, The trainer's switch-out test): moves that cannot touch, 1 in 3 going on
// to the absorbing-ability test, 9 in 10 staying in for each super-effective move, the stages raised that keep it
// in, and test h's 1 in 2 for an immune reserve and 1 in 3 for a resisting one.
constexpr int kUselessMoves = 2;
constexpr const char *kTouchesNone = "battle: the trainer's switch as no move of its own touches an opponent is not played";
constexpr std::uint32_t kStrongOdds = 3, kEvenOdds = 2;  // test c: 2 in 3 for a strong move, 1 in 2 for a neutral one
constexpr std::uint32_t kAbsorbOdds = 3, kStayOdds = 10, kImmuneOdds = 2, kResistOdds = 3;
constexpr int kRaisedStages = 4;

// What the switch-out test does not play: the opponent's and the reserves' abilities and items that change it.
Result<void> switchMeasured(const Battler &self, const Battler &target, std::span<const Battler> reserves,
                            const Data &data) {
	const Ability blocking[] = {Ability::ShadowTag, Ability::ArenaTrap, Ability::WonderGuard,
	                            Ability::Normalize};
	const bool steel = self.types[0] == Type::Steel || self.types[1] == Type::Steel;
	if (std::ranges::any_of(blocking, [&](Ability a) { return target.ability == a; }) ||
	    (target.ability == Ability::MagnetPull && steel)) {
		return fail(std::format("battle: the trainer's switch-out test against ability {} is not measured",
		                        target.ability));
	}
	for (const Battler &r : reserves) {
		if (!holdPlayed(r.item, data) || r.ability == Ability::WonderGuard ||
		    r.ability == Ability::Normalize) {
			return fail("battle: the trainer's switch-out test with a reserve holding an item, or with "
			            "Wonder Guard or Normalize, is not measured");
		}
	}
	return {};
}

// Whether the opponent's Levitate meets a Ground move in the switch-out test: such a move is not super effective, and
// one of the battler's own is not one that cannot touch either (battle.md, The trainer's switch-out test).
bool hovers(const Battler &user, const Move &m, const Battler &target, bool gravity) {
	return m.type == Type::Ground && target.ability == Ability::Levitate && user.ability != Ability::MoldBreaker &&
	       !gravity && (target.moveEffects & kRooted) == 0;
}

// A move as the switch-out test reads it against an opponent: its effectiveness flags.
std::uint8_t testFlags(const Move &m, const Battler &self, const Battler &target, bool gravity, const Data &data) {
	const Move used = hidden(m, self);
	return hovers(self, used, target, gravity) ? std::uint8_t{0} : effectFlags(used.type, target.types, data.types);
}

// Test c's gate (battle.md, The trainer's switch-out test): two or more damaging moves, none of which touches any of the
// opponents. One that is out counts as touched.
Result<bool> touchesNone(const Battler &self, std::span<const Battler *const> opponents, bool gravity, const Data &data) {
	int useless = 0;
	for (const std::uint16_t id : self.moves) {
		if (id == 0) {
			continue;
		}
		auto m = moveOf(data, id);
		if (!m) {
			return std::unexpected(m.error());
		}
		if ((*m)->power == 0) {
			continue;
		}
		for (const Battler *o : opponents) {
			if (o->hp == 0 || (testFlags(**m, self, *o, gravity, data) & noneFlag) == 0) {
				return false;
			}
		}
		++useless;
	}
	return useless >= kUselessMoves;
}

// Test c: a reserve with a super-effective move, then one with a neutral move, each such move drawing once for each
// opponent read. A single battle reads its one opponent twice.
Result<Decision> usefulReserve(BattleState &state, const Battler &target, std::span<const Battler> reserves, const Data &data) {
	constexpr int kReads = 2;
	for (const bool strong : {true, false}) {
		for (std::size_t r = 0; r < reserves.size(); ++r) {
			for (const std::uint16_t id : reserves[r].moves) {
				if (id == 0) {
					continue;
				}
				auto m = moveOf(data, id);
				if (!m) {
					return std::unexpected(m.error());
				}
				const std::uint8_t flags = testFlags(**m, reserves[r], target, state.gravity != 0, data);
				if ((*m)->power == 0 || (strong ? (flags & superFlag) == 0 : flags != 0)) {
					continue;
				}
				for (int read = 0; read < kReads; ++read) {
					if (strong ? state.rng.next() % kStrongOdds != kStrongOdds - 1 : state.rng.next() % kEvenOdds == 0) {
						return Decision{r};
					}
				}
			}
		}
	}
	return Decision{};
}

// Which moves are super effective against the opponent.
Result<std::array<bool, 4>> effectiveMoves(const Battler &self, const Battler &target, bool gravity, const Data &data) {
	std::array<bool, 4> effective{};
	for (std::size_t s = 0; s < self.moves.size(); ++s) {
		if (self.moves[s] == 0) {
			continue;
		}
		auto m = moveOf(data, self.moves[s]);
		if (!m) {
			return std::unexpected(m.error());
		}
		effective[s] = (testFlags(**m, self, target, gravity, data) & superFlag) != 0;
	}
	return effective;
}

std::unexpected<Error> afterPlayerSwitch() {
	return fail("battle: the trainer's switch-out test after the player's switch is not measured");
}

// The absorbing-ability test: with a super-effective move, 1 in 3 goes on; then a reserve whose ability absorbs the
// last move's type comes in on an odd draw.
Result<Decision> absorbTest(BattleState &state, const Battler &self, std::span<const Battler> reserves, const Move *last,
                            bool any) {
	const bool absorber = std::ranges::any_of(reserves, [](const Battler &r) {
		return r.ability == Ability::VoltAbsorb || r.ability == Ability::WaterAbsorb || r.ability == Ability::FlashFire;
	});
	if ((any && state.rng.next() % kAbsorbOdds != 0) || !absorber) {
		return Decision{};
	}
	if (state.count == kSides && state.lastMoveUnknown) {
		return afterPlayerSwitch();
	}
	struct Absorb {
		Type type;
		Ability ability;
	};
	constexpr std::array<Absorb, 3> absorbs{
		{{Type::Fire, Ability::FlashFire}, {Type::Water, Ability::WaterAbsorb}, {Type::Electric, Ability::VoltAbsorb}}};
	const auto found = last == nullptr ? absorbs.end()
	                                   : std::ranges::find_if(absorbs, [&](const Absorb &a) { return last->type == a.type; });
	if (found == absorbs.end() || self.ability == found->ability) {
		return Decision{};
	}
	for (std::size_t r = 0; r < reserves.size(); ++r) {
		if (reserves[r].ability == found->ability && (state.rng.next() & 1) == 1) {
			return Decision{r};
		}
	}
	return Decision{};
}

// The stay-in tests: each super-effective move keeps the battler in 9 times in 10 (test e needs a sleeping Pokémon,
// which no battle here has); test g, stages raised by 4 or more in all.
bool staysIn(BattleState &state, const Battler &self, const std::vector<bool> &effective) {
	for (const bool e : effective) {
		if (e && state.rng.next() % kStayOdds != 0) {
			return true;
		}
	}
	int raised = 0;
	for (const std::uint8_t stage : self.stages) {
		raised += stage > kNeutralStage ? stage - kNeutralStage : 0;
	}
	return raised >= kRaisedStages;
}

// The effectiveness flags of the last move against a reserve: the chart's, with no effect where Levitate
// meets a Ground move (battle.md, The trainer's switch-out test: effectiveness flags).
std::uint8_t reserveFlags(const Move &last, const Battler &reserve, const Data &data) {
	if (last.type == Type::Ground && reserve.ability == Ability::Levitate) {
		return noneFlag;
	}
	return effectFlags(last.type, reserve.types, data.types);
}

// Test h: a reserve that takes the last move with no effect (1 in 2), then one that resists it (1 in 3), and has a
// move super effective against `target`, the one that used it.
Result<Decision> resistTest(BattleState &state, const Battler &target, std::span<const Battler> reserves, const Move *last,
                            const Data &data) {
	std::vector<std::array<bool, 4>> hits;
	bool hitter = false;
	for (const Battler &r : reserves) {
		std::array<bool, 4> h{};
		for (std::size_t k = 0; k < r.moves.size(); ++k) {
			if (r.moves[k] == 0) {
				continue;
			}
			auto m = moveOf(data, r.moves[k]);
			if (!m) {
				return std::unexpected(m.error());
			}
			h[k] = !hovers(r, **m, target, state.gravity != 0) && superEffective(**m, target, data.types);
			hitter = hitter || h[k];
		}
		hits.push_back(h);
	}
	if (hitter && state.count == kSides && state.lastMoveUnknown) {
		return afterPlayerSwitch();
	}
	if (!hitter || last == nullptr) {
		return Decision{};
	}
	struct Step {
		std::uint8_t flag;
		std::uint32_t odds;
	};
	for (const Step step : {Step{noneFlag, kImmuneOdds}, Step{weakFlag, kResistOdds}}) {
		for (std::size_t r = 0; r < reserves.size(); ++r) {
			if ((reserveFlags(*last, reserves[r], data) & step.flag) == 0) {
				continue;
			}
			for (const bool h : hits[r]) {
				if (h && state.rng.next() % step.odds == 0) {
					return Decision{r};
				}
			}
		}
	}
	return Decision{};
}

// Test 2's case, Perish Song about to end (battle.md, The trainer's switch-out test): at battler 1 it is a switch, and
// in a multi battle it is not measured.
bool perishing(const BattleState &state, std::uint8_t battler) {
	return (state.battlers[battler].moveEffects & kPerishing) != 0 && state.perish[battler] == 0;
}
Result<void> notPerishing(const BattleState &state, std::uint8_t battler) {
	if (perishing(state, battler)) {
		return fail("battle: the trainer AI's switch with Perish Song about to end is not measured");
	}
	return {};
}

// The trainer AI's test whether to switch out, before its move choice (battle.md, The trainer's switch-out test): its
// tests in the game's order, with their draws. The reserve it switches to, if it does.
Result<Decision> switchTest(BattleState &state, const Data &data) {
	const Battler &self = state.battlers[1], &target = state.battlers[0];
	const bool held = (self.condition & (kTrapTurns | kHeld)) != 0 || (self.moveEffects & kRooted) != 0;
	if (state.reserves == 0 || held) {
		return Decision{};  // held: no switch, and not the test's first step (battle-moves.md, Wrap and Bind)
	}
	const std::span<const Battler> reserves(state.reserve.data(), state.reserves);
	if (auto r = switchMeasured(self, target, reserves, data); !r) {
		return std::unexpected(r.error());
	}
	if (perishing(state, 1)) {
		auto next = nextMember(reserves, self, target, data);
		return next ? Result<Decision>{Decision{*next}} : std::unexpected(next.error());
	}
	const std::array<const Battler *, 1> only{&target};
	const auto none = touchesNone(self, only, state.gravity != 0, data);
	if (!none) {
		return std::unexpected(none.error());
	}
	if (*none) {
		if (auto chosen = usefulReserve(state, target, reserves, data); !chosen || *chosen) {
			return chosen;
		}
	}
	auto effective = effectiveMoves(self, target, state.gravity != 0, data);
	if (!effective) {
		return std::unexpected(effective.error());
	}
	// The last move used on the battler, for the absorbing-ability test and test h.
	const Move *last = nullptr;
	if (state.lastMove != 0) {
		auto m = moveOf(data, state.lastMove);
		if (!m) {
			return std::unexpected(m.error());
		}
		last = (*m)->power != 0 ? *m : nullptr;
	}
	auto absorbed = absorbTest(state, self, reserves, last, std::ranges::contains(*effective, true));
	if (!absorbed || *absorbed) {
		return absorbed;
	}
	if (staysIn(state, self, std::vector<bool>(effective->begin(), effective->end()))) {
		return Decision{};
	}
	return resistTest(state, target, reserves, last, data);
}

Result<std::optional<std::size_t>> multiSwitchCheck(BattleState &state, std::uint8_t battler, const Data &data) {
	const Battler &self = state.battlers[battler];
	const std::span<const Battler> reserves =
		battler == 1   ? std::span<const Battler>(state.reserve.data(), state.reserves)
		: battler == 2 ? std::span<const Battler>(state.partnerReserve.data(), state.partnerReserves)
		               : std::span<const Battler>(state.secondReserve.data(), state.secondReserves);
	if (reserves.empty() || (self.condition & kTrapTurns) != 0) {
		return Decision{};  // no member to switch to, or held: no draw
	}
	if (auto r = notPerishing(state, battler); !r) {
		return std::unexpected(r.error());
	}
	// The opponent across, then its partner, each only while standing (guess: across is battler - 1).
	const auto across = static_cast<std::uint8_t>(battler - 1);
	std::array<std::uint8_t, 2> opponents{across, static_cast<std::uint8_t>((across + 2) % state.battlers.size())};
	// Test c reads battlers 0 and 2 for each of the three, the partner too (battle.md, The trainer's switch-out test).
	const std::array<const Battler *, 2> read{&state.battlers[0], &state.battlers[2]};
	if (auto none = touchesNone(self, read, state.gravity != 0, data); !none || *none) {
		return none ? fail(kTouchesNone) : std::unexpected(none.error());
	}
	std::vector<bool> effective;
	for (const std::uint8_t o : opponents) {
		const Battler &opponent = state.battlers[o];
		if (opponent.hp == 0) {
			continue;
		}
		if (auto r = switchMeasured(self, opponent, reserves, data); !r) {
			return std::unexpected(r.error());
		}
		auto e = effectiveMoves(self, opponent, state.gravity != 0, data);
		if (!e) {
			return std::unexpected(e.error());
		}
		// Only moves with power count (guess: the type calculation gives a power-0 move no effectiveness bits;
		// Wurmple's String Shot drew nothing against Turtwig).
		for (std::size_t m = 0; m < e->size(); ++m) {
			(*e)[m] = (*e)[m] && self.moves[m] < data.moves.size() && data.moves[self.moves[m]].power != 0;
		}
		effective.insert(effective.end(), e->begin(), e->end());
	}
	const Move *last = nullptr;
	if (state.aimedLast[battler] != 0) {
		auto m = moveOf(data, state.aimedLast[battler]);
		if (!m) {
			return std::unexpected(m.error());
		}
		last = (*m)->power != 0 ? *m : nullptr;
	}
	auto absorbed = absorbTest(state, self, reserves, last, std::ranges::contains(effective, true));
	if (!absorbed || *absorbed || staysIn(state, self, effective)) {
		return absorbed;
	}
	return resistTest(state, state.battlers[state.aimedLastBy[battler]], reserves, last, data);
}

// The AI's choice with a move Imprison blocks is refused: the game leaves it out of the choice in a way not measured
// (battle-moves.md, Imprison).
Result<void> unblocked(const BattleState &state, std::uint8_t battler) {
	for (std::uint16_t m : state.battlers[battler].moves) {
		if (state.gravity != 0 && std::ranges::contains(kGrounded, m)) {
			return fail(std::format("battle: the AI's choice for battler {} with move {} barred by Gravity is not "
			                        "measured", battler, m));
		}
		if (m != 0 && imprisoned(state, battler, m)) {
			return fail(std::format("battle: the AI's choice for battler {} with move {} blocked by Imprison is not "
			                        "measured", battler, m));
		}
	}
	return {};
}

// What flag 0 reads of the lasting effects for `self` scoring against `target`.
void see(BattleState &state, std::uint8_t target) {
	const std::uint16_t move = state.used[target];
	auto &list = state.seen[target];
	if (move == 0 || std::ranges::contains(list, move)) {
		return;
	}
	if (auto *empty = std::ranges::find(list, std::uint16_t{0}); empty != list.end()) {
		*empty = move;
	}
}

// The members battler `b`'s trainer has left to send in; against two trainers each foe's own (battle-doubles.md, Two
// single trainers).
std::uint8_t reservesOf(const BattleState &state, std::uint8_t b) {
	if (b % kSides == 0) {
		return state.multi && b != 0 ? state.partnerReserves : state.playerReserves;
	}
	return twoFoes(state) && b != 1 ? state.secondReserves : state.reserves;
}

Lasting lastingFor(const BattleState &state, std::uint8_t self, std::uint8_t target) {
	return {.chanting = state.chant[self % 2] != 0, .targetLocked = state.locked[target] != 0,
	        .foreseeing = state.foreseeing[0] || state.foreseeing[1], .selfSpeed = state.compared[self],
	        .targetSpeed = state.compared[target], .partnerSpeed = state.compared[self ^ 2u],
	        .fallenPartner = state.count == 4 && !standing(state, self ^ 2u) ? &state.battlers[self ^ 2u] : nullptr,
	        .settled = state.arrived[self] != state.turns,
	        .targetTurnsIn = state.turns - state.arrived[target], .selfTurnsIn = state.turns - state.arrived[self],
	        .sports = sportsOn(std::span(state.battlers).first(state.count)),
	        .screened = {state.screens[self % kSides][kReflect] != 0, state.screens[self % kSides][kLightScreen] != 0},
	        .targetScreens = screensAt(state, target), .gravity = state.gravity != 0,
	        .guarded = state.safeguard[self % kSides] != 0, .targetGuarded = state.safeguard[target % kSides] != 0,
	        .misted = state.mist[self % kSides] != 0,
	        .winds = {state.tailwind[self % kSides] != 0, state.tailwind[target % kSides] != 0},
	        .weather = state.weather, .acting = weatherAt(state), .targetRocks = state.rocks[target % kSides],
	        .targetSpikes = state.toxicSpikes[target % kSides], .targetPlainSpikes = state.spikes[target % kSides],
	        .taunted = state.taunted[self] != 0, .disabled = state.disabled[self],
	        .targetEncored = state.encoreLeft[target] != 0, .targetDisabled = state.disableLeft[target] != 0,
	        .targetTaunted = state.taunted[target] != 0, .targetLast = state.used[target],
	        .selfUsed = state.used[self], .chosen = state.chosen[self], .selfProtects = state.protects[self],
	        .targetProtects = state.protects[target], .targetSeen = state.seen[target],
	        .targetShown = state.shownAbility[target],
	        .targetPartnerShown = state.count == 4 ? state.shownAbility[target ^ 2u] : std::uint8_t{0},
	        .nothingUsed = state.battleLast == 0, .stockpile = state.stockpile[self],
	        .usedItem = state.usedItem[self], .usedMoves = usedCount(state.usedMoves[self]),
	        .selfReserves = reservesOf(state, self),
	        .targetReserves = reservesOf(state, target),
	        .selfBench = self == 1 && state.count == 2 ? std::span<const Battler>(state.reserve.data(), state.reserves)
	                                                   : std::span<const Battler>{},
	        .selfFallen = self == 1 && state.count == 2 && state.enemyParty > state.reserves + 1};
}

// Every flag's rule is what battle_ai.py showed for moves of effects 0, 18 and 19; other effects are refused. When the
// switch-out test decides a switch, the reserve goes to `switchTo` and no move is chosen; without `switchTo` it is
// refused.
Result<std::uint8_t> chooseTrainer(BattleState &state, const Data &data, std::optional<std::size_t> *switchTo,
                                   std::optional<std::uint16_t> *itemUsed) {
	// `guess`: before the switch and item tests too (battle.md, The AI's seen moves)
	see(state, 0);
	const Lcg before = state.rng;
	auto tested = switchTest(state, data);
	if (!tested) {
		if (!past(data, tested.error())) {
			return std::unexpected(tested.error());
		}
		state.rng = before;
		tested = Decision{};  // with playing on it stays in
	}
	if (*tested) {
		if (switchTo == nullptr) {
			return fail("battle: the trainer switches its Pokémon out, which step plays");
		}
		*switchTo = *tested;
		return 0;
	}
	const bool bag = std::ranges::any_of(state.trainerItems, [](std::uint16_t item) { return item != 0; });
	if (bag && itemUsed == nullptr) {
		return fail("battle: the trainer's bag items, which step plays");
	}
	if (bag) {
		auto item = trainerItem(state, data);
		if (!item && !past(data, item.error())) {
			return std::unexpected(item.error());
		}
		if (item && *item) {
			*itemUsed = *item;
			return 0;  // no move: no draws
		}
	}
	return trainerMove(state, data);
}

Result<std::uint8_t> trainerMove(BattleState &state, const Data &data) {
	if (struggles(state.battlers[1]) || heldToSpent(state.battlers[1], state.chosen[1], data.holds)) {
		return kStruggleSlot;  // no move to score: no draw (battle-moves.md, Struggle)
	}
	for (int i = 0; i < 4; ++i) {
		state.rng.next();  // one per slot; nothing seen depended on them (battle.md, the trainer's draw 1)
	}
	auto scored = scoreMoves(state.rng, state.battlers[1], state.battlers[0], state.aiFlags, state.turns, data, nullptr,
	                         nullptr, lastingFor(state, 1, 0));
	if (!scored) {
		return std::unexpected(scored.error());
	}
	const std::array<int, 4> &score = *scored;
	const Battler &self = state.battlers[1];
	const int top = *std::max_element(score.begin(), score.end());
	std::array<std::uint8_t, 4> tied{};
	std::uint8_t count = 0;
	for (std::uint8_t s = 0; s < 4; ++s) {
		if (score[s] == top && self.moves[s] != 0) {
			tied[count++] = s;
		}
	}
	if (count == 0) {
		return fail("battle: the trainer has no move");
	}
	return tied[static_cast<std::size_t>(state.rng.next() % count)];
}

// The game keeps the pick's damage estimate in a byte, before the type steps and after them.
constexpr std::uint64_t kEstimateByte = 0xFF;
// And its type score (battle.md, The trainer's next Pokémon).
constexpr std::uint32_t kScoreByte = 0xFF;

// The damage the trainer's AI expects a move to deal (battle.md, The trainer's next Pokémon): the fainted battler's
// level, stats, stages and types, the opponent's, no random factor and no critical hit, kept in a byte.
std::uint32_t matchupEstimate(const Battler &attacker, const Battler &defender, const Move &move, const TypeTable &types) {
	if (move.type == Type::Ground && defender.ability == Ability::Levitate) {
		return 0;
	}
	const bool physical = move.kind == MoveKind::Physical;
	const std::uint64_t attack =
		staged(physical ? attacker.attack : attacker.spAttack, attacker.stages[physical ? Attack : SpAttack]);
	const std::uint64_t defence =
		staged(physical ? defender.defence : defender.spDefence, defender.stages[physical ? Defence : SpDefence]);
	std::uint64_t x = attack * move.power * (attacker.level * kLevelScale / kLevelShare + kLevelBase);
	x = ((defence == 0 ? 0 : x / defence) / kFormulaDivisor + kFormulaBase) & kEstimateByte;
	if (move.type == attacker.types[0] || move.type == attacker.types[1]) {
		x = x * kBoostTenths / kFactorUnit;
	}
	for (const auto &row : types.rows) {
		if (row.attacker == move.type && (row.defender == defender.types[0] || row.defender == defender.types[1])) {
			x = x * row.factor / kFactorUnit;
		}
	}
	return static_cast<std::uint32_t>(x & kEstimateByte);
}

// Phase 1 of the trainer's pick: the best type matchup that has a super effective move, if any.
std::optional<std::size_t> bestMatchup(std::span<const Battler> party, const std::vector<std::size_t> &left,
                                       const Battler &opponent, const Data &data) {
	std::vector<std::size_t> standing = left;
	while (!standing.empty()) {
		std::size_t best = 0;
		std::uint32_t bestScore = 0;
		for (std::size_t k = 0; k < standing.size(); ++k) {
			const Battler &b = party[standing[k]];
			// Kept in a byte: a single-typed member at four times scores 320, which reads 64.
			const std::uint32_t score = (typeScore(b.types[0], opponent.types, data.types, kNeutralScore) +
			                             typeScore(b.types[1], opponent.types, data.types, kNeutralScore)) &
			                            kScoreByte;
			if (k == 0 || score > bestScore) {
				best = k;
				bestScore = score;
			}
		}
		const Battler &b = party[standing[best]];
		for (const std::uint16_t m : b.moves) {
			if (m != 0 && superEffective(data.moves[m], opponent, data.types)) {
				return standing[best];
			}
		}
		standing.erase(standing.begin() + static_cast<std::ptrdiff_t>(best));
	}
	return std::nullopt;
}

// Phase 2 of the trainer's pick: the most damage from any one move; all 0 gives the first in order.
std::size_t mostDamage(std::span<const Battler> party, const std::vector<std::size_t> &left, const Battler &fainted,
                       const Battler &opponent, const Data &data) {
	std::size_t chosen = left.front();
	std::uint32_t most = 0;
	for (const std::size_t i : left) {
		for (const std::uint16_t m : party[i].moves) {
			const Move &move = data.moves[m];
			// Power 1 marks damage the formula does not give; status moves score nothing.
			if (m == 0 || move.kind > raw(MoveKind::Special) || move.power <= 1) {
				continue;
			}
			const std::uint32_t hit = matchupEstimate(fainted, opponent, move, data.types);
			if (hit > most) {
				most = hit;
				chosen = i;
			}
		}
	}
	return chosen;
}

Result<std::size_t> nextMember(std::span<const Battler> party, const Battler &fainted, const Battler &opponent,
                               const Data &data) {
	std::vector<std::size_t> left;
	for (std::size_t i = 0; i < party.size(); ++i) {
		if (party[i].hp > 0) {
			left.push_back(i);
		}
	}
	if (left.empty()) {
		return fail("battle: no member of the trainer's party can fight");
	}
	if (!holdPlayed(fainted.item, data) || !holdPlayed(opponent.item, data) || fainted.ability == Ability::Adaptability || fainted.ability == Ability::Normalize ||
	    fainted.stages[Attack] > kMaxStage || fainted.stages[SpAttack] > kMaxStage ||
	    opponent.stages[Defence] > kMaxStage || opponent.stages[SpDefence] > kMaxStage) {
		return fail("battle: the trainer's estimate with a held item, Adaptability, Normalize or a stage above 12 "
		            "is not played");
	}
	for (const Battler &b : party) {
		for (const std::uint16_t m : b.moves) {
			if (m >= data.moves.size()) {
				return fail(std::format("battle: move {} is not in the data", m));
			}
		}
	}
	if (const auto matched = bestMatchup(party, left, opponent, data)) {
		return *matched;
	}
	return mostDamage(party, left, fainted, opponent, data);
}

// A wild battler's move: one draw over the slots it can use (battle.md, The enemy's choice).
Result<std::uint8_t> wildSlot(BattleState &state, std::uint8_t battler, const Data &data) {
	const Battler &self = state.battlers[battler];
	if (state.taunted[battler] != 0 || state.disabled[battler] != 0 || (self.condition & kTormented) != 0) {
		if (auto r = unmeasured(data,
		    "battle: a taunted, disabled or tormented wild Pokémon's choice is not measured"); !r) {
			return std::unexpected(r.error());
		}
	}
	std::array<std::uint8_t, 4> slots{};
	std::uint8_t count = 0;
	const std::uint16_t only = heldTo(self, state.chosen[battler], data.holds);
	for (std::uint8_t s = 0; s < 4; ++s) {
		if (usable(self, s) && (only == 0 || self.moves[s] == only)) {
			slots[count++] = s;
		}
	}
	if (count == 0) {
		return kStruggleSlot;  // no draw (battle-moves.md, Struggle)
	}
	return slots[static_cast<std::size_t>(state.rng.next() % count)];
}

Result<std::uint8_t> chooseEnemy(BattleState &state, const Data &data) {
	if (auto r = unblocked(state, 1); !r && !past(data, r.error())) {
		return std::unexpected(r.error());
	}
	if (state.kind == Kind::Trainer) {
		return chooseTrainer(state, data, nullptr);
	}
	return wildSlot(state, 1, data);
}

}  // namespace pt::sim::battle
