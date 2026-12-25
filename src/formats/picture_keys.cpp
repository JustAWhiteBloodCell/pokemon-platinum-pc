#include "formats/picture_keys.h"

#include <format>
#include <limits>
#include <string>
#include <utility>

namespace pt::formats {
namespace {

constexpr std::size_t kCountBytes = 4, kFrameBytes = 2, kKeyBytes = 4;  // a key: its frame, its texture, its palette

std::unexpected<rom::Error> fail(std::string message) {
	return std::unexpected(rom::Error{"picture keys: " + std::move(message)});
}

}  // namespace

rom::Result<PictureKeys> PictureKeys::readFile(rom::Bytes file) {
	if (file.size() < kCountBytes) {
		return fail("no count");
	}
	const std::size_t count = rom::le32(file, 0);
	if (count == 0 || count != (file.size() - kCountBytes) / kKeyBytes || file.size() % kKeyBytes != 0) {
		return fail(std::format("{} keys in {} bytes", count, file.size()));
	}
	const std::size_t textures = kCountBytes + kFrameBytes * count, palettes = textures + count;
	PictureKeys out;
	for (std::size_t i = 0; i < count; ++i) {
		const Key key{rom::le16(file, kCountBytes + kFrameBytes * i), file[textures + i], file[palettes + i]};
		const bool follows = out.keys_.empty() ? key.frame == 0 : key.frame > out.keys_.back().frame;
		if (!follows || key.frame == std::numeric_limits<std::uint16_t>::max()) {
			return fail(std::format("key {} at frame {}", i, key.frame));
		}
		out.keys_.push_back(key);
	}
	return out;
}

const PictureKeys::Key &PictureKeys::at(std::uint32_t frame) const {
	std::size_t k = keys_.size() - 1;
	while (k > 0 && keys_[k].frame > frame) {
		--k;
	}
	return keys_[k];
}

}  // namespace pt::formats
