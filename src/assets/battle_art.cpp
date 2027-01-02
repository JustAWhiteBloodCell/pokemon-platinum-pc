#include "assets/battle_art.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <utility>
#include <vector>
#include <string>

#include "convert/g2d.h"
#include "rom/bytes.h"

namespace pt::assets {

namespace {

using rom::Error;
using rom::Result;

template <typename T>
Result<T> fail(const std::string &what) {
	return std::unexpected(Error{what});
}

// A member of an archive, read as a 2D file of one kind.
template <typename T, typename Read>
Result<T> read2d(const fs::Tree &tree, std::string_view archive, std::size_t index, Read read) {
	auto bytes = tree.member(archive, index);
	if (!bytes) {
		return fail<T>(std::string(archive) + " member " + std::to_string(index) + ": " + bytes.error().message);
	}
	auto out = read(*bytes);
	if (!out) {
		return fail<T>(std::string(archive) + " member " + std::to_string(index) + ": " + out.error().message);
	}
	return std::move(*out);
}

constexpr std::string_view kBackgrounds = "battle/graphic/pl_batt_bg.narc";
constexpr std::string_view kSprites = "poketool/pokegra/pl_pokegra.narc";
constexpr std::string_view kHeights = "poketool/pokegra/height.narc";
// One member of a record a species; the rise is its signed byte at kRiseAt (battle-view.md, Placement).
constexpr std::string_view kSpeciesData = "poketool/poke_edit/pl_poke_data.narc";
constexpr std::size_t kFrontCryAt = 0, kBackCryAt = 0x2B;  // the first bytes of its two sides' parts
constexpr std::size_t kSpeciesDataSize = 0x59, kRiseAt = 0x56, kShadowShiftAt = 0x57, kShadowSizeAt = 0x58;
// The shadows' sheet in kFormSprites, small, middle and large one under the other, and its colours.
constexpr std::uint32_t kShadows = 251, kShadowColors = 252;
constexpr std::uint8_t kShadowSizes = 3;

// The species whose pictures are in pl_otherpoke.narc by form (docs/design/battle-view.md, Forms).
constexpr std::string_view kFormSprites = "poketool/pokegra/pl_otherpoke.narc";
constexpr std::string_view kFormHeights = "poketool/pokegra/height_o.narc";
struct FormPictures {
	std::uint16_t species = 0;
	std::uint8_t forms = 0;
	std::uint8_t firstPicture = 0, firstColors = 0;  // form 0's back picture and its plain colours
	enum class Pictures : std::uint8_t { BackThenFront, AllBacksFirst } pictures = Pictures::BackThenFront;
	enum class Colors : std::uint8_t { PlainThenShiny, AllPlainFirst, SameForAll } colors = Colors::PlainThenShiny;

