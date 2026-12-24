#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "script/tower.h"

// The Battle Frontier engine's state (docs/re/frontier-scripts.md, The engine): the scene 708 started, its running
// scripts, and the variables they share. Plain data, saved with the script state (ScriptState::frontier).
namespace pt::frontier {

inline constexpr std::size_t kContextCount = 8;   // scripts running at once
inline constexpr std::size_t kSceneCount = 17;    // rows of the scene table (formats::frontier::kSceneCount)
inline constexpr std::size_t kCallDepth = 20;     // calls one script may nest
inline constexpr std::size_t kLocalCount = 8;     // variables 0x8000-0x8007, a script's own
inline constexpr std::size_t kSharedCount = 8;    // variables 0x8008-0x800F, shared by the scene's scripts
inline constexpr std::size_t kExtraCount = 4;     // variables 0x8010-0x8013, a script's own
inline constexpr std::uint16_t kFirstLocal = 0x8000, kFirstShared = 0x8008, kFirstExtra = 0x8010;
inline constexpr std::uint16_t kLastVariable = 0x8013;
// Ids that name no variable and read as themselves (frontier-scripts.md, Variables): a list's end, the player's look,
// and a link player's look.
inline constexpr std::uint16_t kListEnd = 0xFD13, kPlayerMark = 0xEEEE, kPartnerMark = 0xEEEF;

// The last comparison's result (commands 32 and 33), which 11 and 14 test.
enum class Compared : std::uint8_t { Less = 0, Equal = 1, Greater = 2 };

// What a waiting script waits for before it runs again; a script that yielded with nothing to wait for runs again
// the next frame.
enum class Until : std::uint8_t {
	Nothing = 0,
	Fade = 1,  // 20: the scene's fade to be over
	Frame = 2,  // one frame more than a yield (56)
	Moved = 3,  // 41: every movement 40 started to be over
	Animated = 4,  // 51: the animation of object slot `Context::slot` to be over
	Printed = 5,   // 16, 17: the box's text to be all out (script::Input::messageOut)
	Menu = 6,      // 29: the menu to be answered
	YesNo = 7,     // 31: the YES/NO box to be answered
	Never = 8,     // the game resets (103 7): the script never goes on
	Screen = 9,    // 95, 98: the Factory's screen to close (State::factoryScreen)
	Count = 10,    // 5: variable `Context::waitOn`, lowered every second frame, to reach 0
	Key = 11,      // 58: a new press of A or B
	Effect = 12,   // 63, 71: the scene's effect to be over (State::effect)
	Particles = 13,  // 68: no particle emitter to be running
	Sound = 14,    // 87: the sound player `Context::waitOn` to be quiet
	Music = 15,    // 89: the music's change to be over (State::musicChanging)
	Save = 16,     // 115: the field's save to be written (script::ScriptState::saveAsked)
	Frames = 17,   // 29, 31 answered: `Context::frames` more frames, as the game's passes take them
	Battle = 18,   // 135, 156, 188: the facility's battle to be over (State::battle)
	Board = 19,    // 195: the Arcade's board to stop (State::arcadeBoard)
};

// The scene's people, looks and objects (frontier-scripts.md, Scene commands): the bounds the game asserts on.
inline constexpr std::size_t kLookCount = 24, kPersonSlots = 32, kObjectSlots = 8;
inline constexpr std::size_t kPlayerSlot = kPersonSlots - 1;  // the player's person always takes the last slot
// The camera's point is the player's record point less these (tools/harness/frontier_scene_rooms.py).
inline constexpr std::int16_t kCameraLeft = 120, kCameraUp = 112;

// A look 34 loaded, and the variant K it was loaded with.
struct Look {
	std::uint16_t look = 0;
	std::uint8_t variant = 0;
	bool operator==(const Look &) const = default;
};

// A person 36 put in the scene: its id (for 37 and 40), look, the record's bytes, and its place.
struct Person {
	std::uint16_t id = 0, look = 0;
	std::uint8_t kind = 0;    // the record's third field, kept as the person's +0x0A
	std::uint16_t x = 0, y = 0;  // the record's x and y as written (the game draws at x - 8, y - 16)
	std::uint8_t pose = 0;    // the record's fifth field, given to the sprite (a `guess`: its facing)
	std::uint8_t kept = 0;    // the record's sixth field, kept unused
	bool operator==(const Person &) const = default;
};

// An animated object 44 made: its graphics set, place and sequence.
struct SceneObject {
	std::uint16_t set = 0;
	std::int16_t x = 0, y = 0;
	std::uint16_t sequence = 0;
	bool shown = false;  // 47 ran on it
	// While its bit of `State::animating` is set: frames until a sequence that plays once is over and the bit clears;
	// a looping one never ends.
	std::uint32_t left = 0;
	bool loops = false;
	bool operator==(const SceneObject &) const = default;
};

// The scene's fade (19, 20): to or from black or white over `steps` steps of `stepFrames` frames, as field script
// command 188's (script-commands/100-199.md, Command 188).
struct Fade {
	bool in = false;
	bool white = false;
	std::uint16_t steps = 0, stepFrames = 0;
	std::uint32_t elapsed = 0;
	bool operator==(const Fade &) const = default;
};
// 20 lets the script go on this many frames after 19, as 189 does after 188.
inline constexpr std::uint32_t kFadeTail = 3;
constexpr std::uint32_t fadeFrames(const Fade &f) { return 2u * f.steps * f.stepFrames + kFadeTail; }

// A movement 40 started: the person and the frames until 41 may let the script go on.
struct Move {
	std::uint16_t person = 0;
	std::uint32_t left = 0;
	bool operator==(const Move &) const = default;
};

// The text commands (frontier-scripts.md, Text): the box's message, the word slots that fill it, a menu and a YES/NO
// box. Whoever draws the scene shows them.
inline constexpr std::size_t kWordSlots = 8;  // a `guess`: the scripts use slots 0-5
inline constexpr std::size_t kMenuRows = 28;

// What a word slot holds (122-127).
enum class WordKind : std::uint8_t {
	None = 0,
	Number = 1,       // 122: `value` in as many digits as it has
	PlayerName = 2,   // 123
	PartnerName = 3,  // 124: the link partner's
	MoveName = 4,     // 125: message bank 647, entry `value`
	SpeciesName = 5,  // 126: message bank 412, entry `value`, with `form` and `count` (a `guess`: gender and number)
	Bank624Entry = 6, // 127: message bank 624, entry `value`
	ItemName = 7,     // 121: message bank 392, entry `value`
	FacilityTrainer = 8,  // 191 38: a facility's trainer's name, message bank 21, entry `value`
};
struct Word {
	WordKind kind = WordKind::None;
	std::uint16_t value = 0, form = 0;
	std::uint8_t count = 0;
	bool operator==(const Word &) const = default;
};

// How the box's message prints: 15 all at once, 16 at the player's text speed, 17 the same with the printer's flag 1
// (a `guess`: A hurries it).
enum class Printing : std::uint8_t { AtOnce = 0, AtSpeed = 1, Hurried = 2 };
struct BoxText {
	std::uint16_t entry = 0;  // of `bank`
	Printing printing = Printing::AtOnce;
	std::uint16_t bank = 0;  // the message bank; 0 for the scene's
	bool operator==(const BoxText &) const = default;
};

// A row 28 added: its label, the second operand (a `guess`: a help line, 0xFF for none) and the value it gives.
struct MenuRow {
	std::uint16_t label = 0, help = 0, value = 0;
	bool operator==(const MenuRow &) const = default;
};
// The menu 26 or 27 made, until 29's answer.
struct Menu {
	std::uint8_t x = 0, y = 0;  // tiles: the top left, or with `rightEdge` the top right
	std::uint8_t cursor = 0;
	bool cancels = false;     // B answers kMenuCancelled
	bool sharedBank = false;  // 26: labels from message bank 361; 27: the scene's bank
	bool rightEdge = false;   // 202 1
	bool shown = false;       // 29 ran
	std::uint16_t variable = 0;  // the answer's variable, of the script that waits
	std::vector<MenuRow> rows;   // at most kMenuRows
	bool operator==(const Menu &) const = default;
};
inline constexpr std::uint16_t kMenuOpen = 0xEEEE, kMenuCancelled = 0xFFFE;
// The YES/NO box 31 opened: 0 for YES, 1 for NO or B.
struct YesNo {
	std::uint16_t variable = 0;
	std::uint8_t cursor = 0;
	bool operator==(const YesNo &) const = default;
};

// The Factory's screens (frontier-factory.md, Between battles): 95's rental screen, whose first three answers in
// FactoryWork::picks are the rentals taken, and 98's swap screen, whose first answer is the player's slot given
// (kNoSwap for none) and second the foe's slot taken.
enum class FactoryScreen : std::uint8_t { Rental = 0, Swap = 1 };
inline constexpr std::uint16_t kNoSwap = 0xFF;

// An effect the scene waits on, for whoever draws it to play and clear (frontier-scripts.md, Effects): 63's room
// change, effect `id` of overlay 104's table, and 71's battle start, effect `id` of field_encounteffect.narc.
enum class EffectKind : std::uint8_t { Room = 0, BattleStart = 1 };
struct SceneEffect {
	EffectKind kind = EffectKind::Room;
	std::uint16_t id = 0;
	bool operator==(const SceneEffect &) const = default;
};
// A particle system 65 made in a slot: member `resource` of frontier_particle.narc, its setting, and the emitters 67
// started that whoever draws it has not seen end.
inline constexpr std::size_t kParticleSlots = 8;
struct Particles {
	std::uint16_t resource = 0;
	std::uint8_t setting = 0;
	std::vector<std::uint16_t> emitters;
	bool operator==(const Particles &) const = default;
};
// 76's shake: offsets (x, y), negated every `stepFrames` + 1 frames, `count` + 1 times.
struct Shake {
	std::int16_t x = 0, y = 0;
	std::uint8_t stepFrames = 0;
	std::int16_t count = 0;
	std::uint8_t elapsed = 0;
	bool operator==(const Shake &) const = default;
};

// The scene 4 asked to go to, and its operand B (a `guess`: the entry of the new file to start).
struct SceneRequest {
	std::uint8_t scene = 0;
	std::uint16_t entry = 0;
	bool operator==(const SceneRequest &) const = default;
};

struct Context {
	std::uint32_t pc = 0;
	std::vector<std::uint32_t> calls;  // return positions, at most kCallDepth
	std::array<std::uint16_t, kLocalCount> locals{};
	std::array<std::uint16_t, kExtraCount> extras{};
	Compared compared = Compared::Equal;
	Until until = Until::Nothing;
	std::uint8_t slot = 0;  // the object slot 51 waits on
	std::uint16_t waitOn = 0;  // 5's variable, 87's sound player, the low bits of State::frame as 16 or 17 ran
	bool halfStep = false;     // 5: a frame has passed since its variable was last lowered
	std::uint8_t frames = 0;   // Until::Frames: the frames left
	bool ended = false;

