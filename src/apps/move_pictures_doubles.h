#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/move_pictures_background.h"

// The doubles of a Pokémon a move shows: after-images beside it, a fading one in its place, a swelling one over it
// (docs/design/move-pictures.md, Doubles of a Pokémon). A pass is one of the script's, two frames.
namespace pt::apps {

using SlantRows = std::array<std::int8_t, 80>;	// dots to the right of each row of a Pokémon's frame

struct PokemonDouble {
	std::uint8_t battler = 0;
	std::array<std::int32_t, 2> at{};		// dots right and down of the Pokémon's place
	std::uint32_t wide = 256, high = 256;	// of 256, about its picture's middle
	std::uint8_t own = 16, under = 0;		// sixteenths of its own light and of what it lies over, added
	std::uint16_t grey = 0;					// a grey as bright as this of 256, or 0: its own colours
	bool fromFoot = false;					// another size from its feet, not about its middle
	bool behind = false;					// every Pokémon
	MoveTint tint{};
	const SlantRows *rows = nullptr;  // that it is slanted by
	bool operator==(const PokemonDouble &) const = default;
};

enum class DoubleKind : std::uint8_t { AfterImages, FadesAway, Swells, Spreads, GrowsByHalf, GrowsByFifth, Looms, Leaves, Lands, Lunges, Dwindles, FadesOut, FadesIn };

struct DoublesShown {
	std::array<std::int32_t, 2> moved{};  // the Pokémon itself
	bool hidden = false;				  // and whether it is out of sight
	std::vector<PokemonDouble> doubles;
};
// What is seen at a pass after the start; a foe's goes the other way to the side. Nothing after doublePasses.
[[nodiscard]] DoublesShown doublesAt(DoubleKind kind, std::uint8_t battler, std::int32_t pass);
[[nodiscard]] std::int32_t doublePasses(DoubleKind kind);

// One at a time, as the game's moves have them.
class DoublePlay {
public:
	// Of one that leaves, `to` is the battler another lands on after it.
	void start(DoubleKind kind, std::uint8_t battler, std::uint8_t to = 0);
	void tint(MoveTint tint) { tint_ = tint; }	// of the doubles started last
	void pass();
	[[nodiscard]] bool busy() const { return pass_ < passes_ || kind_ == DoubleKind::Leaves; }	 // the script waits for it
	[[nodiscard]] std::vector<PokemonDouble> doubles() const;
	[[nodiscard]] std::array<std::int32_t, 2> moved(std::size_t battler) const;
	[[nodiscard]] bool hides(std::size_t battler) const { return now_.hidden && battler == battler_; }

private:
	DoubleKind kind_ = DoubleKind::AfterImages;
	std::uint8_t battler_ = 0, to_ = 0;
	std::int32_t pass_ = 0, passes_ = 0;
	DoublesShown now_;
	MoveTint tint_{};
};

}  // namespace pt::apps
