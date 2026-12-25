// What a movement action has a body show at a Pokémon Center (docs/design/overworld-view.md, At a Pokémon Center).
#include <algorithm>

#include "apps/play_drawing.h"
#include "script/movement.h"

namespace pt::apps {

namespace {

constexpr std::uint16_t kBowAction = 100, kGiveAction = 102, kTakeAction = 104;

struct ActionNow {
	std::uint16_t code = 0;
	std::uint16_t frame = 0;  // of its repeat, from 1
};

// The movement action `object` is in, as sim plays it (field_move.cpp): a frame before the first, each repeat its own.
std::optional<ActionNow> actionNow(std::span<const sim::Scripted> moves, std::int32_t object) {
	const auto move = std::ranges::find_if(moves, [&](const sim::Scripted &m) { return m.object == object; });
	if (move == moves.end() || move->elapsed <= script::kMovementLead) {
		return std::nullopt;
	}
	std::uint32_t t = move->elapsed - script::kMovementLead;
	for (const script::MoveStep &step : move->steps) {
		const std::uint32_t each = script::action(step.action).value_or(script::Action{}).frames;
		if (each > 0 && t <= each * step.count) {
			return ActionNow{step.action, static_cast<std::uint16_t>((t - 1) % each + 1)};
		}
		t -= each * step.count;
	}
	return std::nullopt;
}

}  // namespace

std::optional<std::size_t> handOverPicture(std::span<const sim::Scripted> moves) {
	// The look's twelve: five of giving and the arms at rest, then five of taking back and the same rest. Each stays 8
	// frames, the first 6.
	constexpr std::size_t kMoving = 5, kRest = kMoving, kTaking = 6;
	constexpr std::uint16_t kEach = 8, kFirstLess = 1;
	const auto now = actionNow(moves, script::kPlayerObject);
	if (!now || (now->code != kGiveAction && now->code != kTakeAction)) {
		return kRest;
	}
	const std::size_t k = static_cast<std::size_t>(now->frame + kFirstLess) / kEach;
	return k >= kMoving ? kRest : now->code == kGiveAction ? k : kTaking + k;
}

std::optional<std::size_t> bowPicture(std::span<const sim::Scripted> moves, std::int32_t person, std::size_t pictures) {
	constexpr std::size_t kBow = 16;  // past the four of each way
	constexpr std::uint16_t kBowFrames = 16;
	const auto now = pictures == kBow + 1 ? actionNow(moves, person) : std::nullopt;
	return now && now->code == kBowAction && now->frame <= kBowFrames ? std::optional(kBow) : std::nullopt;
}

}  // namespace pt::apps
