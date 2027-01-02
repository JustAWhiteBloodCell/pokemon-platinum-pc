// Move effects: the field: weather, hazards, screens, speeds, Imprison, and a battler coming in or going
// (battle.md; battle-moves.md).

#include "sim/battle/effects_internal.h"
#include "sim/battle/turn.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <utility>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

bool standing(const BattleState &state, std::uint8_t battler) {
	return battler < state.count && state.battlers[battler].hp > 0;
}

Weather weatherAt(const BattleState &state) {
	for (std::uint8_t b = 0; b < state.count; ++b) {
		const Battler &x = state.battlers[b];
		if (standing(state, b) && (x.ability == Ability::CloudNine || x.ability == Ability::AirLock)) {
			return Weather::None;
		}
	}
	return state.weather;
}

bool weatherAbility(Weather weather, std::uint8_t ability) {
	constexpr std::array<std::pair<Weather, Ability>, 10> kWeatherAbilities{{
		{Weather::Sun, Ability::LeafGuard},
		{Weather::Sun, Ability::DrySkin},
		{Weather::Sun, Ability::SolarPower},
		{Weather::Sun, Ability::FlowerGift},
		{Weather::Rain, Ability::SwiftSwim},
		{Weather::Rain, Ability::RainDish},
		{Weather::Rain, Ability::DrySkin},
		{Weather::Rain, Ability::Hydration},
		{Weather::Hail, Ability::IceBody},
		{Weather::Hail, Ability::SnowCloak},
	}};
	return std::ranges::any_of(kWeatherAbilities,
	                           [&](const auto &p) { return p.first == weather && ability == p.second; });
}

bool weatherRefused(Weather weather, std::uint8_t ability, bool doubles) {
	const bool played = ability == Ability::DrySkin || ability == Ability::SwiftSwim || ability == Ability::SnowCloak ||
	                    ability == Ability::Hydration || ability == Ability::LeafGuard ||
	                    (ability == Ability::FlowerGift && !doubles);
	return weatherAbility(weather, ability) && !played;
}

Weather weatherSetBy(std::uint16_t effect) {
	constexpr std::array<std::pair<Effect, Weather>, 4> kWeatherMoves{{{Effect::Sandstorm, Weather::Sand},
	                                                                   {Effect::SunnyDay, Weather::Sun},
	                                                                   {Effect::RainDance, Weather::Rain},
	                                                                   {Effect::Hail, Weather::Hail}}};
	const auto *found = std::ranges::find(kWeatherMoves, static_cast<Effect>(effect),
	                                      &std::pair<Effect, Weather>::first);
	return found == kWeatherMoves.end() ? Weather::None : found->second;
}

Weather weatherBroughtBy(std::uint8_t ability) {
	using Bringer = std::pair<Ability, Weather>;
	constexpr std::array<Bringer, 4> kWeatherBringers{{{Ability::Drizzle, Weather::Rain},
	                                                   {Ability::SandStream, Weather::Sand},
	                                                   {Ability::Drought, Weather::Sun},
	                                                   {Ability::SnowWarning, Weather::Hail}}};
	const auto *found = std::ranges::find(kWeatherBringers, static_cast<Ability>(ability), &Bringer::first);
	return found == kWeatherBringers.end() ? Weather::None : found->second;
}

Battler strikingIn(Weather weather, Battler user) {
	if (weather == Weather::Sun && user.ability == Ability::FlowerGift) {
		user.attack = static_cast<std::uint16_t>(user.attack * kFlowerGiftTenths / kTenths);
	}
	return user;
}

Battler bracedIn(Weather weather, const Battler &user, Battler target) {
	if (weather == Weather::Sun && target.ability == Ability::FlowerGift && user.ability != Ability::MoldBreaker) {
		target.spDefence = static_cast<std::uint16_t>(target.spDefence * kFlowerGiftTenths / kTenths);
	}
	if (weather == Weather::Sand && std::ranges::contains(target.types, raw(Type::Rock))) {
		target.spDefence = static_cast<std::uint16_t>(target.spDefence * kSandDefenceTenths / kTenths);
	}
	return target;
}

