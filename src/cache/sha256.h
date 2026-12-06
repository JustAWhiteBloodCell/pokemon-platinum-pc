#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace pt::cache {

using Digest = std::array<std::uint8_t, 32>;

// SHA-256 (FIPS 180-4), for cache keys and for checking entries. Not for anything secret.
[[nodiscard]] Digest sha256(std::span<const std::uint8_t> data);
[[nodiscard]] std::string hex(const Digest &digest);

}  // namespace pt::cache
