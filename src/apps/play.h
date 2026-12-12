#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "assets/zone.h"
#include "assets/zone_camera.h"
#include "assets/zone_people.h"
#include "cache/store.h"
#include "formats/event.h"
#include "formats/save.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "formats/trade.h"
#include "fs/tree.h"
#include "render/renderer.h"
#include "rom/rom.h"
#include "script/looks.h"
#include "script/runner.h"
#include "script/state.h"
#include "sim/field.h"
#include "sim/form.h"
#include "sim/mart.h"
#include "sim/traded.h"
#include "sim/wild.h"

// The first playable build (docs/design/play.md): the field's step, the zone drawn around the player through the
// field camera, the player's character, and the zone's people standing as placed. Shared by pt_play's window, its
// pictures and its benchmark, so that R1 measures what is played.
namespace pt::apps {

struct PlayOptions {
	std::filesystem::path rules = "scripts/field";
	std::uint16_t zone = 0;
	std::uint16_t previousZone = 0;  // as sim::FieldState's, from the save
	formats::LocationRecord returnPoint{};  // as sim::FieldState's, from the save
	bool fastGear = false;
	std::uint16_t registered = 0;  // the item on Y, from the save
	std::optional<std::array<std::int32_t, 2>> at;  // a tile; by default the zone's first warp
	std::uint16_t look = 0;  // the player's character, by the look table: 0 the boy, 263 the girl
	sim::Facing facing = sim::Facing::Down;
	// The flags and variables people are placed by: a new game's (none set, all 0) unless a save gives them.
	script::ScriptState scripts;
	// The player's name in the game's character codes, 0xFFFF after the last (block 0's 0x68), which command 205 puts
	// into a message buffer. None unless a save gives it. The scripts' state says only what a buffer holds; the names
	// stay here, as the save does not change them in play.
	std::array<std::uint16_t, 8> playerName = filledName();
	// The save's other name (block 0's 0x27E8), the rival's, which command 206 puts into a message buffer; as above.
	std::array<std::uint16_t, 8> rivalName = filledName();
	// The player's party, in order, as battlers (docs/re/saves.md, Party entry): none unless a save gives it. Types are
	// taken from the ROM when a battle starts.
	std::vector<sim::battle::Battler> party;
	std::uint32_t trainerId = 0;  // the player's, from the save
	std::uint32_t money = 0;
	std::uint8_t badges = 0;                                // a bit per badge
	// Whether a party member's virus byte is set (saves.md, Party entry); caught ones never have it here.
	bool infected = false;
	std::uint16_t respawn = sim::wild::homeRespawn;         // where a lost battle wakes the player
	std::uint8_t repel = 0;                                 // a repel's steps left
	std::uint8_t eggSteps = 0;                              // the egg cycle's steps (sim::eggs::step)
	std::array<std::vector<formats::ItemSlot>, formats::pocketCount> bag{};
	std::uint8_t currentBox = 0;                            // the PC's, from the save
	std::array<bool, sim::wild::boxSlotCount> boxFilled{};  // the PC's slots that hold a Pokémon, from the save
	// The battery save play started from, as read and as its file's bytes, which Game::saveBytes saves into. None
	// for a new game.
	sim::wild::DexBits dexCaught{}, dexSeen{};  // the Pokédex's bits, from the save
	sim::wild::PlayTime playTime{};             // from the save
	// The game clock's date (year - 2000, month, day), which a catch is met on; the harness's clock by default.
	std::array<std::uint8_t, 3> date{26, 1, 1};
	std::optional<formats::Save> startSave;
	std::vector<std::uint8_t> saveFile;
	// The game's clock: the hour picks the wild species, and only 12 is measured (sim::grassStep).
	std::uint8_t hour = 12;
	// The field generator's state at the start. The game's is not known (O39).
	std::uint32_t fieldSeed = 0;

