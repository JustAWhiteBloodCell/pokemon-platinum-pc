#include "sim/field.h"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <limits>
#include <string>
#include <utility>
#include "formats/encounters.h"
#include "fs/tree.h"
#include "script/movement.h"
#include "sim/field_holes.h"
#include "sim/field_parts.h"

namespace pt::sim {

using namespace field_parts;

FieldWorld::FieldWorld(std::unique_ptr<FieldSource> source) : source_(std::move(source)) {}

Result<const FieldGrid *> FieldWorld::gridFor(std::uint16_t zone) {
	if (!gridOf_.contains(zone)) {
		auto number = source_->gridOf(zone);
		if (!number) {
			return std::unexpected(number.error());
		}
		gridOf_[zone] = *number;
	}
	const std::uint16_t number = gridOf_[zone];
	if (!grids_.contains(number)) {
		auto grid = source_->grid(number);
		if (!grid) {
			return std::unexpected(grid.error());
		}
		if (grid->blocks.size() != std::size_t{grid->width} * grid->height ||
			(!grid->zones.empty() && grid->zones.size() != grid->blocks.size())) {
			return fail("grid " + std::to_string(number) + ": planes of the wrong size");
		}
		grids_[number] = std::move(*grid);
	}
	return &grids_[number];
}

Result<const std::vector<formats::Warp> *> FieldWorld::warpsOf(std::uint16_t zone) {
	if (!warps_.contains(zone)) {
		auto w = source_->warps(zone);
		if (!w) {
			return std::unexpected(w.error());
		}
		warps_[zone] = std::move(*w);
	}
	return &warps_[zone];
}

namespace {

// The cell and the tile within its block, if the tile is on the grid.
struct Place {
	std::size_t cell = 0;
	std::int32_t lx = 0, lz = 0;
};

std::optional<Place> placeOf(const FieldGrid &g, std::int32_t x, std::int32_t z) {
	if (x < 0 || z < 0 || x >= g.width * kBlockTiles || z >= g.height * kBlockTiles) {
		return std::nullopt;
	}
	return Place{static_cast<std::size_t>(z / kBlockTiles) * g.width + static_cast<std::size_t>(x / kBlockTiles),
				 x % kBlockTiles, z % kBlockTiles};
}

// Whether `people` hold the record's person: the same id from the same zone, a listed person's zone that of its
// record, any other the zone's own (distortion-world.md, Listed people at a field start).
bool upAlready(std::span<const Person> people, std::span<const ListedRecord> records, std::uint16_t zone,
			   const ListedRecord &r) {
	return std::ranges::any_of(people, [&](const Person &p) {
		const std::size_t at = std::size_t{p.index} - kFirstListedIndex;
		const std::uint16_t from = p.index >= kFirstListedIndex && at < records.size() ? records[at].zone : zone;
		return p.id == r.person.id && from == r.zone;
	});
}

}  // namespace

Result<std::int64_t> FieldWorld::permission(std::uint16_t zone, std::int32_t x, std::int32_t z) {
	auto g = gridFor(zone);
	if (!g) {
		return std::unexpected(g.error());
	}
	const auto at = placeOf(**g, x, z);
	if (!at || !(*g)->blocks[at->cell]) {
		return none;
	}
	// Rows by z (maps.md).
	return (*g)->blocks[at->cell]->permissions[static_cast<std::size_t>(at->lz * kBlockTiles + at->lx)];
}

Result<bool> FieldWorld::gymBlocks(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int64_t count) {
	if (!gym_) {
		auto read = source_->gymGrid();
		if (!read) {
			return std::unexpected(read.error());
		}
		if (read->cells.size() != kGymGrids * kGymGridCells) {
			return fail(std::format("the Eterna Gym's grids hold {} bytes", read->cells.size()));
		}
		gym_ = std::move(*read);
	}
	const std::int32_t gx = x - kGymGridX, gz = z - kGymGridZ;
	if (zone != gym_->zone || count < 0 || count >= std::int64_t{kGymGrids} || gx < 0 || gz < 0 || gx >= kGymGridSide ||
		gz >= kGymGridSide) {
		return false;
	}
	return gym_->cells[static_cast<std::size_t>(count) * kGymGridCells + static_cast<std::size_t>(gz * kGymGridSide + gx)] != 0;
}

Result<bool> FieldWorld::walkwayBlocks(std::int32_t x, std::int32_t z, std::int64_t input) {
	if (input < 0 || input >= std::int64_t{script::kWalkwayRooms} * script::kRotations) {
		return false;
	}
	if (!walkways_) {
		auto read = source_->walkways();
		if (!read) {
			return std::unexpected(read.error());
		}
		walkways_ = std::move(*read);
	}
	const WalkwayRoom &room = (*walkways_)[static_cast<std::size_t>(input / script::kRotations)];
	for (const std::uint8_t i : room.blocking[static_cast<std::size_t>(input % script::kRotations)]) {
		if (i >= room.rects.size()) {
			return fail(std::format("the walkways list rectangle {} of {}", i, room.rects.size()));
		}
		const WalkwayRect &r = room.rects[i];
		if (x >= r.x && x < r.x + r.width && z >= r.z && z < r.z + r.depth) {
			return true;
		}
	}
	return false;
}

Result<std::optional<std::uint16_t>> FieldWorld::doorAt(std::uint16_t zone, std::int32_t x, std::int32_t z,
															  std::span<const std::uint32_t> doors) {
	auto prop = propIn(zone, {x - 1, x + 2}, {z, z + 1}, doors);
	if (!prop) {
		return std::unexpected(prop.error());
	}
	return *prop ? std::optional{(*prop)->model} : std::nullopt;
}

Result<std::optional<std::uint16_t>> FieldWorld::propOn(std::uint16_t zone, std::int32_t x, std::int32_t z,
															  std::span<const std::uint32_t> models) {
	auto prop = propIn(zone, {x, x}, {z, z}, models);
	if (!prop) {
		return std::unexpected(prop.error());
	}
	return *prop ? std::optional{(*prop)->model} : std::nullopt;
}

Result<std::optional<script::PropAt>> FieldWorld::propNear(std::uint16_t zone, std::int32_t x, std::int32_t z,
															 std::span<const std::uint32_t> models) {
	return propIn(zone, {x, x}, {z, z}, models, true);
}

Result<std::optional<script::PropAt>> FieldWorld::propIn(std::uint16_t zone, std::array<std::int32_t, 2> xs,
														 std::array<std::int32_t, 2> zs,
														 std::span<const std::uint32_t> models, bool anyTile) {
	auto g = gridFor(zone);
	if (!g) {
		return std::unexpected(g.error());
	}
	const FieldGrid &grid = **g;
	// A placement may lie past its block's edge (maps.md), so the blocks beside the range are searched too.
	const auto blockOf = [](std::int32_t t) { return t < 0 ? -1 : t / kBlockTiles; };
	for (std::int32_t bz = blockOf(zs[0]) - 1; bz <= blockOf(zs[1]) + 1; ++bz) {
		for (std::int32_t bx = blockOf(xs[0]) - 1; bx <= blockOf(xs[1]) + 1; ++bx) {
			if (bx < 0 || bz < 0 || bx >= grid.width || bz >= grid.height) {
				continue;
			}
			const auto &block = grid.blocks[static_cast<std::size_t>(bz) * grid.width + static_cast<std::size_t>(bx)];
			if (!block) {
				continue;
			}
			for (const formats::Placement &p : block->placements) {
				if (std::ranges::find(models, p.model) == models.end()) {
					continue;
				}
				// From the block's centre in 20.12 units to the tile, 16 units a tile.
				constexpr std::int64_t kToCorner = kHalfBlock << kFractionBits;
				const std::int64_t tx = bx * kBlockTiles + ((std::int64_t{p.position[0]} + kToCorner) >> kTileBits);
				const std::int64_t tz = bz * kBlockTiles + ((std::int64_t{p.position[2]} + kToCorner) >> kTileBits);
				constexpr std::int64_t kMostTile = 0xFFFF;
				const bool inRange = tx >= xs[0] && tx <= xs[1] && tz >= zs[0] && tz <= zs[1];
				if ((anyTile || inRange) && tx >= 0 && tz >= 0 && tx <= kMostTile && tz <= kMostTile) {
					return script::PropAt{static_cast<std::uint16_t>(p.model), static_cast<std::uint16_t>(tx),
										  static_cast<std::uint16_t>(tz)};
				}
			}
		}
	}
	return std::nullopt;
}

Result<std::int64_t> FieldWorld::height(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int32_t y) {
	return heightAt(zone, x, z, y, 0, 0);
}

Result<std::int64_t> FieldWorld::rise(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int32_t y, Facing way) {
	constexpr auto kToEdge = static_cast<std::int32_t>((kTileSize / 2 - 1) * kOneUnit);  // the last unit inside the tile
	const auto [dx, dz] = field_parts::ahead(way);
	auto middle = heightAt(zone, x, z, y, 0, 0);
	auto edge = middle ? heightAt(zone, x, z, y, dx * kToEdge, dz * kToEdge) : middle;
	if (!edge) {
		return edge;
	}
	return *middle == noHeight || *edge == noHeight ? 0 : *edge - *middle;
}

Result<std::int64_t> FieldWorld::heightAt(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int32_t y,
										  std::int32_t offX, std::int32_t offZ) {
	auto g = gridFor(zone);
	if (!g) {
		return std::unexpected(g.error());
	}
	const auto at = placeOf(**g, x, z);
	if (!at || !(*g)->blocks[at->cell]) {
		return noHeight;
	}
	const formats::HeightMap &h = (*g)->blocks[at->cell]->heights;
	// From the block's centre (maps.md: plates are in the block's own units, from its centre).
	const auto place = [](std::int64_t t, std::int32_t off) {
		return (t * kTileSize + kTileSize / 2 - kHalfBlock) * kOneUnit + off;
	};
	const std::int64_t px = place(at->lx, offX), pz = place(at->lz, offZ);
	const auto strip = std::ranges::find_if(h.strips, [&](const formats::Strip &s) { return s.value >= pz; });
	if (strip == h.strips.end()) {
		return noHeight;
	}
	std::int64_t best = noHeight;
	for (std::size_t k = strip->first; k < std::size_t{strip->first} + strip->count && k < h.access.size(); ++k) {
		if (h.access[k] >= h.plates.size()) {
			continue;
		}
		const formats::Plate &p = h.plates[h.access[k]];
		if (p.low >= h.points.size() || p.high >= h.points.size() || p.normal >= h.normals.size() ||
			p.constant >= h.constants.size()) {
			continue;
		}
		const auto &lo = h.points[p.low], &hi = h.points[p.high];
		if (px < lo[0] || px > hi[0] || pz < lo[1] || pz > hi[1]) {
			continue;
		}
		const auto &n = h.normals[p.normal];
		if (n[1] == 0) {
			continue;
		}
		// n . (x, y, z) + d = 0 (maps.md, Height).
		const std::int64_t sum = (n[0] * px + n[2] * pz) / kOneUnit + h.constants[p.constant];
		const std::int64_t plateY = -sum * kOneUnit / n[1];
		if (best == noHeight || std::abs(plateY - y) < std::abs(best - y)) {
			best = plateY;
		}
	}
	return best;
}

Result<void> FieldWorld::followGround(const FieldState &before, FieldState &state) {
	const std::int32_t height0 = before.zone == state.zone ? before.y + before.groundRise : state.y;
	state.groundRise = 0;
	if (state.length > 0 || state.climb) {
		auto own = height(state.zone, state.x, state.z, state.y);
		if (!own) {
			return std::unexpected(own.error());
		}
		if (*own == state.y) {  // not on a lift or on another floor that is not the ground's
			const auto at = position(state);
			const auto tile = [](std::int32_t v) {
				return v >= 0 ? v / kTileUnits : (v - kTileUnits + 1) / kTileUnits;
			};
			const auto fromMiddle = [&](std::int32_t v) {
				return v - tile(v) * kTileUnits - kTileUnits / 2;
			};
			auto under = heightAt(state.zone, tile(at[0]), tile(at[2]), height0, fromMiddle(at[0]), fromMiddle(at[2]));
			if (!under) {
				return std::unexpected(under.error());
			}
			if (*under != noHeight) {
				state.groundRise = static_cast<std::int32_t>(*under) - state.y;
			}
		}
	}
	constexpr std::int64_t kJump = std::int64_t{4} * kTileUnits;  // farther than any motion goes in a frame
	const auto was = cameraFocus(before), now = cameraFocus(state);
	const bool jumped = std::abs(std::int64_t{now[0]} - was[0]) + std::abs(std::int64_t{now[2]} - was[2]) > kJump;
	CameraHeights &heights = state.cameraHeights;
	if (state.zone != before.zone && state.distortionField.ride) {
		// A lift of the Distortion World goes on in the next zone, whose heights count from another floor.
		for (std::int32_t &h : heights.seen) {
			h += now[1] - was[1];
		}
	} else if (!heights.begun || jumped) {
		heights.seen.fill(now[1]);
	}
	heights.begun = true;
	std::ranges::rotate(heights.seen, heights.seen.begin() + 1);
	heights.seen.back() = now[1];
	return {};
}

Result<std::int64_t> FieldWorld::zoneAt(std::uint16_t zone, std::int32_t x, std::int32_t z) {
	auto g = gridFor(zone);
	if (!g) {
		return std::unexpected(g.error());
	}
	const auto at = placeOf(**g, x, z);
	if (!at || (*g)->zones.empty()) {
		return zone;
	}
	return (*g)->zones[at->cell];
}

Result<std::int64_t> FieldWorld::warpAt(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int64_t from) {
	auto w = warpsOf(zone);
	if (!w) {
		return std::unexpected(w.error());
	}
	for (std::size_t i = from < 0 ? 0 : static_cast<std::size_t>(from); i < (*w)->size(); ++i) {
		if ((**w)[i].x == x && (**w)[i].z == z) {
			return static_cast<std::int64_t>(i);
		}
	}
	return none;
}

Result<formats::Warp> FieldWorld::warp(std::uint16_t zone, std::int64_t index) {
	auto w = warpsOf(zone);
	if (!w) {
		return std::unexpected(w.error());
	}
	if (index < 0 || static_cast<std::size_t>(index) >= (*w)->size()) {
		return fail("zone " + std::to_string(zone) + " has no warp " + std::to_string(index));
	}
	return (**w)[static_cast<std::size_t>(index)];
}

constexpr std::uint16_t kFirstLookVariable = 0x4020;

Result<std::optional<Person>> FieldWorld::personOf(std::uint16_t zone, std::size_t index, const formats::Person &e,
												   const script::ScriptState &scripts, formats::tornworld::Tile origin) {
	// An event with no script has a zone's number in place of a flag, and its person is always there (field-movement.md,
	// People named by id).
	if (e.script != formats::Person::noScript) {
		auto flagged = script::flag(scripts, e.flag);
		if (!flagged) {
			return fail(std::format("zone {} person {}: {}", zone, index, flagged.error().message));
		}
		if (*flagged) {
			return std::nullopt;
		}
	}
	Person p;
	p.index = static_cast<std::uint16_t>(index);
	p.id = e.id;
	p.flag = e.flag;
	p.scriptless = e.script == formats::Person::noScript;
	p.script = e.script;
	p.sight = e.kind;
	p.range = e.parameter;
	p.look = e.look;
	p.movement = e.movement;
	p.own.rangeX = static_cast<std::int16_t>(e.rangeX);
	p.own.rangeZ = static_cast<std::int16_t>(e.rangeZ);
	p.own.stopAfter = e.stopAfter;
	if (namesVariable(e.look)) {
		auto look = script::variable(scripts, static_cast<std::uint16_t>(kFirstLookVariable + e.look - kFirstVariableLook));
		if (!look) {
			return fail(std::format("zone {} person {}: {}", zone, index, look.error().message));
		}
		p.look = *look;
	}
	p.x = e.x - origin.x;
	p.z = e.z - origin.z;
	p.own.homeX = p.x;
	p.own.homeZ = p.z;
	p.facing = e.facing <= value(Facing::Right) ? static_cast<Facing>(e.facing) : Facing::Down;
	// The event's height word is in tiles (events.md), and the person stands on the ground nearest it. A Distortion World
	// listed person's is in the shared space, as its x and z (581's Cyrus: 65, a tile over the zone's 64).
	const bool listed = index >= kFirstListedIndex;
	const std::int32_t word = static_cast<std::int16_t>(e.height);
	const std::int32_t given =
		(word - origin.y) * static_cast<std::int32_t>(kTileSize) * static_cast<std::int32_t>(kOneUnit);
	auto ground = height(zone, p.x, p.z, given);
	if (!ground) {
		return std::unexpected(ground.error());
	}
	// The Distortion World's listed people have their heights fixed (status 0x00800000) and never count as without
	// ground (tools/harness/field_no_ground.py). They stand at their record's height (field_listed_people.py): those of
	// the zone below are 32 tiles down, not on this zone's floor.
	p.grounded = *ground != noHeight || listed;
	p.y = *ground != noHeight && !listed ? static_cast<std::int32_t>(*ground) : given;
	return p;
}

Result<std::vector<Person>> FieldWorld::people(std::uint16_t zone, const script::ScriptState &scripts,
											   std::uint32_t progress) {
	auto events = source_->people(zone);
	if (!events) {
		return std::unexpected(events.error());
	}
	// 390, 392 and 393 in the zone's entry script change the templates before its people are placed; `place` keeps the
	// moves for the zone after (script-commands/300-399.md, Command 390).
	for (const script::TemplateMove &move : scripts.templateMoves) {
		const auto first = std::ranges::find(*events, move.id, &formats::Person::id);
		if (first != events->end()) {
			field_parts::change(*first, move);
		}
	}
	std::vector<Person> out;
	for (std::size_t i = 0; i < events->size(); ++i) {
		auto p = personOf(zone, i, (*events)[i], scripts);
		if (!p) {
			return std::unexpected(p.error());
		}
		if (*p) {
			out.push_back(**p);
		}
	}
	// The listed people whose condition holds, the first record of an id that is up (field-movement.md, Listed
	// people).
	auto records = listed(zone);
	if (!records) {
		return std::unexpected(records.error());
	}
	for (std::size_t i = 0; i < records->size(); ++i) {
		const ListedRecord &r = (*records)[i];
		auto p = listedPerson(zone, i, r, scripts, false, progress);
		if (!p) {
			return std::unexpected(p.error());
		}
		if (*p && !upAlready(out, *records, zone, r)) {
			out.push_back(**p);
		}
	}
	return out;
}

Result<formats::Person> FieldWorld::talkEvent(std::uint16_t zone, std::uint16_t index) {
	if (index >= kFirstListedIndex) {
		auto records = listed(zone);
		if (!records) {
			return std::unexpected(records.error());
		}
		const std::size_t at = std::size_t{index} - kFirstListedIndex;
		if (at >= records->size()) {
			return fail(std::format("zone {} has no listed person {}", zone, at));
		}
		return (*records)[at].person;
	}
	auto events = source_->people(zone);
	if (!events) {
		return std::unexpected(events.error());
	}
	if (index >= events->size()) {
		return fail(std::format("zone {} has no person {}", zone, index));
	}
	return (*events)[index];
}

Result<std::uint16_t> FieldWorld::talkScript(std::uint16_t zone, std::uint16_t index) {
	auto e = talkEvent(zone, index);
	if (!e) {
		return std::unexpected(e.error());
	}
	return e->script;
}

Result<std::optional<Person>> FieldWorld::listedPerson(std::uint16_t zone, std::size_t index, const ListedRecord &r,
														const script::ScriptState &scripts, bool added,
														std::uint32_t progress) {
	auto up = listedUp(r, scripts, added, progress);
	if (!up) {
		return std::unexpected(up.error());
	}
	if (!*up) {
		return std::nullopt;
	}
	auto origin = source_->origin(zone);
	if (!origin) {
		return std::unexpected(origin.error());
	}
	return personOf(zone, kFirstListedIndex + index, r.person, scripts, origin->value_or(formats::tornworld::Tile{}));
}

Result<std::optional<std::uint32_t>> FieldWorld::holeAt(std::uint16_t zone, std::int32_t x, std::int32_t z) {
	auto holes = source_->holes(zone);
	auto origin = source_->origin(zone);
	if (!holes || !origin) {
		return std::unexpected(holes ? origin.error() : holes.error());
	}
	// The holes' tiles are the shared space's (distortion-world.md, tw_arc).
	const formats::tornworld::Tile o = origin->value_or(formats::tornworld::Tile{});
	const auto h = std::ranges::find_if(*holes, [&](const Hole &k) {
		return k.zone == zone && k.x == x + o.x && k.z == z + o.z;
	});
	return h == holes->end() ? std::nullopt : std::optional{h->value};
}

Result<void> FieldWorld::placeListed(FieldState &state, const script::ScriptState &scripts) {
	if (state.zone < distortion::kFirstZone || state.zone > distortion::kLastZone) {
		return {};
	}
	auto records = listed(state.zone);
	if (!records) {
		return std::unexpected(records.error());
	}
	for (std::size_t i = 0; i < records->size(); ++i) {
		const ListedRecord &r = (*records)[i];
		if (upAlready(state.people, *records, state.zone, r)) {
			continue;
		}
		auto p = listedPerson(state.zone, i, r, scripts, false, state.distortion);
		if (!p) {
			return std::unexpected(p.error());
		}
		if (*p) {
			state.people.push_back(**p);
		}
	}
	return {};
}

Result<std::vector<ListedRecord>> FieldWorld::listed(std::uint16_t zone) {
	auto own = source_->listedPeople(zone);
	auto below = source_->zoneBelow(zone);
	if (!own || !below) {
		return std::unexpected(own ? below.error() : own.error());
	}
	for (ListedRecord &r : *own) {
		r.zone = zone;
	}
	if (!*below) {
		return own;
	}
	auto next = source_->listedPeople(**below);
	if (!next) {
		return std::unexpected(next.error());
	}
	for (ListedRecord &r : *next) {
		r.zone = **below;
		own->push_back(r);
	}
	return own;
}

Result<void> FieldWorld::enter(FieldState &state) {
	return enter(state, script::ScriptState{});
}

namespace {
// The people of `left` that go on after a walk over the border into `state.zone`, whose own are placed (field-movement.md,
// People on a walk over a border): one both zones list stays as they are, with the new zone's event; those 108 kept
// follow the zone's own. The lists of those who stay go on, and the lists of the others name no one, which ends them.
void carryPeople(FieldState &state, const FieldState &left) {
	// An event with no script names in its word 8 the zone the person is of (events.md, People).
	const auto homeOf = [](const Person &p, std::uint16_t in) { return p.scriptless ? p.flag : in; };
	std::map<std::uint16_t, std::uint16_t> now;  // each one's index in the zone left, and here
	for (Person &p : state.people) {
		const auto old = std::ranges::find_if(left.people, [&](const Person &o) {
			return o.id == p.id && !o.hidden && homeOf(o, left.zone) == homeOf(p, state.zone);
		});
		if (old == left.people.end()) {
			continue;
		}
		now[old->index] = p.index;
		const Person event = std::exchange(p, *old);
		p.index = event.index;
		p.flag = event.flag;
		p.scriptless = event.scriptless;
		p.script = event.script;
		p.sight = event.sight;
		p.range = event.range;
	}
	for (const Person &p : left.people) {
		if (p.kept && !now.contains(p.index)) {
			now[p.index] = p.index;
			state.people.push_back(p);
		}
	}
	for (Scripted &m : state.scripted) {
		if (m.object != kPlayerId) {
			const auto at = now.find(m.object);
			m.object = at != now.end() ? at->second : kStandInIndex;  // 776's stand-in goes too
		}
	}
	if (state.talking) {
		const auto at = now.find(*state.talking);
		state.talking = at != now.end() ? std::optional{at->second} : std::nullopt;
	}
}
}  // namespace

Result<void> FieldWorld::enter(FieldState &state, const script::ScriptState &scripts, const FieldState *left) {
	// Into the Distortion World from outside it, the progress word starts again (boulder-holes.md, In the engine).
	const auto inside = [](std::uint16_t zone) { return zone >= distortion::kFirstZone && zone <= distortion::kLastZone; };
	if (state.arrived == Arrival::Warped && inside(state.zone) && !inside(state.previousZone)) {
		const auto filled = script::flag(scripts, kAllFilledFlag);
		if (!filled) {
			return fail(filled.error().message);
		}
		state.distortion = *filled ? kFilledDistortionBits : kDistortionBits;
	}
	auto p = people(state.zone, scripts, state.distortion);
	if (!p) {
		return std::unexpected(p.error());
	}
	state.people = std::move(*p);
	if (left != nullptr) {
		carryPeople(state, *left);
	}
	auto weather = source_->weather(state.zone, state.calendarDay);
	if (!weather) {
		return std::unexpected(weather.error());
	}
	state.weather = *weather;
	if (state.arrived != Arrival::Walked) {
		state.cameraZone = state.zone;
	}
	// Flash's flag lights the dark and Defog's lifts the fog, but not past a warp that puts them out (`entered`).
	const std::uint16_t lifts = *weather == kDarkWeather ? kFlashFlag : *weather == kFogWeather ? kDefogFlag : std::uint16_t{0};
	if (lifts != 0) {
		auto kind = source_->zoneFlags(state.zone);
		auto lifted = script::flag(scripts, lifts);
		if (!kind || !lifted) {
			return kind ? fail(lifted.error().message) : std::unexpected(kind.error());
		}
		if (*lifted && (state.arrived != Arrival::Warped || (*kind & kMapTypeBits) == kCaveMapType)) {
			state.weather = 0;
		}
	}
	// A warp into a zone without the Bicycle takes the rider off (field-movement.md, The bicycle).
	if (state.ride == Ride::Bike && state.arrived == Arrival::Warped) {
		auto kind = source_->zoneFlags(state.zone);
		if (!kind) {
			return std::unexpected(kind.error());
		}
		if ((*kind & kBikesBit) == 0) {
			state.ride = Ride::Walk;
			state.speed = 0;
		}
	}
	// A warp drops 107's shifts (tools/harness/script_player_shift.py); a walk over a border leaves the player as they are.
	if (left == nullptr) {
		state.drawShift = {};
		state.unseen = false;
		state.cameraShift = {};
	}
	state.templates.clear();
	state.warps.clear();
	state.movedWarps.clear();
	state.movedSigns.clear();
	return {};
}


namespace {
constexpr std::size_t kMapLoadFlagBytes = 64 / 8;  // flags 0-63
constexpr std::size_t kMapLoadVariables = 32;  // variables 0x4000-0x401F
constexpr std::array<std::uint16_t, 2> kEntryFlags{0x96D, kKeepBikeFlag};
constexpr std::uint16_t kWarpFlag = 0x994, kEntryVariable = 0x4034;

void clear(script::ScriptState &scripts, std::uint16_t flag) {
	scripts.flags[flag / 8u] &= static_cast<std::uint8_t>(~(1u << flag % 8u));
}
}  // namespace

void clearMapLoadFlags(script::ScriptState &scripts, bool warped) {
	std::fill_n(scripts.flags.begin(), kMapLoadFlagBytes, std::uint8_t{0});
	std::fill_n(scripts.saved.begin(), kMapLoadVariables, std::uint16_t{0});
	for (const std::uint16_t flag : kEntryFlags) {
		clear(scripts, flag);
	}
	if (warped) {
		clear(scripts, kWarpFlag);
	}
	scripts.saved[kEntryVariable - script::kFirstSaved] = 0;
}

}  // namespace pt::sim
