#pragma once

#include "apps/distortion_backdrop.h"
#include "apps/box_screen.h"
#include "apps/play_drawing.h"
#include "apps/play_frontier.h"
#include "apps/play_message.h"
#include "apps/play_types.h"
#include "formats/dex.h"
#include "script/tv.h"
#include "sim/contest_stage.h"
#include "script/journal.h"
#include "sim/distortion.h"
#include "sim/evolution.h"
#include "sim/honey.h"
#include "sim/legend_scene.h"
#include "sim/scratch_cards.h"
#include "sim/map_block.h"
#include "sim/machine.h"
#include "sim/medicine.h"

// The first playable build (docs/design/play.md): the field's step, the zone drawn around the player through the
// field camera, the player's character, and the zone's people standing as placed. Shared by pt_play's window, its
// pictures and its benchmark, so that R1 measures what is played.
namespace pt::apps {

// The contest stage's tables (Dance, Acting's rules and the effects' base points, from overlay 17 and ARM9; the
// computers' dress-up designs and the accessories' points, from contest_data.narc).
[[nodiscard]] rom::Result<sim::contest::StageRules> readContestRules(const rom::Image &image, const fs::Tree &tree);
// The player's play until the stage's screens exist (O231): no Dance presses, and in each Acting turn the first of the
// contest Pokémon's moves to judge 0 (the stage shows the next one it may when that one was last turn's).
[[nodiscard]] sim::contest::PlayerPlay defaultContestPlay(const sim::wild::State &wild, const script::ScriptState &scripts);

// The simulation: the field's state and its step. Knows nothing of drawing.
// The moves a level from an item brought: those that took an empty slot, and the one that finds four known, with its
// place in the learnset, for the player to answer (Game::answerLevelMove).
struct LevelMoves {
	std::vector<std::uint16_t> learnt;
	std::optional<sim::battle::LearnPlace> waits;
	std::uint16_t move = 0;
};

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
	// One frame past a step that failed (play.md, After an error): the running scripts are dropped, and the frame starts
	// no script, battle or talk. On an error the state is unchanged.
	[[nodiscard]] rom::Result<void> stepPast(const sim::FieldInput &input);
	// Ends the battle that is on when it cannot go on, as a run with no prize or loss, and drops the script that asked
	// for it (play.md, After an error). On an error the state is unchanged.
	[[nodiscard]] rom::Result<void> leaveBattle();
	// The player where a battle lost here would wake them, with the script that heals started; the wild state and its
	// draws stay. For the story walk's check of its ways (story-walk.md). On an error the state is unchanged.
	[[nodiscard]] rom::Result<void> wakeAsAfterLoss();
	// Whether the battle that is on takes no choice of the player's: no move at any foe, no member and, in a wild
	// battle, no run. It tries each on a copy. Only something not made or not measured does this: the game's own
	// refusals (no running from a trainer, no PP) always leave a choice.
	[[nodiscard]] bool battleStuck() const;
	// One turn of the battle that is on, with the player's choice (sim::wild::choose). When it ends, the field goes on
	// from where it stood; HP and PP are back in the party. A lost wild battle wakes the player at the respawn
	// (battle.md, Losing): the field moves there facing up, flag 0x961 is cleared, variable 0x403F set to 0, and the
	// field script of home (0x7E4) or the Pokémon Center (0x7E5) starts. On an error the state is unchanged.
	[[nodiscard]] rom::Result<sim::battle::Turn> choose(const sim::wild::Choice &choice);
	// One turn of the double battle that is on, with the moves of battlers 0 and 2 (sim::wild::chooseDouble); its end
	// as choose's. On an error the state is unchanged.
	[[nodiscard]] rom::Result<sim::battle::Turn> chooseDouble(const std::array<sim::battle::Choice, 2> &choices);
	// What an item of battler 0's would give, for the menu that asks battler 2 (sim::wild::given).
	[[nodiscard]] std::optional<sim::wild::Given> itemGives(const sim::battle::Choice::Use &use) const;
	// Party member `member` in for the double battle's fainted battler that waits (sim::wild::replaceDouble). On an
	// error the state is unchanged.
	[[nodiscard]] rom::Result<void> replaceDouble(std::uint8_t member);
	// The answer to SHIFT's question after a trainer's send-in (sim::wild::answer): a member to send in, or none. On an
	// error the state is unchanged.
	[[nodiscard]] rom::Result<void> answer(std::optional<std::uint8_t> member);
	// The move that a member's new level brings while it knows four (sim::wild::moveWaiting), for the player to answer
	// with learnMove; the battle, or the field and evolution after its end, wait for it. Without the evolution's scene
	// (PlayOptions::evolutionScene) nobody is asked and the move is given up.
	[[nodiscard]] std::optional<std::uint16_t> moveWaiting() const;
	// It takes `slot`, or is given up with none (sim::wild::learn). On an error the state is unchanged.
	[[nodiscard]] rom::Result<void> learnMove(std::optional<std::uint8_t> slot);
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
	void closeShop();
	// The shop of goods a script opened (commands 329, 330 and 728), which waits until closeGoodsShop(): what it sells
	// (shop-screen.md, Shops of goods). An error when none is open or the ROM's list is refused.
	[[nodiscard]] rom::Result<GoodsStock> goodsStock() const;
	// What pays at the open shop of goods: the Battle Points at 728's, else the money.
	[[nodiscard]] std::uint32_t goodsFunds() const;
	// A purchase at the open shop of goods (sim::mart::buyGoods): made, or refused for want of money or room. On an
	// error, or with no shop open, nothing changes.
	[[nodiscard]] rom::Result<sim::mart::GoodsRefusal> buyGoods(std::uint16_t number, std::uint16_t count);
	void closeGoodsShop();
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
	[[nodiscard]] rom::Result<void> closePhrase(std::optional<std::array<std::uint16_t, 4>> phrase);
	// 299's autograph screen closes with YES (field-menus.md, The autograph screen): `canvas` becomes the trainer
	// card's signature (section 19 + 0x20), written back on saving, and game record 0x72 counts one more, up to its
	// cap. The script goes on at the next step. Refused with no autograph screen open.
	using Signature = std::array<std::uint8_t, formats::signatureBytes>;
	[[nodiscard]] rom::Result<void> closeAutograph(const Signature &canvas);
	// 428's scene closes (field-menus.md, The hatch scene): the party's first ready egg hatches (hatch), and a
	// nickname with letters other than spaces becomes its nickname and counts game record 0x31. The script goes on at
	// the next step. Refused with no hatch scene open.
	[[nodiscard]] rom::Result<void> closeHatch(std::vector<std::uint16_t> nickname);
	// 257's stage closes (docs/design/contest.md): the stage is played with the player's play and each record's place
	// written; the field generator goes on from the stage's draws. Refused with no stage open.
	[[nodiscard]] rom::Result<void> closeContestStage(const sim::contest::PlayerPlay &play);
	// 257's stage as it starts, for its screen to play a step at a time. Refused with no stage open.
	[[nodiscard]] rom::Result<sim::contest::Stage> contestStage() const;
	// 171's box screen (docs/design/boxes.md, Play): what it shows; a deposit, withdrawal or release it asks for, by
	// sim::boxes' rules, with the refusal if any; and its close, after which the script goes on. Refused with no box
	// screen open.
	[[nodiscard]] BoxesShown boxesShown() const;
	[[nodiscard]] rom::Result<std::optional<sim::boxes::Refusal>> boxAsk(const BoxRequest &request);
	[[nodiscard]] rom::Result<void> closeBoxes();
	// 548's move-learning screen closes (script-commands/500-599.md, Command 548): with a slot, the member's move
	// there becomes 548's, with the move's PP, and 549 then gives 0; with none, nothing changes. Refused with no such
	// screen open, or a member or slot past the party's.
	[[nodiscard]] rom::Result<void> closeMoveLearn(std::optional<MoveLearnt> learnt);
	// The evolution that is on (docs/re/evolution.md; wild().evolving), with the field held: B stops it; the member
	// changes; the next move its new species learns at its level, none after the last, one it has no room for asked
	// about until answered with the slot it takes or none; and its end, after which the next member's begins. Each is
	// refused out of its turn.
	void stopEvolution();
	[[nodiscard]] rom::Result<void> evolve();
	[[nodiscard]] rom::Result<std::optional<sim::evolution::Offer>> evolutionMove();
	[[nodiscard]] rom::Result<void> answerEvolutionMove(std::optional<std::uint8_t> slot);
	[[nodiscard]] rom::Result<void> endEvolution();
	// Every evolution there is, with no scene: a move with no room for it is given up.
	[[nodiscard]] rom::Result<void> evolveAtOnce();
	// The moves `b` can relearn (script-commands/500-599.md, Commands 543, 545 and 547): its species' learnset entries
	// at or below its level that it does not know, each once, in learnset order; empty for a species the data does not
	// have. The game reads a form's own learnset; the engine reads the species', as it does for level-ups.
	[[nodiscard]] std::vector<std::uint16_t> relearnable(const sim::battle::Battler &b) const;
	// The moves' battle data (sim::battle::Data), which the move-learning screen shows.
	[[nodiscard]] const std::vector<formats::move::Move> &moveData() const { return wildWorld_->battle.moves; }
	// The species, moves and items battles read.
	[[nodiscard]] const sim::battle::Data &battleData() const { return wildWorld_->battle; }
	// Every item's record, by item number.
	[[nodiscard]] const std::vector<formats::item::Item> &itemRecords() const { return wildWorld_->items; }
	[[nodiscard]] const sim::machine::Table &machineMoves() const { return wildWorld_->machineMoves; }
	// The Day Care's slots and waiting egg (play_day_care.cpp).
	[[nodiscard]] const sim::day_care::DayCare &dayCare() const { return dayCare_; }
	// The original trainer's name of Day Care slot `slot`'s Pokémon, in character codes; empty for an empty slot.
	[[nodiscard]] std::vector<std::uint16_t> dayCareTrainer(std::size_t slot) const;
	// The options screen closed with `word` as the options word (options.md).
	void setOptions(std::uint16_t word);
	// The field menu opened for 60's ask (script-commands/000-099.md, Command 60).
	void dropMenuAfter() { scripts_.menuAfter = false; }
	// The starter screen 180 opened closes with the ball at `cursor` (0-2) picked (script::chooseStarter); its script
	// goes on at the next step. Refused with no screen open or a cursor past 2.
	[[nodiscard]] rom::Result<void> chooseStarter(std::uint8_t cursor);
	// The party screen 677 opened closes with member `slot` picked, or none (script::choosePartyMember); its script
	// goes on at the next step. Refused with no screen open or a slot past the party. `summary`: 404's SUMMARY was
	// chosen, which 405 gives; refused without a slot or outside 404's screen.
	[[nodiscard]] rom::Result<void> choosePartyMember(std::optional<std::uint8_t> slot, bool summary = false);
	// 477's team pick closes with `slots`, the party members in the order picked, or none when it was left
	// (script::teamPicked). Refused with no pick open, a slot past the party, or not the team's size of slots.
	[[nodiscard]] rom::Result<void> chooseTeam(std::optional<std::vector<std::uint8_t>> slots);
	// 170's Town Map to look at closes; its script goes on. Refused with no such screen open.
	[[nodiscard]] rom::Result<void> closeTownMapView();
	// 376's bag closes with `item`, 0 for none, for 377 (script-commands/300-399.md, Commands 376 and 377). Refused
	// with no such screen open.
	[[nodiscard]] rom::Result<void> closeBagPick(std::uint16_t item);
	// 541's name entry closes with `name` (character codes): none, only spaces, or record 0's group name as it started,
	// leaves the script's 1; another is
	// checked against the group records (script::groupNamed). Refused with no such screen open or a name too long.
	[[nodiscard]] rom::Result<void> nameGroup(const std::vector<std::uint16_t> &name);
	// 517's Geonet closes, with the place registered on it if one was (script::geonetClosed).
	// 738's scratch cards close: their prizes for the script, and the field's generator after their draws.
	[[nodiscard]] rom::Result<void> closeScratchCards(const sim::scratch::Played &end);
	// 278's contest record closes (field-menus.md, The contest record).
	[[nodiscard]] rom::Result<void> closeContestRecord();
	[[nodiscard]] rom::Result<void> closeGeonet(std::optional<std::pair<std::uint8_t, std::uint8_t>> registered);
	// The species the Battle Frontier does not take (ARM9's list, field-menus.md, The Tower's team pick).
	std::span<const std::uint16_t> frontierBanned() const { return frontierBanned_; }
	const FrontierData &frontierData() const { return frontierData_; }
	// 187's naming screen closes with `name` (character codes): none, or only spaces, keeps the member's nickname;
	// another becomes it (script::nameChosen; script-commands/100-199.md, Command 187). 625's screen closes the same
	// way, the stone's word in place of a nickname (script-commands/600-699.md, Command 625).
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
	// The Canalave Gym's floors and lifts to draw, or the Great Marsh's tram; none elsewhere.
	[[nodiscard]] std::vector<sim::map_block::GymModel> gymModels() const;
	// The Distortion World's floating floors and lifts to draw, the zone's and then the zone below's; none elsewhere.
	[[nodiscard]] std::vector<sim::distortion::Floating> floating() const;
	// For each Distortion World zone with a zone below it, that zone and its place (PlayDrawing::setBelow).
	[[nodiscard]] std::map<std::uint16_t, ZoneBelow> zonesBelow() const;
	// How what is behind the Distortion World looks (DistortionBackdrop::Look); none elsewhere.
	[[nodiscard]] std::optional<DistortionBackdrop::Look> backdrop() const;
	// The bag's TRASH: takes `count` of `item` out of the bag (pocket-screen.md, Trash).
	[[nodiscard]] rom::Result<void> throwAway(std::uint16_t item, std::uint16_t count);
	// GIVE (field-menus.md, Giving an item): 1 of `item` leaves the bag for party member `member`, whose old item goes
	// back into the bag. Refused, and nothing changes, when the bag holds none or the old item does not fit.
	[[nodiscard]] rom::Result<void> giveItem(std::uint8_t member, std::uint16_t item);
	// TAKE (field-menus.md, A member's item): the member's item goes to the bag. Refused when it holds none or it does
	// not fit.
	[[nodiscard]] rom::Result<void> takeItem(std::uint8_t member);
	// 435's mailbox while its screen is open (docs/design/mail.md): record `record`'s letter is erased and its paper goes to
	// the bag (whether it had room), or goes to party member `member`; and the screen closes.
	[[nodiscard]] rom::Result<bool> eraseMail(std::uint8_t record, std::uint8_t papers = 1);
	[[nodiscard]] rom::Result<void> giveMail(std::uint8_t record, std::uint8_t member);
	[[nodiscard]] rom::Result<void> closeMailbox();
	// 177's records (docs/design/hall-records.md): the entries of the save as it was last written; and its screen closes.
	[[nodiscard]] rom::Result<std::vector<formats::FameEntry>> fameRecords() const;
	[[nodiscard]] rom::Result<void> closeHall(), capsules(const struct CapsuleAsk &ask);  // and 169's (ball_capsules_screen.h)
	// A letter written for a party member, whose paper it holds from now on (its old item goes to the bag): the paper
	// comes out of the bag, or out of the mailbox's record, which is emptied. And a member's letter sent to the mailbox.
	[[nodiscard]] rom::Result<void> writeMail(const WrittenMail &written);
	[[nodiscard]] rom::Result<void> sendMail(std::uint8_t member);
	// SWITCH (field-menus.md, Switching two members): two party members change places. Refused while a battle or an
	// evolution is on or a move waits to be learnt, as these name members by their place.
	[[nodiscard]] rom::Result<void> swapMembers(std::uint8_t one, std::uint8_t other);
	// USE on medicine for party member `member` (field-menus.md, Medicine), a PP item for its move in `slot`: its effect
	// is made (sim::medicine::effect), and one item leaves the bag, but for Sacred Ash, taken after its last member. An
	// error where it would have no effect.
	[[nodiscard]] rom::Result<void> useMedicine(std::uint8_t member, std::uint16_t item, std::uint8_t slot = 0);
	// Whether `item`, used from the bag, makes the member evolve (evolution.md, By an item).
	[[nodiscard]] bool evolvesWith(std::uint8_t member, std::uint16_t item) const;
	// It does: one leaves the bag and wild().evolving is set; without the scene it evolves at once.
	[[nodiscard]] rom::Result<void> useEvolutionItem(std::uint8_t member, std::uint16_t item);
	// A Rare Candy (field-menus.md, A level): one leaves the bag and the member gains a level. The moves it then learnt,
	// and the place of one that finds four known, which answerLevelMove takes; with none left, endLevelItem.
	[[nodiscard]] rom::Result<LevelMoves> useLevelItem(std::uint8_t member, std::uint16_t item);
	[[nodiscard]] rom::Result<LevelMoves> answerLevelMove(std::uint8_t member, sim::battle::LearnPlace place,
														  std::optional<std::uint8_t> slot);
	// The member that gained the level evolves, if it does (evolution.md, By an item).
	[[nodiscard]] rom::Result<void> endLevelItem();
	// Each of the member's moves' base PP, 0 for an empty slot.
	[[nodiscard]] std::array<std::uint8_t, sim::medicine::kMoves> basePp(std::uint8_t member) const;
	// USE on a TM or HM (field-menus.md, TMs and HMs): its move into `member`'s `slot` with its base PP, a TM used up
	// (not an HM), the friendship raised (sim::machine::kTaughtFriendship). The slot is the first free one, or with four
	// moves known one whose move is not an HM's. Refused: a member that cannot learn it, or another slot.
	[[nodiscard]] rom::Result<void> teachMachine(std::uint8_t member, std::uint16_t item, std::uint8_t slot);
	// The party screen's label for `member` and the machine `item`; none past the party or the data.
	[[nodiscard]] std::optional<sim::machine::Fit> machineFit(std::uint8_t member, std::uint16_t item) const;
	// The repels (Repel, Super Repel, Max Repel), which the bag uses itself, by their item numbers, and the Escape
	// Rope (field-menus.md, Repel and Escape Rope).
	static constexpr std::array<std::uint16_t, 3> kRepels{79, 76, 77};
	static constexpr std::uint16_t kEscapeRope = 78;
	// Whether a repel's steps are left (sim::wild::State::repel).
	[[nodiscard]] bool repelWorks() const { return wild_.repel != 0; }
	[[nodiscard]] std::uint8_t eggSteps() const { return eggSteps_; }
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
	// A save made before play kept the ride can stand on foot on the Cycling Road or on its side of the guard, where
	// the game never has a walker and the guard lets none out: the player gets on the Bicycle, where the game's own
	// check would allow it but for the road's refusals.
	[[nodiscard]] rom::Result<void> mountOnRoad();
	// A rod's check here, the message it gives (bank, entry; none when it is allowed), and its use: the cast begins
	// (field-movement.md, Fishing).
	[[nodiscard]] rom::Result<sim::fishing::Check> checkRod() const;
	[[nodiscard]] static std::optional<script::Message> rodRefusal(sim::fishing::Check check);
	[[nodiscard]] rom::Result<void> useRod(sim::fishing::Rod rod);
	// The Poké Radar's check here, by a rod's answers and with rodRefusal's messages, and its use (encounters.md, The Poké
	// Radar): its patches shake, or a script says how many steps are missing or that no grass moved.
	[[nodiscard]] rom::Result<sim::fishing::Check> checkRadar() const;
	[[nodiscard]] rom::Result<void> useRadar();
	// Y, the registered item (field-movement.md, The bicycle), when the field is still and no script runs: nothing
	// with flag 0x979 or in zone 0x1ED; with nothing registered, the message that a key item can be registered; the
	// Bicycle's or a rod's check, then its use or the refusal's message. The message holds the player until A, B or a direction
	// closes it. Other items do nothing yet (O112).
	[[nodiscard]] rom::Result<void> pressItem();
	// Whether the player stands free in the field: no battle, script, movement, deep mud or rod holds them.
	[[nodiscard]] bool idle() const;
	// The message the Bicycle's check gives for `check` (bank, entry); none when it is allowed.
	[[nodiscard]] static std::optional<script::Message> bikeRefusal(sim::BikeCheck check);
	// The answer to 301's request (ScriptState::saveAsked): the bytes the caller wrote to the file, or none when the
	// write failed. The written bytes are the next save's base, as the game alternates halves.
	void saveFinished(std::optional<std::vector<std::uint8_t>> written);
	// Pins for a test (CLAUDE.md, Randomness): the field generator, the step counter, the seed of the next battle.
	struct Pins {
		std::optional<std::uint32_t> field{}, battleSeed{};
		std::optional<std::uint8_t> steps{};
		std::optional<bool> keysRead{};  // whether the next frame reads the keys, as every second one does
	};
	void pin(const Pins &pins);
	// The draws' state that a battery save does not hold, for a walk that goes on from one (story-walk.md).
	struct Generators {
		std::uint32_t field = 0;
		std::uint8_t steps = 0;
		sim::Twister twister{0};
		bool operator==(const Generators &) const = default;
	};
	[[nodiscard]] Generators generators() const { return {wild_.field.state, wild_.steps, twister_}; }
	void goOnWith(const Generators &generators);
	// The rules again from their folder; on an error the old rules stay.
	[[nodiscard]] rom::Result<void> reload();
	// A screen that closed the field (the bag, the party, the Pokédex) closed: the field starts again, and the zone's
	// Start and Built level scripts run (field-movement.md, Level scripts). On an error the state is unchanged.
	[[nodiscard]] rom::Result<void> fieldStarted();