	static constexpr std::array<std::uint16_t, 8> filledName() {
		std::array<std::uint16_t, 8> out{};
		out.fill(0xFFFF);
		return out;
	}
};

// Where a battery save's player stands and its flags and variables (docs/re/saves.md), into `options`: the zone,
// the tile the game starts the player on when the save is continued, the facing, the player's name and gender, and the
// party, the PC boxes; `options.startSave` keeps the save. The rest of `options` is kept.
[[nodiscard]] rom::Result<void> startFromSave(const formats::Save &save, PlayOptions &options);

// Command 233's answer for the scripts (script::Input::trainerKind): the word at +0x10 of trainer `index`'s record
// in poketool/trainer/trdata.narc (docs/re/game-scripts.md), none past the archive or for a short record.
[[nodiscard]] rom::Result<script::TrainerKind> trainerKinds(const fs::Tree &tree);

// A row of a shop of goods: its price in the shop's currency, and its name's and description's entries (Goods: bank
// kGoodsBank; Seals: sim::mart::kSealNames and kSealDescriptions; Points: the item's).
struct GoodsRow {
	std::uint32_t price = 0;
	std::uint16_t name = 0, description = 0;
	bool operator==(const GoodsRow &) const = default;
};
// What a shop of goods sells (Game::goodsStock): its kind, its numbers in order and their rows.
struct GoodsStock {
	sim::mart::GoodsKind kind = sim::mart::GoodsKind::Goods;
	std::vector<std::uint16_t> numbers;
	std::vector<GoodsRow> rows;
};
// A shop of goods' list from the ROM's data, with each number's price, name and description.
[[nodiscard]] rom::Result<GoodsStock> goodsStockOf(const sim::mart::GoodsData &data, sim::mart::GoodsKind kind,
												   std::size_t list);
// Requests play makes nothing for yet, served in the frame they are asked so that no script waits for ever: 527's tram
// ride ends at once with 527's new stop and no ride drawn (O128); 573's trip becomes 190's warp to where it leaves the
// player, no ship drawn (O137); 473's list of leaders (A other than 0) closes, none drawn (O142); the screens of 169,
// 170 and 738 close, none drawn (O153). 800's swirl stays, drawn, until the runner ends it. 437's records screen,
// 473's streaks and 712's Battle Frontier record stay open for their screens (RecordsPlay, TowerRecordPlay,
// FrontierRecordPlay), which close them.
// Returns whether 726 asked for the extra save data, which then counts as made, nothing written (O133).
[[nodiscard]] bool serveAtOnce(script::ScriptState &scripts);

// The phrase 782 edits and the words it may use (field-menus.md, The phrase screen): save section 10 + 0x754's kind,
// sentence and two words, and section 34's bits of the greetings and the trendy words unlocked. A new game's has no
// words and bank 441 entry 1, its own language's greeting, alone (`guess` for the phrase).
inline constexpr std::uint16_t kNoPhraseWord = 0xFFFF, kPhraseKind = 4;  // 782's kind
inline constexpr std::size_t kPhraseKindAt = 0, kPhraseSentenceAt = 1, kPhraseWordsAt = 2;
struct SavedPhrase {
	std::array<std::uint16_t, 4> phrase{0, 0, kNoPhraseWord, kNoPhraseWord};
	std::uint32_t greetings = 1U << 1, trendy = 0;
	bool operator==(const SavedPhrase &) const = default;
};
// 757's number as the font's codes (script-commands/700-799.md, Command 757): its decimal digits, after spaces or zeros
// up to its count of digits. The script runner refuses more digits than the count.
[[nodiscard]] std::vector<std::uint16_t> paddedDigits(const script::BufferNumber &number);
// 811's event bits (script::Input::partyEventSlots): bit X when party member X is in `saved` (by personality) with bit
// 0 of its section B + 0x18 set. A member play caught or was given is not in the save, so it has none (O132).
[[nodiscard]] std::uint8_t partyEventSlots(std::span<const sim::battle::Battler> party,
										   std::span<const formats::PartyMember> saved);
// 559's count (script::Input::ribbonCount): how many of the 80 ribbons some party member that is not an egg holds,
// by its entry in `saved` (by personality): bits 0-27 of section A + 0x1C, the u32 at B + 0x14 and bits 0-19 of
// C + 0x18 (script-commands/500-599.md, Command 559). A member not in the save holds none (O132).
[[nodiscard]] std::uint8_t partyRibbonCount(std::span<const sim::battle::Battler> party,
											std::span<const formats::PartyMember> saved);
// The u32s of the party entry that hold the ribbon bits, in script::kRibbonRuns' order: section (A 0, B 1, C 2) and
// offset (script-commands/500-599.md, Commands 560, 561 and 563).
inline constexpr std::array<std::pair<std::size_t, std::size_t>, 3> kRibbonWords{{{0, 0x1C}, {1, 0x14}, {2, 0x18}}};
// 560's words (script::Input::partyRibbons): each member's ribbon u32s, from its entry in `saved` (by personality;
// none for a member not in the save), with the ribbons in `kept` set.
[[nodiscard]] std::vector<std::array<std::uint32_t, 3>> partyRibbonWords(std::span<const sim::battle::Battler> party,
																		  std::span<const formats::PartyMember> saved,
																		  std::span<const script::RibbonKept> kept);
// 695's marks (script::Input::partyBadSlots): bit X when party member X is in `saved` (by personality) with bit 2 of
// its word at + 4 set. An entry whose checksum fails is refused when the save is read, and play makes no bad data, so
// no other member is marked (O134).
[[nodiscard]] std::uint8_t partyBadSlots(std::span<const sim::battle::Battler> party,
										 std::span<const formats::PartyMember> saved);

// The game's word for a battle's outcome, which 236, 237 and 700 read (script::battleEnd; script-commands/700-799.md,
// Command 700): a catch 4 and a run 5, as tools/harness/view_battle_caught.py saw the battle's own result.
[[nodiscard]] std::uint32_t battleResult(sim::wild::Outcome outcome);

// Where a walkway prop stands and how it is turned at `rotation` (field-movement.md, Walkways): at its tile's middle,
// in scene units, raised half a tile with flag bit 3, and turned about y, or x with bit 3, by its flags' quarter turns
// (bits 0-1) and the rotation's (in quarter turns, walkwayQuarters), taken away with bit 2; the angle in radians.
inline constexpr std::uint8_t kWalkwayQuarters = 0x3, kWalkwayBack = 0x4, kWalkwayAboutX = 0x8;
struct WalkwayPlace {
	std::array<float, 3> at{};
	float angle = 0;
	bool aboutX = false;
};
[[nodiscard]] WalkwayPlace walkwayPlace(const sim::WalkwayProp &prop, float rotation);
// The walkways' rotation as drawn, in quarter turns: the rotation, and during 374's turn short of it by the steps to
// come, a 1/64 turn every kWalkwayStepFrames frames, the first kWalkwayFirstStep frames after the 374, so the last
// comes the frame before the turn ends (overworld-view.md, The Sunyshore Gym's walkways; field_walkway_turn.py).
inline constexpr std::uint16_t kWalkwayStepFrames = 2, kWalkwayStepsPerQuarter = 16, kWalkwayFirstStep = 3;
[[nodiscard]] float walkwayQuarters(const script::Walkways &walkways);

// A Great Marsh visit's end by steps or balls (script-commands/500-599.md, Commands 514 and 795): kMarshTimeUpScript
// once a step brings the steps to kMarshStepLimit, kMarshNoBallsScript for a step taken with no balls left.
inline constexpr std::uint16_t kMarshStepLimit = 500, kMarshTimeUpScript = 8801, kMarshNoBallsScript = 8802;
// A Marsh battle that ends with no balls left starts kMarshNoBallsScript after a catch, kMarshOutOfBallsScript
// otherwise (Game::choose).
inline constexpr std::uint16_t kMarshOutOfBallsScript = 8809;
// A step that ended on a tile while flag kMarshFlag is set: with balls left, the steps gain one. Gives the script that
// ends the visit, if this step ends it.
[[nodiscard]] rom::Result<std::optional<std::uint16_t>> marshStep(script::ScriptState &scripts);

// How many of the PC's box slots hold a Pokémon, for 594 (script-commands/500-599.md, Command 594).
[[nodiscard]] std::uint16_t filledBoxSlots(const sim::wild::State &wild);

// Each party member's five contest conditions, for 641 (script-commands/600-699.md, Command 641): a Pokémon received in
// an in-game trade has its record's (sim::trade::Traded::contest, found by personality), and every other one 0, as
// nothing in play raises them yet.
[[nodiscard]] std::vector<std::array<std::uint8_t, script::kConditions>> partyConditions(const sim::wild::State &wild);

// The door models 360 looks for: the 20 build_model.narc members in a table of overlay 5 (script-commands/300-399.md,
// Commands 360-364).
inline constexpr rom::CodeTable kDoorModelTable{5, 0x27D14};
inline constexpr std::uint32_t kDoorModelCount = 20;
// The prop whose texture animations 572 plays (script-commands/500-599.md, Command 572): loaded with its poses as doors
// are. Its pose steps every kPropPoseFrames frames from kPropFirstFrame after the 572 and goes round as many times as
// 572's set (4, or 3 in the Battle Tower; overworld-view.md, 572's prop).
inline constexpr std::uint32_t kAnimatedPropModel = 0x1F2;
// The models of 604's lifts (field-movement.md, Lifts): Iron Island's and the League's. The ride moves the first
// placed in the scene.
inline constexpr std::array<std::uint32_t, 2> kLiftModels{0x102, 0x1F6};
// The fades of the Escape Rope, Dig, Teleport and Fly (field-menus.md, Escape Rope; field-movement.md, From the party
// menu), as tools/harness/bag_use_rope.py and field_move_spin.py saw them: a fade takes kUseFadeSteps steps (Fly's
// first, from its town map, fewer), one every kUseFadeStepFrames frames, its first kUseFadeStepFrames frames after the
// frame given (counting the A as 1). The bag, the party menu or the town map fades to black and the field back from it;
// later the field fades to white (Teleport's to black) and, after the warp, back.
inline constexpr std::uint32_t kUseFadeSteps = 6, kUseFadeStepFrames = 2, kFadeLevels = 16;
struct UseFadeFrames {
	std::uint16_t out = 0, outBack = 0;  // the fade from the menu to black, and the field's back from it
	std::uint32_t outSteps = kUseFadeSteps;
	std::uint16_t warp = 0;                  // the fade before the warp
	std::optional<std::uint16_t> warpBack;  // and back after it; none: after the use ends (the Escape Rope's)
	bool warpWhite = true;                  // to white, else to black
};
inline constexpr UseFadeFrames kRopeFadeFrames{7, 90, kUseFadeSteps, 260, std::nullopt, true};
inline constexpr UseFadeFrames kDigFadeFrames{5, 87, kUseFadeSteps, 377, 545, true};
inline constexpr UseFadeFrames kTeleportFadeFrames{4, 86, kUseFadeSteps, 376, 543, false};
inline constexpr UseFadeFrames kFlyFadeFrames{21, 103, 4, 309, 486, true};
// How far the screen is faded to black and to white, 0-16 each.
struct UseFade {
	std::uint8_t black = 0, white = 0;
	bool operator==(const UseFade &) const = default;
};
// The fades now: those of the Escape Rope, Dig, Teleport or Fly in use, or the Escape Rope's white going back after it
// ended on field frame `ropeEndedOn`.
[[nodiscard]] UseFade useFade(const sim::FieldState &state, std::optional<std::uint64_t> ropeEndedOn);
inline constexpr std::uint16_t kPropFirstFrame = 5, kPropPoseFrames = 2;
[[nodiscard]] rom::Result<std::vector<std::uint32_t>> doorModels(const rom::Image &image);
// Each sound's player and length, and each species' cry's, from the ROM's sound archive (docs/re/sound.md, Length).
struct SoundLengths {
	script::SoundOf sounds, cries;
};
[[nodiscard]] rom::Result<SoundLengths> soundLengths(const fs::Tree &tree);

// Makes the bag changes scripts asked for (123, 124), in order; stops at the first one the bag refuses.
[[nodiscard]] rom::Result<void> applyItems(sim::bag::Bag &bag, std::span<const std::uint8_t> pockets,
										   std::span<const script::ItemChange> changes);
// Sets the bag's answers for 123-126 and 128 (script-commands/100-199.md, Commands 123 and 124, 125 and 126, 127 and
// 128), with the changes still pending made first. `bag` and `pockets` must outlive `input`'s use.
void giveBag(script::Input &input, const sim::bag::Bag &bag, std::span<const std::uint8_t> pockets);
// What 480 and 484 read of save section 23 (script::Input::towerBest, frontierMarks and frontierByte): `save`'s, or a
// new game's zeros where there is none (script-commands/400-499.md, Commands 480 and 484). 709 and 721 never clear
// record 0.
void giveFrontier(script::Input &input, const formats::Save *save);
// What 302 and 303 ask of save section 14 (script::Input::usedRecords and usedPhotos): `save`'s, or none in use where
// there is none, as a new game marks none (script-commands/300-399.md, Commands 302 and 303; new-game.md).
void giveUsedRecords(script::Input &input, const formats::Save *save);
// What 655 asks of the Hall of Fame (script::Input::fameEntries): `save`'s count, none where its ring is broken, or a
// new game's 0 where there is none (script-commands/600-699.md, Command 655; saves.md, The Hall of Fame).
void giveFameEntries(script::Input &input, const formats::Save *save);
// What 591 and 593 read of the PC's slots (script::Input::boxMembers, script-commands/500-599.md, Commands 590, 591
// and 593): `save`'s, or a new game's empty boxes where there is none, with each of `boxed` laid over its slot.
void giveBoxMembers(script::Input &input, const formats::Save *save, std::span<const sim::wild::Boxed> boxed);

// The inverse of a column-major 4x4 matrix, by elimination; none if it has none.
[[nodiscard]] std::optional<render::Matrix> inverse(const render::Matrix &m);

// The message box as the simulation sees it (play.md, Talking): the message the scripts asked for, its page and how
// many it has, and how far the page has printed. A page ends at a wait for a new box or a scroll (play.md, O35). A
// press of Confirm while the page prints speeds it up; on a printed page but the last it turns the page; neither
// reaches the scripts.
// What each message buffer holds as the message is shown, in the game's character codes: a buffer command (group
// 0x01) in the text draws buffer n, its first parameter.
using MessageBuffers = std::array<std::vector<std::uint16_t>, script::bufferCount>;

struct MessageBox {
	std::optional<script::Message> shown;
	std::uint16_t page = 0;
	std::uint16_t pages = 1;
	// Taken when the message is shown, as the game puts the buffers into the text then. Not saved: load() takes them
	// again from the scripts' buffers.
	MessageBuffers buffers;
	std::uint8_t frame = 0;  // the frame the player chose (options.md); kept from the scripts' options word
	// Printing (options.md, Text speed): the page's letters printed, the frames until the next, whether that is the
	// box's first letter, and a fresh press's speed-up (frames until its letter, then 0 while the key stays held).
	std::uint16_t letters = 0;
	std::uint8_t wait = 1;
	bool first = true;
	std::optional<std::uint8_t> sped;
	bool held = false;          // Confirm or Cancel held the frame before
	std::vector<bool> breaks;   // the page's letters, true at a line break; not saved: load() takes them again
	bool operator==(const MessageBox &) const = default;
	[[nodiscard]] bool printed() const { return letters >= breaks.size(); }
	// The last page has printed: command 44's wait for the text to be out ends.
	[[nodiscard]] bool out() const { return shown && page + 1 >= pages && printed(); }
};

// The value of the floor box's variable that closes it (script-commands/200-299.md, Command 285;
// tools/harness/field_floor_box.py).
inline constexpr std::uint16_t kFloorBoxClosed = 0xFFFF;

// The sound a press that turns the box's page plays (tools/harness/message_frame.py).
inline constexpr std::uint16_t kPageSound = 1500;

// How many pages a message has: one more than its waits for a new box or a scroll that have text after them.
std::uint16_t pagesOf(const formats::Message &message);

// The field message box's art, from the ROM (play.md, Talking; tools/harness/message_frame.py): the frame's tiles and
// colours, members style + 2 and style + 25 of graphic/pl_winframe.narc, and the window's colours, member 7 of
// graphic/pl_font.narc (paper 15, letters 1, their shadow 2). The style is the player's option; 0 until the save's
// options are read (O35).
struct MessageArt {
	formats::g2d::Tiles frame;
	std::array<std::uint16_t, 16> frameColors{}, windowColors{};
};
// Styles 0-19: the archive holds 20 frame tile sets of one size (members 2-21) and 20 palettes (25-44); the option's
// 5 bits could name 32 (play.md, Talking).
inline constexpr std::uint8_t kFrameStyles = 20;
[[nodiscard]] rom::Result<MessageArt> readMessageArt(const fs::Tree &tree, std::uint8_t style = 0);

// The message box's picture: the screen's tile rows 18-23, its whole width. The frame around a window 27 tiles wide
// and 4 high at tile (2, 19); page `page` of `message` in `font` from the window's top left, lines 16 rows apart.
// Lines end at line breaks; a buffer command (group 0x01) draws buffer n of `buffers` where it stands (play.md,
// Talking); the colour command (0xFF00) draws the letters after it in the window's colours 2p+1 and 2p+2, 255 in 1
// and 2; other commands are not drawn, nor the page arrow (O35). The frame's colour 0 is transparent.
inline constexpr render::Extent kMessageBox{256, 48};
inline constexpr std::array<std::uint32_t, 2> kMessageBoxAt{0, 144};  // on the DS's screen, from its top left
// The window's first tile column and its width in tiles: the field's, or another screen's (starter-screen.md).
struct MessageWindow {
	std::uint32_t column = 2, width = 27;
};
// Only the page's first `letters` letters are drawn, as lettersOf counts them.
render::Picture messagePicture(const formats::Message &message, std::uint16_t page, const formats::Font &font,
							   const MessageArt &art, const MessageBuffers &buffers = {}, MessageWindow window = {},
							   std::size_t letters = std::numeric_limits<std::size_t>::max());
// One frame of a box's printing at `each` frames a letter (options.md, Text speed; sim::options::letterFrames);
// `held`, Confirm held this frame.
void printFrame(MessageBox &box, std::uint8_t each, bool held);

// How many letters page `page` of `message` prints, one at a time: its characters, a buffer's characters where it
// stands, and each line break.
[[nodiscard]] std::size_t lettersOf(const formats::Message &message, std::uint16_t page, const MessageBuffers &buffers = {});
// The same letters in order, true for each line break.
[[nodiscard]] std::vector<bool> lineBreaksOf(const formats::Message &message, std::uint16_t page,
											 const MessageBuffers &buffers = {});

// The simulation: the field's state and its step. Knows nothing of drawing.
class Game {
	// A key only the class can make: its factory constructs through make_unique, which needs a public constructor.
	struct Made {
		explicit Made() = default;
	};

public:
	Game(Made, std::unique_ptr<sim::FieldWorld> world, std::filesystem::path rules, std::array<std::uint16_t, 8> playerName,
		 std::array<std::uint16_t, 8> rivalName)
		: world_(std::move(world)), rules_(std::move(rules)), playerName_(playerName), rivalName_(rivalName) {}
	[[nodiscard]] static rom::Result<std::unique_ptr<Game>> create(const rom::Image &image, const PlayOptions &options);
	Game(const Game &) = delete;
	Game &operator=(const Game &) = delete;

