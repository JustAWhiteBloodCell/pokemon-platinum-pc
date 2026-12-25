#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "formats/frontier_script.h"
#include "formats/frontier_sets.h"
#include "formats/gamescript.h"
#include "rom/bytes.h"
#include "rom/rom.h"
#include "script/command_ids.h"
#include "script/contest.h"
#include "script/score.h"
#include "script/state.h"

// Runs the game's scripts over a ScriptState (docs/design/script-runner.md). Commands come from the script files'
// bytes; what each does comes from a table of meanings. A command with no meaning stops its script with an error that
// names it.
namespace pt::frontier {
struct ArcadeTables;  // frontier/arcade_board.h
}

namespace pt::script {

// The bytes of member `file` of scr_seq.narc. They must not change while scripts run.
using Files = std::function<rom::Result<rom::Bytes>(std::uint16_t file)>;

// The movement code of the person present with local id `id`, or none if no one is (command 685).
using MovementOf = std::function<std::optional<std::uint16_t>(std::uint16_t id)>;
// The event flag of the person present with local id `id`, or none if no one is (command 101).
using FlagOf = std::function<std::optional<std::uint16_t>(std::uint16_t id)>;
// The model of a door prop near tile (x, z), as 360 searches (script-commands/300-399.md, Commands 360-364), none if
// there is none.
using DoorAt = std::function<std::optional<std::uint16_t>(std::uint16_t x, std::uint16_t z)>;
// A prop the field found for a command: its model and its tile.
struct PropAt {
	std::uint16_t model = 0;
	std::uint16_t x = 0, z = 0;
};
// The first PC prop in the blocks around the player, as 587 looks for it (script-commands/500-599.md, Commands
// 587-589).
using PcProp = std::function<std::optional<PropAt>()>;
// A zone of the Distortion World's shared space: its grid's (0, 0) there, x and z (distortion-world.md, Coordinates).
struct Origin {
	std::uint16_t x = 0, z = 0;
};
using OriginOf = std::function<std::optional<Origin>(std::uint16_t zone)>;
// The entry of the trainers' message bank holding trainer `trainer`'s line of kind `kind`, none if they have no such
// line (command 230; trtblofs.narc and trtbl.narc).
using TrainerText = std::function<std::optional<std::uint16_t>(std::uint16_t trainer, std::uint16_t kind)>;
// The battle kind word (+0x10) of trainer `index` of the trainer archive, none past its end (command 233).
using TrainerKind = std::function<std::optional<std::uint32_t>(std::uint16_t index)>;
// The length of sequence `sequence` of a Battle Frontier graphics set's animations (frontier-scripts.md, Scene
// commands), in ticks of 2 frames; whether it loops. None for a set or sequence the ROM does not have.
struct SceneAnimation {
	std::uint32_t ticks = 0;
	bool loops = false;
};
using SceneAnimationOf = std::function<std::optional<SceneAnimation>(std::uint16_t set, std::uint16_t sequence)>;
// Row K of the Battle Frontier's scene table, or none past it.
using FrontierSceneOf = std::function<std::optional<formats::frontier::Scene>(std::uint8_t scene)>;

// The period of the day an hour falls in (script-commands/400-499.md, Command 438): 0 from 4:00, 1 from 10:00, 2 from
// 17:00, 3 from 20:00 and 4 from midnight.
inline constexpr std::array<std::uint8_t, 24> kDayPeriods{4, 4, 4, 4, 0, 0, 0, 0, 0, 0, 1, 1,
													   1, 1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3};

// What sound `number` of the sound archive plays on: its player, and the sequencer updates it lasts (none: it never
// ends; formats::sound::updatesToEnd).
struct SoundLength {
	std::uint8_t player = 0;
	std::optional<std::uint32_t> updates;
};
// A sound's player and length; none when the archive has no such sound; an error when its sequence cannot be read.
// A party member as 696 records it (script-commands/600-699.md, Command 696): none for a slot past the party.
struct MemberNote {
	std::uint16_t species = 0;
	std::uint8_t gender = 0, language = 0, version = 0;
	std::array<std::uint16_t, kPokemonNameSlots> name{};  // kNameEnd after the last
};
using MemberNoteOf = std::function<std::optional<MemberNote>(std::uint16_t slot)>;
using SoundOf = std::function<rom::Result<std::optional<SoundLength>>(std::uint16_t number)>;
// The count in the first slot of the item's own pocket that holds it, none if no slot does (124, 126), with the
// changes not yet applied made first; an error for an item with no pocket.
using ItemCount =
	std::function<rom::Result<std::optional<std::uint16_t>>(std::uint16_t item, std::span<const ItemChange> pending)>;
// The bag pocket an item goes in, 0-7 (128), as the item table gives it.
using ItemPocket = std::function<rom::Result<std::uint8_t>(std::uint16_t item)>;
// Whether `n` more of the item fit in the bag (123, 125), with the changes not yet applied made first; an error for an
// item with no pocket.
using ItemRoom =
	std::function<rom::Result<bool>(std::uint16_t item, std::uint16_t n, std::span<const ItemChange> pending)>;

// Whether a pocket of the bag (0-7) holds any item (378), with the changes not yet applied made first.
using PocketHolds = std::function<rom::Result<bool>(std::uint8_t pocket, std::span<const ItemChange> pending)>;

// A party member's species, an egg's too, and its IV word (section B + 0x10: HP, Attack, Defense, Speed, Sp. Atk and
// Sp. Def, 5 bits each from bit 0), asked by 767; none for a slot past the party.
struct MemberGenes {
	std::uint16_t species = 0;
	std::uint32_t ivs = 0;
};
using MemberGenesOf = std::function<std::optional<MemberGenes>(std::uint16_t slot)>;

// The honey tree of the player's zone and the trees' rules (script-commands/200-299.md, Commands 295-298). The draws
// start from the field generator's state `field` and leave it as they end.
struct HoneyMet {
	std::uint16_t species = 0;
	std::uint8_t level = 0;
};
struct HoneyInput {
	std::size_t tree = 0;
	std::function<std::uint8_t(const formats::HoneyTree &tree)> look;  // 296's answer
	std::function<void(formats::Honey &honey, std::uint32_t &field)> slather;
	std::function<rom::Result<HoneyMet>(const formats::HoneyTree &tree, std::uint32_t &field)> meet;
};

// The berry tree the script runs for, as the save holds it (docs/design/berries.md, State; script-commands/300-399.md,
// Commands 381-385): the berry (1-64, or 0 for none), the stage (0-5), the mulch (1-4, or 0), the moisture (0-100)
// and the berries ready.
struct BerryTree {
	std::uint8_t berry = 0;
	std::uint8_t stage = 0;
	std::uint8_t mulch = 0;
	std::uint8_t moisture = 0;
	std::uint16_t ready = 0;
	bool operator==(const BerryTree &) const = default;
};

// A look a player may take (script-commands/200-299.md, Commands 217 and 340-342): its id and the trainer class it is
// named by.
struct Look {
	std::uint8_t id = 0;
	std::uint16_t trainerClass = 0;
};
inline constexpr std::size_t kLookRows = 4;
// A Pokémon's contest conditions: cool, beauty, cute, smart and tough (script-commands/600-699.md, Command 641).
inline constexpr std::size_t kConditions = 5;

// The DS's key bits, as `Input::pressed` gives them.
namespace pad {
inline constexpr std::uint16_t a = 0x1, b = 0x2, right = 0x10, left = 0x20, up = 0x40, down = 0x80, x = 0x400;
}

// The Mystery Gift waiting to be delivered, as 574 asks for it (script-commands/500-599.md, Command 574): its type (0
// for none, 1-13), whether it can be received now, and the bank and entry of the line for a gift received and for one
// not.
struct MysteryGift {
	std::uint16_t type = 0;
	bool receivable = false;
	std::uint16_t receivedBank = 0, receivedEntry = 0, failedBank = 0, failedEntry = 0;
	bool operator==(const MysteryGift &) const = default;
};

// The seal case (script-commands/100-199.md, Command 148): by seal id - 1, the count in the case and the count held,
// the case's and those placed on the ball capsules together.
struct SealCase {
	std::array<std::uint8_t, kSealKinds> stored{};
	std::array<std::uint16_t, kSealKinds> held{};
};

struct Input {
	bool messageOut = false;  // the message box's text is all out
	bool press = false;  // A was pressed this frame
	bool still = false;  // the player and the people are not in the middle of a step
	MovementOf movementOf = {};  // asked by 685 as it runs; empty where no field is, and 685 then fails
	TrainerKind trainerKind = {};  // asked by 233; empty where no trainer data is, and 233 then fails
	// How many of the party's Pokémon can fight (not eggs, not fainted), asked by 238; none where no party is given,
	// and 238 then fails.
	std::optional<std::uint8_t> fighters = {};
	TrainerText trainerText = {};  // asked by 230; empty where no trainer messages are, and 230 then fails
	std::uint16_t pressed = 0;  // the keys newly pressed this frame, as `pad` bits; read by 58, 59 and 62
	// The player's tile x and z on the zone's grid, asked by 105; none where no field is, and 105 then fails.
	std::optional<std::array<std::uint16_t, 2>> playerAt = {};
	// The badges, one bit each (badge 0 the lowest), asked by 347; none where no save is given, and 347 then fails.
	std::optional<std::uint8_t> badges = {};
	// How many of the party's Pokémon are not eggs, fainted ones counted, asked by 410; none where no party is given.
	std::optional<std::uint8_t> hatched = {};
	// The zone the player is in, asked by 513; none where no field is given.
	std::optional<std::uint16_t> zone = {};
	// The sounds' lengths, asked by 73, 75 and 78; empty where no sound archive is, and 75 and 78 then fail.
	SoundOf soundOf = {};
	// The length of a species' cry, by species, asked by 76; empty where no sound archive is, and 77 then fails.
	SoundOf cryOf = {};
	// The bag, asked by 123-126; empty where no bag is given, and they then fail.
	ItemCount itemCount = {};
	ItemRoom itemRoom = {};
	FlagOf flagOf = {};  // asked by 101; empty where no field is, and 101 then fails
	ItemPocket itemPocket = {};  // asked by 128; empty where no item data is given, and 128 then fails
	// The game clock's date (weekday, day, month, year - 2000), asked by 566; none where no clock is given.
	std::optional<std::array<std::uint8_t, 4>> date = {};
	// The low byte of the zone header's halfword at +0x12, asked by 566; none where no field is given.
	std::optional<std::uint8_t> place = {};
	// The way the player faces (0 up, 1 down, 2 left, 3 right), asked by 445; none where no field is given.
	std::optional<std::uint8_t> facing = {};
	// How many of 702's counts that live outside the scripts' state hold (0-3): 482 or more species in the Pokédex, a
	// save section 23 record at 100 or more, and the section 12 record at 4 (script-commands/700-799.md, Command 702);
	// none where no one gives them.
	std::optional<std::uint8_t> savedStars = {};
	// The field generator's state (docs/re/rng.md, G1), drawn from by 645; none where no field is given.
	std::optional<std::uint32_t> fieldSeed = {};
	// The game clock's hour, 0-23, asked by 438; none where no clock is given.
	std::optional<std::uint8_t> hour = {};
	// The party's slots that can fight (not an egg, HP not 0), bit i for slot i, asked by 411; none where no party is
	// given.
	std::optional<std::uint8_t> fitSlots = {};
	// Whether any party slot has a non-zero virus byte (section D +0x1A), asked by 281; none where no party is given.
	std::optional<bool> infected = {};
	// Save section 14's records 0-10 in use (script-commands/300-399.md, Command 302), bit X for record X, asked by
	// 302; none where no save gives them.
	std::optional<std::uint16_t> usedRecords = {};
	// What saving would be, asked by 300 (script-commands/300-399.md, Command 300): 0 a save exists and is to be
	// overwritten whole, 1 no save exists, 2 a full save is due, 3 a save exists; none where no save is given, and 300
	// then fails.
	std::optional<std::uint8_t> saveStatus = {};
	DoorAt doorAt = {};  // asked by 360; empty where no field is, and 360 then fails
	// The party's species in order, 0 for an egg, asked by 408; none where no party is given.
	std::optional<std::vector<std::uint16_t>> partySpecies = {};
	// How many species with a regional Pokédex number the Pokédex has seen, asked by 286; none where no Pokédex is
	// given.
	std::optional<std::uint16_t> regionalSeen = {};
	// Each party member's four moves, in party order, asked by 154; none where no party is given.
	std::optional<std::vector<std::array<std::uint16_t, 4>>> partyMoves = {};
	// The trainer score's points by event, asked by 608; empty where no code is given, and 608 then fails.
	std::span<const std::uint16_t> scorePoints = {};
	// The looks of the player's gender, asked by 217; empty where no code is given, and 217 then fails.
	std::span<const Look> looks = {};
	// The four looks the player's trainer id offers, in their rows, asked by 340, 341 and 668; none where no code is
	// given, and they then fail.
	std::optional<std::array<Look, kLookRows>> offeredLooks = {};
	// The species each in-game trade's trainer wants, by trade (kTradeCount), asked by 550 and 552; empty where no
	// records are given, and they then fail.
	std::span<const std::uint16_t> tradeWanted = {};
	// Each party member's friendship (party entry A +0x0C), in party order, asked by 441; none where no party is given.
	std::optional<std::vector<std::uint8_t>> partyFriendship = {};
	// How many of the 200 bytes at save section 12 + 0x810 are 0, asked by 133 and 131 (script-commands/100-199.md,
	// Commands 133 and 131); none where no save is given.
	std::optional<std::uint8_t> storeFree = {};
	// Save section 12's word at + 0x88 (block 0 + 0x3CE8), asked by 586 (script-commands/500-599.md, Command 586); none
	// where no save is given.
	std::optional<std::uint32_t> section12Count = {};
	// 1 for each party member poisoned (or badly) with exactly 1 HP, else 0, in party order, asked by 503; none where
	// no party is given.
	std::optional<std::vector<std::uint8_t>> partyPoisonEnds = {};
	// Each party member's level, 0 for an egg, in party order, asked by 632; none where no party is given.
	std::optional<std::vector<std::uint8_t>> partyLevels = {};
	// Each party member's nature (its personality mod 25), 0 for an egg, in party order, asked by 530; none where no
	// party is given.
	std::optional<std::vector<std::uint8_t>> partyNatures = {};
	// Each party member's species as held, an egg's too, in party order, asked by 619; none where no party is given.
	std::optional<std::vector<std::uint16_t>> partyHeldSpecies = {};
	// Each party member's nickname, its codes without their end, in party order, copied by 431; none where no party
	// is given.
	std::optional<std::vector<std::vector<std::uint16_t>>> partyNames = {};
	// How many of the bytes of section 12's lists (`StoreList`, in order) are 0, asked by 135 and 143; none where no
	// save is given.
	std::optional<std::array<std::uint8_t, 2>> storeListsFree = {};
	// How many friend entries save section 29 holds in use, asked by 676; none where no save is given.
	std::optional<std::uint8_t> friendCount = {};
	// The party's slots whose original trainer's id has the player's low half, bit i for slot i, asked by 409; none
	// where no party is given.
	std::optional<std::uint8_t> playersSlots = {};
	// Each game record's cap (`recordCaps`), asked by 485; empty where no code is given, and 485 then fails.
	std::span<const std::uint32_t> recordCaps = {};
	// The coin prize counter's table (`prizes`): two halfwords an entry, item and price, asked by 678; empty where no
	// code is given, and 678 then fails.
	std::span<const std::uint16_t> prizes = {};
	// The ribbon table's fields (`ribbonFields`), asked by 560 and 561; empty where no code is given, and they then fail.
	std::span<const std::uint16_t> ribbonFields = {};
	// Amity Square's table (`strollTable`), asked by 737; empty where no code is given, and 737 then fails.
	std::span<const std::uint16_t> strollTable = {};
	// The Pokédex's seen bits, species n at bit (n - 1) % 8 of byte (n - 1) / 8, asked by 823; none where no Pokédex
	// is given.
	std::optional<std::array<std::uint8_t, kDexBytes>> dexSeen = {};
	// Each party member's form (B + 0x18 bits 3-7), in party order, asked by 771, 772 and 773; none where no party is
	// given, and they then fail.
	std::optional<std::vector<std::uint8_t>> partyForms = {};
	// Each party member's gender (formats::kMale, kFemale or kGenderless), in party order, asked by 612; none where no party is
	// given.
	std::optional<std::vector<std::uint8_t>> partyGenders = {};
	// Each party member's 1 when it has a move to relearn (apps::Game::relearnable), else 0, in party order, asked by
	// 543; none where no party is given.
	std::optional<std::vector<std::uint8_t>> partyRelearns = {};
	// Each party member's two types, in party order, asked by 584; kTypesNotRead in the first for an Arceus with
	// Multitype that holds an item, whose plate's type the engine does not read (O225). None where no party is given.
	std::optional<std::vector<std::array<std::uint8_t, 2>>> partyTypes = {};
	// The player's trainer id (save section 1 + 0x14), asked by 585; none where no save is given, and 585 then fails.
	std::optional<std::uint16_t> trainerId = {};
	// The tree of the player's zone and the trees' rules, asked by 295-298; none where the zone has no tree, and they then
	// fail.
	std::optional<HoneyInput> honey = {};
	// 585's word list: pms_aikotoba.narc's member 0, each u32's low 16 bits a phrase-word id, in the file's order;
	// none where it is not given, and 585 then fails (script-commands/500-599.md, Command 585).
	std::optional<std::vector<std::uint16_t>> phraseWordList = {};
	// 682's phrase: for each of its four slots, the word ids whose text fills message bank 372's entry 1 to equal its
	// entry 0; none where no text is given, and 682 then fails (script-commands/600-699.md, Command 682).
	std::optional<std::array<std::vector<std::uint16_t>, 4>> fixedPhrase = {};
	// Each party member's original trainer's id's low half (A + 0x04), in party order, asked by 591; none where no
	// party is given, and 591 then fails.
	std::optional<std::vector<std::uint16_t>> partyTrainerIds = {};
	// The player's name, asked by 541's mode 6; none where play gives none, and it then fails.
	std::optional<GroupText> playerName = {};
	// The game's main MT's next draw (docs/re/rng.md), the id 541's mode 6 gives record 0; none where play gives none.
	std::optional<std::uint32_t> groupId = {};
	// The TV's programme now, asked by 565: 1 to 9, its group 1 to 5, and the quarter hour's slot (weekday x 96 +
	// row); none where play gives no clock, and 565 then fails.
	struct TvNow {
		std::uint8_t programme = 1, group = 1;
		std::uint16_t slot = 0;
	};
	std::optional<TvNow> tv = {};
	// The main MT's next draws (docs/re/rng.md), asked by 565's filler; ScriptState::mainDraws counts those taken.
	// Empty where play keeps no MT, and the filler then fails.
	std::span<const std::uint32_t> mainDraws = {};
	// Whether the player has the National Pokédex, asked by 565's filler. Play does not read it yet (O271).
	bool nationalDex = false;
	// The PC's slots, box by box (kBoxSlots), none for an empty one, asked by 591 and 593; none where no boxes are
	// given, and they then fail.
	std::optional<std::vector<std::optional<BoxMember>>> boxMembers = {};
	// The Footstep House's table (`footprints`), asked by 570; empty where no code is given, and 570 then fails.
	std::span<const Footprint> footprints = {};
	// The move tutor's table (`tutorMoves`), asked by 742 and 748; empty where no code is given, and they then fail.
	std::span<const TutorMove> tutorMoves = {};
	// Each party member's ribbon words (kRibbonRuns' u32s: A + 0x1C, B + 0x14, C + 0x18), in party order, asked by 560;
	// none where no party is given, and 560 and 561 then fail.
	std::optional<std::vector<std::array<std::uint32_t, 3>>> partyRibbons = {};
	// Each party member's six effort values summed (A + 0x10 to + 0x15), in party order, asked by 563; none where no
	// party is given, and 563 then fails.
	std::optional<std::vector<std::uint16_t>> partyEffort = {};
	// A party slot's species, gender, language, game and name, asked by 696 and 652; empty where no party is given, and
	// they then fail.
	MemberNoteOf memberNote = {};
	// Whether a microphone starts when 90 asks for one, and what it heard: kChatterBytes * 2 samples at 2000 a second,
	// asked by 92, silence where fewer. Play has none (O269), so the scripts say that it did not work.
	bool microphone = false;
	std::span<const std::int8_t> heard = {};
	// How many species 1-493 the Pokédex has seen, asked by 288; none where no Pokédex is given.
	std::optional<std::uint16_t> seen = {};
	// The species 1-493 caught (caught and seen bits both set), asked by 289; and the same without the species the
	// rating leaves out (kUnratedSpecies), asked by 291's national mode. None where no Pokédex is given.
	std::optional<std::uint16_t> caught = {};
	std::optional<std::uint16_t> ratedCaught = {};
	// The field's previous zone and return zone (sim::FieldState), asked by 512 and 284.
	std::uint16_t previousZone = 0, returnZone = 0;
	bool onBicycle = false;  // asked by 199
	// The player's money (save block 0 + 0x7C), asked by 113; none where no save is given, and 113 then fails.
	std::optional<std::uint32_t> money = {};
	// Save section 14's second group of records 0-4 in use (script-commands/300-399.md, Command 303), bit X for record
	// X, asked by 303; none where no save gives them.
	std::optional<std::uint8_t> usedPhotos = {};
	// The model of the Pastoria Gym's switch (script-commands/300-399.md, Command 368) placed on the player's tile, 0
	// for none, asked by 368; none where no field is given, and 368 then fails.
	std::optional<std::uint16_t> waterSwitch = {};
	// Whether the Day Care has an egg waiting (save section 8 + 0x1D8 not 0), asked by 447; none where no save gives
	// it, and 447 then fails.
	std::optional<bool> eggWaiting = {};
	// The Day Care's two slots (script-commands/400-499.md, The Day Care), none for an empty one, and how well the two
	// get on (sim::day_care::compatibility), asked by 365, 426, 430, 444 and 446; none where no save gives them, and
	// those commands then fail.
	std::optional<std::array<std::optional<DayCareMember>, kDayCareSlots>> dayCare = {};
	std::optional<std::uint8_t> dayCareCompatibility = {};
	// How many of the PC's 540 box slots hold a Pokémon, asked by 594; none where no save gives the boxes, and 594
	// then fails.
	std::optional<std::uint16_t> filledBoxSlots = {};
	// Each party member's five contest conditions (script-commands/600-699.md, Command 641), in party order, asked by
	// 641; none where no party is given, and 641 then fails.
	std::optional<std::vector<std::array<std::uint8_t, kConditions>>> partyConditions = {};
	// Bit 0 of the byte at save section 10 + 0x74D, asked by 727 (script-commands/700-799.md, Command 727; that it
	// marks the extra save data made is a guess); none where no save gives it, and 727 then fails.
	std::optional<bool> extraSaveMade = {};
	// Bit X set when party slot X has bit 0 of its section B + 0x18 (script-commands/800-899.md, Command 811; that it
	// marks an event Pokémon is a guess), asked by 811; none where no party is given, and 811 then fails.
	std::optional<std::uint8_t> partyEventSlots = {};
	// Bit X set when party slot X's data is marked bad: its checksum fails or bit 2 of its word at + 4 is set
	// (script-commands/600-699.md, Command 695), asked by 695; none where no party is given, and 695 then fails.
	std::optional<std::uint8_t> partyBadSlots = {};
	// Bit K set when the prop that 573 of kind K moves is near the player (script-commands/500-599.md, Command 573:
	// model 0x21A for kind 2, 0x22 for kind 3), asked by 573 of kind 2 or 3; none where no field gives it, and 573 then
	// fails.
	std::optional<std::uint8_t> sailProps = {};
	// How many Unown forms the Pokédex has seen: the bytes of save section 7 + 0x10C before the first 0xFF, 0 to 28
	// (script-commands/600-699.md, Command 644), asked by 644; none where no Pokédex is given, and 644 then fails.
	std::optional<std::uint8_t> unownSeen = {};
	// The extra save block 1's cells, the Battle Hall's wins by kind of battle and species (saves.md, Extra block 1),
	// asked by 734 and 804-806 once the extra save data is made; none where no save gives them, and those then fail.
	const HallCells *hallCells = nullptr;
	// 734's species by group, the Pokédex's nine name groups (pokedex.md); empty where no ROM gives them, and 734 then
	// fails.
	std::span<const std::vector<std::uint16_t>> nameGroups = {};
	// 804's table (`hallRewards`); empty where no code is given, and 804 then fails.
	std::span<const HallReward> hallRewards = {};
	// The species the Battle Frontier bars; empty where no ROM gives them, and 716, 722 and 729 then fail in mode 0.
	std::span<const std::uint16_t> frontierBanned = {};
	// The Hall of Fame's entry count (script-commands/600-699.md, Command 655), asked by 655 once the player has
	// entered it, its low 16 bits; none where nothing gives it, and 655 then fails.
	std::optional<std::uint16_t> fameEntries = {};
	// How many of the PC mailbox's 20 records hold a mail (script-commands/400-499.md, Command 436), asked by 436; none
	// where no save gives them, and 436 then fails.
	std::optional<std::uint16_t> mails = {};
	// Whether all 6 entries of save section 32 hold a Pokémon (script-commands/500-599.md, Command 596; the Pal Park
	// transfer, by the explainer's guess), asked by 596; none where no save gives it, and 596 then fails.
	std::optional<bool> transferFull = {};
	// The player's grid height, as their record keeps it (+ 0x68, in half tiles), asked by 791 with `playerAt`; none
	// where no field is, and 791 then fails.
	std::optional<std::int32_t> playerGridHeight = {};
	// The first Mystery Gift waiting in save block 0x1F, asked by 574; none where no save gives it, and 574's modes
	// 1-6 then fail.
	std::optional<MysteryGift> mysteryGift = {};
	// Today's swarm, its zone and species, which 227 reads (script-commands/200-299.md, Command 227); none where no
	// save or encounter data is given, and 227 then fails.
	std::optional<std::array<std::uint16_t, 2>> swarm = {};
	// Each party member's held item (section A + 0x02), in party order, asked by 797 and 815; none where no party is
	// given, and they then fail.
	std::optional<std::vector<std::uint16_t>> partyHeldItems = {};
	// The talked-to person's event word 6 (formats::Person::kind; the game's object record + 0x18), asked by 524; none
	// where no one was talked to, and 524 then fails.
	std::optional<std::uint16_t> talkerKind = {};
	// The talked-to person's movement code (the game's object record + 0x14), asked by 155; none where no one was
	// talked to, and 155 then fails.
	std::optional<std::uint16_t> talkerMovement = {};
	// The rematch table (script::rematchRows), asked by 155 for a person ready for a rematch; empty where no code is
	// given, and 155 then fails.
	std::span<const RematchRow> rematchRows = {};
	// How many trainers stand near the player for the Vs. Seeker (script-commands/500-599.md, Command 522), asked by
	// 522 at a full charge; none where no field gives it, and 522 then fails.
	std::optional<std::uint8_t> seekerTrainers = {};
	// The ARM9 table 371 reads (0x020F04CC, 24 bytes), as bits: bit i set where byte i is not 0
	// (script-commands/300-399.md, Command 371); none where no ROM gives it, and 371 then fails.
	std::optional<std::uint32_t> mapBlockBits = {};
	// Whether a party member is an egg whose hatch counter (friendship, section A + 0x0C) is 0, asked by 428; none
	// where no party is given. 428 fails without one, as the game halts.
	std::optional<bool> eggReady = {};
	// The byte at save section 23 + 0xBDB, which 484 gives (script-commands/400-499.md, Command 484); none where no
	// save is given, and 484 then fails.
	std::optional<std::uint8_t> frontierByte = {};
	// The battle points (save section 23 + 0x954), which 663-666 read (script-commands/600-699.md, Commands 663-666);
	// none where no save is given, and those commands then fail.
	std::optional<std::uint16_t> battlePoints = {};
	// The byte at save section 27 + 0xBA7, which 809 reads (script-commands/800-899.md, Command 809); none where no
	// save is given, and 809 then fails.
	std::optional<std::uint8_t> linkKind = {};
	// Row K of the Battle Frontier's scene table (frontier-scripts.md, Scenes), asked by 708; empty where no ROM gives
	// it, and 708 then fails.
	FrontierSceneOf frontierScene = {};
	// Asked by the Battle Frontier's 44 and 49 for what 51 waits on; empty where no ROM gives it, and those then fail.
	SceneAnimationOf sceneAnimation = {};
	// Save section 23's u16 at + 0 (record 0, the Battle Tower's best streak by rule 0) and its u16 at + 0x95C, which
	// 480 reads (script-commands/400-499.md, Command 480); none where no save is given, and 480 then fails.
	std::optional<std::uint16_t> towerBest = {};
	// Save section 23's Tower points record (+ 0x954) and its u16 records (record n at + 2n), which 475 reads
	// (script-commands/400-499.md, Command 475); none where no save is given, and 475 then fails.
	std::optional<std::array<std::uint8_t, kTowerPointsBytes>> towerPoints = {};
	std::optional<std::array<std::uint16_t, kFrontierRecordCount>> frontierRecords = {};
	// Save section 23's byte at + 0x1620, the Battle Castle's "the streak goes on" bit by mode, which 151 reads
	// (frontier-castle.md, A new set); none where no save is given, and 151 then fails.
	std::optional<std::uint8_t> castleBits = {};
	bool castleVisited = false;  // the byte at + 0x1621 is not 0, asked by the Castle's 160 39
	// The byte at + 0x161C, the Battle Hall's bits, which 716 reads.
	std::optional<std::uint8_t> hallBits = {};
	// The byte at + 0x1624, the Battle Arcade's bits, which 184 reads (frontier-arcade.md, A new challenge).
	std::optional<std::uint8_t> arcadeBits = {};
	// Save section 23's bytes at + 0xBDF and + 0xBDE (the downloaded Tower record's + 0x103 and + 0x102), which 483
	// reads; none where no save is given, and 483 then fails.
	std::optional<std::array<std::uint8_t, 2>> towerRoom = {};
	// Save section 23's byte at + 0xBDA (the downloaded Tower record's + 0xFE: 1 when one is kept), which 477 15
	// reads; none where no save is given, and 477 15 then fails.
	std::optional<std::uint8_t> towerStored = {};
	// The Tower partners' looks, overlay 104's table at file offset 0x11FB4 (8 u16), which the Frontier's 132 0x37 1
	// reads in mode 2; empty where no ROM gives it, and that case then fails.
	std::optional<std::array<std::uint16_t, kTowerPartners>> towerPartnerLooks = {};
	// The Tower's trainers and sets (frontier-sets.md), which the Frontier's 132 0x28 builds foe teams from.
	struct FacilitySets {
		std::span<const formats::frontier::FacilityTrainer> trainers;
		std::span<const formats::frontier::FacilitySet> sets;
	};
	std::optional<FacilitySets> towerSets = {};
	// The party as the Frontier's facilities copy it, in party order, which the Castle's 151 takes; none where no
	// party is given.
	std::optional<std::vector<FacilityMember>> facilityParty = {};
	std::optional<ClassLooks> classLooks = {};  // the Tower's 132 0x29 and 477 41, the Factory's 103 20
	// Each species' two types by species id (pl_personal), asked by the Battle Factory's 103 18; empty where none
	// are given, and 103 18 then fails.
	std::span<const std::array<std::uint8_t, 2>> speciesTypes = {};
	// Each species' two abilities, and the Arcade's tables, asked by its 195 and 197; without them these fail.
	std::span<const std::array<std::uint8_t, 2>> speciesAbilities = {};
	const frontier::ArcadeTables *arcadeTables = nullptr;
	// The Battle Factory's battle points for a set by sets cleared, 0-7, in modes 0 and 1 (overlay 104 + 0x11D54),
	// asked by 103 35; none where not given.
	std::optional<std::array<std::uint8_t, 8>> factoryPoints = {};
	std::optional<std::uint16_t> frontierMarks = {};
	// The game clock in seconds since 1 January 2000, as the save's clock fields count, asked by 803; none where no
	// clock is given.
	std::optional<std::uint64_t> clockSeconds = {};
	// The seal case, asked by 148; none where no save is given, and 148 then fails.
	std::optional<SealCase> sealCase = {};
	// How many different ribbons the party's members that are not eggs hold, asked by 559; none where no party is
	// given, and 559 then fails.
	std::optional<std::uint8_t> ribbonCount = {};
	// The zone's weather as the field holds it (sim::FieldState::weather), asked by 789; none where no field is.
	std::optional<std::uint16_t> weather = {};
	PocketHolds pocketHolds = {};  // asked by 378; empty where no bag is given, and 378 then fails
	// The berry tree of the person talked to (their field 0), asked by 381-385 and 389; none where the person is no
	// tree or no save is given, and they then fail.
	std::optional<BerryTree> berryTree = {};
	MemberGenesOf memberGenes = {};  // asked by 767; empty where no party is given, and 767 then fails
	// The Poffin case's slots in use, 0 to kPoffinSlots (save section 16), asked by 472; none where no save is given.
	std::optional<std::uint8_t> poffinsHeld = {};
	// Amity Square's finds (`accessoryFinds`), asked by 535; empty where no code is given, and 535 then fails.
	std::span<const std::uint16_t> accessoryFinds = {};
	// Where 516's warp leads: the return point's zone and facing, on its warp's tile or with none its own tile; none
	// where no field is given or the point leads nowhere, and 516 then fails.
	std::optional<WarpTo> returnPoint = {};
	// The player's birth month and day (save section 0 + 0xE), asked by 642; none where no save is given.
	std::optional<std::array<std::uint8_t, 2>> birthday = {};
	// The Pokémon Mansion garden's 16 species (formats::parseGardenSpecies), asked by 492 and 493; empty where no ROM
	// is given, and they then fail.
	std::span<const std::uint16_t> gardenSpecies = {};
	// Each species' regional Pokédex number, 0 for none (formats::readRegionalDex), asked by 536; empty where no ROM is
	// given, and 536 then fails.
	std::span<const std::uint16_t> regionalNumbers = {};
	// Each species' height in decimetres, by species, asked by 449, 451 and 452 (zukan_data.narc member 0); empty
	// where none is given.
	std::span<const std::uint32_t> speciesHeights = {};
	// Each party member's size key (sizeKey), in party order, asked by 449-451; none where no party is given.
	std::optional<std::vector<std::uint16_t>> partySizeKeys = {};
	// Each party member's row of the tutor's species table (tutorSpecies, tutorRowOf), all 0 for an egg, in party
	// order, asked by 741 and 742; none where no party is given.
	std::optional<std::vector<TutorBits>> partyTutorBits = {};
	// The keys held this frame, as `pad` bits, read by 764: the direction pad, B as play's run, and A only on a frame
	// it is pressed (play keeps no held A).
	std::uint16_t held = 0;
	// The field's music as the game set it on entering the zone (script-commands/700-799.md, The Villa), or 80's
	// since; none where no field is, and 762 then fails.
	std::optional<std::uint16_t> fieldMusic = {};
	// The contest's computer entrants (contest_data.narc member 0), from which 250 picks; empty where none is given,
	// and 250 then fails.
	std::span<const ComputerEntrant> contestEntrants = {};
	PcProp pcProp = {};  // asked by 587; empty where no field is, and 587 then fails
	// Asked by 190: where a zone's grid lies in the shared space, for a zone of the Distortion World; empty, or none
	// for a zone, where 190's tile is the zone's own.
	OriginOf originOf = {};
};

// What a command leaves its script to do next.
enum class Flow : std::uint8_t {
	Continue,  // the next command, this frame
	Yield,  // nothing more this frame (the context's wait may hold it longer)
	End,  // the script is over
};

// One command being run: its operands, read in order, and the state it may change.
class Machine {
public:
	Machine(ScriptState &state, const Files &files, const Input &input, std::size_t context, rom::Bytes file,
			std::uint16_t command)
		: state_(state), files_(files), input_(input), context_(context), file_(file), command_(command) {}

