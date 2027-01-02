// Trainer AI: flag 7 and the other flags, the estimates the scoring needs, and the scores of a move set
// (battle.md, The enemy's choice).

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

constexpr std::array<std::pair<Effect, StatusTerm>, 6> kStatusTerms{{{Effect::FollowMe, followTerm},
                                                                     {Effect::Gravity, gravityTerm},
                                                                     {Effect::Sandstorm, sandTerm},
                                                                     {Effect::SunnyDay, weatherTerm},
                                                                     {Effect::RainDance, weatherTerm},
                                                                     {Effect::Hail, weatherTerm}}};

// The effects flag 10 favours (battle.md, Flag 10).
constexpr std::array<Effect, 12> kSetupListed{
	Effect::PutToSleep,          Effect::LowerAttack,         Effect::LowerDefence,
	Effect::LowerAccuracy,
	Effect::LowerEvasion,        Effect::Confuse,             Effect::HarshlyLowerAttack,
	Effect::HarshlyLowerDefence,
	Effect::HarshlyLowerSpeed,   Effect::HarshlyLowerSpDefence, Effect::Poison,         Effect::Paralyse};

// Flag 7: the strongest move, then effectiveness as 40 × the chart's factors (battle.md, Flag 7).
Result<void> scoreStrongest(Scoring &c, std::size_t s, const Move &m) {
	const auto partnerHelps = [&] {
		return c.partner != nullptr &&
		       std::ranges::find(c.partner->moves, raw(MoveId::HelpingHand)) != c.partner->moves.end();
	};
	// An Electric move but Discharge: -10 when the AI's own partner has Lightning Rod; for the target's partner -1, and
	// -8 more when it is Ground, only once the AI has been shown its Lightning Rod (battle-doubles.md, Lightning Rod).
	const auto rod = [](const Battler *b) { return b != nullptr && b->ability == Ability::LightningRod; };
	const auto grounded = [](const Battler *b) { return b->types[0] == Type::Ground || b->types[1] == Type::Ground; };
	// Storm Drain's terms for a Water move are not measured (battle-doubles.md, Lightning Rod).
	const auto drain = [](const Battler *b) { return b != nullptr && b->ability == Ability::StormDrain; };
	if (m.type == Type::Water && (drain(c.partner) || drain(c.targetPartner))) {
		return fail("battle: trainer AI flag 7 with a Water move beside Storm Drain is not measured");
	}
	if (m.type == Type::Electric && c.self.moves[s] != raw(MoveId::Discharge)) {
		if (c.targetPartner != nullptr && c.targetPartnerShown == raw(Ability::LightningRod)) {
			c.score[s] += score::kRodShown + (grounded(c.targetPartner) ? score::kRodGround : 0);
		}
		if (rod(c.partner)) {
			c.score[s] += score::kUseless;
		}
	}
	if (const auto *t = std::ranges::find_if(kStatusTerms, [&](const auto &row) { return m.effect == row.first; });
	    t != kStatusTerms.end()) {
		return t->second(c, s);
	}
	// A move the AI estimates at 0 goes the status moves' way, to the move list (battle-moves.md, Flail and
	// Reversal; Magnitude).
	if (statLowering(m) || !aiDamaging(m) || unestimated(m)) {
		return partnerTerm(c, s);
	}
	if (partnerHelps()) {
		// A move with an estimate gains, but for those of the move list or of a type with its own test, and fixed damage
		// (battle-moves.md, Helping Hand).
		const bool listed = std::ranges::any_of(kPartnerTerms, [&](const auto &row) {
			return c.self.moves[s] == raw(row.first);
		});
		const bool typed = m.type == Type::Electric || m.type == Type::Fire || m.type == Type::Water;
		c.score[s] += !listed && !typed && c.estimated[s] != 0 && !fixedAmount(m) ? score::kHelpedAttack : 0;
	}
	const std::uint32_t factor = boostedScore(c, m);
	const bool chart = !fixedAmount(m);
	if (chart && (factor == kHalfScore || factor == kQuarterScore)) {
		if (c.targetPartner == nullptr) {
			return fail("battle: trainer AI flag 7 with a resisted move outside a double battle is not measured");
		}
		// No draw for a knock-out, or with the target's ally at 0% of its HP.
		const bool allyGone = c.targetPartner->maxHp == 0 || hpPercent(*c.targetPartner) == 0;
		if (c.estimated[s] < c.target.hp && !allyGone) {
			c.chance(s, kResistedOdds, factor == kHalfScore ? -1 : -2);
		}
	}
	// The strongest move's bonus; without it, the super-effective one.
	const bool bonus =
		c.estimated[s] == c.strongest && c.chance(s, m.effect == Effect::PriorityDamage ? kQuickOdds : kHalfOdds, 1);
	if (!bonus && chart && (factor == kDoubleScore || factor == kFourTimesScore)) {
		c.chance(s, factor == kDoubleScore ? kSuperOdds : kFourTimesOdds, 1);
	}
	return partnerTerm(c, s);
}

