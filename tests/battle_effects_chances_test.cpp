// The abilities that change a damaging move's added chance (docs/re/battle.md, Abilities at an added chance).

#include <array>
#include <cstdint>

#include "battle_effects_test.h"
#include "battle_fixture.h"
#include "rom_fixture.h"
#include "sim/battle/turn.h"
#include "sim/rng.h"

using namespace pt;
using namespace pt::test::battle;

// Abilities at an added chance (battle.md): one draw whatever the abilities. Serene Grace on the user doubles the
// chance; Shield Dust on the target keeps all of them off, Inner Focus a flinch alone.
void abilitiesAtChances() {
	enum class Kind : std::uint8_t { Paralyse, Freeze, Flinch, Confuse, Lower, BurnOrPoison };
	struct Added {
		Kind kind;
		Effect effect;
		std::uint8_t chance;
	};
	constexpr std::array kAdded{Added{Kind::Paralyse, Effect::ParalysisChance, 30}, Added{Kind::Freeze, Effect::FreezeChance, 10},
	                            Added{Kind::Flinch, Effect::FlinchChance, 30}, Added{Kind::Confuse, Effect::ConfusionChance, 20},
	                            Added{Kind::Lower, Effect::LowerAttackChance, 60},
	                            Added{Kind::BurnOrPoison, Effect::BurnChance, 10}, Added{Kind::BurnOrPoison, Effect::PoisonChance, 30}};
	const auto given = [](Kind kind, Lcg &r, Battler &user, Battler &target, const Move &m) -> Result<bool> {
		switch (kind) {
		case Kind::Paralyse: return chanceToParalyse(r, user, target, m);
		case Kind::Freeze: return chanceToFreeze(r, user, target, m);
		case Kind::Flinch: return chanceToFlinch(r, user, target, m);
		case Kind::Confuse: return chanceToConfuse(r, user, target, m);
		case Kind::Lower: return chanceToLower(r, user, target, m, false);
		case Kind::BurnOrPoison: return chanceToBurnOrPoison(r, user, target, m);
		}
		return false;
	};
	for (const Added &added : kAdded) {
		Move move = mv(raw(added.effect), 0, 40, 0, 100);
		move.effectChance = added.chance;
		for (std::uint32_t seed = 0; seed < 100; ++seed) {
			const std::uint32_t draw = Lcg{seed}.next() % 100;
			for (const Ability own : {Ability{}, Ability::SereneGrace}) {
				for (const Ability theirs : {Ability{}, Ability::ShieldDust, Ability::InnerFocus}) {
					Battler user, target;
					user.ability = raw(own);
					target.ability = raw(theirs);
					target.hp = target.maxHp = 40;
					Lcg r{seed};
					const auto got = given(added.kind, r, user, target, move);
					const bool kept = theirs == Ability::ShieldDust ||
					                  (theirs == Ability::InnerFocus && added.kind == Kind::Flinch);
					const bool expected = !kept && draw < added.chance * (own == Ability::SereneGrace ? 2u : 1u);
					const int draws = expected && added.kind == Kind::Confuse ? 2 : 1;  // the confusion's length
					PT_CHECK(got && *got == expected && r.state == after(seed, draws));
				}
			}
		}
	}
}
