#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "assets/zone.h"
#include "formats/area_light.h"
#include "fs/tree.h"

// The light of the field by the time of day (docs/re/field-light.md).
namespace pt::assets {

// A row of a zone's lights, and the way the camera looks, which the specular color needs.
struct SeenLight {
	std::array<Light, 4> lights;
	std::uint8_t on = 0;  // a bit a light
	std::array<std::uint8_t, 3> diffuse{}, ambient{}, specular{}, emission{};
	bool onZone = false;  // the four colors stand for those of the zone's materials too, and not only the people's
	std::array<float, 3> sight{};  // a unit vector
	bool operator==(const SeenLight &) const = default;
};

// A vertex that lights color.
[[nodiscard]] inline bool isLit(const ZoneVertex &vertex) {
	return vertex.lights != 0 && vertex.normal != std::array<float, 3>{};
}
// Its color under the field's light. `replaced`: the light's own four colors stand for its material's. Its alpha is kept.
[[nodiscard]] std::array<std::uint8_t, 4> lit(const ZoneVertex &vertex, const SeenLight &light, bool replaced);
// The vertex of a figure that is turned to the camera, as people are: its normal turned with it.
[[nodiscard]] ZoneVertex facingCamera(const ZoneVertex &vertex, const SeenLight &light);

struct FieldLights {
	std::vector<std::vector<formats::AreaLight>> sets;
	std::vector<std::uint8_t> byZone;  // each below sets.size()
	// Set 0 for a zone past the zones. `time` in steps of 2 seconds, `sight` a unit vector.
	[[nodiscard]] SeenLight of(std::uint16_t zone, std::uint32_t time, const std::array<float, 3> &sight) const;
};
[[nodiscard]] rom::Result<FieldLights> readFieldLights(const rom::Image &image, const fs::Tree &tree);

}  // namespace pt::assets