// Flag 9: every move gains (battle.md, The enemy's choice).
Result<void> scoreFlag9(Scoring &c, std::size_t s, const Move &) {
	c.score[s] += score::kFlag9;
	return {};
}

// Flag 4: the effects of its list, raw (battle.md, Flag 4).
constexpr std::array<std::uint16_t, 25> kRiskyListed{1,   7,   9,   38,  43,  49,  83,  88,  89,  98,  118, 120, 122,
                                                     140, 142, 144, 170, 185, 199, 219, 226, 227, 230, 241, 248};
bool riskyListed(std::uint16_t effect) {
	return std::ranges::contains(kRiskyListed, effect);
}

Result<void> scoreRisky(Scoring &c, std::size_t s, const Move &m) {
	if (riskyListed(m.effect)) {
		c.chance(s, kHalfOdds, kFavour);
	}
	return {};
}

// Flag 10: the effects of its list (battle.md, Flag 10).
Result<void> scoreSetupList(Scoring &c, std::size_t s, const Move &m) {
	if (std::ranges::any_of(kSetupListed, [&](Effect e) { return m.effect == e; })) {
		c.chance(s, kHalfOdds, kFavour);
	}
	return {};
}

// Flags 6 and 8 score none of the moves the engine plays.
Result<void> scoreNothing(Scoring &, std::size_t, const Move &) {
	return {};
}

// The flags' units, by bit, lowest scored first; a set flag without one is refused (battle.md, The flags).
constexpr std::array<FlagUnit, 11> kFlagUnits{scoreBasic,   scoreAttack,  scoreExpert,  scoreSetup,
                                             scoreRisky,   scoreStatus,  scoreNothing, scoreStrongest,
                                             scoreNothing, scoreFlag9,   scoreSetupList};

// The estimate with playing on where the true one is not measured: no abilities, items or stages; 0 if that is not
// either.
std::uint16_t plainEstimate(const Scoring &c, Battler user, const Move &m) {
	if (!c.data.playOn || !c.data.playOn->plain) {
		return 0;
	}
	Battler target = c.target;
	for (Battler *b : {&user, &target}) {
		b->ability = 0;
		b->item = 0;
		b->stages.fill(kNeutralStage);
	}
	Move plain = m;
	plain.effect = raw(Effect::PlainDamage);
	return aiEstimate(user, target, plain, *c.data.playOn->plain, 0, 0, {}, Weather::None, c.targetPartner != nullptr)
		.value_or(0);
}

// A move of `b` that the AI does not choose from, for flag 7's strongest: one of its partner's, or its own without PP.
Result<void> countMove(Scoring &c, const Battler &b, std::uint32_t speed, std::size_t s) {
	const std::uint16_t id = b.moves[s];
	auto m = id == 0 ? Result<const Move *>(nullptr) : moveOf(c.data, id);
	if (!m) {
		return std::unexpected(m.error());
	}
	if (*m == nullptr) {
		return {};
	}
	if ((*m)->effect == Effect::Psywave) {
		if (auto r = unmeasured(c.data, "battle: the trainer AI beside a partner's Psywave is not measured"); !r) {
			return r;
		}
	}
	if ((*m)->effect == Effect::LevelDamage && id != MoveId::SeismicToss && id != MoveId::NightShade) {
		if (auto r = unmeasured(c.data,
		    std::format("battle: the trainer AI beside move {} of effect 87 is not measured", id)); !r) {
			return r;
		}
	}
	if ((*m)->effect == Effect::LevelDamage || ((*m)->power > 0 && (*m)->kind != MoveKind::Status)) {
		// Natural Gift at its berry's power and type, as for the AI's own moves (battle-moves.md, Natural Gift).
		const Move used = sported(charged(hidden(gifted(**m, b, c.data.gifts), b), b), c.sports);
		auto d = aiEstimate(b, grounded(c.target, used, c.gravity), used, c.data, speed, c.targetSpeed, c.targetScreens,
		                    c.acting, c.targetPartner != nullptr);
		if (!d && !past(c.data, d.error())) {
			return std::unexpected(d.error());
		}
		c.strongest = std::max(c.strongest, d.value_or(plainEstimate(c, b, used)));
	}
	return {};
}

