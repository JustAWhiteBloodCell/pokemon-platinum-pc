#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

// The doubles of a Pokémon a move shows: after-images beside it, a fading one in its place, a swelling one over it
// (docs/design/move-pictures.md, Doubles of a Pokémon). A pass is one of the script's, two frames.
namespace pt::apps {

struct PokemonDouble {
	std::uint8_t battler = 0;
	std::array<std::int32_t, 2> at{};		// dots right and down of the Pokémon's place
	std::uint32_t wide = 256, high = 256;	// of 256, about its picture's middle
	std::uint8_t own = 16, under = 0;		// sixteenths of its own light and of what it lies over, added
	std::uint16_t grey = 0;					// a grey as bright as this of 256, or 0: its own colours
	bool operator==(const PokemonDouble &) const = default;
};

enum class DoubleKind : std::uint8_t { AfterImages, FadesAway, Swells, Spreads };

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
	void start(DoubleKind kind, std::uint8_t battler);
	void pass();
	[[nodiscard]] bool busy() const { return pass_ < passes_; }	 // the script waits for it
	[[nodiscard]] const std::vector<PokemonDouble> &doubles() const { return now_.doubles; }
	[[nodiscard]] std::array<std::int32_t, 2> moved(std::size_t battler) const;
	[[nodiscard]] bool hides(std::size_t battler) const { return now_.hidden && battler == battler_; }

private:
	DoubleKind kind_ = DoubleKind::AfterImages;
	std::uint8_t battler_ = 0;
	std::int32_t pass_ = 0, passes_ = 0;
	DoublesShown now_;
};

}  // namespace pt::apps
