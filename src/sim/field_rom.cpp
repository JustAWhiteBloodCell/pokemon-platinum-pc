#include "sim/field.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <limits>
#include <string>
#include <utility>
#include "formats/encounters.h"
#include "fs/tree.h"
#include "script/movement.h"
#include "sim/clock.h"
#include "sim/distortion.h"
#include "sim/field_parts.h"

namespace pt::sim {

using namespace field_parts;

namespace {

class RomSource final : public FieldSource {
public:
	RomSource(const rom::Image &image, std::vector<formats::Zone> zones, std::vector<Town> towns, GymGrid gym,
			  WalkwayRooms walkways, ListedRecords listed, std::vector<Hole> holes, std::vector<HiddenItem> hidden,
			  std::vector<formats::tornworld::ZoneRow> torn, std::map<std::uint16_t, std::uint16_t> below,
			  std::vector<std::uint8_t> calendar)
		: tree_(image), zones_(std::move(zones)), towns_(std::move(towns)), gym_(std::move(gym)),
		  walkways_(std::move(walkways)), listed_(std::move(listed)), holes_(std::move(holes)),
		  hidden_(std::move(hidden)), torn_(std::move(torn)), below_(std::move(below)),
		  calendar_(std::move(calendar)) {}

	Result<std::optional<formats::tornworld::Tile>> origin(std::uint16_t zone) override {
		const auto row = std::ranges::find(torn_, std::uint32_t{zone}, &formats::tornworld::ZoneRow::zone);
		return row == torn_.end() ? std::nullopt : std::optional{row->origin};
	}

	Result<std::vector<Town>> towns() override { return towns_; }
	Result<GymGrid> gymGrid() override { return gym_; }
	Result<std::vector<HiddenItem>> hiddenItems() override { return hidden_; }
	Result<WalkwayRooms> walkways() override { return walkways_; }
	Result<std::vector<ListedRecord>> listedPeople(std::uint16_t zone) override {
		const auto found = listed_.find(zone);
		return found == listed_.end() ? std::vector<ListedRecord>{} : found->second;
	}
	Result<std::optional<std::uint16_t>> zoneBelow(std::uint16_t zone) override {
		const auto found = below_.find(zone);
		return found == below_.end() ? std::nullopt : std::optional{found->second};
	}
	Result<std::vector<Hole>> holes(std::uint16_t zone) override {
		std::vector<Hole> out;
		std::ranges::copy_if(holes_, std::back_inserter(out), [&](const Hole &h) { return h.zone == zone; });
		return out;
	}

	Result<std::uint16_t> gridOf(std::uint16_t zone) override {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		return zones_[zone].matrix;
	}

	Result<FieldGrid> grid(std::uint16_t number) override {
		auto bytes = tree_.member(kGrids, number);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		auto grid = formats::readGrid(*bytes, count(kBlocks), formats::zoneCount);
		if (!grid) {
			return std::unexpected(grid.error());
		}
		FieldGrid out{grid->width, grid->height, grid->zones, {}};
		const std::size_t buildings = count("fielddata/build_model/build_model.narc");
		std::map<std::uint16_t, std::shared_ptr<const formats::Block>> read;
		for (const std::uint16_t member : grid->blocks) {
			if (member == formats::Grid::none) {
				out.blocks.push_back(nullptr);
				continue;
			}
			if (!read.contains(member)) {
				auto data = tree_.member(kBlocks, member);
				if (!data) {
					return std::unexpected(data.error());
				}
				auto block = formats::readBlock(*data, buildings);
				if (!block) {
					return fail("block " + std::to_string(member) + ": " + block.error().message);
				}
				read[member] = std::make_shared<const formats::Block>(std::move(*block));
			}
			out.blocks.push_back(read[member]);
		}
		return out;
	}

	Result<std::vector<formats::Warp>> warps(std::uint16_t zone) override {
		auto e = events(zone);
		if (!e) {
			return std::unexpected(e.error());
		}
		return (*e)->warps;
	}

	Result<std::vector<formats::Person>> people(std::uint16_t zone) override {
		auto e = events(zone);
		if (!e) {
			return std::unexpected(e.error());
		}
		return (*e)->people;
	}

	Result<std::vector<formats::Sign>> signs(std::uint16_t zone) override {
		auto e = events(zone);
		if (!e) {
			return std::unexpected(e.error());
		}
		return (*e)->signs;
	}

