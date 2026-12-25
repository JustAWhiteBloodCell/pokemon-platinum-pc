#include "assets/field_light.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "formats/encounters.h"
#include "formats/map.h"

namespace pt::assets {

namespace {

constexpr const char *kLightArchive = "data/arealight.narc", *kAreaArchive = "fielddata/areadata/area_data.narc";
constexpr std::size_t kOutdoors = 0, kScene = 3;  // the light sets whose colors stand for the zone's materials'
constexpr std::size_t kAreaByte = 0;  // of a zone header
constexpr float kFull = 31;
constexpr float kParts = 32;  // colors multiply in 32nds

// A part of a light's direction, in 4096ths, as the hardware's field of 10 bits holds it: signed, in 512ths, so that
// +1 comes out as -1.
float inField(std::int32_t part) {
	constexpr std::int32_t kEighths = 8, kOne = 512;
	const std::int32_t held = part / kEighths;
	return static_cast<float>(held >= kOne ? held - 2 * kOne : held) / static_cast<float>(kOne);
}

}  // namespace

std::array<std::uint8_t, 4> lit(const ZoneVertex &vertex, const SeenLight &light, bool replaced) {
	const auto &diffuse = replaced ? light.diffuse : vertex.diffuse, &ambient = replaced ? light.ambient : vertex.ambient;
	const auto &specular = replaced ? light.specular : vertex.specular;
	const auto &emission = replaced ? light.emission : vertex.emission;
	const auto dot = [&](const std::array<float, 3> &a) {
		return a[0] * vertex.normal[0] + a[1] * vertex.normal[1] + a[2] * vertex.normal[2];
	};
	std::array<float, 3> sum{};
	for (std::size_t k = 0; k < 3; ++k) {
		sum[k] = emission[k];
	}
	for (std::size_t i = 0; i < light.lights.size(); ++i) {
		if ((vertex.lights & light.on & 1u << i) == 0) {
			continue;
		}
		const Light &lamp = light.lights[i];
		std::array<float, 3> half{};
		for (std::size_t k = 0; k < 3; ++k) {
			half[k] = lamp.direction[k] + light.sight[k];
		}
		const float length = std::hypot(half[0], half[1], half[2]);
		const float facing = std::max(0.0f, -dot(lamp.direction));
		const float middle = length > 0 ? std::max(0.0f, -dot(half) / length) : 0;
		const float shine = std::max(0.0f, 2 * middle * middle - 1);  // the cosine of twice the angle
		for (std::size_t k = 0; k < 3; ++k) {
			// The fraction goes once, after the angle's part (field-light.md).
			const auto part = [&](const std::array<std::uint8_t, 3> &color, float level) {
				return std::floor(static_cast<float>(color[k] * lamp.color[k]) * level / kParts);
			};
			sum[k] += part(diffuse, facing) + part(ambient, 1) + part(specular, shine);
		}
	}
	std::array<std::uint8_t, 4> out{0, 0, 0, vertex.color[3]};
	for (std::size_t k = 0; k < 3; ++k) {
		out[k] = static_cast<std::uint8_t>(std::lround(std::min(sum[k], kFull) * 255 / kFull));
	}
	return out;
}

ZoneVertex facingCamera(const ZoneVertex &vertex, const SeenLight &light) {
	ZoneVertex out = vertex;
	for (std::size_t k = 0; k < out.normal.size(); ++k) {
		out.normal[k] = -light.sight[k];
	}
	return out;
}

SeenLight FieldLights::of(std::uint16_t zone, std::uint32_t time, const std::array<float, 3> &sight) const {
	SeenLight out;
	out.sight = sight;
	const std::size_t set = zone < byZone.size() ? byZone[zone] : 0;
	if (set >= sets.size() || sets[set].empty()) {
		return out;
	}
	const formats::AreaLight &row = sets[set][formats::areaLightAt(sets[set], time)];
	for (std::size_t i = 0; i < row.lamps.size(); ++i) {
		if (!row.lamps[i]) {
			continue;
		}
		out.on = static_cast<std::uint8_t>(out.on | 1u << i);
		out.lights[i].color = row.lamps[i]->color;
		for (std::size_t k = 0; k < 3; ++k) {
			out.lights[i].direction[k] = inField(row.lamps[i]->direction[k]);
		}
	}
	out.diffuse = row.diffuse;
	out.ambient = row.ambient;
	out.specular = row.specular;
	out.emission = row.emission;
	out.onZone = set == kOutdoors || set == kScene;
	return out;
}

rom::Result<FieldLights> readFieldLights(const rom::Image &image, const fs::Tree &tree) {
	auto archive = tree.archive(kLightArchive);
	if (!archive) {
		return std::unexpected(archive.error());
	}
	FieldLights out;
	for (std::uint32_t i = 0; i < archive->size(); ++i) {
		auto file = archive->member(i);
		auto rows = file ? formats::readAreaLights(*file) : std::unexpected(file.error());
		if (!rows) {
			return std::unexpected(rows.error());
		}
		out.sets.push_back(std::move(*rows));
	}
	auto headers = rom::codeAt(image, formats::kZoneTable, formats::kZoneHeaderSize * formats::zoneCount);
	auto areas = headers ? tree.archive(kAreaArchive) : std::unexpected(headers.error());
	if (!areas) {
		return std::unexpected(areas.error());
	}
	for (std::size_t z = 0; z < formats::zoneCount; ++z) {
		auto file = areas->member((*headers)[formats::kZoneHeaderSize * z + kAreaByte]);
		auto area = file ? formats::readArea(*file) : std::unexpected(file.error());
		if (!area) {
			return std::unexpected(area.error());
		}
		if (area->lights >= out.sets.size()) {
			return std::unexpected(rom::Error{std::format("zone {} names light set {}", z, area->lights)});
		}
		out.byZone.push_back(static_cast<std::uint8_t>(area->lights));
	}
	return out;
}

}  // namespace pt::assets