	const sim::FieldState &state() const { return state_; }
	// The Escape Rope's and Dig's fades now (apps::useFade). The frame the rope ended on is not in the saved state.
	[[nodiscard]] UseFade useFade() const { return apps::useFade(state_, ropeEnded_); }
	// The picture's shake after poison hurt the party (apps::poisonShake); its frame is not in the saved state either.
	[[nodiscard]] render::Shake poisonShake() const { return apps::poisonShake(state_, poisonHurt_); }
	const script::ScriptState &scripts() const { return scripts_; }
	const MessageBox &box() const { return box_; }
	// The party, the field generator and the battle that is on, if one is: what battle drawing reads.
	const sim::wild::State &wild() const { return wild_; }
	const Garden &garden() const { return garden_; }
	[[nodiscard]] TreeShakes shakingTrees() const {
		return apps::shakingTrees(scripts_.honey, honeyTables_.zones, scripts_.stillTree);
	}
	const PoffinCase &poffinCase() const { return poffinCase_; }
	const sim::clock::Stored &clock() const { return clock_; }
	// The RTC now (docs/design/berries.md, The state clock): the reading play began with and the frames counted since.
	[[nodiscard]] sim::clock::Moment now() const {
		return sim::clock::after(clockStart_, sim::clock::frameSeconds(clockFrames_));
	}
	// The Pokétch's panel (play_watch.cpp; docs/design/poketch.md): a change the player made that the game keeps, and a
	// draw from the game's twister for the coin toss, the roulette and the friendship checker.
	void changeWatch(const script::watch::Change &change);
	[[nodiscard]] std::uint32_t watchDraw();
	// The marking map's player (poketch.md, The panel): the overworld tile the player stands on outdoors, else the
	// escape point (the last outdoor tile a warp left); none indoors before any such warp.
	[[nodiscard]] std::optional<std::array<std::int32_t, 2>> overworldTile() const;
	// The patch of the person talked to: a person of sim::berries::kPatchLook, by its parameter; none for another.
	[[nodiscard]] std::optional<std::uint16_t> talkedPatch(const sim::FieldState &state) const;
	// Where 516 warps to from the return point `point` (script::Input::returnPoint): its warp's tile, or its own with no
	// warp; none for a zone or warp that does not exist or a facing past 3.
	[[nodiscard]] std::optional<script::WarpTo> returnWarp(const formats::LocationRecord &point) const;
	// The field frame's berry and clock work (docs/design/berries.md, The state clock): a step to a new tile marks the
	// zone's patches active; with no script running, the clock ticks: a new day runs the daily routine
	// (sim::daily), which draws from `field`, and whole minutes grow the garden.
	[[nodiscard]] rom::Result<void> tickField(const sim::FieldState &state, const sim::FieldState &next,
											  script::ScriptState &scripts, Garden &garden,
											  sim::clock::Stored &clock, sim::Lcg &field) const;
	// Where a battle begun now is fought (docs/design/battle-view.md, Place): its background, the kind of its platforms and
	// the time of day of both, 0 day, 1 evening, 2 night.
	struct BattlePlace {
		std::uint16_t background = 0;
		std::uint8_t ground = 0, time = 0;
	};
	[[nodiscard]] BattlePlace battlePlace() const;
	// What the encounter rule checks for a step onto the player's tile (sim::grassGate, sim::waterGate); none where no
	// wild Pokémon is met. For a tool that counts them.
	struct EncounterCheck {
		std::uint32_t rate = 0, general = 0;
		bool water = false;
	};
	[[nodiscard]] std::optional<EncounterCheck> encounterHere() const;
	// The place the player's zone belongs to (sim::wild::World::zonePlaces), 0 for none.
	[[nodiscard]] std::uint8_t placeHere() const { return wildWorld_->placeOf(state().zone); }
	// The game clock's hour, 0-23.
	[[nodiscard]] std::uint8_t hour() const { return hour_; }
	// What an encounter takes from the clock's last reading, the player's ride and today's swarm.
	[[nodiscard]] sim::wild::When when(const sim::FieldState &field, const script::ScriptState &scripts) const;
	// The zone of today's swarm; none in a new game before its first new day, as the number that picks it is the save's.
	[[nodiscard]] std::optional<std::uint16_t> swarmZone(const script::ScriptState &scripts) const;
	// One frame of play, whatever has it: the play time counts in every state (saves.md, Play time).
	void countFrame() {
		sim::wild::advance(wild_.playTime, 1);
		++clockFrames_;
		state_.calendarDay = sim::clock::calendarRow(now());
	}
	const std::optional<sim::battle::BattleState> &battle() const { return wild_.battle; }
	// The entry of a trainer's line of a kind, none when they have none (formats::trainerLine).
	[[nodiscard]] std::optional<std::uint16_t> trainerLine(std::uint16_t trainer, std::uint16_t kind) const {
		return trainerText_(trainer, kind);
	}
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
	// The field's part of save()'s bytes.
	[[nodiscard]] static rom::Result<sim::FieldState> fieldOf(std::span<const std::uint8_t> bytes);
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
	// `member`'s friendship by `step`: a rise with what its item, ball and egg place add (friendshipAfter).
	void befriend(sim::battle::Battler &member, int step) const;
	rom::Result<void> nameStoneWord(std::vector<std::uint16_t> word);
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
	// The next evolution of a member of `wild` that levelled in its last battle, if any.
	void beginEvolution(sim::wild::State &wild) const;
	[[nodiscard]] LevelMoves levelMoves(std::uint8_t member, std::span<const sim::battle::Learnt> learnt,
										std::optional<sim::battle::LearnPlace> waits) const;
	// What evolving in play changed in `b`'s entry `m` (evolution.md, The saved entry); nothing if it did not evolve.
	[[nodiscard]] rom::Result<void> evolvedEntry(formats::PartyMember &m, const sim::battle::Battler &b) const;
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
	// Runs script `number` to its end at once, as runLevel does; `what` names it in a kept error.
	[[nodiscard]] rom::Result<void> runAtOnce(const sim::FieldState &state, script::ScriptState &scripts,
											  std::uint16_t number, std::string_view what) const;
	// The player entered `state.zone`, by warp or walk: its Entry script runs, then its people are placed again by the
	// flags and variables that set. `left` is the field before a walk over the border (sim::FieldWorld::enter).
	[[nodiscard]] rom::Result<void> startPlace(bool enters);  // play_start.cpp
	[[nodiscard]] rom::Result<void> enterZone(sim::FieldState &state, script::ScriptState &scripts,
											  const sim::FieldState *left = nullptr) const;
	// A script's step (94, the tram, a climb) onto a tile of another zone changes the zone as the step begins, and the
	// script goes on (field-movement.md, A script's walk over a border). `from` is
	// that tile before the frame.
	[[nodiscard]] rom::Result<void> crossBorder(sim::FieldState &state, script::ScriptState &scripts,
												std::array<std::int32_t, 2> from) const;
	// The field starts: the zone's Start script, then its Built script.
	// The floating floors' draws of the field generator as the field is built in `zone`, or as a ride leads into it from
	// `from` (docs/re/distortion-world.md, Floating floors).
	void putUpFloors(std::uint16_t zone, std::optional<std::uint16_t> from, sim::Lcg &rng) const;
	[[nodiscard]] rom::Result<void> startField(sim::FieldState &state, script::ScriptState &scripts) const;
	// What the scripts' buffers hold now, in character codes.
	rom::Result<MessageBuffers> buffersOf(const script::ScriptState &scripts) const;
	// The box for the message the scripts show now: kept if it is the one shown, else from its first page.
	// 53 closes the message window and leaves its picture up (script-commands/000-099.md, Command 53): a shop's screen
	// takes it away, and so does the script's end, as the picture holds nobody. Whether there was one.
	static bool dropPicture(script::ScriptState &scripts);
	void dropBox();  // that, and the box drawn
	[[nodiscard]] rom::Result<MessageBox> boxFor(const script::ScriptState &scripts, const MessageBox &box) const;
	// The box's page's letters and how it comes in.
	[[nodiscard]] rom::Result<BoxPage> pageOf(const MessageBox &box) const;

