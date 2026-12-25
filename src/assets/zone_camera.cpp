#include "assets/zone_camera.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

#include "formats/encounters.h"

namespace pt::assets {

namespace {

using Vector = std::array<float, 3>;

Vector normalize(Vector v) {
	const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
	return {v[0] / n, v[1] / n, v[2] / n};
}

Vector cross(Vector a, Vector b) {
	return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

float dot(Vector a, Vector b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

ClipMatrix multiply(const ClipMatrix &a, const ClipMatrix &b) {
	ClipMatrix out{};
	for (std::size_t c = 0; c < 4; ++c) {
		for (std::size_t r = 0; r < 4; ++r) {
			float sum = 0;
			for (std::size_t k = 0; k < 4; ++k) {
				sum += a[k * 4 + r] * b[c * 4 + k];
			}
			out[c * 4 + r] = sum;
		}
	}
	return out;
}

ClipMatrix lookAt(Vector eye, Vector target, Vector up) {
	const Vector f = normalize({target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]});
	const Vector s = normalize(cross(f, up));
	const Vector u = cross(s, f);
	return {s[0], u[0], -f[0], 0, s[1], u[1], -f[1], 0, s[2], u[2], -f[2], 0, -dot(s, eye), -dot(u, eye), dot(f, eye), 1};
}


// Vulkan's clip space from the DS's terms: the cotangent of half the field of view is cos / sin.
ClipMatrix projection(float sin, float cos, float aspect, float near, float far) {
	const float fy = cos / sin, fx = fy / aspect;
	return {fx, 0, 0, 0, 0, -fy, 0, 0, 0, 0, far / (near - far), -1, 0, 0, near * far / (near - far), 0};
}

}  // namespace

namespace {

// The game's sine table: 4096 entries to a turn, in 4096ths.
constexpr std::uint32_t kTurn = 0x10000, kAngleStep = 16;
constexpr float kOne = 4096;

float tableAngle(std::uint32_t angle) {
	return static_cast<float>(angle % kTurn / kAngleStep * kAngleStep) * 2 * std::numbers::pi_v<float> / static_cast<float>(kTurn);
}
float tableSin(std::uint32_t angle) { return std::round(kOne * std::sin(tableAngle(angle))) / kOne; }
float tableCos(std::uint32_t angle) { return std::round(kOne * std::cos(tableAngle(angle))) / kOne; }

rom::Result<FieldCamera> parseCamera(std::span<const std::uint8_t> row) {
	const auto units = [&](std::size_t at) { return static_cast<float>(static_cast<std::int32_t>(rom::le32(row, at))) / kOne; };
	const float distance = units(0x00);
	const std::uint32_t pitch = rom::le16(row, 0x04), half = rom::le16(row, 0x0E);
	if (rom::le16(row, 0x06) != 0 || rom::le16(row, 0x08) != 0) {
		return std::unexpected(rom::Error{"turned other than down"});
	}
	FieldCamera camera;
	// The game takes the height from the angle negated and the depth from it as it stands, so their steps differ.
	camera.offset = {0, distance * tableSin(kTurn - pitch), distance * tableCos(pitch)};
	camera.sin = tableSin(half);
	camera.cos = tableCos(half);
	camera.near = units(0x10);
	camera.far = units(0x14);
	camera.flat = row[0x0C] != 0;
	if (distance <= 0 || camera.sin <= 0 || camera.cos <= 0 || camera.near <= 0 || camera.far <= camera.near) {
		return std::unexpected(rom::Error{"no picture: its distance, field of view or planes"});
	}
	return camera;
}

ClipMatrix flatProjection(float halfHeight, float aspect, float near, float far) {
	return {1 / (halfHeight * aspect), 0, 0, 0, 0, -1 / halfHeight, 0, 0, 0, 0, 1 / (near - far), 0, 0, 0, near / (near - far), 1};
}

}  // namespace

rom::Result<std::vector<FieldCamera>> parseCameras(std::span<const std::uint8_t> table) {
	if (table.size() < kCameraSettings * kCameraRow) {
		return std::unexpected(rom::Error{"the camera settings are cut short"});
	}
	std::vector<FieldCamera> out;
	for (std::size_t k = 0; k < kCameraSettings; ++k) {
		auto camera = parseCamera(table.subspan(k * kCameraRow, kCameraRow));
		if (!camera) {
			return std::unexpected(rom::Error{std::format("camera setting {}: {}", k, camera.error().message)});
		}
		out.push_back(*camera);
	}
	return out;
}

FieldCamera FieldCameras::of(std::uint16_t zone) const {
	FieldCamera camera = settings[zone < byZone.size() ? byZone[zone] : 0];
	if (zone == kCanalaveGym) {
		camera.near = kCanalaveNear;
		camera.far = kCanalaveFar;
	}
	if (zone >= kDistortionFirst && zone <= kDistortionLast) {
		camera = settings[kOutdoorSetting];
		camera.far = kDistortionFar;
		if (zone != kDistortionNarrow) {
			camera.sin = tableSin(kDistortionHalfView);
			camera.cos = tableCos(kDistortionHalfView);
		}
	}
	return camera;
}

rom::Result<FieldCameras> readCameras(const rom::Image &image) {
	auto table = rom::codeAt(image, kCameraTable, kCameraSettings * kCameraRow);
	auto settings = table ? parseCameras(*table) : std::unexpected(table.error());
	auto zones = formats::readZoneBytes(image);
	if (!settings || !zones) {
		return std::unexpected(settings ? zones.error() : settings.error());
	}
	for (std::size_t z = 0; z < zones->size(); ++z) {
		if ((*zones)[z] >= settings->size()) {
			return std::unexpected(rom::Error{std::format("zone {} names camera setting {}", z, (*zones)[z])});
		}
	}
	return FieldCameras{std::move(*settings), std::move(*zones)};
}

ClipMatrix fieldView(const FieldCamera &camera, std::array<float, 3> focus, float aspect) {
	const Vector eye{focus[0] + camera.offset[0], focus[1] + camera.offset[1], focus[2] + camera.offset[2]};
	const float distance = std::hypot(camera.offset[0], camera.offset[1], camera.offset[2]);
	return multiply(camera.flat ? flatProjection(distance * camera.sin / camera.cos, aspect, camera.near, camera.far)
								: projection(camera.sin, camera.cos, aspect, camera.near, camera.far),
					lookAt(eye, focus, {0, 1, 0}));
}

ClipMatrix gameView(const GameCamera &c) {
	const auto units = [](std::int32_t v) { return static_cast<float>(v) / 4096; };
	const Vector eye{units(c.eye[0]), units(c.eye[1]), units(c.eye[2])};
	const Vector target{units(c.target[0]), units(c.target[1]), units(c.target[2])};
	return multiply(projection(units(c.sin), units(c.cos), units(c.aspect), units(c.near), units(c.far)),
					lookAt(eye, target, {0, 1, 0}));
}

ClipMatrix overview(std::array<float, 3> low, std::array<float, 3> high, float aspect) {
	const float width = std::max(high[0] - low[0], 1.0f), depth = std::max(high[2] - low[2], 1.0f);
	const float halfWidth = std::max(width, depth * aspect) / 2, halfDepth = halfWidth / aspect;
	const float top = high[1] + 1, bottom = low[1] - 1;
	const float cx = (low[0] + high[0]) / 2, cz = (low[2] + high[2]) / 2;
	// Looking down -y with north (-z) at the top of the picture: x to the right, z down the picture.
	const ClipMatrix view = lookAt({cx, top, cz}, {cx, bottom, cz}, {0, 0, -1});
	const float range = top - bottom;
	const ClipMatrix ortho{1 / halfWidth, 0, 0, 0, 0, -1 / halfDepth, 0, 0, 0, 0, -1 / range, 0, 0, 0, 0, 1};
	return multiply(ortho, view);
}

}  // namespace pt::assets
