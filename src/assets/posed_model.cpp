#include "assets/posed_model.h"

#include <algorithm>
#include <string_view>

namespace pt::assets {

Result<void> PosedModel::read(std::uint32_t member, std::vector<std::uint8_t> bytes) {
	constexpr std::size_t kTagBytes = 4;
	files_.push_back(std::move(bytes));
	const std::vector<std::uint8_t> &file = files_.back();
	const std::string tag(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(std::min(file.size(), kTagBytes)));
	const auto take = [&](Kind kind, auto &into, auto result) -> Result<void> {
		if (!result) {
			return std::unexpected(Error{"animation " + std::to_string(member) + ": " + result.error().message});
		}
		into = std::move(*result);
		kinds_.push_back(kind);
		frames_.push_back(into->frames());
		return {};
	};
	if (tag == "BCA0") {
		return take(Kind::Joints, joints_, formats::JointAnimation::readFile(file));
	}
	if (tag == "BMA0") {
		return take(Kind::Material, material_, formats::MaterialAnimation::readFile(file));
	}
	if (tag == "BTA0") {
		return take(Kind::Srt, srt_, formats::TextureSrtAnimation::readFile(file));
	}
	if (tag == "BTP0") {
		return take(Kind::Pattern, pattern_, formats::TexturePatternAnimation::readFile(file));
	}
	if (tag == "BVA0") {
		return take(Kind::Visibility, visibility_, formats::VisibilityAnimation::readFile(file));
	}
	return std::unexpected(Error{"animation " + std::to_string(member) + ": not a kind of model animation"});
}

Result<PosedModel> PosedModel::load(const fs::Tree &tree, cache::Store *store, const std::string &archive,
									std::uint32_t model, std::span<const std::uint32_t> animations) {
	auto bytes = tree.member(archive, model);
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	PosedModel out(store);
	auto mesh = meshOf(store, *bytes, false);
	if (!mesh) {
		return std::unexpected(Error{"model " + std::to_string(model) + ": " + mesh.error().message});
	}
	out.mesh_ = std::move(*mesh);
	if (auto read = readSet(out.set_, std::vector<std::uint8_t>(bytes->begin(), bytes->end())); !read) {
		return std::unexpected(Error{"model " + std::to_string(model) + "'s textures: " + read.error().message});
	}
	out.files_.reserve(animations.size());
	for (const std::uint32_t member : animations) {
		auto file = tree.member(archive, member);
		if (!file) {
			return std::unexpected(file.error());
		}
		if (auto read = out.read(member, std::vector<std::uint8_t>(file->begin(), file->end())); !read) {
			return std::unexpected(read.error());
		}
	}
	return out;
}

Result<void> PosedModel::addTo(ZoneBuilder &builder, std::span<const std::uint32_t> at,
							   std::optional<std::uint32_t> group, const convert::ViewAxes *view) const {
	const auto frameOf = [&](Kind kind) -> std::uint32_t {
		const auto found = std::ranges::find(kinds_, kind);
		const auto slot = static_cast<std::size_t>(found - kinds_.begin());
		return found != kinds_.end() && slot < at.size() ? at[slot] : 0;
	};
	const formats::TextureSet *sets[] = {&*set_.set};
	const std::string sources[] = {set_.source};
	PoseOptions more{material_ ? &*material_ : nullptr, srt_ ? &*srt_ : nullptr, pattern_ ? &*pattern_ : nullptr, view,
					 visibility_ ? &*visibility_ : nullptr};
	more.materialFrame = frameOf(Kind::Material);
	more.srtFrame = frameOf(Kind::Srt);
	more.patternFrame = frameOf(Kind::Pattern);
	more.visibilityFrame = frameOf(Kind::Visibility);
	return builder.add(mesh_, {0, 0, 0}, sets, sources, joints_ ? &*joints_ : nullptr, frameOf(Kind::Joints), group, more);
}

Result<ZoneScene> PosedModel::pose(std::span<const std::uint32_t> at) {
	if (auto added = addTo(builder_, at); !added) {
		return std::unexpected(added.error());
	}
	return builder_.shape();
}

Result<ZoneScene> loadPosedModel(const fs::Tree &tree, cache::Store *store, const std::string &archive,
								 std::uint32_t model, std::optional<std::uint32_t> animation) {
	std::vector<std::uint32_t> animations;
	if (animation) {
		animations.push_back(*animation);
	}
	return loadPosedModel(tree, store, archive, model, animations);
}

Result<ZoneScene> loadPosedModel(const fs::Tree &tree, cache::Store *store, const std::string &archive,
								 std::uint32_t model, std::span<const std::uint32_t> animations,
								 const convert::ViewAxes *view) {
	auto posed = PosedModel::load(tree, store, archive, model, animations);
	if (!posed) {
		return std::unexpected(posed.error());
	}
	std::uint32_t frames = 1;
	for (const std::uint16_t n : posed->frames()) {
		frames = std::max<std::uint32_t>(frames, n);
	}
	ZoneBuilder builder(store);
	for (std::uint32_t k = 0; k < frames; ++k) {
		const std::vector<std::uint32_t> at(animations.size(), k);
		if (auto added = posed->addTo(builder, at, k, view); !added) {
			return std::unexpected(added.error());
		}
	}
	return builder.finish();
}

}  // namespace pt::assets
