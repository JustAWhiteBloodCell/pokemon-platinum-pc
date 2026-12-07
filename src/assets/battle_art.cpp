#include "assets/battle_art.h"

#include <array>
#include <algorithm>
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
constexpr std::string_view kRises = "poketool/pokegra/poke_yofs.narc";

// Species whose sprites the game takes from pl_otherpoke.narc by form, and Spinda, whose spots are drawn over its
// sprite by its personality (docs/design/battle-view.md, Sprites).
constexpr std::array<std::uint16_t, kSpritesNotDrawn> kNotDrawn{201, 327, 351, 386, 412, 413, 421, 422, 423, 479, 487, 492, 493};

constexpr std::string_view kObjects = "battle/graphic/pl_batt_obj.narc";

}  // namespace

Result<PlatformTables> readPlatformTables(rom::Bytes overlay, std::uint32_t ramAddress) {
	const auto u16At = [&](std::uint32_t address) -> std::optional<std::uint16_t> {
		if (address < ramAddress || !rom::fits(overlay, address - ramAddress, 2)) {
			return std::nullopt;
		}
		return rom::le16(overlay, address - ramAddress);
	};
	PlatformTables out;
	for (std::size_t k = 0; k < kPlatformKinds; ++k) {
		for (std::size_t side = 0; side < 2; ++side) {
			auto v = u16At(kPlatformTilesAddress[side] + static_cast<std::uint32_t>(2 * k));
			if (!v) {
				return fail<PlatformTables>("the platform tables lie outside overlay 16");
			}
			out.tiles[side][k] = *v;
		}
		for (std::size_t t = 0; t < 3; ++t) {
			auto v = u16At(kPlatformColorsAddress + static_cast<std::uint32_t>(2 * (3 * k + t)));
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
		return std::pair{std::vector<std::uint8_t>(bytes->begin(), bytes->end()), overlay.ramAddress};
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

Result<formats::g2d::Tiles> readHpStrip(rom::Bytes overlay, std::uint32_t ramAddress) {
	constexpr std::size_t bytes = kHpStripTiles * 32;
	if (kHpStripAddress < ramAddress || !rom::fits(overlay, kHpStripAddress - ramAddress, bytes)) {
		return fail<formats::g2d::Tiles>("the HP boxes' strip of tiles lies outside overlay 16");
	}
	formats::g2d::Tiles out;
	const auto from = overlay.begin() + static_cast<std::ptrdiff_t>(kHpStripAddress - ramAddress);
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
	formats::Image out{kBattleWidth, kBattleHeight, std::vector<std::uint8_t>(std::size_t{kBattleWidth} * kBattleHeight * 4)};
	for (std::uint32_t y = 0; y < kBattleHeight; ++y) {
		for (std::uint32_t x = 0; x < kBattleWidth; ++x) {
			const std::size_t from = (std::size_t{y} * whole->width + x) * 4, to = (std::size_t{y} * kBattleWidth + x) * 4;
			for (std::size_t k = 0; k < 4; ++k) {
				out.rgba[to + k] = whole->rgba[from + 3] == 0 ? backdrop[k] : whole->rgba[from + k];
			}
		}
	}
	return out;
}

Result<PokemonSprite> pokemonSprite(const fs::Tree &tree, const SpriteChoice &choice) {
	if (choice.species == 0 || choice.species > 493) {
		return fail<PokemonSprite>("no species " + std::to_string(choice.species));
	}
	for (const std::uint16_t s : kNotDrawn) {
		if (choice.species == s) {
			return fail<PokemonSprite>("species " + std::to_string(s) + "'s sprite (forms or spots) is not drawn yet (O41)");
		}
	}
	const unsigned which = (choice.back ? 0u : 2u) + (choice.female ? 0u : 1u);
	auto tiles = read2d<formats::g2d::Tiles>(tree, kSprites, choice.species * 6u + which, formats::g2d::readTiles);
	auto colors = read2d<formats::g2d::Palettes>(tree, kSprites, choice.species * 6u + 4u + (choice.shiny ? 1u : 0u),
												 formats::g2d::readPalettes);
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
	auto heights = tree.member(kHeights, choice.species * 4u + which);
	if (!heights || heights->empty()) {
		return fail<PokemonSprite>("species " + std::to_string(choice.species) + "'s height: " +
								   (heights ? std::string("an empty member") : heights.error().message));
	}
	auto rises = tree.member(kRises, 0);
	if (!rises || rises->size() <= choice.species) {
		return fail<PokemonSprite>("species " + std::to_string(choice.species) + "'s rise: " +
								   (rises ? std::string("past poke_yofs's table") : rises.error().message));
	}
	PokemonSprite out{{kSpriteSize, kSpriteSize, std::vector<std::uint8_t>(std::size_t{kSpriteSize} * kSpriteSize * 4)},
					  (*heights)[0], static_cast<std::int8_t>((*rises)[choice.species])};
	for (std::uint32_t y = 0; y < kSpriteSize; ++y) {
		for (std::uint32_t x = 0; x < kSpriteSize; ++x) {
			const std::uint8_t v = plain->imagePixel(x, y);
			if (v == 0) {
				continue;
			}
			const std::uint16_t c = colors->colors[v];
			std::uint8_t *p = &out.picture.rgba[(std::size_t{y} * kSpriteSize + x) * 4];
			for (unsigned k = 0; k < 3; ++k) {
				const auto five = static_cast<std::uint8_t>(c >> (5 * k) & 31);
				p[k] = static_cast<std::uint8_t>(five << 3 | five >> 2);
			}
			p[3] = 255;
		}
	}
	return out;
}

}  // namespace pt::assets
