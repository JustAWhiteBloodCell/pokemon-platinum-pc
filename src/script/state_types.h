#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

// The script state's types and limits, first part (state.h holds the state itself).
namespace pt::script {

struct Error {
	std::string message;
	std::uint16_t command = 0;  // the command that failed, if a command did
	bool unknown = false;  // the command has no known meaning yet
};

template <class T> using Result = std::expected<T, Error>;

inline constexpr std::uint16_t kFirstSaved = 0x4000;
// The options word of a new game (options.md).
inline constexpr std::uint16_t kNewGameOptions = 1;
inline constexpr std::uint16_t savedCount = 288;
inline constexpr std::uint16_t kFirstTemporary = 0x8000;
inline constexpr std::uint16_t kTemporaryCount = 14;
inline constexpr std::uint16_t savedFlagCount = 2912;  // flag 0 included, which is no flag
inline constexpr std::uint16_t kFirstTemporaryFlag = 0x4000;
inline constexpr std::uint16_t kTemporaryFlagCount = 64;
inline constexpr std::size_t kCallDepth = 19;

// What a waiting context waits for besides frames.
enum class Until : std::uint8_t {
	Frames = 0,  // only its frame count
	MessageOut = 1,  // the message box's text to be all out (command 44)
	Press = 2,  // a press of A or B (commands 48 and 49)
	Still = 3,  // the player and the people to have finished the steps they are taking (command 96)
	Called = 4,  // the script it started to run command 21 (command 20)
	Moved = 5,  // every movement started by command 94 to have ended (command 95)
	Battle = 6,  // the battle it asked for to be over (commands 229, 239, 672)
	Board = 7,  // the signboard's request in `answer` to be served (command 57)
	Leave = 8,  // the player to dismiss the sign: A, B, a direction or X (command 59)
	Page = 9,  // the board's page to be all out, or a direction or X first (command 58)
	Choice = 10,  // the player to answer the YES/NO menu (command 62)
	Fade = 11,  // the screen fade to be over (command 189)
	Count = 12,  // its variable, lowered every other frame, to reach 0 (command 3)
	Sound = 13,  // the sound player in `answer` to be quiet (command 75)
	Jingle = 14,  // the jingle's player to be quiet (command 79)
	Resume = 15,  // its frame count, then the field music goes on (command 79)
	Menu = 16,  // the player to answer the choice menu (command 67)
	Shop = 17,  // the shop 328 opened to close
	Warp = 18,  // the field to make the warp 190 asked for
	Volume = 19,  // the music's volume fade to be over (commands 84 and 85)
	Timer = 20,  // its count, lowered every other frame, to reach 0, or a press of A or B (command 400)
	Save = 21,  // whoever saves to have written the game (command 301)
	Door = 22,  // the animation of the door tagged `answer` to be over (command 361)
	Starter = 23,  // the starter screen 180 opened to close
	Field = 24,  // its frame count, the field map starting again after a screen (command 161)
	Gift = 25,  // its frame count, then whoever keeps the party to take the Pokémon 150 gives (`answer`: the variable)
	Mount = 26,  // the field to end the field move's motion and drop `mount` (command 191)
	PartyPick = 27,  // the party screen 677 opened to close
	Trade = 28,  // the trade 553 asked for to be made and its demo to be over
	GymTurn = 29,  // the field to show the Eterna Gym's turn 714 asked for
	Egg = 30,  // its frame count, then whoever keeps the party to take the egg 151 gives
	Naming = 31,  // the naming screen 187 opened to close, then its frame count (`answer`: the variable)
	GoodsShop = 32,  // the shop of goods 329 or 330 opened to close
	PressOrWay = 33,  // a press of A, B or a direction (command 50)
	ExtraSave = 34,  // whoever keeps the save to have made the extra save data (command 726)
	TramRide = 35,  // the field to have made the tram ride 527 asked for
	Sail = 36,  // the field to have made the trip 573 asked for
	Records = 37,  // the records screen 437 opened to close
	FrontierRecord = 38,  // the Battle Frontier record screen 712 opened to close
	TowerRecord = 39,  // the Battle Tower record screen 473 opened to close
	Screen = 40,  // the screen 169, 170, 800 or 738 opened to close
	Blink = 41,  // the end of each of `ScriptState::blink`'s phases, the last ending the wait (command 618)
	Flashes = 42,  // the contest's camera flashes 273 started to end (command 274)
	Frontier = 43,  // the Battle Frontier scene 708 started to be over
	TeamPick = 44,  // the team pick 477's case 30 opened to close
	Water = 45,  // the Pastoria Gym's water to have moved, its sound playing `answer` frames of it (command 368)
	Picture = 46,  // the picture's movement 653 started to end (command 654)
	Watering = 47,  // the player to put the watering can away (command 388)
};
inline constexpr Until kLastUntil = Until::Watering;
// A screen a command opens and waits on (script-commands/100-199.md, Commands 169, 170, 800 and 738).
// The screens the screen commands open (game-scripts.md, Screens).
enum class Screen : std::uint8_t {
	BallCapsules = 1,  // 169: left with B
	TownMapView = 2,  // 170: the Town Map to look at, left with B
	Overlay121 = 3,  // 800: not named; the runner ends it after kTimedScreenFrames
	CardPick = 4,  // 738: three cards to pick from; not left with A or B
	Phrase = 5,  // 782: a phrase of words to edit; CONFIRM writes 1 to `screenVariable`, quitting leaves its 0
	ContestRecord = 6,  // 278: the player's link contest record, left with A or B
	Unnamed634 = 7,  // 634: the Vista Lighthouse's view of zone 172, left with A or B (LighthouseView)
	Geonet = 8,  // 517: text, then a menu, left with B
	PhraseInterview = 9,  // 165: questions answered with phrases; left when the player changes their mind with B
	Hatch = 10,  // 428: the party's first egg whose counter is 0 hatches, and the player may nickname it
	Autograph = 11,  // 299: an autograph drawn by touch, saved at block 0 + 0x5BA8 when the player confirms it
	Legend = 12,  // 763: pages of text over a scene, an app of its own (overlay 100), left at its last page with A
	GameClear = 13,  // 176: the Hall of Fame entry, the save, the credits, then the title; never left to the script
	PhraseWords = 14,  // 580: two words to choose, written to `screenWords` with 1 in `screenVariable` (phraseWordsChosen)
	GroupName = 15,  // 541's mode 4: record 0's group name to enter; `screenVariable` gets 0, 2, or keeps 1 (groupNamed)
	PhraseWord = 16,  // 579: one word to choose, written to `screenWords[0]` with 1 in `screenVariable` (phraseWordChosen)
	MulchBag = 17,  // 376 with 0: the bag on its Items pocket; the item picked goes to `screenWords[0]`, 0 for none
	BerryBag = 18,  // 376 with another byte: the bag on its Berries pocket, as MulchBag
	MoveLearn = 19,  // 548: party member `screenWords[0]` may learn move `screenWords[1]`; learning leaves kMoveLearnt
	ContestStage = 20,  // 257: the contest's stage (docs/design/contest.md); closing it writes `Contest::places`
	Boxes = 21,  // 171: the PC's boxes in mode `screenWords[0]` (docs/design/boxes.md); nothing is written back
	Reset = 22,  // 477 2: the game resets to the title; never left to the script
	HallOfFame = 23,  // 177: the Hall of Fame's records, left with B
	Mailbox = 24,  // 435: the PC's mailbox, a list over the field left with B
};
inline constexpr Screen kLastScreen = Screen::Mailbox;
// What 548's screen leaves in `screenWords[1]` when the move was learnt, and what 549 gives otherwise
// (script-commands/500-599.md, Commands 548 and 549).
inline constexpr std::uint16_t kMoveLearnt = 0, kMoveNotLearnt = 0xFF;
// 545's move in the screen's words: the screen lists the member's moves to relearn (apps::Game::relearnable).
inline constexpr std::uint16_t kRelearnMoves = 0xFFFF;
// A party member's types that play does not tell 584 (Input::partyTypes).
inline constexpr std::uint8_t kTypesNotRead = 0xFF;
inline constexpr std::uint16_t kTimedScreenFrames = 266;
// The Eterna Gym's count of turns, kept in this variable, and its last value; 714 at the last does nothing but wait
// one pass (script-commands/700-799.md, Commands 713 and 714).
inline constexpr std::uint16_t kGymTurnVariable = 0x404B;
inline constexpr std::uint8_t kGymTurns = 4;
// Frames 150 and 151 hold their script (script-commands/100-199.md, Commands 150 and 151).
inline constexpr std::uint16_t kGiftFrames = 3;
// The first of the special places an egg can come from; 151 adds its operand (script-commands/100-199.md, Command 151).
inline constexpr std::uint16_t kSpecialPlaces = 2000;
// Frames 161 holds its script while the field map starts again; Route 201's (script-commands/100-199.md, Command 161;
// O85).
inline constexpr std::uint16_t kFieldRestartFrames = 64;
// Frames 504 holds its script while the field map closes, and with the map already closed (script-commands/500-599.md,
// Command 504).
inline constexpr std::uint16_t kFieldCloseFrames = 7, kFieldClosedFrames = 2;
// The species the starter screen gives by its cursor, and the variable 181 writes the pick to
// (script-commands/100-199.md, Commands 180 and 181).
inline constexpr std::array<std::uint16_t, 3> kStarters{387, 390, 393};
inline constexpr std::uint16_t kStarterVariable = 0x4030;
// Frames 705 holds its script while the info window is built (script-commands/700-799.md, Commands 705 and 706; O75).
inline constexpr std::uint16_t kSaveInfoFrames = 5;

// A signboard (commands 54-57; game-scripts.md, Signboards): its style and picture, and the request posted to it.
struct Board {
	std::uint8_t style = 0;
	std::uint16_t picture = 0;
	std::uint8_t request = 0;  // a `boardRequest`; removal is served at once and never kept
	std::uint8_t frames = 0;  // frames since the request was posted
	bool up = false;  // opened: a board is built under the screen's edge
	bool operator==(const Board &) const = default;
};
// The requests a board is posted (56, and 55's build).
namespace boardRequest {
inline constexpr std::uint8_t kNone = 0, kBuild = 1, kClose = 2, kOpen = 3, kRemove = 4;
}
// The highest style 54 and 55 take.
inline constexpr std::uint8_t kBoardMostStyle = 2, kBuiltBoardMostStyle = 3;
// Frames the game takes to serve a close or open request; a build is served at the next step.
inline constexpr std::uint8_t kBoardFrames = 6;
// How many pixels a board stands under its place on the screen: it slides up as it opens, and down as it closes.
inline constexpr std::uint8_t kBoardUnder = 48;
[[nodiscard]] std::uint8_t boardUnder(const Board &board);
// Frames after an open or a close is served until 57's script goes on (game-scripts.md, Signboards).
inline constexpr std::uint16_t kAfterServe = 4;
// The flag 460 sets: the journal is given, and 461 writes to it (script-commands/400-499.md, Command 461).
inline constexpr std::uint16_t kJournalFlag = 0x963;

// A screen fade (command 188; script-commands/100-199.md, Command 188): both screens to the colour or back from it, in
// `steps` equal steps of 2 × `stepFrames` frames. It stays after it is over: the screen keeps the colour after a fade
// out. The shop lists 328 can open: item lists of an ARM9 table (script-commands/300-399.md, Command 328).
inline constexpr std::uint16_t kShopLists = 20;

// A shop 328 or 327 opened: one of the fixed lists, or (327) the mart whose stock grows with the badges, from the
// ARM9's table of 19 (item, level) pairs (script-commands/300-399.md, Command 327).
struct Shop {
	bool byBadges = false;
	std::uint16_t list = 0;  // for a fixed list
	bool operator==(const Shop &) const = default;
};

// A shop of goods 329, 330 or 728 opened (script-commands/300-399.md, Commands 329 and 330, and 728): the game's shop
// kind, 1 for 329, 2 for 330 and 3 for 728 (paid in BP), and the list of its kind in the ARM9's tables.
struct GoodsShop {
	std::uint8_t kind = 0, list = 0;
	bool operator==(const GoodsShop &) const = default;
};
inline constexpr std::uint8_t kGoodsKind = 1, kShop330Kind = 2, kBattlePointsKind = 3, kLastGoodsKind = 3;
// The records screen 437 opens (script-commands/400-499.md, Command 437): its operand is 0 to this less 1, and the
// operand modulo kRecordLists picks the list (0 battles, 1 Pokémon, 2 contests).
inline constexpr std::uint8_t kRecordScreens = 6, kRecordLists = 3;
// The Battle Frontier record screen 712 opens (script-commands/700-799.md, Command 712): its three values as the game
// keeps them, the first two cut to a byte. By the screen, the first picks the rules (0 single, 1 double, 2 and 3 multi)
// and the second the facility.
struct FrontierRecord {
	std::uint8_t rules = 0, facility = 0;
	std::uint16_t third = 0;
	bool operator==(const FrontierRecord &) const = default;
};
// The Battle Tower record screen 473 opens (script-commands/400-499.md, Command 473): its two values as given. By the
// screen, A 0 shows the records of one kind of battle room and B picks which; A 1 shows another list.
struct TowerRecord {
	std::uint16_t a = 0, b = 0;
	bool operator==(const TowerRecord &) const = default;
};
inline constexpr std::array<std::uint8_t, kLastGoodsKind> kGoodsLists{2, 7, 2};  // by kind, from 1

// An option of the choice menu (command 66): an entry of the menu's bank, and the value an A on it gives.
inline constexpr std::uint8_t kNoHelp = 0xFF;
struct MenuOption {
	std::uint16_t entry = 0, value = 0;  // 669's are whole values; 66's and 70's are bytes
	std::uint8_t help = kNoHelp;  // 70's help entry, shown while the cursor is on the option
	bool operator==(const MenuOption &) const = default;
};
inline constexpr std::size_t kMenuMostOptions = 28;
// 734's species and its last row: more than the 28 options 66 and 70 may add.
inline constexpr std::size_t kSpeciesListMost = 100;
// Frames from 67 before a key counts, and from the answer until the script goes on (game-scripts.md, Choice menus).
inline constexpr std::uint16_t kMenuDeaf = 5, kMenuAfter = 4;
inline constexpr std::uint16_t kMenuCancelled = 0xFFFE, kMenuAsking = 0xEEEE;

// The choice menu 64 or 65 sets up, 66 fills and 67 shows (game-scripts.md, Choice menus).
struct Menu {
	std::uint8_t x = 0, y = 0;  // its place in tiles
	std::uint8_t cursor = 0;
	bool cancel = false;  // B answers kMenuCancelled
	std::uint16_t variable = 0;  // the answer goes here
	std::uint16_t bank = 0;  // the message bank the options' entries are in
	std::vector<MenuOption> options;
	bool shown = false;
	std::uint16_t age = 0;  // frames since 67 showed it
	// x is its right edge, not its left (826); y its bottom edge, not its top (827).
	bool fromRight = false, fromBottom = false;
	bool list = false;  // 68's scrolling list, which does not wrap
	// 72 shows the options in this many columns, filled down each column first; 67 and 68 show one.
	std::uint8_t columns = 1;
	// Set up by 65 or 69, whose answer goes on a frame later than 64's (game-scripts.md, Choice menus).
	bool own = false;
	// 742's list: its options but the last name moves (moveNameBank), the last an entry of `bank`.
	bool moveNames = false;
	// 734's list: the same, with the options species names (speciesNameBank).
	bool speciesNames = false;
	// 774's list (script-commands/700-799.md, Command 774): the first row shown, and the variables the first row and
	// the cursor's row in the window are written back to after each move; none for 71's.
	std::uint8_t top = 0;
	std::optional<std::array<std::uint16_t, 2>> keptIn = std::nullopt;
	bool operator==(const Menu &) const = default;
};
// The party entry's ribbon bits (script-commands/500-599.md, Commands 560, 561 and 563): three runs of fields, each
// in one u32 from bit 0: A + 0x1C, B + 0x14 and C + 0x18.
struct RibbonRun {
	std::uint16_t firstField = 0;
	std::uint8_t count = 0;
};
inline constexpr std::array<RibbonRun, 3> kRibbonRuns{{{25, 28}, {78, 32}, {123, 20}}};
struct RibbonBit {
	std::size_t run = 0;  // in kRibbonRuns
	std::uint8_t bit = 0;
};
// A ribbon field's bit, or none for a field that is no ribbon.
constexpr std::optional<RibbonBit> ribbonBit(std::uint16_t field) {
	for (std::size_t r = 0; r < kRibbonRuns.size(); ++r) {
		if (field >= kRibbonRuns[r].firstField && field - kRibbonRuns[r].firstField < kRibbonRuns[r].count) {
			return RibbonBit{r, static_cast<std::uint8_t>(field - kRibbonRuns[r].firstField)};
		}
	}
	return std::nullopt;
}
// A ribbon 561 gave: the party slot and the ribbon's field.
struct RibbonGiven {
	std::uint8_t slot = 0;
	std::uint16_t field = 0;
	bool operator==(const RibbonGiven &) const = default;
};

// A ribbon 561 gave that play keeps for the member with this personality until it saves.
struct RibbonKept {
	std::uint32_t personality = 0;
	std::uint16_t field = 0;
	bool operator==(const RibbonKept &) const = default;
};

// A Rotom's form 772 set (script-commands/700-799.md, Commands 771, 772 and 773): the party slot, the form and the
// move slot that takes the form's move when none holds one and none is empty.
struct RotomForm {
	std::uint8_t slot = 0, form = 0, moveSlot = 0;
	bool operator==(const RotomForm &) const = default;
};
// 442's gain to a member's friendship, before the bonuses whoever keeps the party adds (script-commands/400-499.md,
// Command 442).
struct FriendshipGain {
	std::uint8_t slot = 0, amount = 0;
	bool operator==(const FriendshipGain &) const = default;
};
// 457's forgetting or 745's teaching (script-commands/400-499.md, Commands 454-459; 700-799.md, Commands 741 and
// 743-747): the party slot and its move slot. kForgetMove: that move goes, the moves after it move up with their PP
// and the last slot is left empty; another move is written there with its base PP and no PP Ups.
inline constexpr std::uint8_t kMoveSlots = 4;  // the moves a party member knows at most
inline constexpr std::uint16_t kForgetMove = 0xFFFF;
struct MoveChange {
	std::uint8_t slot = 0, moveSlot = 0;
	std::uint16_t move = kForgetMove;
	bool operator==(const MoveChange &) const = default;
};
inline constexpr std::uint16_t kRotom = 479;
inline constexpr std::uint16_t kDeoxys = 386;
inline constexpr std::uint8_t kDeoxysForms = 4;  // normal, attack, defence, speed (saves.md, Forms)
inline constexpr std::uint8_t kRotomForms = 6;
inline constexpr std::size_t kOwnedRotomForms = kRotomForms - 1;  // 770's variables, forms 1-5

// The rows 774's list shows at most (script-commands/700-799.md, Command 774).
inline constexpr std::uint8_t kListRows = 8;

// The extra save block 1's cells by kind of battle, cell n being species n's (saves.md, Extra block 1). 804-806 go over
// the first kHallCounted, which leaves out the last species.
inline constexpr std::size_t kHallKinds = 3, kHallCells = 494, kHallCounted = 493;
using HallCells = std::array<std::array<std::uint16_t, kHallCells>, kHallKinds>;
// A row of 804's table: the wins it takes and the battle points it gives.
struct HallReward {
	std::uint32_t wins = 0, points = 0;
};

// Save section 23's Battle Frontier records (u16 record id n at + 2n, saves.md) and bits that 709, 721, 725 and 732
// write (script-commands/700-799.md, Commands 709 and 721, Commands 725 and 732). A set bit of `records` makes the
// record 0, of `ones` 1, whatever the save held; a set bit of the four bytes clears that bit.
inline constexpr std::size_t kFrontierRecordIds = 100;
struct FrontierClears {
	using RecordBits = std::array<std::uint8_t, (kFrontierRecordIds + 7) / 8>;  // bit n: record id n
	RecordBits records{};
	RecordBits ones{};
	std::uint8_t factory = 0;  // bits of section 23 + 0x1618
	std::uint8_t factorySet = 0;  // bits of + 0x1618 the Factory's save set (frontier-factory.md, The save)
	std::uint8_t hall = 0;  // bits of section 23 + 0x161C
	std::uint8_t castle = 0;  // bits of section 23 + 0x1620
	std::uint8_t castleSet = 0;  // bits of + 0x1620 the Castle's store set (frontier-castle.md, The records)
	std::uint8_t castleVisited = 0;  // 1: the byte at + 0x1621 became 1 (frontier-castle.md, 160's cases)
	std::uint8_t arcade = 0;  // bits of section 23 + 0x1624
	std::uint8_t arcadeSet = 0;  // bits of + 0x1624 the Arcade's save set (frontier-arcade.md, The records)
	// Records the Battle Tower's set end wrote (script-commands/400-499.md, Command 477), over the bits above.
	std::array<std::optional<std::uint16_t>, kFrontierRecordIds> values{};
	bool operator==(const FrontierClears &) const = default;
};

// A person (or the player, 255) put on a tile by 391, for the field to make (script-commands/300-399.md, Command 391).
struct Placement {
	std::uint16_t id = 0;
	std::uint16_t x = 0, y = 0, z = 0;  // tile x and z, and y in half tiles
	std::uint8_t facing = 0;
	bool operator==(const Placement &) const = default;
};

// A person (or the player, 255) turned at once by 396 (script-commands/500-599.md, Command 396), for the field to make.
struct Turn {
	std::uint16_t id = 0;
	std::uint8_t facing = 0;
	bool operator==(const Turn &) const = default;
};

// A change to a person's event template: its tile (command 390), its movement code (392) or its facing (393).
struct TemplateMove {
	enum class What : std::uint8_t { Tile = 0, Movement = 1, Facing = 2 };
	std::uint16_t id = 0;
	std::uint16_t x = 0, z = 0;  // the tile, for Tile
	What what = What::Tile;
	std::uint16_t movement = 0;  // the code for Movement, the facing for Facing
	bool operator==(const TemplateMove &) const = default;
};

// A person to place from the zone's templates (command 100), after the first `after` template moves of the same step.
struct Addition {
	std::uint16_t id = 0;
	std::uint16_t after = 0;
	bool operator==(const Addition &) const = default;
};

// A person of the zone's own list, outside its event file, that 785 adds or 786 removes, by local id
// (script-commands/700-799.md, Commands 785 and 786). The game keeps at most kListedPeople of them at once.
struct ListedPerson {
	std::uint16_t id = 0;
	bool remove = false;
	bool operator==(const ListedPerson &) const = default;
};
inline constexpr std::size_t kListedPeople = 19;

// A person of the zone's event file that 433 shows or 434 hides from drawing, by id (script-commands/400-499.md,
// Commands 433 and 434); the person still blocks steps and can be spoken to. At most kPeopleShown are asked between two
// places of the field (our bound, not the game's).
struct PersonShown {
	std::uint16_t id = 0;
	bool shown = false;
	bool operator==(const PersonShown &) const = default;
};
inline constexpr std::size_t kPeopleShown = 64;  // 322 hides 40 at once
// A person 618 makes blink (script-commands/600-699.md, Command 618): shown, then hidden and shown in turn every
// `phaseFrames`, `phasesLeft` more times; the script waits until the last phase is over.
struct Blink {
	std::uint16_t person = 0, phaseFrames = 0, phasesLeft = 0;
	bool hidden = false;
	bool operator==(const Blink &) const = default;
};
// The frames a picture's Pokémon moves for, whatever its species (script-commands/600-699.md, Commands 652 to 654).
inline constexpr std::uint8_t kPictureMoveFrames = 109;
inline constexpr std::uint8_t kNoPictureSlot = 0xFF;  // 520's picture is of no member

// The Pokémon picture 520 or 652 shows in a window until 521 closes it (script-commands/500-599.md, Commands 520 and 521):
// a species and the gender its picture is drawn with (0 male, 1 female, 2 none).
struct SpeciesPicture {
	std::uint16_t species = 0;
	std::uint8_t gender = 0;
	std::uint8_t moving = 0;  // the frames its movement has left (command 653)
	std::uint8_t slot = kNoPictureSlot;  // the party member it shows (command 652), whose form and colours it has
	bool operator==(const SpeciesPicture &) const = default;
};
inline constexpr std::uint8_t kLastPictureGender = 2;
// The bytes of save section 12's store (script-commands/100-199.md, Commands 133 and 131).
inline constexpr std::size_t kStoreSlots = 200;
// Save section 12's two lists of 40 after the store: 135's at + 0x8D8, and 143's at + 0x950 with the bytes paired
// with them at + 0x978 (script-commands/100-199.md, Commands 135 and 143).
inline constexpr std::size_t kStoreListSlots = 40;
enum class StoreList : std::uint8_t { Second, Third };
inline constexpr StoreList kLastStoreList = StoreList::Third;
// An entry 135 or 143 put in one of them: `a` goes in the list's first byte at 0, and for 143 `b` at the same index of
// the paired list.
struct ListAdd {
	StoreList list = StoreList::Second;
	std::uint8_t a = 0, b = 0;
	bool operator==(const ListAdd &) const = default;
};
// The roaming Pokémon 540 starts (script-commands/500-599.md, Command 540): save section 25 keeps a record for each.
inline constexpr std::uint8_t kRoamers = 6;
// The berries 387 plants (script-commands/300-399.md, Command 387): items kFirstBerryItem on, berry 1 the first.
inline constexpr std::uint16_t kFirstBerryItem = 149;
inline constexpr std::uint8_t kBerries = 64;
// The mulches 386 lays (script-commands/300-399.md, Command 386): items kFirstMulchItem on, mulch 1 the first.
inline constexpr std::uint16_t kFirstMulchItem = 95;
inline constexpr std::uint8_t kMulches = 4;
// The Poffin case's slots (script-commands/400-499.md, Command 472).
inline constexpr std::uint8_t kPoffinSlots = 100;
// A Poffin as the case keeps it (script-commands/600-699.md, Command 649): its kind, its five flavours, its smoothness
// and a 0.
inline constexpr std::size_t kPoffinBytes = 8, kFlavours = 5;
using Poffin = std::array<std::uint8_t, kPoffinBytes>;
// The bag's pockets, 0-7, which 378 asks about (saves.md, The bag).
inline constexpr std::uint8_t kPockets = 8;
// 388's modes (script-commands/300-399.md, Command 388).
inline constexpr std::uint8_t kCanOut = 0, kCanAway = 1;
// The watering can in the player's hands (docs/design/berries.md, Watering). Stepping: to the next patch of the row,
// watered on the step's last frame. Ending: 388's script goes on once not `wateringHolds`; 388 1 then drops the record.
enum class WateringPhase : std::uint8_t { Opening = 0, Standing = 1, Stepping = 2, Ending = 3 };
struct Watering {
	WateringPhase phase = WateringPhase::Opening;
	std::uint16_t frame = 0;  // of the phase
	std::uint8_t round = 0;   // frames into the standing can's round of pictures
	std::uint8_t row = 0;     // the player's facing as the can came out: the way the patches lie
	bool operator==(const Watering &) const = default;
};
// Frames: to the first water, of a step, of standing before the can goes away, of the standing pictures' round.
inline constexpr std::uint16_t kWateringOpens = 6, kWateringStep = 36, kWateringIdle = 180, kWateringRound = 26;
// Whether the player is still busy with it.
[[nodiscard]] inline bool wateringHolds(const std::optional<Watering> &w) {
	return w && (w->phase != WateringPhase::Ending || w->frame == 0);
}

// The escape point 693 sets (script-commands/600-699.md, Command 693): save section 6's record 4, a zone and a tile,
// with no warp and facing down. By the explainer's guess it is where Dig and the Escape Rope lead. A return point as
// 283 writes it to save section 6 + 0x3C (script-commands/200-299.md, Command 283): a zone, a warp, an x and a z tile
// and a facing, each kept as a u32 there.
// A return point's warp that is none, which play keeps as the save's 0xFFFFFFFF.
inline constexpr std::uint16_t kNoReturnWarp = 0xFFFF;
struct ReturnPoint {
	std::uint16_t zone = 0, warp = 0, x = 0, z = 0, facing = 0;
	bool operator==(const ReturnPoint &) const = default;
};

// The lift's floor box 285 opens (script-commands/200-299.md, Command 285): its tile x and y on background 3, and the
// variable and value it names.
struct FloorBox {
	std::uint8_t x = 0, y = 0;
	std::uint16_t variable = 0, value = 0;
	bool operator==(const FloorBox &) const = default;
};

// An effect of overlay 6 that 525 started (script-commands/500-599.md, Command 525): effect 0 or 4, and the frames
// since.
struct ScreenEffect {
	std::uint8_t kind = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const ScreenEffect &) const = default;
};
inline constexpr std::uint16_t kEffectZeroFrames = 423, kEffectFourFrames = 102;

