#include "sim/wild.h"

#include <algorithm>
#include <format>

#include "formats/item.h"
#include "fs/tree.h"

namespace pt::sim::wild {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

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
constexpr std::size_t partyLimit = 6;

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

// A single battle's view of the player's party before each turn: the members able to come in, as the battle
// holds them, for Roar's switch (battle-moves.md, Roar and Whirlwind).
Result<void> seatBench(const State &state, battle::BattleState &b, const World &world) {
	b.playerReserves = 0;
	b.playerMember = state.fighting;
	b.playerParty = static_cast<std::uint8_t>(state.party.size());
	for (std::size_t i = 0; i < state.party.size() && b.playerReserves < b.playerBench.size(); ++i) {
		if (i == state.fighting || !battle::able(state.party[i])) {
			continue;
		}
		auto member = fighterOf(state.party[i], world);
		if (!member) {
			return std::unexpected(member.error());
		}
		b.playerBench[b.playerReserves] = *member;
		b.playerBenchMember[b.playerReserves] = static_cast<std::uint8_t>(i);
		b.playerReserves += 1;
	}
	return {};
}

// What a member that left the battle keeps in the party: its HP, PP, status and held item.
void keep(battle::Battler &entry, const battle::Battler &out) {
	entry.hp = out.hp;
	entry.pp = out.pp;
	entry.status = out.status & ~battle::kToxicCounter;  // battle-moves.md, Toxic
	// a berry used up stays gone after the battle (battle-moves.md, Held items)
	entry.item = out.item;
}

constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'W', 'S'};
constexpr std::uint32_t kVersion = 31;
constexpr unsigned kShiftBit = 1, kOfferedBit = 2;  // the save's style byte

void put(std::vector<std::uint8_t> &out, std::uint64_t v, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
	}
}

// FNV-1a: catches damage, not tampering.
std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
	std::uint32_t h = 2166136261u;
	for (std::uint8_t b : bytes) {
		h = (h ^ b) * 16777619u;
	}
	return h;
}

// Reads with bounds: each read past the end sets `cut` and gives 0.
struct Reader {
	std::span<const std::uint8_t> in;
	std::size_t at = 0;
	bool cut = false;
	std::uint64_t get(int bytes) {
		if (in.size() - at < static_cast<std::size_t>(bytes)) {
			cut = true;
			return 0;
		}
		std::uint64_t v = 0;
		for (int i = 0; i < bytes; ++i) {
			v |= std::uint64_t{in[at++]} << (8 * i);
		}
		return v;
	}
};

}  // namespace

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

namespace {

// Species' bit in a Pokédex bitfield (saves.md); species past the bits are left alone.
void markDex(DexBits &bits, std::uint16_t species) {
	if (species != 0 && species <= bits.size() * 8) {
		bits[(species - 1u) / 8] = static_cast<std::uint8_t>(bits[(species - 1u) / 8] | 1u << ((species - 1u) % 8));
	}
}

}  // namespace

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

enum class Draw : std::uint8_t { Step, Scent };

// arrive and scent: the tile's checks, then the draw `how` names, then the battle.
// The wild Pokémon built from the field generator and the battle begun against the party's `fighter`, in `zone` on a
// tile of `behaviour` (battle.md, A wild battle's start).
Result<void> startWild(State &next, const World &world, std::size_t fighter, std::uint16_t species, std::uint8_t level,
                       std::uint16_t zone, std::uint8_t behaviour) {
	auto enemy = battle::wildPokemon(next.field, species, level, world.battle);
	if (!enemy) {
		return std::unexpected(enemy.error());
	}
	auto player = fighterOf(next.party[fighter], world);
	if (!player) {
		return std::unexpected(player.error());
	}
	const std::uint32_t seed = next.battleSeed.value_or(next.field.state);
	next.battleSeed.reset();
	// Wild battles draw for critical hits (battle.md, A whole turn; O38).
	next.battle = battle::begin(battle::Kind::Wild, *player, *enemy, seed, true);
	markDex(next.dexSeen, enemy->species);  // the battle's copy goes back to the save at its end (saves.md, Pokédex)
	next.battlePlace = zone < world.zonePlaces.size() ? world.zonePlaces[zone] : 0;
	next.battleTerrain = terrainOf(world, behaviour, zone < world.zoneBackgrounds.size() ? world.zoneBackgrounds[zone] : 0xFF);
	next.fighting = static_cast<std::uint8_t>(fighter);
	next.participants = static_cast<std::uint8_t>(1u << fighter);
	next.last.reset();
	return {};
}

Result<bool> meet(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour, std::uint8_t hour,
                  Draw how, std::optional<std::uint16_t> marshBalls = std::nullopt) {
	if (state.battle || state.doubles) {
		return fail(how == Draw::Step ? "wild: the field stepped during a battle" : "wild: Sweet Scent during a battle");
	}
	const std::uint8_t attributes = world.tiles[behaviour];
	if ((attributes & encounterBit) == 0) {
		return false;
	}
	if ((attributes & waterBit) != 0) {
		return fail(std::format("wild: behaviour {:#04x} meets Pokémon on water; surfing is not played", behaviour));
	}
	const auto fighter = lead(state);
	if (!fighter) {
		return false;  // nobody to fight: no draw (encounters.md, The engine's rule)
	}
	if (zone >= world.zoneRecords.size()) {
		return fail(std::format("wild: zone {} is past the zone table", zone));
	}
	const std::uint16_t id = world.zoneRecords[zone];
	if (id == formats::Zone::noEncounters) {
		return false;
	}
	if (id >= world.records.size() || !world.records[id]) {
		return fail(std::format("wild: zone {}'s encounter record {} does not read", zone, id));
	}
	State next = state;
	auto met = how == Draw::Step ? grassStep(next.field, next.steps, *world.records[id], hour)
	                             : scentDraw(next.field, *world.records[id], hour);
	if (!met) {
		return std::unexpected(met.error());
	}
	// A repel keeps off a wild Pokémon of a lower level than the lead, after its draws (field-menus.md, Repel).
	if (!*met || (how == Draw::Step && state.repel != 0 && (*met)->level < state.party[*fighter].level)) {
		state = std::move(next);
		return false;
	}
	if (auto r = startWild(next, world, *fighter, (*met)->species, (*met)->level, zone, behaviour); !r) {
		return std::unexpected(r.error());
	}
	if (marshBalls) {
		battle::BattleState &b = *next.battle;
		b.marsh = true;
		b.balls = *marshBalls;
		if (auto r = battle::marshFleeTest(b, world.battle); !r) {
			return std::unexpected(r.error());
		}
	}
	next.steps = 0;  // encounters.md, Encounter tiles
	state = std::move(next);
	return true;
}

}  // namespace

