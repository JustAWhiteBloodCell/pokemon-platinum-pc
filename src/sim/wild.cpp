#include "sim/wild_internal.h"

#include <algorithm>
#include <format>

#include "formats/item.h"
#include "fs/tree.h"
#include "sim/battle_medicine.h"

namespace pt::sim::wild {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

// The trainer's members behind the first, in party order: they wait in the battle as reserves.
void setReserves(battle::BattleState &b, std::span<const battle::Battler> party) {
	b.reserves = 0;
	b.enemyParty = static_cast<std::uint8_t>(party.size());
	for (std::size_t m = 1; m < party.size() && b.reserves < b.reserve.size(); ++m) {
		b.reserveMember[b.reserves] = static_cast<std::uint8_t>(m);
		b.reserve[b.reserves++] = party[m];
	}
}

constexpr std::size_t speciesCount = 493;  // species.md

// The first party member able to fight, sent out first (battle.md, The engine's turn).
std::optional<std::uint8_t> lead(const State &state) {
	for (std::size_t i = 0; i < state.party.size(); ++i) {
		if (battle::able(state.party[i])) {
			return static_cast<std::uint8_t>(i);
		}
	}
	return std::nullopt;
}

// A party member as the battle holds it: its species' types and ability, stages neutral.
Result<battle::Battler> fighterOf(const battle::Battler &member, const World &world) {
	if (member.species == 0 || member.species >= world.battle.species.size()) {
		return fail(std::format("wild: the party's species {} is not one of the ROM's", member.species));
	}
	battle::Battler b = member;
	b.types = world.battle.species[b.species].types;
	b.ability = battle::abilityOf(world.battle.species[b.species], b.personality);
	b.stages.fill(battle::kNeutralStage);
	return b;
}

bool knocked(const battle::BattleState &battle, std::size_t member) { return (battle.knocked[0] >> member & 1) != 0; }

Result<battle::Battler> joining(const State &state, const battle::BattleState &battle, std::size_t member, const World &world) {
	return fighterOf(state.party[member], world).transform([&](battle::Battler b) {
		b.item = knocked(battle, member) ? std::uint16_t{0} : b.item;
		return b;
	});
}

// A single battle's view of the player's party before each turn: the members able to come in, as the battle
// holds them, for Roar's switch (battle-moves.md, Roar and Whirlwind).
Result<void> seatBench(const State &state, battle::BattleState &b, const World &world, std::span<const std::uint8_t> out) {
	b.playerReserves = 0;
	b.playerMember = out.front();
	if (out.size() > 1) {
		b.partnerMember = out.back();
	}
	b.playerParty = static_cast<std::uint8_t>(state.party.size());
	auto &fallen = b.fallen[0];  // battler 0's party
	fallen = {};
	for (std::size_t i = 0; i < state.party.size() && i < fallen.size(); ++i) {
		if (!std::ranges::contains(out, i) && state.party[i].hp == 0 && !state.party[i].egg) {
			fallen[i] = state.party[i].moves;
		}
	}
	for (std::size_t i = 0; i < state.party.size() && b.playerReserves < b.playerBench.size(); ++i) {
		if (std::ranges::contains(out, i) || !battle::able(state.party[i])) {
			continue;
		}
		auto member = joining(state, b, i, world);
		if (!member) {
			return std::unexpected(member.error());
		}
		b.playerBench[b.playerReserves] = *member;
		b.playerBenchMember[b.playerReserves] = static_cast<std::uint8_t>(i);
		b.playerReserves += 1;
	}
	return {};
}

// What a member that left the battle keeps in the party: its HP, PP, status and held item. A slot Mimic filled keeps
// the party's move and PP (battle-moves.md, Mimic).
void keep(battle::Battler &entry, const battle::Battler &out, bool back) {
	entry.hp = out.hp;
	for (std::size_t slot = 0; slot < entry.pp.size(); ++slot) {
		if ((out.counters & battle::kMimickedFirst << slot) == 0) {
			entry.pp[slot] = out.pp[slot];
		}
	}
	entry.status = battle::statusKept(out);  // battle-moves.md, Toxic; battle.md, Abilities
	// a berry used up stays gone after the battle (battle-moves.md, Held items)
	entry.item = back ? entry.item : out.item;
}

Result<World> readWorld(const rom::Image &image) {
	World world;
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return fail("wild: the ARM9 code lies outside the ROM");
	}
	const rom::Bytes code = image.bytes().subspan(arm9.romOffset, arm9.size);
	if (!rom::fits(code, kTileAttributes.offset, 256)) {
		return fail("wild: the tile attribute table lies outside the ARM9 code");
	}
	std::copy_n(code.begin() + kTileAttributes.offset, 256, world.tiles.begin());
	constexpr rom::CodeTable kTerrains{std::nullopt, 0xEC294};  // u32 by background (saves.md)
	const std::size_t terrainAt = kTerrains.offset;
	if (!rom::fits(code, terrainAt, 4 * world.backgroundTerrains.size())) {
		return fail("wild: the terrain table lies outside the ARM9 code");
	}
	for (std::size_t i = 0; i < world.backgroundTerrains.size(); ++i) {
		const std::uint32_t v = rom::le32(code, terrainAt + 4 * i);
		if (v > 0xFF) {
			return fail(std::format("wild: background {}'s terrain {} is past a byte", i, v));
		}
		world.backgroundTerrains[i] = static_cast<std::uint8_t>(v);
	}
	auto meetingDays = formats::readMeetingDays(image);
	if (!meetingDays) {
		return std::unexpected(meetingDays.error());
	}
	world.meetingDays = std::move(*meetingDays);
	auto roamerWays = formats::readRoamerWays(image);
	if (!roamerWays) {
		return std::unexpected(roamerWays.error());
	}
	world.roamerWays = std::move(*roamerWays);
	const fs::Tree tree(image);
	auto records = tree.archive("fielddata/encountdata/pl_enc_data.narc");
	if (!records) {
		return std::unexpected(records.error());
	}
	auto size = [&](const char *path) {
		auto a = tree.archive(path);
		return a ? a->size() : 0;
	};
	const formats::ZoneLimits limits{size("fielddata/areadata/area_data.narc"),
									 size("fielddata/mapmatrix/map_matrix.narc"), size("fielddata/script/scr_seq.narc"),
									 size("msgdata/pl_msg.narc"), records->size(),
									 size("fielddata/eventdata/zone_event.narc")};
	auto zones = formats::readZones(code, limits);
	if (!zones) {
		return std::unexpected(zones.error());
	}
	for (const formats::Zone &z : *zones) {
		world.zoneRecords.push_back(z.encounters);
		world.zonePlaces.push_back(z.rest[0]);
		world.zoneBackgrounds.push_back(static_cast<std::uint8_t>((z.rest[4] | z.rest[5] << 8) >> 7 & 31));
	}
	world.records.resize(records->size());
	for (std::size_t i = 0; i < records->size(); ++i) {
		auto bytes = records->member(i);
		auto record = bytes ? formats::readEncounterRecord(*bytes, speciesCount)
							: Result<formats::EncounterRecord>(std::unexpected(bytes.error()));
		if (record) {
			world.records[i] = *record;
		}
	}
	auto data = battle::readData(image);
	if (!data) {
		return std::unexpected(data.error());
	}
	world.battle = std::move(*data);
	constexpr std::size_t respawnSize = 16;
	if (!rom::fits(code, kRespawns.offset, respawnCount * respawnSize)) {
		return fail("wild: the respawn table lies outside the ARM9 code");
	}
	for (std::size_t i = 0; i < respawnCount; ++i) {
		const rom::Bytes e = code.subspan(kRespawns.offset + i * respawnSize, respawnSize);
		const auto u16 = [&](std::size_t at) { return static_cast<std::uint16_t>(e[at] | e[at + 1] << 8); };
		world.respawns.push_back({u16(0), u16(2), u16(4), u16(6), u16(8), u16(0xA), e[0xC] != 0});
	}
	auto items = tree.archive("itemtool/itemdata/pl_item_data.narc");
	if (!items) {
		return std::unexpected(items.error());
	}
	auto table = formats::item::readTable(code, items->size());
	if (!table) {
		return std::unexpected(table.error());
	}
	for (const std::uint16_t record : *table) {
		auto bytes = items->member(record);
		auto item = bytes ? formats::item::readItem(*bytes) : Result<formats::item::Item>(std::unexpected(bytes.error()));
		if (!item) {
			return fail(std::format("item record {}: {}", record, item.error().message));
		}
		world.itemPockets.push_back(item->pocket());
		world.items.push_back(*item);
	}
	auto machines = formats::item::readMachineMoves(code, world.battle.moves.size());
	if (!machines) {
		return std::unexpected(machines.error());
	}
	world.machineMoves = *machines;
	return world;
}