struct EscapePoint {
	std::uint16_t zone = 0, x = 0, z = 0;
	bool operator==(const EscapePoint &) const = default;
};

// Where command 190 sends the player: a zone, a tile and a facing.
struct WarpTo {
	std::uint16_t zone = 0;
	std::uint16_t x = 0, z = 0;
	std::uint8_t facing = 0;
	bool operator==(const WarpTo &) const = default;
};

// Where the running scripts began, for play to put the player back if one is dropped after a warp (play.md, After an
// error): the tile, its height (20.12) and whether the player surfed; `warped` once a script's warp was made.
struct ScriptStart {
	WarpTo place;
	std::int32_t y = 0;
	bool surfing = false, warped = false;
	bool operator==(const ScriptStart &) const = default;
};

// What a dropped script leaves asleep until another zone is entered, so that it does not stop the player again at once
// (play.md, After an error): scripts a level script row starts, by number, and trainers by their event's index.
struct Refused {
	std::vector<std::uint16_t> scripts, trainers;
	bool operator==(const Refused &) const = default;
};

// A new destination zone for warp `index` of the zone (command 645).
struct WarpChange {
	std::uint8_t index = 0;
	std::uint16_t zone = 0;
	bool operator==(const WarpChange &) const = default;
};

// A new tile for a warp of the zone (script-commands/300-399.md, Command 394).
struct WarpMove {
	std::uint16_t index = 0;
	std::uint16_t x = 0;
	std::uint16_t z = 0;
	bool operator==(const WarpMove &) const = default;
};

