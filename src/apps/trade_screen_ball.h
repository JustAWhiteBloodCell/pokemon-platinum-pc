#pragma once

#include <array>
#include <cstdint>
#include <optional>

// The trade demo's 3D ball, model 27 of graphic/demo_trade.narc, in phases 0, 1 and 6 (docs/re/trade.md, The ball):
// where it is, how it is turned, how large and how opaque, on a frame of the demo. Its paths are computed, a step
// every 2 frames.
namespace pt::apps {

inline constexpr std::int32_t kFx32One = 4096;

// Values as the game keeps them: places and the scale in fx32 (4096ths), angles in 65536ths of a turn about x, y and z
// (applied z, then y, then x), alpha 0-31. `tilt` is the demo camera's turn about x while the ball shows.
struct TradeBall {
	std::array<std::int32_t, 3> at{};
	std::array<std::uint16_t, 3> angles{};
	std::uint8_t alpha = 0;
	std::int32_t scale = kFx32One;
	std::uint16_t tilt = 0;
	bool operator==(const TradeBall &) const = default;
};
inline constexpr std::uint8_t kBallOpaque = 31;

// The ball on demo frame `frame` (from the demo's first frame, as TradeScreen::frame), or none while it is not shown.
[[nodiscard]] std::optional<TradeBall> tradeBall(std::uint32_t frame);

// Frames from the ball's place to the screen that shows it (trade.md, The ball: the game's picture of frame N shows the
// ball of N - 5 or N - 6), and the ball the picture of `frame` shows.
inline constexpr std::uint32_t kBallShownLate = 5;
[[nodiscard]] std::optional<TradeBall> tradeBallShown(std::uint32_t frame);

}  // namespace pt::apps
