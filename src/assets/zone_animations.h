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

// Whether the model's animations run from the moment the field starts, round and round.
[[nodiscard]] bool movesByItself(const fs::Tree &tree, std::uint32_t model);

// A model that moves by itself at every frame of its round, at the origin: `scene` holds each pose's vertices one after
// another.
struct ZonePoses {
	std::string key;  // the model and the textures it wears
	ZoneScene scene;
	struct Pose {
		std::uint32_t first = 0, count = 0;  // vertices
		std::vector<ZoneBatch> batches;
	};
	std::vector<Pose> poses;
};

// The poses made so far, for the zones read after. Safe between threads.
class PoseCache {
public:
	[[nodiscard]] std::shared_ptr<const ZonePoses> find(const std::string &key);
	void keep(std::shared_ptr<const ZonePoses> poses);

private:
	std::mutex mutex_;
	std::map<std::string, std::shared_ptr<const ZonePoses>> made_;
};

// The model's poses, from the cache or made now, wearing the first of `sets` that has a texture (ZoneBuilder::add).
[[nodiscard]] Result<std::shared_ptr<const ZonePoses>> posesOf(const fs::Tree &tree, cache::Store *store,
															   PoseCache &cache, std::uint32_t model,
															   const convert::Mesh &mesh,
															   std::span<const formats::TextureSet *const> sets,
															   std::span<const std::string> sources);

}  // namespace pt::assets
