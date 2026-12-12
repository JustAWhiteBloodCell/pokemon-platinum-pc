#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

// What the game's running scripts read and change (docs/design/script-runner.md): one context per running script, the
// variables and the flags. Sizes are the bounds the game's own lookups check (docs/re/game-scripts.md).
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
};
inline constexpr Until kLastUntil = Until::Screen;
// A screen a command opens and waits on (script-commands/100-199.md, Commands 169, 170, 800 and 738).
// The screens the screen commands open (game-scripts.md, Screens).
enum class Screen : std::uint8_t {
	BallCapsules = 1,  // 169: left with B
	TownMapView = 2,  // 170: the Town Map to look at, left with B
	Overlay121 = 3,  // 800: not named; the runner ends it after kTimedScreenFrames
	CardPick = 4,  // 738: three cards to pick from; not left with A or B
	Phrase = 5,  // 782: a phrase of words to edit; CONFIRM writes 1 to `screenVariable`, quitting leaves its 0
	ContestRecord = 6,  // 278: the player's link contest record, left with A or B
	Unnamed634 = 7,  // 634: not named; left with A or B
	Geonet = 8,  // 517: text, then a menu, left with B
	PhraseInterview = 9,  // 165: questions answered with phrases; left when the player changes their mind with B
	Hatch = 10,  // 428: the party's first egg whose counter is 0 hatches, and the player may nickname it
	Autograph = 11,  // 299: an autograph drawn by touch, saved at block 0 + 0x5BA8 when the player confirms it
	Legend = 12,  // 763: pages of text over a scene, an app of its own (overlay 100), left at its last page with A
	GameClear = 13,  // 176: the Hall of Fame entry, the save, the credits, then the title; never left to the script
};
inline constexpr Screen kLastScreen = Screen::GameClear;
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
inline constexpr std::uint16_t kRotom = 479;
inline constexpr std::uint8_t kRotomForms = 6;

// The rows 774's list shows at most (script-commands/700-799.md, Command 774).
inline constexpr std::uint8_t kListRows = 8;

// Save section 23's Battle Frontier records (u16 record id n at + 2n, saves.md) and bits that 709, 721, 725 and 732
// write (script-commands/700-799.md, Commands 709 and 721, Commands 725 and 732). A set bit of `records` makes the
// record 0, of `ones` 1, whatever the save held; a set bit of the four bytes clears that bit.
inline constexpr std::size_t kFrontierRecordIds = 100;
struct FrontierClears {
	using RecordBits = std::array<std::uint8_t, (kFrontierRecordIds + 7) / 8>;  // bit n: record id n
	RecordBits records{};
	RecordBits ones{};
	std::uint8_t factory = 0;  // bits of section 23 + 0x1618
	std::uint8_t hall = 0;  // bits of section 23 + 0x161C
	std::uint8_t castle = 0;  // bits of section 23 + 0x1620
	std::uint8_t arcade = 0;  // bits of section 23 + 0x1624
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
inline constexpr std::size_t kPeopleShown = 32;
// The roaming Pokémon 540 starts (script-commands/500-599.md, Command 540): save section 25 keeps a record for each.
inline constexpr std::uint8_t kRoamers = 6;
// The berries 387 plants (script-commands/300-399.md, Command 387): items kFirstBerryItem on, berry 1 the first.
inline constexpr std::uint16_t kFirstBerryItem = 149;
inline constexpr std::uint8_t kBerries = 64;
// 388's modes, and the frames mode 0 holds the script (script-commands/300-399.md, Command 388).
inline constexpr std::uint8_t kTreePoseCrouch = 0, kTreePoseUsual = 1;
inline constexpr std::uint16_t kTreePoseFrames = 185;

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

// An effect of overlay 6 that 525 started (script-commands/500-599.md, Command 525): effect 0 or 4, and the frames since.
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
	bool operator==(const Naming &) const = default;
};
inline constexpr std::uint16_t kTradeFrames = 30 + 2825 + 74;
inline constexpr std::size_t kTradeNameLength = 11;  // the longest name the demo is given, nickname or trainer's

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

// A Pokémon command 150 gives (script-commands/100-199.md, Command 150), or an egg 151 gives (Command 151), for whoever
// keeps the party to build and add.
struct Gift {
	std::uint16_t species = 0;
	std::uint8_t level = 0;  // 0 for an egg, whose level is the party keeper's
	std::uint16_t item = 0;
	std::optional<std::uint16_t> eggPlace{};  // an egg's: 2000 and 151's place
	bool operator==(const Gift &) const = default;
};

// 776 makes the hidden stand-in that special object 0xF1 names, on a tile; 777 deletes it (script-commands/700-799.md,
// Commands 776 and 777). 102 makes it with the camera on it, and 103 deletes it with the camera back on the player
// (Commands 102 and 103).
struct StandInChange {
	bool made = false;
	std::uint16_t x = 0, z = 0;
	bool camera = false;
	bool operator==(const StandInChange &) const = default;
};
inline constexpr std::uint16_t kStandInObject = 0xF1;
// The people 817 raises, and how high, in tiles (script-commands/800-899.md, Commands 817 and 818).
inline constexpr std::array<std::uint16_t, 2> kRaisedIds{0x20, 2};
inline constexpr std::int32_t kRaisedTiles = 9;
// The object id that names the player in movement and placement commands.
inline constexpr std::uint16_t kPlayerObject = 0xFF;
// The ways an object faces, and the badges a save holds.
// The bike's music, which getting on plays and keeps over the zone's (script-commands/200-299.md, Command 200).
inline constexpr std::uint16_t kBikeMusic = 0x480;
inline constexpr std::uint16_t kFacings = 4, kBadges = 8, kLastSpecies = 493;
// The warps 645 changes, the zone's first.
inline constexpr std::uint8_t kWarpsChanged = 4;
// The Pokétch's apps the game keeps, and the frames 305 holds its script while the touch screen changes
// (script-commands/300-399.md, Commands 305-308).
inline constexpr std::uint16_t kWatchAppCount = 25, kWatchFrames = 18;
// `ScriptState::watch`'s bits: the Pokétch is given; app `kWatchAppMarked` is added.
inline constexpr std::uint8_t kWatchGiven = 1, kWatchAppMarkedBit = 2;
inline constexpr std::uint16_t kWatchAppMarked = 3;
// 154's answer when no party member knows the move (script-commands/100-199.md, Commands 154, 214 and 197).
inline constexpr std::uint16_t kNoMember = 6;
// The field-move cut-in 197 starts: the party slot shown and its species (0 for an egg), and frames since it started.
struct CutIn {
	std::uint8_t slot = 0;
	std::uint16_t species = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const CutIn &) const = default;
};
// 197 holds its script `kCutInFrames` frames, and the cut-in asks for the Pokémon's cry `kCutInCryFrame` frames in.
inline constexpr std::uint16_t kCutInFrames = 122, kCutInCryFrame = 73;
// Which field move a Mount plays.
enum class MountKind : std::uint8_t { Surf = 0, Climb = 1, Waterfall = 2 };
// 192's Surf, 191's Rock Climb or 193's Waterfall (script-commands/100-199.md, Commands 191, 192 and 193): the party
// slot and its species, and frames since the command. The cut-in starts `kMountCutInFrame` frames in. Surf: the field
// puts the player on the water from `kMountRideFrame`, and the script goes on after `kMountFrames`. Rock Climb: the
// field starts the climb at `kMountRideFrame` and drops the mount when it ends. Waterfall: at `kWaterfallFrames` the
// field carries the player over the waterfall and the script goes on.
struct Mount {
	std::uint8_t slot = 0;
	std::uint16_t species = 0;
	std::uint16_t elapsed = 0;
	MountKind kind = MountKind::Surf;
	bool operator==(const Mount &) const = default;
};
inline constexpr std::uint16_t kMountCutInFrame = 2, kMountRideFrame = 125, kMountFrames = 143, kWaterfallFrames = 316;
// By MountKind: the frame the field is asked for the ride, and the frame the script goes on (none: the field ends it).
inline constexpr std::array<std::uint16_t, 3> kMountAsks{kMountRideFrame, kMountRideFrame, kWaterfallFrames};
inline constexpr std::array<std::optional<std::uint16_t>, 3> kMountEnds{kMountFrames, std::nullopt, kWaterfallFrames};
// The break 670 starts (script-commands/600-699.md, Command 670): its kind (0 Cut, 1 Rock Smash, 2 file 215's), the
// variable it sets to 1 `kBreakFrames` frames after 670, and frames since it started.
struct Break {
	std::uint8_t kind = 0;
	std::uint16_t variable = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const Break &) const = default;
};
inline constexpr std::uint16_t kBreakFrames = 92;
inline constexpr std::uint8_t breakKinds = 3;

