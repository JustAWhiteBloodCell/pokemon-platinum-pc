#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "rom/rom.h"

// data/arealight.narc: the field's lights through the day (docs/re/field-light.md). A member is text: rows of numbers,
// each number with a comma after it.
namespace pt::formats {

using LightColor = std::array<std::uint8_t, 3>;  // red, green, blue, 0 to 31

struct AreaLight {
	struct Lamp {
		LightColor color{};
		std::array<std::int16_t, 3> direction{};  // where it shines to, in 4096ths
	};
	std::uint32_t until = 0;  // the row holds before this time of day, in steps of 2 seconds
	std::array<std::optional<Lamp>, 4> lamps;
	LightColor diffuse{}, ambient{}, specular{}, emission{};  // every lit shape's, in place of its material's
};

inline constexpr std::uint32_t kLightDay = 24 * 60 * 60 / 2;  // the last row's time

// Its rows in the order of their times, the last one's kLightDay.
rom::Result<std::vector<AreaLight>> readAreaLights(rom::Bytes file);

// The row at `time`, in steps of 2 seconds: the first that ends after it. The last for a time past the day.
[[nodiscard]] std::size_t areaLightAt(const std::vector<AreaLight> &rows, std::uint32_t time);

}  // namespace pt::formats
