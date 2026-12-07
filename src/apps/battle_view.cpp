#include "apps/battle_view.h"

#include <algorithm>

namespace pt::apps {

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