	ScriptState &state() { return state_; }
	// The script files, for a command that starts another script.
	const Files &files() const { return files_; }
	// What the rest of the game tells the scripts this frame.
	const Input &input() const { return input_; }
	// The running script's whole file, for a command that reads data it points at.
	rom::Bytes file() const { return file_; }
	Context &context() { return state_.contexts[context_]; }
	std::uint16_t command() const { return command_; }

	Result<std::uint8_t> u8();
	Result<std::uint16_t> u16();
	Result<std::int32_t> s32();

	// Moves to `relative` bytes from the current position, which must stay inside the file.
	Result<void> jump(std::int32_t relative);
	// As jump, keeping the current position to come back to; at most kCallDepth deep.
	Result<void> call(std::int32_t relative);
	Result<void> back();

private:
	ScriptState &state_;
	const Files &files_;
	const Input &input_;
	std::size_t context_;
	rom::Bytes file_;
	std::uint16_t command_;
};

// What each command does. A table, so that meanings kept elsewhere (Lua, later) can be set beside the C++ ones.
class Commands {
public:
	using Meaning = std::function<Result<Flow>(Machine &)>;

	// The meanings this module knows (commands*.cpp).
	static Commands engine();

	void set(std::uint16_t id, Meaning meaning);
	void set(Command id, Meaning meaning) { set(std::to_underlying(id), std::move(meaning)); }
	const Meaning *find(std::uint16_t id) const;
	std::vector<std::uint16_t> known() const;

private:
	std::array<Meaning, formats::command::count> table_;
};

// What the rest of the game tells the scripts each frame, all from outside the runner: the message box decides when
// its text is out (its printing is not modelled here), the pad when A is pressed, and the field whether anyone is
// mid-step.
// More commands than this in one context in one frame is a script that never yields: an error, not a hang.
inline constexpr std::size_t kCommandsPerFrame = 4096;

// Sound `length` starts on its player, ending the one there (docs/re/sound.md, Length).
Result<void> startSound(ScriptState &state, const SoundLength &length);
// The sequence 87 plays as the current music stops, if there is one (play-audio.md, Command 87).
void stopMusicOver(ScriptState &state);
// Another zone's own music starts, whatever 80, 81 or the bicycle left (play-audio.md, The field's music).
void zoneMusicStarts(ScriptState &state);
// A frame of 273's flashes: one less left, and a flash's sound as it comes.
void stepFlashes(ScriptState &state);
// A frame of the Pastoria Gym's water on its way to its level (368).
void moveWater(ScriptState &state);
// 602's balls and 571's, a step on.
void moveBalls(ScriptState &state);
// Sound `n` is heard this frame, and starts on its player when `input` knows its length.
Result<void> askSound(ScriptState &state, const Input &input, std::uint16_t n);
// Sound `n` stops this frame, and its player is quiet when `input` knows it.
Result<void> stopSound(ScriptState &state, const Input &input, std::uint16_t n);

// Starts entry `ref.entry` of `ref.file` in a new context, after the others.
Result<void> start(ScriptState &state, const Files &files, const formats::ScriptRef &ref);

// Runs context `index` until it yields, ends or fails. Ending leaves the context in place; step removes it.
Result<Flow> run(ScriptState &state, const Commands &commands, const Files &files, const Input &input,
				 std::size_t index, rom::Bytes file, std::size_t limit = kCommandsPerFrame);

// The trainer travelling with the player, whom 229 puts in its battle as it runs: variable 0x403F while the companion
// flag 0x961 is set, else 0, none (script-commands/200-299.md, Commands 229, 672 and 239).
std::uint16_t travellingPartner(const ScriptState &state);

// What 92 keeps of what the microphone heard: kChatterBytes, two samples of 4 bits in each, the first in the low half
// (docs/re/sound.md, Chatot's recorded cry); silence past `heard`'s end.
std::vector<std::uint8_t> packChatter(std::span<const std::int8_t> heard);
// One frame of the music's fade (84, 85), which falls on every other one, and of the picture's movement (653).
void stepMusicFade(ScriptState &state);
void stepPicture(ScriptState &state);

// One frame: every context in order counts its wait down, keeps waiting for what it waits for, or runs; contexts that
// end are removed. The first failure stops the frame and is returned; its context stays, at the command that failed.
Result<void> step(ScriptState &state, const Commands &commands, const Files &files, const Input &input = {},
				  std::size_t limit = kCommandsPerFrame);

}  // namespace pt::script
