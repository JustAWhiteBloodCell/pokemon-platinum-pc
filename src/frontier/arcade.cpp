#include "frontier/arcade.h"

#include <algorithm>
#include <format>
#include <span>

#include "frontier/facility.h"
#include "rom/bytes.h"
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
	w.foeSide = {};
	return drawFacilityTeam(w.trainers[w.battle], w.foes, w.foeMons, seed, data);
}

namespace {

// The challenge record (save section 23 + 0x8E0) as the Arcade lays it out (frontier-arcade.md, The saved challenge).
constexpr std::size_t kKeptBattle = 1, kKeptSpeed = 2, kKeptSlots = 3, kKeptItems = 6, kKeptTrainers = 0xE,
					  kKeptFoes = 0x2A;
constexpr std::uint8_t kModeBits = 7, kSavedBit = 8, kRandomBit = 0x10;

void put16(std::span<std::uint8_t> r, std::size_t at, std::uint16_t v) {
	r[at] = static_cast<std::uint8_t>(v & 0xFF);
	r[at + 1] = static_cast<std::uint8_t>(v >> 8);
}

}  // namespace

void keepArcade(script::ScriptState &s, const ArcadeWork &w) {
	const std::span<std::uint8_t> r = s.frontierChallenge;
	r[0] = static_cast<std::uint8_t>((r[0] & ~(kModeBits | kSavedBit | kRandomBit)) | w.mode | kSavedBit |
									 (w.random ? kRandomBit : 0));
	r[kKeptBattle] = w.battle;
	r[kKeptSpeed] = w.speed;
	std::ranges::copy(w.slots, r.begin() + kKeptSlots);
	for (std::size_t k = 0; k < w.party.size(); ++k) {
		put16(r, kKeptItems + 2 * k, w.party[k].item);
		put16(r, kKeptFoes + 2 * k, w.foes[k]);
	}
	for (std::size_t k = 0; k < w.trainers.size(); ++k) {
		put16(r, kKeptTrainers + 2 * k, w.trainers[k]);
	}
	(void)setRecord(s, w.mode, ArcadeRecord::Streak, w.streak);
}

Result<ArcadeWork> resumeArcade(const script::ScriptState &s, const script::Input *in) {
	constexpr std::uint8_t kMostSpeed = 7;
	const auto &r = s.frontierChallenge;
	ArcadeWork w{.mode = static_cast<std::uint8_t>(r[0] & kModeBits), .battle = r[kKeptBattle]};
	w.random = (r[0] & kRandomBit) != 0;
	w.speed = r[kKeptSpeed];
	if (in == nullptr || w.mode >= kArcadeModes || w.battle >= kSetBattles || w.speed > kMostSpeed) {
		return fail(std::format("184: a challenge kept in mode {} at battle {}, speed {}", w.mode, w.battle, w.speed));
	}
	auto streak = arcadeRecord(s, in, w.mode, ArcadeRecord::Streak);
	if (!streak) {
		return std::unexpected(streak.error());
	}
	w.streak = *streak;
	w.setsCleared = static_cast<std::uint16_t>(w.streak / kSetBattles);
	std::copy_n(r.begin() + kKeptSlots, kArcadeTeam, w.slots.begin());
	if (auto copied = copyFacilityParty(w.party, w.slots, *in, "184"); !copied) {
		return std::unexpected(copied.error());
	}
	for (std::size_t k = 0; k < kArcadeTeam; ++k) {
		w.heldBefore[k] = (*in->facilityParty)[w.slots[k]].item;
	}
	return w;
}

void resumeArcadeSet(ArcadeWork &w, const script::ScriptState &s) {
	const std::span<const std::uint8_t> r = s.frontierChallenge;
	for (std::size_t k = 0; k < kArcadeTeam; ++k) {
		w.party[k].item = rom::le16(r, kKeptItems + 2 * k);
		w.foes[k] = rom::le16(r, kKeptFoes + 2 * k);
	}
	for (std::size_t k = 0; k < w.trainers.size(); ++k) {
		w.trainers[k] = rom::le16(r, kKeptTrainers + 2 * k);
	}
}

Result<void> storeArcade(script::ScriptState &s, const script::Input *in, const ArcadeWork &w) {
	auto best = arcadeRecord(s, in, w.mode, ArcadeRecord::Best);
	if (!best) {
		return std::unexpected(best.error());
	}
	keepArcade(s, w);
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