// A person's own movement paused (98) or let go on (99) (script-commands/000-099.md, Commands 98 and 99).
struct PauseSet {
	std::uint16_t id = 0;
	bool paused = false;
	bool operator==(const PauseSet &) const = default;
};

// Whether a person (by local id) stays when the player walks into another zone, as command 108 sets it.
struct KeepSet {
	std::uint16_t id = 0;
	bool kept = false;
	bool operator==(const KeepSet &) const = default;
};

// A door a script set up with 360 (script-commands/300-399.md, Commands 360-364), by its tag, for 363 and 364 to open
// and close.
struct Door {
	std::uint8_t tag = 0;
	std::uint16_t x = 0, z = 0;  // the tile 360 named
	std::uint16_t model = 0;  // of the prop found
	std::uint8_t animation = 0;  // `kDoorOpens`, `kDoorCloses`, or `kDoorStill` before either
	std::uint16_t elapsed = 0;  // frames since the animation started, up to `kDoorFrames`
	bool operator==(const Door &) const = default;
};
inline constexpr std::uint8_t kDoorOpens = 0, kDoorCloses = 1, kDoorStill = 0xFF;
// The sound a door's open (animation 0) or close makes, by the door's model (script-commands/300-399.md, Commands
// 360-364).
inline std::optional<std::uint16_t> doorSound(std::uint16_t model, std::uint8_t animation) {
	constexpr std::array<std::uint16_t, 6> kHeavy{70, 75, 298, 427, 456, 484};
	constexpr std::uint16_t kSliding = 442;
	constexpr std::uint16_t kHeavyOpens = 1544, kSlidingOpens = 1492, kOpens = 1541, kCloses = 1543;
	const bool isHeavy = std::ranges::contains(kHeavy, model);
	if (animation == kDoorOpens) {
		return isHeavy ? kHeavyOpens : model == kSliding ? kSlidingOpens : kOpens;
	}
	if (isHeavy || model == kSliding) {
		return std::nullopt;
	}
	return kCloses;
}
inline constexpr std::size_t kMostDoors = 16;
// The animation of a zone's prop of model 0x1F2 that 572 started (script-commands/500-599.md, Command 572), for whoever
// draws it and plays its sounds: the animation (0 or 1), the set the command named (the rounds of its poses), and the
// frames since it started, up to `propAnimationFrames(set)`, when it ends.
struct PropAnimation {
	std::uint8_t animation = 0, set = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const PropAnimation &) const = default;
};
// The sounds the animation asks for, and the frames after 572 they start on; each round of poses takes
// kPropRoundFrames (script-commands/500-599.md, Command 572).
inline constexpr std::uint16_t kPropStartSound = 0x612, kPropStartFrame = 4;
inline constexpr std::uint16_t kPropEndSound = 0x5F1, kPropRoundFrames = 62, kPropEndAfterRounds = 2;
// After the end sound starts, the animation runs this many frames more.
inline constexpr std::uint16_t kPropEndSoundFrames = 66;
constexpr std::uint16_t propEndFrame(std::uint8_t set) {
	return static_cast<std::uint16_t>(kPropEndAfterRounds + kPropRoundFrames * set);
}
constexpr std::uint16_t propAnimationFrames(std::uint8_t set) {
	return static_cast<std::uint16_t>(propEndFrame(set) + kPropEndSoundFrames);
}
// The looping animation of a zone's prop that 606 started (script-commands/600-699.md, Commands 606 and 607), for
// whoever draws it: the frames since 606, and whether 607 has parked it at the end of a round.
struct PropRounds {
	std::uint16_t elapsed = 0;
	bool parked = false;
	// The zone 606 ran in; entering another ends the rounds (`sim::FieldWorld::entered`). None where no field was
	// given.
	std::optional<std::uint16_t> zone;
	bool operator==(const PropRounds &) const = default;
};
// Its first round ends this many frames after 606, each later one this many after the last; 607 goes on at the end
// of the first round at least kPropRoundMargin frames off, or after kPropParkedFrames once the animation is parked.
inline constexpr std::uint16_t kPropFirstRound = 131, kPropRound = 122, kPropRoundMargin = 8, kPropParkedFrames = 6;
// A Great Marsh visit (script-commands/500-599.md, Commands 514 and 795): save section 6's balls left (+ 0x98) and steps
// (+ 0x96), and the 8-byte record at save section 27 + 0xB80, whose byte `kMarshVisiting` 514 sets as a visit starts
// and whose byte `kMarshCatches` counts the visit's catches.
struct Marsh {
	std::uint16_t balls = 0, steps = 0;
	std::array<std::uint8_t, 8> record{};
	bool operator==(const Marsh &) const = default;
};
inline constexpr std::uint16_t kMarshBalls = 30, kMarshFlag = 0x967;  // a visit's balls; the flag set during a visit
inline constexpr std::size_t kMarshVisiting = 0, kMarshCatches = 7;
// Frames a door's animation takes (script-commands/300-399.md, Commands 360-364; O79).
inline constexpr std::uint16_t kDoorFrames = 13;

// A sound player's volume asked for by 643 (script-commands/600-699.md, Command 643): the player that plays the sequence.
struct SequenceVolume {
	std::uint16_t sequence = 0;
	std::uint8_t volume = 0;
	bool operator==(const SequenceVolume &) const = default;
};
inline constexpr std::uint8_t kMaxSequenceVolume = 127;

inline constexpr std::array<std::uint16_t, 6> kGroup1Kinds{2, 7, 11, 13, 14, 19};

// A Pokémon's name in the game's character codes (saves.md, Party entry, C +0x00): 10 characters and kNameEnd after
// the last.
inline constexpr std::size_t kPokemonNameSlots = 11;
inline constexpr std::uint16_t kNameEnd = 0xFFFF;

// An entry of save section 27's groups 1 and 2 (script-commands/500-599.md, Commands 566 and 568).
struct Record {
	std::uint8_t kind = 0;  // 0: empty
	std::uint8_t count = 0;
	std::array<std::uint8_t, 4> date{};  // weekday, day, month, year - 2000
	std::uint16_t value = 0;
	std::uint8_t place = 0;
	// A party member's, for kind 10 (696; value is its species): its gender, language and game, and its name.
	std::uint8_t gender = 0, language = 0, version = 0;
	std::array<std::uint16_t, kPokemonNameSlots> name{};