// Species' bit in a Pokédex bitfield (saves.md); species past the bits are left alone.
void markDex(DexBits &bits, std::uint16_t species) {
	if (species != 0 && species <= bits.size() * 8) {
		bits[(species - 1u) / 8] = static_cast<std::uint8_t>(bits[(species - 1u) / 8] | 1u << ((species - 1u) % 8));
	}
}

bool dexHas(const DexBits &bits, std::uint16_t species) {
	return species != 0 && species <= bits.size() * 8 && (bits[(species - 1u) / 8] >> ((species - 1u) % 8) & 1) != 0;
}

void advance(PlayTime &time, std::uint32_t frames) {
	std::uint64_t cycles = time.cycles + std::uint64_t{cyclesPerFrame} * frames;
	for (; cycles >= cyclesPerSecond; cycles -= cyclesPerSecond) {
		if (time.hours >= 999 && time.minutes >= 59 && time.seconds >= 59) {
			continue;
		}
		if (++time.seconds < 60) {
			continue;
		}
		time.seconds = 0;
		if (++time.minutes < 60) {
			continue;
		}
		time.minutes = 0;
		++time.hours;
	}
	time.cycles = static_cast<std::uint32_t>(cycles);
}

std::optional<std::uint8_t> terrainOf(const World &world, std::uint8_t behaviour, std::uint8_t background) {
	switch (behaviour) {
	case 0x20: return 8;
	case 0x02: case 0x03: return 2;
	case 0x21: return 1;
	case 0xA1: case 0xA2: case 0xA3: case 0xA8: return 6;
	case 0xA4: case 0xA5: case 0xA6: case 0xA7: return 0x0A;
	case 0x08: return 5;
	default: break;
	}
	if ((world.tiles[behaviour] & waterBit) != 0) {
		return 7;
	}
	if (background >= world.backgroundTerrains.size()) {
		return std::nullopt;
	}
	return world.backgroundTerrains[background];
}

