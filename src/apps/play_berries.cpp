// The berry patches as play keeps them: from the save and back, what the scripts read of the patch talked to, and
// the changes they ask of it (docs/design/berries.md, Commands). Also where 516's warp leads.

#include "apps/play.h"

#include <format>

#include "sim/berries.h"

namespace pt::apps {

namespace fb = formats::berries;

Garden gardenOf(std::span<const std::uint8_t> records) {
	Garden g;
	for (std::size_t n = 0; n < fb::kPatches; ++n) {
		const auto record = records.subspan(fb::kPatchBytes * n, fb::kPatchBytes);
		auto p = fb::readPatch(rom::Bytes(record.begin(), record.end()));
		if (p) {
			g.patches[n] = *p;
		} else {
			g.unread[n] = true;
		}
	}
	return g;
}

fb::PatchRecords gardenRecords(const Garden &g, std::span<const std::uint8_t> saved) {
	fb::PatchRecords out{};
	for (std::size_t n = 0; n < fb::kPatches; ++n) {
		const auto at = out.begin() + static_cast<std::ptrdiff_t>(fb::kPatchBytes * n);
		if (g.unread[n] && saved.size() == out.size()) {
			std::copy_n(saved.begin() + static_cast<std::ptrdiff_t>(fb::kPatchBytes * n), fb::kPatchBytes, at);
		} else {
			std::ranges::copy(fb::patchBytes(g.patches[n]), at);
		}
	}
	return out;
}

std::optional<script::BerryTree> treeOf(const Garden &g, std::uint16_t patch) {
	if (patch >= fb::kPatches || g.unread[patch]) {
		return std::nullopt;
	}
	const fb::Patch &p = g.patches[patch];
	return script::BerryTree{p.berry, p.stage, p.mulch, p.moisture, p.berries};
}

rom::Result<void> takeTreeChanges(Garden &g, script::ScriptState &scripts, std::optional<std::uint16_t> patch,
								  const fb::GrowthTable &growth) {
	const bool asked = scripts.berriesPicked || scripts.mulchLaid || !scripts.berriesPlanted.empty();
	if (!asked) {
		return {};
	}
	if (!patch || *patch >= fb::kPatches) {
		return std::unexpected(rom::Error{"a script changes a berry patch, and the person talked to is none"});
	}
	fb::Patch &p = g.patches[*patch];
	g.unread[*patch] = false;
	if (std::exchange(scripts.berriesPicked, false)) {
		p = {};
	}
	if (const auto mulch = std::exchange(scripts.mulchLaid, std::nullopt)) {
		p.mulch = *mulch;
	}
	for (const std::uint8_t berry : std::exchange(scripts.berriesPlanted, {})) {
		sim::berries::plant(p, berry, growth);
	}
	return {};
}

std::optional<script::WarpTo> Game::returnWarp(const formats::LocationRecord &point) const {
	constexpr std::uint32_t kFacings = 4, kMostZone = 0xFFFF;
	if (point.zone > kMostZone || point.facing >= kFacings) {
		return std::nullopt;
	}
	const auto zone = static_cast<std::uint16_t>(point.zone);
	const auto facing = static_cast<std::uint8_t>(point.facing);
	if (point.warp == formats::kNoWarp) {
		return script::WarpTo{zone, static_cast<std::uint16_t>(point.x), static_cast<std::uint16_t>(point.z), facing};
	}
	auto warp = world_->warp(zone, point.warp);
	if (!warp) {
		return std::nullopt;
	}
	return script::WarpTo{zone, warp->x, warp->z, facing};
}

std::optional<std::uint16_t> Game::talkedPatch(const sim::FieldState &state) const {
	if (!state.talking) {
		return std::nullopt;
	}
	const auto e = world_->talkEvent(state.zone, *state.talking);
	if (!e || e->look != sim::berries::kPatchLook || e->parameter >= fb::kPatches) {
		return std::nullopt;
	}
	return e->parameter;
}

}  // namespace pt::apps
