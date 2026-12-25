#include "sim/berries_watering.h"

#include <utility>

#include "sim/field_parts.h"

namespace pt::sim::berries {

namespace {

using script::Watering;
using script::WateringPhase;

// The can looks at the pad and the time every other frame.
constexpr std::uint16_t kPollFrames = 2;
// A step: 1/16 of a tile more every other frame, the last on frame 30, then the wait for the water.
constexpr std::uint16_t kSlideFrames = 2, kSlideLength = 32, kArrives = 30;
// The can's pictures: the first four go by during a step, the last three go round while the player stands.
constexpr std::uint16_t kStepPictureFrames = 8;
constexpr std::size_t kStepPictures = 4, kFirstStanding = 4;
constexpr std::uint8_t kSecondFrom = 8, kThirdFrom = 16;

void enter(Watering &can, WateringPhase phase) {
	can.phase = phase;
	can.frame = 0;
}

Facing behind(Facing way) {
	switch (way) {
	case Facing::Up: return Facing::Down;
	case Facing::Down: return Facing::Up;
	case Facing::Left: return Facing::Right;
	case Facing::Right: break;
	}
	return Facing::Left;
}

std::optional<Facing> asked(const FieldInput &pad) {
	return pad.dz < 0	? std::optional(Facing::Up)
		   : pad.dz > 0 ? std::optional(Facing::Down)
		   : pad.dx < 0 ? std::optional(Facing::Left)
		   : pad.dx > 0 ? std::optional(Facing::Right)
						: std::nullopt;
}

// Standing, on a frame that looks at the pad: a step, the end, or on standing.
Result<void> poll(Watering &can, FieldState &state, const FieldInput &pad, const RowEnds &ends) {
	const auto row = static_cast<Facing>(can.row);
	const auto way = asked(pad);
	bool over = can.frame >= script::kWateringIdle || way == behind(row);
	if (!over && (way == Facing::Left || way == Facing::Right)) {
		auto stopped = ends(*way);
		if (!stopped) {
			return std::unexpected(stopped.error());
		}
		over = *stopped;
		if (!over) {
			state.facing = *way;
			enter(can, WateringPhase::Stepping);
		}
	}
	if (over) {
		state.facing = row;
		enter(can, WateringPhase::Ending);
	}
	return {};
}

void slide(Watering &can, FieldState &state) {
	if (can.frame > kArrives) {
		return;
	}
	if (can.frame < kArrives) {
		state.motion = Motion::Walk;
		state.length = kSlideLength;
		state.frame = static_cast<std::uint16_t>((can.frame / kSlideFrames + 1) * kSlideFrames);
		return;
	}
	const auto [dx, dz] = field_parts::ahead(state.facing);
	state.x += dx;
	state.z += dz;
	state.motion = Motion::Stand;
	state.frame = state.length = 0;
	can.round = 0;
}

}  // namespace

Result<bool> waterFrame(Watering &can, FieldState &state, const FieldInput &pad, const RowEnds &ends) {
	if (!script::wateringHolds(can)) {
		return false;
	}
	const bool shows = can.phase == WateringPhase::Standing || can.phase == WateringPhase::Stepping;
	if (shows) {
		can.round = static_cast<std::uint8_t>((can.round + 1) % script::kWateringRound);
	}
	bool waters = false;
	switch (can.phase) {
	case WateringPhase::Opening:
		if (can.frame == 0) {
			can.row = static_cast<std::uint8_t>(state.facing);
		}
		waters = ++can.frame == script::kWateringOpens;
		break;
	case WateringPhase::Stepping:
		slide(can, state);
		waters = can.frame++ == script::kWateringStep - 1;
		break;
	case WateringPhase::Standing: ++can.frame; break;
	case WateringPhase::Ending: ++can.frame; return false;
	}
	if (waters) {
		enter(can, WateringPhase::Standing);
	}
	if (can.phase == WateringPhase::Standing && can.frame % kPollFrames == 0) {
		if (auto polled = poll(can, state, pad, ends); !polled) {
			return std::unexpected(polled.error());
		}
	}
	return waters;
}

std::optional<std::size_t> canPicture(const Watering &can) {
	constexpr std::uint16_t kShows = 3;
	if (can.phase == WateringPhase::Opening && can.frame < kShows) {
		return std::nullopt;
	}
	// The phase holds the next frame of a step, so the one drawn is the one before.
	if (can.phase == WateringPhase::Stepping && can.frame > 0 && can.frame <= kArrives) {
		return static_cast<std::size_t>((can.frame - 1) / kStepPictureFrames) % kStepPictures;
	}
	return kFirstStanding + (can.round >= kSecondFrom ? 1u : 0u) + (can.round >= kThirdFrom ? 1u : 0u);
}

}  // namespace pt::sim::berries
