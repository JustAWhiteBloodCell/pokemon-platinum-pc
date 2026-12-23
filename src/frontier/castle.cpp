#include "frontier/castle.h"

#include <algorithm>
#include <format>
#include <vector>

#include "frontier/facility.h"
#include "script/tower_records.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

// Darach, the Castle's leader, in the single mode only (castle-battle-setup.txt part 3, `likely`).
constexpr std::array<Leader, 2> kLeaders{{{21, 313}, {49, 314}}};
constexpr std::uint8_t kLeaderModes = 1;
constexpr FacilityRule kCastleRule{kLeaders, kLeaderModes};
constexpr std::array<std::uint8_t, kCastleModes> kRecordBase{0x46, 0x4E};
constexpr std::uint16_t kMost = 9999, kNewSetPoints = 10, kSetBattles = 7;
constexpr std::uint16_t kFirstRank = 1;

// The IVs of a trainer's team, by its index (frontier-common.txt part 3; 3 below 100 `confirmed` by
// tools/harness/frontier_castle_set.py).
struct IvStep {
	std::uint16_t below;
	std::uint8_t ivs;
};
constexpr std::array<IvStep, 7> kIvs{{{100, 3}, {120, 6}, {140, 9}, {160, 12}, {180, 15}, {200, 18}, {220, 21}}};
constexpr std::uint8_t kTopIvs = 31;
constexpr unsigned kRejections = 50;

std::uint8_t ivsOf(std::uint16_t trainer) {
	const auto step = std::ranges::find_if(kIvs, [&](const IvStep &v) { return trainer < v.below; });
	return step == kIvs.end() ? kTopIvs : step->ivs;
}

std::uint8_t idOf(std::uint8_t mode, CastleRecord r) {
	return static_cast<std::uint8_t>(kRecordBase[mode] + static_cast<std::uint8_t>(r));
}

// The foe's three for trainer `w.trainers[w.battle]` (frontier-castle.md, A new set): draws over the trainer's list,
// a set drawn again while its species or item is an earlier pick's, up to 50 times; then their members.
Result<void> drawFoes(CastleWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data) {
	const std::uint16_t trainer = w.trainers[w.battle];
	if (trainer >= data.trainers.size() || data.trainers[trainer].sets.empty()) {
		return fail(std::format("the Castle's trainer {} has no sets", trainer));
	}
	const std::vector<std::uint16_t> &list = data.trainers[trainer].sets;
	std::vector<std::uint16_t> species, items;
	unsigned rejected = 0;
	for (std::size_t k = 0; k < kCastleTeam;) {
		const std::uint16_t s = list[fieldDraw(seed) % list.size()];
		if (s >= data.sets.size()) {
			return fail(std::format("the Castle's trainer {} names set {}, past the sets", trainer, s));
		}
		const formats::frontier::FacilitySet &set = data.sets[s];
		if (rejected < kRejections &&
			(std::ranges::contains(species, set.species) || std::ranges::contains(items, set.item))) {
			++rejected;
			continue;
		}
		w.foes[k++] = s;
		species.push_back(set.species);
		items.push_back(set.item);
	}
	for (std::size_t k = 0; k < kCastleTeam; ++k) {
		w.foeMons[k] = facilityMember(w.foes[k], ivsOf(trainer), seed, data);
	}
	return {};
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

Result<void> newCastleSet(CastleWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data) {
	drawTrainers(w.trainers, kCastleRule, w.mode, w.setsCleared, seed);
	return drawFoes(w, seed, data);
}

Result<void> nextCastleFoe(CastleWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data) {
	if (w.battle >= kSetBattles) {
		return fail(std::format("159: battle {} is past the set", w.battle));
	}
	return drawFoes(w, seed, data);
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