	bool operator==(const Record &) const = default;
};

// 188's colours: white, and keep the last fade's colour; any other is black (script-commands/100-199.md, Command 188).
inline constexpr std::uint16_t kFadeWhite = 0x7FFF, kFadeKeepColour = 0xFFFF;
// 188's kinds: to the colour, and back from it.
inline constexpr std::uint16_t kFadeOut = 0, kFadeIn = 1;

struct Fade {
	bool in = false;  // from the colour back to the picture; else to the colour
	bool white = false;  // else black
	std::uint16_t steps = 1;
	std::uint16_t stepFrames = 1;
	std::uint32_t elapsed = 0;  // frames since 188, up to `fadeFrames`
	bool operator==(const Fade &) const = default;
};
// 571 lets the script go on this many frames after it, and this many more for each ball.
inline constexpr std::uint16_t kHealMachineFrames = 180, kHealMachineBallFrames = 34;
// 189 lets the script go on this many frames after the fade's last step.
inline constexpr std::uint32_t kFadeTail = 3;
// The frames from 188 until 189 lets the script go on.
inline constexpr std::uint32_t fadeFrames(const Fade &f) { return 2u * f.steps * f.stepFrames + kFadeTail; }

// The game's sound players (the archive's players 0-7) and their clock (docs/re/sound.md, Length).
inline constexpr std::size_t kSoundPlayers = 8;
inline constexpr std::uint8_t kJinglePlayer = 2, kCryPlayer = 0;
// A sequence's first update comes this many updates after the frame that asks for it.
inline constexpr std::uint32_t kSoundStartUpdates = 2;
// Updates left for a sequence that never ends.
inline constexpr std::uint32_t kEndless = 0xFFFFFFFF;
// 75 and 79 let the script go on this many frames after the frame the player goes quiet, or after themselves when it
// already is; 79 then 2 frames more for each count of 78's countdown.
inline constexpr std::uint32_t kSoundTail = 2, kQuietSoundFrames = 3;
inline constexpr std::uint8_t kJingleCountdown = 15;
inline constexpr std::uint32_t kJingleCountFrames = 2;
// A party's slots.
inline constexpr std::uint16_t kPartySlots = 6;

// The current music's volume fade (script-commands/000-099.md, Command 84): from and to (0-127), over `ticks` sound
// ticks, every other frame, `left` of them still to come.
struct VolumeFade {
	std::uint8_t from = 127;
	std::uint8_t to = 127;
	std::uint16_t ticks = 0;
	std::uint16_t left = 0;
	bool operator==(const VolumeFade &) const = default;
};
inline constexpr std::uint8_t fullVolume = 127;
inline constexpr std::size_t kSpecialSlotSize = 0x24;
// The Fashion Case (script-commands/400-499.md, Commands 466 and 469): accessory counts by id, at most `kAccessoryMax`,
// for ids below `kAccessoryIds` (466 ignores ids up to `kAccessoryLimit` and refuses the rest); and by backdrop id the
// order it was got in, or `kBackdropNotOwned`.
inline constexpr std::size_t kAccessoryIds = 61, kAccessoryLimit = 100, kBackdropCount = 18;
inline constexpr std::uint8_t kAccessoryMax = 9, kBackdropNotOwned = 0x12;
// The trainer score's cap (script-commands/600-699.md, Command 608).
inline constexpr std::uint32_t kScoreMax = 99'999'999;
// A timed run of 595 (script-commands/500-599.md, Command 595): its flag, the score event its end adds, and the seconds
// past which its bonus is 0. Seconds are whole: frames x kCyclesAFrame / kArm9Clock, as the game's tick count gives
// them.
inline constexpr std::uint16_t kTimedRunFlag = 0x979, kTimedRunEvent = 17;
inline constexpr std::uint16_t kTimedRunSeconds = 1000, kTimeBonusPerSecond = 2;
inline constexpr std::uint64_t kCyclesAFrame = 560'190, kArm9Clock = 33'513'982;
// The marks 624 writes into variables kFirstMarkVariable + V, V 0-3 (script-commands/600-699.md, Command 624; the
// ARM9's table at 0x020EFA74).
inline constexpr std::uint16_t kFirstMarkVariable = 0x4036;
inline constexpr std::array<std::uint16_t, 4> kEventMarks{520, 553, 786, 4136};
// The game record that holds the trainer score; ScriptState keeps it in `score`, and a save stores it here.
inline constexpr std::size_t kScoreRecord = 1;
// The game records (trainer-card.md, Records; script-commands/400-499.md, Command 485): ids below kWideRecords are u32,
// the rest u16, and each stops at one of two caps by a flag in the ARM9 code (`recordCaps`).
inline constexpr std::size_t kRecordCount = 0x94, kWideRecords = 0x47;
// The weather effects the field can draw, 0 to this less 1 (script-commands/700-799.md, Command 717).
inline constexpr std::uint8_t kWeatherEffects = 0x1F;
// Two saved flags the scripts read and set (script-commands/300-399.md, Commands 352, 353 and 354; Commands 358 and
// 359), by the explainer's reading (`likely`): kCompanionFlag is set while a partner trainer walks with the player, and
// kFameFlag once the player has entered the Hall of Fame (sim::field and sim::card name them the same).
inline constexpr std::uint16_t kCompanionFlag = 0x961, kFameFlag = 0x964;
// The Pastoria Gym's water levels, 0 to this less 1, and the level 367 sets (script-commands/300-399.md, Command 367).
inline constexpr std::uint8_t kWaterLevels = 3, kStartingWaterLevel = 1;
// The Great Marsh tram's stops (script-commands/500-599.md, Commands 526 and 528): 0 to 2, and the stop 526 sets it at.
inline constexpr std::uint8_t kTramStops = 3, kStartingTramStop = 2;
// A ride 527 asks the field for (script-commands/500-599.md, Command 527): the tram goes from one stop to the next, by
// itself or with the player aboard.
struct TramRide {
	std::uint8_t from = 0, to = 0;
	bool aboard = false;
	bool operator==(const TramRide &) const = default;
};
// A trip 573 asks the field for (script-commands/500-599.md, Command 573): its kind, 0-3, then where it leaves the
// player: a zone, a tile and a facing. Kinds 2 and 3 move a prop of the zone with the player; 0 and 1 move none.
inline constexpr std::uint8_t kSailKinds = 4;
struct Sail {
	std::uint8_t kind = 0, facing = 0;
	std::uint16_t zone = 0, x = 0, z = 0;
	bool operator==(const Sail &) const = default;
};
// Asked by 808 (script-commands/800-899.md, Command 808): how each Giratina in the party takes its form, by its held
// item (form 1 with item kFormItem, else 0) or form 1 whatever it holds.
enum class GiratinaForms : std::uint8_t { ByItem, Other };
inline constexpr std::uint8_t kLastGiratinaForms = static_cast<std::uint8_t>(GiratinaForms::Other);
inline constexpr std::uint16_t kGiratina = 487, kFormItem = 112;
// The species 811 looks for in the party (script-commands/800-899.md, Command 811).
inline constexpr std::uint16_t kEventSpecies = 486;
// The walkways of zones 154-156 (script-commands/300-399.md, Commands 373 and 374): the room 373 names, 0 to 2, and the
// walkways' rotation, a quarter turn a step, 0 to 3. 374 turns them by a kind of turn (a quarter on, a quarter back,
// a half) with sound kWalkwayTurnSound, and its script waits while the turn lasts: kQuarterTurnFrames, or
// kHalfTurnFrames for the half turn.
inline constexpr std::uint8_t kWalkwayRooms = 3, kRotations = 4, kWalkwayTurns = 3, kHalfTurn = 2;
inline constexpr std::uint16_t kQuarterTurnFrames = 34, kHalfTurnFrames = 66, kWalkwayTurnSound = 0x63F;
inline constexpr std::uint16_t walkwayTurnFrames(std::uint8_t kind) {
	return kind == kHalfTurn ? kHalfTurnFrames : kQuarterTurnFrames;
}
// A turn 374 started: its kind and the frames since, for whoever draws the walkways; gone once its frames are over.
struct WalkwayTurn {
	std::uint8_t kind = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const WalkwayTurn &) const = default;
};
struct Walkways {
	std::uint8_t room = 0, rotation = 0;
	std::optional<WalkwayTurn> turn = {};
	bool operator==(const Walkways &) const = default;
};
// The Pastoria Gym's switches' models, by the level each sets (script-commands/300-399.md, Command 368).
inline constexpr std::array<std::uint32_t, kWaterLevels> kWaterSwitches{0xF1, 0xF0, 0xEF};
// The rows of the game's lift table (script-commands/600-699.md, Commands 603 and 604) and a lift's floors.
inline constexpr std::uint8_t kLiftRows = 9, kLiftFloors = 2;
// The lifts of 603 and 604 (script-commands/600-699.md, Commands 603 and 604), a row of the game's table each: the
// zone, the arrival z that puts the lift at floor 0, its height at each floor in whole units, and whether it is the
// League's, which goes up only and twice as fast.
struct LiftRow {
	std::uint16_t zone, belowZ;
	std::array<std::uint16_t, kLiftFloors> height;
	bool league;
};
inline constexpr std::array<LiftRow, kLiftRows> kLifts{{{291, 26, {16, 144}, false},
														{293, 48, {16, 144}, false},
														{294, 15, {16, 144}, false},
														{176, 15, {0, 160}, true},
														{178, 15, {0, 80}, true},
														{180, 15, {0, 80}, true},
														{182, 15, {0, 80}, true},
														{184, 23, {0, 80}, true},
														{185, 18, {0, 240}, true}}};
