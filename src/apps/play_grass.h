#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "rom/rom.h"
#include "sim/field.h"

// The grass that stands before people's legs (docs/design/overworld-view.md, Grass over the legs): which cards there
// are, from one picture to the next. Only the drawing reads it.
namespace pt::apps {

// From this frame of a step on, what stands on tiles shows for the tile it leads to: grass, and no shadow there.
inline constexpr std::uint16_t kStepShows = 2;
// The frame the step under way began: a jump down a ledge is two, onto the ledge's tile and off it.
[[nodiscard]] std::uint16_t stepStart(const sim::Person &person);
// The tile a person is on, or from kStepShows on the one the step under way leads to.
[[nodiscard]] std::array<std::int32_t, 2> tileEntered(sim::Person person);
// Whether the player is on a tile or beside it: in another zone than before, that they walked over its edge.
[[nodiscard]] bool isBeside(const sim::FieldState &state, const std::array<std::int32_t, 2> &tile);
// The player's place and step.
[[nodiscard]] sim::Person asPerson(const sim::FieldState &state);

enum class Grass : std::uint8_t { Tall, VeryTall, Marsh };
struct GrassLook {
	std::uint32_t model = 0;                    // of fldeff.narc
	std::array<std::uint32_t, 2> animations{};  // its picture keys and its textures
	std::uint16_t rustle = 0;                   // frames
	std::array<float, 3> place{};               // of its foot, from the tile's middle on the ground
};
// By Grass.
inline constexpr std::array<GrassLook, 3> kGrassLooks{{{0x53, {0xAA, 0}, 24, {0, 0, 10}},
													   {0x59, {0xB0, 8}, 24, {0, 0, 10}},
													   {0x5A, {0xB1, 9}, 4, {-0.5f, -8, 5}}}};
inline constexpr std::uint16_t kGrassPictureEvery = 2;  // frames a picture key's unit takes
[[nodiscard]] std::optional<Grass> grassOn(std::uint8_t behaviour);

struct GrassCard {
	std::int32_t person = 0;  // whose it is: an event index, or GrassUnderfoot::kPlayer
	Grass kind = Grass::Tall;
	std::array<std::int32_t, 2> tile{};
	std::int32_t y = 0;             // the person's height as it began, 20.12
	std::uint64_t since = 0;        // the field's frame its rustle began
	bool still = false;             // never rustled: its person stood there from the start
	bool operator==(const GrassCard &) const = default;
	// The key its picture is taken from on the field's frame `frames`.
	[[nodiscard]] std::size_t key(std::uint64_t frames) const;
};

class GrassUnderfoot {
public:
	static constexpr std::int32_t kPlayer = -1;
	using GrassAt = std::function<rom::Result<std::optional<Grass>>(std::int32_t x, std::int32_t z)>;
	// Brings the cards to `state`. After another zone, a step back in time or a long gap they are made anew, as the
	// game makes them when a zone loads.
	[[nodiscard]] rom::Result<void> follow(const sim::FieldState &state, const GrassAt &grassAt);
	const std::vector<GrassCard> &cards() const { return cards_; }

private:
	struct Feet {
		std::array<std::int32_t, 2> tile{};
		bool inAir = false;
		bool operator==(const Feet &) const = default;
	};
	rom::Result<void> followOne(std::int32_t key, const sim::Person &person, std::uint64_t frames, const GrassAt &grassAt);
	std::uint16_t zone_ = 0;
	std::uint64_t frames_ = 0;
	std::map<std::int32_t, Feet> feet_;
	std::vector<GrassCard> cards_;
};

}  // namespace pt::apps
