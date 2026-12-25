// The Poké Radar in play (docs/re/encounters.md, The Poké Radar): where it can be used, and a step's part in it.

#include "apps/play.h"

#include <algorithm>

#include "apps/play_parts.h"
#include "formats/gamescript.h"
#include "sim/bag.h"

namespace pt::apps {
namespace {

using sim::wild::kPokeRadar;
constexpr std::uint8_t kGrass = 2;  // the tile behaviour a patch can stand on

}  // namespace

namespace parts {

sim::radar::Radar radarOf(const formats::Save &save) {
	sim::radar::Radar radar;
	radar.charge = std::min(save.radarCharge, sim::radar::kFullCharge);
	for (std::size_t i = 0; i < radar.best.size(); ++i) {
		radar.best[i] = {.species = save.radarChains[i].species, .length = save.radarChains[i].length};
	}
	return radar;
}

void putRadar(formats::Save &save, const sim::radar::Radar &radar) {
	save.radarCharge = radar.charge;
	for (std::size_t i = 0; i < radar.best.size(); ++i) {
		save.radarChains[i] = {.species = radar.best[i].species, .length = radar.best[i].length};
	}
}

}  // namespace parts

sim::wild::RadarPlace Game::radarPlace(const sim::FieldState &at) const {
	const auto isGrass = [this, zone = at.zone, y = at.y](std::int32_t x, std::int32_t z) {
		constexpr std::int64_t kBehaviour = 0xFF;  // the permission word's low byte (maps.md)
		const auto permission = world_->permission(zone, x, z);
		if (!permission || *permission == sim::FieldWorld::none || (*permission & kBehaviour) != kGrass) {
			return false;
		}
		const auto height = world_->height(zone, x, z, y);
		return height && *height == y;
	};
	return {.x = at.x, .z = at.z, .isGrass = isGrass};
}

rom::Result<void> Game::chargeRadar(sim::wild::State &wild) const {
	auto held = sim::bag::count(wild.bag, wildWorld_->itemPockets, kPokeRadar);
	if (!held) {
		return std::unexpected(held.error());
	}
	if (*held > 0) {
		sim::radar::charge(wild.radar);
	}
	return {};
}

std::optional<sim::FieldState> Game::radarStep(const sim::FieldState &state, sim::wild::State &wild) const {
	return sim::radar::shake(wild.radar) ? std::optional(state) : std::nullopt;
}

rom::Result<sim::fishing::Check> Game::checkRadar() const {
	using sim::fishing::Check;
	auto companion = script::flag(scripts_, sim::kCompanionFlag);
	if (!companion) {
		return std::unexpected(rom::Error{companion.error().message});
	}
	if (*companion) {
		return Check::Companion;
	}
	const bool allowed = state_.ride == sim::Ride::Walk && radarPlace(state_).isGrass(state_.x, state_.z);
	return allowed ? Check::Allowed : Check::NotHere;
}

rom::Result<void> Game::useRadar() {
	constexpr std::uint16_t kNotCharged = 0x230A, kNoPatch = 0x230B, kStepsMissing = 0x8000;
	auto check = checkRadar();
	if (!check) {
		return std::unexpected(check.error());
	}
	if (*check != sim::fishing::Check::Allowed) {
		return std::unexpected(rom::Error{"the Poké Radar is not allowed here"});
	}
	const auto missing = static_cast<std::uint16_t>(sim::radar::kFullCharge - wild_.radar.charge);
	sim::wild::State wild = wild_;
	const sim::wild::RadarUse used = sim::wild::useRadar(wild, radarPlace(state_));
	if (used != sim::wild::RadarUse::Placed) {
		script::ScriptState scripts = scripts_;
		const std::uint16_t number = used == sim::wild::RadarUse::NotCharged ? kNotCharged : kNoPatch;
		if (auto started = script::start(scripts, files_, formats::resolveScript(number, 0, 0)); !started) {
			return std::unexpected(rom::Error{"the Poké Radar: " + started.error().message});
		}
		scripts.number = number;
		if (auto set = script::setVariable(scripts, kStepsMissing, missing); !set) {
			return std::unexpected(rom::Error{set.error().message});
		}
		scripts_ = std::move(scripts);
	}
	wild_ = std::move(wild);
	return {};
}

}  // namespace pt::apps