inline constexpr std::uint32_t kWideCap = 999'999, kWideLargerCap = 999'999'999, kNarrowCap = 9'999,
							   kNarrowLargerCap = 65'535;
// The volume now, on a straight line from `from` to `to` (O72).
[[nodiscard]] constexpr std::uint8_t volumeNow(const VolumeFade &f) {
	if (f.left == 0 || f.ticks == 0) {
		return f.to;
	}
	return static_cast<std::uint8_t>(f.to + (f.from - f.to) * f.left / f.ticks);
}

// A change a script made to the bag: 123 gives `n` of the item, 124 takes them (script-commands/100-199.md, Commands
// 123 and 124).
struct ItemChange {
	std::uint16_t item = 0;
	std::uint16_t n = 0;
	bool take = false;
	bool operator==(const ItemChange &) const = default;
};

// A change a script made to the seal case: 148 gives `n` of seal `seal` (1-80), or takes them when `n` is below 0
// (script-commands/100-199.md, Command 148). kSealKinds is how many seal ids there are.
inline constexpr std::size_t kSealKinds = 80;
struct SealChange {
	std::uint8_t seal = 0;
	std::int16_t n = 0;
	bool operator==(const SealChange &) const = default;
};

// A trainer battle asked for by 229, 239 or 672: trainer numbers, 0 for none. The game's setup takes the battle's kind
// from them (one enemy, the same enemy twice, two enemies, with a partner; game-scripts.md). How a battle ended
// (script-commands/200-299.md, Commands 236 and 237): 4 after a catch and 5 after running, by engine-core's
// tools/harness/view_battle_caught.py.
namespace battleEnd {
inline constexpr std::uint32_t kWon = 1, kLost = 2, kDraw = 3, kCaught = 4, kRan = 5;
}

// The trainer 239 battles, the first of the archive.
inline constexpr std::uint16_t kFirstTrainer = 1;

struct BattleRequest {
	std::uint16_t enemy1 = 0;
	std::uint16_t partner = 0;
	std::uint16_t enemy2 = 0;
	// 701's wild Pokémon (script-commands/700-799.md, Command 701), with no trainer: its species and level; 0 for a
	// trainer battle.
	std::uint16_t wildSpecies = 0;
	std::uint8_t wildLevel = 0;
	bool operator==(const BattleRequest &) const = default;
};

// A message asked for by command 44: message `index` of bank `bank` (a member of pl_msg.narc).
// The bank of pl_msg.narc that holds the trainers' lines (command 230).
inline constexpr std::uint16_t kTrainerBank = 0x269;

struct Message {
	std::uint16_t bank = 0;
	std::uint16_t index = 0;
	// 621 prints it in other glyphs, read off the screen as the Unown's (script-commands/600-699.md, Command 621).
	bool otherGlyphs = false;
	// 43 prints it whole at once, and the script goes on without waiting (script-commands/000-099.md, Command 43).
	bool atOnce = false;
	bool operator==(const Message &) const = default;
};

// What a message buffer holds, for the box to put into the message's text (commands 205-207).
enum class Text : std::uint8_t {
	None = 0,
	PlayerName = 1,  // 205
	RivalName = 2,  // 206: the save's other name (saves.md)
	ItemName = 3,  // 209: the item's name, message bank 392, entry the buffer's value
	ItemWithArticle = 4,  // 828: the item's name after "a" or "an", message bank 393, entry the buffer's value
	MachineMove = 5,  // 211: the name of the move the TM or HM item (the buffer's value) teaches, message bank 647
	PocketName = 6,  // 210: the name of bag pocket 0-7 (the buffer's value), message bank 396
	OtherName = 7,  // 207: the other character's name, message bank 553, entry the buffer's value
	SpeciesName = 8,  // 220: a species' name, message bank 412, entry the species (the buffer's value)
	Number = 9,  // 213: the buffer's value in decimal digits, the font's digit codes, with no leading zeros
	MemberName = 10,  // 214: the nickname of the party member in slot `the buffer's value`
	ClassWithArticle = 11,  // 217, 340, 836: a trainer class's name after "a" or "an", message bank 620
	AccessoryName = 12,  // 609: an accessory's name, message bank 386, entry the buffer's value
	AppName = 13,  // 215: message bank 457, entry the buffer's value (a Pokétch app's name: guess)
	FloorName = 14,  // 839: a floor's name, message bank 361, entry the buffer's value (121 or 116-120)
	AccessoryWithArticle = 15,  // 835: an accessory's name after "a" or "an", message bank 387, entry the value
	PaddedNumber = 16,  // 757: the buffer's `BufferNumber`, its digits padded to its count
	BackdropName = 17,  // 627: a dress-up backdrop's name, message bank 388, entry the buffer's value
	TrendyWord = 18,  // 637: a trendy word, message bank 444, entry the buffer's value
};
inline constexpr Text kLastText = Text::TrendyWord;
// How 757 fills a number's place to its count of digits (script-commands/700-799.md, Command 757): with nothing, with
// the font's space or with its '0'.
enum class NumberPad : std::uint8_t { None, Spaces, Zeros };
inline constexpr NumberPad kLastNumberPad = NumberPad::Zeros;
// A number 757 put in a message buffer: the value, at most `digits` decimal digits, padded before them by `pad`.
struct BufferNumber {
	std::uint32_t value = 0;
	std::uint8_t digits = 0;
	NumberPad pad = NumberPad::None;
	bool operator==(const BufferNumber &) const = default;
};
inline constexpr std::uint16_t itemNameBank = 392, itemWithArticleBank = 393, pocketNameBank = 396, moveNameBank = 647,
							   otherNameBank = 553, speciesNameBank = 412,
							   classWithArticleBank = 620, accessoryNameBank = 386, appNameBank = 457,
							   floorNameBank = 361, accessoryWithArticleBank = 387, backdropNameBank = 388,
							   trendyWordBank = 444;