Battler striking(const BattleState &state, std::uint8_t user) {
	return strikingIn(weatherAt(state), state.battlers[user]);
}

Battler braced(const BattleState &state, std::uint8_t user, std::uint8_t target) {
	return bracedIn(weatherAt(state), state.battlers[user], state.battlers[target]);
}

bool veiled(const BattleState &state, std::uint8_t user, std::uint8_t target) {
	const Weather w = weatherAt(state);
	const std::uint8_t veil = state.battlers[target].ability;
	return ((w == Weather::Sand && veil == Ability::SandVeil) || (w == Weather::Hail && veil == Ability::SnowCloak)) &&
	       state.battlers[user].ability != Ability::MoldBreaker;
}

Result<std::uint16_t> rocksIn(const BattleState &state, std::uint8_t battler, const Data &data) {
	const Battler &x = state.battlers[battler];
	if (!state.rocks[battler % kSides] || x.hp == 0 || x.ability == Ability::MagicGuard) {
		return 0;
	}
	const std::uint32_t factor = typeScore(raw(Type::Rock), x.types, data.types, kNeutralScore);
	if (factor == 0) {
		return 0;
	}
	const auto *share =
		std::ranges::find_if(kRockShares, [&](const auto &row) { return row.first == factor; });
	if (share == kRockShares.end()) {
		return fail(std::format("battle: Stealth Rock at a chart score of {}", factor));
	}
	return static_cast<std::uint16_t>(std::clamp(x.maxHp / share->second, 1, int{x.hp}));
}

namespace {

// What Spikes takes of the maximum HP by its layers, 1 to 3 (battle-moves-4.md, Spikes).
constexpr std::array<std::uint8_t, kSpikesMost> kSpikesShares{8, 6, 4};

// Whether a battler that comes in is over what lies on the ground.
bool offGround(const Battler &x) {
	return std::ranges::contains(x.types, raw(Type::Flying)) || x.ability == Ability::Levitate;
}

}  // namespace

Result<std::uint16_t> prickedIn(const BattleState &state, std::uint8_t battler) {
	const Battler &x = state.battlers[battler];
	const std::uint8_t layers = state.spikes[battler % kSides];
	if (layers == 0 || x.hp == 0 || x.ability == Ability::MagicGuard) {
		return 0;
	}
	if (state.gravity != 0) {
		return fail("battle: Spikes under Gravity is not measured");
	}
	return offGround(x) ? std::uint16_t{0} : static_cast<std::uint16_t>(std::clamp(x.maxHp / kSpikesShares[layers - 1u], 1, int{x.hp}));
}

Result<void> spikesIn(BattleState &state, std::uint8_t battler) {
	Battler &x = state.battlers[battler];
	std::uint8_t &layers = state.toxicSpikes[battler % kSides];
	if (layers == 0 || x.hp == 0) {
		return {};
	}
	if (x.ability == Ability::MagicGuard) {
		return {};
	}
	if (state.gravity != 0) {
		return fail("battle: Toxic Spikes under Gravity is not measured");
	}
	if (offGround(x)) {
		return {};
	}
	const auto typed = [&](Type t) { return std::ranges::contains(x.types, raw(t)); };
	if (typed(Type::Poison)) {
		layers = 0;
		state.arrivals[battler].spikes = SpikesMet::TakenUp;
		return {};
	}
	if (x.status != 0 || typed(Type::Steel) || state.safeguard[battler % kSides] != 0) {
		return {};
	}
	const bool sunGuard = x.ability == Ability::LeafGuard && weatherAt(state) == Weather::Sun;
	if (x.ability == Ability::Immunity || sunGuard) {
		state.arrivals[battler].spikes = SpikesMet::KeptOff;
		return {};
	}
	x.status = layers == kToxicSpikesMost ? kBadlyPoisoned : kPoisoned;
	state.arrivals[battler].spikes = layers == kToxicSpikesMost ? SpikesMet::BadlyPoisoned : SpikesMet::Poisoned;
	return {};
}

