#include "platform/window.h"

namespace pt::platform {

Rect letterbox(Extent outer, Extent picture) {
	if (picture.width == 0 || picture.height == 0) {
		return {0, 0, 0, 0};
	}
	const std::uint64_t shapeWidth = picture.width, shapeHeight = picture.height;
	std::uint64_t width = outer.width;
	std::uint64_t height = width * shapeHeight / shapeWidth;
	if (height > outer.height) {
		height = outer.height;
		width = height * shapeWidth / shapeHeight;
	}
	return {static_cast<std::int32_t>((outer.width - width) / 2), static_cast<std::int32_t>((outer.height - height) / 2),
			static_cast<std::int32_t>(width), static_cast<std::int32_t>(height)};
}

}  // namespace pt::platform
