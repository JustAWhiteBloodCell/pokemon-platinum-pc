#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

// Little-endian reads from ROM data, which is hostile input: callers check `fits` before every read.
namespace pt::rom {

using Bytes = std::span<const std::uint8_t>;

// Whether `count` bytes at `offset` lie inside `data`, without overflow for any offset or count.
inline bool fits(Bytes data, std::size_t offset, std::size_t count) {
	return offset <= data.size() && count <= data.size() - offset;
}

inline std::uint16_t le16(Bytes data, std::size_t offset) {
	return static_cast<std::uint16_t>(data[offset] | data[offset + 1] << 8);
}

inline std::uint32_t le32(Bytes data, std::size_t offset) {
	return static_cast<std::uint32_t>(data[offset]) | static_cast<std::uint32_t>(data[offset + 1]) << 8 |
	       static_cast<std::uint32_t>(data[offset + 2]) << 16 | static_cast<std::uint32_t>(data[offset + 3]) << 24;
}

// CRC-16 with the reflected polynomial 0xA001 and initial value 0xFFFF, as the header uses (docs/re/rom.md).
inline std::uint16_t crc16(Bytes data) {
	std::uint32_t crc = 0xFFFF;
	for (std::uint8_t byte : data) {
		crc ^= byte;
		for (int bit = 0; bit < 8; ++bit)
			crc = (crc & 1) != 0 ? (crc >> 1) ^ 0xA001 : crc >> 1;
	}
	return static_cast<std::uint16_t>(crc);
}

}  // namespace pt::rom
