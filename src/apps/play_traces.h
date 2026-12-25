#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "rom/rom.h"
#include "sim/field.h"

// What feet throw up for a moment, and leave behind (docs/design/overworld-view.md, Dust, Rings and splashes): which
// there is, from one picture to the next. Only the drawing reads it.
namespace pt::apps {

enum class Trace : std::uint8_t { Dust, PuddleRing, MudRing, Splash };
struct TraceLook {
	std::uint32_t model = 0;                    // of fldeff.narc
	std::array<std::uint32_t, 2> animations{};  // its picture keys and its textures, or one that has both
	std::uint8_t animationCount = 2;
	std::uint16_t frames = 0;                   // it lasts, or a round of the splash, which goes round
	std::array<float, 3> place{};               // from the tile's middle on the ground
	float nearer = 0;                           // how far it is brought toward the camera
};
// By Trace.
inline constexpr std::array<TraceLook, 4> kTraceLooks{{{88, {175, 7}, 2, 18, {0, 0, 8}, 16},
														{15, {160, 0}, 1, 24, {0.5f, 0, 5.5f}, 0},
														{16, {161, 0}, 1, 24, {-0.5f, 0, 4.5f}, 0},
														{86, {170, 5}, 2, 24, {0, 0, 8}, 16}}};
inline constexpr std::uint16_t kTracePictureEvery = 2;  // frames a picture key's unit takes

// Whether a jump that lands on a tile of this behaviour raises dust.
[[nodiscard]] bool dustOn(std::uint8_t behaviour, bool onBridge);
// The ring a step leaves on a tile of this behaviour.
[[nodiscard]] std::optional<Trace> ringOn(std::uint8_t behaviour);
// Whether someone on a tile of this behaviour stands in a splash.
[[nodiscard]] bool splashOn(std::uint8_t behaviour);

struct TraceLeft {
	Trace kind = Trace::Dust;
	std::array<std::int32_t, 2> tile{};
	std::int32_t y = 0;       // the height of who made it, 20.12
	std::uint64_t since = 0;  // the field's frame it was made
	std::optional<std::int32_t> person = {};  // whom a splash goes with: an event index, or GrassUnderfoot::kPlayer
	bool operator==(const TraceLeft &) const = default;
};

class Traces {
public:
	using BehaviourAt = std::function<rom::Result<std::uint8_t>(std::array<std::int32_t, 2> tile)>;
	// Brings them to `state`. After a warp, a step back in time or a long gap there are none.
	[[nodiscard]] rom::Result<void> follow(const sim::FieldState &state, const BehaviourAt &behaviourAt);
	const std::vector<TraceLeft> &all() const { return traces_; }

private:
	rom::Result<void> followOne(std::int32_t key, const sim::Person &person, bool onBridge, std::uint64_t frames,
								const BehaviourAt &behaviourAt);
	std::uint16_t zone_ = 0;
	std::uint64_t frames_ = 0;
	struct Feet {
		sim::Motion motion = sim::Motion::Stand;
		std::array<std::int32_t, 2> tile{};     // stood on, or left by the step under way
		std::array<std::int32_t, 2> entered{};  // tileEntered
	};
	std::map<std::int32_t, Feet> feet_;  // everyone's in the last picture
	std::vector<TraceLeft> traces_;
};

}  // namespace pt::apps