	// One frame, as play.md (Talking) orders it: Confirm talks to the person ahead, turns the box's page, or is the
	// scripts' press; the scripts' frame; what they asked of the field; the field's step; then, if the player walked
	// onto a new tile while no script runs, the wild encounter check (sim::wild::arrive), which may start a battle. A
	// script that fails is dropped with every running script, so the player is not held for ever, and its error kept
	// for scriptError(). On any other error the state is unchanged. While a battle is on, the field, its people and
	// the scripts wait: a step changes nothing. So it is in a double battle.
	// `held`: Confirm is held this frame, for the box's speed-up (a held Cancel is the input's run).
	[[nodiscard]] rom::Result<void> step(const sim::FieldInput &input, bool confirm = false, bool held = false);
	// One turn of the battle that is on, with the player's choice (sim::wild::choose). When it ends, the field goes on
	// from where it stood; HP and PP are back in the party. A lost wild battle wakes the player at the respawn
	// (battle.md, Losing): the field moves there facing up, flag 0x961 is cleared, variable 0x403F set to 0, and the
	// field script of home (0x7E4) or the Pokémon Center (0x7E5) starts. On an error the state is unchanged.
	[[nodiscard]] rom::Result<sim::battle::Turn> choose(const sim::wild::Choice &choice);
	// One turn of the double battle that is on, with the moves of battlers 0 and 2 (sim::wild::chooseDouble); its end
	// as choose's. On an error the state is unchanged.
	[[nodiscard]] rom::Result<sim::battle::Turn> chooseDouble(const std::array<sim::battle::Choice, 2> &choices);
	// Party member `member` in for the double battle's fainted battler that waits (sim::wild::replaceDouble). On an
	// error the state is unchanged.
	[[nodiscard]] rom::Result<void> replaceDouble(std::uint8_t member);
	// The answer to SHIFT's question after a trainer's send-in (sim::wild::answer): a member to send in, or none. On an
	// error the state is unchanged.
	[[nodiscard]] rom::Result<void> answer(std::optional<std::uint8_t> member);
	// The mart a script opened (commands 327 and 328), which waits until closeShop(): what it sells, by the badges
	// now (script::shopItems). An error when no shop is open or the ROM's list is refused.
	[[nodiscard]] rom::Result<std::vector<std::uint16_t>> shopStock() const;
	// Each item's price and bag pocket, by item.
	std::span<const std::uint16_t> prices() const { return prices_; }
	std::span<const std::uint8_t> itemPockets() const;
	// A purchase or a sale at the open mart (sim::mart): returns whether a Premier Ball came, or the money received.
	// On an error, or with no shop open, nothing changes.
	[[nodiscard]] rom::Result<bool> buy(std::uint16_t item, std::uint16_t count);
	[[nodiscard]] rom::Result<std::uint32_t> sell(std::uint16_t item, std::uint16_t count);
	// The mart closes and its script goes on at the next step.
	void closeShop() { scripts_.shop.reset(); }
	// The shop of goods a script opened (commands 329, 330 and 728), which waits until closeGoodsShop(): what it sells
	// (shop-screen.md, Shops of goods). An error when none is open or the ROM's list is refused.
	[[nodiscard]] rom::Result<GoodsStock> goodsStock() const;
	// What pays at the open shop of goods: the Battle Points at 728's, else the money.
	[[nodiscard]] std::uint32_t goodsFunds() const;
	// A purchase at the open shop of goods (sim::mart::buyGoods): made, or refused for want of money or room. On an
	// error, or with no shop open, nothing changes.
	[[nodiscard]] rom::Result<sim::mart::GoodsRefusal> buyGoods(std::uint16_t number, std::uint16_t count);
	void closeGoodsShop() { scripts_.goodsShop.reset(); }
	// The records screen 437 opened (ScriptState::recordsScreen) is done: its script goes on.
	void closeRecords() { scripts_.recordsScreen.reset(); }
	// 473's Battle Tower record (ScriptState::towerRecord) is done: its script goes on.
	void closeTowerRecord() { scripts_.towerRecord.reset(); }
	// 712's Battle Frontier record (ScriptState::frontierRecord) is done: its script goes on.
	void closeFrontierRecord() { scripts_.frontierRecord.reset(); }
	// The player's name, as the save or a new game gives it.
	[[nodiscard]] const std::array<std::uint16_t, 8> &playerName() const { return playerName_; }
	// The Battle Frontier's u16 records by id of the save play started from (save section 23; records-screen.md,
	// The Battle Frontier's record), or a new game's zeros, with those 709 and 721 cleared at 0.
	[[nodiscard]] std::array<std::uint16_t, formats::kFrontierRecords> frontier() const;
	// The goods, seals and Battle Points held (shop-screen.md, Shops of goods): the save's, written back on saving.
	[[nodiscard]] const sim::mart::Holdings &goodsHeld() const { return goodsHeld_; }
	// The phrase 782 edits and the words it may use (SavedPhrase): the save's, written back on saving.
	[[nodiscard]] const SavedPhrase &phrase() const { return phrase_; }
	// 782's phrase screen closes: CONFIRM with its two words writes 1 to 782's variable and keeps the phrase, kind
	// 782's, its sentence as it was; none leaves both as they were. The script goes on at the next step. Refused
	// with no phrase screen open.
	[[nodiscard]] rom::Result<void> closePhrase(std::optional<std::array<std::uint16_t, 2>> words);
	// 299's autograph screen closes with YES (field-menus.md, The autograph screen): `canvas` becomes the trainer
	// card's signature (section 19 + 0x20), written back on saving, and game record 0x72 counts one more, up to its
	// cap. The script goes on at the next step. Refused with no autograph screen open.
	using Signature = std::array<std::uint8_t, formats::signatureBytes>;
	[[nodiscard]] rom::Result<void> closeAutograph(const Signature &canvas);
	// 428's scene closes (field-menus.md, The hatch scene): the party's first ready egg hatches (hatch), and a
	// nickname with letters other than spaces becomes its nickname and counts game record 0x31. The script goes on at
	// the next step. Refused with no hatch scene open.
	[[nodiscard]] rom::Result<void> closeHatch(std::vector<std::uint16_t> nickname);
	// The options screen closed with `word` as the options word (options.md).
	void setOptions(std::uint16_t word);
	// The starter screen 180 opened closes with the ball at `cursor` (0-2) picked (script::chooseStarter); its script
	// goes on at the next step. Refused with no screen open or a cursor past 2.
	[[nodiscard]] rom::Result<void> chooseStarter(std::uint8_t cursor);
	// The party screen 677 opened closes with member `slot` picked, or none (script::choosePartyMember); its script
	// goes on at the next step. Refused with no screen open or a slot past the party.
	[[nodiscard]] rom::Result<void> choosePartyMember(std::optional<std::uint8_t> slot);
	// 187's naming screen closes with `name` (character codes): none, or only spaces, keeps the member's nickname;
	// another becomes it (script::nameChosen; script-commands/100-199.md, Command 187).
	[[nodiscard]] rom::Result<void> nameMember(std::vector<std::uint16_t> name);
	// Starts script `number` (the field menu's Save runs a common one; one below 2000 is the zone's own), from the next
	// step, with `reply` for its 399 to write (game-scripts.md, The SAVE script). Refused while a script runs or a
	// battle is on.
	[[nodiscard]] rom::Result<void> startScript(std::uint16_t number, std::optional<std::uint16_t> reply = {});
	// The party menu's field moves (field-movement.md, From the party menu): its check of `use` here, and the use by
	// party member `slot` on the frame of the A that picks it. Teleport goes to the outside tile of the place to wake
	// (sim::wild::respawnOf). Sweet Scent's end, in step, starts a battle or script 2028.
	[[nodiscard]] rom::Result<sim::UseCheck> checkUse(sim::PartyUse use) const;
	// The open towns' outside tiles, where Fly may land (sim::FieldWorld::flyTowns).
	[[nodiscard]] rom::Result<std::vector<sim::Location>> flyTowns() const;
	// Fly lands at `to`, the town the map chose.
	[[nodiscard]] rom::Result<void> use(sim::PartyUse use, std::uint8_t slot, std::optional<sim::Location> to = {});
	// The item on Y (sim::FieldState::registered), and the bag's REGISTER setting it (0 for none).
	[[nodiscard]] std::uint16_t registered() const { return state_.registered; }
	void setRegistered(std::uint16_t item) { state_.registered = item; }
	// The bag's TRASH: takes `count` of `item` out of the bag (pocket-screen.md, Trash).
	[[nodiscard]] rom::Result<void> throwAway(std::uint16_t item, std::uint16_t count);
	// GIVE (field-menus.md, Giving an item): 1 of `item` leaves the bag for party member `member`, whose old item goes
	// back into the bag. Refused, and nothing changes, when the bag holds none or the old item does not fit.
	[[nodiscard]] rom::Result<void> giveItem(std::uint8_t member, std::uint16_t item);
	// USE on medicine for party member `member` (field-menus.md, Medicine): one item leaves the bag and its effect is
	// made (sim::medicine::effect). An error where it would have no effect.
	[[nodiscard]] rom::Result<void> useMedicine(std::uint8_t member, std::uint16_t item);
	// The repels (Repel, Super Repel, Max Repel), which the bag uses itself, by their item numbers, and the Escape
	// Rope (field-menus.md, Repel and Escape Rope).
	static constexpr std::array<std::uint16_t, 3> kRepels{79, 76, 77};
	static constexpr std::uint16_t kEscapeRope = 78;
	// Whether a repel's steps are left (sim::wild::State::repel).
	[[nodiscard]] bool repelWorks() const { return wild_.repel != 0; }
	// USE on a repel: its steps are its record's byte 3 (100, 200 or 250). Refused while one works, and for an item
	// that is not a repel. The item leaves the bag when its message closes (FieldMenus::takeUsedUp, throwAway).
	[[nodiscard]] rom::Result<void> useRepel(std::uint16_t item);
	// USE on the Escape Rope, after its check (checkUse with sim::PartyUse::EscapeRope) allowed it: one leaves the bag,
	// and the field warps as Dig does.
	[[nodiscard]] rom::Result<void> useRope();
	// The message the Escape Rope's check gives for `check` (bank, entry); none when it is allowed.
	[[nodiscard]] static std::optional<script::Message> ropeRefusal(sim::UseCheck check);
	// The Bicycle's check here, and its use: on or off the bike (sim::FieldWorld::bikeCheck and useBike).
	[[nodiscard]] rom::Result<sim::BikeCheck> checkBike() const;
	[[nodiscard]] rom::Result<void> useBike();
	// Y, the registered item (field-movement.md, The bicycle), when the field is still and no script runs: nothing
	// with flag 0x979 or in zone 0x1ED; with nothing registered, the message that a key item can be registered; the
	// Bicycle's check, then its use or the refusal's message. The message holds the player until A, B or a direction
	// closes it. Other items do nothing yet (O112).
	[[nodiscard]] rom::Result<void> pressItem();
	// The message the Bicycle's check gives for `check` (bank, entry); none when it is allowed.
	[[nodiscard]] static std::optional<script::Message> bikeRefusal(sim::BikeCheck check);
	// The answer to 301's request (ScriptState::saveAsked): the bytes the caller wrote to the file, or none when the
	// write failed. The written bytes are the next save's base, as the game alternates halves.
	void saveFinished(std::optional<std::vector<std::uint8_t>> written);
	// Pins for a test (CLAUDE.md, Randomness): the field generator, the step counter, the seed of the next battle.
	struct Pins {
		std::optional<std::uint32_t> field{}, battleSeed{};
		std::optional<std::uint8_t> steps{};
	};
	void pin(const Pins &pins);
	// The rules again from their folder; on an error the old rules stay.
	[[nodiscard]] rom::Result<void> reload();
	// A screen that closed the field (the bag, the party, the Pokédex) closed: the field starts again, and the zone's
	// Start and Built level scripts run (field-movement.md, Level scripts). On an error the state is unchanged.
	[[nodiscard]] rom::Result<void> fieldStarted();

