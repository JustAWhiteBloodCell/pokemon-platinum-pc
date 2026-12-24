#pragma once

#include <cstdint>
#include <span>
#include <vector>

// Plays Chatot's recorded cry, save section 22's (docs/re/sound.md, Chatot's recorded cry).
namespace pt::audio {

inline constexpr std::uint32_t kRecordingRate = 2000;  // samples a second at kPlainRate
inline constexpr std::uint16_t kPlainRate = 0x8000;    // the rate factor that leaves the pitch as recorded

class Recording {
public:
	// `codes`: 4 bits a sample, the low half of each byte first. `rate` over kPlainRate raises the pitch; `pan` is -64
	// (left) to 63, `mono` as Player::setMono's.
	Recording(std::span<const std::uint8_t> codes, std::uint16_t rate, std::int8_t pan);
	void setMono(bool mono) { mono_ = mono; }
	// Adds its next samples to `stereo` (left, right, left, ...) at kSampleRate.
	void add(std::span<std::int32_t> stereo);
	[[nodiscard]] bool finished() const { return place_ >= static_cast<double>(samples_.size()); }

private:
	std::vector<std::int16_t> samples_;
	double place_ = 0, step_ = 0;
	std::int8_t pan_ = 0;
	bool mono_ = false;
};

}  // namespace pt::audio