	Result<std::vector<formats::Trigger>> triggers(std::uint16_t zone) override {
		auto e = events(zone);
		if (!e) {
			return std::unexpected(e.error());
		}
		return (*e)->triggers;
	}

	Result<formats::ScriptRef> zoneScripts(std::uint16_t zone) override {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		return formats::ScriptRef{zones_[zone].script, zones_[zone].messages, 0};
	}
	Result<formats::LevelScripts> levelScripts(std::uint16_t zone) override {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		auto bytes = tree_.member(kScripts, zones_[zone].levelScript);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		auto read = formats::readLevelScripts(*bytes);
		if (!read) {
			return fail("zone " + std::to_string(zone) + ": " + read.error().message);
		}
		return *read;
	}
	Result<std::uint8_t> weather(std::uint16_t zone, std::uint16_t day) override {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		constexpr std::size_t kWeatherByte = 2;  // of the bytes from 0x12
		return weatherOn(calendar_, zones_[zone].rest[kWeatherByte], day);
	}
	Result<std::uint16_t> zoneFlags(std::uint16_t zone) override {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		constexpr std::size_t kFlagsByte = 4;  // of the bytes from 0x12
		return static_cast<std::uint16_t>(zones_[zone].rest[kFlagsByte] | zones_[zone].rest[kFlagsByte + 1] << kByteBits);
	}

private:
	// Read once a zone: the field asks for them on every step.
	Result<const formats::Events *> events(std::uint16_t zone) {
		if (const auto known = events_.find(zone); known != events_.end()) {
			return &known->second;
		}
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		auto bytes = tree_.member("fielddata/eventdata/zone_event.narc", zones_[zone].events);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		auto read = formats::readEvents(*bytes);
		if (!read) {
			return std::unexpected(read.error());
		}
		return &events_.emplace(zone, std::move(*read)).first->second;
	}

	static constexpr const char *kBlocks = "fielddata/land_data/land_data.narc";
	static constexpr const char *kGrids = "fielddata/mapmatrix/map_matrix.narc";
	static constexpr const char *kScripts = "fielddata/script/scr_seq.narc";

	std::size_t count(const char *path) const {
		auto a = tree_.archive(path);
		return a ? a->size() : 0;
	}

