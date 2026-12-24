#include "formats/tornworld.h"

#include <format>
#include <string>
#include <utility>

#include "rom/bytes.h"

namespace pt::formats::tornworld {
namespace {

using rom::Error;
using rom::fits;
using rom::le16;
using rom::le32;

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

std::int16_t s16(Bytes data, std::size_t at) {
	return static_cast<std::int16_t>(le16(data, at));
}

Tile tileAt(Bytes data, std::size_t at) {
	return {s16(data, at), s16(data, at + 2), s16(data, at + 4)};
}

constexpr std::size_t kCountBytes = 4, kIndexRow = 12, kMostZones = 64;
// A zone member: a word, then the four sections' sizes, then the sections (distortion-world.md, The data files).
constexpr std::size_t kSections = 4, kZoneHeader = 4 + 4 * kSections;
constexpr std::size_t kRegionBytes = 20, kTransitionBytes = 40, kCameraBytes = 24;
constexpr std::size_t kFloorHeaderBytes = 12, kFloorBytes = 12, kFloorAreaBytes = 20;
constexpr std::int16_t kKeyCount = 4;  // up, down, left, right
constexpr std::size_t kMostRecords = 256;

// A section's records: its count word, then `count` records of `size` bytes, which must fill the section exactly.
template <typename Read>
Result<void> records(Bytes section, std::size_t size, std::string_view what, Read read) {
	if (section.empty()) {
		return {};
	}
	if (!fits(section, 0, kCountBytes)) {
		return fail(std::format("tw_arc: {} section without its count", what));
	}
	const std::uint32_t count = le32(section, 0);
	if (count > kMostRecords || section.size() != kCountBytes + count * size) {
		return fail(std::format("tw_arc: {} section of {} bytes for {} records", what, section.size(), count));
	}
	for (std::uint32_t k = 0; k < count; ++k) {
		read(section.subspan(kCountBytes + k * size, size));
	}
	return {};
}

}  // namespace

Result<std::vector<ZoneRow>> readIndex(Bytes data) {
	if (!fits(data, 0, kCountBytes)) {
		return fail("tw_arc index: no count");
	}
	const std::uint32_t count = le32(data, 0);
	if (count > kMostZones || !fits(data, kCountBytes, count * kIndexRow)) {
		return fail(std::format("tw_arc index: {} rows past the end", count));
	}
	std::vector<ZoneRow> out;
	for (std::uint32_t k = 0; k < count; ++k) {
		const std::size_t at = kCountBytes + k * kIndexRow;
		out.push_back({le32(data, at), static_cast<std::uint16_t>(le16(data, at + 4) + 1), tileAt(data, at + 6)});
	}
	return out;
}

namespace {

// Section D: counts of floors and of areas, the groups shown at first, then the floors and the areas.
Result<void> readFloors(Bytes data, Zone &zone) {
	if (data.size() < kFloorHeaderBytes) {
		return fail("tw_arc zone: no floors' header");
	}
	const std::uint64_t floors = le32(data, 0), areas = le32(data, 4);
	if (kFloorHeaderBytes + floors * kFloorBytes + areas * kFloorAreaBytes != data.size()) {
		return fail("tw_arc zone: the floors do not fill their section");
	}
	zone.shownFloors = le32(data, 8);
	std::size_t at = kFloorHeaderBytes;
	for (std::uint64_t i = 0; i < floors; ++i, at += kFloorBytes) {
		const Floor floor{le32(data, at), le16(data, at + 4), tileAt(data, at + 6)};
		if (floor.group >= kFloorGroups || floor.kind >= kFloorKinds) {
			return fail("tw_arc zone: a floor of an unknown group or kind");
		}
		zone.floors.push_back(floor);
	}
	for (std::uint64_t i = 0; i < areas; ++i, at += kFloorAreaBytes) {
		const FloorArea area{le32(data, at), s16(data, at + 4), s16(data, at + 6) != 0, tileAt(data, at + 8),
							 tileAt(data, at + 14)};
		if (area.group >= kFloorGroups || area.key < 0 || area.key >= kKeyCount || area.size.x < 0 || area.size.y < 0 ||
			area.size.z < 0) {
			return fail("tw_arc zone: a floors' area of an unknown group or key, or no box");
		}
		zone.floorAreas.push_back(area);
	}
	return {};
}

}  // namespace

Result<Zone> readZone(Bytes data) {
	if (!fits(data, 0, kZoneHeader)) {
		return fail("tw_arc zone: header past the end");
	}
	std::array<Bytes, kSections> sections;
	std::size_t at = kZoneHeader;
	for (std::size_t s = 0; s < kSections; ++s) {
		const std::uint32_t size = le32(data, 4 + 4 * s);
		if (!fits(data, at, size)) {
			return fail(std::format("tw_arc zone: section {} past the end", s));
		}
		sections[s] = data.subspan(at, size);
		at += size;
	}
	if (at != data.size()) {
		return fail("tw_arc zone: bytes after the sections");
	}
	Zone zone;
	Result<void> read = records(sections[0], kRegionBytes, "region", [&](Bytes r) {
		zone.regions.push_back({static_cast<Face>(s16(r, 0)), le16(r, 2), tileAt(r, 4), tileAt(r, 10), le16(r, 16),
								le16(r, 18)});
	});
	if (!read) {
		return std::unexpected(read.error());
	}
	read = records(sections[1], kTransitionBytes, "transition", [&](Bytes r) {
		zone.transitions.push_back({le16(r, 0), s16(r, 2), tileAt(r, 8), tileAt(r, 0x14), s16(r, 0x1A), s16(r, 0x1C),
									s16(r, 0x22), s16(r, 0x24), s16(r, 0x26)});
	});
	if (!read) {
		return std::unexpected(read.error());
	}
	read = records(sections[2], kCameraBytes, "camera", [&](Bytes r) {
		zone.cameras.push_back({tileAt(r, 0), tileAt(r, 6), {s16(r, 0x0C), s16(r, 0x0E), s16(r, 0x10)}, s16(r, 0x12),
								s16(r, 0x14)});
	});
	if (!read) {
		return std::unexpected(read.error());
	}
	for (const Region &g : zone.regions) {
		const auto face = static_cast<std::int16_t>(g.face);
		if (face < 0 || face >= kFaceCount || g.width != kGridSide || g.height != kGridSide || g.size.x < 0 ||
			g.size.y < 0 || g.size.z < 0) {
			return fail("tw_arc zone: a region of an unknown face, grid size or box");
		}
	}
	for (const Transition &t : zone.transitions) {
		if (t.frames <= 0 || t.face < 0 || t.face > kNoFace || t.region < -1 ||
			t.region >= static_cast<std::int16_t>(zone.regions.size())) {
			return fail("tw_arc zone: a transition with no frames, or an unknown face or region");
		}
	}
	if (auto floors = readFloors(sections[3], zone); !floors) {
		return std::unexpected(floors.error());
	}
	return zone;
}

Result<Grid> readGrid(Bytes data) {
	Grid grid{};
	if (data.size() != grid.size() * 2) {
		return fail(std::format("tw_arc_attr: a grid of {} bytes", data.size()));
	}
	for (std::size_t k = 0; k < grid.size(); ++k) {
		grid[k] = le16(data, 2 * k);
	}
	return grid;
}

}  // namespace pt::formats::tornworld
