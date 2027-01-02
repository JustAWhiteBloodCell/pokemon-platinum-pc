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

// Task 20's copy: a see-through one over the Pokémon, whose rows go from side to side.
struct Haunt {
	SlantRows rows{};
	std::uint8_t own = 0, under = 0;
};
// At a pass after its start, of a Pokémon whose frame is at row `top` of the screen; nothing before its first and after its last.
[[nodiscard]] std::optional<Haunt> hauntAt(std::int32_t pass, std::int32_t top);

// Task 12's copy: the Pokémon melts and goes, and comes to light again as it was. Nothing where the Pokémon itself is seen.
struct Melt {
	SlantRows rows{};
	std::uint32_t high = 256;  // of 256
	std::int32_t down = 0;	   // dots
	std::uint8_t own = 0, under = 0;
};
[[nodiscard]] std::optional<Melt> meltAt(std::int32_t pass);

class CopyPlay {
public:
	void show(std::int32_t slot, std::uint8_t battler);
	void putAway(std::int32_t slot);
	void slant(std::uint8_t battler);  // over its own place, and then the Pokémon is back
	void haunt(std::uint8_t battler, std::int32_t top);
	void melt(std::uint8_t battler) { melting_ = Melting{.battler = battler}; }
	// The copies of these battlers, a bit each, go toward a colour a step a pass.
	void tint(std::uint32_t who, std::int32_t from, std::int32_t to, std::uint16_t colour);
	void pass();
	[[nodiscard]] bool busy() const { return slanting_.has_value() || tinting_.has_value() || haunting_.has_value() || melting_.has_value(); }
	[[nodiscard]] bool hides(std::size_t battler) const {
		return (slanting_ && slanting_->battler == battler && slanting_->done > 0) || (melting_ && melting_->battler == battler && melting_->now);
	}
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
	struct Haunting {
		std::uint8_t battler = 0;
		std::int32_t top = 0, done = 0;
		std::optional<Haunt> now{};
	};
	struct Melting {
		std::uint8_t battler = 0;
		std::int32_t done = 0;
		std::optional<Melt> now{};
	};
	std::vector<Copy> copies_;
	std::optional<Tinting> tinting_;
	std::optional<Slanting> slanting_;
	std::optional<Haunting> haunting_;
	std::optional<Melting> melting_;
	std::array<MoveTint, 4> tints_{};
};

}  // namespace pt::apps