bool repelStep(State &state) {
	if (state.repel == 0) {
		return false;
	}
	--state.repel;
	return state.repel == 0;
}

Result<bool> arrive(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour, std::uint8_t hour) {
	return meet(state, world, zone, behaviour, hour, Draw::Step);
}

Result<bool> scent(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour, std::uint8_t hour) {
	return meet(state, world, zone, behaviour, hour, Draw::Scent);
}

Result<bool> beginMarsh(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour,
                        std::uint8_t hour, std::uint16_t balls) {
	return meet(state, world, zone, behaviour, hour, Draw::Step, balls);
}

Result<void> beginScripted(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour,
                           std::uint16_t species, std::uint8_t level) {
	if (state.battle || state.doubles) {
		return fail("wild: a battle is already on");
	}
	const auto fighter = lead(state);
	if (!fighter) {
		return fail("wild: a scripted wild battle with nobody able to fight");
	}
	// The build reads party slot 0 as the lead, fainted or not; these abilities change its draws (battle.md, A
	// scripted wild battle), which wildPokemon does not play.
	constexpr std::array<battle::Ability, 3> kLeadAbilities{battle::Ability::Synchronize, battle::Ability::CuteCharm,
	                                                        battle::Ability::CompoundEyes};
	const auto ability = static_cast<battle::Ability>(state.party[0].ability);
	if (std::ranges::find(kLeadAbilities, ability) != kLeadAbilities.end()) {
		return fail(std::format("wild: a scripted wild battle with a lead of ability {} is not played",
		                        state.party[0].ability));
	}
	State next = state;
	if (auto r = startWild(next, world, *fighter, species, level, zone, behaviour); !r) {
		return std::unexpected(r.error());
	}
	state = std::move(next);
	return {};
}

namespace {

Result<void> beginDouble(State &state, const World &world, std::uint16_t number,
                         const formats::trainer::Trainer &trainer) {
	std::array<std::uint8_t, 2> members{};
	std::size_t able = 0;
	for (std::size_t i = 0; i < state.party.size() && able < 2; ++i) {
		if (battle::able(state.party[i])) {
			members[able++] = static_cast<std::uint8_t>(i);
		}
	}
	if (able < 2) {
		return fail(std::format("wild: trainer {}'s double battle with fewer than two able to fight is not played",
		                        number));
	}
	auto party = battle::trainerParty(number, world.battle);
	if (!party) {
		return std::unexpected(party.error());
	}
	if (party->size() != 2) {
		return fail(std::format("wild: trainer {} has {} Pokémon: a double battle's replacements are not played", number,
		                        party->size()));
	}
	battle::BattleState d{.kind = battle::Kind::Trainer, .count = 4};
	for (std::size_t i = 0; i < state.party.size(); ++i) {
		d.playerReserves += battle::able(state.party[i]) && i != members[0] && i != members[1];
	}
	for (std::size_t k = 0; k < 2; ++k) {
		auto mine = fighterOf(state.party[members[k]], world);
		if (!mine) {
			return std::unexpected(mine.error());
		}
		d.battlers[2 * k] = *mine;
		d.battlers[2 * k + 1] = (*party)[k];
	}
	State next = state;
	d.rng.state = next.battleSeed.value_or(next.field.state);
	next.battleSeed.reset();
	d.aiFlags = trainer.aiFlags;
	// trainer 368's double battle draws for critical hits (battle-doubles.md, Double battles)
	d.criticals = true;
	battle::noteSpeeds(d);  // the sorts as the battle opens
	d.playerId = next.trainerId;
	for (const battle::Battler &foe : *party) {
		markDex(next.dexSeen, foe.species);
	}
	next.doubles = d;
	next.doublesMembers = members;
	next.participants = static_cast<std::uint8_t>(1u << members[0] | 1u << members[1]);
	next.trainer = number;
	next.enemyMember = 0;
	next.last.reset();
	state = std::move(next);
	return {};
}

// Command 672's battle: the player and a partner against two trainers, one Pokémon each side's battler (battle.md,
// Multi battles).
Result<void> beginMulti(State &state, const World &world, const TrainerStart &start) {
	const auto fighter = lead(state);
	if (!fighter) {
		return fail("wild: a multi battle with nobody able to fight");
	}
	const std::array<std::uint16_t, 3> numbers{start.enemy1, start.partner, start.enemy2};
	std::array<battle::Battler, 3> first{};
	for (std::size_t k = 0; k < numbers.size(); ++k) {
		if (numbers[k] == 0 || numbers[k] >= world.battle.trainers.size()) {
			return fail(std::format("wild: no trainer {}", numbers[k]));
		}
		auto party = battle::trainerParty(numbers[k], world.battle);
		if (!party) {
			return std::unexpected(party.error());
		}
		if (party->size() != 1) {
			return fail(std::format("wild: trainer {} has {} Pokémon: a multi battle's replacements are not played",
			                        numbers[k], party->size()));
		}
		first[k] = party->front();
	}
	auto mine = fighterOf(state.party[*fighter], world);
	if (!mine) {
		return std::unexpected(mine.error());
	}
	battle::BattleState d{.kind = battle::Kind::Trainer, .count = 4};
	d.battlers = {*mine, first[0], first[1], first[2]};
	for (std::size_t i = 0; i < state.party.size(); ++i) {
		d.playerReserves += battle::able(state.party[i]) && i != *fighter;
	}
	d.multi = true;
	d.aiFlags = world.battle.trainers[start.enemy1].aiFlags;
	d.partnerFlags = world.battle.trainers[start.partner].aiFlags;
	d.secondFlags = world.battle.trainers[start.enemy2].aiFlags;
	d.criticals = true;  // as in trainer 368's double battle (battle-doubles.md, Double battles)
	State next = state;
	d.rng.state = next.battleSeed.value_or(next.field.state);
	next.battleSeed.reset();
	battle::noteSpeeds(d);
	d.playerId = next.trainerId;
	markDex(next.dexSeen, first[0].species);
	markDex(next.dexSeen, first[2].species);
	next.doubles = d;
	next.doublesMembers = {*fighter, *fighter};
	next.participants = static_cast<std::uint8_t>(1u << *fighter);
	next.trainer = start.enemy1;
	next.secondTrainer = start.enemy2;
	next.partner = start.partner;
	next.enemyMember = 0;
	next.last.reset();
	state = std::move(next);
	return {};
}

}  // namespace

