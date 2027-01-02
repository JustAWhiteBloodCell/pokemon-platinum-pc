#include "apps/move_pictures_water.h"

#include <algorithm>
#include <utility>

namespace pt::apps {

namespace {

struct Light {
	std::int32_t most, least, clear;  // its own at the full, and that under it then and without it
};
constexpr std::array<Light, 2> kLights{{{20, 7, 31}, {16, 4, 16}}};
constexpr std::int32_t kFullLight = 16, kStep = 2;
// Dots a pass, the picture's row at the top before the first, and the pass it starts to go at.
struct Course {
	std::int32_t right, down, top, goes;
};
constexpr std::array<Course, 2> kCourses{{{-6, 6, -172, 31}, {6, -6, 172, 14}}};

}  // namespace

std::optional<WaterShown> waterAt(WaterKind kind, bool foe, std::int32_t pass) {
	const Light &light = kLights[static_cast<std::size_t>(kind)];
	const Course &course = kCourses[foe ? 1 : 0];
	if (pass < 0) {
		return std::nullopt;
	}
	const std::int32_t come = kStep * (pass + 1), gone = kStep * std::max(pass - course.goes + 1, 0);
	std::int32_t own = std::min(come, light.most), under = std::max(light.clear - come, light.least);
	if (gone > 0) {
		if (gone >= light.most && light.least + gone >= light.clear) {
			return std::nullopt;
		}
		own = std::max(light.most - gone, kStep);
		under = std::min(light.least + gone, light.clear);
	}
	return WaterShown{{course.right * (pass + 1), course.top + course.down * (pass + 1)},
					  static_cast<std::uint8_t>(std::min(own, kFullLight)), static_cast<std::uint8_t>(std::min(under, kFullLight))};
}

void WaterPlay::start(WaterKind kind, bool foe, std::shared_ptr<const formats::Image> picture) {
	kind_ = kind;
	foe_ = foe;
	picture_ = std::move(picture);
	pass_ = 0;
}

}  // namespace pt::apps
