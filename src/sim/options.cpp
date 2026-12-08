#include "sim/options.h"

#include <algorithm>

namespace pt::sim::options {

namespace {

struct Field {
	std::uint8_t shift, bits;
};
// By row: text speed, sound, scene, style, buttons, frame.
constexpr std::array<Field, kSettings> kFields{{{0, 4}, {4, 2}, {7, 1}, {6, 1}, {8, 2}, {10, 5}}};
constexpr std::uint16_t kSpare = 0x8000;

}  // namespace

Options fromWord(std::uint16_t word) {
	Options o;
	for (std::size_t i = 0; i < kSettings; ++i) {
		const auto v = static_cast<std::uint8_t>(unsigned{word} >> kFields[i].shift & ((1u << kFields[i].bits) - 1));
		o.values[i] = std::min<std::uint8_t>(v, static_cast<std::uint8_t>(kChoices[i] - 1));
	}
	return o;
}

std::uint16_t toWord(const Options &o, std::uint16_t word) {
	auto out = static_cast<std::uint16_t>(word & kSpare);
	for (std::size_t i = 0; i < kSettings; ++i) {
		const unsigned mask = (1u << kFields[i].bits) - 1;
		out = static_cast<std::uint16_t>(out | (o.values[i] & mask) << kFields[i].shift);
	}
	return out;
}

std::uint8_t letterFrames(std::uint8_t textSpeed) { return textSpeed == 0 ? 8 : textSpeed == 1 ? 4 : 1; }

}  // namespace pt::sim::options