// The damage estimates of the moves, the best of them, and flag 7's strongest, which beats the partner's moves too
// (battle.md, Flag 7 and Quick Attack).
Result<void> estimateAll(Scoring &c, const Battler *partner) {
	for (std::size_t s = 0; s < c.moves.size(); ++s) {
		if (c.moves[s] != nullptr && c.moves[s]->effect == Effect::Psywave && c.targetPartner != nullptr) {
			if (auto r = unmeasured(c.data,
			                         "battle: the trainer AI with Psywave in a double battle is not measured"); !r) {
				return r;
			}
		}
		if (c.moves[s] != nullptr && aiDamaging(*c.moves[s])) {
			const Move used = sported(charged(*c.moves[s], c.self), c.sports);
			auto d = aiEstimate(c.self, grounded(c.target, used, c.gravity), used, c.data, c.selfSpeed, c.targetSpeed, c.targetScreens,
			                    c.acting, c.targetPartner != nullptr);
			if (!d && !past(c.data, d.error())) {
				return std::unexpected(d.error());
			}
			c.estimated[s] = d.value_or(plainEstimate(c, c.self, used));
			c.best = std::max(c.best, c.estimated[s]);
		}
	}
	c.strongest = c.best;
	for (std::size_t s = 0; c.targetPartner != nullptr && s < c.self.moves.size(); ++s) {
		if (c.self.pp[s] != 0) {
			continue;
		}
		if (auto r = countMove(c, c.self, c.selfSpeed, s); !r) {  // without PP (battle-doubles.md, Flag 7 and Quick Attack)
			return r;
		}
	}
	for (std::size_t s = 0; partner != nullptr && s < partner->moves.size(); ++s) {
		if (auto r = countMove(c, *partner, c.partnerSpeed, s); !r) {
			return r;
		}
	}
	return {};
}