// Chlorophyll doubles its holder's speed while sun is up, Swift Swim while rain is (battle-moves.md, Sunny Day; Rain
// Dance and Hail).
constexpr std::uint32_t kChlorophyllFactor = 2;

std::uint32_t turnSpeed(const BattleState &state, std::uint8_t battler, HoldTable holds) {
	const Battler &b = state.battlers[battler];
	const Weather w = weatherAt(state);
	const bool sped = (b.ability == Ability::Chlorophyll && w == Weather::Sun) ||
	                  (b.ability == Ability::SwiftSwim && w == Weather::Rain);
	const std::uint32_t speed = heldSpeed(heldBy(b, holds), b.species, sped ? orderSpeed(b) * kChlorophyllFactor : orderSpeed(b));
	return state.tailwind[battler % kSides] != 0 ? speed * kTailwindFactor : speed;
}

void noteSpeeds(BattleState &state, HoldTable holds) {
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (standing(state, b)) {
			state.compared[b] = turnSpeed(state, b, holds);
		}
	}
}

bool imprisoned(const BattleState &state, std::uint8_t battler, std::uint16_t move) {
	for (std::size_t b = (battler + 1u) % 2; b < state.count; b += 2) {
		const Battler &foe = state.battlers[b];
		if ((foe.moveEffects & kImprisoning) != 0 && std::ranges::find(foe.moves, move) != foe.moves.end()) {
			return true;
		}
	}
	return false;
}

MoveBars moveBars(const BattleState &state, std::uint8_t battler, const Data &data) {
	const Battler &self = state.battlers[battler];
	const std::uint16_t only = heldTo(self, state.chosen[battler], data.holds);
	const auto barOf = [&](std::size_t slot) -> std::optional<MoveBar> {
		const std::uint16_t move = self.moves[slot];
		if (state.disabled[battler] == move) {
			return MoveBar::Disabled;
		}
		if ((self.condition & kTormented) != 0 && state.used[battler] == move) {
			return MoveBar::Tormented;
		}
		if (state.taunted[battler] != 0 && move < data.moves.size() && data.moves[move].power == 0) {
			return MoveBar::Taunted;
		}
		if (imprisoned(state, battler, move)) {
			return MoveBar::Imprisoned;
		}
		if (healBarred(self, move)) {
			return MoveBar::HealBlocked;
		}
		if (only != 0 && move != only) {
			return MoveBar::Choice;
		}
		return self.pp[slot] == 0 ? std::optional(MoveBar::Spent) : std::nullopt;
	};
	MoveBars out;
	out.none = true;
	out.only = only;
	out.frees = heldBy(self, data.holds).effect;
	out.heldTarget = state.aimedAt[battler];
	out.held = state.encored[battler] != 0 ? std::optional(state.encoreSlot[battler]) : std::nullopt;
	for (std::size_t slot = 0; slot < self.moves.size(); ++slot) {
		if (self.moves[slot] != 0) {
			out.of[slot] = barOf(slot);
			out.none = out.none && out.of[slot].has_value();
		}
	}
	if (const auto locked = lockedSlot(self, data)) {
		out.held = locked;  // it is not asked
		out.none = false;
	}
	return out;
}

// Abilities Trace never copies: a foe with one is no pick, so it takes no draw.
constexpr std::array kUntraceable{Ability::Trace, Ability::Forecast, Ability::Multitype};

bool traceable(const BattleState &state, std::uint8_t battler) {
	return standing(state, battler) &&
		std::ranges::find(kUntraceable, static_cast<Ability>(state.battlers[battler].ability)) == kUntraceable.end();
}

