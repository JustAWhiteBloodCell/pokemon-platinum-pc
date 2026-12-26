// Where play stands the player as it starts from a battery save (docs/design/map-blocks.md, In a save).

#include <algorithm>
#include <cstdlib>

#include "apps/play.h"
#include "script/map_block_bytes.h"
#include "sim/field_parts.h"
#include "sim/map_block.h"

namespace pt::apps {
namespace {

using script::MapBlockKind;

// The kinds that decide which tiles of the zone can be stood on: without the block, the saved tile may be a wall.
bool decidesFloor(MapBlockKind kind) {
	return kind == MapBlockKind::Water || kind == MapBlockKind::Canalave || kind == MapBlockKind::Veilstone ||
		   kind == MapBlockKind::Walkways;
}

// Whether the player stands on a floor of the Canalave Gym, on a tile its walls leave free.
bool onGymFloor(const sim::map_block::Canalave &gym, const sim::FieldState &state) {
	constexpr std::int32_t kFloor = static_cast<std::int32_t>(sim::map_block::kFloorTiles) * sim::FieldWorld::kTileUnits;
	return state.y >= 0 && state.y % kFloor == 0 && !sim::map_block::blocks(gym, state.y, state.x, state.z);
}

// Whether the player stands on the zone's lift, where it is: the ground there is the lower floor's.
bool onLift(const script::ScriptState &scripts, std::int32_t y) {
	return scripts.rideLift &&
		   y == std::int32_t{script::kLifts[scripts.rideLift->row].height[scripts.rideLift->floor]} * (sim::FieldWorld::kTileUnits / 16);
}

}  // namespace

rom::Result<void> Game::startPlace(bool enters) {
	if (enters) {
		return enterZone(state_, scripts_);
	}
	const MapBlockKind kind = script::mapBlockKindOf(state_.zone);
	if (kind == MapBlockKind::Distortion) {
		return {};  // its ground is not in the map, and its own word of the block is not kept (distortion-world.md)
	}
	const std::int32_t saved = startSave_->height;
	bool stands = script::takeMapBlock(scripts_, state_.zone, startSave_->specialSlot) || kind == MapBlockKind::None;
	if (stands && kind == MapBlockKind::Canalave) {
		state_.y = saved;
		stands = canalave_ && onGymFloor(*canalave_, state_);
	} else if (stands && onLift(scripts_, saved)) {
		state_.y = saved;
	} else if (auto ground = world_->height(state_.zone, state_.x, state_.z, saved); !ground) {
		return std::unexpected(ground.error());
	} else if (*ground != sim::FieldWorld::noHeight) {
		state_.y = static_cast<std::int32_t>(*ground);
	}
	if (stands) {
		return world_->followGround(state_, state_);
	}
	// A save without its zone's block, as play wrote them before it kept the block, or one whose values do not fit: the
	// zone is entered again, at its door where the saved tile may be out of reach.
	script::emptyMapBlock(scripts_);
	if (decidesFloor(kind)) {
		// The way in is the warp to the zone the player came from; the first where none leads there.
		auto door = world_->warp(state_.zone, 0);
		for (std::int64_t n = 1; door && door->zone != state_.previousZone; ++n) {
			auto next = world_->warp(state_.zone, n);
			if (!next) {
				door = world_->warp(state_.zone, 0);
				break;
			}
			door = next;
		}
		if (!door) {
			return std::unexpected(door.error());
		}
		auto ground = sim::field_parts::arrivalHeight(*world_, state_.zone, door->x, door->z);
		if (!ground) {
			return std::unexpected(ground.error());
		}
		state_.x = door->x;
		state_.z = door->z;
		state_.y = *ground;
		state_.facing = sim::Facing::Up;
	}
	if (auto entered = enterZone(state_, scripts_); !entered) {
		return entered;
	}
	return world_->followGround(state_, state_);
}

}  // namespace pt::apps
