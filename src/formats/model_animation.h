#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "formats/model.h"

// Joint animation: the JNT0 block of a BCA0 file (docs/re/animations-3d.md). Holds views into the file's bytes, which
// the caller keeps alive.
namespace pt::formats {

class JointAnimation {
public:
	[[nodiscard]] static Result<JointAnimation> readFile(Bytes file);

	const std::string &name() const { return name_; }
	std::uint16_t frames() const { return frames_; }
	std::size_t joints() const { return joints_.size(); }
	// Joint i's transform at a frame (taken modulo the frame count), its parts that the animation leaves alone taken
	// from `rest`. Nothing if the joint is not animated.
	[[nodiscard]] Result<std::optional<Transform>> sample(std::size_t joint, std::uint32_t frame, const Transform &rest) const;

private:
	// A value for each frame, or one for all.
	struct Track {
		bool present = false;
		bool constant = false;
		bool half = false;   // values are 16-bit
		bool scale = false;  // each value is followed by its inverse
		std::int32_t value = 0;  // when constant
		Bytes values;            // when not: one value (and inverse) a frame
	};
	struct Joint {
		bool animated = false;
		std::array<Track, 3> translation, scale;
		Track rotation;
	};
	Result<std::array<std::int32_t, 9>> rotation(std::uint16_t index) const;

	std::string name_;
	std::uint16_t frames_ = 0;
	std::vector<Joint> joints_;
	Bytes pivots_, matrices_;
};

}  // namespace pt::formats