// A person's new movement code, asked by 109 (script-commands/100-199.md, Command 109).
struct MovementSet {
	std::uint16_t id = 0;
	std::uint16_t code = 0;
	bool operator==(const MovementSet &) const = default;
};

// The in-game trades (script-commands/500-599.md, Commands 550-554; trade.md): how many records there are, what 403
// gives when the party screen is left with no member, and the frames from 553 to the next command: 30 to the demo, its
// 2825, and 74 back to the field.
inline constexpr std::uint8_t kTradeCount = 4;
inline constexpr std::uint8_t kPartySize = 6;
inline constexpr std::uint8_t kNoPartyPick = 0xFF;
// 187's naming screen (script-commands/100-199.md, Command 187): a nickname of at most kNicknameLength letters; its
// variable gets kNameWritten or kNameKept; the script goes on this many frames after the OK press that closes the
// screen.
inline constexpr std::size_t kNicknameLength = 10;
inline constexpr std::uint16_t kNameWritten = 0, kNameKept = 1;
inline constexpr std::uint16_t kNameWrittenFrames = 128, kNameKeptFrames = 127;
// From 187 until whoever runs the naming screen calls nameChosen.
struct Naming {
	std::uint8_t slot = 0;
	bool closed = false, written = false;
	// 625's screen (script-commands/600-699.md, Command 625): the stone's word, for the save, not a member's nickname.
	bool stoneWord = false;
	bool operator==(const Naming &) const = default;
};
// The word 625 keeps in save section 10 + 0x734 (script-commands/600-699.md, Commands 625 and 626): at most
// kStoneWordLength letters, then kNameEnd, in kStoneWordSlots codes.
inline constexpr std::size_t kStoneWordLength = 10, kStoneWordSlots = 11;
using StoneWord = std::array<std::uint16_t, kStoneWordSlots>;
inline constexpr std::uint16_t kTradeFrames = 30 + 2825 + 74;
inline constexpr std::size_t kTradeNameLength = 11;  // the longest name the demo is given, nickname or trainer's