	const sim::FieldState &state() const { return state_; }
	// The Escape Rope's and Dig's fades now (apps::useFade). The frame the rope ended on is not in the saved state.
	[[nodiscard]] UseFade useFade() const { return apps::useFade(state_, ropeEnded_); }
	const script::ScriptState &scripts() const { return scripts_; }
	const MessageBox &box() const { return box_; }
	// The party, the field generator and the battle that is on, if one is: what battle drawing reads.
	const sim::wild::State &wild() const { return wild_; }
	// The game clock's hour, 0-23.
	[[nodiscard]] std::uint8_t hour() const { return hour_; }
	// One frame of play, whatever has it: the play time counts in every state (saves.md, Play time).
	void countFrame() { sim::wild::advance(wild_.playTime, 1); }
	const std::optional<sim::battle::BattleState> &battle() const { return wild_.battle; }
	const std::optional<sim::battle::BattleState> &doubles() const { return wild_.doubles; }
	// What the last step asked to be heard, in order: sound effects (the scripts' command 73, and the page turn's),
	// cries by species (command 76) and sounds to stop (command 74). Not part of the state: each step replaces them.
	struct Heard {
		std::vector<std::uint16_t> sounds, cries, stopped;
	};
	const Heard &heard() const { return heard_; }
	// What the scripts' buffers hold now, in character codes; for views, which show them as the game puts them in.
	[[nodiscard]] rom::Result<MessageBuffers> buffers() const { return buffersOf(scripts_); }
	// The last script that failed, with its command, until another fails; empty if none has.
	const std::string &scriptError() const { return scriptError_; }
	// The whole simulation state, the field's, the scripts' and the wild one's, as bytes; load() takes them back whole
	// or not at all.
	[[nodiscard]] std::vector<std::uint8_t> save() const;
	[[nodiscard]] rom::Result<void> load(std::span<const std::uint8_t> bytes);
	const std::filesystem::path &rules() const { return rules_; }
	// The battery save play started from (PlayOptions::startSave), or null for a new game.
	const formats::Save *startSave() const { return startSave_ ? &*startSave_ : nullptr; }
	// The battery save file with play saved in it as the game saves (formats::writeSave): the place, facing, saved
	// variables and flags, money, badges, respawn, bag, party and current box (docs/re/saves.md, Saving from play), and
	// the Battle Frontier's records and bits that 709 and 721 cleared. A Pokémon caught in play gets the entry the game
	// builds for a catch. The Pokédex's bits are written. The caller writes the file. Refused: no save to start from, a
	// battle on, and a catch whose saved entry cannot be built (its zone's background past the terrain table, saves.md,
	// A caught Pokémon's entry).
	[[nodiscard]] rom::Result<std::vector<std::uint8_t>> saveBytes() const;
	// Block 0's fields as play holds them now, for the trainer card (trainer-card.md): the save play started from (a new
	// Save for a new game) with the player's name, id and gender, money, badges, flags, the Pokédex and the play time.
	[[nodiscard]] formats::Save liveSave() const;

private:
	// Game record `record` counts one more, up to its cap. Refused without the caps.
	[[nodiscard]] rom::Result<void> countRecord(script::ScriptState &scripts, std::size_t record) const;
	// Score event `event`'s points go to the trainer score, capped. Refused without the points.
	[[nodiscard]] rom::Result<void> addScore(script::ScriptState &scripts, std::size_t event) const;
	// 428's hatch (field-movement.md, Egg cycles): the party's first egg whose counter is 0 hatches in `zone`, and
	// the player gives no nickname. Its catch record gets the zone's place, a Poké Ball and level 0; an egg from
	// the save gets a record for that place. Score event 0x16 if the species was not caught. Refused with no egg.
	[[nodiscard]] rom::Result<void> hatch(sim::wild::State &wild, script::ScriptState &scripts, std::uint16_t zone) const;
	// The entry the game builds for `b`, caught as `k` (saves.md, A caught Pokémon's entry).
	// The name a new entry gets: its species' name, with an egg's written over it (saves.md, An egg's entry).
	[[nodiscard]] rom::Result<std::array<std::uint16_t, 11>> speciesName(const sim::battle::Battler &b) const;
	// Party slot `slot` as 696 records it; none past the party.
	[[nodiscard]] std::optional<script::MemberNote> memberNote(std::uint16_t slot) const;
	[[nodiscard]] rom::Result<formats::PartyMember> caughtEntry(const sim::battle::Battler &b, const sim::wild::Catch &k) const;
	// The save's egg `m`, hatched in play as `b` (tools/harness/field_eggs.py): no egg bit or nickname bit, the species'
	// name, and `k`'s place, ball and level as met today; the egg's own place and date stay.
	[[nodiscard]] rom::Result<void> hatchedEntry(formats::PartyMember &m, const sim::battle::Battler &b,
												 const sim::wild::Catch &k) const;
	// A traded Pokémon's saved entry (trade.md, The swap): met in place 2001, the trade's trainer, language and contest
	// values, its held item and nickname.
	[[nodiscard]] rom::Result<formats::PartyMember> tradedEntry(const sim::battle::Battler &b,
															   const sim::trade::Traded &t) const;
	static constexpr std::uint16_t speciesNameBank = 412;
	// The white-out, after a lost wild battle (see choose()) or asked by 235, on copies: the player wakes at `wild`'s
	// respawn and its common script starts in place of any running script.
	[[nodiscard]] rom::Result<void> whiteOut(const sim::wild::State &wild, sim::FieldState &state,
											 script::ScriptState &scripts) const;
	// Takes `wild` after a battle's turn: when the battle ended, a script that started it reads its result, and a lost
	// wild battle wakes the player (choose).
	[[nodiscard]] rom::Result<void> afterTurn(sim::wild::State wild);
	// What the scripts are told on a frame with the player in `state`: `out` whether the box's text is out, `press`
	// whether A is the scripts' press, `pad` the pad's new presses (script::pad). It refers to `state`, which must
	// outlive it.
	[[nodiscard]] script::Input scriptInput(const sim::FieldState &state, const script::ScriptState &scripts, bool out,
											bool press, std::uint16_t pad) const;
	// Every Giratina of `party` takes its form by `rule` (sim::form::setGiratinaForms): after 808 and a white-out.
	[[nodiscard]] rom::Result<void> giratinaForms(std::vector<sim::battle::Battler> &party,
												  script::GiratinaForms rule) const;
	// Runs the zone's level script of `kind` (Entry, Built or Start), if it has one, to its end at once, as the game
	// does inside one call (field-movement.md, Level scripts), each wait of frames a call. One that fails or waits on
	// more than frames is dropped with its error kept (scriptError). The number 228 reads stays.
	[[nodiscard]] rom::Result<void> runLevel(const sim::FieldState &state, script::ScriptState &scripts,
											 sim::LevelKind kind) const;
	// The player entered `state.zone`, by warp or walk: its Entry script runs, then its people are placed again by the
	// flags and variables that set, with those 108 kept.
	[[nodiscard]] rom::Result<void> enterZone(sim::FieldState &state, script::ScriptState &scripts) const;
	// The field starts: the zone's Start script, then its Built script.
	[[nodiscard]] rom::Result<void> startField(const sim::FieldState &state, script::ScriptState &scripts) const;
	// What the scripts' buffers hold now, in character codes.
	rom::Result<MessageBuffers> buffersOf(const script::ScriptState &scripts) const;
	// The box for the message the scripts show now: kept if it is the one shown, else from its first page.
	[[nodiscard]] rom::Result<MessageBox> boxFor(const script::ScriptState &scripts, const MessageBox &box) const;
	// The box's page's letters, true at each line break (lineBreaksOf).
	[[nodiscard]] rom::Result<std::vector<bool>> breaksOf(const MessageBox &box) const;

