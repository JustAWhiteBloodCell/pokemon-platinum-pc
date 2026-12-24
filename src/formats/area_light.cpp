#include "formats/area_light.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <span>
#include <string_view>

namespace pt::formats {

namespace {

using rom::Error;
using rom::Result;

// A row's numbers: its time; each light's mark, color and direction; four colors.
constexpr std::size_t kLampNumbers = 7, kLamps = 4, kColors = 4, kChannels = 3;
constexpr std::size_t kColorsAt = 1 + kLamps * kLampNumbers, kRowNumbers = kColorsAt + kColors * kChannels;
constexpr std::int32_t kFullColor = 31, kOne = 4096;

Result<std::vector<std::int32_t>> numbers(rom::Bytes file) {
	// The text ends at its mark.
	const std::string_view all(reinterpret_cast<const char *>(file.data()), file.size());
	const std::string_view text = all.substr(0, all.find("EOF"));
	constexpr std::string_view kBetween = " ,\r\n\t";
	std::vector<std::int32_t> out;
	for (std::size_t at = text.find_first_not_of(kBetween); at != std::string_view::npos;
		 at = text.find_first_not_of(kBetween, at)) {
		std::int32_t value = 0;
		const auto [end, wrong] = std::from_chars(text.data() + at, text.data() + text.size(), value);
		if (wrong != std::errc{}) {
			return std::unexpected(Error{std::format("area light: no number at byte {}", at)});
		}
		out.push_back(value);
		at = static_cast<std::size_t>(end - text.data());
	}
	return out;
}

}  // namespace

Result<std::vector<AreaLight>> readAreaLights(rom::Bytes file) {
	auto all = numbers(file);
	if (!all) {
		return std::unexpected(all.error());
	}
	if (all->empty() || all->size() % kRowNumbers != 0) {
		return std::unexpected(Error{std::format("area light: {} numbers, not rows of {}", all->size(), kRowNumbers)});
	}
	std::vector<AreaLight> rows;
	for (std::size_t at = 0; at < all->size(); at += kRowNumbers) {
		const std::span row = std::span(*all).subspan(at, kRowNumbers);
		bool good = row[0] >= 0 && (rows.empty() || static_cast<std::uint32_t>(row[0]) > rows.back().until);
		const auto color = [&](std::size_t from) {
			LightColor out{};
			for (std::size_t k = 0; k < kChannels; ++k) {
				good = good && row[from + k] >= 0 && row[from + k] <= kFullColor;
				out[k] = static_cast<std::uint8_t>(row[from + k]);
			}
			return out;
		};
		AreaLight light;
		light.until = static_cast<std::uint32_t>(row[0]);
		for (std::size_t i = 0; i < kLamps; ++i) {
			const std::size_t from = 1 + i * kLampNumbers;
			good = good && (row[from] == 0 || row[from] == 1);
			AreaLight::Lamp lamp{color(from + 1), {}};
			for (std::size_t k = 0; k < kChannels; ++k) {
				const std::int32_t v = row[from + 1 + kChannels + k];
				good = good && v >= -kOne && v <= kOne;
				lamp.direction[k] = static_cast<std::int16_t>(v);
			}
			if (row[from] == 1) {
				light.lamps[i] = lamp;
			}
		}
		std::size_t from = kColorsAt;
		for (LightColor *out : {&light.diffuse, &light.ambient, &light.specular, &light.emission}) {
			*out = color(from);
			from += kChannels;
		}
		if (!good) {
			return std::unexpected(Error{std::format("area light: row {} is out of its bounds", rows.size())});
		}
		rows.push_back(light);
	}
	if (rows.back().until != kLightDay) {
		return std::unexpected(Error{"area light: the rows do not reach the day's end"});
	}
	return rows;
}

std::size_t areaLightAt(const std::vector<AreaLight> &rows, std::uint32_t time) {
	const auto row = std::ranges::find_if(rows, [&](const AreaLight &r) { return time < r.until; });
	return static_cast<std::size_t>(row - rows.begin()) - (row == rows.end() && !rows.empty() ? 1 : 0);
}

}  // namespace pt::formats