namespace {

// The battler that is party member `member`, or none.
std::uint8_t battlerOf(const State &state, std::uint8_t member) {
	if (state.battle) {
		return member == state.fighting ? std::uint8_t{0} : battle::kNoBattler;
	}
	const std::size_t players = state.doubles->multi ? 1 : 2;
	for (std::size_t k = 0; k < players; ++k) {
		if (state.doublesMembers[k] == member) {
			return static_cast<std::uint8_t>(2 * k);
		}
	}
	return battle::kNoBattler;
}

}  // namespace

Result<Treatment> treat(const State &state, const World &world, const Choice &choice) {
	const std::optional<battle::BattleState> &on = state.battle ? state.battle : state.doubles;
	if (!on || choice.member >= state.party.size() || choice.item >= world.items.size()) {
		return fail(std::format("wild: item {} on party member {}", choice.item, choice.member));
	}
	Treatment out{.member = state.party[choice.member], .battle = {}};
	battle_medicine::Patient patient{.entry = out.member, .moveSlot = choice.slot, .place = state.battlePlace};
	out.battler = battlerOf(state, choice.member);
	const bool fighting = out.battler != battle::kNoBattler;
	if (fighting) {
		out.battle = *on;
		patient.battler = out.battler;
		patient.battle = &*out.battle;
	}
	const std::uint16_t before = fighting ? out.battle->battlers[out.battler].hp : out.member.hp;
	const formats::item::Item &item = world.items[choice.item];
	if (!battle_medicine::played(item)) {
		return fail(std::format("wild: item {} in battle is not played (O44)", choice.item));
	}
	if (!battle_medicine::use(patient, item, world.battle)) {
		return fail(std::format("wild: item {} would have no effect on party member {}", choice.item, choice.member));
	}
	const std::uint16_t after = fighting ? out.battle->battlers[out.battler].hp : out.member.hp;
	out.hp = static_cast<std::uint16_t>(after - before);
	return out;
}

