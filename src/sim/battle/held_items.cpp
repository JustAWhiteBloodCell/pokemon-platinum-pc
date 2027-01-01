#include "sim/battle/held_items.h"

#include <algorithm>
#include <array>

namespace pt::sim::battle {
namespace {

using enum HoldEffect;

// The items that strengthen the moves of a type, and the plates (battle-moves.md, Held items).
struct Booster {
	HoldEffect effect;
	Type type;
};
constexpr std::array kBoosters{
	Booster{BoostBug, Type::Bug},           Booster{BoostSteel, Type::Steel},       Booster{BoostGround, Type::Ground},
	Booster{BoostRock, Type::Rock},         Booster{BoostGrass, Type::Grass},       Booster{BoostDark, Type::Dark},
	Booster{BoostFighting, Type::Fighting}, Booster{BoostElectric, Type::Electric}, Booster{BoostWater, Type::Water},
	Booster{BoostFlying, Type::Flying},     Booster{BoostPoison, Type::Poison},     Booster{BoostIce, Type::Ice},
	Booster{BoostGhost, Type::Ghost},       Booster{BoostPsychic, Type::Psychic},   Booster{BoostFire, Type::Fire},
	Booster{BoostDragon, Type::Dragon},     Booster{BoostNormal, Type::Normal},     Booster{PlateFire, Type::Fire},
	Booster{PlateWater, Type::Water},       Booster{PlateElectric, Type::Electric}, Booster{PlateGrass, Type::Grass},
	Booster{PlateIce, Type::Ice},           Booster{PlateFighting, Type::Fighting}, Booster{PlatePoison, Type::Poison},
	Booster{PlateGround, Type::Ground},     Booster{PlateFlying, Type::Flying},     Booster{PlatePsychic, Type::Psychic},
	Booster{PlateBug, Type::Bug},           Booster{PlateRock, Type::Rock},         Booster{PlateGhost, Type::Ghost},
	Booster{PlateDragon, Type::Dragon},     Booster{PlateDark, Type::Dark},         Booster{PlateSteel, Type::Steel},
};

// Macho Brace, Iron Ball and the six Power items halve their holder's speed.
constexpr std::array kSlowing{MachoBrace, IronBall, PowerBracer, PowerBelt, PowerLens, PowerBand, PowerAnklet, PowerWeight};
constexpr std::uint32_t kSlowShare = 2;
constexpr std::uint32_t kChoicePercent = 150;

// The effects that other files play by their name.
constexpr std::array kOthers{MuscleBand, WiseGlasses, ExpertBelt, LifeOrb,  ScopeLens, BrightPowder, WideLens,    ZoomLens, QuickClaw,
                             KingsRock,  ShellBell,   Leftovers,  ToxicOrb, FlameOrb,  StickyBarb,   BlackSludge, FocusBand, FocusSash,
                             WhiteHerb,  RestorePp};

}  // namespace

Hold heldBy(const Battler &b, HoldTable holds) {
	if (b.item == 0 || b.item >= holds.size() || b.ability == kKlutz || (b.counters & kEmbargoTurns) != 0) {
		return {};
	}
	const auto [effect, parameter] = holds[b.item];
	return {static_cast<HoldEffect>(effect), parameter};
}

Holds holdsOf(const Battler &user, const Battler &target, HoldTable holds) {
	return {heldBy(user, holds), heldBy(target, holds)};
}

std::uint64_t boostedPower(Hold hold, std::uint8_t type, std::uint8_t kind, std::uint64_t power) {
	const auto *row = std::ranges::find(kBoosters, hold.effect, &Booster::effect);
	const bool boosts = (row != kBoosters.end() && type == raw(row->type)) ||
	                    (hold.effect == MuscleBand && kind == raw(MoveKind::Physical)) ||
	                    (hold.effect == WiseGlasses && kind == raw(MoveKind::Special));
	return boosts ? power * (kPercent + hold.parameter) / kPercent : power;
}

std::uint32_t choiceStat(Hold hold, bool physical, std::uint32_t stat) {
	return hold.effect == (physical ? ChoiceBand : ChoiceSpecs) ? stat * kChoicePercent / kPercent : stat;
}

std::size_t heldCriticalStages(Hold hold) {
	return hold.effect == ScopeLens ? 1 : 0;
}

std::uint32_t heldSpeed(Hold hold, std::uint32_t speed) {
	if (std::ranges::contains(kSlowing, hold.effect)) {
		return speed / kSlowShare;
	}
	return hold.effect == ChoiceScarf ? speed * kChoicePercent / kPercent : speed;
}

bool goesFirst(Hold hold, std::uint16_t draw) {
	return hold.effect == QuickClaw && hold.parameter != 0 && draw % (kPercent / hold.parameter) == 0;
}

bool heldActs(HoldEffect effect) {
	return std::ranges::contains(kBoosters, effect, &Booster::effect) || std::ranges::contains(kSlowing, effect) ||
	       std::ranges::contains(kOthers, effect) || (effect >= HealSpicy && effect <= RaiseAny) || choiceItem(effect);
}

bool choiceItem(HoldEffect effect) {
	return std::ranges::contains(std::array{ChoiceBand, ChoiceScarf, ChoiceSpecs}, effect);
}

std::uint16_t heldTo(const Battler &b, std::uint16_t chosen, HoldTable holds) {
	return choiceItem(heldBy(b, holds).effect) && std::ranges::contains(b.moves, chosen) ? chosen : std::uint16_t{0};
}

bool heldToSpent(const Battler &b, std::uint16_t chosen, HoldTable holds) {
	const std::uint16_t only = heldTo(b, chosen, holds);
	return only != 0 && b.pp[static_cast<std::size_t>(std::ranges::find(b.moves, only) - b.moves.begin())] == 0;
}

}  // namespace pt::sim::battle
