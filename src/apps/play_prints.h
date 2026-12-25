#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "rom/rom.h"
#include "sim/field.h"

// The prints people leave in sand and snow (docs/design/overworld-view.md, Prints): which there are, from one picture to
// the next. Only the drawing reads them.
namespace pt::apps {

enum class PrintGround : std::uint8_t { Sand, Snow, DeepSnow };
// What a tile of this behaviour keeps prints as; some do only for who is not up on the bridge over it.
[[nodiscard]] std::optional<PrintGround> printsOn(std::uint8_t behaviour, bool onBridge);

// Of fldeff.narc: the print of a step `way`, `before` the way of the step it follows without a stop, if any.
[[nodiscard]] std::uint32_t printModel(PrintGround ground, bool isBike, sim::Facing way, std::optional<sim::Facing> before);

// How opaque a print is this many frames after it was made, of 31; 0 when it is gone.
[[nodiscard]] std::uint8_t printAlpha(std::uint64_t age);

struct Print {
	std::uint32_t model = 0;  // of fldeff.narc
	std::array<std::int32_t, 2> tile{};
	std::int32_t y = 0;       // the height of who made it, 20.12
	std::uint64_t since = 0;  // the field's frame it was made
	bool operator==(const Print &) const = default;
};

class Prints {
public:
	enum class Makes : std::uint8_t { None, Feet, Bicycle };
	using GroundAt = std::function<rom::Result<std::optional<PrintGround>>(std::array<std::int32_t, 2> tile, bool onBridge)>;
	using MakesOf = std::function<Makes(std::uint16_t look)>;
	// Brings the prints to `state`, whose player looks `playerLook`. After a warp, a step back in time or a long gap
	// there are none.
	[[nodiscard]] rom::Result<void> follow(const sim::FieldState &state, std::uint16_t playerLook, const GroundAt &groundAt,
										   const MakesOf &makesOf);
	const std::vector<Print> &all() const { return prints_; }

private:
	struct Walker {
		std::array<std::int32_t, 2> tile{};
		std::optional<sim::Facing> way;  // of the last step, until they turn where they stand
	};
	rom::Result<void> followOne(std::int32_t key, const sim::Person &person, Makes makes, bool onBridge, std::uint64_t frames,
								const GroundAt &groundAt);
	std::uint16_t zone_ = 0;
	std::uint64_t frames_ = 0;
	std::map<std::int32_t, Walker> walkers_;
	std::vector<Print> prints_;
};

}  // namespace pt::apps