	std::unique_ptr<sim::FieldWorld> world_;  // before the field, which asks it
	std::optional<sim::Field> field_;
	std::filesystem::path rules_;
	std::array<std::uint16_t, 8> playerName_;
	std::array<std::uint16_t, 8> rivalName_;
	script::Files files_;
	script::Commands commands_ = script::Commands::engine();
	std::function<rom::Result<rom::Bytes>(std::uint16_t)> banks_;  // members of pl_msg.narc
	script::TrainerKind trainerKind_;  // from trdata.narc
	script::TrainerText trainerText_;  // from trtblofs.narc and trtbl.narc
	std::vector<std::uint32_t> doorModels_;
	script::SoundOf soundOf_, cryOf_;  // from the sound archive
	script::LookTables looks_;  // 217 and 340-342's looks, from the ARM9 code
	// step's phases, in order (play_step.cpp).
	[[nodiscard]] rom::Result<bool> stepMessage(MessageBox &box, script::ScriptState &scripts,
												const sim::FieldInput &input, const sim::FieldInput &before, bool confirm,
												bool held, std::vector<std::uint16_t> &sounds);
	[[nodiscard]] rom::Result<void> runScripts(sim::FieldState &state, script::ScriptState &scripts,
											   const MessageBox &box, bool press, const sim::FieldInput &input,
											   const sim::FieldInput &before);
	[[nodiscard]] rom::Result<void> takeScriptChanges(sim::FieldState &state, script::ScriptState &scripts,
													  sim::wild::State &wild);
	// Into another zone: its entry, and after a warp (not a walk across the border) the field's start.
	[[nodiscard]] rom::Result<void> enterFrom(const sim::FieldState &state, sim::FieldState &next,
											  script::ScriptState &scripts);
	[[nodiscard]] Heard heardOf(const sim::FieldState &state, const sim::FieldState &next, script::ScriptState &scripts,
								std::vector<std::uint16_t> sounds);
	// The floor box closed by its variable, and 283's return point kept in the field's state.
	void keepBoxes(sim::FieldState &next, script::ScriptState &scripts) const;
	// Sweet Scent's wait ended: a battle on an encounter tile, otherwise its script.
	[[nodiscard]] rom::Result<void> endScent(const sim::FieldState &next, script::ScriptState &scripts,
											 sim::wild::State &wild);
	[[nodiscard]] rom::Result<void> endStep(const sim::FieldState &state, const sim::FieldState &next,
											script::ScriptState &scripts, sim::wild::State &wild,
											std::uint8_t &eggSteps);
	// Makes the trade 553 asked for in `wild`'s party (sim::trade::swap) and tells the script (script::tradeMade).
	[[nodiscard]] rom::Result<void> trade(sim::wild::State &wild, script::ScriptState &scripts) const;
	std::vector<std::uint16_t> scorePoints_;  // 608's points by event, from the ARM9 code
	std::vector<std::uint32_t> recordCaps_;   // 485's cap for each game record, from the ARM9 code
	std::vector<std::uint16_t> prizes_;       // 678's prize table, from the ARM9 code
	std::vector<std::uint16_t> ribbonFields_; // 560's and 561's ribbon table, from the ARM9 code
	std::vector<script::TutorMove> tutorMoves_;  // 742's and 748's table, from overlay 5
	std::vector<formats::trade::Record> trades_;  // fld_trade.narc's records, by trade
	std::vector<std::uint16_t> tradeWanted_;      // each trade's wanted species, for 550 and 552
	sim::form::Records formRecords_;  // the forms' own personal records (saves.md, Forms)
	std::vector<std::uint16_t> regionalDex_;  // each species' regional Pokédex number, from pl_pokezukan.narc
	std::unique_ptr<const sim::wild::World> wildWorld_;
	std::vector<std::uint16_t> prices_;  // by item, from wildWorld_
	sim::mart::GoodsData goods_;         // the shops of goods', from the ARM9 code and overlay 7
	sim::mart::Holdings goodsHeld_;
	SavedPhrase phrase_;
	std::optional<Signature> signature_;  // 299's, over the save's
	std::uint8_t eggSteps_ = 0;  // the egg cycle's steps (sim::eggs::step), the save's section 8 + 0x1DC
	// The marts' lists from the ARM9 code: 328's by list, 327's by the badge count, each as script::shopItems gave it.
	std::vector<script::Result<std::vector<std::uint16_t>>> martLists_, badgeMarts_;
	std::uint8_t hour_ = 12;
	bool infected_ = false;
	sim::FieldInput held_{};  // the input of the frame before, for newly pressed keys
	std::size_t glyphs_ = 0;  // of the font, which every character code must be within
	sim::FieldState state_;
	script::ScriptState scripts_;
	MessageBox box_;
	sim::wild::State wild_;
	std::optional<formats::Save> startSave_;
	std::array<std::uint8_t, 3> date_{};
	std::vector<std::uint8_t> saveFile_;
	std::optional<std::uint64_t> ropeEnded_;  // the field frame the last Escape Rope ended on (useFade)
	Heard heard_;
	mutable std::string scriptError_;  // a record for the player, not state: kept by const runs of level scripts too
};

// Which of a character's `frames` shows the state, from 0. Sets of 16 frames or more: four a facing, in the order up,
// down, left, right, the running ones from 16 (play.md). Sets of 4 to 15: one a facing.
// Fewer: the first.
// The keys a field input holds, as script::pad bits: the direction pad (+z is down) and run as B.
[[nodiscard]] std::uint16_t padHeld(const sim::FieldInput &input);
// The keys newly pressed this frame: those held now and not on the frame before, and A when confirm is pressed.
[[nodiscard]] std::uint16_t padPressed(const sim::FieldInput &now, const sim::FieldInput &before, bool confirm);

std::size_t characterFrame(const sim::FieldState &state, std::size_t frames = 32);
std::size_t characterFrame(const sim::Person &person, std::size_t frames = 32);

// A fixed walk for measuring and for pictures, running: a direction held until the player bumps into something or 256
// steps have gone, then another from a fixed sequence. The same states give the same walk.
class Tour {
public:
	sim::FieldInput next(const sim::FieldState &state);

private:
	std::uint32_t seed_ = 1;
	std::uint32_t way_ = 0;
	std::uint64_t held_ = 0;
};

// 670's break (docs/design/field-moves.md, Break): the archive of its models, and which frame of a posed break of
// `frames` frames shows `elapsed` frames after 670; none before the first or after the last.
inline constexpr const char *kBreakArchive = "graphic/hiden_effect.narc";
inline constexpr std::uint16_t kBreakFirstStep = 5;
[[nodiscard]] std::optional<std::size_t> breakFrame(std::uint16_t elapsed, std::size_t frames);

// The surfing player (docs/design/field-moves.md, Surf): the seated look for each walking look, the model of what the
// player rides, how high the seated player and the ride stand over the water `frames` steps in, and how high a hop
// lifts the player on its `frame`th frame.
// A walking look and the look it rides with.
struct RideLook {
	std::uint16_t walking = 0, riding = 0;
};
// The boy's 0, and the girl's 97 and 263, which name the same texture set (re/field-moves.md, Surfing).
inline constexpr std::array<RideLook, 3> kSurfLooks{{{0, 178}, {97, 179}, {263, 179}}};
[[nodiscard]] std::optional<std::uint16_t> surfLookOf(std::uint16_t walking);
// On the bike: the boy's 21, the girl's 98 (re/field-movement.md, The bicycle).
inline constexpr std::array<RideLook, 3> kBikeLooks{{{0, 21}, {97, 98}, {263, 98}}};
[[nodiscard]] std::optional<std::uint16_t> bikeLookOf(std::uint16_t walking);
inline constexpr const char *kSurfArchive = "data/mmodel/fldeff.narc";
inline constexpr std::uint32_t kSurfRide = 81;
// The seated look is drawn this much lower than the rise, and the ride this far south of the player.
inline constexpr float kSurfSeat = 8;
inline constexpr float kSurfRideSouth = 4;
[[nodiscard]] float surfRise(std::uint64_t frames);
[[nodiscard]] float hopHeight(std::uint16_t frame);
// A ledge's jump: the player's height in pixels on frame `frame` of the jump (field-movement.md, Ledges).
[[nodiscard]] float jumpHeight(std::uint16_t frame);

// A person's reflection (re/field-moves.md, Reflections): the person's own picture hung upside down below a
// reflective tile, darker, a little north of the feet, by the kind the tile's behaviour gives.
enum class Reflection : std::uint8_t { Ripple, Water, Still };
struct ReflectiveTile {
	std::uint8_t behaviour = 0;
	Reflection kind = Reflection::Water;
};
inline constexpr std::array<ReflectiveTile, 4> kReflectiveTiles{
	{{0x10, Reflection::Water}, {0x16, Reflection::Ripple}, {0x1D, Reflection::Still}, {0x2C, Reflection::Still}}};
struct ReflectionLook {
	float drop = 0;     // below the person's feet, in units
	bool wobbles = false;  // its width swings, or stays
};
inline constexpr std::array<ReflectionLook, 3> kReflectionLooks{{{12, true}, {16, true}, {12, false}}};  // by kind
inline constexpr float kReflectionBack = 7;  // north of the feet
// Its colors are this many 31sts of the person's.
inline constexpr std::uint8_t kReflectionShade = 25, kShadeFull = 31;
[[nodiscard]] std::optional<Reflection> reflectionOn(std::uint8_t behaviour);
// The reflection's width, 1 the person's, `frames` steps in: from 1 up to 1.125, down to 0.875 and back, 1/64 every
// second frame; 1 for a kind that does not wobble.
[[nodiscard]] float reflectionWidth(Reflection kind, std::uint64_t frames);

// The player's place in model units (a tile is 16), from sim::position.
std::array<float, 3> focusOf(const sim::FieldState &state);
std::array<float, 3> focusOf(const sim::Person &person);

// The zone around the player and its characters, made ready for one renderer. The cells near the player, and the
// characters their people wear, are made on a worker thread ahead of need: when the player nears the edge of what is
// loaded, and when the player stands near a warp to another grid, for its far side. Drawing never changes the state.
class PlayDrawing {
	// A key only the class can make: its factory constructs through make_unique, which needs a public constructor.
	struct Made {
		explicit Made() = default;
	};

public:
	PlayDrawing(Made, render::Renderer &renderer, const rom::Image &image, const fs::Tree &tree, cache::Store *store)
		: renderer_(renderer), image_(image), tree_(tree), store_(store) {}
	// The renderer, ROM, tree and store must outlive this. The store is used by one thread at a time.
	[[nodiscard]] static rom::Result<std::unique_ptr<PlayDrawing>> create(render::Renderer &renderer, const rom::Image &image,
																		   const fs::Tree &tree, cache::Store *store,
																		   const PlayOptions &options);
	PlayDrawing(const PlayDrawing &) = delete;
	PlayDrawing &operator=(const PlayDrawing &) = delete;
	~PlayDrawing();