std::optional<Given> given(const State &state, const World &world, const battle::Choice::Use &use) {
	const auto done = state.doubles ? treat(state, world, {.slot = use.moveSlot, .member = use.member, .item = use.item})
	                                : Result<Treatment>(fail("wild: no double battle is on"));
	return done && done->battle ? std::optional(Given{done->battler, done->hp}) : std::nullopt;
}

Result<void> usable(const State &state, const World &world, std::uint16_t item, std::optional<std::uint8_t> member) {
	const std::optional<battle::BattleState> &on = state.battle ? state.battle : state.doubles;
	if (!on) {
		return fail("wild: no battle is on");
	}
	if (state.battle ? waiting(state) : on->replacing != battle::kNoBattler) {
		return fail("wild: the fighter fainted: send another in first");
	}
	auto held = bag::count(state.bag, world.itemPockets, item);
	if (!held) {
		return std::unexpected(held.error());
	}
	if (*held == 0) {
		return fail(std::format("wild: the bag holds no item {}", item));
	}
	if (item >= battle::kMasterBall && item <= battle::kLastBall) {
		if (on->kind == battle::Kind::Trainer) {
			return fail("wild: a ball cannot be thrown at a trainer's Pokémon");
		}
		if (state.party.size() >= partyLimit && !boxes::firstEmptyFrom(state.boxes)) {
			return fail("wild: the party and every box are full: no room for a catch");
		}
		return {};
	}
	if (item >= world.items.size() || !battle_medicine::played(world.items[item])) {
		return fail(std::format("wild: item {} in battle is not played (O44)", item));
	}
	if (member) {
		// An item for one move helps when it helps any of them; the move is asked for next.
		const std::size_t tries = battle_medicine::asksMove(world.items[item]) ? std::size(battle::Battler{}.moves) : 1;
		std::optional<Error> refused;
		for (std::uint8_t slot = 0; slot < tries; ++slot) {
			const auto treated = treat(state, world, {.slot = slot, .member = *member, .item = item});
			if (treated) {
				return {};
			}
			refused = treated.error();
		}
		return std::unexpected(*refused);
	}
	return {};
}

