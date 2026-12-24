#include "sim/field.h"

#include <algorithm>
#include <format>
#include <limits>
#include <string>
#include <utility>
#include "formats/encounters.h"
#include "fs/tree.h"
#include "script/movement.h"
#include "sim/field_parts.h"

namespace pt::sim {

using namespace field_parts;

namespace {

// What a movement moves: the player's part of the state or a person's.
struct Body {
	std::int32_t &x, &z;
	Facing &facing;
	bool &facingLocked;
	Motion &motion;
	std::uint16_t &frame, &length;
};

// Sets `body` as frame `elapsed` of the movement makes it (game-scripts.md, 94: a frame before the first action, each
// repeat its own frames, one after the last). A walk moves a tile on the last frame of each tile's share of the repeat.
// Returns whether it is done.
bool play(const Scripted &m, Body body) {
	std::uint32_t t = m.elapsed;
	if (t <= script::kMovementLead) {
		return false;
	}
	t -= script::kMovementLead;
	for (const script::MoveStep &st : m.steps) {
		const auto a = script::action(st.action);
		if (!a) {
			continue;  // refused by 94 and by load: not reached
		}
		for (std::uint16_t r = 0; r < st.count; ++r) {
			if (t > a->frames) {
				t -= a->frames;
				continue;
			}
			const auto f = static_cast<std::uint16_t>(t);
			const auto dir = static_cast<Facing>(a->direction);
			const Facing faced = body.facingLocked ? body.facing : dir;
			const bool last = f >= a->frames;
			switch (a->act) {
			case script::Act::Face:
				body.facing = faced;
				body.motion = Motion::Stand;
				break;
			case script::Act::Walk: {
				const auto per = static_cast<std::uint16_t>(a->frames / std::max<std::uint8_t>(a->tiles, 1));
				const bool tileDone = per > 0 && f % per == 0;
				body.facing = faced;
				body.motion = last ? Motion::Stand : Motion::Walk;
				body.frame = static_cast<std::uint16_t>(last || per == 0 ? 0 : f % per);
				body.length = static_cast<std::uint16_t>(last ? 0 : per);
				if (tileDone) {
					const auto [dx, dz] = ahead(dir);
					body.x += dx;
					body.z += dz;
				}
				break;
			}
			case script::Act::Turn:
				body.facing = faced;
				body.motion = last ? Motion::Stand : Motion::Turn;
				body.frame = last ? 0 : f;
				body.length = last ? 0 : a->frames;
				break;
			case script::Act::Wait:
				break;
			case script::Act::LockFacing:
				body.facingLocked = true;
				break;
			case script::Act::FreeFacing:
				body.facingLocked = false;
				break;
			}
			return false;
		}
	}
	return t >= script::kMovementTail;
}

}  // namespace

std::uint16_t liftSteps(const LiftRide &ride) {
	const script::LiftRow &row = script::kLifts.at(ride.row);
	const std::uint16_t units = row.height[1] - row.height[0];
	// The League's lift goes up only, two units a step.
	return row.league ? units / 2 : units;
}

std::uint16_t liftLastStep(const LiftRide &ride) {
	return static_cast<std::uint16_t>(kLiftFirstStep + kLiftStepFrames * (liftSteps(ride) - 1));
}

std::int32_t liftHeight(const LiftRide &ride) {
	const script::LiftRow &row = script::kLifts.at(ride.row);
	const std::int32_t to = std::int32_t{row.height[ride.floor]} * kLiftStep;
	if (ride.elapsed == kLiftStill || ride.elapsed >= liftLastStep(ride)) {
		return to;
	}
	const std::int32_t from = std::int32_t{row.height[1 - ride.floor]} * kLiftStep;
	const std::int32_t steps =
		ride.elapsed < kLiftFirstStep ? 0 : (ride.elapsed - kLiftFirstStep) / kLiftStepFrames + 1;
	const std::int32_t step = row.league ? 2 * kLiftStep : kLiftStep;
	return to > from ? std::min(to, from + steps * step) : std::max(to, from - steps * step);
}

bool liftRiding(const LiftRide &ride) {
	return ride.elapsed != kLiftStill && ride.elapsed < liftLastStep(ride) + kLiftEndAfter;
}

LiftSounds liftSounds(const LiftRide &ride) {
	LiftSounds out;
	const std::uint16_t sound = script::kLifts.at(ride.row).league ? kLeagueLiftSound : kLiftSound;
	if (ride.elapsed == kLiftSoundFrame) {
		out.started.push_back(sound);
	}
	if (ride.elapsed == liftLastStep(ride)) {
		out.stopped.push_back(sound);
	}
	if (ride.elapsed == liftLastStep(ride) + kLiftArrivedAfter) {
		out.started.push_back(kLiftArrivedSound);
	}
	return out;
}

namespace {
// The lift of 603 and 604 after the script's frame (field-movement.md, Lifts): set up, it stands; a new floor starts
// the ride; riding, it goes on a frame and, from its first step, carries the player.
void rideLift(FieldState &state, const script::ScriptState &scripts) {
	if (!scripts.rideLift) {
		state.lift.reset();
		return;
	}
	const script::ScriptState::Lift &now = *scripts.rideLift;
	if (!state.lift || state.lift->row != now.row) {
		state.lift = LiftRide{now.row, now.floor, kLiftStill};
		return;
	}
	LiftRide &ride = *state.lift;
	if (ride.floor != now.floor) {
		ride = LiftRide{now.row, now.floor, 0};
	} else if (liftRiding(ride)) {
		++ride.elapsed;
	} else {
		ride.elapsed = kLiftStill;
	}
	if (ride.elapsed != kLiftStill && ride.elapsed >= kLiftFirstStep) {
		state.y = liftHeight(ride);
	}
}
// The talker turns to face the player, and keeps that facing, as the scripts asked.
void faceTalker(FieldState &state, script::ScriptState &scripts) {
	if (scripts.turnToPlayer && state.talking) {
		for (Person &p : state.people) {
			if (p.index == *state.talking) {
				// Facing the player: the player's facing turned round (up and down, left and right).
				p.facing = static_cast<Facing>(static_cast<std::uint8_t>(state.facing) ^ 1);
			}
		}
	}
	scripts.turnToPlayer = false;
	if (scripts.settleTalker && state.talking) {
		for (Person &p : state.people) {
			if (p.index == *state.talking) {
				p.movement = static_cast<std::uint16_t>(kFaceMovement + static_cast<std::uint8_t>(p.facing));
			}
		}
	}
	scripts.settleTalker = false;
}

// The people the scripts removed, and the movement codes, pauses and keeps they set.
void changePeople(FieldState &state, script::ScriptState &scripts) {
	// 101's removals (script-commands/100-199.md, Command 101): the first person present with the id goes.
	for (const std::uint16_t id : scripts.removed) {
		const auto gone = std::ranges::find_if(state.people, [id](const Person &p) { return namedBy(p, id); });
		if (gone != state.people.end()) {
			state.people.erase(gone);
		}
	}
	scripts.removed.clear();
	// 109's codes (script-commands/100-199.md, Command 109): codes 14-17 also face the person up, down, left or right
	// at once.
	for (const script::MovementSet &set : scripts.movementSets) {
		const auto who =
			std::ranges::find_if(state.people, [&](const Person &p) { return namedBy(p, set.id); });
		if (who != state.people.end()) {
			who->movement = set.code;
			endOwnStep(*who);
			who->own.phase = OwnPhase::New;  // the new code starts from its beginning
			if (set.code >= kFaceMovement && set.code <= kFaceMovement + value(Facing::Right)) {
				who->facing = static_cast<Facing>(set.code - kFaceMovement);
			}
		}
	}
	scripts.movementSets.clear();
	for (const script::PauseSet &set : scripts.pauses) {
		const auto who = std::ranges::find_if(state.people, [&](const Person &p) { return namedBy(p, set.id); });
		if (who != state.people.end()) {
			who->paused = set.paused;
		}
	}
	scripts.pauses.clear();
	for (const script::KeepSet &set : scripts.keeps) {
		const auto who = std::ranges::find_if(state.people, [&](const Person &p) { return namedBy(p, set.id); });
		if (who != state.people.end()) {
			who->kept = set.kept;  // with no one of the id the game's own outcome is not known
		}
	}
	scripts.keeps.clear();
}

// 776 and 777 (script-commands/700-799.md, Commands 776 and 777): the stand-in is hidden, has no look and stands at
// height 0; it is a person only for 94 to move. 102 puts the camera on it, and deleting it puts the camera back.
void placeStandIns(FieldState &state, script::ScriptState &scripts) {
	for (const script::StandInChange &c : scripts.standIns) {
		std::erase_if(state.people, [](const Person &p) { return p.index == kStandInIndex; });
		state.focusStandIn = c.made && c.camera;
		if (c.made) {
			Person p;
			p.index = kStandInIndex;
			p.look = kStandInLook;
			p.x = c.x;
			p.z = c.z;
			p.hidden = true;
			state.people.push_back(p);
		}
	}
	scripts.standIns.clear();
}

// 817's and 824's heights, and the people with no ground shown and hidden (script-commands/800-899.md, Commands 813,
// 817, 818 and 824).
void raisePeople(FieldState &state, script::ScriptState &scripts) {
	// 813 shows everyone, and those with no ground take the player's height; 814 and 818 hide them again, 825 only
	// person kLiftedId.
	for (const script::GroundShow show : std::exchange(scripts.groundShows, {})) {
		for (Person &p : state.people) {
			if (p.hidden) {
				continue;
			}
			switch (show) {
			case script::GroundShow::ShowAll:
				p.shownGroundless = true;
				if (!p.grounded) {
					p.y = state.y;
				}
				break;
			case script::GroundShow::HideAll:
				p.shownGroundless = false;
				break;
			case script::GroundShow::HideLifted:
				p.shownGroundless = p.shownGroundless && p.id != script::kLiftedId;
				break;
			}
		}
	}
	// 817: people 0x20 and 2 go up, shown.
	if (std::exchange(scripts.raise, false)) {
		for (Person &p : state.people) {
			if (!p.hidden && std::ranges::find(script::kRaisedIds, p.id) != script::kRaisedIds.end()) {
				p.y = script::kRaisedTiles * FieldWorld::kTileUnits;
				p.shownGroundless = true;
			}
		}
	}
	// 824's lift: person 0xF's height by their tile x, in tiles.
	if (std::exchange(scripts.lift, false)) {
		const auto who =
			std::ranges::find_if(state.people, [](const Person &p) { return namedBy(p, script::kLiftedId); });
		if (who != state.people.end()) {
			constexpr std::array<std::pair<std::int32_t, std::int32_t>, 4> kByX{{{0x1C, 6}, {0x26, 5}, {0x28, 3}, {0x30, 2}}};
			constexpr std::int32_t kOtherTiles = 4;
			const auto at = std::ranges::find(kByX, who->x, &std::pair<std::int32_t, std::int32_t>::first);
			const std::int32_t tiles = at == kByX.end() ? kOtherTiles : at->second;
			who->y = tiles * FieldWorld::kTileUnits;
			who->shownGroundless = true;
		}
	}
}

// The movements already taken go on a frame.
void playMovements(FieldState &state, script::ScriptState &scripts) {
	std::vector<Scripted> going;
	for (Scripted &m : state.scripted) {
		++m.elapsed;
		bool done = true;
		if (m.object == kPlayerId) {
			done = play(m, {state.x, state.z, state.facing, state.facingLocked, state.motion, state.frame, state.length});
		} else {
			for (Person &p : state.people) {
				if (p.index == m.object) {
					done = play(m, {p.x, p.z, p.facing, p.facingLocked, p.motion, p.frame, p.length});
				}
			}
		}
		if (done) {
			scripts.moving = scripts.moving > 0 ? static_cast<std::uint8_t>(scripts.moving - 1) : 0;
		} else {
			going.push_back(std::move(m));
		}
	}
	state.scripted = std::move(going);
}

}  // namespace

void field_parts::takeMovements(FieldState &state, script::ScriptState &scripts) {
	std::vector<script::MoveRequest> waiting;
	for (script::MoveRequest &r : scripts.moves) {
		// The game does nothing for an id no one has; here that movement is counted done at once.
		std::optional<std::uint16_t> object;
		if (r.object == kPlayerId) {
			object = kPlayerId;
		}
		// Object 0xF2 is the first person present with movement code 0x30 (game-scripts.md, Movement lists); with
		// none, the game stops at an assertion (O40).
		constexpr std::uint16_t kFollower = 0xF2;
		if (r.object == script::kStandInObject) {
			object = kStandInIndex;
		}
		for (Person &p : state.people) {
			const bool named = r.object == kFollower ? p.movement == kFollowMovement && !p.hidden : namedBy(p, r.object);
			if (!object && named) {
				object = p.index;
				endOwnStep(p);
			}
		}
		if (object) {
			state.scripted.push_back(Scripted{*object, std::move(r.steps), 0});
		} else if (std::ranges::any_of(scripts.additions, [&](const script::Addition &a) { return a.id == r.object; })) {
			waiting.push_back(std::move(r));  // 100 put the person up in the same frame: taken once `place` has
		} else if (scripts.moving > 0) {
			--scripts.moving;
		}
	}
	scripts.moves = std::move(waiting);
}

void FieldWorld::follow(FieldState &state, script::ScriptState &scripts) const {
	rideLift(state, scripts);
	faceTalker(state, scripts);
	changePeople(state, scripts);
	placeStandIns(state, scripts);
	raisePeople(state, scripts);
	if (scripts.turnPlayer) {
		state.facing = static_cast<Facing>(*scripts.turnPlayer);
		scripts.turnPlayer.reset();
	}
	playMovements(state, scripts);
	takeMovements(state, scripts);
	approachTrainers(state, scripts);
	if (scripts.contexts.empty()) {
		state.talking.reset();
	}
}

}  // namespace pt::sim