// The message bank whose entry, the buffer's value, a buffer of `kind` names; none for the kinds built otherwise.
[[nodiscard]] constexpr std::optional<std::uint16_t> textBank(Text kind) {
	switch (kind) {
	case Text::ItemName: return itemNameBank;
	case Text::ItemWithArticle: return itemWithArticleBank;
	case Text::PocketName: return pocketNameBank;
	case Text::OtherName: return otherNameBank;
	case Text::SpeciesName: return speciesNameBank;
	case Text::MachineMove: return moveNameBank;
	case Text::ClassWithArticle: return classWithArticleBank;
	case Text::AccessoryName: return accessoryNameBank;
	case Text::AppName: return appNameBank;
	case Text::FloorName: return floorNameBank;
	case Text::AccessoryWithArticle: return accessoryWithArticleBank;
	case Text::BackdropName: return backdropNameBank;
	case Text::TrendyWord: return trendyWordBank;
	default: return std::nullopt;
	}
}
// The scripts name buffers 0-4; the game's own count is not known.
inline constexpr std::size_t bufferCount = 8;

// One entry of a movement list (command 94): an action and how many times it repeats.
struct MoveStep {
	std::uint16_t action = 0;
	std::uint16_t count = 0;
	bool operator==(const MoveStep &) const = default;
};

// A movement list for the field to play on an object: a person by local id, or the player (255).
struct MoveRequest {
	std::uint16_t object = 0;
	std::vector<MoveStep> steps;
	bool operator==(const MoveRequest &) const = default;
};

// What a comparison left for jump-if and call-if: the first value against the second.
enum class Compare : std::uint8_t { Less = 0, Equal = 1, Greater = 2 };

struct Context {
	std::uint16_t file = 0;  // member of scr_seq.narc
	std::uint16_t messages = 0;  // member of pl_msg.narc
	std::uint16_t entry = 0;
	std::uint32_t position = 0;  // of the next command, in the file
	std::vector<std::uint32_t> stack;  // return positions, at most kCallDepth
	Compare compare = Compare::Less;
	std::uint16_t wait = 0;  // frames before this context runs again
	Until until = Until::Frames;  // and then what it waits for
	std::uint16_t answer = 0;  // the variable a Leave, Page or Choice wait writes, or a Count wait lowers

	bool operator==(const Context &) const = default;
};

