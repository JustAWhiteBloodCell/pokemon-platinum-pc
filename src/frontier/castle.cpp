#include "frontier/castle.h"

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

namespace {

// The challenge record (save section 23 + 0x8E0) as the Castle lays it out (frontier-castle.md, The saved challenge),
// with four places a member and a foe.
constexpr std::size_t kKeptMode = 0, kKeptBattle = 1, kKeptSlots = 3, kKeptTrainers = 6, kKeptHp = 0x22, kKeptPp = 0x2A,
					  kKeptStatus = 0x3C, kKeptItems = 0x4C, kKeptFoes = 0x54, kKeptPlaces = 4;
constexpr std::uint8_t kModeBits = 7, kSavedBit = 8;
static_assert(kKeptFoes + 2 * kKeptPlaces <= script::kChallengeBytes);

void put(std::span<std::uint8_t> r, std::size_t at, std::uint32_t v, std::size_t bytes) {
	for (std::size_t i = 0; i < bytes; ++i) {
		r[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
	}
}

}  // namespace

void keepCastle(script::ScriptState &s, const CastleWork &w) {
	const std::span<std::uint8_t> r = s.frontierChallenge;
	r[kKeptMode] = static_cast<std::uint8_t>((r[kKeptMode] & ~(kModeBits | kSavedBit)) | w.mode | kSavedBit);
	r[kKeptBattle] = w.battle;
	(void)setCastleRecord(s, w.mode, CastleRecord::Streak, w.streak);
	for (std::size_t k = 0; k < w.trainers.size(); ++k) {
		put(r, kKeptTrainers + 2 * k, w.trainers[k], 2);
	}
	std::ranges::copy(w.slots, r.begin() + kKeptSlots);
	for (std::size_t k = 0; k < kCastleTeam; ++k) {
		const script::FacilityMember &p = w.party[k];
		put(r, kKeptHp + 2 * k, p.hp, 2);
		std::ranges::copy(p.pp, r.begin() + static_cast<std::ptrdiff_t>(kKeptPp + script::kTowerMoves * k));
		put(r, kKeptStatus + 4 * k, p.status, 4);
		put(r, kKeptItems + 2 * k, p.item, 2);
		put(r, kKeptFoes + 2 * k, w.foes[k], 2);
	}
}

bool castleKept(const script::ScriptState &s) {
	return (s.frontierChallenge[kKeptMode] & kSavedBit) != 0;
}

Result<CastleWork> resumeCastle(const script::ScriptState &s, const script::Input *in) {
	const auto &r = s.frontierChallenge;
	CastleWork w{.mode = static_cast<std::uint8_t>(r[kKeptMode] & kModeBits), .battle = r[kKeptBattle]};
	if (in == nullptr || w.mode >= kCastleModes || w.battle >= kSetBattles) {
		return fail(std::format("151: a challenge kept in mode {} at battle {}", w.mode, w.battle));
	}
	auto streak = castleRecord(s, in, w.mode, CastleRecord::Streak);
	auto points = streak ? castleRecord(s, in, w.mode, CastleRecord::Points) : streak;
	if (!points) {
		return std::unexpected(points.error());
	}
	w.streak = *streak;
	w.setsCleared = static_cast<std::uint16_t>(w.streak / kSetBattles);
	w.pointsBefore = *points;
	std::copy_n(r.begin() + kKeptSlots, kCastleTeam, w.slots.begin());
	if (auto copied = copyFacilityParty(w.party, w.slots, *in, "151"); !copied) {
		return std::unexpected(copied.error());
	}
	return w;
}

Result<void> resumeCastleSet(CastleWork &w, const script::ScriptState &s, std::uint32_t &seed,
							 const script::Input::FacilitySets &data) {
	const std::span<const std::uint8_t> r = s.frontierChallenge;
	for (std::size_t k = 0; k < kCastleTeam; ++k) {
		script::FacilityMember &p = w.party[k];
		p.hp = std::min(rom::le16(r, kKeptHp + 2 * k), p.maxHp);
		const auto pp = r.begin() + static_cast<std::ptrdiff_t>(kKeptPp + script::kTowerMoves * k);
		std::copy_n(pp, p.pp.size(), p.pp.begin());
		p.status = rom::le32(r, kKeptStatus + 4 * k);
		p.item = rom::le16(r, kKeptItems + 2 * k);
	}
	for (std::size_t k = 0; k < w.trainers.size(); ++k) {
		w.trainers[k] = rom::le16(r, kKeptTrainers + 2 * k);
	}
	const std::uint8_t ivs = facilityIvs(w.trainers[w.battle]);
	for (std::size_t k = 0; k < kKeptPlaces; ++k) {
		const std::uint16_t set = rom::le16(r, kKeptFoes + 2 * k);
		if (set >= data.sets.size()) {
			return fail(std::format("152: a challenge kept with foe set {}", set));
		}
		const script::TowerFoeMon mon = facilityMember(set, ivs, seed, data);  // the fourth place only takes its draws
		if (k < kCastleTeam) {
			w.foes[k] = set;
			w.foeMons[k] = mon;
		}
	}
	return {};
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
