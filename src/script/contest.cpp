#include "script/contest.h"

#include <algorithm>
#include <array>
#include <format>
#include <iterator>
#include <optional>

namespace pt::script {

namespace {

// An entrant record's fields (script-commands/200-299.md, The Contest Hall).
constexpr std::size_t kLookAt = 0x08, kMovesAt = 0x0C, kNicknameAt = 0x16, kTrainerAt = 0x18, kStatsAt = 0x1A,
						 kSheenAt = 0x1F, kFlagsAt = 0x20, kDesignsAt = 0x22, kPlaceAt = 0x2E;
constexpr std::uint16_t kRankBits = 0x7, kLinkModeBit = 1u << 8, kPracticeBit = 1u << 9;
constexpr int kCategoryShift = 3, kKindShift = 10;
constexpr std::uint16_t kKindBits = 0x3;
constexpr std::uint8_t kEarlyKind = 1, kLateKind = 2, kKeptKind = 3;
constexpr std::size_t kPicked = 3;

std::uint8_t kindOf(const ComputerEntrant &e) {
	return static_cast<std::uint8_t>(e.flags >> kKindShift & kKindBits);
}

}  // namespace

rom::Result<std::vector<ComputerEntrant>> readContestEntrants(rom::Bytes member) {
	if (member.size() % kComputerEntrantBytes != 0) {
		return std::unexpected(rom::Error{std::format("the contest entrants: {} bytes is not a whole number of records",
													  member.size())});
	}
	std::vector<ComputerEntrant> out;
	for (std::size_t at = 0; at < member.size(); at += kComputerEntrantBytes) {
		ComputerEntrant e{.look = rom::le16(member, at + kLookAt),
						  .nickname = rom::le16(member, at + kNicknameAt),
						  .trainer = rom::le16(member, at + kTrainerAt),
						  .flags = rom::le16(member, at + kFlagsAt),
						  .place = member[at + kPlaceAt],
						  .sheen = member[at + kSheenAt]};
		for (std::size_t m = 0; m < e.moves.size(); ++m) {
			e.moves[m] = rom::le16(member, at + kMovesAt + 2 * m);
		}
		std::copy_n(member.begin() + static_cast<std::ptrdiff_t>(at + kStatsAt), e.stats.size(), e.stats.begin());
		std::copy_n(member.begin() + static_cast<std::ptrdiff_t>(at + kDesignsAt), e.designs.size(), e.designs.begin());
		out.push_back(e);
	}
	return out;
}

namespace {

// The delays of each rank's two lists (by the flash bit), from the ARM9's tables at 0x020F55B4.
constexpr std::array<std::array<std::array<std::uint8_t, 5>, 2>, kContestRanks> kDelays{{
	{{{20, 20}, {15, 25}}},
	{{{10, 10, 30}, {15, 15, 15}}},
	{{{10, 8, 20, 28}, {15, 15, 8, 8}}},
	{{{8, 8, 8, 8, 30}, {15, 15, 8, 8, 20}}},
}};
constexpr int kFramesPerDelay = 2, kFramesPerFlash = 12, kEndFrames = 2;

// The frames before the first delay: at rank 3 one, measured and not explained.
constexpr int leadFrames(std::uint8_t rank) {
	constexpr std::uint8_t kTopRank = 3;
	return rank == kTopRank ? 1 : 0;
}

}  // namespace

std::uint16_t flashFrames(std::uint8_t rank, bool bit) {
	int frames = leadFrames(rank) + kEndFrames;
	for (const std::uint8_t d : kDelays.at(rank).at(bit ? 1 : 0)) {
		if (d != 0) {
			frames += kFramesPerDelay * d + kFramesPerFlash;
		}
	}
	return static_cast<std::uint16_t>(frames);
}

bool flashes(std::uint8_t rank, bool bit, std::uint16_t left) {
	if (rank >= kDelays.size()) {  // a loaded state's
		return false;
	}
	const int now = flashFrames(rank, bit) - left;
	int at = leadFrames(rank) - 1;
	for (const std::uint8_t d : kDelays.at(rank).at(bit ? 1 : 0)) {
		at += kFramesPerDelay * d;
		if (d != 0 && now == at) {
			return true;
		}
		at += kFramesPerFlash;
	}
	return false;
}

bool entersContest(const ComputerEntrant &e, const ContestRules &rules) {
	if ((e.flags & kRankBits) != rules.rank || !(e.flags >> (kCategoryShift + rules.category) & 1)) {
		return false;
	}
	const std::uint16_t modeBits = e.flags & (kLinkModeBit | kPracticeBit);
	const bool modeFits = practiceMode(rules.mode) ? (e.flags & kPracticeBit) != 0
						  : linkMode(rules.mode)   ? (e.flags & kLinkModeBit) != 0
												   : modeBits == 0;
	if (!modeFits) {
		return false;
	}
	const std::uint8_t kind = kindOf(e);
	return rules.late ? kind != kEarlyKind : kind != kLateKind && kind != kKeptKind;
}

rom::Result<std::array<std::uint16_t, 3>> pickEntrants(std::span<const ComputerEntrant> table, const ContestRules &rules,
													   const std::function<std::uint16_t()> &draw) {
	std::vector<std::uint16_t> left;
	for (std::size_t i = 0; i < table.size(); ++i) {
		if (entersContest(table[i], rules)) {
			left.push_back(static_cast<std::uint16_t>(i));
		}
	}
	std::vector<std::uint16_t> kept;
	std::ranges::copy_if(left, std::back_inserter(kept), [&](std::uint16_t i) { return kindOf(table[i]) == kKeptKind; });
	if (left.size() - kept.size() < kPicked) {
		return std::unexpected(rom::Error{std::format("250: only {} computer entrants enter rank {}, category {}, mode {}",
													  left.size() - kept.size(), rules.rank, rules.category,
													  rules.mode)});
	}
	std::optional<std::uint16_t> aside;
	if (!kept.empty()) {
		aside = kept[draw() % kept.size()];
	}
	std::array<std::uint16_t, 3> out{};
	for (std::size_t k = 0; k < kPicked;) {
		const std::size_t at = draw() % left.size();
		if (kindOf(table[left[at]]) == kKeptKind) {
			continue;
		}
		out[k++] = left[at];
		left.erase(left.begin() + static_cast<std::ptrdiff_t>(at));
	}
	if (aside) {
		out[draw() % kPicked] = *aside;
	}
	return out;
}

}  // namespace pt::script
