#include <algorithm>
#include <cmath>

#include "apps/play_drawing.h"
#include "apps/play_parts.h"
#include "assets/zone.h"

// The Veilstone Gym's bags and stacks (docs/re/map-blocks.md, What draws them): people with no sprite, a model on each.

namespace pt::apps {

namespace {

namespace map_block = sim::map_block;

// Members of the field effects' archive: the bag that moves, the stack and the stack as it breaks with its four
// animations; the bag's swings, a push only swinging it and a slide, by the way it is pushed (a Facing).
constexpr std::uint32_t kBag = 0x71, kStack = 0x72, kBreaking = 0x70;
constexpr std::array<std::uint32_t, 4> kBreakingMoves{0xBE, 0xC3, 0xC4, 0xA8};
constexpr std::array<std::uint32_t, 4> kWobbles{0xB7, 0xB6, 0xB9, 0xB8}, kSlides{0xBB, 0xBA, 0xBD, 0xBC};
constexpr float kAbove = 6;       // over the ground, in model units
constexpr float kTileUnits = 16;  // a tile's side

}  // namespace

rom::Result<const PlayDrawing::Frame *> PlayDrawing::effectFrame(std::uint32_t model,
																 std::span<const std::uint32_t> animations,
																 std::size_t at, bool loops) {
	const std::uint32_t key = animations.empty() ? model : animations.front();
	auto found = effectFrames_.find(key);
	if (found == effectFrames_.end()) {
		auto scene = assets::loadPosedModel(tree_, store_, kSurfArchive, model, animations);
		auto frames = scene ? framesOfGroups(*scene) : std::unexpected(scene.error());
		if (!frames || frames->empty()) {
			return std::unexpected(rom::Error{"the field effects' model " + std::to_string(key) + ": " +
											  (frames ? std::string("no frames") : frames.error().message)});
		}
		found = effectFrames_.emplace(key, std::move(*frames)).first;
	}
	const std::size_t count = found->second.size();
	return &found->second[loops ? at % count : std::min(at, count - 1)];
}

rom::Result<void> PlayDrawing::drawBags(const sim::FieldState &state, const std::array<float, 3> &focus, float radius) {
	const auto broken = map_block::brokenStack(state);
	for (const sim::Person &person : state.people) {
		if (person.look != map_block::kBagLook || person.hidden) {
			continue;
		}
		auto at = focusOf(person);
		rom::Result<const Frame *> frame = nullptr;
		if (map_block::isStack(person)) {
			frame = broken && broken->person == person.index ? effectFrame(kBreaking, kBreakingMoves, broken->frame)
															 : effectFrame(kStack, {}, 0);
		} else if (state.bagSlide && state.bagSlide->person == person.index) {
			const map_block::BagSlide &slide = *state.bagSlide;
			const map_block::BagPose pose = map_block::bagPose(slide);
			const auto way = static_cast<sim::Facing>(slide.way);
			// The person is on the slide's first tile until it stops, then on its last.
			const std::int32_t from = slide.frame < map_block::slideEnds(slide.tiles) ? 0 : slide.tiles * 0x10000;
			const float along = static_cast<float>(pose.moved - from) / 0x10000 * kTileUnits;
			at[0] += way == sim::Facing::Left ? -along : way == sim::Facing::Right ? along : 0;
			at[2] += way == sim::Facing::Up ? -along : way == sim::Facing::Down ? along : 0;
			const std::array<std::uint32_t, 1> swing{(slide.tiles == 0 ? kWobbles : kSlides).at(slide.way)};
			frame = effectFrame(kBag, swing, pose.frame);
		} else {
			frame = effectFrame(kBag, {}, 0);
		}
		if (!frame) {
			return std::unexpected(frame.error());
		}
		if (std::max(std::fabs(at[0] - focus[0]), std::fabs(at[2] - focus[2])) > radius) {
			continue;
		}
		addFrame(**frame, [&](render::Vertex v) {
			v.position[0] += at[0];
			v.position[1] += at[1] + kAbove;
			v.position[2] += at[2];
			return v;
		}, batches_);
	}
	return {};
}

}  // namespace pt::apps
