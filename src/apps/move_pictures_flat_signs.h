#pragma once

#include <cstdint>
#include <vector>

#include "apps/move_pictures_flat.h"

// The flat pictures of Assist, Helping Hand, Baton Pass, String Shot, Follow Me, Torment, Grudge, Fissure, Kinesis and Trick, by pass from the first
// one with a picture (docs/design/move-pictures.md, Flat pictures).
namespace pt::apps {

inline constexpr std::int32_t kPawsOver = 50, kHandsOver = 56, kBallOver = 97, kStringOver = 116, kPointsOver = 72,
							  kBubblesOver = 88, kFlamesOver = 52, kCrackOver = 114, kSpoonsOver = 208, kCupsOver = 118;
[[nodiscard]] std::vector<FlatShown> pawsAt(const FlatAim &aim, std::int32_t pass);
[[nodiscard]] std::vector<FlatShown> handsAt(const FlatAim &aim, std::int32_t pass);
[[nodiscard]] std::vector<FlatShown> ballAt(const FlatAim &aim, std::int32_t pass);
[[nodiscard]] FlatUser ballsUserAt(std::int32_t pass);
[[nodiscard]] std::vector<FlatShown> stringAt(const FlatAim &aim, std::int32_t pass);
[[nodiscard]] std::vector<FlatShown> pointsAt(const FlatAim &aim, std::int32_t pass);
[[nodiscard]] std::vector<FlatShown> bubblesAt(const FlatAim &aim, std::int32_t pass);
[[nodiscard]] FlatUser bubblesUserAt(std::int32_t pass);
[[nodiscard]] std::vector<FlatShown> flamesAt(const FlatAim &aim, std::int32_t pass);
[[nodiscard]] std::vector<FlatShown> crackAt(const FlatAim &aim, std::int32_t pass);
[[nodiscard]] std::vector<FlatShown> spoonsAt(const FlatAim &aim, std::int32_t pass);
[[nodiscard]] std::vector<FlatShown> cupsAt(const FlatAim &aim, std::int32_t pass);
[[nodiscard]] FlatUser cupsUserAt(std::int32_t pass);

}  // namespace pt::apps
