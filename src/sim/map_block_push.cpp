#include <algorithm>

#include "sim/field_parts.h"
#include "sim/map_block.h"

// A push of the Veilstone Gym's bags, frame by frame (docs/re/map-blocks.md, A push's updates).
namespace pt::sim::map_block {
namespace {

constexpr std::int32_t kOneTile = 0x10000;
constexpr std::uint16_t kPushSound = 0x557, kSlideSound = 0x54C, kStopSound = 0x54D, kBreakSound = 0x62A;

// The push plays one update every 2 frames, update u in frame 1 + 2u.
constexpr std::uint16_t kUpdate = 2;
constexpr int updateOf(std::uint16_t frame) {
	return frame == 0 ? 0 : (frame - 1) / kUpdate;
}
constexpr std::uint16_t frameOf(int update) {
	return static_cast<std::uint16_t>(1 + kUpdate * update);
}

// The slide: for kRunUp updates the speed grows by kRunUpGain from kRunUpGain; it doubles once after the next move, and
// after update kFullFrom it is kFullSpeed.
constexpr int kRunUp = 30, kFullFrom = 36, kUpdatesPerTile = 8;
constexpr std::int32_t kRunUpGain = 0x44, kFullSpeed = kOneTile / kUpdatesPerTile;

// The swing's animation: its frames, and how many of them the slide's second part plays, however long it is, at a rate
// in 1/0x1000. A slide's starts a frame behind the updates and is over an update after it reaches its length; a wobble's
// starts with the push and is over with its last frame.
constexpr int kSwingFrames = 93, kSwingFramesDown = 96, kWobbleFrames = 54, kSlidingFrames = 13;
constexpr int kOneFrame = 0x1000;

// Past the swing the camera's walk back has kCameraSettles frames more.
constexpr std::uint8_t kCameraStaysUp = 3, kCameraStays = 4;
constexpr std::uint16_t kCameraFrom = 63, kCameraSettles = 4;
constexpr std::int32_t kCameraStep = kOneTile / 8, kCameraStepBack = kOneTile / 4;

// The stack breaks kStackBreaks frames after the bag stops beside it, and is gone kStackGone after.
constexpr std::uint16_t kStackBreaks = 8, kStackGone = 98;

int stopUpdate(const BagSlide &slide) {
	return kRunUp + kUpdatesPerTile * slide.tiles;
}

int swingFrames(const BagSlide &slide) {
	if (slide.tiles == 0) {
		return kWobbleFrames;
	}
	return static_cast<Facing>(slide.way) == Facing::Down ? kSwingFramesDown : kSwingFrames;
}

// The animation's place after `update`, in 1/0x1000 frames.
int swingAt(const BagSlide &slide, int update) {
	if (slide.tiles == 0) {
		return update * kOneFrame;
	}
	if (update <= kRunUp) {
		return std::max(update - 1, 0) * kOneFrame;
	}
	const int stop = stopUpdate(slide);
	const int rate = kSlidingFrames * kOneFrame / (kUpdatesPerTile * slide.tiles);
	return (kRunUp - 1) * kOneFrame + rate * (std::min(update, stop) - kRunUp) + std::max(update - stop, 0) * kOneFrame;
}

bool cameraGoes(const BagSlide &slide) {
	return slide.tiles > (static_cast<Facing>(slide.way) == Facing::Up ? kCameraStaysUp : kCameraStays);
}

// The stack on the tile past where the bag stopped, if one stands there.
std::vector<Person>::const_iterator stackPast(const FieldState &field, const BagSlide &slide) {
	const auto bag = std::ranges::find(field.people, slide.person, &Person::index);
	if (slide.tiles == 0 || slide.frame < slideEnds(slide.tiles) || bag == field.people.end()) {
		return field.people.end();
	}
	const auto [dx, dz] = field_parts::ahead(static_cast<Facing>(slide.way));
	return std::ranges::find_if(field.people, [&, dx = dx, dz = dz](const Person &p) {
		return isStack(p) && p.x == bag->x + dx && p.z == bag->z + dz;
	});
}

}  // namespace

std::uint16_t swingEnds(const BagSlide &slide) {
	if (slide.tiles == 0) {
		return frameOf(kWobbleFrames - 1);
	}
	int update = stopUpdate(slide);
	while (swingAt(slide, update - 1) < swingFrames(slide) * kOneFrame) {
		++update;
	}
	return frameOf(update);
}

std::uint16_t pushEnds(const BagSlide &slide) {
	const std::uint16_t swung = swingEnds(slide);
	if (!cameraGoes(slide)) {
		return swung;
	}
	const int back = slide.tiles * (kOneTile / kCameraStepBack) * kUpdate;
	return static_cast<std::uint16_t>(swung + back + kCameraSettles);
}

BagPose bagPose(const BagSlide &slide) {
	const int update = updateOf(slide.frame);
	const auto frame = static_cast<std::uint16_t>(std::min(swingAt(slide, update) / kOneFrame, swingFrames(slide) - 1));
	const std::int32_t whole = slide.tiles * kOneTile;
	if (slide.tiles == 0 || update >= stopUpdate(slide)) {
		return {whole, frame};
	}
	std::int32_t moved = 0, speed = kRunUpGain;
	for (int u = 1; u <= update; ++u) {
		moved += speed;
		speed = u <= kRunUp ? speed + kRunUpGain : u == kRunUp + 1 ? speed * 2 : u >= kFullFrom ? kFullSpeed : speed;
	}
	return {std::min(moved, whole), frame};
}

std::int32_t bagCamera(const BagSlide &slide) {
	if (!cameraGoes(slide)) {
		return 0;
	}
	const std::int32_t whole = slide.tiles * kOneTile;
	const std::uint16_t swung = swingEnds(slide);
	if (slide.frame > swung) {
		return std::max(whole - (slide.frame - swung) / kUpdate * kCameraStepBack, 0);
	}
	return std::min(std::max(slide.frame - kCameraFrom, 0) / kUpdate * kCameraStep, whole);
}

std::optional<BrokenStack> brokenStack(const FieldState &field) {
	if (!field.bagSlide || field.bagSlide->frame < slideEnds(field.bagSlide->tiles) + kStackBreaks) {
		return std::nullopt;
	}
	const BagSlide &slide = *field.bagSlide;
	const auto stack = stackPast(field, slide);
	if (stack == field.people.end()) {
		return std::nullopt;
	}
	return BrokenStack{stack->index,
					   static_cast<std::uint16_t>((slide.frame - slideEnds(slide.tiles) - kStackBreaks) / kUpdate)};
}

BagSounds slideFrame(FieldState &field) {
	BagSounds out;
	if (!field.bagSlide) {
		return out;
	}
	BagSlide &slide = *field.bagSlide;
	++slide.frame;
	const std::uint16_t stop = slideEnds(slide.tiles);
	if (slide.frame == frameOf(slide.tiles == 0 ? 0 : 1)) {
		out.started = {kPushSound};
	}
	if (slide.tiles > 0 && slide.frame == frameOf(kRunUp)) {
		out.started = {kSlideSound};
	}
	if (slide.tiles > 0 && slide.frame == stop) {
		out.stopped = kSlideSound;
		out.started = {kPushSound, kStopSound};
		const auto bag = std::ranges::find(field.people, slide.person, &Person::index);
		if (bag != field.people.end()) {
			const auto [dx, dz] = field_parts::ahead(static_cast<Facing>(slide.way));
			bag->x += dx * slide.tiles;
			bag->z += dz * slide.tiles;
		}
	}
	const auto stack = stackPast(field, slide);
	if (stack != field.people.end() && slide.frame == stop + kStackBreaks) {
		out.started = {kBreakSound};
	}
	if (stack != field.people.end() && slide.frame == stop + kStackGone) {
		field.people.erase(stack);
	}
	if (slide.frame >= pushEnds(slide)) {
		field.bagSlide.reset();
	}
	return out;
}

}  // namespace pt::sim::map_block
