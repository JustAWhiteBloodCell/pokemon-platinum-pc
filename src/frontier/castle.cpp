#include "frontier/castle.h"

#include <algorithm>
#include <format>

#include "frontier/facility.h"
#include "script/tower_records.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

// Darach, the Castle's leader, in the single mode only (frontier-castle.md, A new set; `likely`).
constexpr std::array<Leader, 2> kLeaders{{{21, 313}, {49, 314}}};
constexpr std::uint8_t kLeaderModes = 1;
constexpr FacilityRule kCastleRule{kLeaders, kLeaderModes};
constexpr std::array<std::uint8_t, kCastleModes> kRecordBase{0x46, 0x4E};
constexpr std::uint16_t kMost = 9999, kNewSetPoints = 10, kSetBattles = 7;
constexpr std::uint16_t kFirstRank = 1;

std::uint8_t idOf(std::uint8_t mode, CastleRecord r) {
	return static_cast<std::uint8_t>(kRecordBase[mode] + static_cast<std::uint8_t>(r));
}

}  // namespace

Result<std::uint16_t> castleRecord(const script::ScriptState &s, const script::Input *in, std::uint8_t mode,
								   CastleRecord r) {
	if (mode >= kCastleModes) {
		return fail(std::format("the Castle's records of mode {} are not kept", mode));
	}
	if (in == nullptr) {
		return fail("the Castle needs the Frontier's records");
	}
	return script::frontierRecordOf(s, *in, idOf(mode, r), "the Castle");
}

Result<void> setCastleRecord(script::ScriptState &s, std::uint8_t mode, CastleRecord r, std::uint16_t v) {
	if (mode >= kCastleModes) {
		return fail(std::format("the Castle's records of mode {} are not kept", mode));
	}
	s.frontierClears.values[idOf(mode, r)] = std::min(v, kMost);
	return {};
}

Result<CastleWork> newCastle(script::ScriptState &s, const script::Input *in, std::uint8_t mode,
							 const std::array<std::uint8_t, kCastleTeam> &slots) {
	if (mode >= kCastleModes) {
		return fail(std::format("151: mode {} is not made", mode));
	}
	if (in == nullptr || !in->castleBits) {
		return fail("151 needs the save's Castle bits");
	}
	const auto bit = static_cast<std::uint8_t>(1u << mode);
	const script::FrontierClears &c = s.frontierClears;
	const bool goesOn = (((*in->castleBits & ~c.castle) | c.castleSet) & bit) != 0;
	CastleWork w{.mode = mode, .slots = slots};
	if (auto copied = copyFacilityParty(w.party, slots, *in, "151"); !copied) {
		return std::unexpected(copied.error());
	}
	if (goesOn) {
		auto streak = castleRecord(s, in, mode, CastleRecord::Streak);
		if (!streak) {
			return std::unexpected(streak.error());
		}
		w.streak = *streak;
	} else {
		for (const CastleRecord r : {CastleRecord::Points, CastleRecord::PointsUsed}) {
			(void)setCastleRecord(s, mode, r, 0);
		}
		for (const CastleRecord r : {CastleRecord::HealRank, CastleRecord::RentRank, CastleRecord::InfoRank}) {
			(void)setCastleRecord(s, mode, r, kFirstRank);
		}
	}
	w.setsCleared = static_cast<std::uint16_t>(w.streak / kSetBattles);
	auto points = castleRecord(s, in, mode, CastleRecord::Points);
	if (!points) {
		return std::unexpected(points.error());
	}
	w.pointsBefore = *points;
	(void)setCastleRecord(s, mode, CastleRecord::Points, static_cast<std::uint16_t>(*points + kNewSetPoints));
	return w;
}

void notePp(CastleWork &w) {
	for (std::size_t k = 0; k < kCastleTeam; ++k) {
		w.ppBefore[k] = w.party[k].pp;
	}
}

