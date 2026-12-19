#include "apps/dex_screen.h"

#include <array>
#include <format>

#include "apps/dex_screen_parts.h"
#include "apps/menu_draw.h"

namespace pt::apps {

using namespace dex_parts;

namespace {

constexpr std::size_t kSizeBack = 74;
constexpr std::uint16_t kSizeTitleWord = 105, kHeightCheckWord = 43, kBoyHeightWord = 95, kGirlHeightWord = 96;

// The words' places: the heading's y (centred), and in each box the name's top left, the HT label's, and the height's
// right end, the Pokémon's box then the player's.
constexpr std::int64_t kHeadingY = 24, kBoxNameY = 152, kBoxHeightY = 168;
constexpr std::array<std::int64_t, 2> kBoxNameX{26, 146}, kBoxLabelX{32, 152}, kBoxValueRight{110, 230};

// zukan_data.narc's size values by their place in Lists::sizes (member 3 + place), for the boy and the girl: the
// Pokémon's scale, the trainer's, the Pokémon's y offset, the trainer's (members 6, 5, 10, 9; and 4, 3, 8, 7).
struct SizeMembers {
	std::size_t scale, trainerScale, y, trainerY;
};
constexpr std::array<SizeMembers, 2> kSizeMembers{{{3, 2, 7, 6}, {1, 0, 5, 4}}};

// A scale value of kUnitScale draws a picture at its own size.
constexpr std::int32_t kUnitScale = 256;

// Where each picture is drawn, in quarter pixels (pokedex-screen.md, The size page; fitted to the game's frames): its
// centre at 1x, the y before its offset, and the point it scales about, from its centre; and whether its colours keep
// a trace (each channel / kDarken) or go black.
struct Placing {
	std::int32_t x, y, pivotX, pivotY;
	bool shaded;
};
constexpr std::int32_t kQuarters = 4;
constexpr Placing kPicturePlace{88 * kQuarters, 353, 0, 0, true}, kTrainerPlace{167 * kQuarters, 317, 4, 35, false};

// A shaded picture's colour channel (5 bits) is drawn divided by this: nearly black.
constexpr unsigned kDarken = 16;

std::int32_t floorDiv(std::int32_t a, std::int32_t b) { return a / b - (a % b != 0 && (a < 0) != (b < 0) ? 1 : 0); }

// Draws `picture`'s opaque pixels darkened, scaled by kUnitScale / scale about its pivot, its centre at `place`
// moved down `offset` pixels: screen pixel x shows the picture's column floor((x - pivot) * scale / kUnitScale) from
// the pivot's.
void drawSilhouette(render::Picture &out, const formats::Image &picture, std::int32_t scale, const Placing &place,
					std::int32_t offset) {
	const std::int32_t w = static_cast<std::int32_t>(picture.width), h = static_cast<std::int32_t>(picture.height);
	const std::int32_t px = place.x + place.pivotX, py = place.y + kQuarters * offset + place.pivotY;
	for (std::int32_t y = 0; y < static_cast<std::int32_t>(kScreenHeight); ++y) {
		for (std::int32_t x = 0; x < static_cast<std::int32_t>(kScreenWidth); ++x) {
			const std::int32_t u = floorDiv((kQuarters * x - px) * scale + (kQuarters * w / 2 + place.pivotX) * kUnitScale,
											kQuarters * kUnitScale);
			const std::int32_t v = floorDiv((kQuarters * y - py) * scale + (kQuarters * h / 2 + place.pivotY) * kUnitScale,
											kQuarters * kUnitScale);
			if (u < 0 || v < 0 || u >= w || v >= h) {
				continue;
			}
			const std::size_t i = (static_cast<std::size_t>(v) * picture.width + static_cast<std::size_t>(u)) * render::kRgbaBytes;
			if (picture.rgba[i + render::kAlpha] != 0) {
				const std::size_t o = (static_cast<std::size_t>(y) * kScreenWidth + static_cast<std::size_t>(x)) * render::kRgbaBytes;
				for (std::size_t k = 0; k < render::kColorChannels; ++k) {
					out.rgba[o + k] = widen5(place.shaded ? narrow8(picture.rgba[i + k]) / kDarken : 0);
				}
			}
		}
	}
}

}  // namespace

Result<DexSizeArt> readDexSizeArt(const fs::Tree &tree) {
	auto back = member<formats::g2d::Screen>(tree, kSizeBack, formats::g2d::readScreen);
	if (!back) {
		return std::unexpected(back.error());
	}
	return DexSizeArt{std::move(*back)};
}

Result<DexSize> dexSize(const formats::dex::Lists &lists, std::uint16_t species, formats::Message height,
						std::vector<std::uint16_t> player, bool girl) {
	if (species < 1 || species > formats::dex::speciesCount) {
		return std::unexpected(Error{std::format("species {} has no size page", species)});
	}
	const auto at = [&](std::size_t k) { return species < lists.sizes[k].size() ? lists.sizes[k][species] : std::uint16_t{0}; };
	const SizeMembers &k = kSizeMembers[girl ? 1 : 0];
	DexSize out{species, at(k.scale), at(k.trainerScale), static_cast<std::int16_t>(at(k.y)),
				static_cast<std::int16_t>(at(k.trainerY)), std::move(height), std::move(player), girl};
	if (out.scale == 0 || out.trainerScale == 0) {
		return std::unexpected(Error{std::format("species {}: a size page scale of 0", species)});
	}
	return out;
}

render::Picture dexSizePicture(const DexArt &art, const DexEntryArt &page, const DexSizeArt &size, const DexSize &shown,
							   const formats::Image *picture, const formats::Image *trainer) {
	render::Picture out = filled(page.colors[0]);
	drawPart(out, size.back, page.tiles, page.colors, 0, kScreenRows, 0, 0);
	if (picture != nullptr) {
		drawSilhouette(out, *picture, shown.scale, kPicturePlace, shown.y);
	}
	if (trainer != nullptr) {
		drawSilhouette(out, *trainer, shown.trainerScale, kTrainerPlace, shown.trainerY);
	}
	drawPart(out, page.bars, page.tiles, page.colors, 0, kScreenRows, 0, 0);
	drawSizeWords(out, art, page,
				  {kHeightCheckWord, kHeightWord, shown.girl ? kGirlHeightWord : kBoyHeightWord, shown.species},
				  shown.height, shown.player);
	return out;
}

namespace dex_parts {

void drawSizeWords(render::Picture &out, const DexArt &art, const DexEntryArt &page, const SizeWords &words,
				   const formats::Message &value, std::span<const std::uint16_t> player) {
	// Layer 1's words, as the entry page's.
	const std::uint16_t ink = color(page.colors, kInkColor), shadow = color(page.colors, kShadowColor);
	const std::vector<std::uint16_t> heading = characters(art.words[words.heading]);
	writeLetters(out, art.font, heading, (std::int64_t{kScreenWidth} - lettersWidth(art.font, heading)) / 2, kHeadingY, ink,
				 shadow);
	const std::vector<std::uint16_t> label = characters(art.words[words.label]);
	const std::array<std::vector<std::uint16_t>, 2> names{
		words.species < art.names.size() ? characters(art.names[words.species]) : std::vector<std::uint16_t>{},
		std::vector<std::uint16_t>(player.begin(), player.end())};
	const std::array<std::vector<std::uint16_t>, 2> values{characters(value), characters(art.words[words.player])};
	for (std::size_t b = 0; b < names.size(); ++b) {
		writeLetters(out, art.font, names[b], kBoxNameX[b], kBoxNameY, ink, shadow);
		writeLetters(out, art.font, label, kBoxLabelX[b], kBoxHeightY, ink, shadow);
		writeLetters(out, art.font, values[b], kBoxValueRight[b] - lettersWidth(art.font, values[b]), kBoxHeightY, ink,
					 shadow);
	}
	writeOutlined(out, art.rowFont, characters(art.words[kSizeTitleWord]), kTitleX, 0,
				  std::span(page.spriteColors.colors).subspan(kTitleRow * kRowColors, kRowColors));
}

}  // namespace dex_parts

}  // namespace pt::apps
