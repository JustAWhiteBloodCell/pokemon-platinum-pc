// Numbers as little-endian bytes, for the battle state's file form.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace pt::sim::battle {

inline void put(std::vector<std::uint8_t> &out, std::uint64_t v, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
	}
}

// The caller has checked that `in` holds them.
inline std::uint64_t get(std::span<const std::uint8_t> in, std::size_t &at, int bytes) {
	std::uint64_t v = 0;
	for (int i = 0; i < bytes; ++i) {
		v |= std::uint64_t{in[at++]} << (8 * i);
	}
	return v;
}

}  // namespace pt::sim::battle
