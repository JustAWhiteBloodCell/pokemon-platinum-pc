// PlayDrawing's shadows under people (docs/design/overworld-view.md, Shadows).
#include <algorithm>
#include <cmath>

#include "apps/play_drawing.h"
#include "apps/play_parts.h"
#include "apps/play_shadow.h"
#include "sim/distortion_state.h"

namespace pt::apps {

namespace {

struct Kinds {
	std::uint8_t first = 0, last = 0;
	bool bridge = false;  // none only when not up on the bridge
};
// Grass; water, puddles and shallow water; a reflecting floor; more water; water and snow under bridges; snow, mud and
// marsh grass.
constexpr std::array<Kinds, 14> kShadowless{{{0x02, 0x03}, {0x10, 0x17}, {0x19, 0x19}, {0x1D, 0x1D}, {0x22, 0x22},
											 {0x2A, 0x2A}, {0x2C, 0x2C}, {0x50, 0x53}, {0x73, 0x73, true},
											 {0x75, 0x75, true}, {0x78, 0x78, true}, {0x7C, 0x7C, true}, {0xA1, 0xA5},
											 {0xA6, 0xA8}}};

// The Hearthome Gym's dark rooms, whose scripts run 369 (map-blocks.md, Kind 2), and the Underground.
constexpr std::array<std::uint16_t, 5> kDarkZones{2, 89, 90, 93, 95};

struct Hours {
	std::uint32_t until = 0;
	ShadowLook look;
};
constexpr std::array<Hours, 5> kLooks{{{4, {4, 0.875f, 0.875f}}, {10, {14, 1, 1}}, {17, {18, 1.25f, 1.25f}},
									   {20, {18, 1.25f, 1}}, {24, {8, 1.125f, 1}}}};

constexpr std::uint8_t kOpaque = 31;

}  // namespace

bool isShadowless(std::uint8_t behaviour, bool onBridge) {
	return std::ranges::any_of(kShadowless, [&](const Kinds &kinds) {
		return behaviour >= kinds.first && behaviour <= kinds.last && !(kinds.bridge && onBridge);
	});
}

bool isShadowlessZone(std::uint16_t zone) {
	return (zone >= sim::distortion::kFirstZone && zone <= sim::distortion::kLastZone) ||
		   std::ranges::find(kDarkZones, zone) != kDarkZones.end();
}

ShadowLook shadowAt(std::uint32_t hour) {
	const auto found = std::ranges::find_if(kLooks, [&](const Hours &hours) { return hour < hours.until; });
	return found == kLooks.end() ? kLooks.front().look : found->look;
}

ShadowLook easedShadow(const ShadowLook &from, const ShadowLook &to, std::uint64_t updates) {
	constexpr float kAlphaStep = 1.0f / 8, kSizeStep = 1.0f / 256;
	const auto toward = [&](float a, float b, float step) {
		const float most = step * static_cast<float>(updates);
		return a + std::clamp(b - a, -most, most);
	};
	return {toward(from.alpha, to.alpha, kAlphaStep), toward(from.width, to.width, kSizeStep),
			toward(from.depth, to.depth, kSizeStep)};
}

rom::Result<void> PlayDrawing::drawShadows(const sim::FieldState &state, const std::array<float, 3> &focus,
										   float radius) {
	if (isShadowlessZone(state.zone)) {
		return {};
	}
	constexpr std::uint32_t kStepsAnHour = formats::kLightDay / 24;
	// It eases to the hour's look while the field goes on, and has it at once in another zone or time.
	const ShadowLook wanted = shadowAt(time_ / kStepsAnHour);
	const bool goesOn = shadow_ && shadow_->zone == state.zone && shadow_->frame <= state.frames;
	const ShadowLook look = goesOn ? easedShadow(shadow_->look, wanted,
												 state.frames / kShadowEvery - shadow_->frame / kShadowEvery)
								   : wanted;
	shadow_ = ShownShadow{state.zone, state.frames, look};
	const float away = std::hypot(camera_.offset[0], camera_.offset[1], camera_.offset[2]);
	const auto none = [&](const std::array<std::int32_t, 2> &tile, bool onBridge) -> rom::Result<bool> {
		constexpr std::int64_t kBehaviourMask = 0xFF;
		auto permission = tiles_->permission(state.zone, tile[0], tile[1]);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		return *permission != sim::FieldWorld::none &&
			   isShadowless(static_cast<std::uint8_t>(*permission & kBehaviourMask), onBridge);
	};
	const auto draw = [&](const sim::Person &person, std::array<float, 3> at, bool onBridge) -> rom::Result<void> {
		if (std::max(std::fabs(at[0] - focus[0]), std::fabs(at[2] - focus[2])) > radius) {
			return {};
		}
		// It goes as a step onto such a tile begins, and is back when a step off one ends.
		for (const std::array<std::int32_t, 2> &tile : {std::array{person.x, person.z}, tileEntered(person)}) {
			auto hidden = none(tile, onBridge);
			if (!hidden) {
				return std::unexpected(hidden.error());
			}
			if (*hidden) {
				return {};
			}
		}
		auto frame = effectFrame(kShadowModel, {}, 0);
		if (!frame) {
			return std::unexpected(frame.error());
		}
		for (std::size_t k = 0; k < at.size(); ++k) {
			at[k] += kShadowPlace[k] + camera_.offset[k] / away * kShadowNearer;
		}
		addFrame(**frame, [&](render::Vertex v) {
			v.position = {at[0] + v.position[0] * look.width, at[1] + v.position[1], at[2] + v.position[2] * look.depth};
			v.color[3] = static_cast<std::uint8_t>(look.alpha * 255 / kOpaque);
			return v;
		}, batches_);
		return {};
	};
	for (const sim::Person &person : state.people) {
		if (!sim::drawn(person) || shadowless_.contains(person.look) || sim::coverOf(state, person)) {
			continue;
		}
		if (auto drawn = draw(person, focusOf(person), false); !drawn) {
			return drawn;
		}
	}
	if (state.unseen || sim::hiddenInWarp(state) || shadowless_.contains(playerLook_)) {
		return {};
	}
	return draw(asPerson(state), focusOf(state), state.onBridge);
}

}  // namespace pt::apps