Result<void> catchInto(State &state, const World &world, const battle::Battler &foe, std::uint16_t ball) {
	std::optional<std::uint16_t> slot;
	if (state.party.size() >= partyLimit) {
		slot = boxes::firstEmptyFrom(state.boxes);
		if (!slot) {
			return fail("wild: the party and every box are full");
		}
	}
	if (foe.species == 0 || foe.species >= world.battle.species.size()) {
		return fail(std::format("wild: no species {}", foe.species));
	}
	const std::uint8_t rate = world.battle.species[foe.species].growthRate;
	if (rate >= world.battle.growth.size() || foe.level > 100) {
		return fail(std::format("wild: no growth table {} or level {}", rate, foe.level));
	}
	battle::Battler member = foe;
	member.stages.fill(battle::kNeutralStage);
	member.trainerId = state.trainerId;
	member.experience = world.battle.growth[rate][foe.level];
	member.effort = {};
	member.nickname = {};
	member.ball = static_cast<std::uint8_t>(ball);
	if (ball == battle::kHealBall) {
		member.hp = member.maxHp;
		member.status = 0;
	}
	state.caught.push_back({foe.personality, ball, state.battlePlace, state.battleTerrain, foe.level});
	markDex(state.dexCaught, foe.species);
	markDex(state.dexSeen, foe.species);
	if (!slot) {
		state.party.push_back(member);
		return {};
	}
	state.boxes.slots[*slot] = member;
	state.boxes.current = static_cast<std::uint8_t>(*slot / boxes::kBoxSlots);
	return {};
}

Result<bool> receive(State &state, const World &world, std::uint16_t zone, std::uint16_t species, std::uint8_t level,
                     std::uint16_t item) {
	if (species >= world.battle.species.size() || world.battle.species[species].growthRate >= world.battle.growth.size()) {
		return fail(std::format("wild: no species {} or its growth table", species));
	}
	if (zone >= world.zonePlaces.size()) {
		return fail(std::format("wild: zone {} has no place to meet a Pokémon", zone));
	}
	auto b = battle::givenPokemon(state.field, species, level, world.battle);
	if (!b) {
		return std::unexpected(b.error());
	}
	if (state.party.size() >= partyLimit) {
		return false;
	}
	constexpr std::uint8_t givenTerrain = 24;  // saves.md, A given Pokémon's entry
	b->trainerId = state.trainerId;
	b->item = item;
	b->experience = world.battle.growth[world.battle.species[species].growthRate][level];
	b->ball = battle::kPokeBall;
	state.caught.push_back({b->personality, battle::kPokeBall, world.zonePlaces[zone], givenTerrain, level});
	markDex(state.dexCaught, species);
	markDex(state.dexSeen, species);
	state.party.push_back(*b);
	return true;
}

Result<bool> receiveEgg(State &state, const World &world, std::uint16_t species, std::uint16_t place) {
	if (state.party.size() >= partyLimit) {
		return false;
	}
	if (species >= world.battle.species.size() || world.battle.species[species].growthRate >= world.battle.growth.size()) {
		return fail(std::format("wild: no species {} or its growth table", species));
	}
	auto b = battle::givenPokemon(state.field, species, kEggLevel, world.battle);
	if (!b) {
		return std::unexpected(b.error());
	}
	constexpr std::uint8_t kEggTerrain = 0;
	b->trainerId = state.trainerId;
	b->experience = world.battle.growth[world.battle.species[species].growthRate][kEggLevel];
	b->egg = true;
	b->friendship = world.battle.species[species].eggCycles;
	b->ball = battle::kPokeBall;
	b->eggPlace = place;
	state.caught.push_back({b->personality, battle::kPokeBall, 0, kEggTerrain, 0, place});
	state.party.push_back(*b);
	return true;
}

Result<Respawn> respawnOf(const State &state, const World &world) {
	if (state.respawn == 0 || state.respawn > world.respawns.size()) {
		return fail(std::format("wild: respawn id {} names no entry", state.respawn));
	}
	return world.respawns[state.respawn - 1u];
}

void entered(State &state, const World &world, std::uint16_t zone) {
	radar::clear(state.radar);  // a zone's border or a warp (encounters.md, The Poké Radar)
	for (std::size_t i = 0; i < world.respawns.size(); ++i) {
		if (world.respawns[i].allowed && world.respawns[i].zone == zone) {
			state.respawn = static_cast<std::uint16_t>(i + 1);
			return;
		}
	}
}

bool waiting(const State &state) {
	return state.battle && state.battle->over && !state.battle->ran && state.battle->battlers[0].hp == 0 &&
	       state.battle->battlers[1].hp > 0;
}

}  // namespace pt::sim::wild
