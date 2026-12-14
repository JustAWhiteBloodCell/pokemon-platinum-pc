#include "script/contest.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <optional>

namespace pt::script {

namespace {

// An entrant record's fields (script-commands/200-299.md, The Contest Hall).
constexpr std::size_t kLookAt = 0x08, kNicknameAt = 0x16, kTrainerAt = 0x18, kFlagsAt = 0x20;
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
		out.push_back({.look = rom::le16(member, at + kLookAt),
					   .nickname = rom::le16(member, at + kNicknameAt),
					   .trainer = rom::le16(member, at + kTrainerAt),
					   .flags = rom::le16(member, at + kFlagsAt)});
	}
	return out;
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
