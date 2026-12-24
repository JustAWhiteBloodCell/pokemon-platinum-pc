// A warp's passage, from the press or the step that takes it until the player may move again: how the screen and the
// player leave, the change of zone, and how they come back (docs/re/field-movement.md, Fades of a warp).
#pragma once

#include <cstdint>
#include <optional>

namespace pt::sim {

struct FieldState;

// The kinds, by the game's numbers.
enum class PassageKind : std::uint8_t {
	Outdoors = 0,   // from indoors to outdoors or a cave
	Door = 1,       // in at a door
	Escalator = 2,  // played as a plain fade: the ride is not built
	Stairs = 3,     // stairs at the side of a room
	IntoCave = 4,   // from outdoors
	OutOfCave = 5,  // to outdoors
	Plain = 6,
};
inline constexpr PassageKind kLastPassageKind = PassageKind::Plain;

struct Passage {
	PassageKind kind = PassageKind::Plain;
	bool arriving = false;      // the zone has changed
	bool walks = false;         // arriving: a tile's walk belongs to it
	std::uint16_t elapsed = 0;  // frames since the leave, or the arrival, began
	std::uint16_t warp = 0;     // leaving: the warp taken, by its index in the zone
	std::uint16_t target = 0;   // leaving: the zone it leads to
	std::optional<std::uint16_t> door{};  // leaving by a door: the model that opens, if one stands there
	bool operator==(const Passage &) const = default;
};

// A fade: six steps, one every second frame. The zone changes kLeaveFrames after the fade out begins.
inline constexpr std::uint16_t kPassageFadeSteps = 6, kPassageStepFrames = 2;
inline constexpr std::uint16_t kPassageFadeFrames = kPassageFadeSteps * kPassageStepFrames, kLeaveFrames = 26;
// Leaving by a door: it opens, the player walks in and is gone, it closes, and the fade begins. The frames its opening
// and its closing take, by its model: two a pose.
inline constexpr std::uint16_t kDoorWalkFrames = 16;
[[nodiscard]] std::uint16_t doorMoves(std::uint16_t model);
inline constexpr std::uint16_t kStairsWalkFrames = 32, kArrivalWalkFrames = 16;
// Arriving with a walk: the player is shown after the fade and walks two frames later; out of a cave, during it.
inline constexpr std::uint16_t kArrivalShown = 16, kArrivalWalk = 18, kCaveShown = 2;

// The leave's frame on which its fade out begins.
[[nodiscard]] std::uint16_t fadeStart(const Passage &p);
// The arrival's frames on which its walk begins and ends (the same without a walk).
[[nodiscard]] std::uint16_t walkStart(const Passage &p);
[[nodiscard]] std::uint16_t walkEnd(const Passage &p);
// The frame a state may hold at most of it: the leave's or the arrival's end.
[[nodiscard]] std::uint16_t passageEnd(const Passage &p);

// Whether the passage hides the player now.
[[nodiscard]] bool hiddenInPassage(const Passage &p);
// Whether a warp's passage or the walk out of its door holds the player: no press, script, sight or menu then.
[[nodiscard]] bool passing(const FieldState &state);
// The sound that begins on this frame of a warp's passage or of the walk out of its door, if any.
[[nodiscard]] std::optional<std::uint16_t> warpSound(const FieldState &state);

// The screen's cover: how far its fade is, and how it is drawn.
enum class CoverShape : std::uint8_t { Even, FromTop, FromBottom, FromLeft, FromRight, Circle };
struct Cover {
	CoverShape shape = CoverShape::Even;
	bool in = false;         // the picture comes back
	bool white = false;      // else black
	std::uint8_t steps = 0;  // of kPassageFadeSteps, done
	bool operator==(const Cover &) const = default;
};
// None while nothing covers the screen.
[[nodiscard]] std::optional<Cover> passageCover(const FieldState &state);

}  // namespace pt::sim
