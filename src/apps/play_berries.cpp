// The berry patches as play keeps them: from the save and back, what the scripts read of the patch talked to, and
// the changes they ask of it (docs/design/berries.md, Commands). Also where 516's warp leads.

#include "apps/play.h"

#include <format>

#include <cstdlib>
#include <utility>

#include "sim/berries.h"
#include "sim/berries_watering.h"
#include "sim/daily.h"
#include "sim/field_parts.h"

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

PoffinCase emptyPoffinCase() {
	PoffinCase c{};
	for (std::size_t at = 0; at < c.size(); at += formats::kPoffinSlotBytes) {
		c[at] = formats::kNoPoffin;
	}
	return c;
}

rom::Result<void> takePoffins(PoffinCase &poffinCase, script::ScriptState &scripts) {
	for (const script::Poffin &p : std::exchange(scripts.poffinsMade, {})) {
		std::size_t at = 0;
		while (at < poffinCase.size() && poffinCase[at] != formats::kNoPoffin) {
			at += formats::kPoffinSlotBytes;
		}
		if (at >= poffinCase.size()) {
			return std::unexpected(rom::Error{"649 made a Poffin, and the case has no free slot"});
		}
		std::ranges::copy(p, poffinCase.begin() + static_cast<std::ptrdiff_t>(at));
	}
	return {};
}

sim::clock::Moment startReading(const std::array<std::uint8_t, 3> &date, std::uint8_t hour, std::uint8_t minute,
								std::uint8_t second) {
	const sim::clock::Moment m{date[0], date[1], date[2], 0, hour, minute, second};
	return sim::clock::after(m, 0);  // its weekday
}

rom::Result<void> Game::tickField(const sim::FieldState &state, const sim::FieldState &next,
								  script::ScriptState &scripts, Garden &garden, sim::clock::Stored &clock,
								  sim::Lcg &field) const {
	// The patch scan (tools/harness/berry_active.py): the first field frame on a new tile, not a warp's, marks every
	// patch person in view active. Play takes the zone's people for the view (`guess` on the game's box).
	const std::int32_t dx = next.x - state.x, dz = next.z - state.z;
	if (next.zone == state.zone && std::abs(dx) + std::abs(dz) == 1) {
		for (const sim::Person &p : next.people) {
			if (p.look != sim::berries::kPatchLook) {
				continue;
			}
			auto e = world_->talkEvent(next.zone, p.index);
			if (!e) {
				return std::unexpected(e.error());
			}
			if (e->parameter < fb::kPatches && !garden.unread[e->parameter]) {
				garden.patches[e->parameter].active = true;
			}
		}
	}
	// The tick: every field frame no script holds (`guess`: the game skips it while the field is held).
	if (!scripts.contexts.empty()) {
		return {};
	}
	const sim::clock::Passed passed = sim::clock::tick(clock, now());
	if (passed.days > 0) {
		const script::TowerPoints saved = startSave_ ? startSave_->towerPoints : script::TowerPoints{};
		if (auto day = sim::daily::pass(scripts, field, next.zone, passed.days, saved); !day) {
			return std::unexpected(rom::Error{"a new day: " + day.error().message});
		}
	}
	if (passed.minutes > 0) {
		sim::berries::grow(garden.patches, growth_, passed.minutes);
		sim::honey::pass(scripts.honey, passed.minutes);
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

TreeShakes shakingTrees(const formats::Honey &honey, const sim::honey::Zones &zones, std::optional<std::uint8_t> still) {
	TreeShakes out;
	for (std::size_t i = 0; i < zones.size(); ++i) {
		const formats::HoneyTree &tree = honey.trees[i];
		if (still == i) {
			out.push_back({zones[i], 0});
		} else if (tree.shake != 0 && sim::honey::look(tree) == sim::honey::Tree::Ready) {
			out.push_back({zones[i], tree.shake});
		}
	}
	return out;
}

void giveHoney(script::Input &told, const sim::honey::Tables &tables, const sim::wild::State &wild, std::uint16_t zone) {
	const auto tree = sim::honey::treeOf(tables.zones, zone);
	if (!tree) {
		return;
	}
	const bool highLevels = !wild.party.empty() && !wild.party.front().egg &&
							sim::honey::raisesLevels(static_cast<std::uint8_t>(wild.party.front().ability));
	told.honey = script::HoneyInput{
		.tree = *tree,
		.look = [](const formats::HoneyTree &t) { return std::to_underlying(sim::honey::look(t)); },
		.slather =
			[tree = *tree, id = wild.trainerId](formats::Honey &honey, std::uint32_t &field) {
				sim::Lcg draws{field};
				sim::honey::slather(honey, tree, id, draws);
				field = draws.state;
			},
		.meet = [species = tables.species, highLevels](const formats::HoneyTree &t,
													   std::uint32_t &field) -> rom::Result<script::HoneyMet> {
			sim::Lcg draws{field};
			auto met = sim::honey::meet(species, t, highLevels, draws);
			if (!met) {
				return std::unexpected(met.error());
			}
			field = draws.state;
			return script::HoneyMet{met->species, met->level};
		}};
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

rom::Result<std::optional<sim::FieldState>> Game::waterStep(const sim::FieldState &state, script::ScriptState &scripts,
															Garden &garden, const sim::FieldInput &pad) const {
	if (!script::wateringHolds(scripts.watering)) {
		return std::nullopt;
	}
	sim::FieldState next = state;
	++next.frames;
	auto waters = sim::berries::waterFrame(*scripts.watering, next, pad, [&](sim::Facing way) {
		const auto [dx, dz] = sim::field_parts::ahead(way);
		return world_->stops(state, state.x + dx, state.z + dz, way, state.y, true);
	});
	if (!waters) {
		return std::unexpected(waters.error());
	}
	if (*waters) {
		const auto [dx, dz] = sim::field_parts::ahead(static_cast<sim::Facing>(scripts.watering->row));
		const auto patch = std::ranges::find_if(next.people, [&](const sim::Person &p) {
			return p.look == sim::berries::kPatchLook && p.x == next.x + dx && p.z == next.z + dz;
		});
		if (patch != next.people.end()) {
			auto e = world_->talkEvent(next.zone, patch->index);
			if (!e) {
				return std::unexpected(e.error());
			}
			if (e->parameter < fb::kPatches && !garden.unread[e->parameter]) {
				sim::berries::water(garden.patches[e->parameter]);
			}
		}
	}
	return std::optional(std::move(next));
}

}  // namespace pt::apps
