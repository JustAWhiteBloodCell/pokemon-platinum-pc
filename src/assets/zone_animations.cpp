#include "assets/zone_animations.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "rom/bytes.h"

namespace pt::assets {

namespace {

constexpr const char *kAnimationList = "arc/bm_anime_list.narc";
constexpr std::string_view kSrtTag = "BTA0", kPatternTag = "BTP0";
// Models whose entries say they run, and that something else starts (moving-models.md).
constexpr std::array<std::uint32_t, 3> kStarted{239, 240, 241};
// The model whose joints stand still while its textures move (moving-models.md).
constexpr std::uint32_t kStillJoints = 496;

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

bool movesByItself(const fs::Tree &tree, std::uint32_t model) {
	// An entry: a byte that is 1 where the model has animations, then one that is 0 where they run by themselves.
	constexpr std::size_t kHas = 0, kHow = 1;
	if (std::ranges::contains(kStarted, model)) {
		return false;
	}
	const auto entry = tree.member(kAnimationList, model);
	return entry && entry->size() > kHow && (*entry)[kHas] == 1 && (*entry)[kHow] == 0;
}

std::shared_ptr<const ZonePoses> PoseCache::find(const std::string &key) {
	const std::scoped_lock lock(mutex_);
	const auto found = made_.find(key);
	return found != made_.end() ? found->second : nullptr;
}

void PoseCache::keep(std::shared_ptr<const ZonePoses> poses) {
	const std::scoped_lock lock(mutex_);
	made_[poses->key] = std::move(poses);
}

Result<std::shared_ptr<const ZonePoses>> posesOf(const fs::Tree &tree, cache::Store *store, PoseCache &cache,
												 std::uint32_t model, const convert::Mesh &mesh,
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
	// All of its animations run at once.
	const formats::JointAnimation *joints = nullptr;
	PoseOptions more;
	std::uint32_t frames = 0;
	for (const BuildingAnimation &a : *read) {
		joints = a.joints ? &*a.joints : joints;
		more.srt = a.srt ? &*a.srt : more.srt;
		more.pattern = a.pattern ? &*a.pattern : more.pattern;
		frames = std::max(frames, a.frames());
	}
	if (frames == 0) {
		return std::unexpected(Error{"it has no animation"});
	}
	auto out = std::make_shared<ZonePoses>();
	ZoneBuilder builder(store);
	for (std::uint32_t f = 0; f < frames; ++f) {
		more.srtFrame = more.patternFrame = f;
		if (auto added = builder.add(mesh, {0, 0, 0}, sets, sources, joints, model == kStillJoints ? 0 : f, f, more); !added) {
			return std::unexpected(added.error());
		}
	}
	out->key = std::move(key);
	out->scene = builder.finish();
	const auto each = static_cast<std::uint32_t>(mesh.vertices.size());
	for (std::uint32_t f = 0; f < frames; ++f) {
		out->poses.push_back({f * each, each, {}});
	}
	for (const ZoneBatch &b : out->scene.batches) {
		out->poses.at(b.group.value_or(0)).batches.push_back(b);
	}
	cache.keep(out);
	return std::shared_ptr<const ZonePoses>(std::move(out));
}

}  // namespace pt::assets
