#include "apps/battle_view.h"

#include <algorithm>

namespace pt::apps {

render::Picture battlePicture(const BattleArt &art) {
	render::Picture out{{assets::kBattleWidth, assets::kBattleHeight},
						std::vector<std::uint8_t>(std::size_t{assets::kBattleWidth} * assets::kBattleHeight * 4)};
	if (art.background.width == assets::kBattleWidth && art.background.height == assets::kBattleHeight) {
		std::ranges::copy(art.background.rgba, out.rgba.begin());
	}
	for (const std::size_t side : {1u, 0u}) {
		const assets::PokemonSprite &s = art.sprites[side];
		const std::int64_t left = kSpriteAt[side][0], top = kSpriteAt[side][1] + std::int64_t{s.height} - s.rise;
		for (std::uint32_t y = 0; y < s.picture.height; ++y) {
			for (std::uint32_t x = 0; x < s.picture.width; ++x) {
				const std::uint8_t *p = &s.picture.rgba[(std::size_t{y} * s.picture.width + x) * 4];
				const std::int64_t sx = left + x, sy = top + y;
				if (p[3] == 0 || sx < 0 || sy < 0 || sx >= assets::kBattleWidth || sy >= assets::kBattleHeight) {
					continue;
				}
				std::copy(p, p + 4, out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(sy) * assets::kBattleWidth + static_cast<std::size_t>(sx)) * 4));
			}
		}
	}
	return out;
}

}  // namespace pt::apps
