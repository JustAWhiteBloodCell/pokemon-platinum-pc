// What the battle says as a Pokémon comes in.

#include "apps/battle_screen_arrivals.h"
#include "apps/battle_screen_halts.h"
#include "apps/battle_screen_statuses.h"

#include <algorithm>
#include <array>
#include <utility>

namespace pt::apps::battle_parts {

namespace {

using sim::battle::Ability;
using sim::battle::Arrival;

// What an ability's line shows beside its holder and its own name.
enum class Shows : std::uint8_t { Nothing, Move, Item };

// Bank 368, the first of each line's three forms. The four that bring weather play it before the line: its sound, and the frames to it and on to the line.
struct Announced {
	Ability ability;
	std::uint16_t line;
	Shows shows = Shows::Nothing;
	bool abilityFirst = false;  // its name is in buffer 0, the holder's in buffer 1
	std::uint16_t sound = 0;
	std::uint32_t toSound = 0, toLine = 0;
};
constexpr std::array kAnnounced{
	Announced{Ability::Pressure, 1238},
	Announced{Ability::MoldBreaker, 1087},
	Announced{Ability::Anticipation, 1106, Shows::Nothing, true},
	Announced{Ability::Forewarn, 1109, Shows::Move},
	Announced{Ability::Frisk, 1118, Shows::Item},
	Announced{Ability::Drizzle, 619, Shows::Nothing, false, 2044, 31, 137},
	Announced{Ability::SandStream, 695, Shows::Nothing, false, 2022, 13, 119},
	Announced{Ability::Drought, 698, Shows::Nothing, false, 1532, 13, 147},
	Announced{Ability::SnowWarning, 701, Shows::Nothing, false, 2052, 41, 195},
};
constexpr std::uint16_t kWishCame = 1005, kTraced = 679, kPricked = 429, kStones = 1079, kKeepsPoisonOff = 650, kSpikesGone = 1065;  // kSpikesGone: the player's side, then the foes'
// Who Roar drags out: its line, after the ball's sound (battle-view.md, What is said as one comes in).
constexpr std::uint16_t kDragged = 603, kBallOpens = 1798;
constexpr std::uint32_t kDraggedToSound = 67, kOpensToLine = 92;

// `in`'s arrival in place `b`; another's, or none, says nothing.
Arrival arrivalOf(const BattleState &state, std::uint8_t b, const Battler &in) {
	const Arrival &arrival = state.arrivals[b & 3u];
	return arrival.species == in.species ? arrival : Arrival{};
}

void announce(const StageTeller &teller, std::uint8_t b, const Arrival &arrival) {
	const auto *row = std::ranges::find(kAnnounced, static_cast<Ability>(arrival.ability), &Announced::ability);
	if (row == kAnnounced.end()) {
		return;
	}
	if (row->sound != 0 && teller.scene()) {
		teller.beats.push_back(wait(row->toSound));
		teller.beats.push_back(sound(row->sound));
		teller.beats.push_back(wait(row->toLine));
	}
	Beat said{.entry = static_cast<std::uint16_t>(row->line + teller.form(b)), .side = b};
	if (row->shows == Shows::Item) {
		said.item = arrival.told;
	} else {
		said.ability = arrival.ability;
		said.move = row->shows == Shows::Move ? arrival.told : std::uint16_t{0};
	}
	said.moveFirst = row->abilityFirst;
	say(teller, said);
}

}  // namespace

std::uint16_t lostToHazards(const BattleState &state, std::uint8_t b, const Battler &in) {
	const Arrival met = arrivalOf(state, b, in);
	return static_cast<std::uint16_t>(met.pricked + met.rocks);
}

// What Toxic Spikes did to battler `b`.
void tellSpikes(const StageTeller &teller, std::uint8_t b, sim::battle::SpikesMet met) {
	using sim::battle::Ailment, sim::battle::SpikesMet;
	const auto poisoned = [&](Ailment poison) {
		std::array<std::uint16_t, 4> unread{};  // only a sleep's rest reads HP
		tellGiven(teller, {.battler = b, .target = b, .given = {{.ailment = poison, .battler = b}}}, unread);
	};
	switch (met) {
	case SpikesMet::None: break;
	case SpikesMet::Poisoned: poisoned(Ailment::Poison); break;
	case SpikesMet::BadlyPoisoned: poisoned(Ailment::BadPoison); break;
	case SpikesMet::TakenUp:
		say(teller, {.entry = static_cast<std::uint16_t>(kSpikesGone + b % sim::battle::kSides), .side = b});
		break;
	case SpikesMet::KeptOff:
		say(teller, {.entry = static_cast<std::uint16_t>(kKeepsPoisonOff + teller.form(b)), .side = b, .ability = teller.who(b).ability});
		break;
	}
}

void tellComing(const StageTeller &teller, std::uint8_t b, std::span<const std::uint8_t> foes, const BattleState &state,
				std::uint16_t hp) {
	const Arrival arrival = arrivalOf(state, b, teller.who(b));
	tellSpikes(teller, b, arrival.spikes);
	for (const auto &[lost, line] : {std::pair{arrival.pricked, kPricked}, std::pair{arrival.rocks, kStones}}) {
		if (lost != 0) {
			hp = static_cast<std::uint16_t>(hp - std::min(hp, lost));
			teller.beats.push_back({.kind = Beat::Kind::Drain, .side = b, .hp = hp});
			say(teller, {.entry = static_cast<std::uint16_t>(line + teller.form(b)), .side = b});
		}
	}
	if (arrival.traced != 0 && arrival.tracedFrom < state.count) {
		say(teller, {.entry = static_cast<std::uint16_t>(kTraced + pairForm(teller.form(b), teller.form(arrival.tracedFrom))), .side = b,
					 .other = arrival.tracedFrom, .otherAbility = arrival.traced});
	}
	announce(teller, b, arrival);
	tellIntimidate(teller, b, foes, state);
}

bool dragsOut(const sim::battle::Data &data, const sim::battle::Action &action) {
	return action.move < data.moves.size() && data.moves[action.move].effect == raw(sim::battle::Effect::Roar);
}

std::optional<std::uint8_t> emptiedBy(const sim::battle::Data &data, const sim::battle::Action &action) {
	using sim::battle::Effect;
	if (!action.hit || action.move >= data.moves.size()) {
		return std::nullopt;
	}
	switch (static_cast<Effect>(data.moves[action.move].effect)) {
	case Effect::BatonPass:
	case Effect::HealingWish:
	case Effect::UTurn: return static_cast<std::uint8_t>(action.battler & 3);
	case Effect::Roar: return static_cast<std::uint8_t>(action.target & 3);
	default: return std::nullopt;
	}
}

void tellWished(const StageTeller &teller, std::uint8_t b, std::span<std::uint16_t> hp) {
	hp[b] = 0;
	teller.beats.push_back({.kind = Beat::Kind::Drain, .side = b});
	tellFall(teller, b);
}

void tellWish(const StageTeller &teller, std::uint8_t b, std::span<std::uint16_t> hp) {
	say(teller, {.entry = kWishCame});
	hp[b] = teller.who(b).maxHp;
	teller.beats.push_back({.kind = Beat::Kind::Drain, .side = b, .hp = hp[b]});
}

void tellBrought(const StageTeller &teller, std::uint8_t b, bool dragged, std::span<const std::uint8_t> foes, const BattleState &state,
				 std::span<std::uint16_t> hp) {
	if (dragged) {
		teller.beats.push_back(wait(kDraggedToSound));
		teller.beats.push_back(sound(kBallOpens, panOf(b)));
		teller.beats.push_back(wait(kOpensToLine));
		say(teller, {.entry = static_cast<std::uint16_t>(kDragged + teller.form(b)), .side = b});
	}
	tellComing(teller, b, foes, state, hp[b]);
	hp[b] = static_cast<std::uint16_t>(hp[b] - std::min(hp[b], lostToHazards(state, b, teller.who(b))));
}

void tellOpeners(const StageTeller &teller, const BattleState &state) {
	for (const std::uint8_t b : state.speedOrder) {
		if (b < state.count) {
			tellComing(teller, b, foesBySpeed(state, b), state, teller.who(b).hp);
		}
	}
}

}  // namespace pt::apps::battle_parts
