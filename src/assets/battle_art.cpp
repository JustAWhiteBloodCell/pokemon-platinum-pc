#include "assets/battle_art.h"

#include <array>
#include <string>

#include "convert/g2d.h"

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
// sprite by its personality (docs/design/battle-view.md; the list is the explainer's, a `guess` until a run shows each).
constexpr std::array<std::uint16_t, kSpritesNotDrawn> kNotDrawn{201, 327, 351, 386, 412, 413, 421, 422, 423, 479, 487, 492, 493};

}  // namespace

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