Screens screensAt(const BattleState &state, std::uint8_t target) {
	const bool pair = state.count == kDoubleCount && standing(state, target) &&
	                  standing(state, static_cast<std::uint8_t>(target ^ 2u));
	const Screened cut = pair ? Screened::TwoThirds : Screened::Half;
	const auto &side = state.screens[target % kSides];
	return {side[kReflect] != 0 ? cut : Screened::None, side[kLightScreen] != 0 ? cut : Screened::None};
}

void showAbility(BattleState &state, std::uint8_t battler) {
	state.shownAbility[battler] = state.battlers[battler].ability;
}

// A message names the ability of `battler`, just in, and shows `shown`: Forewarn's move, Frisk's item.
void announced(BattleState &state, std::uint8_t battler, std::uint16_t shown = 0) {
	state.arrivals[battler].ability = state.battlers[battler].ability;
	state.arrivals[battler].told = shown;
}

// Drizzle, Sand Stream, Drought and Snow Warning as their holder comes in: their weather in place of any
// other, without end; nothing if that weather is already up without end (battle.md, Abilities).
void bringWeather(BattleState &state, std::uint8_t battler) {
	const Weather brought = weatherBroughtBy(state.battlers[battler].ability);
	if (brought == Weather::None || !standing(state, battler)) {
		return;
	}
	if (state.weather != brought || state.weatherLeft != kWeatherEndless) {
		announced(state, battler);
	}
	state.weather = brought;
	state.weatherLeft = kWeatherEndless;
	showAbility(state, battler);
}

// The foe Trace takes for `battler` (battle.md, Trace): a draw while both foes stand and can be copied, odd for the
// lower-numbered and even for the other; else the one that can be, with no draw. The draw is made for every battler.
std::optional<std::uint8_t> traced(BattleState &state, std::uint8_t battler) {
	const auto low = static_cast<std::uint8_t>(battler % kSides ^ 1u);
	const auto high = static_cast<std::uint8_t>(state.count == kDoubleCount ? low + kSides : low);
	const bool first = traceable(state, low), second = traceable(state, high);
	if (first && second) {
		return state.rng.next() % 2 == 1 ? low : high;
	}
	return first ? std::optional(low) : second ? std::optional(high) : std::nullopt;
}

void giveAbility(BattleState &state, std::uint8_t battler, std::uint8_t ability) {
	std::uint8_t &has = state.battlers[battler].ability, &own = state.ownAbility[battler];
	if (own == 0) {
		own = has;
	}
	has = (state.battlers[battler].moveEffects & kAbilityOut) != 0 ? std::uint8_t{0} : ability;  // battle-moves-4.md, Gastro Acid
}

Copied tracePass(BattleState &state) {
	Copied copied{};
	if (state.count < kDoubleCount && !(standing(state, 0) && standing(state, 1))) {
		return copied;  // the single battle records draw nothing once a battler is down
	}
	for (std::size_t i = 0; i < state.speedOrder.size();) {
		const std::uint8_t b = state.speedOrder[i++];
		const auto foe = b < state.count ? traced(state, b) : std::nullopt;
		if (foe && standing(state, b) && state.battlers[b].ability == Ability::Trace) {
			giveAbility(state, b, state.battlers[*foe].ability);
			state.shownAbility[b] = state.shownAbility[*foe] = state.battlers[b].ability;
			state.arrivals[b].traced = state.battlers[b].ability;
			state.arrivals[b].tracedFrom = *foe;
			copied[b] = true;
			i = 0;  // the pass begins again
		}
	}
	return copied;
}

void pass(BattleState &state) {
	const Copied copied = tracePass(state);
	for (const std::uint8_t b : state.speedOrder) {
		if (copied[b]) {
			bringWeather(state, b);
			intimidate(state, b);
		}
	}
}

void arrivalPass(BattleState &state, const Data &data) {
	const Copied copied = tracePass(state);
	for (const std::uint8_t b : state.speedOrder) {
		if (copied[b]) {
			arrive(state, b, data);
		}
	}
}