	bool operator==(const Context &) const = default;
};

// The Battle Factory's work block (docs/re/frontier-factory.md): what Frontier commands 92 and 93 make and the
// Factory's other commands read. Each field names its place in the game's block W.
inline constexpr std::size_t kFactoryTrainers = 14, kFactoryRentals = 6, kFactoryTeam = 3;

struct FactoryWork {
	std::uint8_t mode = 0;          // + 4: the field's variable 0x40B8, given to 92
	std::uint8_t level = 0;         // + 5: 0 Level 50, 1 the Open Level (0x40B9)
	std::uint8_t battle = 0;        // + 6: the battle in the set, from 0
	std::uint8_t kept7 = 0;         // + 7: 103 0's A, meaning unknown
	std::uint16_t trades = 0;       // + 8: swaps made, for the rentals' promotion
	bool setWon = false;            // + 0xA: 103 22 sets it
	bool visited = false;           // + 0xB: 103 41 gives it, then sets it (a `guess`: "been here before")
	std::uint16_t streak = 0;       // + 0xC
	std::uint16_t setsCleared = 0;  // + 0xE: the round the tables are read by
	std::array<std::uint16_t, kFactoryTrainers> trainers{};       // + 0x18
	std::array<std::uint16_t, kFactoryRentals> rentals{};         // + 0x254: set ids
	std::array<script::TowerFoeMon, kFactoryRentals> rentalMons{};  // + 0x280, their IVs at + 0x260
	std::array<std::uint16_t, kFactoryTeam> foes{};               // + 0x3D2: the next foe's set ids
	std::array<script::TowerFoeMon, kFactoryTeam> foeMons{};       // + 0x3E0
	std::array<script::TowerFoeMon, kFactoryTeam> party{};         // + 0x4D4: the player's three, 99 and 101
	std::array<script::TowerFoeMon, kFactoryTeam> foeParty{};      // + 0x4D8: the foe's three, 102
	std::array<std::uint16_t, kFactoryRentals> picks{};           // + 0x4DC: the screens' answers (95, 98)
	std::array<std::uint16_t, kFactoryTeam> partySets{};          // + 0x4E8: the player's three's set ids
	std::uint16_t result = 0;                                      // + 0x14: the battle's, from 96

