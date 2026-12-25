#pragma once

#include <cstdint>
#include <vector>

#include "rom/rom.h"

// The pictures a flat model wears one after another (docs/re/encounters.md, The Poké Radar, Its pictures): a member of
// fldeff.narc with no tag, used with a texture set by the place of each texture and palette in it.
namespace pt::formats {

class PictureKeys {
public:
	struct Key {
		std::uint16_t frame = 0;                // from this frame on
		std::uint8_t texture = 0, palette = 0;  // places in the texture set
		bool operator==(const Key &) const = default;
	};
	// Refused: no keys, a size other than the keys', a first frame other than 0, frames that do not rise.
	[[nodiscard]] static rom::Result<PictureKeys> readFile(rom::Bytes file);
	const std::vector<Key> &keys() const { return keys_; }
	// To the last key's frame, which counts.
	std::uint16_t frames() const { return static_cast<std::uint16_t>(keys_.back().frame + 1); }
	// The key worn on `frame`; the last one past the end.
	const Key &at(std::uint32_t frame) const;

private:
	std::vector<Key> keys_;
};

}  // namespace pt::formats
