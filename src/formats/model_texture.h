#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "formats/model_container.h"

// Texture sets: the TEX0 block of a BTX0 file or of a model (docs/re/textures.md). Holds views into the file's bytes,
// which the caller keeps alive.
namespace pt::formats {

enum class TextureFormat : std::uint8_t {
	A3I5 = 1,      // 32 colors, alpha in eighths
	Colors4 = 2,   // 2 bits a texel
	Colors16 = 3,  // 4 bits
	Colors256 = 4, // 8 bits
	Compressed = 5,
	A5I3 = 6,      // 8 colors, alpha 0-31
	Direct = 7,
};

struct Texture {
	std::string name;
	TextureFormat format = TextureFormat::Colors16;
	std::uint32_t width = 0, height = 0;
	bool color0Transparent = false;
	Bytes texels;  // exactly width x height texels
};

struct Palette {
	std::string name;
	bool fourColor = false;  // made for four-color textures
	Bytes colors;            // from its start to the end of the palette data: as long as a texture needs
};

// RGBA, 8 bits a channel, the first row the top one.
struct Image {
	std::uint32_t width = 0, height = 0;
	std::vector<std::uint8_t> rgba;
};

class TextureSet {
public:
	// A TEX0 block, as findBlock gives it.
	[[nodiscard]] static Result<TextureSet> read(Bytes block);
	// The TEX0 block of a BTX0 file, or of a BMD0 file that carries one.
	[[nodiscard]] static Result<TextureSet> readFile(Bytes file);

	const std::vector<Texture> &textures() const { return textures_; }
	const std::vector<Palette> &palettes() const { return palettes_; }
	const Texture *texture(std::string_view name) const;
	const Palette *palette(std::string_view name) const;

private:
	std::vector<Texture> textures_;
	std::vector<Palette> palettes_;
};

// The texture's colors. Formats with a palette need one, long enough; compressed and direct textures are refused: no
// file of this ROM has them (textures.md).
[[nodiscard]] Result<Image> decode(const Texture &texture, const Palette *palette);

// A 15-bit DS color as RGBA, opaque.
std::array<std::uint8_t, 4> color(std::uint16_t value);

}  // namespace pt::formats