Result<std::array<int, 4>> scoreMoves(Lcg &rng, const Battler &self, const Battler &target, std::uint32_t flags,
                                      std::uint32_t turn, const Data &data, const Battler *partner,
                                      const Battler *targetPartner, Lasting lasting) {
	Scoring c{.rng = rng, .self = self, .target = target, .partner = partner, .targetPartner = targetPartner,
	          .fallenPartner = lasting.fallenPartner, .turn = turn,
	          .data = data, .chanting = lasting.chanting, .targetLocked = lasting.targetLocked,
	          .foreseeing = lasting.foreseeing, .settled = lasting.settled, .targetTurnsIn = lasting.targetTurnsIn, .selfTurnsIn = lasting.selfTurnsIn, .sports = lasting.sports, .screened = lasting.screened, .targetScreens = lasting.targetScreens, .gravity = lasting.gravity, .guarded = lasting.guarded, .targetGuarded = lasting.targetGuarded,
	          .misted = lasting.misted, .winds = lasting.winds, .weather = lasting.weather,
	          .acting = lasting.acting, .targetRocks = lasting.targetRocks,
	          .targetSpikes = lasting.targetSpikes, .targetPlainSpikes = lasting.targetPlainSpikes, .targetEncored = lasting.targetEncored,
	          .targetDisabled = lasting.targetDisabled,
	          .targetTaunted = lasting.targetTaunted, .targetLast = lasting.targetLast,
	          .selfUsed = lasting.selfUsed, .selfProtects = lasting.selfProtects,
	          .targetProtects = lasting.targetProtects, .targetSeen = lasting.targetSeen,
	          .targetShown = lasting.targetShown, .targetPartnerShown = lasting.targetPartnerShown,
	          .nothingUsed = lasting.nothingUsed, .stockpile = lasting.stockpile,
	          .usedItem = lasting.usedItem, .usedMoves = lasting.usedMoves,
	          .selfReserves = lasting.selfReserves, .targetReserves = lasting.targetReserves, .selfBench = lasting.selfBench, .selfFallen = lasting.selfFallen,
	          .selfSpeed = lasting.selfSpeed, .targetSpeed = lasting.targetSpeed,
	          .partnerSpeed = lasting.partnerSpeed};
	// Flag 2 compares speeds; with Chlorophyll in sun or Swift Swim in rain that is not measured (battle-moves.md,
	// Sunny Day; Rain Dance and Hail).
	const auto sunSped = [&](const Battler *b) {
		return b != nullptr && ((b->ability == Ability::Chlorophyll && lasting.weather == Weather::Sun) ||
		                        (b->ability == Ability::SwiftSwim && lasting.weather == Weather::Rain));
	};
	if (aiFlag::has(flags, aiFlag::Bit::Expert) &&
	    (sunSped(&self) || sunSped(&target) || sunSped(partner) || sunSped(targetPartner))) {
		if (auto r = unmeasured(data,
		    "battle: trainer AI flag 2 beside Chlorophyll in sun or Swift Swim in rain is not measured"); !r) {
			return std::unexpected(r.error());
		}
	}
	for (std::size_t s = 0; s < self.moves.size(); ++s) {
		if (self.moves[s] == 0) {
			c.score[s] = score::kEmpty;
			continue;
		}
		if (self.pp[s] == 0) {  // barred: its script does not run (battle-moves.md, Struggle)
			c.score[s] = score::kEmpty;
			continue;
		}
		auto m = moveOf(data, self.moves[s]);
		if (!m) {
			return std::unexpected(m.error());
		}
		if ((lasting.taunted && (*m)->power == 0) || healBarred(self, self.moves[s])) {
			c.score[s] = score::kBarred;
			continue;
		}
		c.own[s] = hidden(gifted(**m, self, data.gifts), self);
		if (auto r = measured(self, target, self.moves[s], c.own[s], flags, data, lasting);
		    !r && !past(data, r.error())) {
			return std::unexpected(r.error());
		}
		c.moves[s] = &c.own[s];
		c.score[s] = score::kUsable;
	}
	if (auto r = estimateAll(c, partner != nullptr ? partner : lasting.fallenPartner); !r) {
		return std::unexpected(r.error());
	}
	for (unsigned flag = 0; flag < aiFlag::kCount; ++flag) {
		if ((flags >> flag & 1) == 0) {
			continue;
		}
		if (flag >= kFlagUnits.size()) {
			if (auto r = unmeasured(data, std::format("battle: trainer AI flag {} is not measured", flag)); !r) {
				return std::unexpected(r.error());
			}
			continue;
		}
		for (std::size_t s = 0; s < c.moves.size(); ++s) {
			if (c.moves[s] != nullptr) {
				const int before = c.score[s];
				if (auto r = kFlagUnits[flag](c, s, *c.moves[s]); !r) {
					if (!past(data, r.error())) {
						return std::unexpected(r.error());
					}
					c.score[s] = before;  // with playing on, the flag says nothing of the move
				}
			}
		}
	}
	// A disabled move, the last move of a tormented battler, or one a Choice item bars, is scored as any, and left out after
	// (battle-moves.md, Disable; Torment).
	const bool tormented = (self.condition & kTormented) != 0 && lasting.selfUsed != 0;
	const std::uint16_t only = heldTo(self, lasting.chosen, data.holds);
	for (std::size_t s = 0; s < c.moves.size(); ++s) {
		if ((lasting.disabled != 0 && self.moves[s] == lasting.disabled) || (only != 0 && self.moves[s] != only) ||
		    (tormented && self.moves[s] == lasting.selfUsed)) {
			c.score[s] = score::kBarred;
		}
	}
	return c.score;
}

}  // namespace pt::sim::battle