	bool operator==(const FactoryWork &) const = default;
};

// The Battle Castle's work block W (frontier-castle.md, The work block), from 151 until 153; its offsets in the
// comments.
inline constexpr std::size_t kCastleTrainers = 14, kCastleTeam = 3;
// A foe's level as the foe's screen sets it (+ 0x374): 50, 55 or 45.
enum class FoeLevel : std::uint8_t { Normal = 0, Raised = 1, Lowered = 2 };
// What the foe's screen has shown of each foe (+ 0x370, + 0x378, + 0x37C) and its level; 160 28 clears them.
struct CastleFoeLooks {
	std::array<bool, kCastleTeam> checked{}, summary{}, moves{};
	std::array<FoeLevel, kCastleTeam> level{};
	bool operator==(const CastleFoeLooks &) const = default;
};
struct CastleWork {
	std::uint8_t mode = 0;          // + 0x10: 0 single, 1 double (the field's variable 0x40BD)
	std::uint8_t battle = 0;        // + 0x11: the battle in the set, from 0
	bool fainted = false;           // + 0x12: a member fainted in the last battle
	bool announced = false;         // + 0x13: 160 43 gives it, then sets it
	std::uint16_t streak = 0;       // + 0x14
	std::uint16_t setsCleared = 0;  // + 0x16: at most 8
	bool won = false;               // + 0x1C: the last battle's, 1 won
	std::uint16_t pointsBefore = 0;  // + 0x20: the CP before 151's 10
	std::array<std::uint8_t, kCastleTeam> slots{};  // + 0x24: the party's slots entered
	bool setWon = false;            // + 0x27: 160 22 sets it; the save's "the streak goes on" bit
	std::array<std::uint16_t, kCastleTrainers> trainers{};      // + 0x30
	std::array<std::uint16_t, kCastleTeam> foes{};              // + 0x26C: the next foe's set ids
	std::array<script::TowerFoeMon, kCastleTeam> foeMons{};      // + 0x278, their IVs at + 0x274
	std::array<script::FacilityMember, kCastleTeam> party{};     // + 0x28: the copies, with no held item at first
	std::array<std::array<std::uint8_t, script::kTowerMoves>, kCastleTeam> ppBefore{};  // + 0x394
	CastleFoeLooks looks{};

