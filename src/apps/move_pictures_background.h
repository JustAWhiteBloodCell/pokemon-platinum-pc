#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "formats/model_texture.h"
#include "rom/bytes.h"

// A move's own background, in the place of the battle's (docs/design/move-pictures.md, A move's own background).
namespace pt::apps {

// A 15-bit colour mixed in, `strength` of 16.
struct MoveTint {
	std::uint16_t colour = 0;
	std::uint8_t strength = 0;
	bool operator==(const MoveTint &) const = default;
};

// Which members of the battle's backgrounds make one (docs/re/move-animations.md, Backgrounds).
struct MoveBackground {
	std::uint16_t tiles = 0, colours = 0;
	std::array<std::uint16_t, 2> screens{};	 // the second one for a foe's move that asks for it
};
inline constexpr std::size_t kMoveBackgrounds = 58;
using MoveBackgrounds = std::array<MoveBackground, kMoveBackgrounds>;
// From overlay 12's bytes, as the ROM stores them.
[[nodiscard]] rom::Result<MoveBackgrounds> readMoveBackgrounds(rom::Bytes overlay);

// The way there and back, pass by pass: the one that is seen fades out, the other fades in and scrolls. Either may shake.
class BackgroundPlay {
public:
	using Picture = std::shared_ptr<const formats::Image>;
	void show(Picture picture, std::array<std::int32_t, 2> speed, bool white);	// dots a pass, right and down
	void leave(bool white);	 // back to the battle's own

	// Right and down for two passes and as far the other way for two, `times` over.
	void shake(std::array<std::int32_t, 2> by, std::int32_t times);
	void pass();
	[[nodiscard]] bool busy() const { return done_ < kPasses; }
	[[nodiscard]] const Picture &picture() const { return picture_; }  // none: the battle's own
	// Until two passes after it is seen back at rest.
	[[nodiscard]] bool shakes() const { return shaken_ <= kPassesAShake * times_; }
	// The dot at the screen's top left, of its picture or of the battle's background.
	[[nodiscard]] std::array<std::int32_t, 2> at() const;
	[[nodiscard]] MoveTint tint() const;

private:
	static constexpr std::int32_t kPasses = 20, kPassesAShake = 4;
	void start(Picture next, bool white);

	Picture picture_{}, next_{};
	std::array<std::int32_t, 2> at_{}, speed_{}, nextSpeed_{};
	bool white_ = false;
	std::int32_t done_ = kPasses;
	std::array<std::int32_t, 2> by_{};
	static constexpr std::int32_t kShakeLead = 2;  // passes until it is seen
	std::int32_t times_ = 0, shaken_ = 1;
};

}  // namespace pt::apps
