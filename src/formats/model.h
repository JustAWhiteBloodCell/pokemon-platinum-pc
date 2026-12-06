#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "formats/model_container.h"

// Models: the MDL0 block of a BMD0 file (docs/re/models.md). Parsed into plain values; nothing here draws.
namespace pt::formats {

// 1.0 in the DS's fixed point.
inline constexpr std::int32_t kOne = 4096;

// A node's transform, in fixed point. Parts a node does not have are identity.
struct Transform {
	std::array<std::int32_t, 3> translation{0, 0, 0};
	std::array<std::int32_t, 9> rotation{kOne, 0, 0, 0, kOne, 0, 0, 0, kOne};  // row by row
	std::array<std::int32_t, 3> scale{kOne, kOne, kOne};
	bool operator==(const Transform &) const = default;
};

// The rotation a pivot stands for (models.md, "Pivot rotations").
std::array<std::int32_t, 9> pivotRotation(unsigned index, bool negative, bool flipC, bool flipD, std::int32_t a, std::int32_t b);

struct Node {
	std::string name;
	Transform rest;
};

// One render command: its byte, and its parameter bytes.
struct RenderCommand {
	std::uint8_t op = 0;
	std::vector<std::uint8_t> params;
};

namespace render_op {
inline constexpr std::uint8_t kEnd = 0x01, kVisibility = 0x02, kRestore = 0x03, kMaterial = 0x04, kShape = 0x05, kNode = 0x06,
							  kBillboard = 0x07, kBillboardY = 0x08, kSkin = 0x09, kScaleUp = 0x0B, kScaleDown = 0x2B;
}  // namespace render_op

struct Material {
	std::string name;
	std::string texture, palette;  // names in a texture set; empty if none
	std::uint32_t diffuseAmbient = 0, specularEmission = 0, polygon = 0, textureParameters = 0;
	std::uint16_t flags = 0;
	std::uint32_t alpha() const { return polygon >> 16 & 31; }
	bool repeatS() const { return (textureParameters >> 16 & 1) != 0; }
	bool repeatT() const { return (textureParameters >> 17 & 1) != 0; }
	bool mirrorS() const { return (textureParameters >> 18 & 1) != 0; }
	bool mirrorT() const { return (textureParameters >> 19 & 1) != 0; }
};

// A geometry command of a display list, with its parameter words.
struct GeometryCommand {
	std::uint8_t op = 0;
	std::vector<std::uint32_t> params;
};

struct Shape {
	std::string name;
	std::uint32_t flags = 0;  // bit 0 normals, 1 colors, 2 texture coordinates, 3 restores matrices
	std::vector<GeometryCommand> commands;
};

struct Model {
	std::string name;
	std::int32_t positionScale = kOne;  // vertex positions times this
	std::array<std::int16_t, 6> box{};
	std::int32_t boxScale = kOne;
	std::uint16_t vertices = 0, triangles = 0, quads = 0;
	std::vector<Node> nodes;
	std::vector<RenderCommand> commands;
	std::vector<Material> materials;
	std::vector<Shape> shapes;
	bool skinned = false;

	// The model of a BMD0 file. `embedded`: the file is a model inside a map block, followed by other data.
	[[nodiscard]] static Result<Model> readFile(Bytes file, bool embedded = false);
	// The model at `at` in an MDL0 block.
	[[nodiscard]] static Result<Model> read(Bytes block, std::size_t at, std::string name);
};

}  // namespace pt::formats
