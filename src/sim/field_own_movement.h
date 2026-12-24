#pragma once

#include <cstdint>

#include "rom/rom.h"
#include "sim/field_motion.h"
#include "sim/rng.h"

// People who move by themselves, by their event's movement code (docs/re/field-movement.md, People who move by
// themselves): they look round, wander, spin and patrol.
namespace pt::script {
struct ScriptState;
}
namespace pt::sim {

class FieldWorld;
struct FieldState;
struct Person;

// What a person does between two decisions. A new person draws nothing until the first update after they are placed.
enum class OwnPhase : std::uint8_t { New = 0, Rest = 1, Wait = 2, Walk = 3, OnTheSpot = 4 };

// The state of a person's own movement, part of `Person`.
struct OwnMovement {
	std::int32_t homeX = 0, homeZ = 0;    // the tile they were placed on
	std::int16_t rangeX = 0, rangeZ = 0;  // tiles they may go each side of home (the event's words 10 and 11), -1 for any
	OwnPhase phase = OwnPhase::New;
	std::uint16_t left = 0;  // updates to the next decision
	std::uint8_t leg = 0;    // a patrol's or a spin's place in its list of ways
	// Trainers of sight kinds 4 to 6 stop after `stopAfter` steps (the event's u16 at 16) and look round.
	std::uint16_t stopAfter = 0;
	std::uint16_t steps = 0;  // since they last stopped
	std::uint8_t look = 0;    // which of the kLooks they are at, 0 while they walk
	bool otherSide = false;   // kind 4: whether the next stop starts with the other side
	// Kind 7 turns as it walks, so its step's way is not its facing: `way`, while `turned`.
	bool turned = false;
	Facing way = Facing::Down;
	// On a map block the game does not hold (`heldBlock`): they stand still until it does.
	bool far = false;
	bool operator==(const OwnMovement &) const = default;
};
inline constexpr std::uint8_t kLastLeg = 7;  // of `leg`
inline constexpr std::uint8_t kLooks = 4;    // a trainer's in one stop
// The field moves its people on every second frame.
inline constexpr std::uint32_t kUpdateFrames = 2;

// Moves the people on to `state`'s frame, drawing from the field's generator. Call it last in a frame: the
// player's step and its encounter come first.
rom::Result<void> moveOwn(FieldState &state, FieldWorld &world, const script::ScriptState &scripts, Lcg &rng);

// Ends a person's own step at once on the tile they walk to, as a script takes them over.
void endOwnStep(Person &p);

// The way a person's step goes.
[[nodiscard]] Facing stepWay(const Person &p);

// Whether the person the player talks to is still in a step of their own: command 96 waits for it, and for no one else.
[[nodiscard]] bool talkerSteps(const FieldState &state);

}  // namespace pt::sim