	// A picture drawn over the field, after the message box: its top left and size in the DS screen's pixels, and its
	// texture, which the caller keeps until the picture that draws it has ended. Clear pixels show the field.
	struct Overlay {
		std::array<float, 2> at{}, size{};
		const render::Texture *texture = nullptr;
	};
	// The state's picture with the player, the state's people, the message box and the overlays in order. It views this
	// object until the next call.
	[[nodiscard]] rom::Result<render::Scene> at(const sim::FieldState &state, float aspect, const MessageBox &box = {},
												std::span<const Overlay> overlays = {});

	std::size_t triangles() const { return zoneIndices_ / 3; }
	std::size_t loads() const { return loads_; }
	// How many times at() had to make scenery on the spot, after the first, and the longest of those.
	std::size_t stalls() const { return stalls_; }
	double longestStallMs() const { return longestStallMs_; }
	// The longest a call to at() took after the first, waits and installing new scenery included.
	double longestCallMs() const { return longestCallMs_; }
	// Draws the player in the saving look (script-commands/600-699.md, Commands 600 and 601) while `saving`, from
	// ScriptState::savingLook. The boy's is look 198; the girl's is not known, and she keeps her look (O76).
	void wearSavingLook(bool saving) { saving_ = saving; }
	// Draws the doors scripts open and shut (ScriptState::doors; O79) from now on.
	void showDoors(std::span<const script::Door> doors) { shownDoors_.assign(doors.begin(), doors.end()); }
	// Draws the animation 572 started on the zone's prop of kAnimatedPropModel (ScriptState::propAnimation), from now on.
	void showPropAnimation(std::optional<script::PropAnimation> shown) { shownProp_ = shown; }
	// Draws the Sunyshore Gym's walkway props (ScriptState::walkways) at rest at their rotation, from now on; none draws
	// none (field-movement.md, Walkways).
	void showWalkways(std::optional<script::Walkways> shown) { shownWalkways_ = shown; }
	// Draws the lift of 603 and 604 (sim::FieldState::lift) at its height, from now on; none leaves it where the map
	// places it (field-movement.md, Lifts).
	void showLift(std::optional<sim::LiftRide> shown) { shownLift_ = shown; }
	// Draws 670's break of a tree or rock (ScriptState::breakEffect) on the tile the player faces, from now on; none
	// draws nothing (docs/design/field-moves.md, Break).
	void showBreak(std::optional<script::Break> shown) { shownBreak_ = shown; }
	// Tells the drawing a picture has ended (Renderer::endPicture): textures nothing has drawn since the picture
	// before it ended can go, for the device is done with them.
	void pictureEnded();
	const std::vector<std::string> &notes() const { return notes_; }

