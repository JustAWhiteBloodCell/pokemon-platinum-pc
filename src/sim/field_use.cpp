#include "sim/field.h"

#include <algorithm>
#include <format>
#include <limits>
#include <string>
#include <utility>
#include "formats/encounters.h"
#include "fs/tree.h"
#include "script/movement.h"
#include "sim/field_parts.h"

namespace pt::sim {

using namespace field_parts;

Result<BikeCheck> FieldWorld::bikeCheck(const FieldState &state, const script::ScriptState &scripts) {
	auto companion = script::flag(scripts, kCompanionFlag);
	auto keep = companion ? script::flag(scripts, kKeepBikeFlag) : companion;
	if (!keep) {
		return fail(keep.error().message);
	}
	auto here = permission(state.zone, state.x, state.z);
	auto flags = here ? source_->zoneFlags(state.zone) : std::unexpected(here.error());
	if (!flags) {
		return std::unexpected(flags.error());
	}
	// In the game's order: 201's bit (script-commands/200-299.md, Command 201) and, on the bike, a narrow bridge's
	// tile, 0x76-0x7D, where the player cannot get off; the tiles the bike cannot stand on, 3 and 0xA4-0xA7; and a zone
	// without the bike's bit.
	constexpr std::uint16_t kBikesBit = 0x1000;
	constexpr std::uint8_t kBehaviourMask = 0xFF, kDeepGrass = 3, kFirstNoBike = 0xA4, kLastNoBike = 0xA7;
	constexpr std::uint8_t kFirstBridge = 0x76, kLastBridge = 0x7D;
	const auto behaviour = static_cast<std::uint8_t>(*here & kBehaviourMask);
	const bool noBikeTile = behaviour == kDeepGrass || (behaviour >= kFirstNoBike && behaviour <= kLastNoBike);
	const bool onBridge = state.ride == Ride::Bike && behaviour >= kFirstBridge && behaviour <= kLastBridge;
	return *companion                                                       ? BikeCheck::Companion
		   : *keep || scripts.slopeRide || onBridge                         ? BikeCheck::CantGetOff
		   : noBikeTile || (*flags & kBikesBit) == 0 || state.ride == Ride::Surf ? BikeCheck::NotHere
																			 : BikeCheck::Allowed;
}

Result<void> FieldWorld::useBike(FieldState &state, script::ScriptState &scripts) {
	if (state.motion != Motion::Stand || !scripts.contexts.empty() || state.partyUse || state.climb) {
		return fail("the Bicycle while the player moves or a script runs");
	}
	auto allowed = bikeCheck(state, scripts);
	if (!allowed) {
		return std::unexpected(allowed.error());
	}
	if (*allowed != BikeCheck::Allowed) {
		return fail(std::format("the Bicycle is not allowed here (check {})", static_cast<int>(*allowed)));
	}
	if (state.ride == Ride::Bike) {
		state.ride = Ride::Walk;
		scripts.music.reset();
	} else {
		state.ride = Ride::Bike;
		scripts.music = script::kBikeMusic;
	}
	state.speed = 0;
	return {};
}

std::optional<PartyUse> partyUseOf(std::uint16_t move) {
	// The moves' numbers (moves.md).
	constexpr std::array<std::pair<std::uint16_t, PartyUse>, 7> kUses{{
		{19, PartyUse::Fly},
		{91, PartyUse::Dig},
		{100, PartyUse::Teleport},
		{148, PartyUse::Flash},
		{230, PartyUse::SweetScent},
		{432, PartyUse::Defog},
		{448, PartyUse::Chatter},
	}};
	const auto use = std::ranges::find(kUses, move, &std::pair<std::uint16_t, PartyUse>::first);
	return use == kUses.end() ? std::nullopt : std::optional{use->second};
}

Result<UseCheck> FieldWorld::check(const FieldState &state, const script::ScriptState &scripts, const Party &party,
								   PartyUse use) {
	// Chatter's check reads no header and no flag.
	if (use == PartyUse::Chatter) {
		const bool distorted = state.zone >= distortion::kFirstZone && state.zone <= distortion::kLastZone;
		return distorted ? UseCheck::NotHere : UseCheck::Allowed;
	}
	auto flags = source_->zoneFlags(state.zone);
	if (!flags) {
		return std::unexpected(flags.error());
	}
	// The retire and park flags block Fly and Teleport, and the park flag Sweet Scent (field-movement.md, From the
	// party menu).
	constexpr std::uint16_t kRetireFlag = 0x967, kParkFlag = 0x979;
	std::array<bool, 3> on{};
	for (std::size_t i = 0; const std::uint16_t f : {kCompanionFlag, kRetireFlag, kParkFlag}) {
		auto set = script::flag(scripts, f);
		if (!set) {
			return fail(set.error().message);
		}
		on[i++] = *set;
	}
	const auto [companion, retire, park] = on;
	constexpr std::uint16_t kTypeMask = 0x7F, kDigBit = 0x4000, kFlyBit = 0x8000;
	constexpr std::uint8_t kCave = 3, kTypeOne = 1, kFlyBadge = 2, kDefogBadge = 4;
	const std::uint16_t type = *flags & kTypeMask;
	const bool fly = (*flags & kFlyBit) != 0;
	const auto badge = [&](std::uint8_t b) { return (party.badges >> b & 1) != 0; };
	switch (use) {
	case PartyUse::Fly:
		return !badge(kFlyBadge) ? UseCheck::NoBadge
			   : !fly           ? UseCheck::NotHere
			   : companion      ? UseCheck::Companion
			   : retire || park ? UseCheck::NotHere
								: UseCheck::Allowed;
	case PartyUse::Teleport:
		return !fly || type == kTypeOne ? UseCheck::NotHere
			   : companion             ? UseCheck::Companion
			   : retire || park        ? UseCheck::NotHere
									   : UseCheck::Allowed;
	case PartyUse::Dig:
	case PartyUse::EscapeRope:
		return type != kCave || (*flags & kDigBit) == 0 ? UseCheck::NotHere
			   : companion                            ? UseCheck::Companion
													  : UseCheck::Allowed;
	case PartyUse::SweetScent: return park ? UseCheck::NotHere : UseCheck::Allowed;
	case PartyUse::Chatter: break;
	case PartyUse::Flash: return state.weather == kDarkWeather ? UseCheck::Allowed : UseCheck::NotHere;
	case PartyUse::Defog:
		return !badge(kDefogBadge)             ? UseCheck::NoBadge
			   : state.weather == kFogWeather ? UseCheck::Allowed
											 : UseCheck::NotHere;
	}
	return fail("an unknown party menu use");
}

Result<void> FieldWorld::use(FieldState &state, script::ScriptState &scripts, const script::Files &files,
							 const Party &party, PartyUse use, std::uint8_t slot, std::optional<Location> to) {
	if (state.motion != Motion::Stand || !scripts.contexts.empty() || state.partyUse || state.climb) {
		return fail("a party menu use while the player moves or a script runs");
	}
	auto allowed = check(state, scripts, party, use);
	if (!allowed) {
		return std::unexpected(allowed.error());
	}
	if (*allowed != UseCheck::Allowed) {
		return fail(std::format("the party menu does not allow this use here (check {})", static_cast<int>(*allowed)));
	}
	switch (use) {
	case PartyUse::Flash:
	case PartyUse::Chatter:
	case PartyUse::Defog: {
		const std::uint16_t script = use == PartyUse::Flash     ? kFlashScript
									 : use == PartyUse::Chatter ? kChatterScript
																: kDefogScript;
		if (auto started = startScript(state, scripts, files, script);
			!started) {
			return started;
		}
		if (auto set = script::setVariable(scripts, kPartySlotVariable, slot); !set) {
			return fail(set.error().message);
		}
		return {};
	}
	case PartyUse::Teleport:
		if (!to) {
			return fail("Teleport: no heal point to go to");
		}
		state.partyUse = Using{use, 0, *to};
		return {};
	case PartyUse::Dig:
	case PartyUse::EscapeRope:
		if (!state.escape) {
			return fail("Dig or the Escape Rope: no escape location yet");
		}
		state.partyUse = Using{use, 0, *state.escape};
		return {};
	case PartyUse::SweetScent: state.partyUse = Using{use, 0, {}}; return {};
	case PartyUse::Fly: {
		auto towns = flyTowns(scripts);
		if (!towns) {
			return std::unexpected(towns.error());
		}
		if (!to || !std::ranges::contains(*towns, *to)) {
			return fail("Fly: not to an open town's tile");
		}
		state.partyUse = Using{use, 0, *to};
		return {};
	}
	}
	return fail("an unknown party menu use");
}


namespace {

// A warping use's frames: of its warp, counting the A as 1, and from the warp to the first the pad is read on.
std::pair<std::uint16_t, std::uint16_t> warpFrames(PartyUse use) {
	switch (use) {
	case PartyUse::Dig: return {kDigFrames, kPartyArrivalFrames};
	case PartyUse::Fly: return {flyFrames, kFlyArrivalFrames};
	case PartyUse::EscapeRope: return {kRopeFrames, kRopeArrivalFrames};
	case PartyUse::Teleport:
	case PartyUse::Defog:
	case PartyUse::Flash:
	case PartyUse::Chatter:
	case PartyUse::SweetScent: break;
	}
	return {teleportFrames, kPartyArrivalFrames};
}

// The turns a warping use makes before its warp or after it, as the harness recorded them (field-movement.md, From
// the party menu).
std::span<const SpinStep> spinOf(PartyUse use, bool afterWarp) {
	using Spin = std::span<const SpinStep>;
	switch (use) {
	case PartyUse::EscapeRope: return afterWarp ? Spin() : Spin(kRopeSpin);
	case PartyUse::Dig: return afterWarp ? Spin(kDigArrivalSpin) : Spin(kDigSpin);
	case PartyUse::Teleport: return afterWarp ? Spin(kTeleportArrivalSpin) : Spin(kTeleportSpin);
	case PartyUse::Fly: return afterWarp ? Spin() : Spin(kFlySpin);
	case PartyUse::Defog:
	case PartyUse::Flash:
	case PartyUse::Chatter:
	case PartyUse::SweetScent: break;
	}
	return {};
}

}  // namespace

Result<FieldState> Field::playUse(const FieldState &state, const script::ScriptState &scripts) {
	FieldState next = state;
	++next.frames;
	next.scented = false;
	const Using u{next.partyUse->use, static_cast<std::uint16_t>(next.partyUse->elapsed + 1), next.partyUse->to};
	next.partyUse = u;
	if (u.use == PartyUse::SweetScent) {
		if (u.elapsed == sweetScentFrames) {
			next.partyUse.reset();
			next.scented = true;
		}
		return next;
	}
	const auto [warpFrame, arrival] = warpFrames(u.use);
	const std::span<const SpinStep> spin = spinOf(u.use, u.elapsed > warpFrame);
	for (const SpinStep &step : spin) {
		if (step.frame == u.elapsed) {
			next.facing = step.facing;
		}
	}
	if (u.elapsed + 1 == warpFrame + arrival) {
		next.partyUse.reset();
	}
	if (u.elapsed != warpFrame) {
		return next;
	}
	auto ground = world_->height(u.to.zone, u.to.x, u.to.z, 0);
	if (!ground) {
		return std::unexpected(ground.error());
	}
	next.previousZone = next.zone;
	next.zone = u.to.zone;
	next.x = u.to.x;
	next.z = u.to.z;
	next.y = *ground != FieldWorld::noHeight ? static_cast<std::int32_t>(*ground) : 0;
	next.facing = u.use == PartyUse::EscapeRope ? u.to.facing : Facing::Down;
	next.motion = Motion::Stand;
	next.frame = next.length = 0;
	next.ride = Ride::Walk;
	next.arrived = Arrival::Warped;
	next.push.reset();
	next.talking.reset();
	next.scripted.clear();
	if (auto entered = world_->enter(next, scripts); !entered) {
		return std::unexpected(entered.error());
	}
	return next;
}

}  // namespace pt::sim