	bool operator==(const CastleWork &) const = default;
};

// The Battle Arcade's work block W (frontier-arcade.md, The work block), from 184 until 186; its offsets in the
// comments.
inline constexpr std::size_t kArcadeTrainers = 14, kArcadeTeam = 3;
inline constexpr std::uint8_t kNoPanel = 32;
// The battle's condition from panels 18-23, as the game's word for it (frontier-arcade.md, The panels).
enum class BattleCondition : std::uint16_t {
	None = 0,
	Rain = 2,
	Hail = 5,
	Sand = 0xA,
	Fog = 0xE,
	Sun = 0x3E9,
	TrickRoom = 0x3EA,
};
// What a panel did to the foe's three before the battle; 189 and 190 make them clean again.
struct ArcadeFoeSide {
	bool cut = false, raised = false;  // HP to about 80 %; three levels up
	std::array<std::uint32_t, kArcadeTeam> status{};
	std::array<std::uint16_t, kArcadeTeam> items{};
	bool operator==(const ArcadeFoeSide &) const = default;
};
// 195's board while it is open (frontier-arcade.md, The board).
inline constexpr std::size_t kBoardCells = 16;
struct ArcadeBoard {
	std::array<std::uint8_t, kBoardCells> cells{};  // each one's panel
	std::uint8_t cursor = 0;
	std::uint8_t counter = 0;     // frames since the cursor's last step
	std::uint8_t stepFrames = 0;  // frames a step; 0 and 1 are both every frame
	bool random = false;          // the cursor jumps, a draw a step
	std::uint16_t opening = 0;    // frames until the cursor runs
	std::uint16_t timer = 0;      // frames until the board stops by itself
	bool operator==(const ArcadeBoard &) const = default;
};
struct ArcadeWork {
	std::uint8_t mode = 0;           // + 0x10: 0 single, 1 double (the field's variable 0x40BE)
	std::uint8_t battle = 0;         // + 0x11: the battle in the set, from 0
	bool random = false;             // + 0x12: the next board's cursor jumps at random
	std::uint8_t panel = kNoPanel;   // + 0x13: the board's landed panel
	std::uint16_t streak = 0;        // + 0x18
	std::uint16_t setsCleared = 0;   // + 0x1A: at most 8
	std::uint8_t speed = 0;          // + 0x1C: the board's cursor speed, 0-7
	std::uint8_t score = 0;          // + 0x1D: picks the board's row of weights, 0-24
	bool announced = false;          // + 0x1E: 191 51 gives it, then sets it
	bool noEffect = false;           // + 0x1F: the landed panel changed nothing
	std::uint16_t condition = 0;     // + 0x14: the next battle's BattleCondition
	std::uint16_t boardDraw = 0;     // + 0x20: the board's first draw, which picks a member and an item
	bool playerCut = false, playerRaised = false;  // panels 9 and 17, for the next battle
	ArcadeFoeSide foeSide{};
	bool won = false;                // + 0x28: the last battle's, 1 won
	bool setWon = false;             // + 0x2F: 191 22 sets it; the save's "the streak goes on" bit
	std::array<std::uint8_t, kArcadeTeam> slots{};                // the party's slots entered
	std::array<std::uint16_t, kArcadeTeam> heldBefore{};          // + 0x412: the slots' held items at 184
	std::array<std::uint16_t, kArcadeTrainers> trainers{};        // + 0x78
	std::array<std::uint16_t, kArcadeTeam> foes{};                // the next foe's set ids
	std::array<script::TowerFoeMon, kArcadeTeam> foeMons{};       // + 0x330: the next foe's records
	std::array<script::FacilityMember, kArcadeTeam> party{};      // + 0x70: the copies, with no held item at first

