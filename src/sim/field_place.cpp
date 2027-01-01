#include "sim/field.h"

#include <algorithm>
#include <format>
#include <limits>
#include <string>
#include <utility>
#include "formats/encounters.h"
#include "fs/tree.h"
#include "script/movement.h"
#include "sim/field_parts.h"
#include "sim/honey.h"

namespace pt::sim {

using namespace field_parts;

// 54's picture 0 is the sign's own, from its event (script-commands/000-099.md, Signboards).
void signPicture(const FieldState &state, script::ScriptState &scripts) {
	if (!scripts.board || scripts.board->picture != 0 || scripts.board->style > script::kBoardMostStyle || !state.talking) {
		return;
	}
	const auto sign = std::ranges::find(state.people, *state.talking, &Person::index);
	if (sign != state.people.end()) {
		scripts.board->picture = sign->range;
	}
}

Result<void> FieldWorld::place(FieldState &state, script::ScriptState &scripts) {
	signPicture(state, scripts);
	const auto moves = std::exchange(scripts.templateMoves, {});
	const auto additions = std::exchange(scripts.additions, {});
	if (!moves.empty() || !additions.empty()) {
		auto events = source_->people(state.zone);
		if (!events) {
			return std::unexpected(events.error());
		}
		const auto first = [&](std::uint16_t id, bool scripted) {
			return std::ranges::find_if(*events, [&](const formats::Person &e) {
				return e.id == id && (!scripted || e.script != formats::Person::noScript);
			});
		};
		const auto keep = [&](const script::TemplateMove &m) {
			if (first(m.id, false) == events->end()) {
				return;  // the game changes nothing for an id with no template
			}
			const auto kept = std::ranges::find_if(state.templates,
												   [&](const script::TemplateMove &o) { return o.id == m.id && o.what == m.what; });
			if (kept == state.templates.end()) {
				state.templates.push_back(m);
			} else {
				*kept = m;
			}
		};
		std::size_t kept = 0;
		for (const script::Addition &a : additions) {
			for (; kept < a.after && kept < moves.size(); ++kept) {
				keep(moves[kept]);
			}
			// The first template with the id and a script; a template a script cannot run is never placed.
			const auto e = first(a.id, true);
			if (e == events->end()) {
				continue;
			}
			formats::Person from = *e;
			// 390, 392 and 393 changed the first template with the id, which may be one 100 does not take.
			if (first(a.id, false) == e) {
				for (const script::TemplateMove &t : state.templates) {
					if (t.id == a.id) {
						change(from, t);
					}
				}
			}
			auto p = personOf(state.zone, static_cast<std::size_t>(e - events->begin()), from, scripts);
			if (!p) {
				return std::unexpected(p.error());
			}
			if (*p) {
				state.people.push_back(**p);
			}
		}
		for (; kept < moves.size(); ++kept) {
			keep(moves[kept]);
		}
	}
	// 94's lists that waited for the people just added.
	if (!scripts.moves.empty()) {
		takeMovements(state, scripts);
	}
	// 785 and 786 (script-commands/700-799.md, Commands 785 and 786): 785 puts up the first listed record of the id
	// whose condition holds, nothing for an id already up; 786 takes a listed person away. An id with no such record or
	// person changes nothing, as the game's error routine does. The game's frame before a new person is not kept
	// (O131).
	const auto listedChanges = std::exchange(scripts.listedPeople, {});
	if (!listedChanges.empty()) {
		auto records = listed(state.zone);
		if (!records) {
			return std::unexpected(records.error());
		}
		for (const script::ListedPerson &c : listedChanges) {
			if (c.remove) {
				std::erase_if(state.people, [&](const Person &p) { return p.id == c.id && p.index >= kFirstListedIndex; });
				continue;
			}
			if (std::ranges::any_of(state.people, [&](const Person &p) { return p.id == c.id && !p.hidden; })) {
				continue;
			}
			for (std::size_t i = 0; i < records->size(); ++i) {
				if ((*records)[i].person.id != c.id) {
					continue;
				}
				auto p = listedPerson(state.zone, i, (*records)[i], scripts, true, state.distortion);
				if (!p) {
					return std::unexpected(p.error());
				}
				if (*p) {
					state.people.push_back(**p);
					break;
				}
			}
		}
	}
	// 693 (script-commands/600-699.md, Command 693): the escape location becomes the tile given, facing down.
	if (const auto point = std::exchange(scripts.escapePoint, std::nullopt)) {
		state.escape = Location{point->zone, point->x, point->z, Facing::Down};
	}
	// 433 and 434 (script-commands/400-499.md, Commands 433 and 434): show or hide the person with the id in drawing
	// only.
	for (const script::PersonShown &shown : std::exchange(scripts.peopleShown, {})) {
		if (shown.id == script::kPlayerObject) {
			state.unseen = !shown.shown;
		}
		for (Person &p : state.people) {
			if (namedBy(p, shown.id)) {
				p.unseen = !shown.shown;
			}
		}
	}
	const auto changes = std::exchange(scripts.warpChanges, {});
	if (!changes.empty()) {
		auto w = warpsOf(state.zone);
		if (!w) {
			return std::unexpected(w.error());
		}
		for (const script::WarpChange &c : changes) {
			if (c.index >= (*w)->size()) {
				continue;  // the game writes past the zone's warps (O68)
			}
			const auto kept = std::ranges::find_if(state.warps, [&](const script::WarpChange &o) { return o.index == c.index; });
			if (kept == state.warps.end()) {
				state.warps.push_back(c);
			} else {
				*kept = c;
			}
		}
	}
	const auto warpMoves = std::exchange(scripts.warpMoves, {});
	if (!warpMoves.empty()) {
		auto w = warpsOf(state.zone);
		if (!w) {
			return std::unexpected(w.error());
		}
		for (const script::WarpMove &m : warpMoves) {
			if (m.index >= (*w)->size()) {
				continue;  // the game writes past the zone's warps (O68)
			}
			if (m.index >= kMovableWarps) {
				return fail(std::format("394 moves warp {} of zone {}; the field rules take warps 0-{}", m.index,
										state.zone, kMovableWarps - 1));
			}
			const auto kept = std::ranges::find_if(state.movedWarps, [&](const script::WarpMove &o) { return o.index == m.index; });
			if (kept == state.movedWarps.end()) {
				state.movedWarps.push_back(m);
			} else {
				*kept = m;
			}
		}
	}
	for (const script::WarpMove &m : std::exchange(scripts.signMoves, {})) {
		const auto kept = std::ranges::find_if(state.movedSigns, [&](const script::WarpMove &o) { return o.index == m.index; });
		if (kept != state.movedSigns.end()) {
			*kept = m;
		} else if (state.movedSigns.size() < kMovableSigns) {
			state.movedSigns.push_back(m);
		} else {
			return fail(std::format("395 moves a sign past the {} the field keeps", kMovableSigns));
		}
	}
	const auto asked = std::exchange(scripts.placements, {});
	for (const script::Placement &pl : asked) {
		const std::int32_t x = pl.x, z = pl.z;
		// y counts half tiles (script-commands/300-399.md, Command 391).
		const std::int32_t given = static_cast<std::int32_t>(pl.y) << 15;
		auto ground = height(state.zone, x, z, given);
		if (!ground) {
			return std::unexpected(ground.error());
		}
		const bool grounded = *ground != noHeight;
		const std::int32_t y = grounded ? static_cast<std::int32_t>(*ground) : given;
		const auto facing = static_cast<Facing>(pl.facing);
		if (pl.id == kPlayerId) {
			state.x = x;
			state.z = z;
			state.y = y;
			state.facing = facing;
			state.motion = Motion::Stand;
			state.frame = state.length = 0;
			continue;
		}
		const auto who = std::ranges::find_if(state.people, [&](const Person &p) { return namedBy(p, pl.id); });
		if (who == state.people.end()) {
			return fail(std::format("391 on id {}, whom no one present has", pl.id));
		}
		who->x = x;
		who->z = z;
		who->y = y;
		who->grounded = grounded;
		who->facing = facing;
		who->motion = Motion::Stand;
		who->frame = who->length = 0;
	}
	// 396 (script-commands/500-599.md, Command 396): the person, or the player, turns at once, with no step.
	for (const script::Turn &t : std::exchange(scripts.turns, {})) {
		const auto facing = static_cast<Facing>(t.facing);
		if (t.id == kPlayerId) {
			state.facing = facing;
			continue;
		}
		const auto who = std::ranges::find_if(state.people, [&](const Person &p) { return namedBy(p, t.id); });
		if (who == state.people.end()) {
			return fail(std::format("396 on id {}, whom no one present has", t.id));
		}
		who->facing = facing;
	}
	// 714 (script-commands/700-799.md, Commands 713 and 714): the Eterna Gym's turn is shown at once. The game walks
	// the player, turns the clock and opens a door first, and its walkable tiles follow the count (O107).
	scripts.gymTurn.reset();
	// 200 (script-commands/200-299.md, Command 200): on or off the bike at once, standing still. Getting off leaves a
	// surfer surfing.
	if (const auto bike = std::exchange(scripts.bikeAsked, std::nullopt)) {
		if (*bike) {
			state.ride = Ride::Bike;
		} else if (state.ride == Ride::Bike) {
			state.ride = Ride::Walk;
		}
		state.speed = 0;
	}
	// 192 (script-commands/100-199.md, Command 192): the rules give the hop its length (field-movement.md, Surfing).
	if (std::exchange(scripts.surfAsked, false)) {
		state.ride = Ride::Surf;
		state.motion = Motion::Hop;
		state.frame = state.length = 0;
	}
	// 191 (script-commands/100-199.md, Command 191): a tile at a time on fixed frames, the second tile whatever it is,
	// then on while the tile ahead is a wall for the facing, then the tile past it; the mount ends with the last.
	if (std::exchange(scripts.climbAsked, false)) {
		const auto [dx, dz] = ahead(state.facing);
		auto wall = height(state.zone, state.x + dx, state.z + dz, state.y);
		if (!wall) {
			return std::unexpected(wall.error());
		}
		state.climb = Climb{0, kClimbFirst, false, *wall != noHeight ? static_cast<std::int32_t>(*wall) : state.y};
	} else if (state.climb && ++state.climb->elapsed == state.climb->next) {
		Climb &c = *state.climb;
		const auto [dx, dz] = ahead(state.facing);
		state.x += dx;
		state.z += dz;
		auto ground = height(state.zone, state.x, state.z, state.y);
		if (!ground) {
			return std::unexpected(ground.error());
		}
		if (*ground != noHeight) {
			state.y = static_cast<std::int32_t>(*ground);
		}
		if (c.last) {
			state.climb.reset();
			scripts.mount.reset();
		} else if (c.elapsed == kClimbFirst) {
			c.next = kClimbFirst + kClimbSecond;
		} else {
			auto beyond = permission(state.zone, state.x + dx, state.z + dz);
			if (!beyond) {
				return std::unexpected(beyond.error());
			}
			const bool wall = *beyond != none && isClimbWall(static_cast<std::uint8_t>(*beyond), state.facing);
			c.last = !wall;
			c.next = static_cast<std::uint16_t>(c.elapsed + (wall ? kClimbStep : kClimbLast));
		}
	}
	// Strength and 606's rounds end on entering another zone (field-movement.md, Strength).
	if (const Arrival arrival = std::exchange(state.arrived, Arrival::None); arrival != Arrival::None) {
		if (auto done = entered(state.zone, scripts, arrival); !done) {
			return done;
		}
	}
	// 195 and 196 (script-commands/100-199.md, Commands 195 and 196).
	if (std::exchange(scripts.clearWeather, false)) {
		state.weather = 0;
	}
	// 193's ride, drawn from the frame its cut-in is over.
	if (state.fallRide) {
		++state.fallRide->elapsed;
	} else if (scripts.mount && scripts.mount->kind == script::MountKind::Waterfall &&
			   scripts.mount->elapsed >= script::kMountRideFrame) {
		const auto [dx, dz] = ahead(state.facing);
		auto far = height(state.zone, state.x + 2 * dx, state.z + 2 * dz, state.y);
		if (!far) {
			return std::unexpected(far.error());
		}
		state.fallRide = FallRide{0, *far != noHeight ? static_cast<std::int32_t>(*far) - state.y : 0};
	}
	// 193 (script-commands/100-199.md, Command 193): two tiles ahead at once, on the ground there nearest the player's
	// height.
	if (std::exchange(scripts.waterfallAsked, false)) {
		state.fallRide.reset();
		const auto [dx, dz] = ahead(state.facing);
		const std::int32_t x = state.x + 2 * dx, z = state.z + 2 * dz;
		auto ground = height(state.zone, x, z, state.y);
		if (!ground) {
			return std::unexpected(ground.error());
		}
		state.x = x;
		state.z = z;
		if (*ground != noHeight) {
			state.y = static_cast<std::int32_t>(*ground);
		}
		state.motion = Motion::Stand;
		state.frame = state.length = 0;
	}
	// 107 (script-commands/100-199.md, Command 107): the player drawn shifted by the last asked, the camera moved by
	// each, in sixteenths of a tile (20.12 fixed point).
	if (const auto shift = std::exchange(scripts.playerShift, std::nullopt)) {
		constexpr std::uint32_t kSixteenth = 1u << 12;
		for (std::size_t k = 0; k < shift->size(); ++k) {
			const std::uint32_t moved = (*shift)[k] * kSixteenth;
			state.drawShift[k] = static_cast<std::int32_t>(moved);
			state.cameraShift[k] = static_cast<std::int32_t>(static_cast<std::uint32_t>(state.cameraShift[k]) + moved);
		}
	}
	// 190 (script-commands/100-199.md, Command 190): at once; the game's load takes longer (O70).
	if (const auto to = std::exchange(scripts.warpTo, std::nullopt)) {
		auto ground = arrivalHeight(*this, to->zone, to->x, to->z);
		if (!ground) {
			return std::unexpected(ground.error());
		}
		state.previousZone = state.zone;
		state.zone = to->zone;
		state.x = to->x;
		state.z = to->z;
		state.y = *ground;
		state.facing = static_cast<Facing>(to->facing);
		state.motion = Motion::Stand;
		state.frame = state.length = 0;
		state.talking.reset();
		state.scripted.clear();
		state.push.reset();
		state.arrived = Arrival::Warped;
		if (auto placed = enter(state, scripts); !placed) {
			return std::unexpected(placed.error());
		}
		state.arrived = Arrival::None;
		if (auto done = entered(state.zone, scripts, Arrival::Warped); !done) {
			return done;
		}
	}
	return {};
}

Result<void> FieldWorld::entered(std::uint16_t zone, script::ScriptState &scripts, Arrival arrival) {
	// 606's rounds belong to the prop of the zone it ran in (script-commands/600-699.md, Commands 606 and 607).
	if (scripts.propRounds && scripts.propRounds->zone != zone) {
		scripts.propRounds.reset();
	}
	if (auto cleared = script::setFlag(scripts, strengthFlag, false); !cleared) {
		return fail(cleared.error().message);
	}
	auto kind = source_->zoneFlags(zone);
	if (!kind) {
		return std::unexpected(kind.error());
	}
	if (arrival == Arrival::Warped && (*kind & kMapTypeBits) != kCaveMapType) {
		for (const std::uint16_t f : {kFlashFlag, kDefogFlag}) {
			if (auto out = script::setFlag(scripts, f, false); !out) {
				return fail(out.error().message);
			}
		}
	}
	// The Bicycle's music ends at a warp, also where the player rides on (field-movement.md, The bicycle).
	if (arrival == Arrival::Warped && scripts.music == script::kBikeMusic) {
		scripts.music.reset();
	}
	// 717's effect gives way to the new zone's weather.
	scripts.drawnWeather.reset();
	auto towns = source_->towns();
	if (!towns) {
		return std::unexpected(towns.error());
	}
	const auto town = std::ranges::find_if(*towns, [&](const Town &t) { return t.zone == zone && t.opensOnEntry; });
	if (town != towns->end()) {
		if (auto opened = script::setFlag(scripts, static_cast<std::uint16_t>(firstTownFlag + town->number), true);
			!opened) {
			return fail(opened.error().message);
		}
	}
	return {};
}

Result<bool> FieldWorld::newTown(std::uint16_t zone, const script::ScriptState &scripts) {
	auto towns = source_->towns();
	if (!towns) {
		return std::unexpected(towns.error());
	}
	const auto town = std::ranges::find_if(*towns, [&](const Town &t) { return t.zone == zone && t.opensOnEntry; });
	if (town == towns->end()) {
		return false;
	}
	auto open = script::flag(scripts, static_cast<std::uint16_t>(firstTownFlag + town->number));
	if (!open) {
		return fail(open.error().message);
	}
	return !*open;
}

Result<std::vector<Location>> FieldWorld::flyTowns(const script::ScriptState &scripts) {
	auto towns = source_->towns();
	if (!towns) {
		return std::unexpected(towns.error());
	}
	std::vector<Location> out;
	for (const Town &t : *towns) {
		auto open = script::flag(scripts, static_cast<std::uint16_t>(firstTownFlag + t.number));
		if (!open) {
			return fail(open.error().message);
		}
		if (*open) {
			out.push_back({t.zone, t.x, t.z, Facing::Down});
		}
	}
	return out;
}

bool drawn(const Person &p) { return !p.hidden && !p.unseen && (p.grounded || p.shownGroundless); }

std::optional<std::uint16_t> movementOf(const FieldState &state, std::uint16_t id) {
	// The game skips records with the hidden status bit, taken here as a person hidden by a script (game-scripts.md,
	// 685).
	if (id == kPlayerId) {
		return std::uint16_t{1};
	}
	for (const Person &p : state.people) {
		if (namedBy(p, id)) {
			return p.movement;
		}
	}
	return std::nullopt;
}

bool isWater(std::uint8_t behaviour, bool onBridge) {
	constexpr std::array<std::uint8_t, 13> kWater{0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x19,
												 0x22, 0x2A, 0x50, 0x51, 0x52, 0x53};
	constexpr std::array<std::uint8_t, 3> kUnderBridges{0x73, 0x78, 0x7C};
	return std::ranges::contains(kWater, behaviour) || (!onBridge && std::ranges::contains(kUnderBridges, behaviour));
}

namespace {

// A tile whose behaviour starts a script when faced (field-movement.md, Facing furniture).
struct Furniture {
	std::uint8_t behaviour;
	bool fromBelow;  // only while facing up
	std::uint16_t script;
};
constexpr std::array kFurniture{
	Furniture{0x83, true, 2018},  // the PC
	Furniture{0xE0, false, 2500}, Furniture{0xEA, false, 2501}, Furniture{0xE1, false, 2502},
	Furniture{0xE2, false, 2503}, Furniture{0xE4, false, 2504}, Furniture{0xE5, false, 2505},
	Furniture{0xEB, false, 2506}, Furniture{0xEC, false, 2507},
	Furniture{0x85, false, 2508},  // the town map on the wall
	Furniture{0xDB, false, 2030},  // the bike tile
	Furniture{0x86, true, 10100},  // the TV
};

// The script the faced tile's behaviour starts, if any: furniture's, then a field move's (field-movement.md, Facing a
// field move's tile).
std::optional<std::uint16_t> facingScript(const FieldState &state, std::uint8_t behaviour, const Party &party) {
	const auto furniture = std::ranges::find(kFurniture, behaviour, &Furniture::behaviour);
	if (furniture != kFurniture.end()) {
		if (furniture->fromBelow && state.facing != Facing::Up) {
			return std::nullopt;
		}
		return furniture->script;
	}
	constexpr std::uint8_t kWaterfall = 0x13;
	constexpr std::uint8_t kSurfBadge = 3;
	constexpr std::uint16_t kClimbScript = 10003, kSurfScript = 10004, kWaterfallScript = 10006;
	if (behaviour == kWaterfall) {
		return kWaterfallScript;
	}
	if (isClimbWall(behaviour, state.facing)) {
		return kClimbScript;
	}
	// Surf is not offered from on a bridge (field-movement.md, Bridges).
	if (state.ride != Ride::Surf && !state.onBridge && isWater(behaviour, false) && (party.badges >> kSurfBadge & 1) != 0 && party.surfer) {
		return kSurfScript;
	}
	return std::nullopt;
}

// Whether a sign reads with the player facing that way (talking.md, Signs): its facing word names the one facing that
// reads it, in its own order, any, the two sides or up and down.
bool readsFacing(const formats::Sign &sign, Facing facing) {
	constexpr std::array kWordFacings{Facing::Up, Facing::Right, Facing::Left, Facing::Down};
	constexpr std::uint16_t kAnySide = 4, kSides = 5, kUpDown = 6;
	switch (sign.facing) {
	case kAnySide:
		return true;
	case kSides:
		return facing == Facing::Left || facing == Facing::Right;
	case kUpDown:
		return facing == Facing::Up || facing == Facing::Down;
	default:
		return sign.facing < kWordFacings.size() && kWordFacings[sign.facing] == facing;
	}
}

constexpr std::uint16_t kUnaskedSignKind = 1, kHiddenItemKind = 2;
// The looks whose people are signboards (looks.md, Boards).
constexpr std::uint16_t kFirstBoardLook = 91, kLastBoardLook = 96;
constexpr std::uint16_t kItemVariable = 0x8000, kCountVariable = 0x8001, kFlagVariable = 0x8002;

// A counter's behaviour: talking reaches across it to the tile beyond (talking.md).
constexpr std::uint8_t kCounter = 0x80;
// Talking needs the person's height in these units, half a tile, to equal the player's.
constexpr std::int32_t kTalkHeight = 0x8000;
// The variable a talk puts the person's id in.
constexpr std::uint16_t kTalkedVariable = 0x800D;

}  // namespace

Result<bool> FieldWorld::talk(FieldState &state, script::ScriptState &scripts, const script::Files &files,
							  const Party &party) {
	if (state.motion != Motion::Stand || !scripts.contexts.empty()) {
		return false;
	}
	const auto [dx, dz] = ahead(state.facing);
	const std::int32_t x = state.x + dx, z = state.z + dz;
	// Starts script `number`; `what` names the starter in an error.
	const auto run = [&](std::uint16_t number, const std::string &what) -> Result<void> {
		if (auto started = startScript(state, scripts, files, number); !started) {
			return fail(std::format("zone {} {}: {}", state.zone, what, started.error().message));
		}
		return {};
	};
	auto permission = this->permission(state.zone, x, z);
	if (!permission) {
		return std::unexpected(permission.error());
	}
	const auto behaviour = *permission == none ? std::nullopt : std::optional{static_cast<std::uint8_t>(*permission)};
	// Across a counter the person one tile further is talked to, at the player's height (talking.md).
	const std::int32_t across = behaviour == kCounter ? 1 : 0;
	const std::int32_t px = x + dx * across, pz = z + dz * across;
	const auto at = std::ranges::find_if(state.people, [&](const Person &p) {
		return !p.hidden && tileOf(p) == std::array{px, pz} && p.y / kTalkHeight == state.y / kTalkHeight;
	});
	if (at == state.people.end()) {
		auto signs = signsOf(state);
		if (!signs) {
			return std::unexpected(signs.error());
		}
		// A hidden item (kind 2) reads from any side while its flag is clear; the first sign that reads wins.
		const auto reads = [&](const formats::Sign &s) -> Result<bool> {
			if (!std::cmp_equal(s.x, x) || !std::cmp_equal(s.z, z)) {
				return false;
			}
			if (s.kind != kHiddenItemKind) {
				return readsFacing(s, state.facing);
			}
			if (s.script < kHiddenItemFlags) {
				return fail(std::format("zone {}'s hidden item names script {}", state.zone, s.script));
			}
			auto found = script::flag(scripts, static_cast<std::uint16_t>(s.script - kHiddenItemFlags));
			if (!found) {
				return fail(std::format("zone {}'s hidden item: {}", state.zone, found.error().message));
			}
			return !*found;
		};
		// An item script gets its item, count and flag from the hidden items' table (field.h, kHiddenItemTable).
		const auto itemScript = [&](std::uint16_t number) -> Result<void> {
			if (number < kItemScripts || number >= kItemScriptsEnd) {
				return {};
			}
			auto table = source_->hiddenItems();
			if (!table) {
				return std::unexpected(table.error());
			}
			const auto entry = std::ranges::find(*table, number - kItemScripts, &HiddenItem::index);
			if (entry == table->end()) {
				return fail(std::format("no hidden item for script {}", number));
			}
			const std::uint16_t flagNumber = number - kHiddenItemFlags;
			for (const auto &[variable, value] : {std::pair{kItemVariable, entry->item},
												  std::pair{kCountVariable, std::uint16_t{entry->count}},
												  std::pair{kFlagVariable, flagNumber}}) {
				if (auto set = script::setVariable(scripts, variable, value); !set) {
					return fail(std::format("script {}: {}", number, set.error().message));
				}
			}
			return {};
		};
		for (const formats::Sign &s : *signs) {
			auto read = reads(s);
			if (!read) {
				return std::unexpected(read.error());
			}
			if (!*read) {
				continue;
			}
			if (auto ran = run(s.script, std::format("sign ({}, {})", x, z)); !ran) {
				return std::unexpected(ran.error());
			}
			if (auto items = itemScript(s.script); !items) {
				return std::unexpected(items.error());
			}
			return true;
		}
		auto number = behaviour ? facingScript(state, *behaviour, party) : std::nullopt;
		if (!number && state.facing == Facing::Up) {
			// The trunk is two tiles wide: the prop's and the one left of it.
			constexpr std::array kTree{honey::kTreeModel};
			auto tree = propIn(state.zone, {x, x + 1}, {z, z}, kTree);
			if (!tree) {
				return std::unexpected(tree.error());
			}
			number = *tree ? std::optional(honey::kTreeScript) : std::nullopt;
		}
		if (!number) {
			return false;
		}
		if (auto ran = run(*number, std::format("tile ({}, {})", x, z)); !ran) {
			return std::unexpected(ran.error());
		}
		return true;
	}
	return talkTo(state, scripts, files, *at);
}

Result<std::vector<formats::Sign>> FieldWorld::signsOf(const FieldState &state) {
	auto signs = source_->signs(state.zone);
	if (!signs) {
		return signs;
	}
	// A sign 395 moved stands on its new tile only (script-commands/300-399.md, Command 395).
	for (const script::WarpMove &m : state.movedSigns) {
		if (m.index < signs->size()) {
			(*signs)[m.index].x = m.x;
			(*signs)[m.index].z = m.z;
		}
	}
	return signs;
}

Result<bool> FieldWorld::talkTo(FieldState &state, script::ScriptState &scripts, const script::Files &files,
								const Person &person) {
	if (person.scriptless) {  // also the engine's own people with no event, as the Veilstone Gym's bags
		return false;
	}
	auto number = talkScript(state.zone, person.index);
	if (!number) {
		return std::unexpected(number.error());
	}
	if (*number == 0 || *number == formats::Person::noScript) {
		return false;
	}
	if (auto started = startScript(state, scripts, files, *number); !started) {
		return fail(std::format("zone {} person {}: {}", state.zone, person.index, started.error().message));
	}
	// The talked-to person's id goes to 0x800D, where Cut's and Rock Smash's 101 find it (talking.md).
	if (auto told = script::setVariable(scripts, kTalkedVariable, person.id); !told) {
		return fail(std::format("zone {} person {}: {}", state.zone, person.index, told.error().message));
	}
	state.talking = person.index;
	return true;
}

Result<bool> FieldWorld::readBoard(FieldState &state, script::ScriptState &scripts, const script::Files &files) {
	if (state.motion != Motion::Stand || state.facing != Facing::Up || state.sliding || !scripts.contexts.empty()) {
		return false;
	}
	const std::int32_t z = state.z - 1;
	const auto board = std::ranges::find_if(state.people, [&](const Person &p) {
		return !p.hidden && p.look >= kFirstBoardLook && p.look <= kLastBoardLook && p.x == state.x && p.z == z &&
			   p.y / kTalkHeight == state.y / kTalkHeight;
	});
	if (board != state.people.end()) {
		return talkTo(state, scripts, files, *board);
	}
	auto signs = signsOf(state);
	if (!signs) {
		return std::unexpected(signs.error());
	}
	const auto sign = std::ranges::find_if(*signs, [&](const formats::Sign &s) {
		return s.kind == kUnaskedSignKind && std::cmp_equal(s.x, state.x) && std::cmp_equal(s.z, z);
	});
	if (sign == signs->end()) {
		return false;
	}
	if (auto started = startScript(state, scripts, files, sign->script); !started) {
		return fail(std::format("zone {} sign ({}, {}): {}", state.zone, state.x, z, started.error().message));
	}
	return true;
}

Result<void> FieldWorld::startScript(const FieldState &state, script::ScriptState &scripts, const script::Files &files,
									 std::uint16_t number) {
	auto own = source_->zoneScripts(state.zone);
	if (!own) {
		return std::unexpected(own.error());
	}
	if (auto started = script::start(scripts, files, formats::resolveScript(number, own->file, own->messages));
		!started) {
		return fail(std::format("script {}: {}", number, started.error().message));
	}
	// The script's number, which command 228 reads; set only once the script has started.
	scripts.number = number;
	return {};
}

Result<bool> FieldWorld::outdoors(std::uint16_t zone) {
	auto grid = source_->gridOf(zone);
	if (!grid) {
		return std::unexpected(grid.error());
	}
	return *grid == 0;
}

Result<std::optional<std::uint16_t>> FieldWorld::levelScript(std::uint16_t zone, LevelKind kind,
															 const script::ScriptState &scripts) {
	if (!levels_.contains(zone)) {
		auto read = source_->levelScripts(zone);
		if (!read) {
			return std::unexpected(read.error());
		}
		levels_[zone] = std::move(*read);
	}
	const formats::LevelScripts &levels = levels_.at(zone);
	if (kind != LevelKind::Rows) {
		constexpr std::uint32_t kNumberMask = 0xFFFF;  // the game reads the value's low half
		const auto entry = std::ranges::find(levels.entries, static_cast<std::uint8_t>(kind),
											 &formats::LevelScripts::Entry::type);
		if (entry == levels.entries.end()) {
			return std::nullopt;
		}
		return static_cast<std::uint16_t>(entry->value & kNumberMask);
	}
	for (const formats::LevelScriptRow &row : levels.rows) {
		auto held = script::value(scripts, row.variable);
		auto wanted = held ? script::value(scripts, row.value) : held;
		if (!wanted) {
			return fail("zone " + std::to_string(zone) + "'s level script rows: " + wanted.error().message);
		}
		if (*held == *wanted) {
			return row.script;
		}
	}
	return std::nullopt;
}

Result<std::optional<std::uint16_t>> FieldWorld::trigger(const FieldState &state, const script::ScriptState &scripts) {
	auto triggers = source_->triggers(state.zone);
	if (!triggers) {
		return std::unexpected(triggers.error());
	}
	for (const formats::Trigger &t : *triggers) {
		if (state.x < t.x || state.x >= t.x + t.width || state.z < t.z || state.z >= t.z + t.depth) {
			continue;
		}
		auto held = script::variable(scripts, t.variable);
		if (!held) {
			return fail(std::format("zone {}'s trigger: {}", state.zone, held.error().message));
		}
		if (*held == t.value) {
			return t.script;
		}
	}
	return std::nullopt;
}

}  // namespace pt::sim
