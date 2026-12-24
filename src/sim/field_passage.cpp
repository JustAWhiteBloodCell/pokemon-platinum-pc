#include "sim/field_passage.h"

#include <algorithm>

#include "script/state_requests.h"
#include "sim/field.h"
#include "sim/field_parts.h"

namespace pt::sim {

using field_parts::ahead;

namespace {

constexpr std::uint16_t kLeaveSound = 1539, kEscalatorSound = 1557;
// The tiles at the side of stairs, by the way that takes them (scripts/field/step.lua's EXITS), and the escalators'.
constexpr std::uint8_t kStairsRight = 0x5E, kStairsLeft = 0x5F, kEscalatorTurns = 0x6A, kEscalatorKeeps = 0x6B;
constexpr std::int64_t kBehaviour = 0xFF;

// What a zone is to a warp, by its header's map type.
enum class Place { Outdoors, Cave, Indoors };
Place placeOf(std::uint16_t zoneFlags) {
	constexpr std::uint16_t kTypeMask = 0x7F, kOutdoorFirst = 1, kOutdoorLast = 2, kCave = 3;
	const std::uint16_t type = zoneFlags & kTypeMask;
	return type >= kOutdoorFirst && type <= kOutdoorLast ? Place::Outdoors : type == kCave ? Place::Cave : Place::Indoors;
}

PassageKind kindBetween(Place from, Place to) {
	if (from == Place::Indoors) {
		return to == Place::Indoors ? PassageKind::Plain : PassageKind::Outdoors;
	}
	if (from == Place::Outdoors) {
		return to == Place::Cave ? PassageKind::IntoCave : PassageKind::Plain;
	}
	return to == Place::Outdoors ? PassageKind::OutOfCave : PassageKind::Plain;
}

// The frame on which a door the player went in at begins to shut.
std::uint16_t doorShuts(std::uint16_t model) { return static_cast<std::uint16_t>(doorMoves(model) + kDoorWalkFrames); }

bool leavesByWalk(const Passage &p) {
	return p.kind == PassageKind::Stairs || (p.kind == PassageKind::Door && p.door);
}

// The player's walk of `length` frames, `done` of them gone: the animation counter steps on its odd frames.
void walkOn(FieldState &s, std::uint16_t done, std::uint16_t length) {
	constexpr std::uint8_t kWalkSequence = 16;
	s.motion = Motion::Walk;
	s.frame = done;
	s.length = length;
	if (done % 2 == 1) {
		s.cycle = static_cast<std::uint8_t>((s.cycle + 1) % kWalkSequence);
	}
}

std::uint16_t kindWalkFrames(PassageKind kind) {
	return kind == PassageKind::Stairs ? kStairsWalkFrames : kArrivalWalkFrames;
}

// Its end: a tile on, standing on a whole half of the walk sequence.
Result<void> walkEnds(FieldState &s, FieldWorld &world) {
	constexpr std::uint8_t kStride = 8;
	const auto [dx, dz] = ahead(s.facing);
	s.motion = Motion::Stand;
	s.frame = s.length = 0;
	s.cycle = static_cast<std::uint8_t>(s.cycle / kStride * kStride);
	s.x += dx;
	s.z += dz;
	auto ground = world.height(s.zone, s.x, s.z, s.y);
	if (!ground) {
		return std::unexpected(ground.error());
	}
	if (*ground != FieldWorld::noHeight) {
		s.y = static_cast<std::int32_t>(*ground);
	}
	return {};
}

Result<std::uint8_t> behaviourAt(const FieldState &s, FieldWorld &world) {
	auto permission = world.permission(s.zone, s.x, s.z);
	if (!permission) {
		return std::unexpected(permission.error());
	}
	return static_cast<std::uint8_t>(*permission == FieldWorld::none ? 0 : *permission & kBehaviour);
}

}  // namespace

std::uint16_t doorMoves(std::uint16_t model) { return static_cast<std::uint16_t>(2 * script::doorPoses(model)); }

std::uint16_t fadeStart(const Passage &p) {
	if (!leavesByWalk(p)) {
		return 0;
	}
	return p.door ? static_cast<std::uint16_t>(doorShuts(*p.door) + doorMoves(*p.door)) : kStairsWalkFrames;
}

std::uint16_t walkStart(const Passage &p) {
	return p.kind == PassageKind::Stairs ? 0 : p.kind == PassageKind::OutOfCave ? kCaveShown : kArrivalWalk;
}

std::uint16_t walkEnd(const Passage &p) {
	return static_cast<std::uint16_t>(walkStart(p) + (p.walks ? kindWalkFrames(p.kind) : 0));
}

std::uint16_t passageEnd(const Passage &p) {
	if (!p.arriving) {
		return static_cast<std::uint16_t>(fadeStart(p) + kLeaveFrames);
	}
	return p.walks ? std::max(walkEnd(p), kPassageFadeFrames) : kPassageFadeFrames;
}

bool hiddenInPassage(const Passage &p) {
	if (!p.arriving) {
		return p.kind == PassageKind::OutOfCave || (p.kind == PassageKind::Door && p.door && p.elapsed >= doorShuts(*p.door));
	}
	return p.walks && p.kind != PassageKind::Stairs &&
		   p.elapsed < (p.kind == PassageKind::OutOfCave ? kCaveShown : kArrivalShown);
}

bool passing(const FieldState &state) { return state.passage || state.doorExit; }

std::optional<std::uint16_t> warpSound(const FieldState &state) {
	if (state.doorExit) {
		// The door opens as the player arrives, and closes behind them (field-movement.md, Out of a door).
		const DoorExit &exit = *state.doorExit;
		return exit.elapsed == 0			 ? script::doorSound(exit.model, script::kDoorOpens)
			   : exit.elapsed == kExitClose ? script::doorSound(exit.model, script::kDoorCloses)
											 : std::nullopt;
	}
	if (!state.passage) {
		return std::nullopt;
	}
	const Passage &p = *state.passage;
	if (p.arriving) {
		return p.kind == PassageKind::Escalator && p.elapsed == 0 ? std::optional(kEscalatorSound) : std::nullopt;
	}
	if (p.kind == PassageKind::Door && p.door) {
		return p.elapsed == 0			  ? script::doorSound(*p.door, script::kDoorOpens)
			   : p.elapsed == doorShuts(*p.door) ? script::doorSound(*p.door, script::kDoorCloses)
										  : std::nullopt;
	}
	if (p.elapsed != fadeStart(p) || p.kind == PassageKind::Door) {
		return std::nullopt;
	}
	return p.kind == PassageKind::Escalator ? kEscalatorSound : kLeaveSound;
}

std::optional<Cover> passageCover(const FieldState &state) {
	if (!state.passage) {
		return std::nullopt;
	}
	const Passage &p = *state.passage;
	const std::uint16_t from = p.arriving ? 0 : fadeStart(p);
	if (p.elapsed < from) {
		return std::nullopt;
	}
	const int done = std::min<int>((p.elapsed - from) / kPassageStepFrames, kPassageFadeSteps);
	Cover out{CoverShape::Even, p.arriving, p.kind == PassageKind::OutOfCave, static_cast<std::uint8_t>(done)};
	if (done == (p.arriving ? kPassageFadeSteps : 0)) {
		return std::nullopt;
	}
	if (p.kind == PassageKind::IntoCave && !p.arriving) {
		out.shape = CoverShape::Circle;
	} else if (p.kind == PassageKind::Outdoors && p.arriving && !state.doorExit) {
		switch (state.facing) {
		case Facing::Up: out.shape = CoverShape::FromTop; break;
		case Facing::Down: out.shape = CoverShape::FromBottom; break;
		case Facing::Left: out.shape = CoverShape::FromLeft; break;
		case Facing::Right: out.shape = CoverShape::FromRight; break;
		}
	}
	return out;
}

Result<Passage> Field::leave(const FieldState &state, std::uint16_t warp, std::uint16_t target, bool door) {
	Passage out{.warp = warp, .target = target};
	if (door) {
		const auto [dx, dz] = ahead(state.facing);
		auto model = world_->doorAt(state.zone, state.x + dx, state.z + dz, world_->doors());
		if (!model) {
			return std::unexpected(model.error());
		}
		out.kind = PassageKind::Door;
		if (*model) {
			out.door = **model;
		}
		return out;
	}
	auto tile = behaviourAt(state, *world_);
	auto from = world_->zoneFlags(state.zone);
	auto to = world_->zoneFlags(target);
	if (!tile || !from || !to) {
		return std::unexpected(!tile ? tile.error() : !from ? from.error() : to.error());
	}
	out.kind = *tile == kStairsRight || *tile == kStairsLeft			? PassageKind::Stairs
			   : *tile == kEscalatorTurns || *tile == kEscalatorKeeps ? PassageKind::Escalator
																	  : kindBetween(placeOf(*from), placeOf(*to));
	return out;
}

Result<void> Field::arrive(FieldState &next, PassageKind kind) {
	Passage p{.kind = kind, .arriving = true, .walks = next.facing == Facing::Down && kind != PassageKind::Escalator};
	if (next.doorExit) {
		p.walks = false;  // the door's own walk
	} else if (kind == PassageKind::Stairs) {
		// From beside the stairs' tile onto it.
		auto tile = behaviourAt(next, *world_);
		if (!tile) {
			return std::unexpected(tile.error());
		}
		if (*tile == kStairsRight || *tile == kStairsLeft) {
			next.facing = *tile == kStairsRight ? Facing::Left : Facing::Right;
			next.x -= ahead(next.facing)[0];
		}
		p.walks = next.facing == Facing::Left || next.facing == Facing::Right;
	}
	next.passage = p;
	return {};
}

Result<FieldState> Field::pass(const FieldState &state, const script::ScriptState &scripts) {
	FieldState next = state;
	++next.frames;
	Passage &p = *next.passage;
	++p.elapsed;
	if (p.arriving) {
		if (next.doorExit) {
			auto out = walkOut(state);
			if (!out) {
				return out;
			}
			out->passage = p;
			next = std::move(*out);
		} else if (p.walks && p.elapsed == walkEnd(p)) {
			if (auto ended = walkEnds(next, *world_); !ended) {
				return std::unexpected(ended.error());
			}
		} else if (p.walks && p.elapsed >= walkStart(p) && p.elapsed < walkEnd(p)) {
			walkOn(next, static_cast<std::uint16_t>(p.elapsed - walkStart(p)), kindWalkFrames(p.kind));
		}
		if (next.passage->elapsed >= passageEnd(*next.passage)) {
			next.passage.reset();
		}
		return next;
	}
	if (leavesByWalk(p)) {
		const std::uint16_t start = p.door ? doorMoves(*p.door) : std::uint16_t{0};
		const std::uint16_t length = kindWalkFrames(p.kind);
		if (p.elapsed == start + length) {
			if (auto ended = walkEnds(next, *world_); !ended) {
				return std::unexpected(ended.error());
			}
		} else if (p.elapsed >= start && p.elapsed < start + length) {
			walkOn(next, static_cast<std::uint16_t>(p.elapsed - start), length);
		}
	}
	return p.elapsed < passageEnd(p) ? Result<FieldState>(std::move(next)) : goThrough(state, scripts);
}

}  // namespace pt::sim
