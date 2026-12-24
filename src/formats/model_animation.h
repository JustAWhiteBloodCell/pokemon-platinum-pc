#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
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
	// Joint i's transform at a frame (taken modulo the frame count), with no translation, no rotation and scale 1
	// where the animation has no such part (animations-3d.md, Joints). Nothing if the animation has no joint i.
	[[nodiscard]] Result<std::optional<Transform>> sample(std::size_t joint, std::uint32_t frame) const;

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
		std::array<Track, 3> translation, scale;
		Track rotation;
	};
	Result<std::array<std::int32_t, 9>> rotation(std::uint16_t index) const;

	std::string name_;
	std::uint16_t frames_ = 0;
	std::vector<Joint> joints_;
	Bytes pivots_, matrices_;
};

// A material's colors (BGR555) and alpha (0-31) at a frame of a material animation.
struct MaterialLook {
	std::uint16_t diffuse = 0, ambient = 0, specular = 0, emission = 0;
	std::uint8_t alpha = 31;
	bool operator==(const MaterialLook &) const = default;
};

// A texture's place on a material at a frame of a texture SRT animation, in units of the texture's size.
struct TextureMove {
	float scaleS = 1, scaleT = 1, sine = 0, cosine = 1, translateS = 0, translateT = 0;
	bool operator==(const TextureMove &) const = default;
};

// The texture and palette a material wears at a frame of a texture pattern animation.
struct TexturePick {
	std::string texture, palette;
	bool operator==(const TexturePick &) const = default;
};

// The other three animations of docs/re/animations-3d.md, each by material name and read whole: material (BMA0),
// texture SRT (BTA0) and texture pattern (BTP0). Frames are taken modulo the frame count; a material the animation
// does not name gives nothing.
class MaterialAnimation {
public:
	[[nodiscard]] static Result<MaterialAnimation> readFile(Bytes file);
	std::uint16_t frames() const { return frames_; }
	std::optional<MaterialLook> sample(std::string_view material, std::uint32_t frame) const;

private:
	std::uint16_t frames_ = 0;
	std::vector<std::pair<std::string, std::vector<MaterialLook>>> materials_;
};

class TextureSrtAnimation {
public:
	[[nodiscard]] static Result<TextureSrtAnimation> readFile(Bytes file);
	std::uint16_t frames() const { return frames_; }
	std::optional<TextureMove> sample(std::string_view material, std::uint32_t frame) const;

private:
	std::uint16_t frames_ = 0;
	std::vector<std::pair<std::string, std::vector<TextureMove>>> materials_;
};

class TexturePatternAnimation {
public:
	[[nodiscard]] static Result<TexturePatternAnimation> readFile(Bytes file);
	std::uint16_t frames() const { return frames_; }
	std::optional<TexturePick> sample(std::string_view material, std::uint32_t frame) const;

private:
	struct Key {
		std::uint16_t frame = 0;
		std::uint8_t texture = 0, palette = 0;
	};
	std::uint16_t frames_ = 0;
	std::vector<std::string> textures_, palettes_;
	std::vector<std::pair<std::string, std::vector<Key>>> materials_;
};

// A node visibility animation (BVA0): which of the model's nodes draw on each frame, by node index. Frames are taken
// modulo the frame count; a node past the animation's draws.
class VisibilityAnimation {
public:
	[[nodiscard]] static Result<VisibilityAnimation> readFile(Bytes file);
	std::uint16_t frames() const { return frames_; }
	std::uint16_t nodes() const { return nodes_; }
	bool visible(std::size_t node, std::uint32_t frame) const;

private:
	std::uint16_t frames_ = 0, nodes_ = 0;
	std::vector<bool> shown_;  // frame by frame, a bit a node
};

}  // namespace pt::formats
