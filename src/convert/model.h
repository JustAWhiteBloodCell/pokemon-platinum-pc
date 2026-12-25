#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cache/store.h"
#include "formats/model.h"
#include "formats/model_animation.h"

// A model turned into triangles the renderer can take, and posed frame by frame (docs/re/models.md). Lit shapes keep
// their normals and material colors for a drawing to light (assets::lit); what else the DS hardware does, billboards
// and its blending among them, is not here yet (open-items.md O11, O21).
namespace pt::convert {

using rom::Error;
using rom::Result;

struct MeshVertex {
	std::array<float, 3> position{};  // in its node's space, in model units (1.0 is 4096 of the DS's)
	std::array<float, 2> uv{};        // in texels; the material's texture size turns it into 0 to 1
	std::array<std::uint8_t, 4> color{255, 255, 255, 255};
	std::uint16_t node = 0;  // whose matrix places it
	// Of a lit shape (its material has lights on and its display list sets normals): a unit vector in its node's space,
	// which the lights take the place of `color` by (models.md, Lighting). Zero: the vertex is not lit.
	std::array<float, 3> normal{};
	bool operator==(const MeshVertex &) const = default;
};

struct MeshMaterial {
	std::string texture, palette;  // names in a texture set; empty: vertex colors only
	std::uint8_t alpha = 31;       // 0 to 31
	bool repeatS = false, repeatT = false, mirrorS = false, mirrorT = false;
	std::string name{};  // the model's, which animations name
	std::uint8_t lights = 0;  // bit k: light k shines on it
	std::array<std::uint8_t, 3> diffuse{}, ambient{}, specular{}, emission{};  // red, green, blue, 0 to 31
	std::uint8_t polygonId = 0;  // polygon attribute bits 24-29, which edge marking compares (models.md, Materials)
	bool fogged = false;         // bit 15 of them: fog covers it
	std::optional<formats::TextureMove> move{};  // its own texture matrix, where no animation moves it
	bool operator==(const MeshMaterial &) const = default;
};

struct MeshBatch {
	std::uint32_t first = 0, count = 0;  // indices
	std::uint32_t material = 0;
	bool operator==(const MeshBatch &) const = default;
};

// A node and the node its matrix builds on (itself for a root), in the order the model computes them.
struct NodeLink {
	std::uint16_t node = 0, parent = 0;
	bool operator==(const NodeLink &) const = default;
};

struct Mesh {
	std::vector<MeshVertex> vertices;
	std::vector<std::uint32_t> indices;  // triangles
	std::vector<MeshBatch> batches;
	std::vector<MeshMaterial> materials;
	std::vector<NodeLink> links;
	std::vector<formats::Transform> rest;  // each node's own transform at rest
	std::vector<std::uint16_t> billboards;  // nodes that face the camera (render command 0x07, models.md)
	bool operator==(const Mesh &) const = default;
};

// The converter's name and version in cache keys: raise the version with any change to what toMesh makes.
inline constexpr cache::Converter kMeshConverter{"model-mesh", 8};

// Skinned models (render command 0x09) are refused: one model of the ROM is, and nothing needs it yet.
[[nodiscard]] Result<Mesh> toMesh(const formats::Model &model);

[[nodiscard]] std::vector<std::uint8_t> save(const Mesh &mesh);
[[nodiscard]] Result<Mesh> loadMesh(std::span<const std::uint8_t> bytes);

// Column-major 4x4, to multiply column vectors: a node's place in the model.
using Matrix = std::array<float, 16>;
Matrix multiply(const Matrix &a, const Matrix &b);
Matrix toMatrix(const formats::Transform &transform);

// The camera's right, up and backward directions in model space, unit length: what a billboard node turns to face.
struct ViewAxes {
	std::array<float, 3> right{1, 0, 0}, up{0, 1, 0}, back{0, 0, 1};
};

// Every node's matrix at a frame of an animation (none: at rest). Index by node. With `view`, a billboard node keeps
// its place and scale and turns to face the camera; without, it is drawn as a plain node.
[[nodiscard]] Result<std::vector<Matrix>> pose(const Mesh &mesh, const formats::JointAnimation *animation, std::uint32_t frame,
											   const ViewAxes *view = nullptr);

}  // namespace pt::convert
