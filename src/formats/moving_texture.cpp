#include "formats/moving_texture.h"

#include <algorithm>
#include <cstring>

namespace pt::formats {

namespace {

constexpr std::size_t kCount = 4, kName = 16, kSteps = 18, kRow = kName + 2 * kSteps;
constexpr std::uint8_t kEnd = 0xFF;
constexpr int kPass = 2;  // frames; a time t is t + 1 passes (tools/harness/moving_textures.py)

}  // namespace

std::uint8_t MovingTexture::pictureAt(std::uint64_t frame) const {
	std::uint64_t round = 0;
	for (const Step &s : steps) {
		round += s.frames;
	}
	if (round == 0) {
		return 0;
	}
	std::uint64_t at = frame % round;
	for (const Step &s : steps) {
		if (at < s.frames) {
			return s.picture;
		}
		at -= s.frames;
	}
	return steps.back().picture;
}

rom::Result<std::vector<MovingTexture>> readMovingTextures(std::span<const std::uint8_t> file) {
	const auto refused = [](const std::string &why) { return std::unexpected(rom::Error{"moving textures: " + why}); };
	if (file.size() < kCount) {
		return refused("no count");
	}
	std::uint32_t count = 0;
	std::memcpy(&count, file.data(), kCount);
	if ((file.size() - kCount) % kRow != 0 || (file.size() - kCount) / kRow != count) {
		return refused("the rows do not fill the file");
	}
	std::vector<MovingTexture> out;
	for (std::size_t k = 0; k < count; ++k) {
		const auto row = file.subspan(kCount + k * kRow, kRow);
		const auto name = row.first(kName);
		MovingTexture texture{{name.begin(), std::ranges::find(name, std::uint8_t{0})}, {}};
		for (std::size_t s = 0; s < kSteps; ++s) {
			const std::uint8_t picture = row[kName + 2 * s], time = row[kName + 2 * s + 1];
			if (picture == kEnd) {
				break;
			}
			if (time == 0) {
				return refused("row " + std::to_string(k) + " shows a picture for no time");
			}
			texture.steps.push_back({picture, static_cast<std::uint16_t>((time + 1) * kPass)});
		}
		if (texture.name.empty() || texture.steps.empty()) {
			return refused("row " + std::to_string(k) + " has no name or no picture");
		}
		out.push_back(std::move(texture));
	}
	return out;
}

}  // namespace pt::formats
