#include "audio/recording.h"

#include <algorithm>
#include <cmath>

#include "audio/player.h"

namespace pt::audio {

Recording::Recording(std::span<const std::uint8_t> codes, std::uint16_t rate, std::int8_t pan)
	: step_(double{kRecordingRate} / kSampleRate * rate / kPlainRate), pan_(pan) {
	constexpr int kMiddle = 8, kLoudness = 16 * 256;  // a code's sample is (code - 8) x 16, of signed 8 bits
	samples_.reserve(2 * codes.size());
	for (const std::uint8_t b : codes) {
		for (const int code : {b & 0xF, b >> 4}) {
			samples_.push_back(static_cast<std::int16_t>((code - kMiddle) * kLoudness));
		}
	}
}

void Recording::add(std::span<std::int32_t> stereo) {
	constexpr int kCentre = 64, kRight = 127;
	const int pan = mono_ ? kCentre : std::clamp(kCentre + pan_, 0, kRight);
	const double left = std::sqrt((kRight - pan) / double{kRight}), right = std::sqrt(pan / double{kRight});
	for (std::size_t i = 0; i + 1 < stereo.size() && !finished(); i += 2, place_ += step_) {
		const double sample = samples_[static_cast<std::size_t>(place_)];
		stereo[i] += static_cast<std::int32_t>(sample * left);
		stereo[i + 1] += static_cast<std::int32_t>(sample * right);
	}
}

}  // namespace pt::audio
