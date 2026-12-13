#include "sim/field_holes.h"

#include <format>

#include "rom/bytes.h"

namespace pt::sim {

rom::Result<std::vector<Hole>> parseHoles(std::span<const std::uint8_t> code) {
	constexpr std::size_t kXAt = 4, kZAt = 6, kValueAt = 8;
	std::vector<Hole> out;
	for (std::size_t row = 0; row <= kMostHoles; ++row) {
		const std::size_t at = kHoleTable + row * kHoleRowSize;
		if (!rom::fits(code, at, kHoleRowSize)) {
			return std::unexpected(rom::Error{std::format("row {} lies past overlay 9's bytes", row)});
		}
		const std::uint32_t zone = rom::le32(code, at);
		if (zone == kHolesEnd) {
			return out;
		}
		if (zone > kHolesEnd) {
			return std::unexpected(rom::Error{std::format("row {} names zone {}", row, zone)});
		}
		out.push_back({static_cast<std::uint16_t>(zone), static_cast<std::int16_t>(rom::le16(code, at + kXAt)),
					   static_cast<std::int16_t>(rom::le16(code, at + kZAt)), rom::le32(code, at + kValueAt)});
	}
	return std::unexpected(rom::Error{std::format("no end row in {} rows", kMostHoles)});
}

FallKind fallKind(std::uint32_t value, std::uint32_t progress) {
	if (value == kPitValue) {
		return FallKind::Sink;
	}
	if (value >= kFirstFillValue && value <= kLastFillValue && (progress >> value & 1) == 0) {
		return FallKind::Fill;
	}
	return FallKind::Through;
}

bool allFilled(std::uint32_t progress) {
	for (std::uint32_t v = kFirstFillValue; v <= kLastFillValue; ++v) {
		if ((progress >> v & 1) == 0) {
			return false;
		}
	}
	return true;
}

std::uint16_t updatesOf(std::span<const FallStage> stages) {
	std::uint16_t total = 0;
	for (const FallStage &s : stages) {
		total = static_cast<std::uint16_t>(total + s.updates);
	}
	return total;
}

std::int32_t dropOf(std::span<const FallStage> stages, std::uint32_t update) {
	for (const FallStage &s : stages) {
		if (update < s.updates) {
			return s.step;
		}
		update -= s.updates;
	}
	return 0;
}

}  // namespace pt::sim
