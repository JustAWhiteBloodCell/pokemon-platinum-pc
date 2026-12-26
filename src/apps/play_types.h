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
#include "formats/mail.h"
#include "formats/text.h"
#include "formats/trade.h"
#include "fs/tree.h"
#include "render/renderer.h"
#include "rom/rom.h"
#include "script/looks.h"
#include "script/runner.h"
#include "script/state.h"
#include "sim/legend_scene.h"
#include "sim/clock.h"
#include "sim/field.h"
#include "sim/day_care.h"
#include "sim/day_care_egg.h"
#include "sim/form.h"
#include "sim/honey.h"
#include "sim/mart.h"
#include "sim/traded.h"
#include "sim/wild.h"

// Play's options and the values it gives the scripts (docs/design/play.md).
namespace pt::apps {

struct PlayOptions {
	std::filesystem::path rules = "scripts/field";
	// Whether a screen plays the evolutions after a battle (EvolutionPlay); without one they are made as it ends.
	bool evolutionScene = false;
	std::uint16_t zone = 0;
	std::uint16_t previousZone = 0;  // as sim::FieldState's, from the save
	formats::LocationRecord returnPoint{};  // as sim::FieldState's, from the save
	bool fastGear = false;
	// A battle goes on where a rule is not measured (sim/battle/play_on.h): for pt_play only. Tests and tools leave it
	// off, so that they see each refusal.
	bool playOn = false;
	// Told of each thing passed over by a simpler way: a rule under playOn, and a screen or ride play has not made
	// (serveAtOnce). Without it the rules go to the error output, each once.
	std::function<void(const std::string &)> passedOver{};
	// A walked warp takes its time, with its fades and walks (sim::Passage): for pt_play, as above.
	bool passages = false;
	bool onBridge = false;
	sim::Ride ride = sim::Ride::Walk;  // how the player rides as the game starts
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
	sim::roamers::Roamers roamers{};                        // from the save
	sim::radar::Radar radar{};                              // from the save: its charge and best chains
	std::uint16_t friendshipSteps = 0;                      // sim::wild::State::friendshipSteps
	std::uint8_t eggSteps = 0;                              // the egg cycle's steps (sim::eggs::step)
	std::array<std::vector<formats::ItemSlot>, formats::pocketCount> bag{};
	sim::boxes::Boxes boxes{};  // the PC's, from the save: each filled slot holds the save's entry
	// The battery save play started from, as read and as its file's bytes, which Game::saveBytes saves into. None
	// for a new game.
	sim::wild::DexBits dexCaught{}, dexSeen{};  // the Pokédex's bits, from the save
	sim::wild::PlayTime playTime{};             // from the save
	// The game clock's date (year - 2000, month, day), which a catch is met on; the harness's clock by default.
	std::array<std::uint8_t, 3> date{26, 1, 1};
	std::optional<formats::Save> startSave;
	// The load enters its zone first, as a warp does: a save that continues at its return point (startFromSave).
	bool enterAtStart = false;
	// A new game's start: script 9600 sets the new game's flags and variables first (new-game.md, Script 9600).
	bool newGame = false;
	// 257's stage waits for its screen (FieldMenus) to close it; otherwise play plays it at once (O231).
	bool contestScreen = false;
	std::vector<std::uint8_t> saveFile;
	// The game's clock: the hour picks the wild species, and only 12 is measured (sim::grassStep).
	std::uint8_t hour = 12;
	std::uint8_t minute = 0, second = 0;  // with `date` and `hour`, the RTC when play begins (Game::now)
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
// Requests play makes nothing for yet, served in the frame they are asked so that no script waits for ever: 473's list
// of leaders (A other than 0) closes, none drawn (O142); the screens of 169 and 738 close, none drawn (O153); 170's Town Map stays open for the field menus, which close it. 800's swirl stays, drawn, until the runner ends it. 437's records screen,
// 473's streaks and 712's Battle Frontier record stay open for their screens (RecordsPlay, TowerRecordPlay,
// FrontierRecordPlay), which close them.
// Returns whether 726 asked for the extra save data, which then counts as made, nothing written (O133).
[[nodiscard]] bool serveAtOnce(script::ScriptState &scripts);
// 634's trip to the Vista Lighthouse's view and back, a frame of it while its screen is open (script-commands/200-299.md,
// Commands 278 and 634): a fade to black, flag 0x97C set and a warp to zone 172; A or B is taken once the view is in,
// then the warp back to `state`'s tile as the screen opened, facing up, the flag cleared, a fade in and the close.
// `pressed` the keys newly pressed, as script::pad bits. Refused: the flag cannot be written.
[[nodiscard]] rom::Result<void> stepLighthouseView(const sim::FieldState &state, script::ScriptState &scripts,
												   std::uint16_t pressed);
// 763's Spear Pillar scene, a frame of it while its screen is open (docs/design/field-menus.md, The Spear Pillar scene):
// its messages, cries and LCRNG draws go to `scripts`, and its end closes the screen. `fieldSeed` is the LCRNG's state
// when the scripts have not drawn this frame; `taken`: A or B was pressed at the message out, all of it printed.
void stepLegendScene(script::ScriptState &scripts, const sim::LegendTargets &targets, std::uint32_t fieldSeed, bool taken);
// Whether the game resets to the title: 477 2 opened its screen, after the Battle Tower's rest save
// (script-commands/400-499.md, Command 477). The window then goes to the title, as after the credits.
[[nodiscard]] bool resetToTitle(const script::ScriptState &scripts);
// A saved party or box entry as a battler, its battle values as saved (a box entry's are 0). Refused: HP above its
// maximum.
[[nodiscard]] rom::Result<sim::battle::Battler> savedBattler(const formats::PartyMember &m);

// The phrase 782 edits and the words it may use (field-menus.md, The phrase screen): save section 10 + 0x754's kind,
// sentence and two words, and section 34's bits of the greetings and the trendy words unlocked. A new game's has one
// word, and of the greetings bank 441 entry 1, its own language's, alone (menu_phrase.py's save has both).
inline constexpr std::uint16_t kNoPhraseWord = 0xFFFF, kPhraseKind = 4;  // a new game's kind
inline constexpr std::uint16_t kNewPhraseWord = 0x501;
inline constexpr std::size_t kPhraseKindAt = 0, kPhraseSentenceAt = 1, kPhraseWordsAt = 2;
struct SavedPhrase {
	std::array<std::uint16_t, 4> phrase{kPhraseKind, 0, kNewPhraseWord, kNoPhraseWord};
	std::uint32_t greetings = 1U << 1, trendy = 0;
	bool operator==(const SavedPhrase &) const = default;
};
// 757's number as the font's codes (script-commands/700-799.md, Command 757): its decimal digits, after spaces or zeros
// up to its count of digits. The script runner refuses more digits than the count.
[[nodiscard]] std::vector<std::uint16_t> paddedDigits(const script::BufferNumber &number);
// The berry patches as play keeps them (docs/design/berries.md, State): the records read from the save, and those it
// could not read, which go back as the save had them.
struct Garden {
	formats::berries::Patches patches{};
	std::array<bool, formats::berries::kPatches> unread{};
	bool operator==(const Garden &) const = default;
};
// The RTC's reading when play begins: `date` (year - 2000, month, day) at the time given, with its weekday.
[[nodiscard]] sim::clock::Moment startReading(const std::array<std::uint8_t, 3> &date, std::uint8_t hour,
											  std::uint8_t minute, std::uint8_t second);
// Section 16's Poffin case (formats::Save::poffinCase); with no save, every slot free.
using PoffinCase = std::array<std::uint8_t, formats::kPoffinCaseBytes>;
[[nodiscard]] PoffinCase emptyPoffinCase();
// The Poffins 649 made (ScriptState::poffinsMade) into the case's first free slots, and cleared; an error if no slot is
// free, which 649 does not allow.
[[nodiscard]] rom::Result<void> takePoffins(PoffinCase &poffinCase, script::ScriptState &scripts);
// Each record of `records` (formats::Save::patchRecords) read, or marked unread.
[[nodiscard]] Garden gardenOf(std::span<const std::uint8_t> records);
// The records to save: each patch as kept, or for one unread its bytes in `saved` (none with no save: as kept).
[[nodiscard]] formats::berries::PatchRecords gardenRecords(const Garden &g, std::span<const std::uint8_t> saved);
// What the scripts read of patch `patch` (script::Input::berryTree); none past the patches or for one unread.
[[nodiscard]] std::optional<script::BerryTree> treeOf(const Garden &g, std::uint16_t patch);
// The changes the scripts asked of the patch talked to, made and cleared: the pick, the mulch, then each berry planted
// (script::ScriptState::berriesPicked, mulchLaid, berriesPlanted). Refused: a change with no patch talked to.
[[nodiscard]] rom::Result<void> takeTreeChanges(Garden &g, script::ScriptState &scripts,
												std::optional<std::uint16_t> patch,
												const formats::berries::GrowthTable &growth);
// A letter written for party member `member` (docs/design/mail.md): on the paper of the mailbox's `record`, or on one from the bag.
struct WrittenMail {
	std::uint8_t member = 0;
	formats::Mail mail;
	std::optional<std::uint8_t> record;
};
// A party member's ball and egg place, from its catch in `caught` or else its entry in `saved` (by personality); 0
// for each where neither has it.
struct MemberOrigin {
	std::uint16_t ball = 0, eggPlace = 0;
};
[[nodiscard]] MemberOrigin memberOrigin(const sim::battle::Battler &member, std::span<const sim::wild::Catch> caught,
										std::span<const formats::PartyMember> saved);
// 442's friendship (script-commands/400-499.md, Command 442): `amount`, × 150 / 100 with a Soothe Bell's hold effect,
// + 1 in a Luxury Ball, + 1 when the egg place is `place`, added up to 255. `holds` is by item.
[[nodiscard]] std::uint8_t friendshipAfter(const sim::battle::Battler &member, std::uint8_t amount, MemberOrigin origin,
										   std::uint8_t place, std::span<const std::array<std::uint8_t, 2>> holds);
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

// The party as the Frontier's facilities copy it (frontier-castle.md, The party's copies): a member above level 50 at
// 50 with that level's experience and its stats worked out again, its HP short of the most by as much as before
// (`guess`). The most PP count the PP Ups. Refused: a species or growth rate past the data.
[[nodiscard]] rom::Result<std::vector<script::FacilityMember>>
facilityParty(std::span<const sim::battle::Battler> party, const sim::battle::Data &data);

// The door models 360 looks for: the 20 build_model.narc members in a table of overlay 5 (script-commands/300-399.md,
// Commands 360-364).
inline constexpr rom::CodeTable kDoorModelTable{5, 0x27D14};
inline constexpr std::uint32_t kDoorModelCount = 20;
// The prop whose texture animations 572 plays (script-commands/500-599.md, Command 572): loaded with its poses as doors
// are. Its pose steps every kPropPoseFrames frames from kPropFirstFrame after the 572 and goes round as many times as
// 572's set (4, or 3 in the Battle Tower; overworld-view.md, 572's prop).
inline constexpr std::uint32_t kAnimatedPropModel = 0x1F2;
// 602's Hall of Fame machine and the balls it places on it (script-commands/600-699.md, Command 602).
inline constexpr std::uint32_t kLeagueMachineModel = 0x1FB, kLeagueBallModel = 0x205;
// A Pokémon Center's healing machine, on which 571 places the same balls, and its monitor, loaded with its poses as
// doors are (script-commands/200-299.md, A Pokémon Center's commands).
inline constexpr std::uint32_t kHealMachineModel = 0x7B, kHealMonitorModel = 0x7C;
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
// The shake of the field's picture now, after poison hurt the party on field frame `hurtOn` (field-movement.md, Poison).
[[nodiscard]] render::Shake poisonShake(const sim::FieldState &state, std::optional<std::uint64_t> hurtOn);

// How far the picture of a boulder falling is from its place: `along` the way it was pushed, and `up`. Filling a hole it
// slides on through the first stage's updates, until it is on the next tile; then it goes up and down a pixel by turns
// (tools/harness/field_fill.py, boulder_looks.py).
struct FallShift {
	std::int32_t along = 0, up = 0;
	bool operator==(const FallShift &) const = default;
};
[[nodiscard]] FallShift fallShift(const sim::Fall &fall);
// The same for a person of the field, by the way they face: x, y and z; 0 for who does not fall.
[[nodiscard]] std::array<std::int32_t, 3> fallenFrom(const sim::FieldState &state, const sim::Person &person);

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
// The honey trees' part of the input, none in a zone without a tree (play_berries.cpp).
void giveHoney(script::Input &told, const sim::honey::Tables &tables, const sim::wild::State &wild, std::uint16_t zone);
// The honey trees a Pokémon waits on that shake: each one's zone, and which of its model's animations it plays, from 1,
// or 0 for the one 298 made stand still.
struct TreeShake {
	std::uint16_t zone = 0;
	std::uint8_t kind = 0;
	bool operator==(const TreeShake &) const = default;
};
using TreeShakes = std::vector<TreeShake>;
[[nodiscard]] TreeShakes shakingTrees(const formats::Honey &honey, const sim::honey::Zones &zones,
									  std::optional<std::uint8_t> still = {});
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
// 702's counts from the save (script-commands/700-799.md, Command 702), 0-3: 482 or more species caught and seen
// outside the 11 the count skips, a section 23 value at an even index 0-8 of 100 or more, and section 12's word
// (`starWord`'s low 20 bits) of 50 or more.
[[nodiscard]] std::uint8_t savedStars(const sim::wild::DexBits &caught, const sim::wild::DexBits &seen,
									  std::span<const std::uint16_t> starValues, std::uint32_t starWord);
// What 574 asks of the Mystery Gift (script::Input::mysteryGift, script-commands/500-599.md, Command 574): a new
// game's none waiting, or `save`'s first slot; an item gift is receivable when `bag` has room for its item. None for
// the other types, whose lines are not known (O154).
[[nodiscard]] std::optional<script::MysteryGift> mysteryGiftOf(const formats::Save *save, const sim::bag::Bag &bag,
															   std::span<const std::uint8_t> pockets);
// What 591 and 593 read of the PC's slots (script::Input::boxMembers, script-commands/500-599.md, Commands 590, 591
// and 593): `save`'s, or a new game's empty boxes where there is none, with each of `boxed` laid over its slot.
// Save section 17's group records (script-commands/500-599.md, Command 541), from and to the save.
script::GroupRecords groupsFrom(const formats::Save &save);
void putGroups(formats::Save &save, const script::GroupRecords &groups);
// Save section 30, Geonet's (saves.md): the player's place and the marks, and back.
script::GeonetRecord geonetFrom(const formats::Save &save);
void putGeonet(formats::Save &save, const script::GeonetRecord &geonet);
void giveBoxMembers(script::Input &input, const formats::Save *save, const sim::boxes::Boxes &boxes);
// 682's phrase (script-commands/600-699.md, Command 682): `slots` (message bank 372's entry 1) is four slot commands,
// in order, with characters after each; for each slot, the word ids whose text fills it so that the whole reads as
// `phrase` (entry 0). `wordText` gives word id n's text, null past the last id. None where `phrase` does not split so.
std::optional<std::array<std::vector<std::uint16_t>, 4>> fixedPhraseWords(
	const formats::Message &phrase, const formats::Message &slots,
	const std::function<const formats::Message *(std::uint16_t)> &wordText);

// What 548's or 545's move-learning screen wrote (field-menus.md, The move-learning screen): the move, picked from its
// list, and the member's slot it went to.
struct MoveLearnt {
	std::uint8_t slot = 0;
	std::uint16_t move = 0;
};

}  // namespace pt::apps
