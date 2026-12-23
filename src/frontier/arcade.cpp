#include "frontier/arcade.h"

#include <algorithm>
#include <format>

#include "frontier/facility.h"
#include "script/tower_records.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

// Dahlia, the Arcade's leader, in the single mode only (frontier-arcade.md, A new set).
constexpr std::array<Leader, 2> kLeaders{{{21, 311}, {49, 312}}};
constexpr std::uint8_t kLeaderModes = 1;
constexpr FacilityRule kArcadeRule{kLeaders, kLeaderModes};
// A mode's best streak and streak are records kFirstRecord + 2 × mode and the one after it.
constexpr std::uint8_t kFirstRecord = 0x5E, kRecordsPerMode = 2;
constexpr std::uint16_t kMost = 9999, kSetBattles = 7;
constexpr std::uint8_t kFirstSpeed = 3;

// The board's speed for a set, by the sets cleared (frontier-arcade.md, A new set).
struct SpeedStep {
	std::uint16_t from;
	std::uint8_t speed;
};
constexpr std::array<SpeedStep, 2> kSpeeds{{{7, 5}, {4, 4}}};

std::uint8_t idOf(std::uint8_t mode, ArcadeRecord r) {
	return static_cast<std::uint8_t>(kFirstRecord + kRecordsPerMode * mode + static_cast<std::uint8_t>(r));
}

Result<void> setRecord(script::ScriptState &s, std::uint8_t mode, ArcadeRecord r, std::uint16_t v) {
	if (mode >= kArcadeModes) {
		return fail(std::format("the Arcade's records of mode {} are not kept", mode));
	}
	s.frontierClears.values[idOf(mode, r)] = std::min(v, kMost);
	return {};
}

}  // namespace

Result<std::uint16_t> arcadeRecord(const script::ScriptState &s, const script::Input *in, std::uint8_t mode,
								   ArcadeRecord r) {
	if (mode >= kArcadeModes) {
		return fail(std::format("the Arcade's records of mode {} are not kept", mode));
	}
	if (in == nullptr) {
		return fail("the Arcade needs the Frontier's records");
	}
	return script::frontierRecordOf(s, *in, idOf(mode, r), "the Arcade");
}

Result<ArcadeWork> newArcade(const script::ScriptState &s, const script::Input *in, std::uint8_t mode,
							 const std::array<std::uint8_t, kArcadeTeam> &slots) {
	if (mode >= kArcadeModes) {
		return fail(std::format("184: mode {} is not made", mode));
	}
	if (in == nullptr || !in->arcadeBits) {
		return fail("184 needs the save's Arcade bits");
	}
	const auto bit = static_cast<std::uint8_t>(1u << mode);
	const script::FrontierClears &c = s.frontierClears;
	const bool goesOn = (((*in->arcadeBits & ~c.arcade) | c.arcadeSet) & bit) != 0;
	ArcadeWork w{.mode = mode, .speed = kFirstSpeed, .slots = slots};
	if (auto copied = copyFacilityParty(w.party, slots, *in, "184"); !copied) {
		return std::unexpected(copied.error());
	}
	for (std::size_t k = 0; k < kArcadeTeam; ++k) {
		w.heldBefore[k] = (*in->facilityParty)[slots[k]].item;
	}
	if (goesOn) {
		auto streak = arcadeRecord(s, in, mode, ArcadeRecord::Streak);
		if (!streak) {
			return std::unexpected(streak.error());
		}
		w.streak = *streak;
	}
	w.setsCleared = static_cast<std::uint16_t>(w.streak / kSetBattles);
	return w;
}

Result<void> newArcadeSet(ArcadeWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data) {
	drawTrainers(w.trainers, kArcadeRule, w.mode, w.setsCleared, seed);
	if (auto drawn = drawFacilityTeam(w.trainers[w.battle], w.foes, w.foeMons, seed, data); !drawn) {
		return drawn;
	}
	const auto step = std::ranges::find_if(kSpeeds, [&](const SpeedStep &p) { return w.setsCleared >= p.from; });
	w.speed = step == kSpeeds.end() ? kFirstSpeed : step->speed;
	return {};
}

Result<void> nextArcadeFoe(ArcadeWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data) {
	if (w.battle >= kSetBattles) {
		return fail(std::format("190: battle {} is past the set", w.battle));
	}
	return drawFacilityTeam(w.trainers[w.battle], w.foes, w.foeMons, seed, data);
}

Result<void> storeArcade(script::ScriptState &s, const script::Input *in, const ArcadeWork &w) {
	auto best = arcadeRecord(s, in, w.mode, ArcadeRecord::Best);
	if (!best) {
		return std::unexpected(best.error());
	}
	(void)setRecord(s, w.mode, ArcadeRecord::Streak, w.streak);
	if (w.streak > *best) {
		(void)setRecord(s, w.mode, ArcadeRecord::Best, w.streak);
	}
	const auto bit = static_cast<std::uint8_t>(1u << w.mode);
	script::FrontierClears &c = s.frontierClears;
	c.arcadeSet = static_cast<std::uint8_t>(w.setWon ? c.arcadeSet | bit : c.arcadeSet & ~bit);
	c.arcade = static_cast<std::uint8_t>(w.setWon ? c.arcade & ~bit : c.arcade | bit);
	return {};
}

std::uint16_t arcadeSetPoints(const ArcadeWork &w) {
	// By the sets cleared 0-7, then kPointsPast; Dahlia's sets kLeaderPoints (frontier-arcade.md, 191's cases).
	constexpr std::array<std::uint16_t, 8> kSetPoints{0, 2, 2, 2, 2, 4, 4, 5};
	constexpr std::uint16_t kPointsPast = 6, kLeaderPoints = 20, kSilver = 21, kGold = 49;
	if (w.mode == 0 && (w.streak == kSilver || w.streak == kGold)) {
		return kLeaderPoints;
	}
	return w.setsCleared < kSetPoints.size() ? kSetPoints[w.setsCleared] : kPointsPast;
}

}  // namespace pt::frontier
