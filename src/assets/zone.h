#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "cache/store.h"
#include "convert/model.h"
#include "formats/model_animation.h"
#include "formats/model_texture.h"
#include "formats/moving_texture.h"
#include "formats/model_texture.h"
#include "fs/tree.h"

// A zone of the overworld as one still scene: the map blocks its grid gives it, each with its own model and the
// buildings placed on it, in world space, with their textures (docs/design/overworld-view.md). Drawing it is the
// caller's: this module does not know the renderer.
namespace pt::assets {

using rom::Error;
using rom::Result;

// A block is 32 tiles of 16 units: 512 model units (1.0 is 4096 of the DS's) on a side (docs/re/maps.md).
inline constexpr float kBlockSize = 512;
// What a step of a cell's value in the grid's height plane lifts its block and buildings by (docs/re/maps.md, Grids).
inline constexpr float kCellRise = 8;

struct ZoneVertex {
	std::array<float, 3> position{};  // world space: x east, y up, z south, a block 512 wide
	std::array<float, 2> uv{};        // 0 to 1 across the batch's image
	std::array<std::uint8_t, 4> color{255, 255, 255, 255};
	// Of a lit vertex (convert::MeshVertex): its unit normal in the same space as `position`, and its material's
	// lights and colors 0 to 31, which `lit` turns into its color. Zero normal: not lit, `color` stands.
	std::array<float, 3> normal{};
	std::uint8_t lights = 0;
	std::array<std::uint8_t, 3> diffuse{}, ambient{}, specular{}, emission{};
	bool materialMoves = false;  // an animation of its material gives its colors, for which no light's own ever stand
	bool operator==(const ZoneVertex &) const = default;
};

// A light of the DS: where it shines to, as a unit vector, and its color 0 to 31.
struct Light {
	std::array<float, 3> direction{};
	std::array<std::uint8_t, 3> color{};
	bool operator==(const Light &) const = default;
};

// The color the DS gives a lit vertex whose normal, turned as the drawing turns it, is `normal`, under `lights` in the
// same space: each of its lights adds its diffuse color as far as the light faces the normal, and its ambient color,
// to at most full (models.md, Lighting). The vertex's own alpha is kept.
std::array<std::uint8_t, 4> lit(const ZoneVertex &vertex, const std::array<float, 3> &normal,
								const std::array<Light, 4> &lights);

struct ZoneImage {
	formats::Image image;
	bool clampS = false, clampT = false;  // else repeat; mirrored repeat is already drawn out in the image
};

struct ZoneBatch {
	std::uint32_t first = 0, count = 0;  // indices
	std::optional<std::uint32_t> image;  // none: vertex colors only
	bool blend = false;                  // textured or translucent: texels may be transparent
	// Alone in its batches: the scene's door it draws, or the frame of a posed model (loadPosedModel)
	std::optional<std::uint32_t> group;
	std::uint8_t polygonId = 0;  // its material's (convert::MeshMaterial::polygonId)
	bool fogged = false;         // its material's
	bool translucent = false;    // drawn after what is not: its alpha, or its image's, is partial
	bool operator==(const ZoneBatch &) const = default;
};

struct ZoneScene;

// A door's animations: a script's open and shut, then the walk out's (field-movement.md, Out of a door).
inline constexpr std::size_t kDoorAnimations = 4;
// A door of the scene, which a script may open and shut (script-commands/300-399.md, Commands 360-364; O79).
struct ZoneDoor {
	std::uint32_t model = 0;    // of build_model.narc
	std::int32_t x = 0, z = 0;  // its tile on the grid, from its placement
	float height = 0;           // where it stands, in the scene's units
	// The open (0) and close (1) animations a scene a frame, the door alone where it stands, and on a door with four
	// the open and close of the walk out of it (2 and 3); empty where the ROM has no joint animation for it.
	std::array<std::vector<ZoneScene>, kDoorAnimations> poses;
};

// A building model loaded alone (ZoneOptions::props): `scene` holds the model at the origin, at rest, and for one of
// ZoneOptions::posed, then at each frame of its first animation (as a door's are found). One that moves by itself has
// its poses too, if ZoneOptions::poses is given.
struct ZonePoses;
struct ZoneProp {
	std::uint32_t model = 0;
	std::vector<ZoneScene> scene;
	std::shared_ptr<const ZonePoses> poses{};
};

// Where a placed building of ZoneOptions::anchors stands, in the scene's units.
struct ZoneAnchor {
	std::uint32_t model = 0;
	std::array<float, 3> at{};
};

// A placed building that moves (docs/re/moving-models.md): its poses (zone_animations.h) and where it stands.
struct ZoneMover {
	std::shared_ptr<const ZonePoses> poses;
	std::array<float, 3> at{};
};

// An image that others take the place of by turns: at frame f, `images[turns.pictureAt(f)]`, all of the scene's.
struct ZoneMoving {
	std::uint32_t image = 0;
	formats::MovingTexture turns;
	std::vector<std::uint32_t> images;
};

struct ZoneScene {
	std::vector<ZoneVertex> vertices;
	std::vector<std::uint32_t> indices;  // triangles
	std::vector<ZoneBatch> batches;      // opaque ones first
	std::vector<ZoneImage> images;
	std::vector<ZoneMoving> moving;
	std::array<float, 3> low{}, high{};  // bounds of every vertex
	std::size_t blocks = 0, buildings = 0;
	std::vector<ZoneDoor> doors;
	std::vector<ZoneProp> props;  // ZoneOptions::props in order; a model refused is left out
	std::vector<ZoneAnchor> anchors;  // in the order the zone places them
	std::vector<ZoneMover> movers;    // with ZoneOptions::poses; the batches have none of them
	std::vector<std::string> notes;  // what was left out, and why: a model refused, a texture not found
};

// Where the centre of a grid's cell is. Rows run along z (maps.md); at height 0, before the grid's height
// plane (kCellRise).
std::array<float, 3> blockCentre(std::size_t column, std::size_t row);

// The first of the texture sets, in order, that has both the material's texture and its palette (a texture without a
// palette, format 7, needs only the texture); the sets and their order: docs/design/overworld-view.md.
std::optional<std::size_t> lookUp(std::span<const formats::TextureSet *const> sets, const convert::MeshMaterial &material);

// What a posed model's frame takes besides its joints: from animations, each by material name (animations-3d.md),
// the texture and palette, the alpha, and a move of the texture (alpha 0 leaves the material out); and the camera that
// billboard nodes face (convert::pose).
struct PoseOptions {
	const formats::MaterialAnimation *material = nullptr;
	const formats::TextureSrtAnimation *srt = nullptr;
	const formats::TexturePatternAnimation *pattern = nullptr;
	const convert::ViewAxes *view = nullptr;
	const formats::VisibilityAnimation *visibility = nullptr;  // the nodes that draw
	// The frame of each animation above that is not at the joints'.
	std::optional<std::uint32_t> materialFrame{}, srtFrame{}, patternFrame{}, visibilityFrame{};
};

// Where a texture coordinate goes under a texture move, both as fractions of the texture's size: turned about the
// middle, shifted, s against the move, then scaled from the corner (docs/re/animations-3d.md, Texture SRT animation).
std::array<float, 2> moveTexture(const formats::TextureMove &move, std::array<float, 2> uv);

// The ROM's textures that move (docs/re/moving-textures.md), with each row's pictures.
struct MovingTextures {
	struct Row {
		formats::MovingTexture turns;
		std::vector<std::uint8_t> bytes;  // the set views them
		formats::TextureSet pictures;
	};
	std::vector<Row> rows;
};
// Refused: a row whose member is not a texture set with every picture it names.
[[nodiscard]] Result<MovingTextures> readMovingTextures(const fs::Tree &tree);

// Collects instances of models into one scene. Each model's images are made once.
class ZoneBuilder {
public:
	explicit ZoneBuilder(cache::Store *store) : store_(store) {}

