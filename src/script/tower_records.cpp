#include "script/tower_records.h"

#include <algorithm>
#include <format>

#include "script/command_parts.h"

namespace pt::script {

namespace {

constexpr std::uint8_t kNoCounterMode = 5, kWifiMode = 6, kLinkRoomMode = 4, kPartnerMode = 2;
constexpr std::size_t kCounterModes = 6;
constexpr std::uint16_t kMostRecord = 9999, kMostCounter = 0xFFFE, kMostPoints = 9999;

std::size_t counterAt(std::uint8_t mode) {
	return kPointsCounters + 2 * std::min<std::size_t>(mode, kCounterModes - 1);
}

void put16(TowerPoints &p, std::size_t at, std::uint16_t v) {
	p[at] = static_cast<std::uint8_t>(v);
	p[at + 1] = static_cast<std::uint8_t>(v >> 8);
}

// Record ids by mode: the best streak 2 × mode, the current one 2 × mode + 1 (mode 6's are past the u16 records).
Result<std::uint8_t> bestRecord(std::uint8_t mode, std::string_view who) {
	if (mode >= kWifiMode) {
		return fail(std::format("{}: the records of mode {} are not kept", who, mode));
	}
	return static_cast<std::uint8_t>(2 * mode);
}

}  // namespace

Result<TowerPoints> towerPointsOf(const ScriptState &s, const Input &in, std::string_view who) {
	if (s.towerPoints) {
		return *s.towerPoints;
	}
	if (!in.towerPoints) {
		return fail(std::format("{} needs the Tower's points record", who));
	}
	return *in.towerPoints;
}

Result<TowerPoints *> towerPointsToWrite(ScriptState &s, const Input &in, std::string_view who) {
	auto now = towerPointsOf(s, in, who);
	if (!now) {
		return std::unexpected(now.error());
	}
	s.towerPoints = *now;
	return &*s.towerPoints;
}

std::uint16_t setsPlayedOf(const TowerPoints &p, std::uint8_t mode) {
	return rom::le16(p, counterAt(mode));
}

bool streakRuns(const TowerPoints &p, std::uint8_t mode) {
	return (rom::le16(p, kPointsFlags) >> (kStreakRunsBit + mode) & 1) != 0;
}

Result<std::uint16_t> frontierRecordOf(const ScriptState &s, const Input &in, std::uint8_t id, std::string_view who) {
	if (id >= kFrontierRecordIds) {
		return fail(std::format("{}: Frontier record {} is past the u16 records", who, id));
	}
	const FrontierClears &c = s.frontierClears;
	if (c.values[id]) {
		return *c.values[id];
	}
	if ((c.records[id / 8] >> id % 8 & 1) != 0) {
		return 0;
	}
	if ((c.ones[id / 8] >> id % 8 & 1) != 0) {
		return 1;
	}
	if (!in.frontierRecords) {
		return fail(std::format("{} needs the Frontier's records", who));
	}
	return (*in.frontierRecords)[id];
}

Result<void> endTowerSet(ScriptState &s, const Input &in, TowerWork &w, bool won, std::string_view who) {
	constexpr std::uint16_t kWonBattlesRecord = 0x1D, kSetsRecord = 0xF, kSetBattles = 7, kWonSetEvent = 0xE;
	constexpr std::uint16_t kRibbonStreak = 50;
	constexpr std::uint8_t kRibbonBit = 0x10, kFirstRibbonMode = 1, kLastRibbonMode = 3;
	if (w.mode == kNoCounterMode) {
		return {};
	}
	auto best = bestRecord(w.mode, who);
	auto points = best ? towerPointsToWrite(s, in, who) : std::unexpected(best.error());
	auto before = points ? frontierRecordOf(s, in, *best, who) : std::unexpected(points.error());
	if (!before) {
		return std::unexpected(before.error());
	}
	const auto streak = static_cast<std::uint16_t>(std::min<unsigned>(w.streak + w.won, kMostRecord));
	s.frontierClears.values[*best] = std::max(*before, streak);
	s.frontierClears.values[*best + 1u] = streak;
	TowerPoints &p = **points;
	const auto runs = static_cast<std::uint16_t>(1u << (kStreakRunsBit + w.mode));
	const std::uint16_t flags = rom::le16(p, kPointsFlags);
	put16(p, kPointsFlags, won ? flags | runs : flags & ~runs);
	const std::uint16_t sets = setsPlayedOf(p, w.mode);
	put16(p, counterAt(w.mode), won ? std::min<std::uint16_t>(sets + 1, kMostCounter) : 0);
	auto added = addToRecord(s, in, who, kWonBattlesRecord, won ? kSetBattles : w.won);
	if (added && w.mode != kWifiMode) {
		added = addToRecord(s, in, who, kSetsRecord, 1);
	}
	if (added && won) {
		added = addScoreEvent(s, in, who, kWonSetEvent);
	}
	if (!added) {
		return std::unexpected(added.error());
	}
	if (w.mode >= kFirstRibbonMode && w.mode <= kLastRibbonMode && streak >= kRibbonStreak) {
		w.flags = static_cast<std::uint8_t>(w.flags | kRibbonBit);
	}
	return {};
}

void keepTowerChallenge(ScriptState &s, const TowerWork &w) {
	constexpr std::uint8_t kSavedBit = 0x02, kModeShift = 2, kModeBits = 7, kPartnerShift = 5, kPartnerBits = 7;
	constexpr std::size_t kBattle = 2, kSlots = 8, kTrainers = 0xC, kRandom = 0x28;
	std::array<std::uint8_t, kChallengeBytes> &r = s.frontierChallenge;
	std::uint8_t first = static_cast<std::uint8_t>((r[0] & ~(kModeBits << kModeShift)) | (w.mode & kModeBits) << kModeShift);
	if (w.mode == kPartnerMode) {
		first = static_cast<std::uint8_t>((first & ~(kPartnerBits << kPartnerShift)) |
										  (w.flags >> kPartnerShift & kPartnerBits) << kPartnerShift);
	}
	r[0] = static_cast<std::uint8_t>(first | kSavedBit);
	r[kBattle] = w.battle;
	std::ranges::copy(w.slots, r.begin() + kSlots);
	for (std::size_t i = 0; i < kTowerTrainers; ++i) {
		r[kTrainers + 2 * i] = static_cast<std::uint8_t>(w.trainers[i]);
		r[kTrainers + 2 * i + 1] = static_cast<std::uint8_t>(w.trainers[i] >> 8);
	}
	for (std::size_t i = 0; i < 4; ++i) {
		r[kRandom + i] = static_cast<std::uint8_t>(w.random >> (8 * i));
	}
}

Result<std::uint16_t> forfeitTowerSet(ScriptState &s, const Input &in, std::string_view who) {
	constexpr std::uint8_t kModeShift = 2, kModeBits = 7;
	constexpr std::size_t kRandom = 0x28;
	const auto mode = static_cast<std::uint8_t>(s.frontierChallenge[0] >> kModeShift & kModeBits);
	if (mode == kNoCounterMode) {
		return mode;
	}
	auto current = bestRecord(mode, who);
	auto points = current ? towerPointsToWrite(s, in, who) : std::unexpected(current.error());
	if (!points) {
		return std::unexpected(points.error());
	}
	TowerPoints &p = **points;
	put16(p, kPointsFlags, static_cast<std::uint16_t>(rom::le16(p, kPointsFlags) & ~(1u << (kStreakRunsBit + mode))));
	put16(p, counterAt(mode), 0);
	s.frontierClears.values[*current + 1u] = 0;
	if (mode != kLinkRoomMode) {
		const std::uint32_t seed = towerDayStep(rom::le32(p, kPointsDaySeed));
		const std::uint32_t random = towerRandomStep(seed);
		for (std::size_t i = 0; i < 4; ++i) {
			p[kPointsDaySeed + i] = static_cast<std::uint8_t>(seed >> (8 * i));
			s.frontierChallenge[kRandom + i] = static_cast<std::uint8_t>(random >> (8 * i));
		}
	}
	return mode;
}

namespace {
constexpr std::size_t kPointsCounter = 2;
constexpr std::uint16_t kRankRunBit = 0x10;
constexpr std::uint8_t kTopRank = 10, kRibbonRank = 5, kRibbonBit = 0x10;
}  // namespace

Result<std::uint16_t> loseTowerRank(ScriptState &s, const Input &in, std::string_view who) {
	// The ARM9's table at 0x020EBD38 (tools/harness/script_tower_rank.py): the losses a rank takes, rank 1 first.
	constexpr std::array<std::uint8_t, kTopRank> kLosses{0, 5, 4, 4, 3, 3, 2, 2, 1, 1};
	auto points = towerPointsToWrite(s, in, who);
	if (!points) {
		return std::unexpected(points.error());
	}
	TowerPoints &p = **points;
	std::uint16_t flags = rom::le16(p, kPointsFlags);
	if ((flags & kRankRunBit) != 0) {
		p[kPointsCounter] = static_cast<std::uint8_t>(p[kPointsCounter] + 1);
	} else {
		p[kPointsCounter] = 1;
		flags = static_cast<std::uint16_t>(flags | kRankRunBit);
	}
	const std::uint8_t rank = p[kPointsRank];
	bool down = false;
	if (rank > 1 && p[kPointsCounter] >= kLosses[std::min<std::size_t>(rank, kTopRank) - 1]) {
		p[kPointsRank] = static_cast<std::uint8_t>(rank - 1);
		p[kPointsCounter] = 0;
		flags = static_cast<std::uint16_t>(flags & ~kRankRunBit);
		down = true;
	}
	put16(p, kPointsFlags, flags);
	return down ? 1 : 0;
}

Result<std::uint16_t> winTowerRank(ScriptState &s, const Input &in, TowerWork &w, std::string_view who) {
	auto points = towerPointsToWrite(s, in, who);
	if (!points) {
		return std::unexpected(points.error());
	}
	TowerPoints &p = **points;
	put16(p, kPointsFlags, static_cast<std::uint16_t>(rom::le16(p, kPointsFlags) & ~kRankRunBit));
	const bool up = p[kPointsRank] < kTopRank;
	if (up) {
		++p[kPointsRank];
	}
	if (!up || p[kPointsRank] >= kRibbonRank) {
		w.flags = static_cast<std::uint8_t>(w.flags | kRibbonBit);
	}
	return up ? 1 : 0;
}

Result<std::uint16_t> giveSetPoints(ScriptState &s, const Input &in, const TowerWork &w, std::string_view who) {
	// The game's tables (ARM9 0x020EBD30, 0x020EBD28 and 0x020EBD44): by sets played, then past them a set's flat
	// points, and by rank in the link room.
	constexpr std::array<std::uint8_t, 7> kBySets{0, 3, 3, 4, 4, 5, 5}, kMultiBySets{0, 8, 9, 11, 12, 14, 15};
	constexpr std::array<std::uint8_t, 11> kByRank{0, 3, 4, 5, 6, 7, 8, 9, 10, 10, 10};
	constexpr std::uint16_t kPastSets = 7, kMultiPastSets = 18, kPrintPoints = 20;
	constexpr std::uint8_t kPrintBits = 0x06, kFriendMode = 3;
	auto p = towerPointsOf(s, in, who);
	if (!p) {
		return std::unexpected(p.error());
	}
	const std::uint16_t sets = setsPlayedOf(*p, w.mode);
	std::uint16_t b = 0;
	if (w.mode == kNoCounterMode) {
		b = 0;
	} else if (w.mode == kLinkRoomMode) {
		b = kByRank[std::min<std::size_t>((*p)[kPointsRank], kByRank.size() - 1)];
	} else if (w.mode == kFriendMode || w.mode == kWifiMode) {
		b = sets >= kMultiBySets.size() ? kMultiPastSets : kMultiBySets[sets];
	} else if ((w.flags & kPrintBits) != 0) {
		b = kPrintPoints;
	} else {
		b = sets >= kBySets.size() ? kPastSets : kBySets[sets];
	}
	if (auto added = addBattlePoints(s, in, b, who); !added) {
		return std::unexpected(added.error());
	}
	return b;
}

Result<void> addBattlePoints(ScriptState &s, const Input &in, std::uint16_t points, std::string_view who) {
	std::uint16_t held = 0;
	if (s.pointsNow) {
		held = *s.pointsNow;
	} else if (in.battlePoints) {
		held = *in.battlePoints;
	} else {
		return fail(std::format("{} asks for the battle points, and no save is given", who));
	}
	s.pointsNow = static_cast<std::uint16_t>(std::min<unsigned>(held + points, kMostPoints));
	constexpr std::uint16_t kPointsGainedRecord = 0x44;  // the whole gain, past the cap too
	return addToRecord(s, in, who, kPointsGainedRecord, points);
}

}  // namespace pt::script
