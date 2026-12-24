#include "convert/texture.h"

#include <cstring>
#include <string>

namespace pt::convert {

namespace {

constexpr std::uint32_t kImageMagic = 0x58475250;  // "PRGX"
constexpr std::uint32_t kLargest = 2048;

formats::Image mirrored(const formats::Image &in, bool s, bool t) {
	formats::Image out{in.width * (s ? 2 : 1), in.height * (t ? 2 : 1), {}};
	out.rgba.resize(std::size_t{out.width} * out.height * 4);
	for (std::uint32_t y = 0; y < out.height; ++y) {
		const std::uint32_t sy = y < in.height ? y : 2 * in.height - 1 - y;
		for (std::uint32_t x = 0; x < out.width; ++x) {
			const std::uint32_t sx = x < in.width ? x : 2 * in.width - 1 - x;
			std::memcpy(&out.rgba[(std::size_t{y} * out.width + x) * 4], &in.rgba[(std::size_t{sy} * in.width + sx) * 4], 4);
		}
	}
	return out;
}

}  // namespace

Result<formats::Image> toImage(const formats::TextureSet &set, std::string_view texture, std::string_view palette, bool mirrorS,
							   bool mirrorT) {
	const formats::Texture *t = set.texture(texture);
	if (t == nullptr) {
		return std::unexpected(Error{"no texture " + std::string(texture) + " in the set"});
	}
	const formats::Palette *p = set.palette(palette);
	if (p == nullptr && !palette.empty()) {
		return std::unexpected(Error{"no palette " + std::string(palette) + " in the set"});
	}
	return toImage(*t, p, mirrorS, mirrorT);
}

Result<formats::Image> toImage(const formats::Texture &texture, const formats::Palette *palette, bool mirrorS, bool mirrorT) {
	auto image = formats::decode(texture, palette);
	if (!image) {
		return std::unexpected(image.error());
	}
	return mirrorS || mirrorT ? mirrored(*image, mirrorS, mirrorT) : std::move(*image);
}

std::vector<std::uint8_t> save(const formats::Image &image) {
	std::vector<std::uint8_t> out(12);
	std::memcpy(out.data(), &kImageMagic, 4);
	std::memcpy(out.data() + 4, &image.width, 4);
	std::memcpy(out.data() + 8, &image.height, 4);
	out.insert(out.end(), image.rgba.begin(), image.rgba.end());
	return out;
}

Result<formats::Image> loadImage(std::span<const std::uint8_t> bytes) {
	std::uint32_t magic = 0;
	formats::Image image;
	if (bytes.size() < 12) {
		return std::unexpected(Error{"a converted image too short for its header"});
	}
	std::memcpy(&magic, bytes.data(), 4);
	std::memcpy(&image.width, bytes.data() + 4, 4);
	std::memcpy(&image.height, bytes.data() + 8, 4);
	if (magic != kImageMagic || image.width == 0 || image.height == 0 || image.width > kLargest || image.height > kLargest ||
		bytes.size() - 12 != std::size_t{image.width} * image.height * 4) {
		return std::unexpected(Error{"not a converted image, or one of the wrong size"});
	}
	image.rgba.assign(bytes.begin() + 12, bytes.end());
	return image;
}

}  // namespace pt::convert
