#include "assets/zone_animations.h"

#include <algorithm>
#include <map>
#include <string_view>
#include <utility>

#include "rom/bytes.h"

namespace pt::assets {

namespace {

constexpr const char *kAnimationList = "arc/bm_anime_list.narc";
constexpr std::string_view kSrtTag = "BTA0", kPatternTag = "BTP0";
// Models whose entries say they run, and that a press starts (moving-models.md).
constexpr std::array<std::uint32_t, 3> kSwitches{239, 240, 241};
// The model whose joints stand still while its textures move (moving-models.md).
constexpr std::uint32_t kStillJoints = 496;
constexpr std::uint32_t kHoneyTree = 26;
constexpr std::array<std::uint32_t, 2> kSlopes{303, 304};
// The halves of Canalave City's bridge.
constexpr std::array<std::uint32_t, 2> kBridge{31, 32};

}  // namespace

Result<BuildingAnimations> buildingAnimations(const fs::Tree &tree, std::uint32_t model,
												std::vector<std::vector<std::uint8_t>> &bytes) {
	auto list = tree.member(kAnimationList, model);
	if (!list) {
		return std::unexpected(list.error());
	}
	if (!rom::fits(*list, 4, 8)) {
		return std::unexpected(Error{"its bm_anime_list entry is short"});
	}
	BuildingAnimations out;
	for (std::size_t k = 0; k < out.size(); ++k) {
		const std::size_t at = 4 + k * 4;
		if (!rom::fits(*list, at, 4)) {
			break;
		}
		const auto member = static_cast<std::int32_t>(std::uint32_t{(*list)[at]} | std::uint32_t{(*list)[at + 1]} << 8 |
													 std::uint32_t{(*list)[at + 2]} << 16 | std::uint32_t{(*list)[at + 3]} << 24);
		if (member < 0) {
			continue;
		}
		auto file = tree.member("arc/bm_anime.narc", static_cast<std::size_t>(member));
		if (!file) {
			return std::unexpected(file.error());
		}
		bytes.emplace_back(file->begin(), file->end());
		const std::string name = "bm_anime member " + std::to_string(member) + ": ";
		// A door's animations move its joints; the 572 prop's move its textures (script-commands/500-599.md, Command
		// 572).
		if (bytes.back().size() >= 4 && std::equal(kSrtTag.begin(), kSrtTag.end(), bytes.back().begin())) {
			auto animation = formats::TextureSrtAnimation::readFile(bytes.back());
			if (!animation) {
				return std::unexpected(Error{name + animation.error().message});
			}
			out[k].srt = std::move(*animation);
			continue;
		}
		// 602's balls change their textures (script-commands/600-699.md, Command 602).
		if (bytes.back().size() >= 4 && std::equal(kPatternTag.begin(), kPatternTag.end(), bytes.back().begin())) {
			auto animation = formats::TexturePatternAnimation::readFile(bytes.back());
			if (!animation) {
				return std::unexpected(Error{name + animation.error().message});
			}
			out[k].pattern = std::move(*animation);
			continue;
		}
		auto animation = formats::JointAnimation::readFile(bytes.back());
		if (!animation) {
			return std::unexpected(Error{name + animation.error().message});
		}
		out[k].joints = std::move(*animation);
	}
	return out;
}

std::optional<Plays> playsOf(const fs::Tree &tree, std::uint32_t model) {
	// An entry: a byte that is 1 where the model has animations, then one that is 0 where they run by themselves and 2
	// for the honey tree and the slopes.
	constexpr std::size_t kHas = 0, kHow = 1;
	const auto entry = tree.member(kAnimationList, model);
	if (!entry || entry->size() <= kHow || (*entry)[kHas] != 1) {
		return std::nullopt;
	}
	if ((*entry)[kHow] == 0) {
		return std::ranges::contains(kSwitches, model) ? Plays::Switch : Plays::Always;
	}
	return model == kHoneyTree						  ? std::optional(Plays::Tree)
		   : std::ranges::contains(kSlopes, model) ? std::optional(Plays::Slope)
		   : std::ranges::contains(kBridge, model) ? std::optional(Plays::Bridge)
												   : std::nullopt;
}

std::shared_ptr<const ZonePoses> PoseCache::find(const std::string &key) {
	const std::scoped_lock lock(mutex_);
	const auto found = made_.find(key);
	return found != made_.end() ? found->second.lock() : nullptr;
}

void PoseCache::keep(const std::shared_ptr<const ZonePoses> &poses) {
	const std::scoped_lock lock(mutex_);
	std::erase_if(made_, [](const auto &made) { return made.second.expired(); });
	made_[poses->key] = poses;
}

std::vector<std::shared_ptr<const ZonePoses>> PoseCache::held() {
	const std::scoped_lock lock(mutex_);
	std::vector<std::shared_ptr<const ZonePoses>> out;
	for (const auto &[key, made] : made_) {
		if (auto poses = made.lock()) {
			out.push_back(std::move(poses));
		}
	}
	return out;
}

std::size_t ZonePoses::bytes() const {
	const auto of = [](const auto &all) { return all.capacity() * sizeof(all[0]); };
	std::size_t out = of(images) + of(vertices) + of(changes) + of(shapes) + of(poses) + of(rounds);
	for (const ZoneImage &image : images) {
		out += of(image.image.rgba);
	}
	for (const Shape &shape : shapes) {
		out += of(shape.indices) + of(shape.batches);
	}
	return out;
}

namespace {

// Adds a pose, drawn as `scene`, to those made.
void addPose(ZonePoses &to, ZoneScene scene) {
	if (to.poses.empty()) {
		to.vertices = scene.vertices;
		to.low = scene.low;
		to.high = scene.high;
	}
	for (std::size_t k = 0; k < to.low.size(); ++k) {
		to.low[k] = std::min(to.low[k], scene.low[k]);
		to.high[k] = std::max(to.high[k], scene.high[k]);
	}
	std::vector<ZonePoses::Change> changes;
	for (std::uint32_t i = 0; i < scene.vertices.size(); ++i) {
		if (scene.vertices[i] != to.vertices[i]) {
			changes.push_back({i, scene.vertices[i]});
		}
	}
	ZonePoses::Shape shape{std::move(scene.indices), std::move(scene.batches)};
	const auto drawn = static_cast<std::size_t>(std::ranges::find(to.shapes, shape) - to.shapes.begin());
	if (drawn == to.shapes.size()) {
		to.shapes.push_back(std::move(shape));
	}
	// A picture that stands for some frames, or comes back, is kept once.
	const auto same = std::ranges::find_if(to.poses, [&](const ZonePoses::Pose &pose) {
		return std::ranges::equal(std::span(to.changes).subspan(pose.first, pose.count), changes);
	});
	if (same != to.poses.end()) {
		to.poses.push_back({same->first, same->count, drawn});
		return;
	}
	to.poses.push_back({to.changes.size(), changes.size(), drawn});
	to.changes.insert(to.changes.end(), changes.begin(), changes.end());
}

}  // namespace

Result<std::shared_ptr<const ZonePoses>> posesOf(const fs::Tree &tree, cache::Store *store, PoseCache &cache,
												 std::uint32_t model, Plays plays, const convert::Mesh &mesh,
												 std::span<const formats::TextureSet *const> sets,
												 std::span<const std::string> sources) {
	std::string key = std::to_string(model);
	for (const std::string &source : sources) {
		key += ' ' + source;
	}
	if (auto made = cache.find(key)) {
		return made;
	}
	std::vector<std::vector<std::uint8_t>> bytes;
	auto read = buildingAnimations(tree, model, bytes);
	if (!read) {
		return std::unexpected(read.error());
	}
	auto out = std::make_shared<ZonePoses>();
	ZoneBuilder builder(store);
	// Adds a round of `frames` poses.
	const auto addRound = [&](const formats::JointAnimation *joints, PoseOptions more, std::uint32_t frames) -> Result<void> {
		out->rounds.push_back({out->poses.size(), frames});
		for (std::uint32_t f = 0; f < frames; ++f) {
			more.srtFrame = more.patternFrame = f;
			if (auto added = builder.add(mesh, {0, 0, 0}, sets, sources, joints, model == kStillJoints ? 0 : f, std::nullopt, more);
				!added) {
				return added;
			}
			addPose(*out, builder.shape());
		}
		return {};
	};
	const formats::JointAnimation *joints = nullptr;
	PoseOptions all;
	std::uint32_t frames = 0;
	for (const BuildingAnimation &a : *read) {
		joints = a.joints ? &*a.joints : joints;
		all.srt = a.srt ? &*a.srt : all.srt;
		all.pattern = a.pattern ? &*a.pattern : all.pattern;
		frames = std::max(frames, a.frames());
	}
	if (frames == 0) {
		return std::unexpected(Error{"it has no animation"});
	}
	if (plays == Plays::Always || plays == Plays::Switch) {
		if (auto added = addRound(joints, all, frames); !added) {
			return std::unexpected(added.error());
		}
	} else {
		if (auto rest = addRound(nullptr, {}, 1); !rest) {
			return std::unexpected(rest.error());
		}
		for (const BuildingAnimation &a : *read) {
			if (auto added = addRound(a.joints ? &*a.joints : nullptr, a.pose(), a.frames()); !added) {
				return std::unexpected(added.error());
			}
		}
	}
	out->key = std::move(key);
	out->model = model;
	out->plays = plays;
	out->images = builder.images();
	out->changes.shrink_to_fit();
	cache.keep(out);
	return std::shared_ptr<const ZonePoses>(std::move(out));
}

}  // namespace pt::assets