Result<std::uint16_t> awardCastlePoints(script::ScriptState &s, const script::Input *in, CastleWork &w) {
	// Points by HP and status for a copy standing, by the team's PP used, and for a raised foe (frontier-castle.md,
	// Castle Points; `confirmed`).
	constexpr unsigned kStanding = 3, kFull = 3, kHalf = 2, kBelowHalf = 1, kNoStatus = 1, kRaised = 7;
	struct PpStep {
		int most;
		unsigned points;
	};
	constexpr std::array<PpStep, 3> kPpSteps{{{5, 8}, {10, 6}, {15, 4}}};
	unsigned award = 0;
	int used = 0;
	for (std::size_t k = 0; k < kCastleTeam; ++k) {
		const script::FacilityMember &c = w.party[k];
		for (std::size_t m = 0; m < script::kTowerMoves; ++m) {
			used += w.ppBefore[k][m] - c.pp[m];
		}
		if (c.hp == 0) {
			w.fainted = true;
			continue;
		}
		award += kStanding;
		award += c.hp == c.maxHp ? kFull : c.hp >= c.maxHp / 2u ? kHalf : kBelowHalf;
		award += c.status == 0 ? kNoStatus : 0;
	}
	const auto step = std::ranges::find_if(kPpSteps, [&](const PpStep &p) { return used <= p.most; });
	award += step == kPpSteps.end() ? 0 : step->points;
	award += kRaised * static_cast<unsigned>(std::ranges::count(w.looks.level, FoeLevel::Raised));
	const auto points = static_cast<std::uint16_t>(std::max(award, 1u));
	auto now = castleRecord(s, in, w.mode, CastleRecord::Points);
	if (!now) {
		return std::unexpected(now.error());
	}
	(void)setCastleRecord(s, w.mode, CastleRecord::Points,
						  static_cast<std::uint16_t>(std::min<unsigned>(*now + points, kMost)));
	return points;
}

void afterCastleBattle(CastleWork &w) {
	for (script::FacilityMember &c : w.party) {
		c.hp = std::max<std::uint16_t>(c.hp, 1);
		c.status = 0;
	}
	notePp(w);
	w.looks = {};
}

Result<void> newCastleSet(CastleWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data) {
	drawTrainers(w.trainers, kCastleRule, w.mode, w.setsCleared, seed);
	return drawFacilityTeam(w.trainers[w.battle], w.foes, w.foeMons, seed, data);
}

Result<void> nextCastleFoe(CastleWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data) {
	if (w.battle >= kSetBattles) {
		return fail(std::format("159: battle {} is past the set", w.battle));
	}
	return drawFacilityTeam(w.trainers[w.battle], w.foes, w.foeMons, seed, data);
}

Result<void> spendCastlePoints(script::ScriptState &s, const script::Input *in, std::uint8_t mode,
							   std::uint16_t amount) {
	auto points = castleRecord(s, in, mode, CastleRecord::Points);
	auto used = points ? castleRecord(s, in, mode, CastleRecord::PointsUsed) : std::unexpected(points.error());
	if (!used) {
		return std::unexpected(used.error());
	}
	const auto left = *points > amount ? static_cast<std::uint16_t>(*points - amount) : std::uint16_t{0};
	(void)setCastleRecord(s, mode, CastleRecord::Points, left);
	const auto spent = static_cast<std::uint16_t>(std::min<unsigned>(*used + amount, kMost));
	return setCastleRecord(s, mode, CastleRecord::PointsUsed, spent);
}

Result<void> storeCastle(script::ScriptState &s, const script::Input *in, const CastleWork &w) {
	auto best = castleRecord(s, in, w.mode, CastleRecord::Best);
	auto points = best ? castleRecord(s, in, w.mode, CastleRecord::Points) : std::unexpected(best.error());
	if (!points) {
		return std::unexpected(points.error());
	}
	(void)setCastleRecord(s, w.mode, CastleRecord::Streak, w.streak);
	if (w.streak >= *best) {
		(void)setCastleRecord(s, w.mode, CastleRecord::Best, w.streak);
		(void)setCastleRecord(s, w.mode, CastleRecord::PointsAtBest, *points);
	}
	const auto bit = static_cast<std::uint8_t>(1u << w.mode);
	script::FrontierClears &c = s.frontierClears;
	c.castleSet = static_cast<std::uint8_t>(w.setWon ? c.castleSet | bit : c.castleSet & ~bit);
	c.castle = static_cast<std::uint8_t>(w.setWon ? c.castle & ~bit : c.castle | bit);
	return {};
}

}  // namespace pt::frontier
