#include "formats/berries.h"

#include <format>

namespace pt::formats::berries {

namespace {

constexpr std::size_t kYieldAt = 3, kHoursAt = 4, kDryingAt = 5;
constexpr std::size_t kBerryAt = 0, kStageAt = 1, kLeftAt = 2, kLeftoverAt = 4, kRegrowsAt = 6, kBerriesAt = 8,
					  kMoistureAt = 0xA, kPointsAt = 0xB, kMulchAt = 0xC, kActiveAt = 0xD;
constexpr std::uint16_t kHourMinutes = 60;

}  // namespace

Result<Growth> readGrowth(Bytes member) {
	if (member.size() != kMemberSize) {
		return std::unexpected(Error{std::format("a berry's data of {} bytes, not {}", member.size(), kMemberSize)});
	}
	const Growth g{member[kHoursAt], member[kDryingAt], member[kYieldAt]};
	if (g.hours == 0) {
		return std::unexpected(Error{"a berry whose stages last 0 hours"});
	}
	return g;
}

Result<GrowthTable> readGrowthTable(const fs::Tree &tree) {
	auto archive = tree.archive(kArchive);
	if (!archive) {
		return std::unexpected(archive.error());
	}
	if (archive->size() != kBerries) {
		return std::unexpected(Error{std::format("{} has {} members, not {}", kArchive, archive->size(), kBerries)});
	}
	GrowthTable out{};
	for (std::size_t i = 0; i < kBerries; ++i) {
		auto member = archive->member(i);
		auto g = member.and_then([](Bytes b) { return readGrowth(b); });
		if (!g) {
			return std::unexpected(Error{std::format("berry {}: {}", i + 1, g.error().message)});
		}
		out[i] = *g;
	}
	return out;
}

Result<Patches> startingGarden(Bytes table, const GrowthTable &growth) {
	if (table.size() != kStartingPatches * kStartingPairBytes) {
		return std::unexpected(Error{std::format("a starting garden of {} bytes, not {}", table.size(),
												 kStartingPatches * kStartingPairBytes)});
	}
	Patches out{};
	for (std::size_t n = 0; n < kStartingPatches; ++n) {
		const std::uint16_t item = rom::le16(table, kStartingPairBytes * n);
		if (item <= kItemBase || item > kItemBase + kBerries) {
			return std::unexpected(Error{std::format("starting patch {} holds item {}, no berry", n, item)});
		}
		Patch &p = out[n];
		p.berry = static_cast<std::uint8_t>(item - kItemBase);
		p.stage = kLastStage;
		p.minutesLeft = static_cast<std::uint16_t>(growth[p.berry - 1].hours * kHourMinutes * kStartingStages);
		p.berries = rom::le16(table, kStartingPairBytes * n + 2);
		p.moisture = kMostMoisture;
		p.points = kStartingPoints;
	}
	return out;
}

Result<Patch> readPatch(Bytes r) {
	if (r.size() != kPatchBytes) {
		return std::unexpected(Error{std::format("a berry patch of {} bytes, not {}", r.size(), kPatchBytes)});
	}
	const Patch p{r[kBerryAt],		 r[kStageAt],	 rom::le16(r, kLeftAt),	 rom::le16(r, kLeftoverAt),
				  r[kRegrowsAt],	 rom::le16(r, kBerriesAt), r[kMoistureAt], r[kPointsAt], r[kMulchAt],
				  r[kActiveAt] != 0};
	if (p.berry > kBerries || p.stage > kLastStage || p.leftoverMinutes >= kHourMinutes || p.moisture > kMostMoisture ||
		p.points > kMostPoints || p.mulch > kLastMulch || r[kActiveAt] > 1) {
		return std::unexpected(Error{std::format("a berry patch past its ranges: berry {}, stage {}, leftover {}, "
												 "moisture {}, points {}, mulch {}, active {}",
												 p.berry, p.stage, p.leftoverMinutes, p.moisture, p.points, p.mulch,
												 r[kActiveAt])});
	}
	return p;
}

std::array<std::uint8_t, kPatchBytes> patchBytes(const Patch &p) {
	std::array<std::uint8_t, kPatchBytes> out{};
	const auto put16 = [&](std::size_t at, std::uint16_t v) {
		out[at] = static_cast<std::uint8_t>(v);
		out[at + 1] = static_cast<std::uint8_t>(v >> 8);
	};
	out[kBerryAt] = p.berry;
	out[kStageAt] = p.stage;
	put16(kLeftAt, p.minutesLeft);
	put16(kLeftoverAt, p.leftoverMinutes);
	out[kRegrowsAt] = p.regrows;
	put16(kBerriesAt, p.berries);
	out[kMoistureAt] = p.moisture;
	out[kPointsAt] = p.points;
	out[kMulchAt] = p.mulch;
	out[kActiveAt] = p.active ? 1 : 0;
	return out;
}

}  // namespace pt::formats::berries