	std::unique_ptr<sim::FieldWorld> world_;  // before the field, which asks it
	std::optional<sim::distortion::Tables> distortion_;  // the Distortion World's, from the ROM
	std::optional<sim::map_block::Canalave> canalave_;    // the Canalave Gym's lifts and walls, from the ROM
	std::optional<sim::map_block::Veilstone> veilstone_;  // the Veilstone Gym's bags and rails, from the ROM
	sim::LegendTargets legendTargets_{};  // where 763's sprites fly, from the ROM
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
	// Whether a frame may start scripts, battles and talks; stepPast's may not.
	enum class Starts : std::uint8_t { Any, None };
	// A frame, on copies of the state; and one that puts back what a failed frame changed (play_drop.cpp).
	[[nodiscard]] rom::Result<void> frame(const sim::FieldInput &input, bool confirm, bool held, Starts starts);
	[[nodiscard]] rom::Result<void> wholeStep(const sim::FieldInput &input, bool confirm, bool held, Starts starts);
	// The scripts dropped (script::dropScripts), with what they left in the field; then the player back where they began
	// if they had warped, and what would start them again at once marked refused until another zone is entered.
	struct Dropped {
		std::optional<script::ScriptStart> start;
		std::uint16_t script = 0;
		std::vector<std::uint16_t> trainers;
	};
	[[nodiscard]] Dropped drop(sim::FieldState &state, script::ScriptState &scripts) const;
	[[nodiscard]] rom::Result<void> putBack(sim::FieldState &state, script::ScriptState &scripts,
											const Dropped &dropped) const;
	// ScriptState::startedAt, kept while a script runs.
	static void keepStart(const sim::FieldState &state, script::ScriptState &scripts);
	// frame's phases, in order (play_step.cpp).
	[[nodiscard]] rom::Result<bool> stepMessage(MessageBox &box, script::ScriptState &scripts,
												const sim::FieldInput &input, const sim::FieldInput &before, bool confirm,
												bool keyHeld, std::vector<std::uint16_t> &sounds);
	// 565's programme by the clock last ticked on, and the MT's next draws (play_tv.cpp).
	void giveTv(script::Input &told);
	[[nodiscard]] rom::Result<void> runScripts(sim::FieldState &state, script::ScriptState &scripts,
											   const MessageBox &box, bool press, const sim::FieldInput &input,
											   const sim::FieldInput &before, Starts starts);
	// Trainer sight (docs/re/trainer-sight.md): whether a trainer saw the player, its records filled and script 3928
	// started.
	[[nodiscard]] rom::Result<bool> trainerSight(const sim::FieldState &state, script::ScriptState &scripts);
	// Every member, fainted ones too: all HP and PP, no status (command 334; a battle won beside the companion).
	void healParty(std::vector<sim::battle::Battler> &party) const;
	[[nodiscard]] rom::Result<void> takeScriptChanges(sim::FieldState &state, script::ScriptState &scripts,
													  sim::wild::State &wild);
	// Into another zone: its entry, and after a warp (not a walk across the border) the field's start.
	[[nodiscard]] rom::Result<void> enterFrom(const sim::FieldState &state, sim::FieldState &next,
											  script::ScriptState &scripts);
	// The watering can's frame while it is out, in place of the field's step (play_berries.cpp): the player's way along
	// the row, and the patch it waters.
	[[nodiscard]] rom::Result<std::optional<sim::FieldState>> waterStep(const sim::FieldState &state,
																		script::ScriptState &scripts, Garden &garden,
																		const sim::FieldInput &pad) const;
	// The rod's frame while one is out, in place of the field's step (play_fishing.cpp): its sounds, its lines in the
	// field's message, and the battle or the end. `press`: A is new.
	[[nodiscard]] rom::Result<std::optional<sim::FieldState>> rodStep(const sim::FieldState &state,
																	  script::ScriptState &scripts,
																	  sim::wild::State &wild, bool press,
																	  std::vector<std::uint16_t> &sounds) const;
	// The behaviour of the tile the player faces; none where there is no tile.
	[[nodiscard]] rom::Result<std::optional<std::uint8_t>> facedBehaviour(const sim::FieldState &state) const;
	// The field's own message, which holds the player until it is closed.
	[[nodiscard]] rom::Result<void> note(const script::Message &message);
	// Deep mud's sounds, and the wild Pokémon its presses meet (play_mud.cpp).
	[[nodiscard]] rom::Result<void> mudStep(const sim::FieldState &state, const sim::FieldState &next,
											const script::ScriptState &scripts, sim::wild::State &wild,
											std::vector<std::uint16_t> &sounds) const;
	[[nodiscard]] Heard heardOf(const sim::FieldState &state, const sim::FieldState &next, script::ScriptState &scripts,
								std::vector<std::uint16_t> sounds);
	// The floor box closed by its variable, and 283's return point kept in the field's state.
	void keepBoxes(sim::FieldState &next, script::ScriptState &scripts) const;
	// Sweet Scent's wait ended: a battle on an encounter tile, otherwise its script.
	[[nodiscard]] rom::Result<void> endScent(const sim::FieldState &next, script::ScriptState &scripts,
											 sim::wild::State &wild);
	// The Distortion World (docs/design/distortion-world.md, Hooks in play's step; play_distortion.cpp): the zone's
	// data, none outside it; the frame it plays in place of the field's step, none when the field's step runs; and
	// what follows a step there: its step triggers and fixed spots.
	[[nodiscard]] const sim::distortion::Zone *distortionZone(std::uint16_t zone) const;
	[[nodiscard]] rom::Result<std::optional<sim::FieldState>> distortionStep(const sim::FieldState &state,
																			  script::ScriptState &scripts,
																			  const sim::FieldInput &pad,
																			  std::vector<std::uint16_t> &sounds);
	[[nodiscard]] rom::Result<void> distortionAfter(const sim::FieldState &state, sim::FieldState &next,
													script::ScriptState &scripts);
	// The Canalave Gym's lifts (docs/design/map-blocks.md, Hooks in play's step; play_map_block.cpp): a frame of the
	// ride in place of the field's step, none when no ride runs; and the ride a step onto a lift starts.
	// Kind 4's push and slide in place of the field's step (play_map_block.cpp).
	[[nodiscard]] std::optional<sim::FieldState> bagStep(const sim::FieldState &state, script::ScriptState &scripts,
														 const sim::FieldInput &pad,
														 std::vector<std::uint16_t> &sounds) const;
	[[nodiscard]] std::optional<sim::FieldState> liftStep(const sim::FieldState &state, script::ScriptState &scripts,
														   std::vector<std::uint16_t> &sounds) const;
	void liftAfter(const sim::FieldState &state, sim::FieldState &next, script::ScriptState &scripts,
				   std::vector<std::uint16_t> &sounds) const;
	// The Poké Radar (play_radar.cpp): the place a patch is looked for round, and a step's charge.
	[[nodiscard]] sim::wild::RadarPlace radarPlace(const sim::FieldState &at) const;
	[[nodiscard]] rom::Result<void> chargeRadar(sim::wild::State &wild) const;
	[[nodiscard]] std::optional<sim::FieldState> radarStep(const sim::FieldState &state, sim::wild::State &wild) const;
	[[nodiscard]] rom::Result<void> endStep(const sim::FieldState &state, sim::FieldState &next,
											script::ScriptState &scripts, sim::wild::State &wild,
											std::uint8_t &eggSteps, sim::day_care::DayCare &dayCare,
											sim::Twister &twister, Starts starts);
	// Makes the trade 553 asked for in `wild`'s party (sim::trade::swap) and tells the script (script::tradeMade).
	[[nodiscard]] rom::Result<void> trade(sim::wild::State &wild, script::ScriptState &scripts) const;
	// The Day Care from the save's section 8, what the scripts are told of it, and what 432, 420 and 424 ask
	// (play_day_care.cpp).
	[[nodiscard]] rom::Result<void> loadDayCare();
	void giveDayCare(script::Input &told) const;
	[[nodiscard]] rom::Result<void> serveDayCare(sim::wild::State &wild, script::ScriptState &scripts);
	// 797's and 798's return of a member's Griseous Orb: the held Orb cleared, and Rotom, Giratina and Shaymin back to
	// form 0 (the explainer's reading; Rotom's form move goes as 772's form 0 takes it).
	[[nodiscard]] rom::Result<void> orbReturned(sim::battle::Battler &b) const;
	// The save's entry of `b` (the same personality, trainer id and species) in its Day Care, boxes or party, or none.
	[[nodiscard]] const formats::PartyMember *savedEntry(const sim::battle::Battler &b) const;
	// What sim::boxes' rules ask of the data (play_boxes.cpp).
	[[nodiscard]] sim::boxes::Data boxData() const;
	[[nodiscard]] rom::Result<void> dayCareEntries(formats::Save &s) const;
	std::vector<std::uint16_t> scorePoints_;  // 608's points by event, from the ARM9 code
	std::vector<std::uint32_t> recordCaps_;   // 485's cap for each game record, from the ARM9 code
	std::vector<std::uint16_t> prizes_;       // 678's prize table, from the ARM9 code
	std::vector<std::uint16_t> accessoryFinds_;  // 535's table, from the ARM9 code
	std::vector<std::uint16_t> frontierBanned_;
	std::vector<script::HallReward> hallRewards_;  // 804's table, from the ARM9 code
	std::array<std::uint16_t, formats::kGardenSpecies> gardenSpecies_{};  // 492's and 493's (arc/encdata_ex.narc)
	std::vector<std::uint16_t> ribbonFields_; // 560's and 561's ribbon table, from the ARM9 code
	std::vector<script::RematchRow> rematchRows_;  // 155's table, from overlay 5
	std::vector<std::uint16_t> ribbonNames_;  // 562's: each ribbon's entry in bank 535, from the same table
	std::vector<std::uint16_t> strollTable_;  // 737's table, from the ARM9 code
	std::uint32_t mapBlockBits_ = 0;          // 371's table as bits, from the ARM9 code
	std::vector<std::uint16_t> phraseWordList_;  // 585's list (script::readPhraseWordList)
	// 541's mode 6 id: the game draws it from its MT, which play does not keep; play draws from one seeded with the
	// trainer id (O191).
	std::uint32_t groupId_ = 0;
	// 565's timetable (script/tv.h), and the MT's next draws handed to the step's scripts (giveTv).
	script::tv::Timetable tv_{};
	std::array<std::uint32_t, script::kMainDraws> mainDraws_{};
	std::optional<std::array<std::vector<std::uint16_t>, 4>> fixedPhrase_;  // 682's (fixedPhraseWords)
	std::vector<script::Footprint> footprints_;  // 570's table, from overlay 5
	std::vector<script::TutorMove> tutorMoves_;  // 742's and 748's table, from overlay 5
	sim::day_care::EggData eggData_;  // what 425's egg is built from
	std::vector<formats::trade::Record> trades_;  // fld_trade.narc's records, by trade
	std::vector<std::uint16_t> tradeWanted_;      // each trade's wanted species, for 550 and 552
	std::uint16_t boxHand_ = 0;  // move items' item in hand while 171's screen is open (docs/design/boxes.md)
	bool evolutionScene_ = false;  // PlayOptions::evolutionScene
	sim::evolution::Rules evolutions_;  // each species' evolutions and the places of three (evolution.md)
	sim::form::Records formRecords_;  // the forms' own personal records (saves.md, Forms)
	FrontierData frontierData_;  // the Battle Frontier's scenes, for 708
	std::vector<std::uint16_t> regionalDex_;  // each species' regional Pokédex number, from pl_pokezukan.narc
	std::array<formats::dex::Species, formats::dex::initialGroups> nameGroups_;  // 734's, from zukan_data.narc
	std::vector<std::uint32_t> heights_;      // each species' height in decimetres, from zukan_data.narc
	std::vector<script::TutorBits> tutorSpecies_;  // 741's and 742's species table, from overlay 5
	std::vector<std::array<std::uint16_t, 2>> zoneMusic_;  // 762's: each zone's music by day and by night
	std::vector<script::ComputerEntrant> contestEntrants_;  // 250's computer entrants
	bool contestScreen_ = false;  // PlayOptions::contestScreen
	sim::contest::StageRules contestRules_;  // the stage's tables; the contest's own values are 250's
	struct ContestInputs {
		sim::contest::StageRules rules;
		std::array<sim::contest::StageEntrant, sim::contest::kEntrants> entrants{};
	};
	[[nodiscard]] rom::Result<ContestInputs> contestInputs(const script::ScriptState &scripts) const;
	[[nodiscard]] rom::Result<void> playContestStage(script::ScriptState &scripts,
													 const sim::contest::PlayerPlay &play) const;
	std::unique_ptr<const sim::wild::World> wildWorld_;
	std::vector<std::uint16_t> prices_;  // by item, from wildWorld_
	sim::mart::GoodsData goods_;         // the shops of goods', from the ARM9 code and overlay 7
	std::array<std::uint16_t, formats::kSwarmZones> swarmZones_{};  // the zones a daily swarm can be in (overlay 6)
	std::vector<std::uint8_t> zoneBytes_;  // by zone: the header's + 0x15 byte, which the save keeps
	sim::mart::Holdings goodsHeld_;
	// Save section 12's lists after the store, which 135 and 143 add to (script-commands/100-199.md, Commands 135 and
	// 143): 135's, 143's, and the bytes paired with 143's.
	std::array<std::uint8_t, formats::kStoreListBytes> storeSecond_{}, storeThird_{}, storeThirdPairs_{};
	SavedPhrase phrase_;
	std::optional<Signature> signature_;  // 299's, over the save's
	Garden garden_;  // the berry patches
	PoffinCase poffinCase_ = emptyPoffinCase();  // section 16's Poffin case: the save's, with 649's Poffins
	std::optional<std::uint16_t> giftWord_;  // 304's word for save section 14's record 0, once a script gives one
	sim::honey::Tables honeyTables_;
	// The journal's lines of a battle just over (play_journal.cpp): the last Pokémon met, and the last trainer beaten.
	void journalBattle(const sim::wild::State &after, script::ScriptState &scripts) const;
	// Gives the journal's newest page today's date, or begins a new one when it is another day's.
	void openJournal();
	// The day of the page that 460 gives in this step.
	void journalGiven(const sim::FieldState &state, script::ScriptState &scripts) const;
	// A map load's lines, before the zone's entry: a town's first time, or what was left or entered by a warp.
	[[nodiscard]] rom::Result<void> journalZone(std::uint16_t left, std::uint16_t zone, bool walked,
												script::ScriptState &scripts) const;
	// The line of a move used from the party's menu; `to` is the zone Fly goes to.
	void journalMove(sim::PartyUse use, std::uint16_t to, script::ScriptState &scripts) const;
	script::journal::Tables journalTables_;
	sim::clock::Stored clock_;      // the game clock's record: the last reading ticked on and the day count
	sim::clock::Moment clockStart_;  // the RTC's reading when play began, an input (PlayOptions::date, hour, ...)
	std::uint64_t clockFrames_ = 0;  // frames counted since, which move the RTC
	formats::berries::GrowthTable growth_{};  // each berry's growth, from nuts_data.narc
	std::uint8_t eggSteps_ = 0;  // the egg cycle's steps (sim::eggs::step), the save's section 8 + 0x1DC
	sim::day_care::DayCare dayCare_;  // the Day Care's slots and waiting egg, the save's section 8
	sim::Twister twister_{0};  // the game's twister, seeded as the field's generator (rng.md, G3), for the Day Care's egg
	// The marts' lists from the ARM9 code: 328's by list, 327's by the badge count, each as script::shopItems gave it.
	std::vector<script::Result<std::vector<std::uint16_t>>> martLists_, badgeMarts_;
	std::uint8_t hour_ = 12;
	bool infected_ = false;
	sim::FieldInput held_{};  // the input of the frame before, for newly pressed keys
	// The DS reads its keys once a pass of two frames, and its text printer steps on both with what the pass's first
	// frame read (re/options.md, Text speed in the field): whether the next frame is a pass's second, and A or B held then.
	// All three are in the saved state.
	bool passSecond_ = false;
	bool passHeld_ = false;
	bool passNew_ = false;  // held then, and not a pass before
	std::size_t glyphs_ = 0;  // of the font, which every character code must be within
	sim::FieldState state_;
	script::ScriptState scripts_;
	MessageBox box_;
	sim::wild::State wild_;
	std::optional<formats::Save> startSave_;
	std::array<std::uint8_t, 3> date_{};
	std::vector<std::uint8_t> saveFile_;
	bool passages_ = false;  // PlayOptions::passages
	std::function<void(const std::string &)> passedOver_;  // PlayOptions::passedOver
	std::optional<std::uint64_t> poisonHurt_;  // the field frame poison last hurt the party on (poisonShake)
	std::optional<std::uint64_t> ropeEnded_;  // the field frame the last Escape Rope ended on (useFade)
	Heard heard_;
	mutable std::string scriptError_;  // a record for the player, not state: kept by const runs of level scripts too
};

// Which of a character's `frames` shows the state, from 0. Sets of 16 frames or more: four a facing, in the order up,
// down, left, right, the running ones from 16 (play.md). Sets of 4 to 15: one a facing.
// Fewer: the first.
// Each zone's music by day and by night (the zone table's +0x0A and +0x0C), by zone number.
[[nodiscard]] rom::Result<std::vector<std::array<std::uint16_t, 2>>> zoneMusic(const fs::Tree &tree);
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

// A copy of `world` for turns that are only tried: the rules they play on past are not told, so each is still told when
// a real turn meets it.
[[nodiscard]] sim::wild::World untold(const sim::wild::World &world);

}  // namespace pt::apps
