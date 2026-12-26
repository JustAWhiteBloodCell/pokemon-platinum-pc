// Battles from the field: meeting a wild Pokémon and beginning wild, scripted, trainer, double and multi
// battles (battle.md, The wild Pokémon; docs/re/battle-doubles.md).

#include "sim/battle/play_on.h"
#include "sim/wild_internal.h"

#include <algorithm>
#include <format>
#include <utility>
#include <vector>

#include "formats/item.h"
#include "fs/tree.h"
#include "sim/form.h"

namespace pt::sim::wild {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

// The battle begun with `enemy` against the party's `fighter`, in `zone` on a tile of `behaviour` (battle.md, A wild
// battle's start).
Result<void> engage(State &next, const World &world, std::size_t fighter, const battle::Battler &enemy,
					std::uint16_t zone, std::uint8_t behaviour) {
	auto player = fighterOf(next.party[fighter], world);
	if (!player) {
		return std::unexpected(player.error());
	}
	const std::uint32_t seed = next.battleSeed.value_or(next.field.state);
	next.battleSeed.reset();
	// Wild battles draw for critical hits (battle.md, A whole turn; O38).
	next.battle = battle::begin(battle::Kind::Wild, *player, enemy, seed, true, world.battle);
	markDex(next.dexSeen, enemy.species);  // the battle's copy goes back to the save at its end (saves.md, Pokédex)
	next.battlePlace = zone < world.zonePlaces.size() ? world.zonePlaces[zone] : 0;
	next.battle->place = next.battlePlace;
	next.battleTerrain = terrainOf(world, behaviour, zone < world.zoneBackgrounds.size() ? world.zoneBackgrounds[zone] : 0xFF);
	next.battle->terrain = next.battleTerrain.value_or(battle::kNoTerrain);  // the same number (battle-moves.md, Camouflage)
	next.fighting = static_cast<std::uint8_t>(fighter);
	next.participants = static_cast<std::uint8_t>(1u << fighter);
	next.last.reset();
	next.metIn.reset();
	return {};
}

// The wild Pokémon built from the field generator and the battle begun against the party's `fighter`, in `zone` on a
// tile of `behaviour` (battle.md, A wild battle's start), in `form` if one is given.
Result<void> startWild(State &next, const World &world, std::size_t fighter, std::uint16_t species, std::uint8_t level,
                       std::uint16_t zone, std::uint8_t behaviour, std::optional<WildForm> form) {
	if (form && form->record == nullptr) {
		return fail(std::format("wild: species {} in form {} with no record", species, form->form));
	}
	auto enemy = battle::wildPokemon(next.field, species, level, world.battle);
	if (!enemy) {
		return std::unexpected(enemy.error());
	}
	if (form) {
		sim::form::setForm(*enemy, form->form, *form->record);
	}
	return engage(next, world, fighter, *enemy, zone, behaviour);
}

// Two wild Pokémon against the party's `fighter` and the first Pokémon of the trainer `partner`
// (battle-doubles.md, Two wild Pokémon beside a companion).
Result<void> engagePair(State &next, const World &world, std::size_t fighter, const std::array<battle::Battler, 2> &foes,
                        std::uint16_t partner, std::uint16_t zone, std::uint8_t behaviour) {
	if (partner >= world.battle.trainers.size()) {
		return fail(std::format("wild: no trainer {}", partner));
	}
	auto player = fighterOf(next.party[fighter], world);
	auto beside = battle::trainerParty(partner, world.battle);
	if (!player || !beside) {
		return std::unexpected(player ? beside.error() : player.error());
	}
	battle::BattleState d{.kind = battle::Kind::Wild, .count = battle::kDoubleCount};
	if (beside->empty() || beside->size() > d.partnerReserve.size() + 1) {
		return fail(std::format("wild: trainer {} has {} Pokémon", partner, beside->size()));
	}
	d.multi = true;
	d.battlers = {*player, foes[0], beside->front(), foes[1]};
	for (std::size_t i = 1; i < beside->size(); ++i) {
		d.partnerReserve[d.partnerReserves] = (*beside)[i];
		d.partnerReserveMember[d.partnerReserves++] = static_cast<std::uint8_t>(i);
	}
	for (std::size_t i = 0; i < next.party.size(); ++i) {
		d.playerReserves += battle::able(next.party[i]) && i != fighter;
	}
	d.partnerFlags = world.battle.trainers[partner].aiFlags;
	d.criticals = true;
	d.rng = battle::seeded(next.battleSeed.value_or(next.field.state));
	next.battleSeed.reset();
	d.playerId = next.trainerId;
	next.battlePlace = zone < world.zonePlaces.size() ? world.zonePlaces[zone] : 0;
	d.place = next.battlePlace;
	next.battleTerrain = terrainOf(world, behaviour, zone < world.zoneBackgrounds.size() ? world.zoneBackgrounds[zone] : 0xFF);
	d.terrain = next.battleTerrain.value_or(battle::kNoTerrain);
	battle::openBattle(d, world.battle);
	for (const battle::Battler &foe : foes) {
		markDex(next.dexSeen, foe.species);
	}
	next.doubles = d;
	next.doublesMembers = {static_cast<std::uint8_t>(fighter), static_cast<std::uint8_t>(fighter)};
	next.participants = static_cast<std::uint8_t>(1u << fighter);
	next.partner = partner;
	next.last.reset();
	next.metIn.reset();
	return {};
}

// arrive and scent: the tile's checks, then the draw `how` names, then the battle.
Result<bool> meet(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour, const When &when,
                  Draw how, std::optional<std::uint16_t> marshBalls) {
	if (state.battle || state.doubles) {
		return fail(how == Draw::Scent ? "wild: Sweet Scent during a battle" : "wild: the field stepped during a battle");
	}
	// The zone's record is asked before the tile (0x0203A0EC, the explainer's reading, likely): zones 573-583 have
	// none, so their void's water meets nothing.
	if (zone < world.zoneRecords.size() && world.zoneRecords[zone] == formats::Zone::noEncounters) {
		return false;
	}
	const std::uint8_t attributes = world.tiles[behaviour];
	if ((attributes & encounterBit) == 0) {
		return false;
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
	// Water draws from the record's surf table (encounters.md, On water), land from its grass slots.
	const formats::EncounterRecord &record = *world.records[id];
	Result<std::optional<WildEncounter>> met;
	const bool water = (attributes & waterBit) != 0;
	std::optional<std::size_t> roamer;
	constexpr std::uint8_t kDeepGrass = 3;
	const std::uint32_t general =
		generalCheck(world.meetingDays, when.month, when.day, when.bike || behaviour == kDeepGrass);
	const bool passed = how == Draw::Scent ? (water ? record.surf.rate : record.grassRate) != 0
						: water			   ? waterGate(next.field, next.steps, record.surf.rate, general)
										   : grassGate(next.field, next.steps, record.grassRate, general);
	if (passed && !marshBalls && when.partner == 0) {
		roamer = roamers::met(next.roamers, zone, next.field);
	}
	if (roamer) {
		const roamers::Roamer &r = next.roamers.each[*roamer];
		met = std::optional(WildEncounter{.species = r.species, .level = r.level});
	} else if (passed) {
		met = water ? waterScent(next.field, record.surf) : scentDraw(next.field, record, when.hour, when.swarm);
	}
	if (!met) {
		return std::unexpected(met.error());
	}
	if (how == Draw::Mud && !*met) {
		// The game builds a wild Pokémon all the same, and drops it (field-movement.md, Deep mud).
		auto dropped = scentDraw(next.field, *world.records[id], when.hour, when.swarm);
		if (!dropped) {
			return std::unexpected(dropped.error());
		}
		if (*dropped) {
			if (auto built = battle::wildPokemon(next.field, (*dropped)->species, (*dropped)->level, world.battle); !built) {
				return std::unexpected(built.error());
			}
		}
	}
	// A repel keeps off a wild Pokémon of a lower level than the lead, after its draws (field-menus.md, Repel).
	if (!*met || (how != Draw::Scent && state.repel != 0 && (*met)->level < state.party[*fighter].level)) {
		state = std::move(next);
		return false;
	}
	if (roamer) {
		auto enemy = roamers::pokemonOf(next.roamers.each[*roamer], world.battle);
		if (!enemy) {
			return std::unexpected(enemy.error());
		}
		if (auto r = engage(next, world, *fighter, *enemy, zone, behaviour); !r) {
			return std::unexpected(r.error());
		}
		next.battle->roamer = true;
	} else if (when.partner != 0 && !marshBalls) {
		// The first as ever, then a slot draw of its own and the second (encounters.md, Beside a companion).
		auto first = battle::wildPokemon(next.field, (*met)->species, (*met)->level, world.battle);
		if (!first) {
			return std::unexpected(first.error());
		}
		auto also = water ? waterScent(next.field, record.surf) : scentDraw(next.field, record, when.hour, when.swarm);
		if (!also || !*also) {
			return also ? fail(std::format("wild: encounter record {} gives no second Pokémon", id)) : std::unexpected(also.error());
		}
		auto second = battle::wildPokemon(next.field, (*also)->species, (*also)->level, world.battle);
		if (!second) {
			return std::unexpected(second.error());
		}
		if (auto r = engagePair(next, world, *fighter, {*first, *second}, when.partner, zone, behaviour); !r) {
			return std::unexpected(r.error());
		}
	} else if (auto r = startWild(next, world, *fighter, (*met)->species, (*met)->level, zone, behaviour); !r) {
		return std::unexpected(r.error());
	}
	if (!marshBalls) {
		next.metIn = zone;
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

Result<void> castRod(State &state, const World &world, std::uint16_t zone, fishing::Rod rod) {
	if (state.battle || state.doubles || state.cast) {
		return fail("wild: a rod used during a battle or another cast");
	}
	if (zone >= world.zoneRecords.size()) {
		return fail(std::format("wild: zone {} is past the zone table", zone));
	}
	const std::uint16_t id = world.zoneRecords[zone];
	State next = state;
	next.cast = fishing::Cast{.rod = rod, .hooked = {}};
	if (id != formats::Zone::noEncounters) {
		if (id >= world.records.size() || !world.records[id]) {
			return fail(std::format("wild: zone {}'s encounter record {} does not read", zone, id));
		}
		if (const auto fish = fishing::bite(next.field, *world.records[id], rod)) {
			auto built = battle::wildPokemon(next.field, fish->species, fish->level, world.battle);
			if (!built) {
				return std::unexpected(built.error());
			}
			next.cast->hooked = *built;
		}
	}
	state = std::move(next);
	return {};
}

Result<bool> endCast(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour) {
	if (!state.cast) {
		return fail("wild: no rod is out");
	}
	State next = state;
	const fishing::Cast cast = *std::exchange(next.cast, std::nullopt);
	const auto fighter = lead(next);
	const bool lands = cast.end == fishing::End::Landed && cast.hooked && fighter;
	if (lands) {
		if (auto r = engage(next, world, *fighter, *cast.hooked, zone, behaviour); !r) {
			return std::unexpected(r.error());
		}
		next.metIn = zone;
	}
	state = std::move(next);
	return lands;
}

bool repelStep(State &state) {
	if (state.repel == 0) {
		return false;
	}
	--state.repel;
	return state.repel == 0;
}

Result<bool> arrive(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour, const When &when) {
	return meet(state, world, zone, behaviour, when, Draw::Step);
}

Result<bool> struggle(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour, const When &when,
                      std::optional<std::uint16_t> marshBalls) {
	return meet(state, world, zone, behaviour, when, Draw::Mud, marshBalls);
}

Result<bool> scent(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour, const When &when) {
	return meet(state, world, zone, behaviour, when, Draw::Scent);
}

Result<bool> beginMarsh(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour,
                        const When &when, std::uint16_t balls) {
	return meet(state, world, zone, behaviour, when, Draw::Step, balls);
}

Result<void> beginScripted(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour,
                           std::uint16_t species, std::uint8_t level, std::optional<WildForm> form) {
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
		if (auto r = unmeasured(world.battle,
		                         std::format("wild: a scripted wild battle with a lead of ability {} is not played",
		    state.party[0].ability)); !r) {
			return r;
		}
	}
	State next = state;
	if (auto r = startWild(next, world, *fighter, species, level, zone, behaviour, form); !r) {
		return std::unexpected(r.error());
	}
	state = std::move(next);
	return {};
}

// Whether a trainer carries bag items (battle.md, The trainer's items): played in a single battle only; a multi
// battle's partner's are not looked at.
namespace {

// How many bag items a trainer has: the count that opens its later slots (battle.md, The trainer's items).
std::uint8_t itemCount(const std::array<std::uint16_t, 4> &items) {
	return static_cast<std::uint8_t>(std::ranges::count_if(items, [](std::uint16_t item) { return item != 0; }));
}

}  // namespace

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
	if (itemCount(trainer.items) != 0) {
		if (auto r = unmeasured(world.battle,
		    std::format("wild: trainer {}'s bag items in a double battle are not played", number)); !r) {
			return r;
		}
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
	d.rng = battle::seeded(next.battleSeed.value_or(next.field.state));
	next.battleSeed.reset();
	d.aiFlags = trainer.aiFlags;
	// trainer 368's double battle draws for critical hits (battle-doubles.md, Double battles)
	d.criticals = true;
	battle::openBattle(d, world.battle);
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

// A battle against two trainers, one battler each (battle-doubles.md): with a partner, command 672's multi battle, the
// player's first able member and the partner's first against them (Multi battles); without one, the player's first two
// able members (Two single trainers).
Result<void> beginTwoFoes(State &state, const World &world, const TrainerStart &start) {
	const bool multi = start.partner != 0;
	std::vector<std::uint8_t> members;
	for (std::size_t i = 0; i < state.party.size() && members.size() < (multi ? 1u : 2u); ++i) {
		if (battle::able(state.party[i])) {
			members.push_back(static_cast<std::uint8_t>(i));
		}
	}
	if (members.size() < (multi ? 1u : 2u)) {
		return fail(multi ? "wild: a multi battle with nobody able to fight"
		                  : "wild: two trainers against fewer than two able to fight are not played");
	}
	const std::array<std::uint16_t, 3> numbers{start.enemy1, start.partner, start.enemy2};
	std::array<std::vector<battle::Battler>, 3> parties{};
	for (std::size_t k = 0; k < numbers.size(); ++k) {
		if (k == 1 && !multi) {
			continue;
		}
		if (numbers[k] == 0 || numbers[k] >= world.battle.trainers.size()) {
			return fail(std::format("wild: no trainer {}", numbers[k]));
		}
		auto party = battle::trainerParty(numbers[k], world.battle);
		if (!party) {
			return std::unexpected(party.error());
		}
		if (party->empty() || party->size() > partyLimit) {
			return fail(std::format("wild: trainer {} has {} Pokémon", numbers[k], party->size()));
		}
		parties[k] = std::move(*party);
	}
	battle::BattleState d{.kind = battle::Kind::Trainer, .count = 4};
	d.multi = multi;
	d.twoTrainers = !multi;
	d.battlers[1] = parties[0].front();
	d.battlers[3] = parties[2].front();
	if (multi) {
		d.battlers[2] = parties[1].front();
	}
	for (std::size_t k = 0; k < members.size(); ++k) {
		auto mine = fighterOf(state.party[members[k]], world);
		if (!mine) {
			return std::unexpected(mine.error());
		}
		d.battlers[2 * k] = *mine;
	}
	for (std::size_t i = 0; i < state.party.size(); ++i) {
		d.playerReserves += battle::able(state.party[i]) && !std::ranges::contains(members, i);
	}
	// Each trainer's members after the first come in as its battler falls (battle-doubles.md, Multi battles: a foe's
	// replacement; the partner's replacement).
	const auto keep = [](const std::vector<battle::Battler> &party, std::uint8_t &count, auto &reserve, auto &places) {
		for (std::size_t i = 1; i < party.size(); ++i) {
			reserve[count] = party[i];
			places[count++] = static_cast<std::uint8_t>(i);
		}
	};
	keep(parties[0], d.reserves, d.reserve, d.reserveMember);
	keep(parties[1], d.partnerReserves, d.partnerReserve, d.partnerReserveMember);
	keep(parties[2], d.secondReserves, d.secondReserve, d.secondReserveMember);
	if (!multi) {  // beside a partner the foes have no bags (battle-doubles.md, The foes' bag items)
		d.trainerItems = world.battle.trainers[start.enemy1].items;
		d.trainerItemCount = itemCount(d.trainerItems);
		d.secondItems = world.battle.trainers[start.enemy2].items;
		d.secondItemCount = itemCount(d.secondItems);
	}
	d.aiFlags = world.battle.trainers[start.enemy1].aiFlags;
	d.partnerFlags = multi ? world.battle.trainers[start.partner].aiFlags : 0;
	d.secondFlags = world.battle.trainers[start.enemy2].aiFlags;
	d.criticals = true;  // as in trainer 368's double battle (battle-doubles.md, Double battles)
	State next = state;
	d.rng = battle::seeded(next.battleSeed.value_or(next.field.state));
	next.battleSeed.reset();
	battle::openBattle(d, world.battle);
	d.playerId = next.trainerId;
	markDex(next.dexSeen, d.battlers[1].species);
	markDex(next.dexSeen, d.battlers[3].species);
	next.doubles = d;
	next.doublesMembers = {members.front(), members.back()};
	next.participants = static_cast<std::uint8_t>(1u << members.front() | 1u << members.back());
	next.trainer = start.enemy1;
	next.secondTrainer = start.enemy2;
	next.partner = start.partner;
	next.enemyMember = 0;
	next.last.reset();
	state = std::move(next);
	return {};
}

// The battle's start against a leader's class raises the friendship of each member but an egg (battle.md,
// Friendship).
void raiseForLeaders(std::vector<battle::Battler> &party, const World &world, const TrainerStart &start,
                     std::uint8_t place) {
	const bool leader = std::ranges::any_of(std::array{start.enemy1, start.enemy2}, [&](std::uint16_t t) {
		return t != 0 && t < world.battle.trainers.size() &&
		       std::ranges::contains(battle::kLeaderClasses, world.battle.trainers[t].trainerClass);
	});
	for (battle::Battler &member : party) {
		if (leader && !member.egg) {
			member.friendship = battle::raised(member, battle::kLeaderFriendship, place);
		}
	}
}

Result<void> beginTrainerBattle(State &state, const World &world, const TrainerStart &start) {
	if (state.battle || state.doubles) {
		return fail("wild: a battle is already on");
	}
	// A partner with one enemy (229 under the companion) is a single battle (battle-doubles.md, Multi battles), and a
	// double trainer named twice (229 T T) its own double battle.
	const auto &trainers = world.battle.trainers;
	const bool twice = start.partner == 0 && start.enemy1 == start.enemy2 && start.enemy1 < trainers.size() &&
	                   trainers[start.enemy1].battleKind == 2;
	if (start.enemy2 != 0 && !twice) {
		if (start.enemy1 == start.enemy2) {
			return fail(std::format("wild: single trainer {} named twice is not played", start.enemy1));
		}
		return beginTwoFoes(state, world, start);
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
	next.battle = battle::begin(battle::Kind::Trainer, *player, party->front(), seed, false, world.battle);
	markDex(next.dexSeen, party->front().species);
	next.battle->aiFlags = trainer.aiFlags;
	next.battle->trainerItems = trainer.items;
	next.battle->trainerItemCount = itemCount(trainer.items);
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

Result<void> beginFacility(State &state, const World &world, const FacilityStart &start) {
	if (state.battle || state.doubles) {
		return fail("wild: a battle is already on");
	}
	if (start.foes.empty() || start.foes.size() > partyLimit || start.party.size() > partyLimit) {
		return fail(std::format("wild: a Frontier battle of {} against {}", start.party.size(), start.foes.size()));
	}
	State next = state;
	next.foughtParty.clear();
	next.foughtFoeItems = {};
	std::ranges::transform(start.foes, next.foughtFoeItems.begin(), &battle::Battler::item);
	next.foughtTurns = 0;
	next.keptParty = std::move(next.party);
	next.party = start.party;
	const auto fighter = lead(next);
	if (!fighter) {
		return fail("wild: a Frontier battle with no copy able to fight");
	}
	auto player = fighterOf(next.party[*fighter], world);
	if (!player) {
		return std::unexpected(player.error());
	}
	const std::uint32_t seed = next.battleSeed.value_or(next.field.state);
	next.battleSeed.reset();
	next.battle = battle::begin(battle::Kind::Trainer, *player, start.foes.front(), seed, false, world.battle);
	next.battle->aiFlags = start.aiFlags;
	next.battle->trainerItems = {};
	setReserves(*next.battle, start.foes);
	next.battle->weather = start.weather;
	next.battle->weatherLeft = start.weather == battle::Weather::None ? 0 : battle::kWeatherEndless;
	next.fighting = *fighter;
	next.participants = static_cast<std::uint8_t>(1u << *fighter);
	next.trainer = kFacilityTrainer;
	next.enemyMember = 0;
	next.shift = false;
	next.switchOffered = false;
	next.last.reset();
	state = std::move(next);
	return {};
}

Result<void> beginTrainer(State &state, const World &world, const TrainerStart &start) {
	State next = state;
	const std::uint8_t place = start.zone && *start.zone < world.zonePlaces.size() ? world.zonePlaces[*start.zone] : 0;
	raiseForLeaders(next.party, world, start, place);  // before the battlers are built from the party
	if (auto begun = beginTrainerBattle(next, world, start); !begun) {
		return begun;
	}
	next.battlePlace = place;
	if (next.battle) {
		next.battle->place = place;
	}
	if (next.doubles) {
		next.doubles->place = place;
	}
	state = std::move(next);
	return {};
}

}  // namespace pt::sim::wild