	// Cells within this distance of the player are drawn. Making the next ones starts when the player has gone a
	// quarter of it from where the loaded ones were made around; they are needed at half.
	static constexpr float kRadius = 768;
	// How near a warp, in tiles, the player must stand for its far side to be made ahead.
	static constexpr std::int32_t kWarpNear = 16;
	// A billboard stands 6 units south of its feet and 16 toward the camera along its line of sight: in the game's
	// pictures the sprite is 5 pixels lower than on the feet, one row taller, and in front of a doorway's wall
	// (play.md, O31).
	static constexpr float kBillboardForward = 6;
	static constexpr float kBillboardNearer = 16;
	// When false, every load is made on the spot, as before O30: for measuring the difference.
	bool ahead = true;

private:
	// One picture of a character: a billboard's quad, leaning back with the camera, or a model standing upright.
	struct Frame {
		struct Part {
			std::uint32_t first = 0, count = 0;  // indices
			std::shared_ptr<const render::Texture> texture;  // none: vertex colors only
			bool blend = false;
			std::uint8_t polygonId = 0;  // for edge marking (render::Material::polygonId)
		};
		std::vector<render::Vertex> vertices;  // at rest, about the character's feet
		std::vector<std::uint32_t> indices;
		std::vector<Part> parts;
		bool billboard = true;
	};
	// Scenery and characters made on the worker, their textures uploaded a few at a time on the main thread.
	struct Prepared {
		std::uint16_t grid = 0;
		std::array<float, 3> around{};
		assets::ZoneScene scene;
		std::vector<std::uint64_t> keys;  // a hash of each image's texels, made on the worker
		std::map<std::uint16_t, assets::Character> characters;
		// Uploaded so far.
		std::vector<std::shared_ptr<const render::Texture>> textures;
		std::map<std::uint16_t, std::vector<Frame>> frames;
		std::vector<std::array<std::vector<Frame>, assets::kDoorAnimations>> doors;  // each scene door's poses
		bool uploaded() const {
			return textures.size() == keys.size() && frames.size() == characters.size() && doors.size() == scene.doors.size();
		}
	};