struct ScriptState {
	std::array<std::uint16_t, savedCount> saved{};
	std::array<std::uint16_t, kTemporaryCount> temporary{};
	std::array<std::uint8_t, savedFlagCount / 8> flags{};
	std::array<std::uint8_t, kTemporaryFlagCount / 8> temporaryFlags{};
	std::vector<Context> contexts;
	// Sounds the scripts asked for (command 73), in order, until whoever plays them takes them.
	std::vector<std::uint16_t> sounds;
	// Sounds the scripts asked to stop (command 74), in order, until whoever plays them takes them (play, in
	// Game::heard).
	std::vector<std::uint16_t> soundsStopped;
	// Cries the scripts asked for (command 76), by species, until whoever plays them takes them.
	std::vector<std::uint16_t> cries;
	// Asked by 824: person 0xF is lifted to a height set by their tile x; the field makes it and clears this.
	bool lift = false;
	// Asked by 817: the people with ids `kRaisedIds` go up to `kRaisedTiles`; the field makes it and clears this.
	bool raise = false;
	// Asked by 391, in order; the field makes them and clears this.
	std::vector<Placement> placements;
	// Asked by 396, in order; the field makes them and clears this.
	std::vector<Turn> turns;
	// Asked by 390, in order; the field keeps them for the zone and clears this.
	std::vector<TemplateMove> templateMoves;
	// Asked by 100, in order; the field places them and clears this.
	std::vector<Addition> additions;
	// Asked by 785 and 786, in order; the field makes the changes and clears this. Nothing does yet (O131).
	std::vector<ListedPerson> listedPeople;
	// Asked by 433 and 434, in order; the field shows or hides each person in drawing and clears this.
	std::vector<PersonShown> peopleShown;
	// Asked by 693; the field keeps it as its escape point and clears this.
	std::optional<EscapePoint> escapePoint;
	// Asked by 540, in order: the roaming Pokémon (0 to kRoamers - 1) to start, for whoever keeps the save to make
	// and place, and clear this. Play makes none yet (O148).
	std::vector<std::uint8_t> roamersStarted;
	// Asked by 387, in order: the berry (1 to kBerries) to plant in the tree the script runs for, for whoever keeps
	// the save to plant and clear this. Play plants none yet (O150).
	std::vector<std::uint8_t> berriesPlanted;
	// Asked by 388, for whoever draws the player to take and clear: `kTreePoseCrouch` (the pose at a berry tree, held
	// `kTreePoseFrames`) or `kTreePoseUsual` (back to the form for walking, the bicycle or surfing). Play shows neither
	// yet (O152).
	std::optional<std::uint8_t> treePose;
	// Opened by the screen commands (game-scripts.md, Screens); whoever runs the screen clears this when it is left,
	// and the script goes on. Play runs none of them yet (O153).
	std::optional<Screen> screen;
	// Frames since `screen` opened, counted while it is open, for whoever draws it.
	std::uint16_t screenFrames = 0;
	// The variable 782's phrase screen answers in, 0 for none (script-commands/700-799.md, Command 782).
	std::uint16_t screenVariable = 0;
	// Set by 574 mode 4: whoever keeps the save gives the first waiting Mystery Gift, marks its slot received and
	// clears this. Play gives none yet (O154).
	bool mysteryGiftGiven = false;
	// Asked by 283: whoever keeps the save writes it as save section 6's return point and clears this; play keeps it as
	// the field's return point (sim::FieldState::returnPoint).
	std::optional<ReturnPoint> returnPoint;
	// Opened by 285, for whoever draws the field to show; play draws the box and closes it when its variable reads
	// 0xFFFF.
	std::optional<FloorBox> floorBox;
	// Asked by 645, in order; the field keeps them for the zone and clears this.
	std::vector<WarpChange> warpChanges;
	// Asked by 394, in order; the field keeps them for the zone and clears this.
	std::vector<WarpMove> warpMoves;
	// Asked by 108, in order; the field marks the people and clears this.
	std::vector<KeepSet> keeps;
	// Asked by 395 (a sign's index and its new tile, as 394's), in order; the field keeps them for the zone and clears
	// this.
	std::vector<WarpMove> signMoves;
	// The doors 360 set up, at most `kMostDoors`, until 362 frees them, for whoever draws them.
	std::vector<Door> doors;
	// The field generator's state after 645's draws, for whoever keeps the generator to take; later draws in the same
	// step go on from it.
	std::optional<std::uint32_t> fieldSeed;
	// Local ids of people 101 removed, for the field to take away.
	std::vector<std::uint16_t> removed;
	// 98's and 99's changes, in order, for the field to apply.
	std::vector<PauseSet> pauses;
	// 776's and 777's changes, in order, until the field takes them; and whether a stand-in is made, for 94 and 777.
	std::vector<StandInChange> standIns;
	bool standIn = false;
	// The Pokétch, save section 5's first bytes (script-commands/300-399.md, Commands 305-308): `watch` holds
	// `kWatchGiven` (305) and `kWatchAppMarkedBit`; bit N of `watchApps` app N is added (307). A new game has app 0.
	std::uint8_t watch = 0;
	std::uint32_t watchApps = 1;
	// The cut-in 197 started, for whoever draws it, until it is over.
	std::optional<CutIn> cutIn;
	// 192's Surf, 191's Rock Climb or 193's Waterfall, until its script goes on.
	std::optional<Mount> mount;
	// Asked at `kMountRideFrame`: the field makes the player surf and hop onto the faced tile, and clears this.
	bool surfAsked = false;
	// Asked at `kWaterfallFrames`: the field puts the player two tiles ahead, past the waterfall, and clears this.
	bool waterfallAsked = false;
	// Asked at `kMountRideFrame` of a climb: the field starts the climb and clears this.
	bool climbAsked = false;
	// Asked by 195 and 196: the field sets the zone's weather to 0 and clears this.
	bool clearWeather = false;
	// The break 670 started, for whoever draws it, until it is over.
	std::optional<Break> breakEffect;
	// 109's changes, in order, for the field to apply.
	std::vector<MovementSet> movementSets;
	// Changes to the bag (123, 124), in order, until whoever keeps the bag applies them; the bag's answers see them.
	std::vector<ItemChange> items;
	// Changes to the seal case (148), in order, until play applies them; 148's later answers see them.
	std::vector<SealChange> seals;
	// Species 794 marked seen (1 to kLastSpecies), in order, for play to set their Pokédex bits at the step's end.
	std::vector<std::uint16_t> seenSpecies;
	// The message the scripts last asked for (command 44), for the message box to show.
	std::optional<Message> message;
	// The player and the people are held still by a script (from command 96 to command 97): the game's bit 0x40 on
	// every object record (game-scripts.md).
	bool held = false;
	// The person whose script runs is to turn to face the player (command 104), until the field does it and clears
	// this: the field knows who was talked to.
	bool turnToPlayer = false;
	// What each message buffer holds.
	std::array<Text, bufferCount> buffers{};
	std::array<std::uint16_t, bufferCount> bufferValues{};  // the item each item buffer names
	std::array<BufferNumber, bufferCount> bufferNumbers{};  // each PaddedNumber buffer's number
	// The player's gender from the profile (0 or 1; the game's profile byte +0x18), for command 333. Set by whoever
	// starts or loads the game.
	std::uint8_t gender = 0;
	// The player's look (the profile's byte +0x1B, script-commands/200-299.md, Commands 217 and 340-342), which 342
	// sets. Set by whoever starts or loads the game.
	std::uint8_t look = 0;
	// The number the running event was started with (the person's script number, for a talk), for command 228. Set
	// by whoever starts the event; the contexts it starts do not change it.
	std::uint16_t number = 0;
	// A script started by command 20 has not yet run command 21: the caller waits (the game's environment byte +0x07).
	bool calling = false;
	// Movement lists asked for by 94, in order, until the field takes them.
	std::vector<MoveRequest> moves;
	// Movements started and not yet ended (the game's environment byte +0x06): 94 adds one, the field takes one off
	// when a list is done, and 95 waits for 0.
	std::uint8_t moving = 0;
	// The trainer whose encounter music 234 asked for last, for whoever plays music to take (the game pairs the
	// trainer's class with a music number, game-scripts.md).
	std::optional<std::uint16_t> trainerMusic;
	// The message window is open (the game's environment byte +0x08): 44, 51 and 230 open it, 52 closes it.
	bool windowOpen = false;
	// The signboard 54 built, until 56 removes it.
	std::optional<Board> board;
	// Asked by 523: the person talked to gets the movement code for standing as they face; the field makes it and
	// clears this.
	bool settleTalker = false;
	// Asked by 58 and 59: the player turns to face this way (0 up, 1 down, 2 left, 3 right); the field makes it and
	// clears this.
	std::optional<std::uint8_t> turnPlayer;
	// The shop 328 or 327 opened (script-commands/300-399.md, Command 328), until whoever runs the shop closes it and
	// clears this.
	std::optional<Shop> shop;
	// The shop of goods 329 or 330 opened, until whoever runs it closes it and clears this. Play runs none yet (O125).
	std::optional<GoodsShop> goodsShop;
	// The records screen 437 opened, by its operand, until whoever runs it closes it and clears this (O138).
	std::optional<std::uint8_t> recordsScreen;
	// The Battle Frontier record screen 712 opened, until whoever runs it closes it and clears this (O140).
	std::optional<FrontierRecord> frontierRecord;
	// The Battle Tower record screen 473 opened, until whoever runs it closes it and clears this (O142).
	std::optional<TowerRecord> towerRecord;
	// The warp 190 asked for, until the field makes it and clears this.
	std::optional<WarpTo> warpTo;
	// The choice menu, from 64 or 65 until it is answered.
	std::optional<Menu> menu;
	// The YES/NO menu 62 shows, by its cursor (0 YES, 1 NO), until it is answered.
	std::optional<std::uint8_t> choice;
	// The last screen fade 188 started, for whoever draws the screen.
	std::optional<Fade> fade;
	// Asked by 334: the party's HP, PP and status are restored, fainted members included; whoever holds the party
	// makes it and clears this.
	bool heal = false;
	// Asked by 808: whoever holds the party sets each Giratina's form so, and clears this (O130).
	std::optional<GiratinaForms> giratinaForms;
	// Asked by 797 (script-commands/700-799.md, Command 797): whoever keeps the party sets the forms of Rotom, Giratina
	// and Shaymin to 0, and when this is true first clears each held Griseous Orb (item 112), which 797 put in the bag.
	// Play does neither yet (O157).
	std::optional<bool> orbsBack;
	// Changes to the player's look gathered by 203 (bits of the game's request word), until 204 hands them over.
	std::uint16_t playerChanges = 0;
	// Handed over by 204, for the field to make and clear: bit 8 the pose of handing over the Pokémon, bit 0 back to
	// the usual look (script-commands/200-299.md, Commands 203 and 204).
	std::optional<std::uint16_t> playerChange;
	// Asked by 571: the healing machine's animation with this many balls, for whoever draws it to take.
	std::optional<std::uint8_t> healMachine;
	// The sequencer updates each sound player has left to play, 0 when quiet, `kEndless` for a sequence that never
	// ends. 73 and 78 start them, and whoever plays other sounds starts theirs too (`startSound`).
	std::array<std::uint32_t, kSoundPlayers> playing{};
	// Cycles of the sound clock since its last update.
	std::uint32_t soundCycles = 0;
	// Set by 78 to `kJingleCountdown`; the next 79 waits it out once the jingle is over, and clears it.
	std::uint8_t jingleWait = 0;
	// The field music is paused, from 78 until the step 79 lets its script go on, for whoever plays music.
	bool musicPaused = false;
	// The field music is stopped by 81, for whoever plays music, until the player is in another zone.
	bool musicStopped = false;
	// The sequence 80 plays as the field's music, for whoever plays music, until the player is in another zone.
	std::optional<std::uint16_t> music;
	// Counted up by 82, wrapping: a change starts the field music again from its beginning, for whoever plays music.
	std::uint8_t musicStarts = 0;
	// Set by 84 and 85, for whoever plays the music.
	VolumeFade musicVolume;
	// This step is a sound tick, which lowers `musicVolume.left`; ticks come on every other step.
	bool soundTick = false;
	// Save section 10's special slot (script-commands/700-799.md, Command 754): play gives the save's; none until 754
	// writes it where no save is given.
	std::optional<std::array<std::uint8_t, kSpecialSlotSize>> specialSlot;
	// Save section 7's byte, which 557 sets to 1 and reads, and the profile's bit, which
	// 557 sets (script-commands/500-599.md, Command 557); play loads and saves them.
	std::uint8_t section7Mark = 0;
	bool profileMark = false;
	// 176's mark, bit 0 of the profile's byte + 0x1D (script-commands/100-199.md, Command 176).
	bool clearMark = false;
	// The running shoes (save section 6 + 0x8E), which 346 gives and 345 reads (script-commands/300-399.md, Commands
	// 345 and 346; O80).
	bool runningShoes = false;
	bool dexGiven = false;
	// The Pokédex's gender page given, save section 7 + 0x318, which 556 sets (script-commands/500-599.md, Command
	// 556); play loads and saves it.
	bool dexGenders = false;
	// The Pokédex's other languages' entries given, save section 7 + 0x319, which 555 sets (script-commands/500-599.md,
	// Command 555); play loads and saves it.
	bool dexLanguages = false;
	// The options word (block 0 + 0x64, options.md); the options screen changes it, play loads and saves it.
	std::uint16_t options = kNewGameOptions;
	// The last volume 643 asked for, until whoever plays sounds takes it (O80).
	std::optional<SequenceVolume> sequenceVolume;
	// Save section 12's byte +0x9D, set by 674 with 135 or 136 (script-commands/600-699.md, Command 674); no reader is
	// known.
	bool section12Mark = false;
	// What 709, 721, 725 and 732 wrote in save section 23 since the save was read, for whoever keeps the save; play
	// writes them into its save.
	FrontierClears frontierClears;
	// The list 461 writes once flag `kJournalFlag` is set (script-commands/400-499.md, Command 461): up to four words,
	// kind | parameter << 16, oldest first.
	std::array<std::uint32_t, 4> journal{};
	// Save section 27's group 1, which 568 reads, and group 2, which 566 writes.
	std::array<Record, 4> group1{}, group2{};
	// Section 27's bytes that 568 gives for kinds 2, 7, 11, 13, 14 and 19, in that order (`kGroup1Kinds`); what
	// writes them is not known (O60).
	std::array<std::uint8_t, 6> kindBytes{};
	// The battle asked for and not yet over: whoever runs battles takes it, and clears it when the battle is over,
	// with the outcome in `battleResult`.
	std::optional<BattleRequest> battle;
	// The Fashion Case's accessories (466) and backdrops (469); a new game has none.
	std::array<std::uint8_t, kAccessoryIds> accessories{};
	std::array<std::uint8_t, kBackdropCount> backdrops = [] {
		std::array<std::uint8_t, kBackdropCount> none{};
		none.fill(kBackdropNotOwned);
		return none;
	}();
	// The trainer score (game record 1), which 608 adds to.
	std::uint32_t score = 0;
	// Frames since 595 started a timed run, until 595 ends it (script-commands/500-599.md, Command 595); none with no
	// run.
	std::optional<std::uint32_t> timedRun;
	// What 595 last gave for its run's time, (kTimedRunSeconds - seconds) x 2, or 0 (RAM 0x021C07FC + 0x48).
	std::uint16_t timeBonus = 0;
	// The game records, which 485 adds to; record 1 is kept in `score`.
	std::array<std::uint32_t, kRecordCount> records{};
	// The badges 348 gave, a bit each, for whoever holds the badges to add and clear; 347 counts them as held.
	std::uint8_t badgesGiven = 0;
	// The money 419 took (script-commands/400-499.md, Command 419), for whoever holds the money to take, never past what
	// it holds, and clear; 113 and 427 count it as gone.
	std::uint32_t moneyTaken = 0;
	// Whether 176's game clear is the first (flag 0x964 clear before it), for whoever writes the Hall of Fame entry,
	// which clears the Hall of Fame first then (script-commands/100-199.md, Command 176).
	bool firstClear = false;
	// The coins (block 0 + 0x24), which 681 reads and 680 takes from; none where no save gives them, and those then
	// fail (script-commands/600-699.md, Commands 680 and 681). Whoever keeps the save writes them back.
	std::optional<std::uint16_t> coins;
	// The ribbons 561 gave, in order (script-commands/500-599.md, Commands 560, 561 and 563); whoever keeps the party
	// sets their bits and clears these.
	std::vector<RibbonGiven> ribbonsGiven;
	// Play's: the ribbons given so far, by member, which its save writes (script-commands/500-599.md, Commands 560, 561
	// and 563). The scripts never read them.
	std::vector<RibbonKept> ribbonsKept;
	// The forms 772 set, in order; whoever keeps the party changes the members (sim::form::setRotomForm) and clears
	// these. 771 and 773 read them over the party's.
	std::vector<RotomForm> rotomForms;
	// 748's window of a tutor move's costs, at its tile, until 749 closes it (script-commands/700-799.md, Commands
	// 742, 748 and 749).
	struct TutorCosts {
		std::uint8_t x = 0, y = 0;
		std::uint16_t move = 0;
		std::array<std::uint8_t, 4> costs{};
		bool operator==(const TutorCosts &) const = default;
	};
	std::optional<TutorCosts> tutorCosts;
	// Save section 34's u32 at + 4, bit n the trendy word n learned, which 637 sets and 639 reads; none where no save
	// gives it, and those then fail (script-commands/600-699.md, Commands 637 and 639). Whoever keeps the save writes it
	// back.
	std::optional<std::uint32_t> trendyWords;
	// Asked by 235: the white-out a lost battle gives (wake at the respawn, its common script), for whoever runs the
	// field to make and clear (script-commands/200-299.md, Command 235).
	bool whiteOut = false;
	// How the last battle ended (the game's environment word +0x0C), a `battleEnd`. Read by 236, 237 and 700.
	std::uint32_t battleResult = 0;
	// The word the script's starter gave for 399 to write (the game's environment + 0x34): the field menu's SAVE
	// entry gives one, set to 0 as it starts the script; a talk gives none, and 399 then writes nothing.
	std::optional<std::uint16_t> reply;
	// The SAVE script's info window (place, player, badges, play time), from 705 until 706, for whoever draws it.
	bool saveInfo = false;
	// The turning clock at the message box's bottom right corner, from 397 until 398, for whoever draws it.
	bool saveClock = false;
	// The player wears the saving look (script-commands/600-699.md, Commands 600 and 601), from 600 until 601, for the
	// field.
	bool savingLook = false;
	// Asked by 301: whoever saves writes the game, then clears this and sets `saveWritten`.
	bool saveAsked = false;
	bool saveWritten = false;
	// Asked by 726 (script-commands/700-799.md, Command 726): whoever keeps the save makes the extra save data, sets
	// bit 0 of section 10 + 0x74D, then clears this (O133).
	bool extraSaveAsked = false;
	// Both screens show only the black backdrop, from 337 until a fade starts (188), for whoever draws them.
	bool screensBlank = false;
	// The field map is closed, from 504 until 161 starts it again (script-commands/500-599.md, Command 504), for the
	// field (O135).
	bool fieldClosed = false;
	// From 150 until whoever keeps the party calls giftTaken.
	std::optional<Gift> gift;
	bool giftAdded = false;
	// From 180 until whoever runs the starter screen calls chooseStarter, which sets the pick that 181 takes.
	bool starterScreen = false;
	std::optional<std::uint16_t> starterPick;
	// The trade 550 loaded, until 554.
	std::optional<std::uint8_t> trade;
	// From 677 until whoever runs the party screen calls choosePartyMember, which sets the pick that 403 reads.
	bool partyScreen = false;
	std::optional<std::uint8_t> partyPick;
	// 187's naming screen, for a party member.
	std::optional<Naming> naming;
	// From 553 until kTradeFrames after it (tradeMade, then tradeFrame).
	std::optional<TradeDemo> tradeDemo;
	// Asked by 714: the Eterna Gym's turn to this count (1 to kGymTurns), for the field to show and clear
	// (script-commands/700-799.md, Commands 713 and 714).
	std::optional<std::uint8_t> gymTurn;
	// The lift of a Hearthome zone is up: save section 10's map block, with kind 2, data byte 0
	// (script-commands/300-399.md, Command 369). 369 puts it down; the ride that raises it (370) is not made yet
	// (O110).
	bool liftUp = false;
	// Data word 0 of save section 10's map block when 371 gave it kind 3: 24 bits from a table of the ROM
	// (script-commands/300-399.md, Command 371). What reads them is not known (O160).
	std::optional<std::uint32_t> mapBlockBits;
	// Started by 525, for whoever draws the field to show (play shows none, O161); 525's polls end it once its frames
	// are past.
	std::optional<ScreenEffect> screenEffect;
	// The money box (script-commands/100-199.md, Commands 114, 115 and 116), from 114 until 115, for whoever draws it:
	// its tile, and how many times 116 asked for the amount again, so the drawing reads the money only then.
	struct MoneyBox {
		std::uint8_t x = 0, y = 0;
		std::uint8_t redraws = 0;
		bool operator==(const MoneyBox &) const = default;
	};
	std::optional<MoneyBox> moneyBox;
	// The coins box (script-commands/100-199.md, Commands 117, 118 and 119), kept as the money box is, from 117 until
	// 118. Nothing draws it yet (O117).
	std::optional<MoneyBox> coinBox;
	// The lift of Iron Island or the Pokémon League (script-commands/600-699.md, Commands 603 and 604): save section
	// 10's map block with kind 7, its row of the game's lift table (kLiftRows) and the floor it stands at, 0 below and
	// 1 above; none while the block holds another kind. The field rides it (sim::FieldState::lift; field-movement.md,
	// Lifts).
	struct Lift {
		std::uint8_t row = 0, floor = 0;
		bool operator==(const Lift &) const = default;
	};
	std::optional<Lift> rideLift;
	// The prop animation 572 started, until it ends.
	std::optional<PropAnimation> propAnimation;
	std::optional<PropRounds> propRounds;
	// 200's ask (script-commands/200-299.md, Command 200): true to get on the bike, false to get off, for the field.
	std::optional<bool> bikeAsked;
	// The message is the field's, not a script's: the registered item's (field-movement.md, The bicycle). It
	// holds the player until it is closed by A, B or a direction.
	bool fieldNote = false;
	// Asked by 332: the respawn id a loss wakes the player at (0: none asked), for whoever holds it to take and clear
	// (script-commands/300-399.md, Command 332).
	std::uint16_t respawnGiven = 0;
	// The weather effect 717 asked to draw in place of the zone's; the zone's weather word does not change. Nothing
	// draws or clears it yet (O95; script-commands/700-799.md, Command 717).
	std::optional<std::uint8_t> drawnWeather;
	// The Pastoria Gym's water level, 0-2: save section 10's map block with kind 1, data byte 0
	// (script-commands/300-399.md, Commands 367 and 372); none while the block holds another kind. 367 sets it to
	// kStartingWaterLevel. Nothing draws the water or changes which tiles can be walked yet (O115).
	std::optional<std::uint8_t> waterLevel;
	// The Great Marsh tram's stop, 0-2: save section 10's map block with kind 6, its u16 at + 4
	// (script-commands/500-599.md, Commands 526 and 528); none while the block holds another kind. Nothing moves the
	// tram yet (527; O128).
	std::optional<std::uint8_t> tramStop;
	// Asked by 527: the field moves the tram (and the player aboard) to the new stop, then clears this (O128).
	std::optional<TramRide> tramRide;
	// Asked by 573: the field makes the trip and leaves the player at its end, then clears this (O137).
	std::optional<Sail> sail;
	// The walkways of zones 154-156: save section 10's map block with kind 5, its u32 at + 4 (the rotation) and + 8
	// (the room) (script-commands/300-399.md, Commands 373 and 374); none while the block holds another kind.
	std::optional<Walkways> walkways;
	// The Great Marsh's balls, steps and record. Nothing walks the Marsh, counts its steps or catches yet (O123).
	Marsh marsh;

