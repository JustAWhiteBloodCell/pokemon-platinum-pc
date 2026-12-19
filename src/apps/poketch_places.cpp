#include "apps/poketch_places.h"

#include <string>

#include "rom/bytes.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

// Offsets in overlay 25's file (read from RAM while the map runs, tools/harness/poketch_places.py): the fixed
// markers' (u32 x, u32 y) pairs, the blocks' x by column and y by row (u16 each), and the roamers' rows of 4 bytes,
// each a u16 zone then the place's x and y bytes.
constexpr std::size_t kMarkersAt = 0x23B0, kColumnsAt = 0x23D0, kRowsAt = 0x240C, kRoamersAt = 0x244E;
constexpr std::size_t kMarkerBytes = 8, kRoamerBytes = 4;
constexpr std::size_t kEnd = kRoamersAt + kRoamerPlaces * kRoamerBytes;
constexpr unsigned kScreenWidth = 256, kScreenHeight = 192;

Error bad(const std::string &what) { return Error{"overlay 25, the marking map's places: " + what}; }

}  // namespace

Result<MapPlaces> parseMapPlaces(rom::Bytes overlay) {
	if (overlay.size() < kEnd) {
		return std::unexpected(bad("the overlay ends before the tables"));
	}
	MapPlaces out;
	for (std::size_t k = 0; k < kBlockColumns; ++k) {
		out.columns[k] = rom::le16(overlay, kColumnsAt + 2 * k);
		if (out.columns[k] >= kScreenWidth) {
			return std::unexpected(bad("a column off the screen"));
		}
	}
	for (std::size_t k = 0; k < kBlockRows; ++k) {
		out.rows[k] = rom::le16(overlay, kRowsAt + 2 * k);
		if (out.rows[k] >= kScreenHeight) {
			return std::unexpected(bad("a row off the screen"));
		}
	}
	for (std::size_t k = 0; k < kRoamerPlaces; ++k) {
		const std::size_t at = kRoamersAt + kRoamerBytes * k;
		out.roamers[k] = {rom::le16(overlay, at), {overlay[at + 2], overlay[at + 3]}};
		if (out.roamers[k].at[1] >= kScreenHeight) {
			return std::unexpected(bad("a roamer's place off the screen"));
		}
	}
	for (std::size_t k = 0; k < kFixedMarkers; ++k) {
		const std::uint32_t x = rom::le32(overlay, kMarkersAt + kMarkerBytes * k);
		const std::uint32_t y = rom::le32(overlay, kMarkersAt + kMarkerBytes * k + 4);
		if (x >= kScreenWidth || y >= kScreenHeight) {
			return std::unexpected(bad("a fixed marker off the screen"));
		}
		out.markers[k] = {static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y)};
	}
	return out;
}

Result<MapPlaces> readMapPlaces(const rom::Image &image) {
	auto code = rom::codeAt(image, {kPlacesOverlay, 0}, kEnd);
	if (!code) {
		return std::unexpected(bad(code.error().message));
	}
	return parseMapPlaces(*code);
}

}  // namespace pt::apps