	// A model at rest, or at a frame of a joint animation, moved by `offset`. `sets` are where its materials' textures
	// are found, `sources` the SHA-256 (hex) of each set's bytes for the cache. With a group, it gets batches of its own.
	Result<void> add(const convert::Mesh &mesh, std::array<float, 3> offset, std::span<const formats::TextureSet *const> sets,
					 std::span<const std::string> sources, const formats::JointAnimation *animation = nullptr,
					 std::uint32_t frame = 0, std::optional<std::uint32_t> group = std::nullopt,
					 const PoseOptions &more = {});

	// The scene, with batches merged by image and blending.
	ZoneScene finish();
	// The same without the images, which the builder keeps for the scenes after: batches name them by their place in
	// images().
	ZoneScene shape();
	const std::vector<ZoneImage> &images() const { return scene_.images; }

	std::vector<std::string> &notes() { return scene_.notes; }
	// The textures that move, of the models added after: `textures` must outlast them.
	void moveBy(const MovingTextures &textures) { moving_ = &textures; }
	// The map's texture sets are named to it: only their textures move.
	void movesIn(const formats::TextureSet &set) { movingSets_.insert(&set); }

private:
	std::optional<std::uint32_t> image(const formats::TextureSet &set, const std::string &source,
									   const convert::MeshMaterial &material);