Result<void> beginTrainer(State &state, const World &world, const TrainerStart &start) {
	if (state.battle || state.doubles) {
		return fail("wild: a battle is already on");
	}
	if ((start.partner != 0) != (start.enemy2 != 0)) {
		return fail(std::format("wild: trainers {}, {} and partner {}: a partner without a second enemy or the other way "
		                        "round is not played", start.enemy1, start.enemy2, start.partner));
	}
	if (start.partner != 0) {
		return beginMulti(state, world, start);
	}
	if (start.enemy1 == 0 || start.enemy1 >= world.battle.trainers.size()) {
		return fail(std::format("wild: no trainer {}", start.enemy1));
	}
	const formats::trainer::Trainer &trainer = world.battle.trainers[start.enemy1];
	if (trainer.battleKind == 2) {
		return beginDouble(state, world, start.enemy1, trainer);
	}
	if (trainer.battleKind != 0) {
		return fail(std::format("wild: trainer {} has battle kind {}, not played", start.enemy1, trainer.battleKind));
	}
	const auto fighter = lead(state);
	if (!fighter) {
		return fail("wild: a trainer battle with nobody able to fight");
	}
	auto party = battle::trainerParty(start.enemy1, world.battle);
	if (!party) {
		return std::unexpected(party.error());
	}
	auto player = fighterOf(state.party[*fighter], world);
	if (!player) {
		return std::unexpected(player.error());
	}
	State next = state;
	const std::uint32_t seed = next.battleSeed.value_or(next.field.state);
	next.battleSeed.reset();
	next.battle = battle::begin(battle::Kind::Trainer, *player, party->front(), seed, false);
	markDex(next.dexSeen, party->front().species);
	next.battle->aiFlags = trainer.aiFlags;
	setReserves(*next.battle, *party);
	next.fighting = *fighter;
	next.participants = static_cast<std::uint8_t>(1u << *fighter);
	next.trainer = start.enemy1;
	next.enemyMember = 0;
	next.shift = start.shift;
	next.switchOffered = false;
	next.last.reset();
	state = std::move(next);
	return {};
}

std::optional<std::uint16_t> healing(const World &world, std::uint16_t item, std::uint16_t maxHp) {
	if (item >= world.items.size()) {
		return std::nullopt;
	}
	const auto &p = world.items[item].partyParameters;
	constexpr std::uint8_t hpBit = 0x04, allStatuses = 0x3F, fullHp = 255;
	// Byte 0 the statuses cured (none are played), byte 5's 0x04 HP, byte 13 the amount; the rest revive, raise stats,
	// restore PP or change friendship.
	for (std::size_t i = 1; i < p.size(); ++i) {
		if (i != 5 && i != 13 && p[i] != 0) {
			return std::nullopt;
		}
	}
	if ((p[0] != 0 && p[0] != allStatuses) || p[5] != hpBit || p[13] == 0 || p[13] == fullHp - 1) {
		return std::nullopt;
	}
	return p[13] == fullHp ? maxHp : p[13];
}

Result<void> usable(const State &state, const World &world, std::uint16_t item, std::optional<std::uint8_t> member) {
	if (!state.battle) {
		return fail("wild: no battle is on");
	}
	if (waiting(state)) {
		return fail("wild: the fighter fainted: send another in first");
	}
	auto held = bag::count(state.bag, world.itemPockets, item);
	if (!held) {
		return std::unexpected(held.error());
	}
	if (*held == 0) {
		return fail(std::format("wild: the bag holds no item {}", item));
	}
	if (item >= battle::kMasterBall && item <= battle::kPokeBall) {
		if (state.battle->kind == battle::Kind::Trainer) {
			return fail("wild: a ball cannot be thrown at a trainer's Pokémon");
		}
		if (state.party.size() >= partyLimit && std::ranges::all_of(state.boxFilled, std::identity{})) {
			return fail("wild: the party and every box are full: no room for a catch");
		}
		return {};
	}
	if (!healing(world, item, 1)) {
		return fail(std::format("wild: item {} in battle is not played (O44)", item));
	}
	if (!member) {
		return {};
	}
	if (*member >= state.party.size()) {
		return fail(std::format("wild: no party member {}", *member));
	}
	const battle::Battler &who = *member == state.fighting ? state.battle->battlers[0] : state.party[*member];
	if (who.hp == 0 || who.hp >= who.maxHp) {
		return fail(std::format("wild: item {} would have no effect on party member {}", item, *member));
	}
	return {};
}