// Save section 17's group records (script-commands/500-599.md, Command 541): the group's name and its leader's, the
// leader's gender, a byte 541 sets to kGroupVersion, an id and a word drawn from it. A record is in use when neither
// name starts with kGroupNameEnd.
inline constexpr std::size_t kGroupRecords = 6, kGroupNameLength = 8;
inline constexpr std::uint16_t kGroupNameEnd = 0xFFFF;
inline constexpr std::uint8_t kGroupVersion = 2;
using GroupText = std::array<std::uint16_t, kGroupNameLength>;
struct GroupRecord {
	GroupText group{}, leader{};
	std::uint8_t gender = 0, version = 0;
	std::uint32_t id = 0, word = 0;
	bool operator==(const GroupRecord &) const = default;
};
using GroupRecords = std::array<GroupRecord, kGroupRecords>;
constexpr bool groupInUse(const GroupRecord &g) { return g.group[0] != kGroupNameEnd && g.leader[0] != kGroupNameEnd; }
// A new game's records: none in use.
constexpr GroupRecords newGroupRecords() {
	GroupRecords out{};
	for (GroupRecord &g : out) {
		g.group[0] = g.leader[0] = kGroupNameEnd;
	}
	return out;
}

// One of the three sprites whose circles and flights draw the LCRNG in 763's third scene (script-commands/700-799.md,
// Command 763): its place in 4096ths of a pixel, its angles in degrees, and what it does next.
enum class LegendSpriteMode : std::uint8_t { Oval = 1, Flight = 2, Circle = 3 };  // the game's numbers
struct LegendSprite {
	std::int32_t x = 0, y = 0;
	LegendSpriteMode mode = LegendSpriteMode::Oval;
	std::uint16_t orbit = 0, angle = 0;
	std::uint8_t counter = 0;  // 0-2, what the next sizes are drawn modulo
	std::array<std::uint8_t, 2> size{1, 1};
	std::uint8_t target = 0;  // of the ten places
	bool operator==(const LegendSprite &) const = default;
};
// 763's scene while its screen is open, for play to run (sim::stepLegend): the part of its timeline, the frames into
// it, and once a message's last key is taken the frames since, up to the pass that sees the message over.
struct LegendRun {
	std::uint8_t part = 0;
	std::uint32_t frame = 0;
	std::uint8_t taken = 0;  // 0 until the key; then 1 on its frame, and up
	bool over = false;       // the part's message is over, and `frame` counts from then
	std::uint32_t spriteFrame = 0;  // frames since the sprites were placed; 0 before
	std::array<LegendSprite, 3> sprites{};
	bool operator==(const LegendRun &) const = default;
};

