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

// The items that act in the hands of one or two species alone (battle-moves.md, Held items).
struct OfSpecies {
	HoldEffect effect;
	std::array<std::uint16_t, 2> species;
};
constexpr std::uint16_t kPikachu = 25, kFarfetchd = 83, kCubone = 104, kMarowak = 105, kChansey = 113, kDitto = 132, kClamperl = 366,
                        kLatias = 380, kLatios = 381, kDialga = 483, kPalkia = 484, kGiratina = 487;
constexpr std::array kOfSpecies{
	OfSpecies{LightBall, {kPikachu}},    OfSpecies{ThickClub, {kCubone, kMarowak}}, OfSpecies{DeepSeaTooth, {kClamperl}},
	OfSpecies{DeepSeaScale, {kClamperl}}, OfSpecies{SoulDew, {kLatias, kLatios}},    OfSpecies{MetalPowder, {kDitto}},
	OfSpecies{QuickPowder, {kDitto}},    OfSpecies{LuckyPunch, {kChansey}},         OfSpecies{Stick, {kFarfetchd}},
	OfSpecies{AdamantOrb, {kDialga}},    OfSpecies{LustrousOrb, {kPalkia}},         OfSpecies{GriseousOrb, {kGiratina}},
};
constexpr std::uint32_t kSpeciesFactor = 2, kSoulDewPercent = 150;
constexpr std::size_t kSpeciesCritical = 2;
// The types an orb strengthens for its species.
struct Orb {
	HoldEffect effect;
	std::array<Type, 2> types;
};
constexpr std::array kOrbs{Orb{AdamantOrb, {Type::Steel, Type::Dragon}}, Orb{LustrousOrb, {Type::Water, Type::Dragon}},
                           Orb{GriseousOrb, {Type::Ghost, Type::Dragon}}};

// Whether `hold` is the item `effect` in the hands of a species it acts for.
bool suits(Hold hold, HoldEffect effect, std::uint16_t species) {
	const auto *row = std::ranges::find(kOfSpecies, effect, &OfSpecies::effect);
	return hold.effect == effect && species != 0 && row != kOfSpecies.end() && std::ranges::contains(row->species, species);
}

// The rocks that make their weather last longer.
struct Rock {
	HoldEffect effect;
	Weather weather;
};
constexpr std::array kRocks{Rock{IcyRock, Weather::Hail}, Rock{SmoothRock, Weather::Sand}, Rock{HeatRock, Weather::Sun}, Rock{DampRock, Weather::Rain}};

// The effects that other files play by their name.
constexpr std::array kOthers{MuscleBand, WiseGlasses, ExpertBelt, LifeOrb,  ScopeLens, BrightPowder, WideLens,    ZoomLens, QuickClaw,
                             KingsRock,  ShellBell,   Leftovers,  ToxicOrb, FlameOrb,  StickyBarb,   BlackSludge, FocusBand, FocusSash,
                             WhiteHerb,  RestorePp,   BigRoot,    LightClay, IcyRock,  SmoothRock,   HeatRock,   DampRock,
                             GripClaw,   MentalHerb,  PowerHerb,  Metronome, LaggingTail, DestinyKnot, Enigma,       Jaboca,     Rowap,
                             Micle,      Custap,      SmokeBall,  ShedShell,   AmuletCoin};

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

std::uint64_t boostedPower(Hold hold, std::uint16_t species, std::uint8_t type, std::uint8_t kind, std::uint64_t power) {
	const auto *row = std::ranges::find(kBoosters, hold.effect, &Booster::effect);
	if (suits(hold, LightBall, species)) {
		return power * kSpeciesFactor;
	}
	const auto *orb = std::ranges::find(kOrbs, hold.effect, &Orb::effect);
	const bool kin = orb != kOrbs.end() && suits(hold, orb->effect, species) &&
	                 std::ranges::any_of(orb->types, [&](Type t) { return type == raw(t); });
	const bool boosts = kin || (row != kBoosters.end() && type == raw(row->type)) ||
	                    (hold.effect == MuscleBand && kind == raw(MoveKind::Physical)) ||
	                    (hold.effect == WiseGlasses && kind == raw(MoveKind::Special));
	return boosts ? power * (kPercent + hold.parameter) / kPercent : power;
}

std::uint32_t heldAttack(Hold hold, std::uint16_t species, bool physical, std::uint32_t stat) {
	if (suits(hold, physical ? ThickClub : DeepSeaTooth, species)) {
		return stat * kSpeciesFactor;
	}
	if (!physical && suits(hold, SoulDew, species)) {
		return stat * kSoulDewPercent / kPercent;
	}
	return hold.effect == (physical ? ChoiceBand : ChoiceSpecs) ? stat * kChoicePercent / kPercent : stat;
}

std::uint32_t heldDefence(Hold hold, std::uint16_t species, bool physical, std::uint32_t stat) {
	if (suits(hold, physical ? MetalPowder : DeepSeaScale, species)) {
		return stat * kSpeciesFactor;
	}
	return !physical && suits(hold, SoulDew, species) ? stat * kSoulDewPercent / kPercent : stat;
}

std::size_t heldCriticalStages(Hold hold, std::uint16_t species) {
	if (suits(hold, LuckyPunch, species) || suits(hold, Stick, species)) {
		return kSpeciesCritical;
	}
	return hold.effect == ScopeLens ? 1 : 0;
}

std::uint32_t heldSpeed(Hold hold, std::uint16_t species, std::uint32_t speed) {
	if (suits(hold, QuickPowder, species)) {
		return speed * kSpeciesFactor;
	}
	if (std::ranges::contains(kSlowing, hold.effect)) {
		return speed / kSlowShare;
	}
	return hold.effect == ChoiceScarf ? speed * kChoicePercent / kPercent : speed;
}

std::uint32_t rootedHeal(Hold hold, std::uint32_t amount) {
	return hold.effect == BigRoot ? amount * (kPercent + hold.parameter) / kPercent : amount;
}

std::uint8_t screenTurns(Hold hold) {
	return static_cast<std::uint8_t>(kScreenTurns + (hold.effect == LightClay ? std::min(hold.parameter, kLongerTurns) : 0));
}

std::uint8_t weatherTurns(Hold hold, Weather set) {
	const auto *rock = std::ranges::find(kRocks, set, &Rock::weather);
	const bool longer = rock != kRocks.end() && hold.effect == rock->effect;
	return static_cast<std::uint8_t>(kWeatherTurns + (longer ? std::min(hold.parameter, kLongerTurns) : 0));
}

std::uint32_t pinchLine(const Battler &b, Hold hold) {
	constexpr std::uint8_t kGluttonyShare = 2;
	return hold.parameter == 0 ? 0u : std::uint32_t{b.maxHp} / (b.ability == Ability::Gluttony ? kGluttonyShare : hold.parameter);
}

std::uint64_t againDamage(const Battler &b, Hold hold, std::uint64_t damage) {
	const std::uint32_t times = (b.counters & kAgainTimes) / kAgain;
	return hold.effect == Metronome ? damage * (kTenths + times) / kTenths : damage;
}

bool goesFirst(const Battler &b, Hold hold, std::uint16_t draw) {
	if (hold.effect == Custap) {
		return b.hp <= pinchLine(b, hold);
	}
	return hold.effect == QuickClaw && hold.parameter != 0 && draw % (kPercent / hold.parameter) == 0;
}

bool heldActs(HoldEffect effect) {
	return std::ranges::contains(kBoosters, effect, &Booster::effect) || std::ranges::contains(kSlowing, effect) ||
	       std::ranges::contains(kOfSpecies, effect, &OfSpecies::effect) ||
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
