#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "cache/store.h"
#include "formats/model_texture.h"

// A texture of a set, with its palette, as RGBA the renderer can take (docs/re/textures.md).
namespace pt::convert {

using rom::Error;
using rom::Result;

inline constexpr cache::Converter kTextureConverter{"texture-rgba", 1};

// The texture in its palette's colors. Mirrored repeat, which the renderer does not have, is drawn out: the image is
// twice as wide (or high), its second half the first one mirrored, so plain repeat gives the same picture.
[[nodiscard]] Result<formats::Image> toImage(const formats::TextureSet &set, std::string_view texture, std::string_view palette,
											 bool mirrorS, bool mirrorT);

// The same of a texture from another set, in `palette`'s colors (null: a format without one).
[[nodiscard]] Result<formats::Image> toImage(const formats::Texture &texture, const formats::Palette *palette, bool mirrorS,
											 bool mirrorT);

[[nodiscard]] std::vector<std::uint8_t> save(const formats::Image &image);
[[nodiscard]] Result<formats::Image> loadImage(std::span<const std::uint8_t> bytes);

}  // namespace pt::convert