	std::uint32_t picture(std::uint8_t form, bool back) const {
		const std::uint32_t front = back ? 0 : 1;
		return firstPicture + (pictures == Pictures::BackThenFront ? form * 2u + front : form + front * forms);
	}
	std::uint32_t colorsOf(std::uint8_t form, bool shiny) const {
		const std::uint32_t other = shiny ? 1 : 0;
		switch (colors) {
		case Colors::PlainThenShiny:
			return firstColors + form * 2u + other;
		case Colors::AllPlainFirst:
			return firstColors + form + other * forms;
		case Colors::SameForAll:
			return firstColors + other;
		}
		return firstColors;
	}
};
constexpr std::array kFormPictures{
	FormPictures{386, 4, 0, 154, FormPictures::Pictures::BackThenFront, FormPictures::Colors::SameForAll},   // Deoxys
	FormPictures{201, 28, 8, 156, FormPictures::Pictures::BackThenFront, FormPictures::Colors::SameForAll},  // Unown
	FormPictures{351, 4, 64, 158, FormPictures::Pictures::AllBacksFirst, FormPictures::Colors::AllPlainFirst},  // Castform
	FormPictures{412, 3, 72, 166},  // Burmy
	FormPictures{413, 3, 78, 172},  // Wormadam
	FormPictures{422, 2, 84, 178, FormPictures::Pictures::AllBacksFirst},  // Shellos
	FormPictures{423, 2, 88, 182, FormPictures::Pictures::AllBacksFirst},  // Gastrodon
	FormPictures{421, 2, 92, 186, FormPictures::Pictures::AllBacksFirst, FormPictures::Colors::AllPlainFirst},  // Cherrim
	FormPictures{493, 18, 96, 190},  // Arceus, by type; 9 is the one of no type
	FormPictures{492, 2, 134, 228},  // Shaymin
	FormPictures{479, 6, 138, 232},  // Rotom
	FormPictures{487, 2, 150, 244},  // Giratina
};
// height_o.narc has a height for each picture, by its member; from Shaymin's first picture on, two members later.
constexpr std::uint32_t kLaterHeightsFrom = 134, kLaterHeights = 2;

// Where a choice's picture, colours and height are.
struct SpriteMembers {
	std::string_view archive, heights;
	std::uint32_t picture = 0, colors = 0;
	std::uint32_t height = 0;
};
SpriteMembers membersOf(const SpriteChoice &choice) {
	const auto formed = std::ranges::find(kFormPictures, choice.species, &FormPictures::species);
	if (formed == kFormPictures.end()) {
		const std::uint32_t which = (choice.back ? 0u : 2u) + (choice.female ? 0u : 1u);
		return {kSprites, kHeights, choice.species * 6u + which, choice.species * 6u + 4u + (choice.shiny ? 1u : 0u),
				choice.species * 4u + which};
	}
	const std::uint8_t form = choice.form < formed->forms ? choice.form : std::uint8_t{0};
	const std::uint32_t picture = formed->picture(form, choice.back);
	return {kFormSprites, kFormHeights, picture, formed->colorsOf(form, choice.shiny),
			picture + (picture < kLaterHeightsFrom ? 0 : kLaterHeights)};
}

constexpr std::string_view kObjects = "battle/graphic/pl_batt_obj.narc";

}  // namespace

Result<PlatformTables> readPlatformTables(rom::Bytes overlay, std::uint32_t start) {
	const auto u16At = [&](std::uint32_t offset) -> std::optional<std::uint16_t> {
		if (offset < start || !rom::fits(overlay, offset - start, 2)) {
			return std::nullopt;
		}
		return rom::le16(overlay, offset - start);
	};
	PlatformTables out;
	for (std::size_t k = 0; k < kPlatformKinds; ++k) {
		for (std::size_t side = 0; side < 2; ++side) {
			auto v = u16At(kPlatformTiles[side].offset + static_cast<std::uint32_t>(2 * k));
			if (!v) {
				return fail<PlatformTables>("the platform tables lie outside overlay 16");
			}
			out.tiles[side][k] = *v;
		}
		for (std::size_t t = 0; t < 3; ++t) {
			auto v = u16At(kPlatformColors.offset + static_cast<std::uint32_t>(2 * (3 * k + t)));
			if (!v) {
				return fail<PlatformTables>("the platform tables lie outside overlay 16");
			}
			out.colors[k][t] = *v;
		}
	}
	return out;
}

namespace {

// Overlay 16's bytes and where it is loaded.
Result<std::pair<std::vector<std::uint8_t>, std::uint32_t>> battleOverlay(const rom::Image &image) {
	for (const rom::Overlay &overlay : image.overlays()) {
		if (overlay.id != kBattleOverlay) {
			continue;
		}
		if (overlay.compressed) {
			return fail<std::pair<std::vector<std::uint8_t>, std::uint32_t>>("overlay 16 is compressed: reading it is not supported");
		}
		auto bytes = image.file(overlay.fileId);
		if (!bytes) {
			return fail<std::pair<std::vector<std::uint8_t>, std::uint32_t>>("overlay 16: " + bytes.error().message);
		}
		return std::pair{std::vector<std::uint8_t>(bytes->begin(), bytes->end()), std::uint32_t{0}};
	}
	return fail<std::pair<std::vector<std::uint8_t>, std::uint32_t>>("no overlay 16");
}

}  // namespace

Result<PlatformTables> readPlatformTables(const rom::Image &image) {
	auto overlay = battleOverlay(image);
	if (!overlay) {
		return std::unexpected(overlay.error());
	}
	return readPlatformTables(overlay->first, overlay->second);
}

Result<formats::g2d::Tiles> readHpStrip(rom::Bytes overlay, std::uint32_t start) {
	constexpr std::size_t bytes = kHpStripTiles * 32;
	if (kHpStrip.offset < start || !rom::fits(overlay, kHpStrip.offset - start, bytes)) {
		return fail<formats::g2d::Tiles>("the HP boxes' strip of tiles lies outside overlay 16");
	}
	formats::g2d::Tiles out;
	const auto from = overlay.begin() + static_cast<std::ptrdiff_t>(kHpStrip.offset - start);
	out.data.assign(from, from + static_cast<std::ptrdiff_t>(bytes));
	return out;
}

Result<HpBoxArt> readHpBoxArt(const rom::Image &image, const fs::Tree &tree) {
	auto overlay = battleOverlay(image);
	auto strip = overlay ? readHpStrip(overlay->first, overlay->second) : std::unexpected(overlay.error());
	auto player = read2d<formats::g2d::Tiles>(tree, kObjects, 191, formats::g2d::readTiles);
	auto other = read2d<formats::g2d::Tiles>(tree, kObjects, 188, formats::g2d::readTiles);
	auto colors = read2d<formats::g2d::Palettes>(tree, kObjects, 71, formats::g2d::readPalettes);
	auto digits = read2d<formats::g2d::Tiles>(tree, "graphic/pl_font.narc", 4, formats::g2d::readTiles);
	if (!strip || !player || !other || !colors || !digits) {
		return std::unexpected(!strip ? strip.error() : !player ? player.error() : !other ? other.error()
														: !colors ? colors.error() : digits.error());
	}
	for (const formats::g2d::Tiles *t : {&*player, &*other, &*digits}) {
		if (t->bits != 4) {
			return fail<HpBoxArt>("HP box art: tiles that are not 4 bits a pixel");
		}
	}
	if (player->count() < kHpBoxTiles || other->count() < kHpBoxTiles || digits->count() < 11 || colors->colors.size() < 16) {
		return fail<HpBoxArt>("HP box art: fewer than 128 box tiles, 11 digit tiles or 16 colours");
	}
	HpBoxArt out{{std::move(*player), std::move(*other)}, {}, {}, std::move(*digits), std::move(*strip)};
	constexpr std::array<std::uint32_t, 4> kDoubleBoxes{200, 194, 203, 197};
	for (std::size_t b = 0; b < kDoubleBoxes.size(); ++b) {
		auto tiles = read2d<formats::g2d::Tiles>(tree, kObjects, kDoubleBoxes[b], formats::g2d::readTiles);
		if (!tiles) {
			return std::unexpected(tiles.error());
		}
		if (tiles->bits != 4 || tiles->count() < kHpBoxTiles) {
			return fail<HpBoxArt>("HP box art: a double battle's box is not 128 tiles of 4 bits a pixel");
		}
		out.doubleBoxes[b] = std::move(*tiles);
	}
	std::copy_n(colors->colors.begin(), 16, out.colors.begin());
	return out;
}

Result<formats::Image> battlePlatform(const fs::Tree &tree, const PlatformTables &tables, std::uint8_t kind,
									  std::uint8_t side, std::uint8_t timeIndex) {
	if (kind >= kPlatformKinds || side > 1 || timeIndex > 2) {
		return fail<formats::Image>("platform kind " + std::to_string(kind) + ", side " + std::to_string(side) +
									", time " + std::to_string(timeIndex) + ": none such");
	}
	auto tiles = read2d<formats::g2d::Tiles>(tree, kObjects, tables.tiles[side][kind], formats::g2d::readTiles);
	auto cells = read2d<formats::g2d::Cells>(tree, kObjects, side == 0 ? 0x80u : 0x83u, formats::g2d::readCells);
	auto colors = read2d<formats::g2d::Palettes>(tree, kObjects, tables.colors[kind][timeIndex], formats::g2d::readPalettes);
	if (!tiles || !cells || !colors) {
		return std::unexpected(!tiles ? tiles.error() : !cells ? cells.error() : colors.error());
	}
	return convert::cellImage(*cells, 0, *tiles, *colors, {.half = kPlatformHalf});
}

Result<formats::Image> battleBackground(const fs::Tree &tree, std::uint16_t background, std::uint8_t timeIndex) {
	if (background >= kBattleBackgrounds || timeIndex > 2) {
		return fail<formats::Image>("battle background " + std::to_string(background) + " at time " +
									std::to_string(timeIndex) + ": past the archive's backgrounds");
	}
	auto tiles = read2d<formats::g2d::Tiles>(tree, kBackgrounds, background + 3u, formats::g2d::readTiles);
	auto screen = read2d<formats::g2d::Screen>(tree, kBackgrounds, 2, formats::g2d::readScreen);
	auto colors = read2d<formats::g2d::Palettes>(tree, kBackgrounds, 0xACu + 3u * background + timeIndex,
												 formats::g2d::readPalettes);
	if (!tiles || !screen || !colors) {
		return std::unexpected(!tiles ? tiles.error() : !screen ? screen.error() : colors.error());
	}
	if (screen->width < kBattleWidth || screen->height < kBattleHeight || colors->colors.empty()) {
		return fail<formats::Image>("battle background: a screen smaller than the DS's, or no colours");
	}
	auto whole = convert::screenImage(*screen, *tiles, *colors);
	if (!whole) {
		return std::unexpected(whole.error());
	}
	const std::uint16_t c = colors->colors[0];
	const std::array<std::uint8_t, 4> backdrop{static_cast<std::uint8_t>((c & 31) << 3 | (c & 31) >> 2),
											   static_cast<std::uint8_t>((c >> 5 & 31) << 3 | (c >> 5 & 31) >> 2),
											   static_cast<std::uint8_t>((c >> 10 & 31) << 3 | (c >> 10 & 31) >> 2), 255};
	formats::Image out{whole->width, kBattleHeight, std::vector<std::uint8_t>(std::size_t{whole->width} * kBattleHeight * 4)};
	for (std::uint32_t y = 0; y < kBattleHeight; ++y) {
		for (std::uint32_t x = 0; x < whole->width; ++x) {
			const std::size_t from = (std::size_t{y} * whole->width + x) * 4, to = from;
			for (std::size_t k = 0; k < 4; ++k) {
				out.rgba[to + k] = whole->rgba[from + 3] == 0 ? backdrop[k] : whole->rgba[from + k];
			}
		}
	}
	return out;
}

Result<formats::Image> moveBackground(const fs::Tree &tree, std::uint16_t tiles, std::uint16_t screen, std::uint16_t colours) {
	auto sheet = read2d<formats::g2d::Tiles>(tree, kBackgrounds, tiles, formats::g2d::readTiles);
	auto entries = read2d<formats::g2d::Screen>(tree, kBackgrounds, screen, formats::g2d::readScreen);
	auto palette = read2d<formats::g2d::Palettes>(tree, kBackgrounds, colours, formats::g2d::readPalettes);
	if (!sheet || !entries || !palette) {
		return std::unexpected(!sheet ? sheet.error() : !entries ? entries.error() : palette.error());
	}
	for (formats::g2d::ScreenEntry &entry : entries->entries) {
		entry.palette = 0;
	}
	return convert::screenImage(*entries, *sheet, *palette);
}

Result<MoveCells> moveCells(const fs::Tree &tree, std::uint16_t tiles, std::uint16_t colours, std::uint16_t cells, std::uint16_t sequences) {
	constexpr std::uint32_t kHalf = 64, kWide = 128;  // how far a cell reaches from its middle; the waves alone need more
	constexpr std::size_t kMostCells = 64;
	const auto sheet = read2d<formats::g2d::Tiles>(tree, "wazaeffect/effectclact/wechar.narc", tiles, formats::g2d::readTiles);
	const auto palette = read2d<formats::g2d::Palettes>(tree, "wazaeffect/effectclact/wepltt.narc", colours, formats::g2d::readPalettes);
	auto shapes = read2d<formats::g2d::Cells>(tree, "wazaeffect/effectclact/wecell.narc", cells, formats::g2d::readCells);
	auto animations = read2d<formats::g2d::Animations>(tree, "wazaeffect/effectclact/wecellanm.narc", sequences, formats::g2d::readAnimations);
	if (!sheet || !palette || !shapes || !animations) {
		return std::unexpected(!sheet ? sheet.error() : !palette ? palette.error() : !shapes ? shapes.error() : animations.error());
	}
	if (shapes->cells.size() > kMostCells) {
		return fail<MoveCells>("too many cells in a move's picture");
	}
	MoveCells out{{}, std::move(*animations)};
	for (std::size_t n = 0; n < shapes->cells.size(); ++n) {
		std::uint32_t half = kHalf;
		for (formats::g2d::Oam &o : shapes->cells[n].oam) {
			o.palette = 0;	// the game draws with the file's one row, whichever the cell names: the waves' name the tenth
			if (std::min(o.x, o.y) < -static_cast<std::int32_t>(kHalf) || std::max(o.x + static_cast<std::int32_t>(o.width()), o.y + static_cast<std::int32_t>(o.height())) > static_cast<std::int32_t>(kHalf)) {
				half = kWide;
			}
		}
		auto image = convert::cellImage(*shapes, n, *sheet, *palette, {.half = half});
		if (!image) {
			return std::unexpected(image.error());
		}
		out.cells.push_back(std::move(*image));
	}
	return out;
}

namespace {

// Spinda's four spots (docs/design/battle-view.md, Colours): ARM9 has a pointer to each one's pixels, pairs of x and y
// ended by kSpotEnd. A byte of the personality moves each: the low four bits in x, the high in y, less kSpotMiddle.
constexpr std::uint16_t kSpinda = 327;
constexpr std::uint32_t kArm9Base = 0x02000000, kSpotLists = 0x021007A4;
constexpr std::size_t kSpots = 4, kMostSpotPixels = 128;
constexpr std::uint8_t kSpotEnd = 0xFF;
constexpr int kSpotMiddle = 8;
constexpr std::uint8_t kLastSpottable = 3, kSpotted = 5;  // colours 1-3 turn into 6-8 in a spot

// The pixels of the picture that lie in a spot.
Result<std::vector<bool>> spotsOf(const rom::Image &image, std::uint32_t personality) {
	std::vector<bool> in(std::size_t{kSpriteSize} * kSpriteSize);
	auto lists = rom::codeAt(image, rom::CodeTable{std::nullopt, kSpotLists - kArm9Base}, kSpots * sizeof(std::uint32_t));
	if (!lists) {
		return std::unexpected(lists.error());
	}
	for (std::size_t k = 0; k < kSpots; ++k) {
		const std::uint32_t list = rom::le32(*lists, k * sizeof(std::uint32_t));
		const std::uint32_t by = personality >> 8 * k & 0xFF;
		bool ended = false;
		for (std::uint32_t i = 0; i < kMostSpotPixels && !ended; ++i) {
			auto pixel = list < kArm9Base
							 ? fail<rom::Bytes>("a list outside ARM9")
							 : rom::codeAt(image, rom::CodeTable{std::nullopt, list - kArm9Base + 2 * i}, 2);
			if (!pixel) {
				return fail<std::vector<bool>>("Spinda's spots: " + pixel.error().message);
			}
			ended = (*pixel)[0] == kSpotEnd;
			const int x = (*pixel)[0] + static_cast<int>(by & 15) - kSpotMiddle;
			const int y = (*pixel)[1] + static_cast<int>(by >> 4) - kSpotMiddle;
			if (!ended && x >= 0 && y >= 0 && x < static_cast<int>(kSpriteSize) && y < static_cast<int>(kSpriteSize)) {
				in[static_cast<std::size_t>(y) * kSpriteSize + static_cast<std::size_t>(x)] = true;
			}
		}
		if (!ended) {
			return fail<std::vector<bool>>("Spinda's spots: a list without its end");
		}
	}
	return in;
}

// Colour `c` of 15 bits as an opaque pixel at `p`.
void putColor(std::uint8_t *p, std::uint16_t c) {
	for (unsigned k = 0; k < 3; ++k) {
		const auto five = static_cast<std::uint8_t>(c >> (5 * k) & 31);
		p[k] = static_cast<std::uint8_t>(five << 3 | five >> 2);
	}
	p[3] = 255;
}

// The shadow of size `size`, 1 to kShadowSizes.
Result<formats::Image> shadowPicture(const fs::Tree &tree, std::uint8_t size) {
	auto tiles = read2d<formats::g2d::Tiles>(tree, kFormSprites, kShadows, formats::g2d::readTiles);
	auto colors = read2d<formats::g2d::Palettes>(tree, kFormSprites, kShadowColors, formats::g2d::readPalettes);
	if (!tiles || !colors) {
		return std::unexpected(!tiles ? tiles.error() : colors.error());
	}
	auto plain = formats::g2d::unscramble(std::move(*tiles), false);
	if (!plain) {
		return std::unexpected(plain.error());
	}
	if (!plain->size || colors->colors.size() < 16) {
		return fail<formats::Image>("the shadows' sheet: no size, or fewer than 16 colours");
	}
	formats::Image out{kShadowWidth, kShadowHeight, std::vector<std::uint8_t>(std::size_t{kShadowWidth} * kShadowHeight * 4)};
	for (std::uint32_t y = 0; y < kShadowHeight; ++y) {
		for (std::uint32_t x = 0; x < kShadowWidth; ++x) {
			if (const std::uint8_t v = plain->imagePixel(x, (size - 1u) * kShadowHeight + y); v != 0) {
				putColor(&out.rgba[(std::size_t{y} * kShadowWidth + x) * 4], colors->colors[v & 15]);
			}
		}
	}
	return out;
}

// The animation as one comes in (battle-view.md), in a species' record, of either side: which movement, its delay, and ten steps of
// four bytes, a picture and its time first. A step's first byte may end the steps or go back to an earlier one, so many
// times in all. Times are in steps of 2 frames.
constexpr std::size_t kMovementAt = 1, kMovementDelayAt = 2, kPictureSteps = 3, kPictureStepSize = 4, kPictureStepCount = 10;
constexpr std::uint8_t kPicturesEnd = 0xFF, kPicturesBack = 0xFE, kPicturesBackLast = kPicturesBack - (kPictureStepCount - 1);
constexpr std::uint32_t kLongestAnimation = 1000;  // no species of the ROM comes near it
constexpr std::uint32_t kPicturesOver = 3;  // from the last picture's end

// The frames each movement takes, of a foe or of the player's side. One that is not here is never longer than its species'
// pictures.
struct Movement {
	std::uint8_t id, frames;
};
constexpr std::array kMovements{
	Movement{0, 55}, Movement{1, 45}, Movement{2, 47}, Movement{3, 87}, Movement{4, 103}, Movement{5, 45}, Movement{6, 31},
	Movement{7, 75}, Movement{8, 47}, Movement{9, 107}, Movement{10, 119}, Movement{11, 55}, Movement{12, 87},
	Movement{13, 107}, Movement{14, 83}, Movement{15, 71}, Movement{16, 87}, Movement{17, 107}, Movement{18, 47},
	Movement{19, 73}, Movement{20, 47}, Movement{21, 55}, Movement{22, 107}, Movement{23, 87}, Movement{24, 53},
	Movement{25, 55}, Movement{29, 55}, Movement{51, 71}, Movement{52, 71}, Movement{55, 87}, Movement{57, 45},
	Movement{61, 83}, Movement{64, 47}, Movement{67, 47}, Movement{68, 47}, Movement{69, 37}, Movement{71, 83},
	Movement{72, 83}, Movement{73, 83}, Movement{77, 71}, Movement{78, 55}, Movement{79, 71}, Movement{80, 71},
	Movement{81, 55}, Movement{82, 71}, Movement{84, 103}, Movement{85, 135}, Movement{86, 67}, Movement{87, 67},
	Movement{88, 97}, Movement{89, 47}, Movement{90, 47}, Movement{91, 87}, Movement{92, 71}, Movement{93, 71},
	Movement{94, 55}, Movement{95, 79}, Movement{96, 83}, Movement{97, 91}, Movement{98, 79}, Movement{104, 75},
	Movement{105, 45}, Movement{106, 103}, Movement{108, 55}, Movement{109, 71}, Movement{110, 55}, Movement{125, 47},
	Movement{128, 67}, Movement{129, 107}, Movement{130, 127}, Movement{131, 71}, Movement{132, 67}, Movement{134, 31},
	Movement{135, 75}, Movement{136, 107}, Movement{138, 87}, Movement{140, 107}, Movement{141, 107}};

std::uint32_t pictureFrames(std::span<const std::uint8_t> record) {
	std::array<std::uint8_t, kPictureStepCount> gone{};  // the times each step has gone back
	std::uint32_t steps = 0;
	std::size_t at = 0;
	while (at < kPictureStepCount) {
		const std::uint8_t picture = record[kPictureSteps + kPictureStepSize * at], time = record[kPictureSteps + kPictureStepSize * at + 1];
		if (picture == kPicturesEnd) {
			break;
		}
		if (picture < kPicturesBackLast) {
			steps += time + 1u;
			++at;
			continue;
		}
		const std::size_t to = kPicturesBack - picture;
		if (to >= at) {
			break;  // it can only go back
		}
		if (gone[at] + 1u < time) {
			++gone[at];
			at = to;
		} else {
			++at;
		}
	}
	return 2 * steps + kPicturesOver;
}

std::uint16_t animationFrames(std::span<const std::uint8_t> record) {
	const auto *movement = std::ranges::find(kMovements, record[kMovementAt], &Movement::id);
	const std::uint32_t moves = (movement != kMovements.end() ? movement->frames : 0u) + 2u * record[kMovementDelayAt];
	return static_cast<std::uint16_t>(std::min<std::uint32_t>(std::max(moves, pictureFrames(record)), kLongestAnimation));
}

}  // namespace

Result<std::vector<CryDelay>> cryDelays(std::span<const std::uint8_t> records) {
	std::vector<CryDelay> out;
	for (std::size_t species = 0; species <= kLastSpecies; ++species) {
		if (records.size() < (species + 1) * kSpeciesDataSize) {
			return fail<std::vector<CryDelay>>("the cries' delays: pl_poke_data ends in species " + std::to_string(species));
		}
		const auto record = records.subspan(species * kSpeciesDataSize, kSpeciesDataSize);
		out.push_back({record[kFrontCryAt], record[kBackCryAt], animationFrames(record),
					   animationFrames(record.subspan(kBackCryAt))});
	}
	return out;
}

Result<std::vector<CryDelay>> readCryDelays(const fs::Tree &tree) {
	auto records = tree.member(kSpeciesData, 0);
	return records ? cryDelays(*records) : fail<std::vector<CryDelay>>("the cries' delays: " + records.error().message);
}

Result<PokemonSprite> pokemonSprite(const fs::Tree &tree, const SpriteChoice &choice) {
	if (choice.species == 0 || choice.species > kLastSpecies) {
		return fail<PokemonSprite>("no species " + std::to_string(choice.species));
	}
	SpriteMembers members = membersOf(choice);
	auto tiles = read2d<formats::g2d::Tiles>(tree, members.archive, members.picture, formats::g2d::readTiles);
	if (!tiles) {
		// A species of one gender has pictures in that gender's members alone.
		SpriteChoice other = choice;
		other.female = !choice.female;
		const SpriteMembers others = membersOf(other);
		if (auto found = read2d<formats::g2d::Tiles>(tree, others.archive, others.picture, formats::g2d::readTiles); found) {
			tiles = std::move(found);
			members = others;
		}
	}
	auto colors = read2d<formats::g2d::Palettes>(tree, members.archive, members.colors, formats::g2d::readPalettes);
	if (!tiles || !colors) {
		return std::unexpected(!tiles ? tiles.error() : colors.error());
	}
	auto plain = formats::g2d::unscramble(std::move(*tiles), false);
	if (!plain) {
		return std::unexpected(plain.error());
	}
	if (!plain->size || plain->size->width * 8u < 2 * kSpriteSize || plain->size->height * 8u < kSpriteSize ||
		colors->colors.size() < 16) {
		return fail<PokemonSprite>("species " + std::to_string(choice.species) + ": a sprite sheet smaller than two 80 x 80 frames");
	}
	auto heights = tree.member(members.heights, members.height);
	if (!heights || heights->empty()) {
		return fail<PokemonSprite>("species " + std::to_string(choice.species) + "'s height: " +
								   (heights ? std::string("an empty member") : heights.error().message));
	}
	auto records = tree.member(kSpeciesData, 0);
	const std::size_t riseAt = choice.species * kSpeciesDataSize + kRiseAt;
	if (!records || records->size() <= riseAt - kRiseAt + kShadowSizeAt) {
		return fail<PokemonSprite>("species " + std::to_string(choice.species) + "'s rise: " +
								   (records ? std::string("past pl_poke_data's records") : records.error().message));
	}
	auto spots = choice.species == kSpinda && !choice.back ? spotsOf(tree.image(), choice.personality)
														   : Result<std::vector<bool>>(std::vector<bool>{});
	if (!spots) {
		return std::unexpected(spots.error());
	}
	PokemonSprite out{{kSpriteSize, kSpriteSize, std::vector<std::uint8_t>(std::size_t{kSpriteSize} * kSpriteSize * 4)},
					  (*heights)[0], static_cast<std::int8_t>((*records)[riseAt])};
	const std::uint8_t shadow = (*records)[riseAt - kRiseAt + kShadowSizeAt];
	if (!choice.back && shadow != 0 && shadow <= kShadowSizes) {
		auto picture = shadowPicture(tree, shadow);
		if (!picture) {
			return fail<PokemonSprite>("a shadow: " + picture.error().message);
		}
		out.shadow = std::move(*picture);
		out.shadowShift = static_cast<std::int8_t>((*records)[riseAt - kRiseAt + kShadowShiftAt]);
	}
	for (std::uint32_t y = 0; y < kSpriteSize; ++y) {
		for (std::uint32_t x = 0; x < kSpriteSize; ++x) {
			std::uint8_t v = plain->imagePixel(x, y);
			if (v == 0) {
				continue;
			}
			if (!spots->empty() && v <= kLastSpottable && (*spots)[std::size_t{y} * kSpriteSize + x]) {
				v += kSpotted;
			}
			putColor(&out.picture.rgba[(std::size_t{y} * kSpriteSize + x) * 4], colors->colors[v]);
		}
	}
	return out;
}

std::uint8_t spriteForms(std::uint16_t species) {
	const auto formed = std::ranges::find(kFormPictures, species, &FormPictures::species);
	return formed == kFormPictures.end() ? std::uint8_t{1} : formed->forms;
}

PokemonSprite spriteOrClear(const fs::Tree &tree, const SpriteChoice &choice) {
	auto sprite = pokemonSprite(tree, choice);
	if (sprite) {
		return std::move(*sprite);
	}
	std::fprintf(stderr, "a Pokémon's picture is left out: %s\n", sprite.error().message.c_str());
	return {{kSpriteSize, kSpriteSize, std::vector<std::uint8_t>(std::size_t{kSpriteSize} * kSpriteSize * 4)}, 0, 0};
}

std::array<PokemonSprite, 2> dollSprites(const fs::Tree &tree) {
	constexpr std::uint32_t kBack = 248, kColors = 250;			  // the front's picture is after the back's
	constexpr std::array<std::int32_t, 2> kLower{15, 23};		  // rows its frame is drawn lower than a Pokémon's place
	std::array<PokemonSprite, 2> out;
	const auto colors = read2d<formats::g2d::Palettes>(tree, kFormSprites, kColors, formats::g2d::readPalettes);
	for (std::uint32_t side = 0; side < out.size(); ++side) {
		auto tiles = read2d<formats::g2d::Tiles>(tree, kFormSprites, kBack + side, formats::g2d::readTiles);
		auto plain = tiles ? formats::g2d::unscramble(std::move(*tiles), false) : std::unexpected(tiles.error());
		if (!plain || !colors || !plain->size || plain->size->width * 8u < kSpriteSize || plain->size->height * 8u < kSpriteSize || colors->colors.size() < 16) {
			std::fprintf(stderr, "a substitute's doll is left out: %s\n", !plain ? plain.error().message.c_str() : !colors ? colors.error().message.c_str() : "a small sheet");
			return {};
		}
		formats::Image picture{kSpriteSize, kSpriteSize, std::vector<std::uint8_t>(std::size_t{kSpriteSize} * kSpriteSize * 4)};
		std::uint32_t last = 0;
		for (std::uint32_t at = 0; at < kSpriteSize * kSpriteSize; ++at) {
			if (const std::uint8_t v = plain->imagePixel(at % kSpriteSize, at / kSpriteSize); v != 0 && v < colors->colors.size()) {
				putColor(&picture.rgba[std::size_t{at} * 4], colors->colors[v]);
				last = at / kSpriteSize;
			}
		}
		const auto height = static_cast<std::uint8_t>(kSpriteSize - 1 - last);
		out[side] = {std::move(picture), height, static_cast<std::int8_t>(height - kLower[side])};
	}
	return out;
}

}  // namespace pt::assets
