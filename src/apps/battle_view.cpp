#include "apps/battle_view.h"

#include <algorithm>

namespace pt::apps {

namespace {

// Strip tiles (battle-view.md, HP boxes): a bar's tile shows base + its filled pixels, 0-8.
constexpr std::uint8_t kHpGreen = 0x02, kHpYellow = 0x0B, kHpRed = 0x14, kExpBlue = 0x1D;
constexpr std::uint32_t kHpWidth = 48, kExpWidth = 96;
// The gender sign with "Lv", two tiles over two: male, female, none.
constexpr std::array<std::array<std::uint8_t, 2>, 3> kGenderTiles{{{0x3E, 0x4A}, {0x3C, 0x48}, {0x40, 0x4C}}};

// Each side's places in its box, in pixels.
struct BoxPlaces {
	std::uint32_t nameX, genderX, levelX, hpBarX;
};
constexpr std::array<BoxPlaces, 2> kPlaces{{{24, 88, 104, 72}, {8, 72, 88, 56}}};
constexpr std::uint32_t kNameY = 16, kGenderY = 16, kLevelY = 20, kHpBarY = 32, kExpX = 24, kExpY = 48;
constexpr std::uint32_t kHpNumbersY = 40, kHpNowX = 64, kHpMaxX = 96;
// Numbers take three 8-pixel slots; the name a window 64 x 16.
constexpr std::size_t kSlots = 3;
constexpr std::uint32_t kNameWidth = 64, kNameHeight = 16;
constexpr std::uint8_t kPaper = 0xF, kInk = 0xE, kShadow = 2;

}  // namespace

std::uint32_t barFill(std::uint32_t value, std::uint32_t max, std::uint32_t width) {
	if (max == 0 || value == 0) {
		return 0;
	}
	value = std::min(value, max);
	return std::max<std::uint32_t>(1, static_cast<std::uint32_t>(std::uint64_t{value} * width / max));
}

formats::Image hpBoxPicture(const assets::HpBoxArt &art, const formats::Font &font, std::size_t side, const HpBoxShown &shown) {
	constexpr std::uint32_t width = 128, height = 64;
	side = std::min<std::size_t>(side, 1);
	std::vector<std::uint8_t> index(std::size_t{width} * height);
	const auto at = [&](std::int64_t x, std::int64_t y) -> std::uint8_t * {
		return x >= 0 && y >= 0 && x < width && y < height ? &index[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)] : nullptr;
	};
	// Tile k of the box: sprite k / 64, its tiles in rows of 8.
	for (std::size_t k = 0; k < assets::kHpBoxTiles; ++k) {
		const std::uint32_t left = static_cast<std::uint32_t>(k / 64 * 64 + k % 8 * 8), top = static_cast<std::uint32_t>(k % 64 / 8 * 8);
		for (unsigned y = 0; y < 8; ++y) {
			for (unsigned x = 0; x < 8; ++x) {
				*at(left + x, top + y) = art.boxes[side].pixel(k, x, y);
			}
		}
	}
	// Strip and digit tiles replace the box's pixels; a digit's 0 is paper, 1 ink and 2 shadow, as the name's.
	const auto stripTile = [&](std::size_t tile, std::uint32_t left, std::uint32_t top) {
		for (unsigned y = 0; y < 8; ++y) {
			for (unsigned x = 0; x < 8; ++x) {
				if (std::uint8_t *p = at(left + x, top + y)) {
					*p = art.strip.pixel(tile, x, y);
				}
			}
		}
	};
	const auto ink = [&](std::uint8_t v, std::int64_t x, std::int64_t y) {
		if (std::uint8_t *p = at(x, y)) {
			*p = v == 1 ? kInk : v == 2 ? kShadow : kPaper;
		}
	};
	// A number in three slots from `left`, left-aligned or right-aligned; empty slots are paper.
	const auto number = [&](std::uint32_t value, std::uint32_t left, std::uint32_t top, bool right) {
		std::vector<std::uint8_t> digits;
		do {
			digits.insert(digits.begin(), static_cast<std::uint8_t>(value % 10));
			value /= 10;
		} while (value != 0 && digits.size() < kSlots);
		const std::size_t first = right ? kSlots - digits.size() : 0;
		for (std::size_t slot = 0; slot < kSlots; ++slot) {
			const bool filled = slot >= first && slot - first < digits.size();
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					ink(filled ? art.digits.pixel(digits[slot - first], x, y) : 0, static_cast<std::int64_t>(left + 8 * slot + x), top + y);
				}
			}
		}
	};
	const BoxPlaces &place = kPlaces[side];
	constexpr auto cell = static_cast<std::uint32_t>(formats::Font::cell);
	std::vector<std::uint8_t> name(std::size_t{kNameWidth} * kNameHeight);
	std::uint32_t x = 0;
	for (const std::uint16_t code : shown.name) {
		if (code < 1 || code > font.glyphs.size()) {
			continue;
		}
		const std::size_t g = code - 1u;
		for (std::uint32_t gy = 0; gy < cell && gy < kNameHeight; ++gy) {
			for (std::uint32_t gx = 0; gx < cell && x + gx < kNameWidth; ++gx) {
				name[gy * kNameWidth + x + gx] = font.glyphs[g][gy * cell + gx];
			}
		}
		x += g < font.widths.size() ? font.widths[g] : cell;
	}
	for (std::uint32_t y = 0; y < kNameHeight; ++y) {
		for (std::uint32_t nx = 0; nx < kNameWidth; ++nx) {
			ink(name[y * kNameWidth + nx], place.nameX + nx, kNameY + y);
		}
	}
	const auto &gender = kGenderTiles[!shown.female ? 2 : *shown.female ? 1 : 0];
	for (std::uint32_t row = 0; row < 2; ++row) {
		for (std::uint32_t column = 0; column < 2; ++column) {
			stripTile(gender[row] + column, place.genderX + 8 * column, kGenderY + 8 * row);
		}
	}
	number(shown.level, place.levelX, kLevelY, false);
	const auto bar = [&](std::uint32_t fill, std::uint32_t tiles, std::uint8_t base, std::uint32_t left, std::uint32_t top) {
		for (std::uint32_t t = 0; t < tiles; ++t) {
			const std::uint32_t n = fill >= 8 * (t + 1) ? 8 : fill > 8 * t ? fill - 8 * t : 0;
			stripTile(base + n, left + 8 * t, top);
		}
	};
	const std::uint32_t hpFill = barFill(shown.hp, shown.maxHp, kHpWidth);
	bar(hpFill, kHpWidth / 8, hpFill > kHpWidth / 2 ? kHpGreen : hpFill * 5 >= kHpWidth ? kHpYellow : kHpRed, place.hpBarX, kHpBarY);
	if (side == 0) {
		number(shown.hp, kHpNowX, kHpNumbersY, true);
		number(shown.maxHp, kHpMaxX, kHpNumbersY, false);
		bar(shown.level >= 100 ? 0 : barFill(shown.exp, shown.expToNext, kExpWidth), kExpWidth / 8, kExpBlue, kExpX, kExpY);
	}
	formats::Image out{width, height, std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
	for (std::size_t i = 0; i < index.size(); ++i) {
		if (index[i] == 0) {
			continue;
		}
		const std::uint16_t c = art.colors[index[i] & 15];
		for (unsigned k = 0; k < 3; ++k) {
			const auto five = static_cast<std::uint8_t>(c >> (5 * k) & 31);
			out.rgba[i * 4 + k] = static_cast<std::uint8_t>(five << 3 | five >> 2);
		}
		out.rgba[i * 4 + 3] = 255;
	}
	return out;
}

