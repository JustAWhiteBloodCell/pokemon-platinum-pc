#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "assets/zone.h"
#include "formats/model_animation.h"

// The animations of the maps' building models: a door's or prop's, which something starts, and those that run by
// themselves (docs/re/moving-models.md).
namespace pt::assets {

// One of a building's animations: its joints' or its textures' moves, or neither.
struct BuildingAnimation {
	std::optional<formats::JointAnimation> joints;
	std::optional<formats::TextureSrtAnimation> srt;
	std::optional<formats::TexturePatternAnimation> pattern;
	std::uint32_t frames() const {
		return joints ? joints->frames() : srt ? srt->frames() : pattern ? pattern->frames() : 0;
	}
	PoseOptions pose() const { return {nullptr, srt ? &*srt : nullptr, pattern ? &*pattern : nullptr}; }
};
using BuildingAnimations = std::array<BuildingAnimation, kDoorAnimations>;

// The animations door `model` plays when a script opens (0) and shuts (1) it, and where it has four, when the player
// walks out of it (2 and 3), or prop 0x1F2 plays for 572's A: its bm_anime_list.narc member holds four s32 members of
// bm_anime.narc from +4, -1 for none (O79); a shorter member has fewer. Each read file is kept
// in `bytes`, which the animations view. A texture SRT animation (BTA0) or texture pattern animation (BTP0) is read
// as one, anything else as a joint animation (BCA0), or refused.
[[nodiscard]] Result<BuildingAnimations> buildingAnimations(const fs::Tree &tree, std::uint32_t model,
															std::vector<std::vector<std::uint8_t>> &bytes);

// When a map's building plays its animations: from the moment the field starts, all at once and round and round; one of
// them round and round while a honey tree shakes; one once, as a person steps onto a slope; as the Pastoria Gym's water
// switches are pressed; or once, as 573's ship comes to Canalave City's bridge.
enum class Plays : std::uint8_t { Always, Tree, Slope, Switch, Bridge };
// None for a model with no animation, or one that something else starts.
[[nodiscard]] std::optional<Plays> playsOf(const fs::Tree &tree, std::uint32_t model);

// A model that moves at every frame of its animations, at the origin. A pose is kept as what differs from the first one,
// as most of a building stands still.
struct ZonePoses {
	std::string key;  // the model and the textures it wears
	std::uint32_t model = 0;  // of build_model.narc
	Plays plays = Plays::Always;
	std::vector<ZoneImage> images;
	std::array<float, 3> low{}, high{};  // the bounds of all poses
	std::vector<ZoneVertex> vertices;    // the first pose's
	struct Change {
		std::uint32_t vertex = 0;
		ZoneVertex to;
		bool operator==(const Change &) const = default;
	};
	std::vector<Change> changes;
	// The triangles, and the batches of them: textures that change by turns have more than one.
	struct Shape {
		std::vector<std::uint32_t> indices;
		std::vector<ZoneBatch> batches;
		bool operator==(const Shape &) const = default;
	};
	std::vector<Shape> shapes;
	struct Pose {
		std::size_t first = 0, count = 0;  // of `changes`, in the vertices' order
		std::size_t shape = 0;
	};
	std::vector<Pose> poses;
	// Always and Switch: one round. Else first the pose at rest, then a round for each of the list's animations.
	struct Round {
		std::size_t first = 0, count = 0;  // of `poses`
	};
	std::vector<Round> rounds;

	// Calls `use` with each vertex of a pose, in order.
	void eachVertex(const Pose &pose, const auto &use) const {
		std::span<const Change> left = std::span(changes).subspan(pose.first, pose.count);
		for (std::uint32_t i = 0; i < vertices.size(); ++i) {
			const bool isChanged = !left.empty() && left.front().vertex == i;
			use(isChanged ? left.front().to : vertices[i]);
			left = left.subspan(isChanged ? 1 : 0);
		}
	}
	// The memory of its parts, images included.
	[[nodiscard]] std::size_t bytes() const;
};

// The poses made and still in use by a scene, for the zones read after. Safe between threads.
class PoseCache {
public:
	[[nodiscard]] std::shared_ptr<const ZonePoses> find(const std::string &key);
	void keep(const std::shared_ptr<const ZonePoses> &poses);
	// Those still in use.
	[[nodiscard]] std::vector<std::shared_ptr<const ZonePoses>> held();

private:
	std::mutex mutex_;
	std::map<std::string, std::weak_ptr<const ZonePoses>> made_;
};

// The model's poses, from the cache or made now, wearing the first of `sets` that has a texture (ZoneBuilder::add).
[[nodiscard]] Result<std::shared_ptr<const ZonePoses>> posesOf(const fs::Tree &tree, cache::Store *store,
															   PoseCache &cache, std::uint32_t model, Plays plays,
															   const convert::Mesh &mesh,
															   std::span<const formats::TextureSet *const> sets,
															   std::span<const std::string> sources);

}  // namespace pt::assets
