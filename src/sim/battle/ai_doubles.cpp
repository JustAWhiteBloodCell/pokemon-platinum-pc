// Trainer AI: the double-battle terms of the scoring (battle-doubles.md, The AI).

#include "sim/battle/ai_internal.h"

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

// Flag 7's term for Discharge, which also hits the AI's partner (battle-doubles.md, Discharge): no draw.
Result<int> dischargePartner(const Battler *partner) {
	if (partner == nullptr) {
		return fail("battle: trainer AI flag 7 with Discharge and no partner standing is not measured");
	}
	const auto has = [&](Type t) { return partner->types[0] == t || partner->types[1] == t; };
	if (partner->ability == Ability::MotorDrive || partner->ability == Ability::VoltAbsorb) {
		return score::kPartnerSafe;
	}
	if (has(Type::Water) || has(Type::Flying)) {
		return score::kPartnerWeak;
	}
	return has(Type::Ground) ? score::kPartnerSafe : score::kPartnerHit;
}

// Flag 7's term for Surf, which also hits the AI's partner (battle-doubles.md, Surf): no draw.
Result<int> surfPartner(const Battler *partner) {
	if (partner == nullptr) {
		return fail("battle: trainer AI flag 7 with Surf and no partner standing is not measured");
	}
	const auto has = [&](Type t) { return std::ranges::contains(partner->types, raw(t)); };
	if (partner->ability == Ability::DrySkin || partner->ability == Ability::WaterAbsorb) {
		return score::kPartnerSafe;
	}
	return has(Type::Ground) || has(Type::Fire) ? score::kPartnerWeak : score::kPartnerHit;
}

// Flag 7's partner branch for Future Sight (battle-moves.md, Future Sight), not decoded: refused beside a
// partner that knows Future Sight or Doom Desire.
Result<int> futureSightPartner(const Battler *partner) {
	const auto knows = [&](MoveId id) { return std::ranges::find(partner->moves, raw(id)) != partner->moves.end(); };
	if (partner != nullptr && (knows(MoveId::FutureSight) || knows(MoveId::DoomDesire))) {
		return fail("battle: trainer AI flag 7 with Future Sight beside a partner that knows it or Doom Desire is not "
		            "measured");
	}
	return 0;
}

// Flag 7's term for Earthquake, which also hits the AI's partner (battle-moves.md, Earthquake): no draw.
Result<int> quakePartner(const Battler *partner) {
	if (partner == nullptr) {
		return fail("battle: trainer AI flag 7 with Earthquake and no partner standing is not measured");
	}
	const auto has = [&](Type t) { return std::ranges::contains(partner->types, raw(t)); };
	if ((partner->moveEffects & kMagnetRisen) != 0 || partner->ability == Ability::Levitate || has(Type::Flying)) {
		return score::kQuakeFloats;
	}
	if (has(Type::Fire) || has(Type::Electric) || has(Type::Poison) || has(Type::Rock)) {
		return score::kQuakeWeak;
	}
	return score::kQuakeHit;
}

// Flag 7's move list: the term for the AI's partner of a move that names one.
Result<void> partnerTerm(Scoring &c, std::size_t s) {
	for (const auto &[id, term] : kPartnerTerms) {
		if (c.self.moves[s] == raw(id)) {
			auto change = term(c.partner);
			if (!change) {
				return std::unexpected(change.error());
			}
			c.score[s] += *change;
		}
	}
	return {};
}

// Follow Me under flag 7 (battle-moves.md, Follow Me): one draw, and on 64 or more a change by the AI's own
// HP band and its partner's, each band above 30%, 50% and 90% of the HP. Rows are the AI's band, columns its
// partner's, lowest first.
constexpr std::uint8_t kFollowOdds = 64;
constexpr std::array<std::uint32_t, 3> kFollowBands{30, 50, 90};
constexpr std::array<std::array<int, 4>, 4> kFollowChange{{
	{-5, -5, -5, -5},
	{2, 1, -2, -2},
	{2, 1, -1, -2},
	{3, 2, 1, -1},
}};

std::size_t followBand(const Battler *b) {
	const std::uint32_t percent = b == nullptr || b->maxHp == 0 ? 0 : hpPercent(*b);
	return static_cast<std::size_t>(std::ranges::count_if(kFollowBands, [&](std::uint32_t edge) { return percent > edge; }));
}