Result<void> catchInto(State &state, const World &world, const battle::Battler &foe, std::uint16_t ball) {
	std::optional<std::size_t> slot;
	if (state.party.size() >= partyLimit) {
		for (std::size_t i = 0; i < boxSlotCount && !slot; ++i) {
			const std::size_t at = (state.currentBox * boxSlots + i) % boxSlotCount;
			if (!state.boxFilled[at]) {
				slot = at;
			}
		}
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
	state.caught.push_back({foe.personality, ball, state.battlePlace, state.battleTerrain, foe.level});
	markDex(state.dexCaught, foe.species);
	markDex(state.dexSeen, foe.species);
	if (!slot) {
		state.party.push_back(member);
		return {};
	}
	state.boxFilled[*slot] = true;
	state.boxed.push_back({static_cast<std::uint16_t>(*slot), member});
	state.currentBox = static_cast<std::uint8_t>(*slot / boxSlots);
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
	state.caught.push_back({b->personality, battle::kPokeBall, 0, kEggTerrain, 0, place});
	state.party.push_back(*b);
	return true;
}

namespace {

// The Great Marsh's menu (battle.md, The Great Marsh's battle): Ball, Bait, Mud and Run, each the turn's only
// action; the battle ends with a catch (a Safari Ball's), a run, the wild Pokémon's flight or the last ball's
// miss.
using MarshItem = std::pair<Choice::Kind, battle::MarshAction>;
constexpr std::array<MarshItem, 4> kMarshMenu{{
	{Choice::Kind::Ball, battle::MarshAction::Ball},
	{Choice::Kind::Bait, battle::MarshAction::Bait},
	{Choice::Kind::Mud, battle::MarshAction::Mud},
	{Choice::Kind::Run, battle::MarshAction::Run},
}};

Result<battle::Turn> chooseMarsh(State &state, const World &world, const Choice &choice) {
	const auto *item = std::ranges::find(kMarshMenu, choice.kind, &MarshItem::first);
	if (item == kMarshMenu.end()) {
		return fail("wild: the Great Marsh's battle takes only a ball, bait, mud or a run");
	}
	State next = state;
	battle::BattleState b = *next.battle;
	auto turn = battle::step(b, battle::TurnInput{.marsh = item->second}, world.battle);
	if (!turn) {
		return std::unexpected(turn.error());
	}
	if (!b.over) {
		next.battle = std::move(b);
		state = std::move(next);
		return turn;
	}
	if (b.caught) {
		if (auto r = catchInto(next, world, b.battlers[1], battle::kSafariBall); !r) {
			return std::unexpected(r.error());
		}
	}
	// A flight and the last ball's miss end it as a run; Turn::marsh says which.
	next.last = b.caught ? Outcome::Caught : Outcome::Ran;
	next.battle.reset();
	state = std::move(next);
	return turn;
}

}  // namespace

Result<battle::Turn> choose(State &state, const World &world, const Choice &choice) {
	if (!state.battle) {
		return fail("wild: no battle is on");
	}
	if (state.battle->marsh) {
		return chooseMarsh(state, world, choice);
	}
	if (state.switchOffered) {
		return fail("wild: answer the question whether to switch first");
	}
	const bool ball = choice.kind == Choice::Kind::Item && choice.item >= battle::kMasterBall &&
	                  choice.item <= battle::kPokeBall;
	if (choice.kind == Choice::Kind::Item) {
		if (auto r = usable(state, world, choice.item, ball ? std::nullopt : std::optional{choice.member}); !r) {
			return std::unexpected(r.error());
		}
	}
	State next = state;
	battle::BattleState b = *next.battle;
	std::optional<battle::Battler> newcomer;
	std::optional<std::uint16_t> thrown, heal;
	std::uint16_t healedOther = 0;
	if (choice.kind == Choice::Kind::Item) {
		if (auto r = bag::take(next.bag, world.itemPockets, choice.item, 1); !r) {
			return std::unexpected(r.error());
		}
		if (ball) {
			thrown = choice.item;
		} else if (choice.member == next.fighting) {
			heal = healing(world, choice.item, b.battlers[0].maxHp);
		} else {
			// Another member heals in the party; the fighter's turn is an item's all the same.
			battle::Battler &other = next.party[choice.member];
			healedOther = std::min<std::uint16_t>(*healing(world, choice.item, other.maxHp),
			                                      static_cast<std::uint16_t>(other.maxHp - other.hp));
			other.hp = static_cast<std::uint16_t>(other.hp + healedOther);
			heal = 0;
		}
	}
	if (choice.kind == Choice::Kind::Switch) {
		if (choice.member >= next.party.size() || choice.member == next.fighting || !battle::able(next.party[choice.member])) {
			return fail(std::format("wild: party member {} cannot be sent in", choice.member));
		}
		auto in = fighterOf(next.party[choice.member], world);
		if (!in) {
			return std::unexpected(in.error());
		}
		newcomer = std::move(*in);
	}
	if (waiting(next)) {
		if (!newcomer) {
			return fail("wild: the fighter fainted: send another in first (running instead is not played, O44)");
		}
		if (auto r = battle::sendIn(b, *newcomer); !r) {
			return std::unexpected(r.error());
		}
		next.fighting = choice.member;
		next.participants = static_cast<std::uint8_t>(next.participants | 1u << choice.member);
		next.battle = std::move(b);
		state = std::move(next);
		return battle::Turn{};
	}
	if (newcomer) {
		keep(next.party[next.fighting], b.battlers[0]);
	}
	if (auto r = seatBench(next, b, world); !r) {
		return std::unexpected(r.error());
	}
	auto turn = battle::step(
		b, battle::TurnInput{.player = {battle::Choice{.slot = choice.slot, .passTo = choice.passTo}},
		                  .enemySlot = choice.enemySlot,
		                  .run = choice.kind == Choice::Kind::Run,
		                  .switchTo = newcomer,
		                  .ball = thrown,
		                  .heal = heal},
		world.battle);
	if (!turn) {
		return std::unexpected(turn.error());
	}
	if (newcomer) {
		next.fighting = choice.member;
		next.participants = static_cast<std::uint8_t>(next.participants | 1u << choice.member);
	}
	if (turn->playerForcedIn) {
		// Roar or Baton Pass sent the player's member out: it keeps what it had, back on the bench.
		for (std::size_t i = 0; i < b.playerReserves; ++i) {
			if (b.playerBenchMember[i] == next.fighting) {
				keep(next.party[next.fighting], b.playerBench[i]);
			}
		}
		next.fighting = *turn->playerForcedIn;
		next.participants = static_cast<std::uint8_t>(next.participants | 1u << next.fighting);
	}
	if (heal && *heal == 0) {
		turn->healed = healedOther;
	}
	if (turn->thrown) {
		// The throw's picture draws from the field's generator, and once more when the Pokémon breaks free (battle.md,
		// Catching).
		next.field.next();
		next.field.next();
		if (!turn->thrown->caught) {
			next.field.next();
		}
	}
	// The trainer's own switch, or one Roar forced (battle-moves.md, Roar and Whirlwind): a new foe to see
	// and to share.
	if (const auto in = turn->enemySwitched ? turn->enemySwitched : turn->forcedIn; in) {
		next.enemyMember = *in;
		markDex(next.dexSeen, b.battlers[1].species);
		next.participants = static_cast<std::uint8_t>(1u << next.fighting);
	}
	if (!b.over) {
		next.battle = std::move(b);
		state = std::move(next);
		return turn;
	}
	const battle::Battler &out = b.battlers[0];
	battle::Battler &entry = next.party[next.fighting];
	entry.hp = out.hp;
	entry.pp = out.pp;
	entry.status = out.status & ~battle::kToxicCounter;
	entry.item = out.item;
	if (b.ran) {
		next.last = Outcome::Ran;
	} else if (b.caught) {
		if (auto r = catchInto(next, world, b.battlers[1], thrown.value_or(0)); !r) {
			return std::unexpected(r.error());
		}
		next.last = Outcome::Caught;
	} else if (out.hp == 0) {
		if (lead(next)) {
			next.battle = std::move(b);  // waiting for the player to send another in
			state = std::move(next);
			return turn;
		}
		next.last = Outcome::Lost;
		turn->moneyLost = battle::moneyLost(next.party, next.badges, next.money, world.battle);
		next.money -= turn->moneyLost;
	} else {
		std::uint8_t share = 0;
		for (std::size_t m = 0; m < next.party.size(); ++m) {
			share = static_cast<std::uint8_t>(share + ((unsigned{next.participants} >> m & 1u) != 0 && next.party[m].hp > 0 ? 1 : 0));
		}
		for (std::size_t m = 0; m < next.party.size(); ++m) {
			battle::Battler &p = next.party[m];
			if ((unsigned{next.participants} >> m & 1u) == 0 || p.hp == 0) {
				continue;
			}
			auto gained = battle::gain(p, b.battlers[1], b.kind, world.battle, p.trainerId != next.trainerId, share);
			if (!gained) {
				return std::unexpected(gained.error());
			}
			if (m == next.fighting) {
				turn->gain = *gained;
			}
			turn->gains.push_back({.gain = std::move(*gained), .member = static_cast<std::uint8_t>(m)});
		}
		if (next.trainer != 0 && b.reserves > 0) {
			// The fighter as its gains left it, the battle's stages kept (battle.md, Fainting).
			auto fighter = fighterOf(next.party[next.fighting], world);
			if (!fighter) {
				return std::unexpected(fighter.error());
			}
			if (b.reserves > 1 && fighter->level != b.battlers[0].level) {
				return fail("wild: a trainer's choice of its next Pokémon after the player's rose a level is not "
				            "measured (O44)");
			}
			auto member = battle::sendInNext(b, world.battle);
			if (!member) {
				return std::unexpected(member.error());
			}
			fighter->stages = b.battlers[0].stages;
			b.battlers[0] = *fighter;
			next.enemyMember = *member;
			markDex(next.dexSeen, b.battlers[1].species);
			next.participants = static_cast<std::uint8_t>(1u << next.fighting);
			bool another = false;
			for (std::size_t m = 0; m < next.party.size(); ++m) {
				another = another || (m != next.fighting && battle::able(next.party[m]));
			}
			next.switchOffered = next.shift && another;
			next.battle = std::move(b);
			state = std::move(next);
			return turn;
		}
		if (next.trainer != 0) {
			auto paid = battle::prize(next.trainer, world.battle);
			if (!paid) {
				return std::unexpected(paid.error());
			}
			constexpr std::uint32_t moneyLimit = 999999;
			turn->prize = *paid;
			next.money = std::min(moneyLimit, next.money + *paid);
		}
		next.last = Outcome::Won;
	}
	next.battle.reset();
	next.trainer = 0;
	next.enemyMember = 0;
	next.participants = 0;
	next.shift = false;
	state = std::move(next);
	return turn;
}

Result<void> answer(State &state, const World &world, std::optional<std::uint8_t> member) {
	if (!state.switchOffered || !state.battle) {
		return fail("wild: no question whether to switch is waiting");
	}
	State next = state;
	next.switchOffered = false;
	if (member) {
		if (*member >= next.party.size() || *member == next.fighting || !battle::able(next.party[*member])) {
			return fail(std::format("wild: party member {} cannot be sent in", *member));
		}
		auto in = fighterOf(next.party[*member], world);
		if (!in) {
			return std::unexpected(in.error());
		}
		battle::Battler &out = next.party[next.fighting];
		out.hp = next.battle->battlers[0].hp;
		out.pp = next.battle->battlers[0].pp;
		out.status = next.battle->battlers[0].status & ~battle::kToxicCounter;
		out.item = next.battle->battlers[0].item;
		if (auto r = battle::shiftIn(*next.battle, *in); !r) {
			return std::unexpected(r.error());
		}
		next.fighting = *member;
		next.participants = static_cast<std::uint8_t>(next.participants | 1u << *member);
	}
	state = std::move(next);
	return {};
}

namespace {

// A double battle's battler back into its party entry.
void giveBack(battle::Battler &entry, const battle::Battler &out) {
	entry.level = out.level;
	entry.attack = out.attack;
	entry.defence = out.defence;
	entry.speed = out.speed;
	entry.spAttack = out.spAttack;
	entry.spDefence = out.spDefence;
	entry.hp = out.hp;
	entry.maxHp = out.maxHp;
	for (std::size_t slot = 0; slot < entry.moves.size(); ++slot) {
		// a mimicked slot keeps the party's move (battle-moves.md, Mimic)
		if ((out.counters & battle::kMimickedFirst << slot) == 0) {
			entry.moves[slot] = out.moves[slot];
			entry.pp[slot] = out.pp[slot];
		}
	}
	entry.status = out.status & ~battle::kToxicCounter;
	entry.item = out.item;
	entry.experience = out.experience;
	entry.effort = out.effort;
}

}  // namespace

Result<void> replaceDouble(State &state, const World &world, std::uint8_t member) {
	if (!state.doubles || state.doubles->replacing == battle::kNoBattler) {
		return fail("wild: no battler waits for a member to come in");
	}
	if (member >= state.party.size() || !battle::able(state.party[member]) || member == state.doublesMembers[0] ||
	    member == state.doublesMembers[1]) {
		return fail(std::format("wild: member {} cannot come in: out, fainted or not in the party", member));
	}
	auto fighter = fighterOf(state.party[member], world);
	if (!fighter) {
		return std::unexpected(fighter.error());
	}
	State next = state;
	const std::uint8_t b = next.doubles->replacing;
	giveBack(next.party[next.doublesMembers[b / 2]], next.doubles->battlers[b]);
	if (auto in = battle::replace(*next.doubles, b, *fighter, world.battle); !in) {
		return std::unexpected(in.error());
	}
	next.doublesMembers[b / 2] = member;
	next.participants = static_cast<std::uint8_t>(next.participants | 1u << member);
	state = std::move(next);
	return {};
}

Result<battle::Turn> chooseDouble(State &state, const World &world,
                                           const std::array<battle::Choice, 2> &choices) {
	if (!state.doubles) {
		return fail("wild: no double battle is on");
	}
	if (state.doubles->replacing != battle::kNoBattler) {
		return fail("wild: a member must come in before the next turn");
	}
	const std::size_t players = state.doubles->multi ? 1 : 2;  // a multi battle's battler 2 is the partner's
	for (std::size_t k = 0; k < players; ++k) {
		const auto b = static_cast<std::uint8_t>(2 * k);
		if (state.doubles->battlers[b].hp != 0) {
			if (auto ok = battle::aimed(*state.doubles, b, choices[k], world.battle); !ok) {
				return std::unexpected(ok.error());
			}
		}
	}
	State next = state;
	battle::BattleState d = *next.doubles;
	auto turn = battle::step(d, {.player = choices}, world.battle);
	if (!turn) {
		return std::unexpected(turn.error());
	}
	if (!d.over) {
		next.doubles = std::move(d);
		state = std::move(next);
		return turn;
	}
	for (std::size_t k = 0; k < players; ++k) {
		giveBack(next.party[next.doublesMembers[k]], d.battlers[2 * k]);
	}
	if (d.battlers[0].hp == 0 && (d.multi || d.battlers[2].hp == 0)) {
		next.last = Outcome::Lost;
		const std::uint32_t lost = battle::moneyLost(next.party, next.badges, next.money, world.battle);
		next.money -= lost;
	} else {
		constexpr std::uint32_t moneyLimit = 999999;
		// A multi battle pays both trainers' prizes (battle-doubles.md, Multi battles).
		for (std::uint16_t paying : {next.trainer, next.secondTrainer}) {
			if (paying == 0) {
				continue;
			}
			auto paid = battle::prize(paying, world.battle);
			if (!paid) {
				return std::unexpected(paid.error());
			}
			next.money = std::min(moneyLimit, next.money + *paid);
		}
		next.last = Outcome::Won;
	}
	next.doubles.reset();
	next.doublesMembers = {};
	next.trainer = 0;
	next.secondTrainer = 0;
	next.partner = 0;
	next.participants = 0;
	state = std::move(next);
	return turn;
}

Result<Respawn> respawnOf(const State &state, const World &world) {
	if (state.respawn == 0 || state.respawn > world.respawns.size()) {
		return fail(std::format("wild: respawn id {} names no entry", state.respawn));
	}
	return world.respawns[state.respawn - 1u];
}

void entered(State &state, const World &world, std::uint16_t zone) {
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

std::vector<std::uint8_t> save(const State &s) {
	std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
	put(out, kVersion, 4);
	put(out, s.field.state, 4);
	put(out, s.steps, 1);
	put(out, s.repel, 1);
	put(out, s.party.size(), 1);
	for (const battle::Battler &b : s.party) {
		battle::saveBattler(out, b);
	}
	if (s.battle) {
		const std::vector<std::uint8_t> b = battle::save(*s.battle);
		put(out, b.size(), 4);
		out.insert(out.end(), b.begin(), b.end());
	} else {
		put(out, 0, 4);
	}
	put(out, s.fighting, 1);
	put(out, s.battleSeed ? 1 : 0, 1);
	put(out, s.battleSeed.value_or(0), 4);
	put(out, s.last ? static_cast<std::uint8_t>(*s.last) : 0, 1);
	put(out, s.trainer, 2);
	put(out, s.secondTrainer, 2);
	put(out, s.partner, 2);
	put(out, s.trainerId, 4);
	put(out, s.participants, 1);
	put(out, s.money, 4);
	put(out, s.badges, 1);
	put(out, s.respawn, 2);
	put(out, s.enemyMember, 1);
	for (const auto &pocket : s.bag) {
		put(out, pocket.size(), 2);
		for (const formats::ItemSlot &slot : pocket) {
			put(out, slot.item, 2);
			put(out, slot.count, 2);
		}
	}
	put(out, s.currentBox, 1);
	for (std::size_t i = 0; i < boxSlotCount; i += 8) {
		std::uint8_t bits = 0;
		for (std::size_t k = 0; k < 8 && i + k < boxSlotCount; ++k) {
			bits = static_cast<std::uint8_t>(bits | (s.boxFilled[i + k] ? 1u << k : 0u));
		}
		put(out, bits, 1);
	}
	put(out, s.boxed.size(), 2);
	for (const Boxed &b : s.boxed) {
		put(out, b.slot, 2);
		battle::saveBattler(out, b.pokemon);
	}
	put(out, s.caught.size(), 2);
	for (const Catch &k : s.caught) {
		put(out, k.personality, 4);
		put(out, k.ball, 2);
		put(out, k.place, 1);
		put(out, k.terrain ? 1 : 0, 1);
		put(out, k.terrain.value_or(0), 1);
		put(out, k.level, 1);
		put(out, k.eggPlace ? 1 : 0, 1);
		put(out, k.eggPlace.value_or(0), 2);
	}
	put(out, s.traded.size(), 2);
	for (const trade::Traded &t : s.traded) {
		put(out, t.personality, 4);
		for (std::uint16_t ch : t.trainerName) {
			put(out, ch, 2);
		}
		put(out, t.trainerGender, 1);
		put(out, t.language, 1);
		put(out, t.level, 1);
		out.insert(out.end(), t.contest.begin(), t.contest.end());
	}
	for (const DexBits *bits : {&s.dexCaught, &s.dexSeen}) {
		for (const std::uint8_t b : *bits) {
			put(out, b, 1);
		}
	}
	put(out, s.playTime.hours, 2);
	put(out, s.playTime.minutes, 1);
	put(out, s.playTime.seconds, 1);
	put(out, s.playTime.cycles, 4);
	put(out, s.battlePlace, 1);
	put(out, s.battleTerrain ? 1 : 0, 1);
	put(out, s.battleTerrain.value_or(0), 1);
	if (s.doubles) {
		const std::vector<std::uint8_t> d = battle::save(*s.doubles);
		put(out, d.size(), 4);
		out.insert(out.end(), d.begin(), d.end());
	} else {
		put(out, 0, 4);
	}
	put(out, s.doublesMembers[0], 1);
	put(out, s.doublesMembers[1], 1);
	put(out, (s.shift ? kShiftBit : 0u) | (s.switchOffered ? kOfferedBit : 0u), 1);
	put(out, checksum(out), 4);
	return out;
}

Result<State> load(std::span<const std::uint8_t> bytes) {
	if (bytes.size() < kMagic.size() + 8 || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) {
		return fail("not a wild state");
	}
	Reader r{bytes.first(bytes.size() - 4), kMagic.size()};
	Reader sum{bytes, bytes.size() - 4};
	if (sum.get(4) != checksum(bytes.first(bytes.size() - 4))) {
		return fail("the wild state is damaged");
	}
	if (r.get(4) != kVersion) {
		return fail("a wild state of another version");
	}
	State s;
	s.field.state = static_cast<std::uint32_t>(r.get(4));
	s.steps = static_cast<std::uint8_t>(r.get(1));
	s.repel = static_cast<std::uint8_t>(r.get(1));
	const auto members = r.get(1);
	if (members > partyLimit) {
		return fail("the wild state's party has more than six");
	}
	for (std::uint64_t i = 0; i < members && !r.cut; ++i) {
		auto b = battle::loadBattler(r.in, r.at);
		if (!b) {
			return std::unexpected(b.error());
		}
		s.party.push_back(*b);
	}
	const auto battleSize = r.get(4);
	if (battleSize > 0 && !r.cut) {
		if (battleSize > r.in.size() - r.at) {
			return fail("the wild state's battle is cut off");
		}
		auto b = battle::load(r.in.subspan(r.at, battleSize));
		if (!b) {
			return std::unexpected(b.error());
		}
		s.battle = *b;
		r.at += battleSize;
	}
	s.fighting = static_cast<std::uint8_t>(r.get(1));
	const auto pinned = r.get(1);
	const auto seed = static_cast<std::uint32_t>(r.get(4));
	const auto last = r.get(1);
	s.trainer = static_cast<std::uint16_t>(r.get(2));
	s.secondTrainer = static_cast<std::uint16_t>(r.get(2));
	s.partner = static_cast<std::uint16_t>(r.get(2));
	s.trainerId = static_cast<std::uint32_t>(r.get(4));
	s.participants = static_cast<std::uint8_t>(r.get(1));
	s.money = static_cast<std::uint32_t>(r.get(4));
	s.badges = static_cast<std::uint8_t>(r.get(1));
	s.respawn = static_cast<std::uint16_t>(r.get(2));
	s.enemyMember = static_cast<std::uint8_t>(r.get(1));
	for (std::size_t p = 0; p < formats::pocketCount && !r.cut; ++p) {
		const auto slots = r.get(2);
		if (slots > formats::pocketSlots[p]) {
			return fail("the wild state's bag has a pocket over its size");
		}
		for (std::uint64_t i = 0; i < slots && !r.cut; ++i) {
			const auto item = static_cast<std::uint16_t>(r.get(2));
			s.bag[p].push_back({item, static_cast<std::uint16_t>(r.get(2))});
		}
	}
	s.currentBox = static_cast<std::uint8_t>(r.get(1));
	for (std::size_t i = 0; i < boxSlotCount && !r.cut; i += 8) {
		const auto bits = r.get(1);
		for (std::size_t k = 0; k < 8 && i + k < boxSlotCount; ++k) {
			s.boxFilled[i + k] = (bits >> k & 1u) != 0;
		}
	}
	const auto boxed = r.get(2);
	if (boxed > boxSlotCount) {
		return fail("the wild state has more boxed catches than slots");
	}
	for (std::uint64_t i = 0; i < boxed && !r.cut; ++i) {
		const auto slot = static_cast<std::uint16_t>(r.get(2));
		if (r.cut) {
			break;
		}
		auto b = battle::loadBattler(r.in, r.at);
		if (!b) {
			return std::unexpected(b.error());
		}
		if (slot >= boxSlotCount || !s.boxFilled[slot] ||
		    std::ranges::any_of(s.boxed, [slot](const Boxed &o) { return o.slot == slot; })) {
			return fail("the wild state has a boxed catch in a slot it does not fill, or two in one");
		}
		s.boxed.push_back({slot, *b});
	}
	const auto catches = r.get(2);
	if (catches > partyLimit + boxSlotCount) {
		return fail("the wild state has more catches than room");
	}
	bool badCatch = false;
	for (std::uint64_t i = 0; i < catches && !r.cut; ++i) {
		Catch k;
		k.personality = static_cast<std::uint32_t>(r.get(4));
		k.ball = static_cast<std::uint16_t>(r.get(2));
		k.place = static_cast<std::uint8_t>(r.get(1));
		const auto known = r.get(1);
		const auto terrain = static_cast<std::uint8_t>(r.get(1));
		k.level = static_cast<std::uint8_t>(r.get(1));
		const auto egg = r.get(1);
		const auto eggPlace = static_cast<std::uint16_t>(r.get(2));
		badCatch = badCatch || known > 1 || egg > 1;
		if (egg == 1) {
			k.eggPlace = eggPlace;
		}
		if (known == 1) {
			k.terrain = terrain;
		}
		s.caught.push_back(k);
	}
	const std::uint64_t trades = r.get(2);
	for (std::uint64_t i = 0; i < trades && !r.cut; ++i) {
		trade::Traded t;
		t.personality = static_cast<std::uint32_t>(r.get(4));
		for (std::uint16_t &ch : t.trainerName) {
			ch = static_cast<std::uint16_t>(r.get(2));
		}
		t.trainerGender = static_cast<std::uint8_t>(r.get(1));
		t.language = static_cast<std::uint8_t>(r.get(1));
		t.level = static_cast<std::uint8_t>(r.get(1));
		for (std::uint8_t &c : t.contest) {
			c = static_cast<std::uint8_t>(r.get(1));
		}
		s.traded.push_back(t);
	}
	for (DexBits *bits : {&s.dexCaught, &s.dexSeen}) {
		for (std::uint8_t &b : *bits) {
			b = static_cast<std::uint8_t>(r.get(1));
		}
	}
	s.playTime.hours = static_cast<std::uint16_t>(r.get(2));
	s.playTime.minutes = static_cast<std::uint8_t>(r.get(1));
	s.playTime.seconds = static_cast<std::uint8_t>(r.get(1));
	s.playTime.cycles = static_cast<std::uint32_t>(r.get(4));
	if (s.playTime.cycles >= cyclesPerSecond) {
		return fail("the wild state's play time has a second's cycles or more");
	}
	s.battlePlace = static_cast<std::uint8_t>(r.get(1));
	const auto battleKnown = r.get(1);
	const auto battleTerrain = static_cast<std::uint8_t>(r.get(1));
	if (badCatch || battleKnown > 1) {
		return fail("the wild state has a damaged terrain or egg byte");
	}
	if (battleKnown == 1) {
		s.battleTerrain = battleTerrain;
	}
	const auto doublesSize = r.get(4);
	if (doublesSize > 0 && !r.cut) {
		if (doublesSize > r.in.size() - r.at) {
			return fail("the wild state's double battle is cut off");
		}
		auto d = battle::load(r.in.subspan(r.at, doublesSize));
		if (!d) {
			return std::unexpected(d.error());
		}
		s.doubles = *d;
		r.at += doublesSize;
	}
	s.doublesMembers = {static_cast<std::uint8_t>(r.get(1)), static_cast<std::uint8_t>(r.get(1))};
	const auto style = r.get(1);
	s.shift = (style & kShiftBit) != 0;
	s.switchOffered = (style & kOfferedBit) != 0;
	if (r.cut || r.at != r.in.size()) {
		return fail("the wild state is cut off or too long");
	}
	if (pinned > 1 || (last != 0 && last != 1 && last != 2 && last != 4 && last != 8) || (s.battle && s.fighting >= s.party.size()) || (s.trainer != 0 && !s.battle && !s.doubles) || ((s.secondTrainer != 0 || s.partner != 0) && !s.doubles) ||
	    (s.battle && s.doubles) ||
	    (s.doubles && (s.doublesMembers[0] >= s.party.size() || s.doublesMembers[1] >= s.party.size())) ||
	    s.currentBox >= boxCount || style > (kShiftBit | kOfferedBit) || (s.switchOffered && (!s.shift || !s.battle))) {
		return fail("the wild state has a damaged field");
	}
	if (pinned == 1) {
		s.battleSeed = seed;
	}
	if (last != 0) {
		s.last = static_cast<Outcome>(last);
	}
	return s;
}

}  // namespace pt::sim::wild
