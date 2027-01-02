#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "formats/move_animation.h"

// The commands of a move's script that start an emitter, and their blocks (docs/design/move-pictures.md).
namespace pt::apps {

// The commands; kBlock's words belong to the one before it.
inline constexpr std::uint32_t kEmitter = 46, kKeptEmitter = 47, kEmitterOfUser = 48, kBlock = 55;
inline constexpr std::array<std::uint32_t, 3> kEmitters{kEmitter, kKeptEmitter, kEmitterOfUser};

// The scripts are the ROM's: a number further from 0 than these makes its move not whole, so none can overflow. The
// game's own reach 160 in a task, 96 in a wait and 27520 in an offset.
inline constexpr std::int32_t kMostNumber = 1024, kMostOffset = 0x8000;
constexpr bool within(std::int32_t number, std::int32_t most) { return number >= -most && number <= most; }

// 46 and 47: the file's slot, the number a task calls the emitter by (a plain one's is 0), the emitter and its place.
struct EmitterWords {
	std::int32_t slot = 0, kept = 0, number = 0, place = 0;
};
[[nodiscard]] std::optional<EmitterWords> emitterWords(const formats::move_animation::Step &step, std::uint8_t user = 0);
// Whether the emitter of a step, with its blocks, is one that is drawn.
[[nodiscard]] bool knownEmitter(std::span<const formats::move_animation::Step> script, std::size_t at);

}  // namespace pt::apps
