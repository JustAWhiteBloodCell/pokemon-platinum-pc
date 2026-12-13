#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// The game's linear congruential generator (docs/re/rng.md, G1). The field and the battle each keep one, with the
// same formula (docs/re/battle.md, "The battle's generator").
namespace pt::sim {

struct Lcg {
	std::uint32_t state = 0;

	// One draw: advance, then the new state's high 16 bits (the value every caller seen receives).
	std::uint16_t next() {
		state = state * 0x41C64E6Du + 0x6073u;
		return static_cast<std::uint16_t>(state >> 16);
	}
	bool operator==(const Lcg &) const = default;
};

// The game's Mersenne twister (docs/re/rng.md, G2): MT19937, seeded with one word. New Game draws from it.
// Its 624 words are too large for every state that does not draw from it, so it is not part of the field's state;
// play keeps one for the Day Care's egg (words() and at() to save it, the second constructor to restore it).
class Twister {
public:
	static constexpr std::size_t kWords = 624;
	Twister(const std::array<std::uint32_t, kWords> &words, std::size_t at)
		: words_(words), at_(at < kWords ? at : kWords) {}
	[[nodiscard]] const std::array<std::uint32_t, kWords> &words() const { return words_; }
	[[nodiscard]] std::size_t at() const { return at_; }
	bool operator==(const Twister &) const = default;
	explicit Twister(std::uint32_t seed) {
		words_[0] = seed;
		for (std::size_t i = 1; i < words_.size(); ++i) {
			words_[i] = 1812433253u * (words_[i - 1] ^ (words_[i - 1] >> 30)) + static_cast<std::uint32_t>(i);
		}
	}
	std::uint32_t next() {
		if (at_ == words_.size()) {
			twist();
		}
		std::uint32_t y = words_[at_++];
		y ^= y >> 11;
		y ^= (y << 7) & 0x9D2C5680u;
		y ^= (y << 15) & 0xEFC60000u;
		y ^= y >> 18;
		return y;
	}

private:
	void twist() {
		for (std::size_t i = 0; i < words_.size(); ++i) {
			const std::uint32_t y = (words_[i] & 0x80000000u) | (words_[(i + 1) % words_.size()] & 0x7FFFFFFFu);
			words_[i] = words_[(i + 397) % words_.size()] ^ (y >> 1) ^ ((y & 1u) != 0 ? 0x9908B0DFu : 0u);
		}
		at_ = 0;
	}
	std::array<std::uint32_t, kWords> words_{};
	std::size_t at_ = kWords;
};

}  // namespace pt::sim
