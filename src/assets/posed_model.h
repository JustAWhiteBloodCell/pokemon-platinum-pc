#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "assets/model_parts.h"
#include "formats/model_animation.h"

namespace pt::assets {

// A model file wearing its own textures with animations of the same archive, posed a frame at a time: for long
// animations, or ones that run at their own pace. Images are made once and kept.
class PosedModel {
public:
	// `animations` are members of `archive`, told apart by their tags, at most one of each kind: joints (BCA0),
	// material (BMA0), texture SRT (BTA0), texture pattern (BTP0) and node visibility (BVA0).
	[[nodiscard]] static Result<PosedModel> load(const fs::Tree &tree, cache::Store *store, const std::string &archive,
												 std::uint32_t model, std::span<const std::uint32_t> animations);
	// The frames of each animation, in the order of `animations`.
	const std::vector<std::uint16_t> &frames() const { return frames_; }
	// The model at the origin with each animation at its frame (0 past `at`), without images: batches name images() by
	// place.
	[[nodiscard]] Result<ZoneScene> pose(std::span<const std::uint32_t> at);
	const std::vector<ZoneImage> &images() const { return builder_.images(); }
	// Adds the pose to another builder's scene as `group`, billboard nodes facing `view`.
	[[nodiscard]] Result<void> addTo(ZoneBuilder &builder, std::span<const std::uint32_t> at,
									 std::optional<std::uint32_t> group = std::nullopt,
									 const convert::ViewAxes *view = nullptr) const;

private:
	enum class Kind : std::uint8_t { Joints, Material, Srt, Pattern, Visibility };
	explicit PosedModel(cache::Store *store) : builder_(store) {}
	Result<void> read(std::uint32_t member, std::vector<std::uint8_t> bytes);

	convert::Mesh mesh_;
	Set set_;
	std::vector<std::vector<std::uint8_t>> files_;  // the animations view them
	std::vector<Kind> kinds_;
	std::vector<std::uint16_t> frames_;
	std::optional<formats::JointAnimation> joints_;
	std::optional<formats::MaterialAnimation> material_;
	std::optional<formats::TextureSrtAnimation> srt_;
	std::optional<formats::TexturePatternAnimation> pattern_;
	std::optional<formats::VisibilityAnimation> visibility_;
	ZoneBuilder builder_;
};

}  // namespace pt::assets