// A pass once a battler of a single battle is down (battle.md, Fainting): one draw for the one left standing, none when
// both are down.
void unpass(BattleState &state) {
	constexpr std::uint32_t kBackBy = 0xEEB9EB65u, kAdded = 0x6073u;  // Lcg::next, undone
	static_assert(kBackBy * 0x41C64E6Du == 1);
	const std::uint32_t now = state.rng.state;
	(void)tracePass(state);
	std::uint32_t draws = 0;
	for (Lcg from{now}; from != state.rng; from.next()) {
		++draws;
	}
	for (state.rng.state = now; draws > 0; --draws) {
		state.rng.state = (state.rng.state - kAdded) * kBackBy;
	}
}

void passFallen(BattleState &state) {
	if (traceable(state, 0) || traceable(state, 1)) {
		state.rng.next();
	}
}

void let(BattleState &state, std::uint8_t battler) {
	state.arrived[battler] = state.turns;
	state.arrivals[battler] = {};
	// `guess`: the slot's last move is cleared as a battler comes in (battle-moves.md, Mimic)
	state.used[battler] = state.chosen[battler] = 0;
	state.mirrored[battler] = 0;  // and the move Mirror Move would play (battle-moves.md, Mirror Move)
	state.protects[battler] = 0;  // `guess`: so is Protect's counter (battle-moves.md, Protect and Detect)
	state.seen[battler] = {};     // and the moves the AI has seen it use (battle.md, The AI's seen moves)
	state.ownAbility[battler] = 0;
	state.cameInTurn[battler] = false;
	state.shownAbility[battler] = 0;  // and the ability it was shown (battle.md, The AI's memory of an ability)
	state.taunted[battler] = 0;   // `guess`: and Taunt's turns (battle-moves.md, Taunt)
	state.charged[battler] = 0;   // and Charge's, as its mark goes on a switch (battle-moves.md, Charge)
	state.encored[battler] = 0;   // and Encore's (battle-moves.md, Encore)
	state.encoreLeft[battler] = 0;
	state.rolls[battler] = 0;     // and Rollout's chain, as its lock goes (battle-moves.md, Rollout)
	state.stockpile[battler] = state.piledDefence[battler] = state.piledSpDefence[battler] = 0;  // and Stockpile's
	// `guess`: and Disable's (battle-moves.md, Disable)
	state.disabled[battler] = state.disableLeft[battler] = 0;
	state.furyCuts[battler] = 0;  // `guess`: and Fury Cutter's count (battle-moves-2.md, Fury Cutter)
	state.perish[battler] = 0;    // and Perish Song's, with its mark (battle-moves.md, Perish Song)
	state.usedMoves[battler] = {};  // and the moves it has used (battle-moves.md, Last Resort)
	for (Battler &b : state.battlers) {
		b.condition &= ~(kInfatuatedBy << battler);  // and those infatuated with it (battle.md, Infatuation)
	}
	for (std::size_t held = 0; held < state.trapper.size(); ++held) {
		if (state.trapper[held] == battler) {
			state.battlers[held].condition &= ~kTrapTurns;
			state.trapper[held] = kNoBattler;
		}
	}
}

void unlock(BattleState &state, std::uint8_t battler) {
	for (std::size_t b = 0; b < state.locked.size(); ++b) {
		if (b == battler || state.lockedBy[b] == battler) {
			state.locked[b] = 0;
			state.lockedBy[b] = kNoBattler;
		}
	}
}

Bench benchOf(BattleState &s, std::uint8_t battler) {
	if (battler == 2 && s.multi) {
		return Bench{s.partnerReserves, s.partnerReserve, s.partnerReserveMember, s.partnerMember, s.playerParty};
	}
	if (battler == 3 && twoFoes(s)) {
		return Bench{s.secondReserves, s.secondReserve, s.secondReserveMember, s.secondMember, s.enemyParty};
	}
	if (battler % kSides == 1) {
		return Bench{s.reserves, s.reserve, s.reserveMember, s.enemyMember, s.enemyParty};
	}
	std::uint8_t &out = battler == 0 ? s.playerMember : s.partnerMember;
	return Bench{s.playerReserves, s.playerBench, s.playerBenchMember, out, s.playerParty};
}

