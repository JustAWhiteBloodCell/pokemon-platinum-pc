#include "apps/town_map.h"

#include <algorithm>
#include <string>

#include "apps/menu_draw.h"
#include "formats/map.h"
#include "formats/encounters.h"
#include "rom/bytes.h"

namespace pt::apps {

namespace {

using rom::Error;

constexpr const char *kBlocks = "data/tmap_block.dat";
constexpr const char *kPictures = "graphic/tmap_gra.narc";
constexpr const char *kGrids = "fielddata/mapmatrix/map_matrix.narc";
constexpr const char *kLand = "fielddata/land_data/land_data.narc";
constexpr std::size_t kBlockRecord = 0x18;
constexpr std::uint32_t kOverlay = 80, kIcons = 0x021D31D8, kIconRecord = 0x14, kExtras = 0x021D3080, kExtraCount = 13;
// Members of the picture archive (town-map.md, The pictures).
constexpr std::size_t kColors = 0, kSpriteColors = 2, kTiles = 19, kBackground = 22, kRoads = 24;
constexpr std::size_t kCursorTiles = 7, kCursorCells = 8, kPlayerTiles = 10, kPlayerCells = 11, kIconTiles = 16,
					  kIconCells = 17;
// A block's place on the screen: 7 pixels a block, from these.
constexpr std::int32_t kScreenX = 25, kScreenY = -34;
// The icons' colour rows: closed, and open (and the flash) by town or city.
constexpr std::uint8_t kClosedRow = 5, kOpenRow = 6, kFlashRow = 8;
// The bar: the question at its left, the name from kNameX, both on the row at kBarY.
constexpr std::int64_t kBarX = 24, kBarY = 174, kNameX = kBarX + 122;
constexpr std::uint16_t kInk = 0x296B, kShadow = 0x5EF5;

rom::Result<std::size_t> countOf(const fs::Tree &tree, std::string_view path) {
	auto archive = tree.archive(path);
	if (!archive) {
		return std::unexpected(archive.error());
	}
	return archive->size();
}

std::int32_t blockX(std::uint8_t x) { return 7 * std::int32_t{x} + kScreenX; }
std::int32_t blockY(std::uint8_t z) { return 7 * std::int32_t{z} + kScreenY; }

// The icon the cursor's block picks, if it is open.
std::optional<std::uint8_t> iconAt(const TownMapData &data, const TownMap &map) {
	const std::uint16_t zone = townMapZone(data, map.x, map.z);
	for (std::uint8_t i = 0; i < kTownMapIcons; ++i) {
		const TownMapIcon &icon = data.icons[i];
		const bool here = icon.kind == 0   ? icon.zone == zone
						  : icon.kind == 1 ? map.x == 9 && map.z == 28
						  : icon.kind == 2 ? map.x == 26 && map.z == 18
										   : map.x == 26 && map.z == 17;
		if (here && map.open[i]) {
			return i;
		}
	}
	return std::nullopt;
}

// Every colour row as row `row`, so a cell draws in it whatever row its OAM names.
formats::g2d::Palettes inRow(const formats::g2d::Palettes &colors, std::size_t row) {
	formats::g2d::Palettes out = colors;
	if ((row + 1) * 16 > colors.colors.size()) {
		return out;
	}
	for (std::size_t r = 0; r * 16 < out.colors.size(); ++r) {
		std::copy_n(colors.colors.begin() + static_cast<std::ptrdiff_t>(row * 16), 16,
					out.colors.begin() + static_cast<std::ptrdiff_t>(r * 16));
	}
	return out;
}

}  // namespace

rom::Result<TownMapData> readTownMapData(const fs::Tree &tree) {
	TownMapData out;
	auto blocks = tree.file(kBlocks);
	if (!blocks || !rom::fits(*blocks, 0, 4)) {
		return std::unexpected(Error{std::string("the town map's blocks: ") + (blocks ? "too short" : blocks.error().message)});
	}
	const std::uint32_t count = rom::le32(*blocks, 0);
	if (!rom::fits(*blocks, 4, std::size_t{count} * kBlockRecord)) {
		return std::unexpected(Error{"the town map's blocks: " + std::to_string(count) + " records do not fit"});
	}
	for (std::uint32_t i = 0; i < count; ++i) {
		const std::size_t at = 4 + std::size_t{i} * kBlockRecord;
		const std::uint16_t x = rom::le16(*blocks, at), z = rom::le16(*blocks, at + 2);
		if (x > 255 || z > 255) {
			return std::unexpected(Error{"the town map's block " + std::to_string(i) + " lies past the map"});
		}
		out.blocks.push_back({static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(z), rom::le16(*blocks, at + 4),
							  rom::le16(*blocks, at + 0x14)});
	}

	const rom::Image &image = tree.image();
	const auto overlay = std::ranges::find(image.overlays(), kOverlay, &rom::Overlay::id);
	if (overlay == image.overlays().end() || overlay->compressed) {
		return std::unexpected(Error{"the town map's icons: overlay 80 is missing or compressed"});
	}
	auto code = image.file(overlay->fileId);
	if (!code || kExtras < overlay->ramAddress ||
		!rom::fits(*code, kIcons - overlay->ramAddress, kTownMapIcons * kIconRecord) ||
		!rom::fits(*code, kExtras - overlay->ramAddress, kExtraCount * 8)) {
		return std::unexpected(Error{"the town map's icons: overlay 80 does not hold its tables"});
	}
	for (std::size_t i = 0; i < kTownMapIcons; ++i) {
		const std::size_t at = kIcons - overlay->ramAddress + i * kIconRecord;
		out.icons[i] = {static_cast<std::uint16_t>(rom::le32(*code, at)), static_cast<std::uint16_t>(rom::le32(*code, at + 4)),
						(*code)[at + 8], (*code)[at + 9], rom::le16(*code, at + 0xA),
						static_cast<std::int32_t>(rom::le32(*code, at + 0xC)), static_cast<std::int32_t>(rom::le32(*code, at + 0x10))};
		if (out.icons[i].look > 1 || out.icons[i].kind > 3 || out.icons[i].x > 255 || out.icons[i].y > 255) {
			return std::unexpected(Error{"the town map's icon " + std::to_string(i) + " is out of range"});
		}
	}
	for (std::size_t i = 0; i < kExtraCount; ++i) {
		const std::size_t at = kExtras - overlay->ramAddress + i * 8;
		const std::uint16_t x = rom::le16(*code, at), z = rom::le16(*code, at + 2);
		if (x > 255 || z > 255) {
			return std::unexpected(Error{"the town map's extra zone " + std::to_string(i) + " lies past the map"});
		}
		out.extras.push_back({static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(z),
							  static_cast<std::uint16_t>(rom::le32(*code, at + 4))});
	}

	auto land = countOf(tree, kLand);
	auto grid = land ? tree.member(kGrids, 0) : std::unexpected(land.error());
	auto read = grid ? formats::readGrid(*grid, *land, formats::zoneCount) : std::unexpected(grid.error());
	if (!read) {
		return std::unexpected(Error{"the town map's grid: " + read.error().message});
	}
	out.width = read->width;
	out.height = read->height;
	out.zones = std::move(read->zones);
	return out;
}

rom::Result<TownMap> openTownMap(const TownMapData &data, const sim::FieldState &field,
								 const script::ScriptState &scripts) {
	TownMap map;
	const std::int32_t bx = field.x / 32, bz = field.z / 32;
	map.x = bx == 0 && bz == 0 ? 3 : static_cast<std::uint8_t>(std::clamp<std::int32_t>(bx, kMapLeft, kMapRight));
	map.z = bx == 0 && bz == 0 ? 27 : static_cast<std::uint8_t>(std::clamp<std::int32_t>(bz, kMapTop, kMapBottom));
	map.playerX = map.x;
	map.playerZ = map.z;
	for (std::size_t i = 0; i < kTownMapIcons; ++i) {
		auto open = script::flag(scripts, static_cast<std::uint16_t>(sim::firstTownFlag + data.icons[i].flag));
		if (!open) {
			return std::unexpected(Error{"the town map: " + open.error().message});
		}
		map.open[i] = *open;
	}
	map.female = scripts.gender == 1;
	map.age = 1;
	map.selected = iconAt(data, map);
	return map;
}

std::uint16_t townMapZone(const TownMapData &data, std::uint8_t x, std::uint8_t z) {
	const std::size_t at = std::size_t{z} * data.width + x;
	const std::uint16_t zone = x < data.width && z < data.height && at < data.zones.size() ? data.zones[at] : 0;
	if (zone != 0) {
		return zone;
	}
	const auto extra = std::ranges::find_if(data.extras, [&](const TownMapExtra &e) { return e.x == x && e.z == z; });
	return extra == data.extras.end() ? 0 : extra->zone;
}

const TownMapBlock *townMapBlock(const TownMapData &data, const TownMap &map) {
	const auto found = std::ranges::find_if(data.blocks, [&](const TownMapBlock &b) {
		return b.x == map.x && b.z == map.z && (b.mask == 0 || (b.mask & map.unlock) != 0);
	});
	return found == data.blocks.end() ? nullptr : &*found;
}

bool townMapFlash(const TownMap &map) {
	return map.selected && map.frames >= kMapFlashAfter && (map.frames - kMapFlashAfter) / kMapFlashFrames % 2 == 0;
}

TownMapEnd stepTownMap(TownMap &map, const TownMapData &data, const input::Actions &held,
					   const input::Actions &pressed) {
	using input::Action;
	const auto on = [](const input::Actions &a, Action action) { return a.test(static_cast<std::size_t>(action)); };
	++map.frames;
	++map.age;
	if (map.ending != TownMapEnd::None) {
		++map.closing;
		return TownMapEnd::None;
	}
	if (map.age < kMapInput) {
		return TownMapEnd::None;
	}
	if (map.wait > 0) {
		--map.wait;
		return TownMapEnd::None;
	}
	const auto end = [&](TownMapEnd e) {
		map.ending = e;
		map.closing = 1;
		return e;
	};
	if (on(pressed, Action::Confirm) && map.selected && townMapBlock(data, map) != nullptr) {
		return end(TownMapEnd::Chosen);
	}
	if (on(pressed, Action::Cancel)) {
		return end(TownMapEnd::Closed);
	}
	int dx = on(held, Action::Right) ? 1 : on(held, Action::Left) ? -1 : 0;
	int dz = on(held, Action::Down) ? 1 : on(held, Action::Up) ? -1 : 0;
	dx = map.x + dx < kMapLeft || map.x + dx > kMapRight ? 0 : dx;
	dz = map.z + dz < kMapTop || map.z + dz > kMapBottom ? 0 : dz;
	if (dx == 0 && dz == 0) {
		return TownMapEnd::None;
	}
	map.x = static_cast<std::uint8_t>(map.x + dx);
	map.z = static_cast<std::uint8_t>(map.z + dz);
	map.wait = kMapStepFrames - 1;
	map.selected = iconAt(data, map);
	map.frames = 0;
	return TownMapEnd::None;
}

namespace {

// A fade of kMapCoverSteps steps of 2 frames, `elapsed` frames in: sixteenths toward black (field-menus.md, Screen
// fades, the same rule).
std::uint8_t coverLevel(bool in, std::uint32_t elapsed) {
	const std::uint32_t done = std::min<std::uint32_t>(kMapCoverSteps, (elapsed + 1) / 2);
	if (done == kMapCoverSteps) {
		return in ? 0 : 16;
	}
	const std::uint32_t share = done * (4096 / kMapCoverSteps);
	return static_cast<std::uint8_t>((in ? 4096 - share : share) >> 8);
}

// The circle's radius on each 2-frame step of the way in, and of the way out (town-map.md, Fades).
constexpr std::array<std::uint16_t, 3> kIrisIn{42, 85, 127}, kIrisOut{128, 85, 42};

std::uint16_t back(const TownMap &map) { return map.ending == TownMapEnd::Chosen ? kMapFieldBack : kMapPartyBack; }

}  // namespace

bool townMapDone(const TownMap &map) {
	return map.ending != TownMapEnd::None && map.closing >= back(map) + 2 * kMapCoverSteps - 1;
}

TownMapCover townMapCover(const TownMap &map) {
	if (map.ending == TownMapEnd::None) {
		if (map.age < kMapShown) {
			return {false, std::nullopt, coverLevel(false, map.age > 5 ? map.age - 5u : 0u)};
		}
		if (map.age < kMapShown + 6) {
			return {true, kIrisIn[(map.age - kMapShown) / 2u], 0};
		}
		return {true, std::nullopt, 0};
	}
	if (map.closing < kMapNarrows) {
		return {true, std::nullopt, 0};
	}
	if (map.closing < kMapNarrows + 6) {
		return {true, kIrisOut[(map.closing - kMapNarrows) / 2u], 0};
	}
	return {false, std::nullopt, map.closing <= back(map) ? std::uint8_t{16} : coverLevel(true, map.closing - back(map))};
}

render::Picture townMapIris(std::uint16_t radius) {
	render::Picture out;
	out.extent = {256, 192};
	out.rgba.assign(std::size_t{256} * 192 * 4, 0);
	const std::int32_t r2 = std::int32_t{radius} * radius;
	for (std::int32_t y = 0; y < 192; ++y) {
		const std::int32_t left = r2 - (y - 96) * (y - 96);
		std::int32_t half = 0;
		while (left > 0 && (half + 1) * (half + 1) <= left) {
			++half;
		}
		for (std::int32_t x = 0; x < 256; ++x) {
			if (x < 128 - half || x >= 128 + half) {
				out.rgba[(static_cast<std::size_t>(y) * 256 + static_cast<std::size_t>(x)) * 4 + 3] = 255;
			}
		}
	}
	return out;
}

std::size_t townMapCursorCell(const TownMap &map) {
	return map.age >= kMapCursorFrom && (map.age - kMapCursorFrom) / kMapCursorFrames % 2 == 0 ? 1 : 0;
}

std::optional<sim::Location> townMapLanding(const TownMap &map, const TownMapData &data,
											std::span<const sim::Location> open) {
	if (!map.selected) {
		return std::nullopt;
	}
	const std::uint16_t zone = data.icons[*map.selected].zone;
	std::optional<sim::Location> found;
	for (const sim::Location &l : open) {
		if (l.zone != zone) {
			continue;
		}
		if (l.x / 32 == map.x && l.z / 32 == map.z) {
			return l;
		}
		found = found ? found : std::optional(l);
	}
	return found;
}

rom::Result<TownMapArt> readTownMapArt(const fs::Tree &tree) {
	const auto member = [&](std::size_t i) { return tree.member(kPictures, i); };
	TownMapArt out;
	std::string failed;
	const auto take = [&](auto &into, std::size_t i, auto reader) {
		if (!failed.empty()) {
			return;
		}
		auto bytes = member(i);
		auto read = bytes ? reader(*bytes) : std::unexpected(bytes.error());
		if (!read) {
			failed = "member " + std::to_string(i) + ": " + read.error().message;
			return;
		}
		into = std::move(*read);
	};
	take(out.tiles, kTiles, formats::g2d::readTiles);
	take(out.background, kBackground, formats::g2d::readScreen);
	take(out.roads, kRoads, formats::g2d::readScreen);
	take(out.colors, kColors, formats::g2d::readPalettes);
	take(out.spriteColors, kSpriteColors, formats::g2d::readPalettes);
	take(out.cursorTiles, kCursorTiles, formats::g2d::readTiles);
	take(out.playerTiles, kPlayerTiles, formats::g2d::readTiles);
	take(out.iconTiles, kIconTiles, formats::g2d::readTiles);
	take(out.cursor, kCursorCells, formats::g2d::readCells);
	take(out.player, kPlayerCells, formats::g2d::readCells);
	take(out.icons, kIconCells, formats::g2d::readCells);
	if (!failed.empty()) {
		return std::unexpected(Error{"the town map's pictures, " + failed});
	}
	if (out.cursor.cells.empty() || out.player.cells.size() < 2 || out.icons.cells.size() < 7) {
		return std::unexpected(Error{"the town map's pictures: too few cells"});
	}
	return out;
}

render::Picture townMapPicture(const TownMapArt &art, const TownMap &map, const TownMapData &data,
							   const formats::Font &font, std::span<const std::uint16_t> question,
							   std::span<const std::uint16_t> name) {
	render::Picture out;
	out.extent = {256, 192};
	out.rgba.assign(std::size_t{256} * 192 * 4, 0);
	drawLayer(out, art.background, art.tiles, art.colors.colors);
	// The roads blend with the map under them: all of theirs and a quarter of its (the game's BLDCNT 0x844, BLDALPHA
	// 0x041C; town-map.md, The pictures).
	render::Picture roads = out;
	std::ranges::fill(roads.rgba, std::uint8_t{0});
	drawLayer(roads, art.roads, art.tiles, art.colors.colors);
	for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
		if (roads.rgba[i + 3] == 0) {
			continue;
		}
		for (std::size_t c = 0; c < 3; ++c) {
			const int five = std::min(31, roads.rgba[i + c] / 8 + out.rgba[i + c] / 8 / 4);
			out.rgba[i + c] = static_cast<std::uint8_t>(five << 3 | five >> 2);
		}
		out.rgba[i + 3] = 255;
	}
	for (std::size_t i = 0; i < kTownMapIcons; ++i) {
		const TownMapIcon &icon = data.icons[i];
		if (!map.open[i] && (icon.kind == 1 || icon.kind == 2)) {
			continue;
		}
		const bool flash = map.selected == i && townMapFlash(map);
		const formats::g2d::Palettes colors =
			inRow(art.spriteColors, map.open[i] ? std::size_t{flash ? kFlashRow : kOpenRow} + icon.look : kClosedRow);
		drawCellAt(out, art.icons, std::min<std::size_t>(icon.shape, art.icons.cells.size() - 1), art.iconTiles, colors,
				   icon.x + kScreenX, icon.y + kScreenY);
	}
	drawCellAt(out, art.player, map.female ? 1 : 0, art.playerTiles, art.spriteColors, blockX(map.playerX),
			   blockY(map.playerZ));
	drawCellAt(out, art.cursor, std::min(townMapCursorCell(map), art.cursor.cells.size() - 1), art.cursorTiles, art.spriteColors, blockX(map.x), blockY(map.z));
	writeLetters(out, font, question, kBarX, kBarY, kInk, kShadow);
	writeLetters(out, font, name, kNameX, kBarY, kInk, kShadow);
	return out;
}

}  // namespace pt::apps