// 165's interview while its screen is open (script::interview, docs/re/script-commands/100-199.md, Command 165): where
// it is, the frames since, the topic, and the phrase screen's answer.
enum class InterviewPart : std::uint8_t {
	Opening, Topics, Question, FadeOut, Phrase, Back, FadeIn, Another, Thanks, MindChanged
};
inline constexpr std::size_t kInterviewParts = 10, kInterviewTopics = 4, kInterviewWords = 2;
inline constexpr std::uint16_t kLongestInterviewWait = 60;  // `frame` stops here, past every wait
struct InterviewRun {
	InterviewPart part = InterviewPart::Opening;
	std::uint8_t topic = 0;
	std::uint16_t frame = 0;
	bool confirmed = false;
	std::array<std::uint16_t, kInterviewWords> words{};
	bool operator==(const InterviewRun &) const = default;
};
// Its saved phrases, one a topic: the kind, the sentence and the two words (saves.md).
inline constexpr std::size_t kInterviewWordsAt = 2;
using InterviewPhrase = std::array<std::uint16_t, kInterviewWordsAt + kInterviewWords>;
using InterviewPhrases = std::array<InterviewPhrase, kInterviewTopics>;

// 634's trip to its view and back (script-commands/200-299.md, Commands 278 and 634): the tile in zone 164 it goes back
// to, and whether A or B was taken, after which `screenFrames` counts from the key.
struct LighthouseView {
	std::uint16_t x = 0, z = 0;
	bool keyTaken = false;
	bool operator==(const LighthouseView &) const = default;
};

