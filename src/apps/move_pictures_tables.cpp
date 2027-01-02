#include <algorithm>

#include "apps/move_pictures.h"

// Where a move's emitters stand and which backgrounds it has, from the ROM (docs/re/particles.md).
namespace pt::apps {

namespace {

using Vector = ParticlePlay::Vector;

// The tables of readMoveTables (docs/re/particles.md, Places and ways).
constexpr rom::CodeTable kPlaces{12, 0x1A640}, kWays{12, 0x193CC}, kAcross{12, 0x1935C};
// The records of kAcross that were seen used, each for the way from one row to another; the way back is the opposite.
struct AcrossRecord {
	std::size_t record, from, to;
};
constexpr std::array<AcrossRecord, 5> kAcrossRecords{{{0, 0, 1}, {2, 2, 3}, {3, 2, 5}, {5, 4, 3}, {6, 4, 5}}};
constexpr std::size_t kAcrossCount = 7, kAcrossSize = 16;

}  // namespace

rom::Result<MoveTables> readMoveTables(rom::Bytes overlay) {
	constexpr std::size_t kVector = 12, kColumns = 2;
	const auto vectorAt = [&](std::size_t at) {
		Vector out{};
		for (std::size_t k = 0; k < out.size(); ++k) {
			out[k] = static_cast<std::int32_t>(rom::le32(overlay, at + 4 * k));
		}
		return out;
	};
	constexpr std::size_t kTableSize = MoveTables::kRows * MoveTables::kRows * kVector;
	constexpr std::size_t kPlacesSize = MoveTables::kRows * MoveTables::kKinds * kColumns * kVector;
	if (!rom::fits(overlay, kPlaces.offset, kPlacesSize) ||
		!rom::fits(overlay, kWays.offset, MoveTables::kWays * kTableSize) ||
		!rom::fits(overlay, kAcross.offset, kAcrossCount * kAcrossSize)) {
		return std::unexpected(rom::Error{"the move animations' tables lie outside overlay 12"});
	}
	auto backgrounds = readMoveBackgrounds(overlay);
	if (!backgrounds) {
		return std::unexpected(backgrounds.error());
	}
	MoveTables out;
	out.backgrounds = *backgrounds;
	for (std::size_t row = 0; row < MoveTables::kRows; ++row) {
		for (std::size_t kind = 0; kind < MoveTables::kKinds; ++kind) {
			// Two columns, by the camera; a battle's is the second.
			out.places[row][kind] = vectorAt(kPlaces.offset + ((row * MoveTables::kKinds + kind) * kColumns + 1) * kVector);
		}
		for (std::size_t to = 0; to < MoveTables::kRows; ++to) {
			for (std::size_t table = 0; table < MoveTables::kWays; ++table) {
				Vector way = vectorAt(kWays.offset + table * kTableSize + (row * MoveTables::kRows + to) * kVector);
				way[2] /= 2;  // as the game does with it
				out.ways[table][row][to] = way;
			}
		}
	}
	for (const AcrossRecord &a : kAcrossRecords) {
		const Vector way = vectorAt(kAcross.offset + a.record * kAcrossSize);
		out.across[a.from][a.to] = way;
		out.across[a.to][a.from] = {-way[0], -way[1], -way[2]};
	}
	return out;
}

rom::Result<MoveTables> readMoveTables(const rom::Image &image) {
	const auto overlay = std::ranges::find(image.overlays(), kPlaces.overlay, &rom::Overlay::id);
	if (overlay == image.overlays().end() || overlay->compressed) {
		return std::unexpected(rom::Error{"overlay 12 with the move animations' tables is not there or compressed"});
	}
	const auto bytes = image.file(overlay->fileId);
	return bytes ? readMoveTables(*bytes) : std::unexpected(bytes.error());
}

}  // namespace pt::apps
