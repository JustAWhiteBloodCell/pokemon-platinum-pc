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
	return take(Kind::Pictures, pictures_, formats::PictureKeys::readFile(file));
}

Result<PosedModel> PosedModel::load(const fs::Tree &tree, cache::Store *store, const std::string &archive,
									std::uint32_t model, std::span<const std::uint32_t> animations) {
	const auto memberFile = [&](std::uint32_t member) -> Result<MemberFile> {
		auto bytes = tree.member(archive, member);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		return MemberFile{member, std::vector<std::uint8_t>(bytes->begin(), bytes->end())};
	};
	auto body = memberFile(model);
	if (!body) {
		return std::unexpected(body.error());
	}
	std::vector<MemberFile> worn;
	for (const std::uint32_t member : animations) {
		auto file = memberFile(member);
		if (!file) {
			return std::unexpected(file.error());
		}
		worn.push_back(std::move(*file));
	}
	return of(store, std::move(*body), std::move(worn));
}

Result<PosedModel> PosedModel::of(cache::Store *store, MemberFile model, std::vector<MemberFile> animations) {
	PosedModel out(store);
	auto mesh = meshOf(store, model.bytes, false);
	if (!mesh) {
		return std::unexpected(Error{"model " + std::to_string(model.member) + ": " + mesh.error().message});
	}
	out.mesh_ = std::move(*mesh);
	const auto wear = [&out](MemberFile &from) -> Result<void> {
		if (auto read = readSet(out.set_, std::move(from.bytes)); !read) {
			return std::unexpected(Error{"the textures of " + std::to_string(from.member) + ": " + read.error().message});
		}
		return {};
	};
	const auto isTextures = [](const MemberFile &file) {
		constexpr std::string_view kTextureSet = "BTX0";
		return file.bytes.size() >= kTextureSet.size() &&
			   std::equal(kTextureSet.begin(), kTextureSet.end(), file.bytes.begin());
	};
	const auto textures = std::ranges::find_if(animations, isTextures);
	if (auto worn = wear(textures != animations.end() ? *textures : model); !worn) {
		return std::unexpected(worn.error());
	}
	out.files_.reserve(animations.size());
	for (auto file = animations.begin(); file != animations.end(); ++file) {
		if (file == textures) {
			continue;
		}
		if (auto read = out.read(file->member, std::move(file->bytes)); !read) {
			return std::unexpected(read.error());
		}
	}
	return out;
}

Result<convert::Mesh> PosedModel::wearing(std::uint32_t frame) const {
	const std::vector<formats::PictureKeys::Key> &keys = pictures_->keys();
	formats::PictureKeys::Key key = pictures_->at(frame);
	// A last key may only end the round: the splash's (fldeff.narc 170) names a fourth picture of three.
	if (keys.size() > 1 && key == keys.back() && key.texture >= set_.set->textures().size()) {
		key = keys[keys.size() - 2];
	}
	if (key.texture >= set_.set->textures().size() || key.palette >= set_.set->palettes().size()) {
		return std::unexpected(Error{"picture " + std::to_string(key.texture) + " is not in the texture set"});
	}
	convert::Mesh mesh = mesh_;
	for (convert::MeshMaterial &material : mesh.materials) {
		if (!material.texture.empty()) {
			material.texture = set_.set->textures()[key.texture].name;
			material.palette = set_.set->palettes()[key.palette].name;
		}
	}
	return mesh;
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
	const auto add = [&](const convert::Mesh &mesh) {
		const formats::JointAnimation *joints = joints_ ? &*joints_ : nullptr;
		return builder.add(mesh, {0, 0, 0}, sets, sources, joints, frameOf(Kind::Joints), group, more);
	};
	if (!pictures_) {
		return add(mesh_);
	}
	const auto mesh = wearing(frameOf(Kind::Pictures));
	return mesh ? add(*mesh) : std::unexpected(mesh.error());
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
