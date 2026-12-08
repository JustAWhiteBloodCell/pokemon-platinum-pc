#pragma once

#include <array>
#include <cstdint>
#include <optional>

// The trade demo's 3D ball, model 27 of graphic/demo_trade.narc (docs/re/trade.md, The ball; The flights):
// where it is, how it is turned, how large and how opaque, on a frame of the demo. Its paths are computed, a step
// every 2 frames.
namespace pt::apps {

inline constexpr std::int32_t kFx32One = 4096;
inline constexpr std::uint16_t kTradeFov = 0xFA4;  // the camera's half field of view, 65536ths of a turn

// Values as the game keeps them: places and the scale in fx32 (4096ths), angles in 65536ths of a turn about x, y and z
// (applied z, then y, then x), alpha 0-31. `tilt` is the demo camera's turn about x round the origin while the ball shows,
// `turn` a further turn about x of where it looks, in place, and `fov` its half field of view.
struct TradeBall {
	std::array<std::int32_t, 3> at{};
	std::array<std::uint16_t, 3> angles{};
	std::uint8_t alpha = 0;
	std::int32_t scale = kFx32One;
	std::uint16_t tilt = 0;
	std::uint16_t turn = 0;
	std::uint16_t fov = kTradeFov;
	bool operator==(const TradeBall &) const = default;
};
inline constexpr std::uint8_t kBallOpaque = 31;

// The ball on demo frame `frame` (from the demo's first frame, as TradeScreen::frame), or none while it is not shown.
[[nodiscard]] std::optional<TradeBall> tradeBall(std::uint32_t frame);

// The ball in phases 2, 4 and 5 (trade.md, The flights), or none outside them or while it is not shown.
[[nodiscard]] std::optional<TradeBall> flightBall(std::uint32_t frame);

// The hardware's sine and cosine of whole `degrees`, in 4096ths, and a product of two 4096ths rounded to nearest.
inline constexpr std::int32_t kDegree = 0xB6, kDegrees = 360;  // a turn's 65536ths in a degree, degrees in a turn
[[nodiscard]] std::int32_t tableSin(std::int32_t degrees);
[[nodiscard]] std::int32_t tableCos(std::int32_t degrees);
[[nodiscard]] std::int32_t times(std::int32_t a, std::int32_t b);

// Frames from the ball's place to the screen that shows it (trade.md, The ball: the game's picture of frame N shows the
// ball of N - 5 or N - 6), and the ball the picture of `frame` shows.
inline constexpr std::uint32_t kBallShownLate = 5;
[[nodiscard]] std::optional<TradeBall> tradeBallShown(std::uint32_t frame);

}  // namespace pt::apps
