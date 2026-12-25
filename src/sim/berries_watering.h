#pragma once

#include <cstddef>
#include <functional>
#include <optional>

#include "sim/field.h"

// The watering can's course along a row of berry patches (docs/design/berries.md, Watering), from command 388's
// `script::Watering`. Its caller waters the patch and draws the can.
namespace pt::sim::berries {

// Whether the tile next to the player that way stops them.
using RowEnds = std::function<Result<bool>(Facing way)>;

// The next frame: `state` steps along the row as the pad asks. Whether the patch the player is turned to is watered on
// it. Nothing happens once the can is put away (not `script::wateringHolds`).
[[nodiscard]] Result<bool> waterFrame(script::Watering &can, FieldState &state, const FieldInput &pad,
									  const RowEnds &ends);
// The can's picture, of the seven in the player's look with it; none on the frames before it shows.
[[nodiscard]] std::optional<std::size_t> canPicture(const script::Watering &can);

}  // namespace pt::sim::berries