// Save section 30, Geonet's (saves.md; script-commands/500-599.md, Command 517): the player's country (0 for none)
// and region, and the section's marks from + 7, kGeonetCountryMarks bytes a country from country 1, a 2-bit mark a
// region, four a byte, low bits first. Registering a place marks it kGeonetRegistered.
inline constexpr std::size_t kGeonetMarkBytes = 0x1000 - 7, kGeonetCountryMarks = 16, kGeonetMarksPerByte = 4;
inline constexpr std::uint8_t kGeonetRegistered = 3, kGeonetMarkBits = 2, kGeonetMarkMask = 3;
struct GeonetRecord {
	std::uint8_t country = 0, region = 0;
	std::vector<std::uint8_t> marks = std::vector<std::uint8_t>(kGeonetMarkBytes);
	bool operator==(const GeonetRecord &) const = default;
};

// 404's pick (script-commands/400-499.md, Commands 404 and 405): the slot the cursor starts on, the contest category
// (0-4) and the rank (0-4) a member needs in it, each the byte the game keeps. Members that are eggs, have no HP,
// know fewer than kContestMoves moves or hold fewer than `rank` of the category's ribbons may not enter.
struct ContestPick {
	std::uint8_t cursor = 0, category = 0, rank = 0;
	bool summary = false;  // the member was picked to see its summary (choosePartyMember), which 405 gives
	// 656's pick for the Day Care (party screen mode 18): no rank or category, the menu's first item the pick's word,
	// none for an egg; 657 gives the pick and the summary.
	bool dayCare = false;
	bool operator==(const ContestPick &) const = default;
};
inline constexpr std::size_t kContestMoves = 2;
// What the team pick's CONFIRM asks of the members picked, by the party screen's mode: 477's (0x11), the Battle Hall's
// (0x16) and the Castle's and Arcade's (0x17).
enum class TeamRule : std::uint8_t {
	Tower = 0,     // different species, and different items held
	Hall = 1,      // all of one species
	Facility = 2,  // different species
};
// The Frontier's team pick (477's case 30; 716, 722 and 729 in mode 4): `size` members to pick, none below `levelFloor`
// or above `levelCap`. Picks are party slots in the order picked; the screen's own SUMMARY stays inside it.
struct TeamPickAsk {
	std::uint8_t size = 0;
	std::uint8_t levelCap = 100;
	std::uint8_t levelFloor = 0;
	TeamRule rule = TeamRule::Tower;
	bool operator==(const TeamPickAsk &) const = default;
};
// What 404's screen checks of a member: whether it can fight (not an egg, HP not 0), its moves, and its ribbon word of
// fields 123-154 (section C + 0x18, kRibbonRuns' third), where category c's four ribbons are bits 4c to 4c + 3.
struct ContestEntrant {
	bool fit = false;
	std::array<std::uint16_t, 4> moves{};
	std::uint32_t ribbons = 0;
};
inline constexpr std::uint8_t kContestCategories = 5, kRibbonsPerCategory = 4;
// Whether the member may enter: fit, its moves before the first empty slot at least kContestMoves, and its ribbons in
// the category at least the rank (tools/harness/script_contest_pick.py).
constexpr bool mayEnter(const ContestPick &pick, const ContestEntrant &member) {
	std::size_t moves = 0;
	while (moves < member.moves.size() && member.moves[moves] != 0) {
		++moves;
	}
	const unsigned shift = static_cast<unsigned>(pick.category % kContestCategories) * kRibbonsPerCategory;
	const unsigned mask = (1U << kRibbonsPerCategory) - 1;
	const auto rank = std::popcount((member.ribbons >> shift) & mask);
	return member.fit && moves >= kContestMoves && rank >= pick.rank;
}

