#pragma once

#include <array>
#include <cstdint>

#include "script/runner.h"
#include "frontier/state.h"

// The Battle Factory's rules (docs/re/frontier-factory.md) on its work block, frontier::FactoryWork.
namespace pt::frontier {

// 93 0's new set on `work` (frontier-factory.md, A new set), every draw from the field generator `seed`: the 14
// trainers, the six rentals with their records and the shuffle of slots 4 and 5, then the first foe's three.
// Refused: a set id past `data`'s sets.
script::Result<void> newFactorySet(FactoryWork &work, std::uint32_t &seed, const script::Input::FacilitySets &data);

}  // namespace pt::frontier