	bool operator==(const ArcadeWork &) const = default;
};

// Where a Factory screen is (frontier-factory.md, The screens): choosing on the row of balls, in the small menu of
// a ball, at the rental's YES/NO, on the swap's foe side, at its "accept?" or at its "cancel the trade?".
enum class ScreenStep : std::uint8_t { Choose = 0, Menu = 1, Confirm = 2, Foe = 3, Accept = 4, Cancel = 5 };
struct FactoryScreenState {
	FactoryScreen kind = FactoryScreen::Rental;
	ScreenStep step = ScreenStep::Choose;
	ScreenStep cancelFrom = ScreenStep::Choose;  // the side "cancel the trade?" goes back to on NO
	std::uint8_t cursor = 0;  // the rental's ball 0-5; the swap's ball 0-2, then its box's rows
	std::uint8_t row = 0;     // the small menu's or the YES/NO's
	std::uint8_t taken = 0;   // the rentals taken so far, in `picks`
	std::array<std::uint8_t, kFactoryTeam> picks{};  // the rental's slots taken, in order; the swap's [0] the given
	bool operator==(const FactoryScreenState &) const = default;
};

// The battle 135 or 156 asks for (frontier-scripts.md, The Battle Tower's battle; frontier-castle.md, The battle): the
// party members that fight, in the order picked, the foe trainer's team and its AI flags. The Castle's copies keep
// their HP, PP, status and held items from battle to battle, and its foes' levels can be changed.
struct FacilityBattle {
	std::vector<std::uint8_t> members;  // party slots
	std::vector<script::TowerFoeMon> foes;
	std::uint32_t aiFlags = 0;
	std::vector<script::FacilityMember> copies = {};  // as the members start; empty for the party's own values
	std::vector<std::uint8_t> foeLevels = {};    // empty for level 50
	std::vector<std::uint32_t> foeStatus = {};   // empty for none
	bool membersCut = false, foesCut = false;    // a side starts at about 80 % of its HP
	std::uint8_t membersRaised = 0;              // levels the members are above their copies'
	bool swapped = false;                        // the player leads the foes, and the foe trainer the members
	std::uint16_t condition = 0;                 // a BattleCondition
	bool operator==(const FacilityBattle &) const = default;
};
// What the battle left, for 155 and 187: the side the player fought with, the other side's held items and the turns.
struct FacilityFought {
	std::vector<script::FacilityMember> party;
	std::vector<std::uint16_t> foeItems;
	std::uint32_t turns = 0;
	bool operator==(const FacilityFought &) const = default;
};
// How the facility's battle ended, as 136 gives it: a loss, a forfeit and a draw are all Lost.
enum class BattleResult : std::uint8_t { Lost = 0, Won = 1 };

struct State {
	std::uint8_t scene = 0;      // K, the row of the scene table
	std::uint16_t file = 0;      // its member of fr_script.narc
	std::uint16_t messages = 0;  // its message bank
	std::vector<Context> contexts;  // at most kContextCount
	std::array<std::uint16_t, kSharedCount> shared{};
	bool started = false;  // its first script is running: command 708 asks, whoever runs the engine starts it
	bool closed = false;   // command 2 closed the Frontier screen
	std::vector<Look> looks;  // at most kLookCount
	std::array<std::optional<Person>, kPersonSlots> people{};
	std::vector<std::uint16_t> objectSets;  // the graphics sets 42 loaded, in order
	std::array<std::optional<SceneObject>, kObjectSlots> objects{};
	std::uint8_t animating = 0;  // bit S: slot S's animation plays, and 51 waits on it
	std::optional<Fade> fade;
	std::vector<Move> moves;  // at most one per person
	std::uint64_t frame = 0;  // frames the scene has stepped, so 40 knows which movements started in the same frame
	std::uint64_t movedOn = 0;  // the frame of the last 40, and how many 40s ran in it
	std::uint8_t movedThen = 0;
	std::optional<SceneRequest> request;  // 4's, for whoever runs the engine to make
	std::vector<std::uint16_t> sounds;  // the sound effects 85 started, for whoever plays them to take
	std::optional<FactoryWork> factory;  // 92 made it
	std::optional<CastleWork> castle;    // 151 made it
	bool pointsShown = false;            // 80 until 81: the window of the Castle Points
	std::optional<ArcadeWork> arcade;    // 184 made it
	bool boxOpen = false;  // a message opened the box; 18 closes it
	std::optional<BoxText> text;  // the box's message
	std::array<Word, kWordSlots> words{};
	std::optional<Menu> menu;
	std::optional<YesNo> yesNo;
	std::optional<std::uint8_t> tint;  // 103 30's palette for its rectangle of the room's front layer
	bool lights = false;               // 103 31's task on the back layer, until 32
	std::uint8_t backY = 0;            // the back layer's y, one down each tick of the task, wrapping at 256
	bool backTicks = false;            // the task ticks in this frame: every second frame
	// The camera's point: the room's pixel at the screen's top left, which follows the player's person; it keeps its
	// last place while slot kPlayerSlot is empty (frontier-scripts.md, The pictures).
	std::int16_t cameraX = 0, cameraY = 0;
	std::optional<FactoryScreenState> factoryScreen;  // 95's or 98's, stepped by the keys while 95 or 98 waits
	std::optional<SceneEffect> effect;
	std::array<std::optional<Particles>, kParticleSlots> particles{};
	std::optional<Shake> shake;
	std::optional<std::uint16_t> music;  // 88's, for whoever plays music to take
	bool musicChanging = false;          // until whoever plays music has made 88's change
	bool waitIcon = false;               // 119 until 120: the box's waiting icon
	bool videoWork = false;              // 108 until 111: the battle video's work (no video is kept)
	std::optional<FacilityBattle> battle;     // 135's, for whoever runs the engine to make; cleared when it ends
	std::optional<BattleResult> battleResult;  // set as it ends, for 136 and 155
	FacilityFought fought;
	std::optional<ArcadeBoard> arcadeBoard;  // while 195 waits

	bool operator==(const State &) const = default;
};

}  // namespace pt::frontier