// The trade 553 asked for: the record and the party slot, then, once whoever keeps the party has made it, the two
// species and the names (character codes) the demo shows, and the frames since 553.
struct TradeDemo {
	std::uint8_t trade = 0;
	std::uint8_t slot = 0;
	bool made = false;
	std::uint16_t given = 0, received = 0;
	std::vector<std::uint16_t> nickname, trainerName;
	std::uint16_t frames = 0;
	bool operator==(const TradeDemo &) const = default;
};

// What 432, 420 and 424 ask of whoever keeps the party and the Day Care (script-commands/400-499.md, The Day Care):
// leave party member `index` in the first empty slot, take slot `index` back with its species into `variable`, or
// clear the waiting egg and the egg cycle's steps, give the waiting egg (425) and then clear them, or (798) clear
// party member `index`'s held Griseous Orb, which 798 put in the bag, and set its form to 0 if it is Rotom, Giratina
// or Shaymin.
enum class DayCareAction : std::uint8_t { Leave, TakeBack, Refuse, GiveEgg, ReturnOrb };
inline constexpr DayCareAction kLastDayCareAction = DayCareAction::ReturnOrb;
struct DayCareAsk {
	DayCareAction action = DayCareAction::Leave;
	std::uint16_t index = 0, variable = 0;
	bool operator==(const DayCareAsk &) const = default;
};
// A Day Care slot's Pokémon as the scripts read it: its species, its level with the experience it gained and the
// levels that adds.
struct DayCareMember {
	std::uint16_t species = 0;
	std::uint8_t level = 0, levelsGained = 0;
	std::uint8_t form = 0;
	bool operator==(const DayCareMember &) const = default;
};
inline constexpr std::size_t kDayCareSlots = 2;

// A Pokémon command 150 gives (script-commands/100-199.md, Command 150), or an egg 151 gives (Command 151), for whoever
// keeps the party to build and add.
struct Gift {
	std::uint16_t species = 0;
	std::uint8_t level = 0;  // 0 for an egg, whose level is the party keeper's
	std::uint16_t item = 0;
	std::optional<std::uint16_t> eggPlace{};  // an egg's: 2000 and 151's place
	bool operator==(const Gift &) const = default;
};

}  // namespace pt::script