Result<void> followTerm(Scoring &c, std::size_t s) {
	c.chance(s, kFollowOdds, kFollowChange[followBand(&c.self)][followBand(c.partner)]);
	return {};
}

// Flag 7's Gravity block (battle-moves.md, Gravity): what floats is Levitate, the Flying type or Magnet Rise.
// The AI reads its own side's abilities; a foe's counts only when its species has Levitate alone, and a
// species with Levitate as one of two is refused, shown or not. Every
// slot is read, fainted or not: the engine refuses a fainted one, whose stale values it does not keep as the
// game does.
constexpr std::uint8_t kFloatOdds = 64;

Result<bool> floats(const Scoring &c, const Battler *b, bool foe) {
	if (b == nullptr || b->hp == 0) {
		return fail("battle: trainer AI flag 7 with Gravity beside an empty or fainted slot is not measured");
	}
	bool levitates = b->ability == Ability::Levitate;
	if (foe) {
		if (b->species >= c.data.species.size()) {
			return fail(std::format("battle: no species {}", b->species));
		}
		const auto &pair = c.data.species[b->species].abilities;
		const bool two = pair[0] != 0 && pair[1] != 0;
		const bool either = pair[0] == raw(Ability::Levitate) || pair[1] == raw(Ability::Levitate);
		if (two && either) {
			return fail("battle: trainer AI flag 7 with Gravity at a foe that may have Levitate is not measured");
		}
		levitates = !two && either;
	}
	return levitates || std::ranges::find(b->types, raw(Type::Flying)) != b->types.end() ||
	       (b->moveEffects & kMagnetRisen) != 0;
}

Result<void> gravityTerm(Scoring &c, std::size_t s) {
	if (c.gravity) {
		c.score[s] += score::kGravityUp;
		return {};
	}
	const std::array<std::pair<const Battler *, bool>, 4> walk{
		{{&c.self, false}, {c.partner != nullptr ? c.partner : c.fallenPartner, false}, {&c.target, true},
		 {c.targetPartner, true}}};
	for (const auto &[b, foe] : walk) {
		auto up = floats(c, b, foe);
		if (!up) {
			return std::unexpected(up.error());
		}
		if (!*up) {
			continue;
		}
		if (foe) {
			c.chance(s, kFloatOdds, score::kFoeFloats);
		} else {
			c.score[s] += score::kOwnFloats;
		}
	}
	return {};
}

// Flag 7's Sandstorm block (battle-moves.md, Sandstorm): +2 for the AI itself and +2 for its partner, each
// that is a Rock type or has Sand Veil. No draw. A fallen partner counts as it was.
Result<void> sandTerm(Scoring &c, std::size_t s) {
	const Battler *partner = c.partner != nullptr ? c.partner : c.fallenPartner;
	if (partner == nullptr) {
		return fail("battle: trainer AI flag 7 with Sandstorm and no partner is not measured");
	}
	for (const Battler *b : {&c.self, partner}) {
		const bool rock = std::ranges::find(b->types, raw(Type::Rock)) != b->types.end();
		c.score[s] += rock || b->ability == Ability::SandVeil ? score::kSandSheltered : 0;
	}
	return {};
}

// Flag 7's Sunny Day, Rain Dance and Hail blocks (battle-moves.md, Sunny Day; Rain Dance and Hail): terms for
// the AI and its partner with an ability that works in the weather, which are refused, and Hail's +2 for each
// that knows Blizzard. A fallen partner's Blizzard gives nothing.
Result<void> weatherTerm(Scoring &c, std::size_t s) {
	const Move &m = *c.moves[s];
	const Weather w = weatherSetBy(m.effect);
	const Battler *partner = c.partner != nullptr ? c.partner : c.fallenPartner;
	if (partner == nullptr) {
		return fail(std::format("battle: trainer AI flag 7 with effect {} and no partner is not measured", m.effect));
	}
	if (weatherAbility(w, partner->ability)) {
		return fail(std::format("battle: trainer AI flag 7 with effect {} beside ability {} is not measured",
		                        m.effect, partner->ability));
	}
	const auto blizzard = [](const Battler *b) { return b != nullptr && std::ranges::contains(b->moves, raw(MoveId::Blizzard)); };
	for (const Battler *b : {&c.self, c.partner}) {
		c.score[s] += w == Weather::Hail && blizzard(b) ? score::kBlizzardKnown : 0;
	}
	return {};
}

}  // namespace pt::sim::battle
