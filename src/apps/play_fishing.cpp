#include "apps/play.h"

#include <array>
#include <optional>
#include <utility>

#include "sim/field_parts.h"

// The rods in play (field-movement.md, Fishing): where one can be used, and the cast's sounds, lines and end. Its course
// is the rules' (sim/fishing.h).
namespace pt::apps {

rom::Result<std::optional<std::uint8_t>> Game::facedBehaviour(const sim::FieldState &state) const {
	const auto [dx, dz] = sim::field_parts::ahead(state.facing);
	auto permission = world_->permission(state.zone, state.x + dx, state.z + dz);
	if (!permission) {
		return std::unexpected(permission.error());
	}
	if (*permission == sim::FieldWorld::none) {
		return std::nullopt;
	}
	constexpr std::int64_t kBehaviour = 0xFF;  // the permission word's low byte (maps.md)
	return static_cast<std::uint8_t>(*permission & kBehaviour);
}

rom::Result<sim::fishing::Check> Game::checkRod() const {
	using sim::fishing::Check;
	constexpr std::uint16_t kFirstRefused = 573, kLastRefused = 583;
	auto companion = script::flag(scripts_, sim::kCompanionFlag);
	if (!companion) {
		return std::unexpected(rom::Error{companion.error().message});
	}
	if (*companion) {
		return Check::Companion;
	}
	if (state_.zone >= kFirstRefused && state_.zone <= kLastRefused) {
		return Check::NotInZone;
	}
	auto faced = facedBehaviour(state_);
	if (!faced) {
		return std::unexpected(faced.error());
	}
	const bool water = !state_.onBridge && *faced && (wildWorld_->tiles[**faced] & sim::wild::waterBit) != 0;
	return water ? Check::Allowed : Check::NotHere;
}

std::optional<script::Message> Game::rodRefusal(sim::fishing::Check check) {
	constexpr std::uint16_t kItemBank = 7, kCompanionEntry = 111, kZoneEntry = 112;
	constexpr std::uint16_t kNotNowBank = 213, kNotNowEntry = 36;
	switch (check) {
	case sim::fishing::Check::Allowed: return std::nullopt;
	case sim::fishing::Check::Companion: return script::Message{kItemBank, kCompanionEntry};
	case sim::fishing::Check::NotInZone: return script::Message{kItemBank, kZoneEntry};
	case sim::fishing::Check::NotHere: break;
	}
	return script::Message{kNotNowBank, kNotNowEntry};
}

rom::Result<void> Game::useRod(sim::fishing::Rod rod) {
	auto check = checkRod();
	if (!check) {
		return std::unexpected(check.error());
	}
	if (*check != sim::fishing::Check::Allowed) {
		return std::unexpected(rom::Error{"a rod is not allowed here"});
	}
	return sim::wild::castRod(wild_, *wildWorld_, state_.zone, rod);
}

rom::Result<std::optional<sim::FieldState>> Game::rodStep(const sim::FieldState &state, script::ScriptState &scripts,
														  sim::wild::State &wild, bool press,
														  std::vector<std::uint16_t> &sounds) const {
	using sim::fishing::Event;
	if (!wild.cast) {
		return std::nullopt;
	}
	constexpr std::uint16_t kThrownSound = 0x650, kBittenSound = 0x5DD, kLines = 213;
	constexpr std::array<std::uint16_t, 4> kEntries{0x36, 0x37, 0x38, 0x39};  // by sim::fishing::End
	sim::fishing::Cast &cast = *wild.cast;
	if (cast.stage == sim::fishing::Stage::Telling && !scripts.message) {
		sim::fishing::closed(cast);
	}
	sim::FieldState next = state;
	switch (sim::fishing::step(cast, wild.field, press)) {
	case Event::None: break;
	case Event::Thrown: sounds.push_back(kThrownSound); break;
	case Event::Bitten: sounds.push_back(kBittenSound); break;
	case Event::Told:
		scripts.message = script::Message{kLines, kEntries[static_cast<std::size_t>(cast.end)]};
		scripts.windowOpen = scripts.fieldNote = true;
		scripts.buffers[0] = script::Text::PlayerName;
		break;
	case Event::Over: {
		auto faced = facedBehaviour(state);
		if (!faced) {
			return std::unexpected(faced.error());
		}
		if (auto ended = sim::wild::endCast(wild, *wildWorld_, state.zone, faced->value_or(0)); !ended) {
			return std::unexpected(ended.error());
		}
		break;
	}
	}
	return std::optional(std::move(next));
}

}  // namespace pt::apps