bool sharesParty(const BattleState &s, std::uint8_t battler) {
	return s.count == kDoubleCount && !(battler % kSides == 0 ? s.multi : twoFoes(s));
}

std::uint8_t fallenParty(const BattleState &s, std::uint8_t battler) {
	return sharesParty(s, battler) ? static_cast<std::uint8_t>(battler % kSides) : battler;
}

std::uint8_t placeBeside(BattleState &s, std::uint8_t battler) {
	const std::uint8_t own = benchOf(s, battler).out, other = benchOf(s, battler ^ kSides).out;
	// The second battler's place is not kept where it is the one it began at.
	return other != own ? other : static_cast<std::uint8_t>(battler < kSides ? own + 1 : own - (own > 0 ? 1 : 0));
}

// Forewarn's score of a move (battle.md, Abilities): its power, or for a move of power 1, by its effect.
std::uint32_t forewarnScore(const Move &m) {
	constexpr std::uint32_t kOhkoScore = 150, kCounterScore = 120, kVariedScore = 80;
	if (m.power != 1) {
		return m.power;
	}
	if (m.effect == raw(Effect::OneHitKnockOut)) {
		return kOhkoScore;
	}
	constexpr std::array kCounters{Effect::Counter, Effect::MirrorCoat, Effect::MetalBurst};
	return std::ranges::contains(kCounters, static_cast<Effect>(m.effect)) ? kCounterScore : kVariedScore;
}

// Forewarn as its holder comes in (battle.md, Forewarn): the foes' best-scored move is shown. Each move slot that ties
// the best so far draws once, from a best of 0 on, so status moves and empty slots draw until a move scores. With none
// scored a foe, of two, and one of its moves are drawn after that. The draws pick only the move shown; how is a `guess`: a tie
// goes to the later move on an odd draw.
void forewarn(BattleState &state, std::uint8_t battler, const Data &data) {
	if (state.battlers[battler].ability != raw(Ability::Forewarn) || !standing(state, battler)) {
		return;
	}
	std::uint32_t best = 0;
	std::uint16_t shown = 0;
	for (std::uint8_t foe = battler % kSides ^ 1u; foe < state.count; foe += kSides) {
		if (!standing(state, foe)) {
			continue;
		}
		for (const std::uint16_t id : state.battlers[foe].moves) {
			const std::uint32_t score = id != 0 && id < data.moves.size() ? forewarnScore(data.moves[id]) : 0;
			if (score > best) {
				best = score;
				shown = id;
			} else if (score == best && state.rng.next() % 2 == 1) {
				shown = id;
			}
		}
	}
	if (best == 0) {
		auto foe = static_cast<std::uint8_t>(battler % kSides ^ 1u);
		if (state.count == kDoubleCount && state.rng.next() % 2 == 1) {
			foe += kSides;
		}
		const auto &moves = state.battlers[foe].moves;
		shown = moves[state.rng.next() % moves.size()];
	}
	announced(state, battler, shown);
	showAbility(state, battler);
}

// Frisk as its holder comes in (battle.md, Frisk): of two foes that stand and hold an item, one is drawn to be shown.
void frisk(BattleState &state, std::uint8_t battler) {
	if (state.battlers[battler].ability != raw(Ability::Frisk) || !standing(state, battler)) {
		return;
	}
	const auto foes = foesOf(battler);
	const auto holds = [&](std::uint8_t f) { return f < state.count && standing(state, f) && state.battlers[f].item != 0; };
	const auto *shown = std::ranges::find_if(foes, holds);
	if (std::ranges::all_of(foes, holds) && state.rng.next() % 2 == 0) {  // which is a `guess`: the first on an odd draw, as Trace's
		shown = foes.end() - 1;
	}
	if (shown != foes.end()) {
		announced(state, battler, state.battlers[*shown].item);
	}
}

