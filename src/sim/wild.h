#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "formats/encounters.h"
#include "formats/item.h"
#include "formats/roamer_ways.h"
#include "formats/save.h"
#include "formats/species.h"
#include "rom/rom.h"
#include "sim/bag.h"
#include "sim/battle.h"
#include "sim/boxes.h"
#include "sim/encounter.h"
#include "sim/evolution_state.h"
#include "sim/rng.h"
#include "sim/radar.h"
#include "sim/roamers.h"
#include "sim/traded.h"
#include "sim/fishing.h"

// Meeting wild Pokémon on the field and the battle that follows, up to the return to the field (docs/re/encounters.md,
// "Encounter tiles"; docs/re/battle.md). The field's own step is sim::Field's; this is what happens after it lands on a
// tile, and while a battle is on, the field does not step.
namespace pt::sim::wild {

using rom::Error;
using rom::Result;

// The field's tile attribute table: one byte per tile behaviour (the low byte of a permission word, maps.md). Bit 1
// marks a tile that meets wild Pokémon, bit 0 water (encounters.md, "Encounter tiles").
inline constexpr rom::CodeTable kTileAttributes{std::nullopt, 0xED8C4};
inline constexpr std::uint8_t encounterBit = 2, waterBit = 1;

// Where a player who loses wakes (battle.md, Losing): a respawn id 1-20 names entry id - 1. The same table as Fly's
// towns, sim::kTowns.
inline constexpr rom::CodeTable kRespawns{std::nullopt, 0xE97B4};
inline constexpr std::size_t respawnCount = 20;
struct Respawn {
	std::uint16_t zone = 0, x = 0, z = 0;                       // inside, where the player wakes
	std::uint16_t outsideZone = 0, outsideX = 0, outsideZ = 0;  // the town's tile outside it
	bool allowed = false;  // entering `zone` makes this the place to wake
	bool operator==(const Respawn &) const = default;
};
// The id of home, where a new game wakes; its script is not the Pokémon Center's.
inline constexpr std::uint16_t homeRespawn = 1;

// What the ROM says about wild encounters and battles, read once.
struct World {
	std::array<std::uint8_t, 256> tiles{};
	std::vector<std::uint16_t> zoneRecords;  // by zone: a member of pl_enc_data.narc, or Zone::noEncounters
	std::vector<std::optional<formats::EncounterRecord>> records;  // by member; none if the member does not read
	formats::MeetingDays meetingDays;  // the days that change how often wild Pokémon are met
	formats::RoamerWays roamerWays;    // where the roaming Pokémon go
	battle::Data battle;
	std::vector<Respawn> respawns;  // by id - 1
	std::vector<std::uint8_t> itemPockets;  // by item: its bag pocket (sim::bag)
	std::vector<formats::item::Item> items;  // by item: its record (items.md), price and party-use bytes among them
	std::vector<std::uint8_t> zonePlaces;  // by zone: the place a catch there was met (the header's +0x12, saves.md)
	[[nodiscard]] std::uint8_t placeOf(std::uint16_t zone) const { return zone < zonePlaces.size() ? zonePlaces[zone] : 0; }
	std::vector<std::uint8_t> zoneBackgrounds;  // by zone: the battle background (the header's +0x16, bits 7-11)
	std::array<std::uint8_t, 23> backgroundTerrains{};  // by background: a catch's terrain where the tile has none
	std::array<std::uint16_t, formats::item::machineCount> machineMoves{};  // by item - formats::item::firstMachine
};
// What the clock and the player's way of moving add to a step's encounter check: the hour as sim::grassStep, the date
// and the bike as sim::generalCheck, and whether today's swarm is in the zone (encounters.md, Swarms).
struct When {
	std::uint8_t hour = 12, month = 1, day = 1;
	bool bike = false, swarm = false;
	// The trainer who walks along, or 0: two wild Pokémon come and no roamer is met (encounters.md, Beside a companion).
	std::uint16_t partner = 0;
};
[[nodiscard]] Result<World> readWorld(const rom::Image &image);

// The terrain a catch on a tile of `behaviour` in a zone of `background` is met on (saves.md, A caught Pokémon's
// entry): a few behaviours have their own, the rest the background's. None for a background past the table.
[[nodiscard]] std::optional<std::uint8_t> terrainOf(const World &world, std::uint8_t behaviour, std::uint8_t background);

enum class Outcome : std::uint8_t { Won = 1, Lost = 2, Ran = 4, Caught = 8 };

// Where and how a Pokémon was caught, for its saved entry (saves.md, A caught Pokémon's entry).
struct Catch {
	std::uint32_t personality = 0;
	std::uint16_t ball = 0;
	std::uint8_t place = 0;  // the zone's (World::zonePlaces)
	std::optional<std::uint8_t> terrain;  // none where it is not known (terrainOf)
	std::uint8_t level = 0;
	// an egg's: 2000 and 151's place (script-commands/100-199.md, Command 151)
	std::optional<std::uint16_t> eggPlace{};
	bool operator==(const Catch &) const = default;
};

// The Pokédex's bits, 64 bytes: species n at bit (n - 1) % 8 of byte (n - 1) / 8 (saves.md).
using DexBits = std::array<std::uint8_t, 0x40>;

// The play time (saves.md, Play time): it counts the DS's cycles, 560,190 a frame, and a second is 33,513,984 of
// them, so a second is about 59.83 frames; it stops at 999:59:59.
struct PlayTime {
	std::uint16_t hours = 0;
	std::uint8_t minutes = 0, seconds = 0;
	std::uint32_t cycles = 0;  // past the last whole second
	bool operator==(const PlayTime &) const = default;
};
inline constexpr std::uint32_t cyclesPerFrame = 560190, cyclesPerSecond = 33513984;
// `frames` more of play.
void advance(PlayTime &time, std::uint32_t frames);

// A move a member's level brings while it knows four (battle.md, A fifth move): the player says which it takes the place
// of (learn). `place` is where the member's learnset stands.
struct Learning {
	std::uint8_t member = 0;
	battle::LearnPlace place;
	bool operator==(const Learning &) const = default;
};

// Everything of this part of the game that the simulation reads, saved with the rest of the state.
struct State {
	// The field's generator (rng.md, G1). Only the encounter's draws and the wild Pokémon's are made: the other draws
	// the game makes while walking are not known (O39), so it goes out of step with the game's after the first step.
	Lcg field{};
	std::uint8_t steps = 0;  // the game's step counter, see sim::grassStep
	// A repel's steps left, 0 for none: save block 0x19's byte + 0x14F (field-menus.md, Repel).
	std::uint8_t repel = 0;
	roamers::Roamers roamers{};
	radar::Radar radar{};
	bool onPatch = false;  // the battle that is on began on a patch of the Poké Radar
	// The zone of the battle that is on, if the field met it (a step, Sweet Scent, a rod or deep mud, but not in the Great
	// Marsh): its end can move the roamers.
	std::optional<std::uint16_t> metIn;
	std::uint16_t friendshipSteps = 0;  // the steps since the last friendship by walking (sim::eggs::befriend)
	std::vector<battle::Battler> party;  // the player's, in order; battle fields that do not apply are as the save left them
	std::optional<battle::BattleState> battle;
	// A trainer's double battle, instead of `battle` (battle-doubles.md, Double battles), with the party
	// members out as battlers 0 and 2.
	std::optional<battle::BattleState> doubles;
	std::array<std::uint8_t, 2> doublesMembers{};
	std::uint8_t fighting = 0;  // the party member out in the battle
	// The seed the next battle starts from, when a test pins it. The game's seed is not known (O43); unpinned, the
	// field generator's state at the start is used.
	std::optional<std::uint32_t> battleSeed;
	std::optional<Outcome> last;  // how the last battle ended
	std::uint16_t trainer = 0;    // the enemy trainer of the battle that is on, 0 in a wild battle
	std::uint16_t secondTrainer = 0;  // the second of two enemy trainers (battler 3), else 0
	std::uint16_t partner = 0;        // a multi battle's partner trainer (battler 2), else 0
	std::uint8_t enemyMember = 0;  // the trainer's party member out (battle::trainerParty order)
	std::uint32_t trainerId = 0;  // the player's (saves.md), against which a Pokémon is the player's own or traded
	std::uint8_t participants = 0;  // bit m: party member m has been out against the foe (battle.md, Switching)
	std::uint32_t money = 0;
	std::uint8_t badges = 0;                  // a bit per badge (saves.md)
	std::uint16_t respawn = homeRespawn;      // where a loss wakes the player (battle.md, Losing)
	bag::Bag bag{};
	boxes::Boxes boxes{};  // the PC's (docs/design/boxes.md)
	std::vector<Catch> caught;                   // every catch since the start, in the party or a box
	// Every Pokémon received in an in-game trade, in the party or a box: what its saved entry keeps beyond the battler,
	// found by personality (trade.md, The swap).
	std::vector<trade::Traded> traded;
	DexBits dexCaught{}, dexSeen{};
	// The battle's place and terrain (Catch), set when a wild battle starts; the place also as a trainer battle starts.
	PlayTime playTime{};  // the play's caller advances it each frame (advance)
	std::uint8_t battlePlace = 0;
	std::optional<std::uint8_t> battleTerrain;
	// The battle style SHIFT (options.md): after a trainer sends in its next Pokémon, the player is asked whether to
	// switch (battle.md, Battle style), and `switchOffered` waits for answer. Set by beginTrainer.
	bool shift = false;
	bool switchOffered = false;
	// While a Battle Frontier facility's battle is on (beginFacility): the player's own party, set aside while its
	// copies fight in `party`.
	std::optional<std::vector<battle::Battler>> keptParty;
	// The copies as such a battle left them, until who began it takes them (frontier-castle.md, The battle).
	std::vector<battle::Battler> foughtParty;
	std::array<std::uint16_t, 6> foughtFoeItems{};  // the foe's members' held items, by place, as each left the battle
	std::uint32_t foughtTurns = 0;
	// The members that gained a level in the battle and are not yet checked for evolution, a bit each; the one that
	// evolves; and the evolutions made since the start (evolution.md, sim/evolution.h). A lost battle clears the first.
	std::uint8_t levelled = 0;
	std::optional<evolution::Evolving> evolving;
	std::vector<evolution::Evolved> evolved;
	// The members with a move that waits for the player's answer (learn), in the order they gained; until none does, the
	// battle takes no choice, and one that has ended keeps the field and evolution waiting. A lost battle clears them.
	std::vector<Learning> learning;
	// The rod in the water (fishing.h): the field waits while it is out.
	std::optional<fishing::Cast> cast;
	bool operator==(const State &) const = default;
};

// A step that ended on a tile, before `arrive`: a repel's count loses one. Returns whether that ended it; that step
// then meets nothing and the caller starts `repelEndScript` (field-menus.md, Repel).
inline constexpr std::uint16_t repelEndScript = 2032;
[[nodiscard]] bool repelStep(State &state);

// After the field's step: the player arrived on a tile of `zone` with `behaviour`. On a tile that meets wild Pokémon
// with a party member able to fight, the encounter rule draws (sim::grassStep on land, sim::waterStep on water); if it
// starts a battle, the wild Pokémon is built and the battle begins; while a repel works, not when the wild level is
// below the lead's. Returns whether a battle began. On an error the state is unchanged.
[[nodiscard]] Result<bool> arrive(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour,
                                  const When &when);

// Where the Poké Radar is used or a step ended, and which tiles round it are grass at the player's height.
struct RadarPlace {
	std::int32_t x = 0, z = 0;
	radar::IsGrass isGrass;
};
inline constexpr std::uint16_t kPokeRadar = 431;  // the item
enum class RadarUse : std::uint8_t { NotCharged, NoPatch, Placed };
// USE on the Poké Radar on grass (encounters.md, The Poké Radar): a full charge is spent, and its patches placed.
RadarUse useRadar(State &state, const RadarPlace &place);

// A step onto a patch of the Radar: the battle it always begins, and the patches after it placed. False on no patch.
[[nodiscard]] Result<bool> patchStep(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour,
									 const When &when, const RadarPlace &place);

// A press that turns the player while deep mud holds them (sim::FieldState::mud; field-movement.md, Deep mud): as arrive,
// but when nothing is met a wild Pokémon is still drawn and dropped. With `marshBalls` a battle is beginMarsh's.
[[nodiscard]] Result<bool> struggle(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour,
                                    const When &when, std::optional<std::uint16_t> marshBalls);

// A rod used in `zone` (field-movement.md, Fishing): the draws of the bite, the wild Pokémon built at once if one bites,
// and `cast` set. Refused: a battle or another cast on, a zone past the table or a record that does not read.
[[nodiscard]] Result<void> castRod(State &state, const World &world, std::uint16_t zone, fishing::Rod rod);
// The cast is over: `cast` cleared, and with a Pokémon landed its battle begins against the first member able to fight,
// on the water tile of `behaviour`. The step counter stays. Returns whether a battle began.
[[nodiscard]] Result<bool> endCast(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour);

// Sweet Scent's end (sim::FieldState::scented) with the player on a tile of `zone` with `behaviour`: as arrive, but
// the draw is sim::scentDraw (sim::waterScent on water), with no gate or rate check. Returns false where arrive meets
// nothing (no encounter tile, nobody able to fight, no record or a rate of 0); the caller then starts
// sim::scentNothingScript.
[[nodiscard]] Result<bool> scent(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour,
                                 const When &when);

// A step in the Great Marsh (flag 0x967 set; battle.md, The Great Marsh's battle): as arrive, but a battle
// that begins is the Marsh's, with `balls` from the visit (ScriptState::marsh.balls). After the battle's
// start its wild Pokémon makes its first flee test. Its menu is choose's Ball, Bait, Mud and Run; each turn's
// Turn::marsh gives the balls left, to go back to the visit. It ends Caught or Ran: Ran also when the wild
// Pokémon flees or the last ball misses, which Turn::marsh's `fled` and `ballsOut` tell apart. Refused: a
// lead and wild Pokémon of equal speed (the start's sorts there are not measured), and what arrive refuses.
[[nodiscard]] Result<bool> beginMarsh(State &state, const World &world, std::uint16_t zone,
                                      std::uint8_t behaviour, const When &when, std::uint16_t balls);

// Command 701's wild battle (battle.md, A scripted wild battle): `species` at `level`, built from the field generator
// as an encounter's wild Pokémon is (its 16 draws for seed 0x12345678 confirmed), against the party's first member
// able to fight, in `zone` on a tile of `behaviour`. The step counter is kept. Refused: a battle already on, nobody
// able to fight, party slot 0 with Synchronize, Cute Charm or Compound Eyes (they change the draws), a species or
// level the data does not have. On an error the state is unchanged.
// With `form`, the wild Pokémon then takes that form (sim::form::setForm, saves.md, Forms), as 793 gives
// Giratina its Origin form (battle.md, A scripted wild battle): its stats, types and ability from `record`
// (sim::form::recordOf), its draws, moves and full HP as before. Refused: a form with no record.
struct WildForm {
	std::uint8_t form = 0;
	const formats::SpeciesRecord *record = nullptr;
};
[[nodiscard]] Result<void> beginScripted(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour,
                                         std::uint16_t species, std::uint8_t level,
                                         std::optional<WildForm> form = std::nullopt);

// State::trainer for a Battle Frontier foe, whose team the facility builds: no trainer record stands behind it.
inline constexpr std::uint16_t kFacilityTrainer = 0xFFFF;
// A Battle Frontier facility's battle (frontier-scripts.md, The Frontier's battles): the copies of the party the
// facility made, in their order, and the foe trainer's team as it built it.
struct FacilityStart {
	std::vector<battle::Battler> party, foes;
	std::uint32_t aiFlags = 0;  // the trainer's AI flags (battle::BattleState::aiFlags)
	battle::Weather weather = battle::Weather::None;  // from the start, and it does not end by itself
};
// Begins it: the player's party is set aside (State::keptParty) and the copies fight in its place, the first able as
// the fighter, against the foes in order with the trainer's next Pokémon picked as a story trainer's. The foe
// trainer has no items; nothing is marked in the Pokédex; SHIFT's question is never asked. Refused: no copy able to
// fight, no foe or more than six, a battle already on. On an error the state is unchanged.
[[nodiscard]] Result<void> beginFacility(State &state, const World &world, const FacilityStart &start);

// A trainer battle a script asks for: trainer numbers, 0 for none (script::BattleRequest).
struct TrainerStart {
	std::uint16_t enemy1 = 0, partner = 0, enemy2 = 0;
	bool shift = false;  // the player's battle style is SHIFT (State::shift)
	// The zone the battle is in, for its place (World::zonePlaces); none for no place.
	std::optional<std::uint16_t> zone{};
};

// Begins a single battle against `enemy1`'s first Pokémon (battle::trainerParty), with the party's first
// member able to fight, the trainer's AI flags, and the critical-hit draw off, as in the first trainer battle
// (O38). A trainer whose record asks for a double battle (battle kind 2) gets one instead (`doubles`): its
// first two Pokémon against the party's first two able to fight, the others able to fight its reserves, the
// critical-hit draw on, as in trainer 368's (battle-doubles.md, Double battles); the draws as a double battle
// starts are not known, and its first turn draws from the seed. With a partner and a second enemy (command
// 672) it is a multi battle (battle-doubles.md, Multi battles): the party's first member able to fight as
// battler 0, the partner's first Pokémon as battler 2 and each enemy's first as battlers 1 and 3, each with
// its own trainer's AI flags; the others able to fight in the party are battler 0's reserves, and the doubles
// members are both the player's one out. A partner without a second enemy (229 under the companion)
// gives a single battle, as the game's. A second enemy without a partner gives a double battle against both, each
// foe from its own trainer's party (battle-doubles.md, Two single trainers); a double trainer named twice is its own
// double battle. Refused: a single trainer named twice, a
// multi battle's trainer with more than six (each one's members come in as its battler falls: battle-doubles.md,
// Multi battles: a foe's replacement; the partner's replacement), a double battle's
// trainer with other than two Pokémon (its replacements are not played) or a party with fewer than two able
// to fight, nobody able to fight, a battle already on, and what trainerParty refuses. On an error the state
// is unchanged.
[[nodiscard]] Result<void> beginTrainer(State &state, const World &world, const TrainerStart &start);

// The player's choice in a battle's menu.
struct Choice {
	// Ball, Bait and Mud: the Great Marsh's menu (beginMarsh).
	enum class Kind : std::uint8_t { Move, Run, Switch, Item, Ball, Bait, Mud };
	Kind kind = Kind::Move;
	std::uint8_t slot = 0;                    // the move's, for Move and for an Item that gives one move PP
	std::uint8_t member = 0;                  // the party member to send in, for Switch; the one it is used on, for Item
	std::uint16_t item = 0;                   // the bag's item used, for Item
	std::optional<std::uint8_t> enemySlot{};  // a test's force, as battle::TurnInput
	std::optional<std::uint8_t> passTo{};     // with Baton Pass, the party member that comes in
	std::uint8_t hour = 12;                   // the clock's, for a ball
};

// One turn of the battle, or a switch (battle.md, Switching): the fighter's HP and PP go back to its party entry and
// the member comes in. When the player's fighter faints and another can fight, the battle waits (`waiting`) until a
// Switch sends one in. When the foe faints, the player loses or runs away, the battle ends, the fighter's HP and PP go
// back, and `last` says how; a loss costs money (battle::moneyLost, in Turn::moneyLost); a win gives each member that
// took part and stands its share of experience (battle::gain), in Turn::gains, the fighter's also in Turn::gain; a
// beaten trainer pays its prize (battle::prize, in Turn::prize; money stops at 999,999). When a trainer's Pokémon
// faints and the trainer has more, the gains are given, the fighter's battler takes them, and the next member comes in,
// picked by battle::nextMember (battle.md, The trainer's next Pokémon). An Item takes one from the bag and plays it
// (usable says which): a ball with its draws from the field's generator, or HP for `member` (the fighter's in the
// battle, another's in the party) and a turn as battle::step plays an item; a ball that catches ends the battle with
// Caught, and the wild Pokémon joins the party (catch), its gains none. In a Frontier facility's battle (beginFacility)
// no experience is given and no money paid or lost; Run forfeits, ending it at once as Lost; both sides' last Pokémon
// fainting together is Lost; at the end the party set aside comes back as it was. Refused: anything but a Switch while
// waiting, an Item in a Frontier facility's battle, a question waiting (State::switchOffered, State::learning), and whatever
// battle::step refuses. On an error the state is unchanged. Under SHIFT, when the trainer sends in its next Pokémon and
// another party member can fight, the battle asks whether to switch (State::switchOffered).
[[nodiscard]] Result<battle::Turn> choose(State &state, const World &world, const Choice &choice);

// Answers SHIFT's question after a trainer's send-in (battle.md, Battle style): `member` comes in for the fighter, with
// no turn and no draw (battle::shiftIn), the fighter's HP, PP and status going back to its party entry; none keeps
// the fighter in. Refused: no question waiting, and a member that is out, has fainted or does not exist. On an error
// the state is unchanged.
[[nodiscard]] Result<void> answer(State &state, const World &world, std::optional<std::uint8_t> member);

// The move State::learning's first asks about; none when nothing is asked.
[[nodiscard]] std::optional<std::uint16_t> moveWaiting(const State &state, const battle::Data &data);
// Answers it: the move takes `slot` of the member, at full PP, in the party and in the battle that is on; with none it
// is given up. The member's next move that finds four known then waits, or the next member's. A slot under Mimic keeps
// the copied move in the battle. Refused: no move waits, a slot past the fourth. On an error the state is unchanged.
[[nodiscard]] Result<void> learn(State &state, const battle::Data &data, std::optional<std::uint8_t> slot);

// A turn of the double battle that is on (battle::step): the moves of battlers 0 and 2, in that order, a
// fainted one's ignored. Each battler's experience is given as a foe falls. When it ends, the members out take back
// their HP, PP, level, stats, moves, experience and effort values; a win pays the trainer's prize and a loss costs
// money, as in a single battle, in `last`. A choice may also be a switch, a bag item, or against wild
// Pokémon a run or a ball at the last of them; `hour` is for the ball. Refused: a standing member's choice that battle::aimed refuses (a fainted foe, the ally, a move
// not played). On an error the state is unchanged.
[[nodiscard]] Result<battle::Turn> chooseDouble(State &state, const World &world,
                                                         const std::array<battle::Choice, 2> &choices,
                                                         std::uint8_t hour = 12);
// After a turn that left a player battler fainted with members able to come in (BattleState::replacing), `member`
// comes in for it (battle::replace); the fainted member takes back its HP, PP, level, stats, moves,
// experience and effort values. chooseDouble refuses until then. Refused: no battler waiting, a member that is out,
// has fainted or does not exist. On an error the state is unchanged.
[[nodiscard]] Result<void> replaceDouble(State &state, const World &world, std::uint8_t member);
// The HP an item chosen in a double battle would give a battler that is out: which, and how much; none for any other item.
struct Given {
	std::uint8_t battler = 0;
	std::uint16_t hp = 0;
};
[[nodiscard]] std::optional<Given> given(const State &state, const World &world, const battle::Choice::Use &use);
// Whether the player can use `item` in the battle that is on, as choose would take it, with one in the bag: a ball
// in a wild battle, or medicine (battle_medicine::played) used on party member `member`. Without `member`, medicine is
// checked as far as it can be.
// Refused with the reason: no battle, the battle waiting for a Switch, an item the bag does not hold, a ball in a
// trainer battle or with no room for a catch (catchInto), other items (O44), and a member it would not help.
[[nodiscard]] Result<void> usable(const State &state, const World &world, std::uint16_t item,
                                  std::optional<std::uint8_t> member = {});
// The player's fighter fainted and the foe stands: the battle waits for a Switch.
[[nodiscard]] bool waiting(const State &state);

// The caught `foe` as the player's: the trainer id, the total experience of its level, stages neutral, no nickname.
// It joins the party, or with six there, goes to the first empty box slot from the current box on, wrapping after
// the last, and that slot's box becomes the current box (saves.md, Boxes). Refused: a full party and every slot
// filled, a species or growth rate the data does not have.
// `ball` and the battle's place and terrain go into State::caught, and the species' caught and seen bits are set.
[[nodiscard]] Result<void> catchInto(State &state, const World &world, const battle::Battler &foe, std::uint16_t ball);

// Command 150's Pokémon (script-commands/100-199.md, Command 150), given in `zone`: built by
// battle::givenPokemon, with the trainer id, the held item and the total experience of its level, met in the
// zone's place with a Poké Ball and terrain 24. With six in the party it is built (the four draws are made)
// and dropped: false, and nothing else changes. Otherwise it joins the party, State::caught records it and
// the species' caught and seen bits are set: true. Refused: a zone past the World's, a species or growth rate
// the data does not have.
[[nodiscard]] Result<bool> receive(State &state, const World &world, std::uint16_t zone, std::uint16_t species,
                                   std::uint8_t level, std::uint16_t item);

inline constexpr std::uint8_t kEggLevel = 1;

// Command 151's egg (script-commands/100-199.md, Command 151) from `place` (2000 and the operand): with six
// in the party nothing is built or drawn and false. Otherwise built by battle::givenPokemon at level 1 (the
// four draws), with the trainer id, its level's experience and its species' egg cycles as friendship, marked
// an egg; it joins the party and State::caught records it with a Poké Ball, met at place 0 on terrain 0 at
// level 0: true. The Pokédex is not marked. Refused: a species or growth rate the data does not have.
[[nodiscard]] Result<bool> receiveEgg(State &state, const World &world, std::uint16_t species, std::uint16_t place);

// Where a loss wakes the player: the respawn entry of `state.respawn`. Refused: an id outside 1-20.
[[nodiscard]] Result<Respawn> respawnOf(const State &state, const World &world);
// The player entered `zone`: if it is a respawn entry's inside zone that allows it, that entry becomes the place to
// wake (battle.md, Losing).
void entered(State &state, const World &world, std::uint16_t zone);

// Versioned and checksummed; refused whole if damaged or of another version.
[[nodiscard]] std::vector<std::uint8_t> save(const State &state);
[[nodiscard]] Result<State> load(std::span<const std::uint8_t> bytes);

}  // namespace pt::sim::wild