	// The pictures that take turns with image `index`, if its texture is one that moves.
	void addTurns(std::uint32_t index, const formats::TextureSet &set, const convert::MeshMaterial &material);

	cache::Store *store_;
	const MovingTextures *moving_ = nullptr;
	std::set<const formats::TextureSet *> movingSets_;
	ZoneScene scene_;
	// Indices by translucency (opaque first, as the DS draws translucent polygons last: seeThrough), blending, image (-1
	// for none), group (-1 for none) and polygon ID: ordered, so the scene is the same every time.
	std::map<std::tuple<bool, bool, std::int64_t, std::int64_t, std::uint8_t, bool>, std::vector<std::uint32_t>> byKey_;
	std::vector<std::optional<bool>> seeThrough_;  // by image: whether it has texels neither clear nor opaque
	bool seeThrough(std::uint32_t image);
	std::map<std::string, std::optional<std::uint32_t>> images_;  // by cache key; none: could not be made
};

class PoseCache;

struct ZoneOptions {
	bool buildings = true;
	// Door models (play's doorModels): their placements become the scene's doors, with their poses.
	std::vector<std::uint32_t> doors;
	// Instead of the zone's own cells, every cell of its grid that comes within `radius` of the point (x, z), whichever
	// zone it belongs to: what the camera can see from there.
	std::optional<std::array<float, 2>> around;
	float radius = 0;
	// With false, no cell is drawn: the scene holds the props alone.
	bool cells = true;
	// Building models to load alone, at the origin and at rest, with their own textures and then the zone's area's,
	// as the scene's props (the walkways the code places, field-movement.md, Walkways).
	std::vector<std::uint32_t> props;
	// Props also loaded at each frame of their first animation.
	std::vector<std::uint32_t> posed;
	// Building models whose places the scene keeps (ZoneScene::anchors), as for what a script places by them.
	std::vector<std::uint32_t> anchors;
	// Where the poses of the models that move are looked for and noted: these become the scene's movers. None: they
	// stand at rest among the buildings.
	PoseCache *poses = nullptr;
};

// Zone `zone` of the zone table (docs/re/encounter-tables.md) of the player's ROM.
Result<ZoneScene> loadZone(const rom::Image &image, const fs::Tree &tree, cache::Store *store, std::uint16_t zone,
						   const ZoneOptions &options = {});

// An overworld character of data/mmodel/mmodel.narc: a texture set of frames drawn on one of a few shared models
// (docs/design/play.md). Frame k, from 1, is the set's texture named "NAME.k" in the set's first palette; a set with no
// such names is one frame, the model wearing the textures it names from the set.
struct Character {
	std::vector<ZoneScene> frames;  // frame k at k - 1: the model at rest, at the origin, wearing that frame
	bool facesCamera = false;		// by the model's own commands (models.md, 0x07); else it stands as it is
};

// Member `model` of `archive` wearing its own textures, at the origin: at rest as group 0, or with member `animation`
// of the same archive (a joint animation, BCA0), its frame k as group k.
Result<ZoneScene> loadPosedModel(const fs::Tree &tree, cache::Store *store, const std::string &archive,
								 std::uint32_t model, std::optional<std::uint32_t> animation = std::nullopt);
// The same with any of the four kinds of animation, members of the same archive told apart by their tags, and billboard
// nodes facing `view`; the frames are as many as the longest animation's.
Result<ZoneScene> loadPosedModel(const fs::Tree &tree, cache::Store *store, const std::string &archive,
								 std::uint32_t model, std::span<const std::uint32_t> animations,
								 const convert::ViewAxes *view = nullptr);

// `textures` and `model` are members of mmodel.narc.
Result<Character> loadCharacter(const fs::Tree &tree, cache::Store *store, std::uint32_t textures, std::uint32_t model);
// The same from another archive of models and texture sets.
Result<Character> loadCharacter(const fs::Tree &tree, cache::Store *store, const std::string &archive,
								std::uint32_t textures, std::uint32_t model);

}  // namespace pt::assets
