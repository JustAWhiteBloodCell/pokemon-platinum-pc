#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/move_pictures_doubles.h"

// The copies of a Pokémon that stand over a move's particles: as it is, tinted, or slanted row by row
// (docs/design/move-pictures.md, Copies in front). A pass is one of the script's, two frames.
namespace pt::apps {

// Task 37's slant at a pass after its start: each row's dots to the right, or nothing where it stands straight.
[[nodiscard]] const SlantRows *slantAt(std::int32_t pass);

class CopyPlay {
public:
	void show(std::int32_t slot, std::uint8_t battler);
	void putAway(std::int32_t slot);
	void slant(std::uint8_t battler);  // over its own place, and then the Pokémon is back
	// The copies of these battlers, a bit each, go toward a colour a step a pass.
	void tint(std::uint32_t who, std::int32_t from, std::int32_t to, std::uint16_t colour);
	void pass();
	[[nodiscard]] bool busy() const { return slanting_.has_value() || tinting_.has_value(); }
	[[nodiscard]] bool hides(std::size_t battler) const { return slanting_ && slanting_->battler == battler && slanting_->done > 0; }
	void addTo(std::vector<PokemonDouble> &doubles) const;

private:
	struct Copy {
		std::int32_t slot = 0;
		std::uint8_t battler = 0;
	};
	struct Tinting {
		std::uint32_t who = 0;
		std::int32_t from = 0, to = 0, done = 0;
		std::uint16_t colour = 0;
	};
	struct Slanting {
		std::uint8_t battler = 0;
		std::int32_t done = 0;
	};
	std::vector<Copy> copies_;
	std::optional<Tinting> tinting_;
	std::optional<Slanting> slanting_;
	std::array<MoveTint, 4> tints_{};
};

}  // namespace pt::apps