	fs::Tree tree_;
	std::vector<formats::Zone> zones_;
	std::vector<Town> towns_;
	GymGrid gym_;
	WalkwayRooms walkways_;
	ListedRecords listed_;
	std::vector<Hole> holes_;
	std::map<std::uint16_t, formats::Events> events_;  // by zone, as the ROM has them
	std::vector<HiddenItem> hidden_;
	std::vector<formats::tornworld::ZoneRow> torn_;
	std::map<std::uint16_t, std::uint16_t> below_;
	std::vector<std::uint8_t> calendar_;  // kWeatherCalendar's bytes
};

// Overlay 9's listed records (`parseListed`).
Result<ListedRecords> readListed(const rom::Image &image) {
	const auto ov = std::ranges::find(image.overlays(), kListedOverlay, &rom::Overlay::id);
	if (ov == image.overlays().end()) {
		return fail("the listed people's overlay 9 is missing");
	}
	auto code = rom::codeAt(image, {kListedOverlay, 0}, ov->ramSize);
	if (!code) {
		return fail("the listed people's overlay: " + code.error().message);
	}
	auto listed = parseListed(*code, ov->ramAddress);
	if (!listed) {
		return fail("the listed people: " + listed.error().message);
	}
	return listed;
}

// Overlay 9's order of the zones (`parseZonesBelow`).
Result<std::map<std::uint16_t, std::uint16_t>> readZonesBelow(const rom::Image &image) {
	auto code = rom::codeAt(image, {kListedOverlay, 0},
							 distortion::kZoneOrderTable + distortion::kZoneOrderRows * distortion::kZoneOrderRow);
	if (!code) {
		return fail("the zones' order in overlay 9: " + code.error().message);
	}
	return distortion::parseZonesBelow(*code);
}

// Overlay 9's boulder holes (`parseHoles`).
Result<std::vector<Hole>> readHoles(const rom::Image &image) {
	const auto ov = std::ranges::find(image.overlays(), kListedOverlay, &rom::Overlay::id);
	if (ov == image.overlays().end()) {
		return fail("the boulder holes' overlay 9 is missing");
	}
	auto code = rom::codeAt(image, {kListedOverlay, 0}, ov->ramSize);
	if (!code) {
		return fail("the boulder holes' overlay: " + code.error().message);
	}
	auto holes = parseHoles(*code);
	if (!holes) {
		return fail("the boulder holes: " + holes.error().message);
	}
	return holes;
}

}  // namespace

Result<script::Files> scriptFiles(const rom::Image &image) {
	const fs::Tree tree(image);
	auto archive = tree.archive("fielddata/script/scr_seq.narc");
	if (!archive) {
		return fail("the script files: " + archive.error().message);
	}
	return script::Files([files = std::move(*archive)](std::uint16_t n) -> rom::Result<rom::Bytes> {
		auto m = files.member(n);
		if (!m) {
			return std::unexpected(rom::Error{m.error().message});
		}
		return *m;
	});
}

Result<std::unique_ptr<FieldSource>> romFieldSource(const rom::Image &image) {
	const fs::Tree tree(image);
	auto size = [&](const char *path) {
		auto a = tree.archive(path);
		return a ? a->size() : 0;
	};
	const formats::ZoneLimits limits{size("fielddata/areadata/area_data.narc"),
									 size("fielddata/mapmatrix/map_matrix.narc"), size("fielddata/script/scr_seq.narc"),
									 size("msgdata/pl_msg.narc"), size("fielddata/encountdata/pl_enc_data.narc"),
									 size("fielddata/eventdata/zone_event.narc")};
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return fail("the ARM9 code lies outside the ROM");
	}
	const rom::Bytes code = image.bytes().subspan(arm9.romOffset, arm9.size);
	auto zones = formats::readZones(code, limits);
	if (!zones) {
		return std::unexpected(zones.error());
	}
	constexpr std::size_t kTownSize = 16;
	if (!rom::fits(code, kTowns.offset, kTownCount * kTownSize)) {
		return fail("the heal point table lies outside the ARM9 code");
	}
	std::vector<Town> towns;
	for (std::size_t i = 0; i < kTownCount; ++i) {
		const std::size_t at = kTowns.offset + i * kTownSize;
		towns.push_back({rom::le16(code, at + 6), rom::le16(code, at + 8), rom::le16(code, at + 0xA), code[at + 0xD] != 0,
						 rom::le16(code, at + 0xE)});
	}
	auto grids = rom::codeAt(image, kGymGrid, kGymGrids * kGymGridCells);
	if (!grids) {
		return fail("the Eterna Gym's grids: " + grids.error().message);
	}
	GymGrid gym{kGymZone, {grids->begin(), grids->end()}};
	auto walkways = readWalkways(image);
	if (!walkways) {
		return std::unexpected(walkways.error());
	}
	auto listed = readListed(image);
	if (!listed) {
		return std::unexpected(listed.error());
	}
	auto holes = readHoles(image);
	if (!holes) {
		return std::unexpected(holes.error());
	}
	auto table = rom::codeAt(image, kHiddenItemTable, kHiddenItemCount * kHiddenItemSize);
	auto hidden = table ? parseHiddenItems(*table) : Result<std::vector<HiddenItem>>(std::unexpected(table.error()));
	if (!hidden) {
		return fail("the hidden items: " + hidden.error().message);
	}
	// The Distortion World's zones and origins: tw_arc's member 0.
	auto torn = tree.member("fielddata/tornworld/tw_arc.narc", 0);
	auto rows = torn ? formats::tornworld::readIndex(*torn) : std::unexpected(torn.error());
	if (!rows) {
		return fail("the Distortion World's zone index: " + rows.error().message);
	}
	auto below = readZonesBelow(image);
	if (!below) {
		return std::unexpected(below.error());
	}
	auto calendar = rom::codeAt(image, kWeatherCalendar, clock::kCalendarRows * kCalendarColumns);
	if (!calendar) {
		return fail("the weather's calendar: " + calendar.error().message);
	}
	return std::make_unique<RomSource>(image, std::move(*zones), std::move(towns), std::move(gym), std::move(*walkways),
									   std::move(*listed), std::move(*holes), std::move(*hidden), std::move(*rows),
									   std::move(*below), std::vector<std::uint8_t>(calendar->begin(), calendar->end()));
}

Result<std::uint8_t> weatherOn(std::span<const std::uint8_t> calendar, std::uint8_t header, std::uint16_t day) {
	if (header < kFirstCalendarWeather) {
		return header;
	}
	const std::size_t column = header - kFirstCalendarWeather, at = day * kCalendarColumns + column;
	if (column >= kCalendarColumns || at >= calendar.size()) {
		return fail("the weather's calendar has no column " + std::to_string(column) + " on day " + std::to_string(day));
	}
	return calendar[at];
}

