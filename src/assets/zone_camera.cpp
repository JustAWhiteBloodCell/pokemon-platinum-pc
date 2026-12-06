#include "assets/zone_camera.h"

#include <algorithm>
#include <cmath>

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

ClipMatrix fieldView(const FieldCamera &camera, std::array<float, 3> focus, float aspect) {
	const Vector eye{focus[0] + camera.offset[0], focus[1] + camera.offset[1], focus[2] + camera.offset[2]};
	return multiply(projection(camera.sin, camera.cos, aspect, camera.near, camera.far), lookAt(eye, focus, {0, 1, 0}));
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