	bool operator==(const ScriptState &) const = default;
};

// Answers 150: the party took the gift (`added`) or was full.
Result<void> giftTaken(ScriptState &s, bool added);

// Closes the starter screen 180 opened with the starter at `cursor` (0-2) picked.
Result<void> chooseStarter(ScriptState &s, std::uint8_t cursor);

// Closes the party screen 677 opened with member `slot` picked, or none (403 then gives kNoPartyPick).
Result<void> choosePartyMember(ScriptState &s, std::optional<std::uint8_t> slot);

// Closes 187's naming screen: `written` when a new nickname went into the member, else it was kept.
Result<void> nameChosen(ScriptState &s, bool written);

// Answers 553: the trade is made, the party member given was `given` and `received` took its place; the names are the
// received Pokémon's nickname and its trainer's, character codes without their end.
Result<void> tradeMade(ScriptState &s, std::uint16_t given, std::uint16_t received, std::vector<std::uint16_t> nickname,
					   std::vector<std::uint16_t> trainerName);

// Counts a frame after 553 once its trade is made; the request ends on the frame before the script goes on, so that the
// next command runs kTradeFrames after 553.
void tradeFrame(ScriptState &s);

// A variable by id (`kFirstSaved` and `kFirstTemporary` on); any other id is an error.
Result<std::uint16_t> variable(const ScriptState &s, std::uint16_t id);
Result<void> setVariable(ScriptState &s, std::uint16_t id, std::uint16_t value);
// An operand that may name a variable: below `kFirstSaved`, and from the end of the temporaries on, it is the number
// itself; saved variables past `savedCount` are an error.
Result<std::uint16_t> value(const ScriptState &s, std::uint16_t operand);

// A flag by id (below `savedFlagCount` saved, `kFirstTemporaryFlag` on temporary). Flag 0 reads clear and setting it
// does nothing, as in the game; any other id is an error.
Result<bool> flag(const ScriptState &s, std::uint16_t id);
Result<void> setFlag(ScriptState &s, std::uint16_t id, bool on);

std::vector<std::uint8_t> save(const ScriptState &s);
Result<ScriptState> load(std::span<const std::uint8_t> bytes);

}  // namespace pt::script
