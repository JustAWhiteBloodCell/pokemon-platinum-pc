#pragma once

#include "frontier/engine.h"

// The Frontier commands the engine plays, by group (frontier-scripts.md); engine.cpp's Commands::engine adds them all.
namespace pt::frontier {

namespace command {
inline constexpr std::uint16_t kNothing = 0, kEnd = 1, kClose = 2, kSet = 6, kCopy = 7, kAdd = 8, kSubtract = 9,
							   kJump = 10, kJumpIf = 11, kCall = 12, kBack = 13, kCallIf = 14, kCompare = 32,
							   kCompareValues = 33, kSetEventVariable = 61, kGetEventVariable = 62,
							   kPlayerObject = 64;
}  // namespace command

void addFlow(Commands &c);

}  // namespace pt::frontier
