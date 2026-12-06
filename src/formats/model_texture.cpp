#include "formats/model_texture.h"

#include "rom/bytes.h"

namespace pt::formats {

namespace {

constexpr std::uint32_t bitsOf(TextureFormat format) {
	switch (format) {
	case TextureFormat::Colors4: return 2;
	case TextureFormat::Colors16: return 4;
	case TextureFormat::Compressed: return 2;
	case TextureFormat::Direct: return 16;
	default: return 8;
	}
}

std::uint8_t expand5(std::uint32_t value) { return static_cast<std::uint8_t>(value << 3 | value >> 2); }

}  // namespace

std::array<std::uint8_t, 4> color(std::uint16_t value) {
	return {expand5(value & 31u), expand5(value >> 5 & 31u), expand5(value >> 10 & 31u), 255};
}

Result<TextureSet> TextureSet::readFile(Bytes file) {
	const bool model = file.size() >= 4 && file[0] == 'B' && file[1] == 'M' && file[2] == 'D' && file[3] == '0';
	auto blocks = model ? readBlocks(file, "BMD0", 2) : readBlocks(file, "BTX0", 1);
	if (!blocks) {
		return std::unexpected(blocks.error());
	}
	const NitroBlock *block = findBlock(*blocks, "TEX0");
	if (block == nullptr) {
		return std::unexpected(Error{"the file has no texture set (TEX0)"});
	}
	return read(block->data);
}

Result<TextureSet> TextureSet::read(Bytes block) {
	const Reader r(block);
	auto head = r.span(0, 60);
	if (!head) {
		return std::unexpected(within("TEX0 header", head.error()));
	}
	const std::size_t texelsSize = std::size_t{rom::le16(*head, 12)} * 8, dictionary = rom::le16(*head, 14);
	const std::size_t texels = rom::le32(*head, 20);
	const std::size_t compressedSize = std::size_t{rom::le16(*head, 28)} * 8, compressed = rom::le32(*head, 36);
	const std::size_t paletteSize = std::size_t{rom::le32(*head, 48) & 0xFFFF} * 8, paletteDictionary = rom::le32(*head, 52);
	const std::size_t palettes = rom::le32(*head, 56);
	auto texelData = r.span(texels, texelsSize);
	auto compressedData = r.span(compressed, compressedSize);
	auto paletteData = r.span(palettes, paletteSize);
	if (!texelData || !compressedData || !paletteData) {
		return std::unexpected(Error{"TEX0: texel or palette data past the end of the block"});
	}
	auto textures = readDictionary(r, dictionary, 8);
	if (!textures) {
		return std::unexpected(within("TEX0 textures", textures.error()));
	}
	auto named = readDictionary(r, paletteDictionary, 4);
	if (!named) {
		return std::unexpected(within("TEX0 palettes", named.error()));
	}
	TextureSet set;
	for (const Named &entry : *textures) {
		const std::uint32_t p = rom::le32(entry.entry, 0);
		Texture texture;
		texture.name = entry.name;
		texture.format = static_cast<TextureFormat>(p >> 26 & 7);
		texture.width = 8u << (p >> 20 & 7);
		texture.height = 8u << (p >> 23 & 7);
		texture.color0Transparent = (p >> 29 & 1) != 0;
		if (p >> 26 == 0) {
			return std::unexpected(Error{"texture " + entry.name + " has no format"});
		}
		const Bytes from = texture.format == TextureFormat::Compressed ? *compressedData : *texelData;
		const std::size_t count = std::size_t{texture.width} * texture.height * bitsOf(texture.format) / 8;
		if (!rom::fits(from, std::size_t{p & 0xFFFF} * 8, count)) {
			return std::unexpected(Error{"texture " + entry.name + ": texels past the end of the data"});
		}
		texture.texels = from.subspan(std::size_t{p & 0xFFFF} * 8, count);
		set.textures_.push_back(std::move(texture));
	}
	for (const Named &entry : *named) {
		const std::size_t offset = std::size_t{rom::le16(entry.entry, 0)} * 8;
		if (offset >= paletteData->size()) {
			return std::unexpected(Error{"palette " + entry.name + " starts past the end of the palette data"});
		}
		set.palettes_.push_back({entry.name, rom::le16(entry.entry, 2) == 1, paletteData->subspan(offset)});
	}
	return set;
}

const Texture *TextureSet::texture(std::string_view name) const {
	for (const Texture &texture : textures_) {
		if (texture.name == name) {
			return &texture;
		}
	}
	return nullptr;
}

const Palette *TextureSet::palette(std::string_view name) const {
	for (const Palette &palette : palettes_) {
		if (palette.name == name) {
			return &palette;
		}
	}
	return nullptr;
}

Result<Image> decode(const Texture &texture, const Palette *palette) {
	if (texture.format == TextureFormat::Compressed || texture.format == TextureFormat::Direct) {
		return std::unexpected(Error{"texture " + texture.name + ": compressed (format 5) and direct (format 7) textures are not "
									"supported; no file of this ROM uses them"});
	}
	std::uint32_t colors = 0;
	switch (texture.format) {
	case TextureFormat::A3I5: colors = 32; break;
	case TextureFormat::Colors4: colors = 4; break;
	case TextureFormat::Colors16: colors = 16; break;
	case TextureFormat::Colors256: colors = 256; break;
	case TextureFormat::A5I3: colors = 8; break;
	default: break;
	}
	if (palette == nullptr) {
		return std::unexpected(Error{"texture " + texture.name + " needs a palette"});
	}
	Image image{texture.width, texture.height, {}};
	image.rgba.resize(std::size_t{texture.width} * texture.height * 4);
	const std::uint32_t bits = bitsOf(texture.format);
	for (std::size_t i = 0; i < std::size_t{texture.width} * texture.height; ++i) {
		const std::uint32_t byte = texture.texels[i * bits / 8];
		const std::uint32_t value = byte >> (i * bits % 8) & ((1u << bits) - 1);
		std::uint32_t index = value, alpha = 31;
		if (texture.format == TextureFormat::A3I5) {
			index = value & 31;
			alpha = (value >> 5) * 4 + (value >> 5) / 2;
		} else if (texture.format == TextureFormat::A5I3) {
			index = value & 7;
			alpha = value >> 3;
		} else if (index == 0 && texture.color0Transparent) {
			alpha = 0;
		}
		if (index >= colors || !rom::fits(palette->colors, std::size_t{index} * 2, 2)) {
			return std::unexpected(Error{"texture " + texture.name + ": palette " + palette->name + " is too short"});
		}
		auto rgba = color(rom::le16(palette->colors, std::size_t{index} * 2));
		rgba[3] = expand5(alpha);
		std::copy(rgba.begin(), rgba.end(), image.rgba.begin() + static_cast<std::ptrdiff_t>(i * 4));
	}
	return image;
}

}  // namespace pt::formats
