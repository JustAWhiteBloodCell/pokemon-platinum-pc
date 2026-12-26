// The zone's models that move by themselves (docs/re/moving-models.md): lamps, fountains, screens and the like.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "apps/play_drawing.h"
#include "apps/play_parts.h"
#include "script/sail.h"
#include "sim/field_motion.h"

namespace pt::apps {

namespace {

constexpr float kTile = 16;
constexpr std::uint64_t kPoseFrames = 2;
// The slopes' two tiles, and the round of the model that each starts, of which it plays so many poses (`ZonePoses::rounds`).
struct SlopeRound {
	std::int64_t behaviour = 0;
	std::size_t round = 0;
};
constexpr std::array<SlopeRound, 2> kSlopeRounds{{{0xDA, 1}, {0xD9, 2}}};
constexpr std::uint64_t kSlopePlays = 20;

// Whether a box of world space, `low` to `high`, may be in the picture: not all of it past one of its sides.
bool inView(const render::Matrix &view, const std::array<float, 3> &low, const std::array<float, 3> &high) {
	constexpr unsigned kCorners = 8, kSides = 6, kAll = (1u << kSides) - 1;
	unsigned past = kAll;
	for (unsigned corner = 0; corner < kCorners; ++corner) {
		std::array<float, 4> clip{};
		for (std::size_t row = 0; row < clip.size(); ++row) {
			clip[row] = view[12 + row];
			for (std::size_t k = 0; k < low.size(); ++k) {
				clip[row] += view[4 * k + row] * ((corner >> k & 1) != 0 ? high[k] : low[k]);
			}
		}
		const auto [x, y, z, w] = clip;
		past &= (x < -w ? 1u : 0) | (x > w ? 2u : 0) | (y < -w ? 4u : 0) | (y > w ? 8u : 0) | (z < 0 ? 16u : 0) |
				(z > w ? 32u : 0);
	}
	return past == 0;
}

}  // namespace

std::size_t switchFrame(std::uint32_t model, std::uint8_t level, const std::optional<script::WaterMove> &press,
						std::size_t frames) {
	const std::size_t last = frames == 0 ? 0 : frames - 1;
	const std::size_t in = press ? std::min<std::size_t>(press->elapsed / kPoseFrames, last) : last;
	const bool isPressed = level < script::kWaterSwitches.size() && script::kWaterSwitches[level] == model;
	return isPressed ? in : last - in;
}

void PlayDrawing::startField(const sim::FieldState &state, std::uint16_t grid) {
	const bool jumped = lastTile_ && std::max(std::abs(state.x - (*lastTile_)[0]), std::abs(state.z - (*lastTile_)[1])) > sim::kLeapTiles;
	if (left_ || lastGrid_ != grid || jumped || state.frames < started_) {
		started_ = state.frames;
	}
	if (started_ == state.frames) {
		for (Mover &mover : movers_) {
			mover.shakes.reset();
			mover.round = 0;
		}
	}
	left_ = false;
	lastGrid_ = grid;
	lastTile_ = {state.x, state.z};
}

std::size_t PlayDrawing::poseBytes() const {
	std::size_t out = 0;
	for (const auto &poses : poseCache_.held()) {
		out += poses->bytes();
	}
	return out;
}

rom::Result<void> PlayDrawing::stepOnSlope(const sim::FieldState &state) {
	// The frames of a step before the game looks at its tile.
	constexpr std::uint16_t kLooksAfter = 4;
	const std::array<std::int32_t, 2> onto = tileEntered(asPerson(state));
	const bool stepping = onto != std::array{state.x, state.z};
	if (steppedOn_ == onto || (stepping && state.frame < kLooksAfter)) {
		return {};
	}
	const bool first = !steppedOn_;
	steppedOn_ = onto;
	constexpr std::int64_t kBehaviourMask = 0xFF;
	auto permission = tiles_->permission(state.zone, onto[0], onto[1]);
	if (!permission) {
		return std::unexpected(permission.error());
	}
	const auto kind = std::ranges::find(kSlopeRounds, *permission & kBehaviourMask, &SlopeRound::behaviour);
	if (first || *permission == sim::FieldWorld::none || kind == kSlopeRounds.end()) {
		return {};
	}
	// The slope stands between its two tiles.
	const std::array<float, 2> middle{(static_cast<float>(onto[0]) + 0.5f) * kTile, (static_cast<float>(onto[1]) + 0.5f) * kTile};
	for (Mover &mover : movers_) {
		if (moverModels_[mover.model].poses->plays == assets::Plays::Slope && std::fabs(mover.at[0] - middle[0]) < kTile &&
			std::fabs(mover.at[2] - middle[1]) < kTile) {
			mover.round = kind->round;
			mover.since = state.frames;
		}
	}
	return {};
}

std::uint64_t PlayDrawing::movedFor(const sim::FieldState &state) const {
	return (state.frames - started_) / kPoseFrames;
}

rom::Result<std::size_t> PlayDrawing::poseOf(const sim::FieldState &state, Mover &mover) {
	const assets::ZonePoses &poses = *moverModels_[mover.model].poses;
	const std::uint64_t frame = movedFor(state);
	const auto looped = [&](std::size_t round) {
		const bool isThere = round < poses.rounds.size() && poses.rounds[round].count > 0;
		const assets::ZonePoses::Round &r = poses.rounds[isThere ? round : 0];
		return r.first + static_cast<std::size_t>(frame % r.count);
	};
	switch (poses.plays) {
	case assets::Plays::Always:
		return looped(0);
	case assets::Plays::Switch:
		return poses.rounds[0].first + switchFrame(poses.model, switchLevel_.value_or(script::kStartingWaterLevel),
												   switchPress_, poses.rounds[0].count);
	case assets::Plays::Tree: {
		const bool stops = mover.shakes.value_or(0) != 0 && std::ranges::contains(trees_, 0, &TreeShake::kind);
		if (!mover.shakes || stops) {
			auto zone = tiles_->zoneAt(state.zone, static_cast<std::int32_t>(std::floor(mover.at[0] / kTile)),
									   static_cast<std::int32_t>(std::floor(mover.at[2] / kTile)));
			if (!zone) {
				return std::unexpected(zone.error());
			}
			const auto shaking = std::ranges::find(trees_, *zone, &TreeShake::zone);
			if (!mover.shakes || (shaking != trees_.end() && shaking->kind == 0)) {
				mover.shakes = shaking != trees_.end() ? shaking->kind : std::uint8_t{0};
			}
		}
		return looped(*mover.shakes);
	}
	case assets::Plays::Bridge: {
		const auto open = shownSail_ ? script::sailBridge(*shownSail_) : std::nullopt;
		return open && poses.rounds[1].count > 0 ? poses.rounds[1].first + std::min<std::size_t>(*open, poses.rounds[1].count - 1)
												 : poses.rounds[0].first;
	}
	case assets::Plays::Slope: {
		const std::uint64_t played = (state.frames - mover.since) / kPoseFrames;
		if (mover.round == 0 || mover.round >= poses.rounds.size() || played >= kSlopePlays ||
			played >= poses.rounds[mover.round].count) {
			mover.round = 0;
			return poses.rounds[0].first;
		}
		return poses.rounds[mover.round].first + static_cast<std::size_t>(played);
	}
	}
	return std::size_t{0};
}

std::array<float, 3> PlayDrawing::placeOf(const sim::FieldState &state, const Mover &mover) const {
	const script::SailProp *prop = shownSail_ && !script::sailArrived(*shownSail_) ? script::sailProp(shownSail_->kind) : nullptr;
	const auto within = [](float at, std::int32_t from, const std::array<std::int32_t, 2> &area) {
		const auto tile = static_cast<std::int32_t>(std::floor(at / kTile));
		return tile >= from + area[0] && tile <= from + area[1];
	};
	if (prop == nullptr || moverModels_[mover.model].poses->model != prop->model || !within(mover.at[0], state.x, prop->x) ||
		!within(mover.at[2], state.z, prop->z)) {
		return mover.at;
	}
	std::array<float, 3> at = parts::units(script::sailShift(*shownSail_));
	for (std::size_t k = 0; k < at.size(); ++k) {
		at[k] += mover.at[k];
	}
	return at;
}

void PlayDrawing::drawPose(const MoverModel &model, std::size_t shown, const std::array<float, 3> &at) {
	const assets::ZonePoses &poses = *model.poses;
	const assets::ZonePoses::Pose &pose = poses.poses[shown];
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	poses.eachVertex(pose, [&](const assets::ZoneVertex &v) {
		const auto [x, y, z] = v.position;
		vertices_.push_back({{x + at[0], y + at[1], z + at[2]},
							 assets::isLit(v) ? assets::lit(v, light_, light_.onZone) : v.color, v.uv});
	});
	const assets::ZonePoses::Shape &shape = poses.shapes[pose.shape];
	for (const assets::ZoneBatch &b : shape.batches) {
		const auto first = static_cast<std::uint32_t>(indices_.size());
		for (std::uint32_t i = b.first; i < b.first + b.count; ++i) {
			indices_.push_back(shape.indices[i] + base);
		}
		const render::Texture *texture = b.image ? model.textures[*b.image].get() : nullptr;
		// What is not translucent goes before the zone's water, as the DS draws it.
		(b.translucent ? batches_ : reflections_)
			.push_back({first, b.count, {texture, b.blend ? render::Blend::Mix : render::Blend::None, b.polygonId, b.fogged}});
	}
}

rom::Result<void> PlayDrawing::drawMovers(const sim::FieldState &state, const render::Matrix &view) {
	if (auto stepped = stepOnSlope(state); !stepped) {
		return stepped;
	}
	moversInView_ = 0;
	for (Mover &mover : movers_) {
		const MoverModel &model = moverModels_[mover.model];
		const assets::ZonePoses &poses = *model.poses;
		const std::array<float, 3> at = placeOf(state, mover);
		std::array<float, 3> low = poses.low, high = poses.high;
		for (std::size_t k = 0; k < low.size(); ++k) {
			low[k] += at[k];
			high[k] += at[k];
		}
		if (!inView(view, low, high)) {
			continue;
		}
		++moversInView_;
		const auto shown = poseOf(state, mover);
		if (!shown) {
			return std::unexpected(shown.error());
		}
		drawPose(model, *shown, at);
	}
	return {};
}

float leapHeight(std::uint16_t frame) {
	static constexpr float heights[] = {4,	6,	6,	8,	10, 10, 11, 12, 12, 12, 12, 12,
										11, 11, 10, 9,	9,	8,	8,	6,	4,	4,	0,	0};
	const std::size_t pair = frame / 2u;  // frame 0 is the hop's first
	return pair < std::size(heights) ? heights[pair] : 0;
}

}  // namespace pt::apps
