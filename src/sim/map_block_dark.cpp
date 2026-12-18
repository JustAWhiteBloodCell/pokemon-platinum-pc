#include <format>
#include <string>

#include "sim/field_parts.h"
#include "sim/map_block.h"

// Kind 2: the Hearthome Gym's dark rooms (docs/design/map-blocks.md, Kind 2).
namespace pt::sim::map_block {
namespace {

std::unexpected<rom::Error> fail(std::string message) {
	return std::unexpected(rom::Error{std::move(message)});
}

// The sight kinds that look (the event's word 6): one way, or all four.
constexpr std::uint16_t kOneWay = 1, kAllWays = 2;

Facing back(Facing f) {
	switch (f) {
	case Facing::Up: return Facing::Down;
	case Facing::Down: return Facing::Up;
	case Facing::Left: return Facing::Right;
	case Facing::Right: return Facing::Left;
	}
	return f;
}

Result<std::uint16_t> trainerOf(std::uint16_t script) {
	if (script >= kSecondTrainerScripts) {
		return static_cast<std::uint16_t>(script - (kSecondTrainerScripts - 1));
	}
	if (script >= kFirstTrainerScript) {
		return static_cast<std::uint16_t>(script - (kFirstTrainerScript - 1));
	}
	return fail(std::format("a trainer seen in the dark has script {}, which names no trainer", script));
}

}  // namespace

Result<std::optional<Seen>> darkSight(FieldWorld &world, const FieldState &state,
									  const script::ScriptState &scripts) {
	const auto [dx, dz] = field_parts::ahead(state.facing);
	const Facing way = back(state.facing);
	for (const Person &p : state.people) {
		if (p.hidden || (p.sight != kOneWay && p.sight != kAllWays)) {
			continue;
		}
		const std::int32_t along = dx != 0 ? (p.x - state.x) * dx : (p.z - state.z) * dz;
		const bool inLine = dx != 0 ? p.z == state.z : p.x == state.x;
		if (!inLine || along < 1 || along > kDarkRange) {
			continue;
		}
		// The line from the trainer back to the player, as the ordinary sight tests it.
		bool open = true;
		for (std::int32_t k = 1; k <= along && open; ++k) {
			auto stopped = world.stops(state, p.x - dx * k, p.z - dz * k, way, p.y, k < along);
			if (!stopped) {
				return std::unexpected(stopped.error());
			}
			open = !*stopped;
		}
		if (!open) {
			continue;
		}
		auto trainer = trainerOf(p.script);
		if (!trainer) {
			return std::unexpected(trainer.error());
		}
		auto beaten = script::flag(scripts, static_cast<std::uint16_t>(kFirstBeatenFlag + *trainer));
		if (!beaten) {
			return fail(beaten.error().message);
		}
		if (!*beaten) {
			return Seen{p.index, *trainer, way, static_cast<std::uint8_t>(along)};
		}
	}
	return std::nullopt;
}

}  // namespace pt::sim::map_block