	// Makes the scene of `zone` around a point, with the characters of the zone's people not made yet. Reads only.
	rom::Result<Prepared> prepare(std::uint16_t zone, std::uint16_t grid, std::array<float, 3> around,
								  std::vector<std::uint16_t> looks) const;
	void start(std::uint16_t zone, std::uint16_t grid, std::array<float, 3> around);
	rom::Result<render::Scene> scene(const sim::FieldState &state, float aspect);
	// Adds the box over the scene, in screen space through the inverse of the scene's view.
	rom::Result<void> drawBox(const MessageBox &box, render::Scene &scene);
	rom::Result<void> drawQuad(render::Scene &scene, float x0, float y0, float width, float height,
							   const render::Texture *texture);
	// The worker's result, if it is done or `wait`; none if no work is under way.
	rom::Result<std::optional<Prepared>> collect(bool wait);
	// Uploads textures of `prepared` until the clock passes `until` (or all, with none); true when all are up.
	rom::Result<bool> upload(Prepared &prepared, std::optional<std::chrono::steady_clock::time_point> until);
	rom::Result<std::vector<Frame>> framesOf(const assets::Character &character);
	// One frame for each group of a posed scene (assets::loadPosedModel), its textures made once.
	rom::Result<std::vector<Frame>> framesOfGroups(const assets::ZoneScene &scene);
	// Draws the break shown, loading its frames the first time a kind is shown.
	rom::Result<void> drawBreak(const sim::FieldState &state);
	rom::Result<void> drawSurf(const sim::FieldState &state);
	// Draws the walkway props shown, loading their models with the zone's textures the first time.
	rom::Result<void> drawWalkways(std::uint16_t zone);
	// Adds a frame's triangles, each vertex placed by `place`, its batches to `batches`.
	void addFrame(const Frame &frame, const std::function<render::Vertex(render::Vertex)> &place,
				  std::vector<render::Batch> &batches);
	// The reflection of a person on the tile at x, z: by the tile's own behaviour, else the tile south of it.
	rom::Result<std::optional<Reflection>> reflectionAt(std::uint16_t zone, std::int32_t x, std::int32_t z);
	// Adds the reflection of a billboard `frame` whose feet are at `feet`, with the camera's `up`, to reflections_.
	void drawReflection(const Frame &frame, std::array<float, 3> feet, Reflection kind, std::uint64_t frames,
						const std::array<float, 3> &up);
	// A board is a model even when it is one quad (looks 183 and 209).
	rom::Result<Frame> frameOf(const assets::ZoneScene &scene, bool board = false);
	// Draws an uploaded scene from now on, and lets go of textures nothing holds.
	rom::Result<void> swap(Prepared prepared);
	rom::Result<const formats::Events *> eventsOf(std::uint16_t zone);
	// The looks of a zone's people that have no frames yet.
	rom::Result<std::vector<std::uint16_t>> newLooks(std::uint16_t zone);
	// Where the nearest warp leads whose far side is neither drawn nor made: the far zone, its grid and the arrival's
	// place.
	rom::Result<std::optional<std::tuple<std::uint16_t, std::uint16_t, std::array<float, 3>>>> warpAhead(const sim::FieldState &state);

	render::Renderer &renderer_;
	const rom::Image &image_;
	const fs::Tree &tree_;
	cache::Store *store_;
	std::unique_ptr<sim::FieldSource> grids_;
	std::unique_ptr<sim::FieldWorld> tiles_;  // for the behaviours under people, as reflections need
	std::map<std::uint16_t, std::uint32_t> looks_;
	std::map<std::string, std::uint32_t> models_;
	std::map<std::uint16_t, assets::Board> boards_;
	std::map<std::uint16_t, formats::Events> events_;  // by zone, read as needed
	assets::FieldCamera camera_;
	std::uint16_t playerLook_ = 0;
	std::optional<std::uint16_t> savingLook_;  // the boy's look while the save script runs; none for the girl (O76)
	std::optional<std::uint16_t> surfLook_;    // the player's seated look while surfing
	std::optional<std::uint16_t> bikeLook_;    // the player's look on the bike
	bool saving_ = false;
	formats::Font font_;
	std::array<MessageArt, kFrameStyles> arts_;  // by frame
	std::optional<fs::Archive> banks_;  // pl_msg.narc
	MessageBox boxDrawn_;  // what boxTexture_ shows
	std::shared_ptr<const render::Texture> boxTexture_;
	// Box textures replaced: let go once the picture after the one they were replaced in has ended.
	std::vector<std::shared_ptr<const render::Texture>> boxLeaving_, boxGone_;

	std::future<rom::Result<Prepared>> worker_;
	std::optional<std::pair<std::uint16_t, std::array<float, 3>>> working_;  // grid and point being made
	std::optional<Prepared> next_;  // the cells around the player, made, swapped in when uploaded
	// Made and not drawn: far sides of warps near the player, and scenery drawn before, for a way back. The newest last.
	std::vector<Prepared> ready_;
	static constexpr std::size_t kReadyKept = 8;
	// Textures nothing draws, kept until a picture has ended after the one they were let go in, or until there are
	// more than this; then a swap waits for the device.
	static constexpr std::size_t kUnusedKept = 256;
	std::vector<std::shared_ptr<const render::Texture>> retiring_;  // let go when the last picture ended
	// Uploading textures takes no more than this of a call, unless what is uploaded is needed now.
	static constexpr std::chrono::microseconds kUploadBudget{2000};

	// Every texture uploaded, by a hash of its texels: scenes share them. One held only here is let go at a swap.
	std::map<std::uint64_t, std::shared_ptr<const render::Texture>> made_;
	// The zone's part, then four vertices, six indices and a batch for each character.
	std::vector<std::shared_ptr<const render::Texture>> drawn_;
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
	std::vector<render::Batch> reflections_;  // last drawn first of all: at the start of batches_ till the next scene
	std::size_t zoneVertices_ = 0, zoneIndices_ = 0, zoneBatches_ = 0;
	std::optional<std::uint16_t> grid_;
	std::array<float, 3> anchor_{};
	std::size_t loads_ = 0, stalls_ = 0, calls_ = 0;
	double longestStallMs_ = 0, longestCallMs_ = 0;
	std::vector<std::string> notes_;
	std::map<std::uint16_t, std::vector<Frame>> characters_;  // by look; empty for a look that cannot be drawn
	std::vector<std::uint32_t> doorModels_;
	std::vector<script::Door> shownDoors_;
	std::optional<script::PropAnimation> shownProp_;
	std::optional<sim::LiftRide> shownLift_;
	std::optional<script::Walkways> shownWalkways_;
	std::optional<sim::WalkwayRooms> walkwayRooms_;  // read when walkways are first shown
	std::optional<std::uint16_t> walkwayZone_;  // the zone whose textures walkwayFrames_ wear
	std::vector<std::pair<std::uint32_t, Frame>> walkwayFrames_;  // by model
	// The drawn scene's doors with their poses, and each zone batch's door and indices.
	std::vector<assets::ZoneDoor> sceneDoors_;
	std::vector<std::array<std::vector<Frame>, assets::kDoorAnimations>> doorFrames_;
	std::vector<std::optional<std::uint32_t>> batchDoor_;
	std::vector<std::uint32_t> batchCount_;
	std::optional<script::Break> shownBreak_;
	std::map<std::uint8_t, std::vector<Frame>> breakFrames_;  // by kind
	std::array<float, 3> breakCamera_{};  // the camera's offset breakFrames_ face
	std::optional<std::vector<Frame>> surfRide_;  // loaded when first needed
	// Where the ride is: on the faced water through the hop onto it, under the player while surfing, left behind
	// through the hop to the bank.
	std::optional<std::array<float, 3>> rideAt_;
};

}  // namespace pt::apps