// The abilities that only a message tells of as their holder comes in: Pressure and Mold Breaker always, Anticipation
// when a foe has a super-effective move (battle.md, The AI's memory of an ability).
void announce(BattleState &state, std::uint8_t battler, const Data &data) {
	const Battler &self = state.battlers[battler];
	if (!standing(state, battler)) {
		return;
	}
	bool told = self.ability == Ability::Pressure || self.ability == Ability::MoldBreaker;
	if (self.ability == Ability::Anticipation) {
		for (std::uint8_t foe = battler % kSides ^ 1u; foe < state.count; foe += kSides) {
			told = told || (standing(state, foe) && std::ranges::any_of(state.battlers[foe].moves, [&](std::uint16_t id) {
				return id != 0 && id < data.moves.size() && data.moves[id].power != 0 &&
				       superEffective(data.moves[id], self, data.types);
			}));
		}
	}
	if (told) {
		announced(state, battler);
		showAbility(state, battler);
	}
}

void arrive(BattleState &state, std::uint8_t battler, const Data &data) {
	state.arrivals[battler].species = state.battlers[battler].species;
	state.foeHpSeen = state.count == kSides ? state.battlers[1].hp : std::uint16_t{0};
	bringWeather(state, battler);
	intimidate(state, battler);
	forewarn(state, battler, data);
	frisk(state, battler);
	announce(state, battler, data);
}

void intimidate(BattleState &state, std::uint8_t battler) {
	if (state.battlers[battler].ability != raw(Ability::Intimidate) || !standing(state, battler)) {
		return;
	}
	constexpr std::array kAttackKept{Ability::ClearBody, Ability::WhiteSmoke, Ability::HyperCutter};
	for (std::uint8_t foe = battler % kSides ^ 1u; foe < state.count; foe += kSides) {
		Battler &f = state.battlers[foe];
		if (standing(state, foe) && state.mist[foe % kSides] == 0 &&
		    !std::ranges::contains(kAttackKept, static_cast<Ability>(f.ability)) &&
		    f.stages[Attack] != kMinStage) {
			--f.stages[Attack];
		}
	}
}

void swapIn(BattleState &state, std::uint8_t battler, std::size_t index, const Data &data) {
	Bench b = benchOf(state, battler);
	const Battler newcomer = b.member[index];
	const std::uint8_t place = b.place[index];
	Battler &going = b.member[index];
	going = state.battlers[battler];
	if (const auto kept = std::exchange(state.roosted[battler], std::nullopt)) {
		going.types = *kept;  // its Flying type back as it leaves (battle-moves.md, Roost)
	}
	if (state.ownAbility[battler] != 0) {
		going.ability = state.ownAbility[battler];
	}
	going.stages.fill(kNeutralStage);
	forgetEffects(going);
	going.status = statusKept(going);  // battle-moves.md, Toxic; battle.md, Abilities
	b.place[index] = b.out;
	for (std::size_t i = index; i + 1 < b.count && b.place[i] > b.place[i + 1]; ++i) {
		std::swap(b.member[i], b.member[i + 1]);
		std::swap(b.place[i], b.place[i + 1]);
	}
	for (std::size_t i = index; i > 0 && b.place[i - 1] > b.place[i]; --i) {
		std::swap(b.member[i], b.member[i - 1]);
		std::swap(b.place[i], b.place[i - 1]);
	}
	Battler &in = state.battlers[battler];
	in = newcomer;
	in.stages.fill(kNeutralStage);
	unlock(state, battler);
	forgetEffects(in);
	let(state, battler);
	arrive(state, battler, data);
	// It came in during the turn: it counts from the next, as one sent in after a faint (battle-moves.md,
	// Roar and Whirlwind).
	state.arrived[battler] = state.turns + 1;
	state.trapper[battler] = kNoBattler;
	b.out = place;
	// The player's last move at the foe: 0 after a new foe, and not known after the player's own switch.
	state.lastMove = 0;
	state.lastMoveUnknown = battler % kSides == 0;
	state.aimedLast[battler] = 0;
}

}  // namespace pt::sim::battle