Result<std::vector<HiddenItem>> parseHiddenItems(std::span<const std::uint8_t> code) {
	constexpr std::size_t kCount = 2, kZero = 4, kIndex = 6;
	std::vector<HiddenItem> out;
	for (std::size_t i = 0; i < kHiddenItemCount; ++i) {
		const std::size_t at = i * kHiddenItemSize;
		if (!rom::fits(code, at, kHiddenItemSize)) {
			return fail(std::format("the table ends before entry {}", i));
		}
		if (rom::le16(code, at + kZero) != 0) {
			return fail(std::format("entry {}'s word at +4 is not zero", i));
		}
		out.push_back({rom::le16(code, at), code[at + kCount], rom::le16(code, at + kIndex)});
	}
	return out;
}

Result<ListedRecords> parseListed(std::span<const std::uint8_t> code, std::uint32_t base) {
	constexpr std::size_t kPointer = 4, kPair = 8;
	// The offset a pointer leads to, if `size` bytes lie there.
	const auto at = [&](std::uint32_t pointer, std::size_t size) -> Result<std::size_t> {
		if (pointer < base || !rom::fits(code, pointer - base, size)) {
			return fail(std::format("pointer {:#x} leads outside overlay 9", pointer));
		}
		return std::size_t{pointer - base};
	};
	ListedRecords out;
	for (std::size_t n = 0;; ++n) {
		if (n == kMostListedZones) {
			return fail(std::format("the table has no end in {} zones", kMostListedZones));
		}
		const std::size_t pair = kListedTable + n * kPair;
		if (!rom::fits(code, pair, kPair)) {
			return fail("the table runs past the overlay's end");
		}
		const std::uint32_t zone = rom::le32(code, pair), list = rom::le32(code, pair + kPointer);
		if (list == 0) {
			return out;
		}
		if (zone > kMostU16 || out.contains(static_cast<std::uint16_t>(zone))) {
			return fail(std::format("zone {} is out of range or twice in the table", zone));
		}
		auto &records = out[static_cast<std::uint16_t>(zone)];
		for (std::size_t i = 0;; ++i) {
			if (i == kMostListed) {
				return fail(std::format("zone {}'s list has no end in {} records", zone, kMostListed));
			}
			auto entry = at(list + static_cast<std::uint32_t>(i * kPointer), kPointer);
			if (!entry) {
				return std::unexpected(entry.error());
			}
			const std::uint32_t pointer = rom::le32(code, *entry);
			if (pointer == 0) {
				break;
			}
			auto r = at(pointer, kListedRecordSize);
			if (!r) {
				return std::unexpected(r.error());
			}
			const std::uint16_t kind = rom::le16(code, *r);
			if (kind >= kListedKinds) {
				return fail(std::format("zone {} record {}: condition kind {}", zone, i, kind));
			}
			const std::size_t p = *r + kListedPersonAt;
			formats::Person e;
			e.id = rom::le16(code, p);
			e.look = rom::le16(code, p + 2);
			e.movement = rom::le16(code, p + 4);
			e.kind = rom::le16(code, p + 6);
			e.flag = rom::le16(code, p + 8);
			e.script = rom::le16(code, p + 10);
			e.facing = rom::le16(code, p + 12);
			e.parameter = rom::le16(code, p + 14);
			e.stopAfter = rom::le16(code, p + 16);
			e.rangeX = rom::le16(code, p + 20);
			e.rangeZ = rom::le16(code, p + 22);
			e.x = rom::le16(code, p + 24);
			e.z = rom::le16(code, p + 26);
			e.height = rom::le16(code, p + 30);
			records.push_back({static_cast<ListedWhen>(kind), rom::le16(code, *r + 2), e});
		}
	}
}

