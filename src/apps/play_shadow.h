#pragma once

#include <array>
#include <cstdint>

// The round shadow under people (docs/design/overworld-view.md, Shadows): the tiles with none, its look by the hour.
namespace pt::apps {

inline constexpr std::uint32_t kShadowModel = 17;  // of fldeff.narc
// Of the model, from a person's own place, in units.
inline constexpr std::array<float, 3> kShadowPlace{-0.5f, -5, 1};
// How far it is brought toward the camera, along the line of sight: before the ground, behind people.
inline constexpr float kShadowNearer = 4;

// Whether nobody on a tile of this behaviour has a shadow; some have one for who is up on their bridge.
[[nodiscard]] bool isShadowless(std::uint8_t behaviour, bool onBridge);

// Whether nobody in this zone has a shadow.
[[nodiscard]] bool isShadowlessZone(std::uint16_t zone);

struct ShadowLook {
	float alpha = 0;             // of 31
	float width = 1, depth = 1;  // of the model's, east to west and north to south
	bool operator==(const ShadowLook &) const = default;
};
[[nodiscard]] ShadowLook shadowAt(std::uint32_t hour);
// `from` after `updates` of the game's, one in kShadowEvery frames, toward `to`.
inline constexpr std::uint64_t kShadowEvery = 2;
[[nodiscard]] ShadowLook easedShadow(const ShadowLook &from, const ShadowLook &to, std::uint64_t updates);

}  // namespace pt::apps
