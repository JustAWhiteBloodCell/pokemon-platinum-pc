#include "apps/battle_view.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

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
constexpr BoxPlaces kDoublePlayerPlaces{16, 80, 96, 64};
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

namespace {

// A box from its tiles: `numbers` draws the HP numbers and the EXP bar.
formats::Image boxPicture(const formats::g2d::Tiles &tiles, const assets::HpBoxArt &art, const formats::Font &font,
						  const BoxPlaces &place, bool numbers, const HpBoxShown &shown) {
	constexpr std::uint32_t width = 128, height = 64;
	std::vector<std::uint8_t> index(std::size_t{width} * height);
	const auto at = [&](std::int64_t x, std::int64_t y) -> std::uint8_t * {
		return x >= 0 && y >= 0 && x < width && y < height ? &index[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)] : nullptr;
	};
	// Tile k of the box: sprite k / 64, its tiles in rows of 8.
	for (std::size_t k = 0; k < assets::kHpBoxTiles; ++k) {
		const std::uint32_t left = static_cast<std::uint32_t>(k / 64 * 64 + k % 8 * 8), top = static_cast<std::uint32_t>(k % 64 / 8 * 8);
		for (unsigned y = 0; y < 8; ++y) {
			for (unsigned x = 0; x < 8; ++x) {
				*at(left + x, top + y) = tiles.pixel(k, x, y);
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
	const auto bar = [&](std::uint32_t fill, std::uint32_t count, std::uint8_t base, std::uint32_t left, std::uint32_t top) {
		for (std::uint32_t t = 0; t < count; ++t) {
			const std::uint32_t n = fill >= 8 * (t + 1) ? 8 : fill > 8 * t ? fill - 8 * t : 0;
			stripTile(base + n, left + 8 * t, top);
		}
	};
	const std::uint32_t hpFill = barFill(shown.hp, shown.maxHp, kHpWidth);
	bar(hpFill, kHpWidth / 8, hpFill > kHpWidth / 2 ? kHpGreen : hpFill * 5 >= kHpWidth ? kHpYellow : kHpRed, place.hpBarX, kHpBarY);
	if (numbers) {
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

}  // namespace

formats::Image hpBoxPicture(const assets::HpBoxArt &art, const formats::Font &font, std::size_t side, const HpBoxShown &shown) {
	side = std::min<std::size_t>(side, 1);
	return boxPicture(art.boxes[side], art, font, kPlaces[side], side == 0, shown);
}

formats::Image doubleHpBoxPicture(const assets::HpBoxArt &art, const formats::Font &font, std::size_t battler,
								  const HpBoxShown &shown) {
	battler = std::min<std::size_t>(battler, 3);
	return boxPicture(art.doubleBoxes[battler], art, font, battler % 2 == 0 ? kDoublePlayerPlaces : kPlaces[1], false,
					  shown);
}

namespace {

using Color = std::array<std::uint8_t, render::kColorChannels>;

struct Placed {
	const formats::Image *picture;
	std::int64_t left, top;
	Tint tint{};
	std::uint8_t opacity = kMixParts;
	std::array<std::uint32_t, 2> size{kFullPokemonSize, kFullPokemonSize};	// across and down
	std::int64_t foot = 0;  // the picture's row that stays where it is at another size; its middle column stays too
	std::int32_t turn = 0;	// PokemonShown's, about `about` from the top left
	std::array<std::int64_t, 2> about{};
	bool inLayer = false;	 // on the layer of BattleStage::over, not under it
	std::optional<std::array<std::uint8_t, 2>> added{};	 // a double's own light and that under it, instead of `opacity`
	const StageCover *cover = nullptr;
	bool mirrored = false;
	std::uint16_t grey = 0;	 // StageDouble's
	std::span<const std::int8_t> rows{};  // and its
	std::int64_t seen = std::numeric_limits<std::int64_t>::max();  // rows from the top; those under them are not drawn
};

// `from` mixed toward `to`, `amount` of kMixParts, in the DS's five bits a channel.
Color mixed(Color from, Color to, std::uint8_t amount) {
	Color out{};
	for (std::size_t k = 0; k < out.size(); ++k) {
		const int a = from[k] >> 3, b = to[k] >> 3;
		const int five = (a * (kMixParts - amount) + b * amount) / kMixParts;
		out[k] = static_cast<std::uint8_t>(five << 3 | five >> 2);
	}
	return out;
}

// A colour's light as a grey, `parts` of 256 of it, in the DS's five bits a channel.
Color greyed(Color from, std::uint16_t parts) {
	constexpr std::array<int, 3> kLight{76, 151, 29};  // of 256
	const int light = (kLight[0] * (from[0] >> 3) + kLight[1] * (from[1] >> 3) + kLight[2] * (from[2] >> 3)) >> 8;
	const int five = std::min(light * parts >> 8, 31);
	const auto out = static_cast<std::uint8_t>(five << 3 | five >> 2);
	return {out, out, out};
}

// `own` and `under` sixteenths of two colours, added, in the DS's five bits a channel.
Color added(Color top, Color bottom, std::array<std::uint8_t, 2> parts) {
	constexpr int kMost = 31;
	Color out{};
	for (std::size_t k = 0; k < out.size(); ++k) {
		const int five = std::min(((top[k] >> 3) * parts[0] + (bottom[k] >> 3) * parts[1]) / kMixParts, kMost);
		out[k] = static_cast<std::uint8_t>(five << 3 | five >> 2);
	}
	return out;
}

Color colorOf(std::uint16_t c) {
	const auto five = [&](int shift) { return static_cast<std::uint8_t>((c >> shift & 31) << 3 | (c >> shift & 31) >> 2); };
	return {five(0), five(5), five(10)};
}

constexpr std::uint16_t kWhite = 0x7FFF, kBlack = 0;
constexpr std::uint16_t kWholeGrey = 256;  // a grey as bright as its colour

// `below`: what `added` is added to, if not what is there already.
void paste(render::Picture &out, const Placed &p, const render::Picture *below = nullptr) {
	const formats::Image &picture = *p.picture;
	if (picture.rgba.size() != std::size_t{picture.width} * picture.height * render::kRgbaBytes || p.size[0] == 0 || p.size[1] == 0 ||
		p.opacity == 0) {
		return;
	}
	const std::int64_t width = picture.width, height = picture.height;
	// Each dot of the scaled picture shows the picture's dot under it, seen from the foot's middle.
	const std::int64_t full = kFullPokemonSize, wide = p.size[0], high = p.size[1];
	const std::int64_t left = p.left + width / 2 - width / 2 * wide / full, top = p.top + p.foot - p.foot * high / full;
	const Color tint = colorOf(p.tint.color);
	const std::int64_t shownWide = width * wide / full, shownHigh = std::min(height * high / full, p.seen);
	// The scaled picture's dot (x, y) at the screen's (sx, sy).
	const auto show = [&](std::int64_t x, std::int64_t y, std::int64_t sx, std::int64_t sy) {
		sx += std::cmp_less(y, p.rows.size()) ? p.rows[static_cast<std::size_t>(y)] : 0;
		const std::int64_t straight = x * full / wide, fromX = p.mirrored ? width - 1 - straight : straight, fromY = y * full / high;
		const std::uint8_t *from = &picture.rgba[static_cast<std::size_t>(fromY * width + fromX) * render::kRgbaBytes];
		if (from[render::kAlpha] == 0 || sx < 0 || sy < 0 || sx >= assets::kBattleWidth || sy >= assets::kBattleHeight) {
			return;
		}
		std::uint8_t *to = &out.rgba[static_cast<std::size_t>(sy * assets::kBattleWidth + sx) * render::kRgbaBytes];
		Color color{from[0], from[1], from[2]};
		if (p.grey != 0) {
			color = greyed(color, p.grey);
		}
		if (p.tint.amount != 0) {
			color = mixed(color, tint, p.tint.amount);
		}
		if (p.cover != nullptr) {
			const formats::Image &over = *p.cover->picture;
			const std::int64_t column = (sx + p.cover->left) % std::int64_t{over.width};
			const auto x0 = static_cast<std::size_t>(column < 0 ? column + over.width : column);
			const std::uint8_t *dot = &over.rgba[(static_cast<std::size_t>(sy % over.height) * over.width + x0) * render::kRgbaBytes];
			if (dot[render::kAlpha] != 0) {
				color = added({dot[0], dot[1], dot[2]}, color, {p.cover->own, p.cover->under});
			}
		}
		if (p.added) {
			const std::uint8_t *with = below != nullptr ? &below->rgba[static_cast<std::size_t>(to - out.rgba.data())] : to;
			color = added(color, {with[0], with[1], with[2]}, *p.added);
		}
		if (p.opacity < kMixParts) {
			color = mixed({to[0], to[1], to[2]}, color, p.opacity);
		}
		std::ranges::copy(color, to);
		to[render::kAlpha] = render::kOpaque;
	};
	if (p.turn == 0) {
		for (std::int64_t y = 0; y < shownHigh; ++y) {
			for (std::int64_t x = 0; x < shownWide; ++x) {
				show(x, y, left + x, top + y);
			}
		}
		return;
	}
	// A turned one is seen a dot further right and half a dot higher, as the DS draws it.
	constexpr double kTurnedRight = 1, kTurnedDown = -0.5, kTurn = 65536;
	const double angle = p.turn * 2 * std::numbers::pi / kTurn, c = std::cos(angle), s = std::sin(angle);
	const double aboutX = static_cast<double>(p.left + p.about[0]), aboutY = static_cast<double>(p.top + p.about[1]);
	// No dot of it is further from the point than this.
	const auto reach = static_cast<std::int64_t>(std::abs(p.about[0]) + std::abs(p.about[1]) + width + height + shownWide + shownHigh);
	const auto first = [&](double about) { return std::max<std::int64_t>(static_cast<std::int64_t>(about) - reach, 0); };
	const auto last = [&](double about, std::int64_t size) { return std::min(static_cast<std::int64_t>(about) + reach, size); };
	for (std::int64_t sy = first(aboutY); sy < last(aboutY, assets::kBattleHeight); ++sy) {
		for (std::int64_t sx = first(aboutX); sx < last(aboutX, assets::kBattleWidth); ++sx) {
			const double dx = static_cast<double>(sx) + 0.5 - kTurnedRight - aboutX, dy = static_cast<double>(sy) + 0.5 - kTurnedDown - aboutY;
			const auto x = static_cast<std::int64_t>(std::floor(aboutX + dx * c + dy * s)) - left;
			const auto y = static_cast<std::int64_t>(std::floor(aboutY - dx * s + dy * c)) - top;
			if (x >= 0 && y >= 0 && x < shownWide && y < shownHigh) {
				show(x, y, sx, sy);
			}
		}
	}
}

// A clear dot shows black, under the fade's colour.
void fillInstead(render::Picture &out, const BattleStage &stage) {
	const formats::Image &picture = *stage.instead;
	const Color tint = colorOf(stage.backdrop.color);
	const auto round = [](std::int64_t at, std::uint32_t size) {
		const std::int64_t rest = at % std::int64_t{size};
		return static_cast<std::size_t>(rest < 0 ? rest + size : rest);
	};
	for (std::size_t y = 0; y < assets::kBattleHeight; ++y) {
		const std::size_t row = round(static_cast<std::int64_t>(y) + stage.insteadAt[1], picture.height) * picture.width;
		const std::int64_t left = std::int64_t{stage.insteadAt[0]} + stage.insteadBent[y];
		for (std::size_t x = 0; x < assets::kBattleWidth; ++x) {
			const std::uint8_t *p = &picture.rgba[(row + round(static_cast<std::int64_t>(x) + left, picture.width)) * render::kRgbaBytes];
			const Color dot = p[render::kAlpha] != 0 ? Color{p[0], p[1], p[2]} : Color{};
			std::uint8_t *to = &out.rgba[(y * assets::kBattleWidth + x) * render::kRgbaBytes];
			std::ranges::copy(stage.backdrop.amount != 0 ? mixed(dot, tint, stage.backdrop.amount) : dot, to);
			to[render::kAlpha] = render::kOpaque;
		}
	}
}

void wash(render::Picture &out, const StageWater &water) {
	const formats::Image &picture = *water.picture;
	if (picture.width == 0 || picture.rgba.size() != std::size_t{picture.width} * picture.height * render::kRgbaBytes || picture.rgba.empty()) {
		return;
	}
	const auto across = [&picture](std::int64_t x) {
		const std::int64_t rest = x % std::int64_t{picture.width};
		return static_cast<std::size_t>(rest < 0 ? rest + picture.width : rest);
	};
	for (std::size_t y = 0; y < assets::kBattleHeight; ++y) {
		const std::int64_t down = static_cast<std::int64_t>(y) + water.at[1];
		if (down < 0 || down >= std::int64_t{picture.height}) {
			continue;
		}
		const std::size_t row = static_cast<std::size_t>(down) * picture.width;
		for (std::size_t x = 0; x < assets::kBattleWidth; ++x) {
			const std::uint8_t *dot = &picture.rgba[(row + across(static_cast<std::int64_t>(x) + water.at[0])) * render::kRgbaBytes];
			if (dot[render::kAlpha] != 0) {
				std::uint8_t *to = &out.rgba[(y * assets::kBattleWidth + x) * render::kRgbaBytes];
				std::ranges::copy(added({dot[0], dot[1], dot[2]}, {to[0], to[1], to[2]}, {water.own, water.under}), to);
			}
		}
	}
}

void shutSides(render::Picture &out, const BattleStage &stage) {
	const Color dark = mixed(colorOf(kBlack), colorOf(stage.backdrop.color), stage.backdrop.amount);
	const auto side = static_cast<std::size_t>(std::min<std::int32_t>(stage.shut, assets::kBattleWidth / 2));
	for (std::size_t k = 0; k < out.rgba.size(); k += render::kRgbaBytes) {
		const std::size_t x = k / render::kRgbaBytes % assets::kBattleWidth;
		if (x < side || x >= assets::kBattleWidth - side) {
			std::ranges::copy(dark, &out.rgba[k]);
		}
	}
}

// The background, then each picture in order, what the stage draws over them, the HP boxes, then the message box with its
// clear pixels in `messageFill`.
render::Picture compose(const formats::Image &background, std::span<const Placed> pictures, std::span<const Placed> doubles,
						std::span<const Placed> hpBoxes, const render::Picture &box, std::uint16_t messageFill, const BattleStage &stage) {
	render::Picture out{{assets::kBattleWidth, assets::kBattleHeight},
						std::vector<std::uint8_t>(std::size_t{assets::kBattleWidth} * assets::kBattleHeight * render::kRgbaBytes)};
	if (stage.instead && stage.instead->width != 0 && stage.instead->height != 0) {
		fillInstead(out, stage);
	} else if (background.width >= assets::kBattleWidth && background.height == assets::kBattleHeight) {
		const Color white = colorOf(kWhite), backdrop = colorOf(stage.backdrop.color);
		constexpr std::array<std::uint8_t, render::kRgbaBytes> kNoDot{0, 0, 0, render::kOpaque};
		for (std::size_t y = 0; y < assets::kBattleHeight; ++y) {
			const std::int64_t row = static_cast<std::int64_t>(y) - stage.groundDown;
			const bool there = row >= 0 && row < assets::kBattleHeight;
			for (std::size_t x = 0; x < assets::kBattleWidth; ++x) {
				// The screen goes round at its width.
				const std::int64_t from = (static_cast<std::int64_t>(x) - stage.drift - stage.ground) % std::int64_t{background.width};
				const auto column = static_cast<std::size_t>(from < 0 ? from + background.width : from);
				const std::uint8_t *p = there ? &background.rgba[(static_cast<std::size_t>(row) * background.width + column) * render::kRgbaBytes]
											  : kNoDot.data();
				std::uint8_t *to = &out.rgba[(y * assets::kBattleWidth + x) * render::kRgbaBytes];
				std::copy(p, p + render::kRgbaBytes, to);
				if (stage.grey) {
					std::ranges::copy(greyed({p[0], p[1], p[2]}, kWholeGrey), to);
				}
				if (stage.white != 0) {
					std::ranges::copy(mixed({p[0], p[1], p[2]}, white, stage.white), to);
				}
				if (stage.backdrop.amount != 0) {
					std::ranges::copy(mixed({to[0], to[1], to[2]}, backdrop, stage.backdrop.amount), to);
				}
			}
		}
	}
	bool grounded = false;	// what is over the ground and under the Pokémon is there
	const auto ground = [&] {
		grounded = true;
		if (stage.shut > 0) {
			shutSides(out, stage);
		}
		if (stage.water.picture) {
			wash(out, stage.water);
		}
	};
	render::Picture behind;	 // what lies under the doubles behind the Pokémon
	for (const Placed &p : pictures) {
		if (p.inLayer && !grounded) {
			ground();
		}
		if (p.added && behind.rgba.empty()) {
			behind = out;
		}
		paste(out, p, p.added ? &behind : nullptr);
	}
	if (!grounded) {
		ground();
	}
	if (stage.over) {
		render::Picture solid{out.extent, std::vector<std::uint8_t>(out.rgba.size())};
		for (const Placed &p : pictures) {
			if (p.inLayer) {
				paste(solid, p);
			}
		}
		formats::Image layer{out.extent.width, out.extent.height, std::move(solid.rgba)};
		stage.over(layer);
		for (std::size_t k = 0; k < layer.rgba.size(); k += render::kRgbaBytes) {
			if (const int alpha = layer.rgba[k + render::kAlpha]; alpha != 0) {
				for (std::size_t c = k; c < k + render::kAlpha; ++c) {
					out.rgba[c] = static_cast<std::uint8_t>((layer.rgba[c] * alpha + out.rgba[c] * (render::kOpaque - alpha)) / render::kOpaque);
				}
			}
		}
	}
	if (stage.flash != 0) {
		const Color white = colorOf(kWhite);
		for (std::size_t k = 0; k < out.rgba.size(); k += render::kRgbaBytes) {
			std::ranges::copy(mixed({out.rgba[k], out.rgba[k + 1], out.rgba[k + 2]}, white, stage.flash), &out.rgba[k]);
		}
	}
	// Of doubles over each other the DS adds the top one alone to what is under them all.
	const bool several = std::ranges::count_if(doubles, [](const Placed &p) { return p.added.has_value(); }) > 1;
	const render::Picture below = several ? out : render::Picture{};
	for (const Placed &p : doubles) {
		paste(out, p, several ? &below : nullptr);
	}
	for (const Placed &p : hpBoxes) {
		paste(out, p);
	}
	const Tint dim{kBlack, static_cast<std::uint8_t>(kMixParts - std::min(stage.box, kMixParts))};
	if (box.rgba.size() == std::size_t{box.extent.width} * box.extent.height * render::kRgbaBytes && !box.rgba.empty()) {
		formats::Image filled{box.extent.width, box.extent.height, box.rgba};
		const Color fill = colorOf(messageFill);
		for (std::size_t k = 0; k < filled.rgba.size(); k += render::kRgbaBytes) {
			if (filled.rgba[k + render::kAlpha] == 0) {
				std::ranges::copy(fill, &filled.rgba[k]);
				filled.rgba[k + render::kAlpha] = render::kOpaque;
			}
		}
		paste(out, {&filled, kMessageAt[0], kMessageAt[1], dim});
	}
	return out;
}

Placed platform(const formats::Image &p, std::size_t side, const BattleStage &stage = {}) {
	const std::int64_t slide = side == 0 ? stage.slide : -stage.slide;
	Placed out{&p, kPlatformAt[side][0] - std::int64_t{p.width / 2} + slide + stage.ground, kPlatformAt[side][1] - std::int64_t{p.height / 2} + stage.groundDown,
			stage.backdrop.amount != 0 ? stage.backdrop : Tint{kWhite, stage.white}, stage.instead ? std::uint8_t{0} : kMixParts};
	out.grey = stage.grey ? kWholeGrey : std::uint16_t{0};
	return out;
}

// Dots a Pokémon is in the ground, under 0 for the step past its place as it comes out.
std::int64_t sunkOf(const assets::PokemonSprite &s, const PokemonShown &shown) {
	constexpr std::int64_t kStep = 8;  // once it is further out, it is in its place
	const std::int64_t sunk = shown.risen ? std::int64_t{s.picture.height} - s.height - *shown.risen : shown.sunk;
	return sunk <= -kStep ? 0 : sunk;
}

Placed sprite(const assets::PokemonSprite &s, std::array<std::int32_t, 2> at, const PokemonShown &shown = {}, std::int64_t slide = 0) {
	// Its feet are the last row with a dot, so its height above the frame's bottom.
	const std::int64_t foot = shown.aboutMiddle ? std::int64_t{s.picture.height / 2} : std::int64_t{s.picture.height} - s.height;
	const std::int64_t rows = std::int64_t{s.picture.height} - s.height;  // down to its feet
	const std::int64_t sunk = sunkOf(s, shown);
	Placed out{&s.picture, at[0] + slide + shown.right, at[1] + shown.down + sunk + std::int64_t{s.height} - s.rise, shown.tint, kMixParts,
			{shown.size * shown.wide / kFullPokemonSize, shown.size * shown.high / kFullPokemonSize}, foot, shown.turn,
			{std::int64_t{s.picture.width / 2} + shown.turnAbout, std::int64_t{s.picture.height / 2} + shown.turnLower}, true};
	if (sunk != 0) {
		out.seen = rows - sunk;
	}
	return out;
}

// A move's doubles of the Pokémon at their places, its flat pictures, and the one that is covered.
using SpritePlaces = std::span<const std::array<std::int32_t, 2>>;
void placeDoubles(std::vector<Placed> &out, const BattleStage &stage, std::span<const assets::PokemonSprite> sprites, SpritePlaces at, bool behind) {
	for (const StageDouble &d : stage.doubles) {
		if (d.battler < sprites.size() && d.behind == behind) {
			out.push_back(sprite(sprites[d.battler], at[d.battler], {.wide = d.wide, .high = d.high, .tint = d.tint, .aboutMiddle = !d.fromFoot, .right = d.right, .down = d.down}));
			out.back().added = {d.own, d.under};
			out.back().grey = d.grey;
			out.back().rows = d.rows;
			out.back().inLayer = false;
		}
	}
	for (const StageFlat &f : stage.flats) {
		if (f.picture && f.behind == behind) {
			const std::int64_t halfWide = f.picture->width / 2, halfHigh = f.picture->height / 2;
			out.push_back({f.picture.get(), f.at[0] - halfWide, f.at[1] - halfHigh, {}, kMixParts, f.size, halfHigh, f.turn, {halfWide, halfHigh}});
			out.back().mirrored = f.mirrored;
			if (f.own != kMixParts || f.under != 0) {
				out.back().added = {f.own, f.under};
			}
		}
	}
}

std::vector<Placed> doublesOf(const BattleStage &stage, std::span<const assets::PokemonSprite> sprites, SpritePlaces at) {
	std::vector<Placed> out;
	placeDoubles(out, stage, sprites, at, false);
	if (const auto &c = stage.cover; c && c->battler < sprites.size() && !stage.pokemon[c->battler].hidden && c->picture && c->picture->width != 0 &&
									 c->picture->height != 0) {
		out.push_back(sprite(sprites[c->battler], at[c->battler], stage.pokemon[c->battler]));
		out.back().cover = &*c;
	}
	return out;
}

// Its shadow, from the sprite's place without its height and rise.
constexpr std::int64_t kShadowLeft = (assets::kSpriteSize - assets::kShadowWidth) / 2, kShadowTop = 67;
constexpr std::int32_t kDoubleShadowLower = 1;  // in a double battle
Placed shadow(const assets::PokemonSprite &s, std::array<std::int32_t, 2> at, const PokemonShown &shown = {}, std::int64_t slide = 0) {
	return {&s.shadow, at[0] + slide + shown.right + kShadowLeft + s.shadowShift, at[1] + kShadowTop, shown.tint, kMixParts,
			{shown.size, shown.size}, assets::kShadowHeight / 2, 0, {}, true};
}

void placePictures(std::vector<Placed> &placed, const BattleStage &stage) {
	for (const StagePicture &p : stage.pictures) {
		placed.push_back({&p.picture, p.left, p.top, p.tint, p.opacity});
	}
}

}  // namespace

std::array<std::array<std::int32_t, 2>, 4> flatMiddles(bool doubles) {
	constexpr std::array<std::array<std::int32_t, 2>, 2> kSingle{{{64, 112}, {192, 48}}};
	std::array<std::array<std::int32_t, 2>, 4> out{};
	for (std::size_t b = 0; b < out.size(); ++b) {
		// In a double battle as far from the sprite's place as in a single one, which is not measured.
		const auto &own = kSingle[b % 2], &at = kSpriteAt[b % 2];
		out[b] = doubles ? std::array{kDoubleSpriteAt[b][0] + own[0] - at[0], kDoubleSpriteAt[b][1] + own[1] - at[1]} : own;
	}
	return out;
}

render::Picture battlePicture(const BattleArt &art) {
	const BattleStage &stage = art.stage;
	std::vector<Placed> placed;
	for (const std::size_t side : {1u, 0u}) {
		placed.push_back(platform(art.platforms[side], side, stage));
	}
	placeDoubles(placed, stage, art.sprites, kSpriteAt, true);
	for (const std::size_t side : {1u, 0u}) {
		if (stage.pokemon[side].hidden) {
			continue;
		}
		const std::int64_t slide = side == 1 ? -stage.slide : 0;  // the player's comes out of its ball
		if (!stage.noShadows && sunkOf(art.sprites[side], stage.pokemon[side]) == 0) {
			placed.push_back(shadow(art.sprites[side], kSpriteAt[side], stage.pokemon[side], slide));
		}
		placed.push_back(sprite(art.sprites[side], kSpriteAt[side], stage.pokemon[side], slide));
	}
	placePictures(placed, stage);
	std::vector<Placed> hpBoxes;
	for (const std::size_t side : {0u, 1u}) {
		if (const auto off = stage.hpBoxes[side]) {
			hpBoxes.push_back({&art.hpBoxes[side], kHpBoxAt[side][0] + (side == 0 ? *off : -*off), kHpBoxAt[side][1]});
		}
	}
	return compose(art.background, placed, doublesOf(stage, art.sprites, kSpriteAt), hpBoxes, art.message, art.messageFill, stage);
}

render::Picture doubleBattlePicture(const DoubleArt &art) {
	const BattleStage &stage = art.stage;
	std::vector<Placed> placed;
	for (const std::size_t side : {1u, 0u}) {
		placed.push_back(platform(art.platforms[side], side, stage));
	}
	placeDoubles(placed, stage, art.sprites, kDoubleSpriteAt, true);
	constexpr std::array<std::size_t, 4> kOrder{3, 1, 0, 2};
	for (const std::size_t b : kOrder) {
		if (!stage.pokemon[b].hidden && !stage.noShadows && sunkOf(art.sprites[b], stage.pokemon[b]) == 0) {
			placed.push_back(shadow(art.sprites[b], {kDoubleSpriteAt[b][0], kDoubleSpriteAt[b][1] + kDoubleShadowLower}, stage.pokemon[b]));
		}
	}
	for (const std::size_t b : kOrder) {
		if (!stage.pokemon[b].hidden) {
			placed.push_back(sprite(art.sprites[b], kDoubleSpriteAt[b], stage.pokemon[b]));
		}
	}
	placePictures(placed, stage);
	std::vector<Placed> hpBoxes;
	for (const std::size_t b : kOrder) {
		if (const auto off = stage.hpBoxes[b]) {
			hpBoxes.push_back({&art.hpBoxes[b], kDoubleHpBoxAt[b][0] + (b % 2 == 0 ? *off : -*off), kDoubleHpBoxAt[b][1]});
		}
	}
	return compose(art.background, placed, doublesOf(stage, art.sprites, kDoubleSpriteAt), hpBoxes, art.message, art.messageFill, stage);
}

}  // namespace pt::apps