Result<bool> listedUp(const ListedRecord &record, const script::ScriptState &scripts, bool added,
					  std::uint32_t progress) {
	// A variable the condition compares with its value.
	const auto compared = [&](std::uint16_t id, auto holds) -> Result<bool> {
		auto v = script::variable(scripts, id);
		if (!v) {
			return fail(std::format("a listed person's condition: {}", v.error().message));
		}
		return holds(*v);
	};
	const bool bit =
		record.value < std::numeric_limits<std::uint32_t>::digits && (progress >> record.value & 1) != 0;
	switch (record.when) {
	case ListedWhen::Always:
		return true;
	case ListedWhen::BitClear:
		return !bit;
	case ListedWhen::BitSet:
		return bit;
	case ListedWhen::ProgressIs:
		return compared(kProgressVariable, [&](std::uint16_t v) { return v == record.value; });
	case ListedWhen::ProgressAtMost:
		return compared(kProgressVariable, [&](std::uint16_t v) { return v <= record.value; });
	case ListedWhen::ProgressAtLeast:
		return compared(kProgressVariable, [&](std::uint16_t v) { return v >= record.value; });
	case ListedWhen::Added:
		return added;
	case ListedWhen::FlagClear:
		return fail("a listed person's flag condition (kind 7) is not read");
	case ListedWhen::StageIs:
		return compared(kStageVariable, [&](std::uint16_t v) { return v == record.value; });
	}
	return fail("an unknown listed condition");
}

Result<WalkwayRooms> parseWalkways(std::span<const std::uint8_t> code, std::uint32_t base) {
	// The bytes a pointer leads to, if `size` of them lie in the code.
	const auto at = [&](std::uint32_t pointer, std::size_t size) -> Result<std::size_t> {
		if (pointer < base || !rom::fits(code, pointer - base, size)) {
			return fail(std::format("the walkways' pointer {:#x} leads outside overlay 8", pointer));
		}
		return std::size_t{pointer - base};
	};
	const std::size_t pointers = 4 * std::size_t{script::kWalkwayRooms};
	if (!rom::fits(code, kWalkwayProps, pointers) || !rom::fits(code, kWalkwayRects, pointers) ||
		!rom::fits(code, kWalkwayLists, kWalkwayListSize * script::kWalkwayRooms)) {
		return fail("the walkways' tables lie past overlay 8's end");
	}
	WalkwayRooms rooms;
	for (std::size_t n = 0; n < script::kWalkwayRooms; ++n) {
		WalkwayRoom &room = rooms[n];
		auto props = at(rom::le32(code, kWalkwayProps + 4 * n), kWalkwayPropCounts[n] * kWalkwayPropSize);
		if (!props) {
			return std::unexpected(props.error());
		}
		for (std::size_t i = 0; i < kWalkwayPropCounts[n]; ++i) {
			const std::size_t p = *props + i * kWalkwayPropSize;
			room.props.push_back({rom::le32(code, p), code[p + 4], code[p + 5], code[p + 6], code[p + 7]});
		}
		const std::size_t list = kWalkwayLists + n * kWalkwayListSize;
		const std::uint32_t count = rom::le32(code, list);
		std::size_t rects = 0;
		for (std::size_t r = 0; r < script::kRotations; ++r) {
			auto indices = at(rom::le32(code, list + 4 + 4 * r), count);
			if (!indices) {
				return std::unexpected(indices.error());
			}
			room.blocking[r].assign(code.begin() + static_cast<std::ptrdiff_t>(*indices),
									code.begin() + static_cast<std::ptrdiff_t>(*indices + count));
			for (const std::uint8_t i : room.blocking[r]) {
				rects = std::max(rects, std::size_t{i} + 1);
			}
		}
		auto first = at(rom::le32(code, kWalkwayRects + 4 * n), rects * kWalkwayRectSize);
		if (!first) {
			return std::unexpected(first.error());
		}
		for (std::size_t i = 0; i < rects; ++i) {
			const std::size_t r = *first + i * kWalkwayRectSize;
			room.rects.push_back({code[r], code[r + 1], code[r + 2], code[r + 3]});
		}
	}
	return rooms;
}

Result<WalkwayRooms> readWalkways(const rom::Image &image) {
	const auto ov = std::ranges::find(image.overlays(), kWalkwayOverlay, &rom::Overlay::id);
	if (ov == image.overlays().end()) {
		return fail("the walkways' overlay 8 is missing");
	}
	auto code = rom::codeAt(image, {kWalkwayOverlay, 0}, ov->ramSize);
	if (!code) {
		return fail("the walkways' overlay: " + code.error().message);
	}
	auto rooms = parseWalkways(*code, ov->ramAddress);
	if (!rooms) {
		return fail("the walkways: " + rooms.error().message);
	}
	return rooms;
}

std::int64_t walkwaysInput(const script::ScriptState &scripts) {
	if (!scripts.walkways) {
		return kNoWalkways;
	}
	return std::int64_t{scripts.walkways->room} * script::kRotations + scripts.walkways->rotation;
}

}  // namespace pt::sim