render::Picture battlePicture(const BattleArt &art) {
	render::Picture out{{assets::kBattleWidth, assets::kBattleHeight},
						std::vector<std::uint8_t>(std::size_t{assets::kBattleWidth} * assets::kBattleHeight * 4)};
	if (art.background.width == assets::kBattleWidth && art.background.height == assets::kBattleHeight) {
		std::ranges::copy(art.background.rgba, out.rgba.begin());
	}
	const auto paste = [&](const formats::Image &picture, std::int64_t left, std::int64_t top) {
		for (std::uint32_t y = 0; y < picture.height; ++y) {
			for (std::uint32_t x = 0; x < picture.width; ++x) {
				const std::uint8_t *p = &picture.rgba[(std::size_t{y} * picture.width + x) * 4];
				const std::int64_t sx = left + x, sy = top + y;
				if (p[3] == 0 || sx < 0 || sy < 0 || sx >= assets::kBattleWidth || sy >= assets::kBattleHeight) {
					continue;
				}
				std::copy(p, p + 4, out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(sy) * assets::kBattleWidth + static_cast<std::size_t>(sx)) * 4));
			}
		}
	};
	for (const std::size_t side : {1u, 0u}) {
		const formats::Image &p = art.platforms[side];
		if (p.rgba.size() == std::size_t{p.width} * p.height * 4) {
			paste(p, kPlatformAt[side][0] - std::int64_t{p.width / 2}, kPlatformAt[side][1] - std::int64_t{p.height / 2});
		}
	}
	for (const std::size_t side : {1u, 0u}) {
		const assets::PokemonSprite &s = art.sprites[side];
		if (s.picture.rgba.size() == std::size_t{s.picture.width} * s.picture.height * 4) {
			paste(s.picture, kSpriteAt[side][0], kSpriteAt[side][1] + std::int64_t{s.height} - s.rise);
		}
	}
	for (const std::size_t side : {0u, 1u}) {
		const formats::Image &b = art.hpBoxes[side];
		if (b.rgba.size() == std::size_t{b.width} * b.height * 4) {
			paste(b, kHpBoxAt[side][0], kHpBoxAt[side][1]);
		}
	}
	const render::Picture &box = art.message;
	if (box.rgba.size() == std::size_t{box.extent.width} * box.extent.height * 4) {
		const auto five = [&](int shift) {
			return static_cast<std::uint8_t>((art.messageFill >> shift & 31) << 3 | (art.messageFill >> shift & 31) >> 2);
		};
		formats::Image filled{box.extent.width, box.extent.height, box.rgba};
		for (std::size_t k = 0; k < filled.rgba.size(); k += 4) {
			if (filled.rgba[k + 3] == 0) {
				filled.rgba[k] = five(0);
				filled.rgba[k + 1] = five(5);
				filled.rgba[k + 2] = five(10);
				filled.rgba[k + 3] = 255;
			}
		}
		paste(filled, kMessageAt[0], kMessageAt[1]);
	}
	return out;
}

}  // namespace pt::apps
