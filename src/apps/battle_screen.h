#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "apps/battle_learn.h"
#include "apps/battle_opening.h"
#include "apps/battle_screen_next.h"
#include "apps/battle_screen_trainer.h"
#include "apps/battle_way_in.h"
#include "apps/battle_view.h"
#include "apps/game_audio.h"
#include "apps/menu_window.h"
#include "apps/move_pictures.h"
#include "formats/move_animation.h"
#include "apps/play.h"
#include "apps/pocket_screen.h"
#include "formats/text.h"
#include "input/controls.h"
#include "render/renderer.h"
#include "sim/battle.h"
#include "sim/battle.h"
#include "sim/wild.h"

// The battle as the player sees and drives it in play (docs/design/battle-view.md, Playing): the turn's messages and
// HP drains paced over frames, then the command menu, whose choice goes to Game::choose. Reads the battle; never
// changes it.
namespace pt::apps {

// The banks of msgdata/pl_msg.narc a battle shows, the font and the message box's art.
struct BattleText {
	formats::Font font;
	MessageArt box;
	std::vector<formats::Message> battle;   // bank 368
	std::vector<formats::Message> moveUse;  // bank 0: a move's use, three a move
	std::vector<formats::Message> species;  // bank 412
	std::vector<formats::Message> moves;    // bank 648, for the menus
	std::vector<formats::Message> movesInLines;  // bank 647: the same names in small letters
	std::vector<formats::Message> types;    // bank 624
	std::vector<formats::Message> items;    // bank 392: item names
	std::vector<formats::Message> abilities;  // bank 610: ability names
	std::vector<formats::Message> trainerNames;    // bank 618, by trainer number
	std::vector<formats::Message> trainerClasses;  // bank 619, by trainer class
	std::vector<formats::Message> trainerLines;    // bank 0x269 (battle_screen_trainer.h)
	std::vector<formats::Message> members;  // bank 3: what the members' screen says
	MenuArt window;                                // a level's window
	std::vector<std::vector<std::uint16_t>> stats;  // its rows' names
	std::vector<std::vector<std::uint16_t>> stages;  // the names a line has for a Stage, by it (bank 551)
	std::vector<formats::Message> ailments;  // bank 219: the words for a status in a line, sleep, poison, burn, paralysis, freeze and two more
	std::vector<formats::Message> flavours;  // bank 606: the words for a berry's taste, spicy, dry, sweet, bitter, sour
};
inline constexpr std::uint16_t kTrainerNames = 618, kTrainerClasses = 619, kAbilityNames = 610, kMemberMessages = 3, kAilmentNames = 219, kFlavourNames = 606;
inline constexpr std::uint16_t kCantBeSwitched = 78;  // of kMemberMessages, buffer 0 the battler's name
inline constexpr std::uint16_t kMoveUseMessages = 0, kMoveNames = 648, kMoveNamesInLines = 647,
							   kTypeNames = 624;
[[nodiscard]] rom::Result<BattleText> readBattleText(const fs::Tree &tree);

// Frames the game takes, measured on one turn of the wild battle (battle-view.md, Playing).
struct Pacing {
	std::uint32_t letter = 4;    // a message's letters come out one at a time
	std::uint32_t hold = 50;     // a message stays once it is out
	std::uint32_t move = 125;    // a move's message and its animation
	std::uint32_t moveNoScene = 51;  // the same with the battle scene OFF: no animation (battle-view.md, Battle scene)
	std::uint32_t statusNoScene = 4;  // a status move's with the scene OFF: no target's flash either (the same)
	std::uint32_t drainStep = 2; // the HP bar moves one step
	std::uint32_t afterDrain = 24;
	std::uint32_t waited = 150;  // a line that ends in the wait for the player stays this long unless pressed
	std::uint32_t faint = 106;   // the fainting Pokémon's drop, before its line
	std::uint32_t trainerSlide = 26;  // a trainer's way in or out, 5 pixels every second frame
	std::uint32_t sendOut = 173; // the player's Pokémon coming out, after its line
	std::uint32_t expStep = 1;   // the EXP bar moves one pixel
	// For a move's animation, which waits for them: the frames of each sound, and of each cry by its number
	// (formats::sound::cryNumber); may be none.
	SoundFrames soundFrames{}, cryFrames{};
	std::shared_ptr<const MoveTables> moveTables{};	 // where its effects stand; may be none
	std::vector<assets::CryDelay> cryDelays{};  // by species; one that is not there cries at once and moves as most do
};

// How an HP bar drains (pc.md R5): at the DS's rate, a step every few frames as Pacing says, or in a fixed time of
// the wall clock whatever the amount. Drawing only: the battle's HP is set at once either way.
enum class HpDrain : std::uint8_t { Game, Fast };
struct DrainClock {
	HpDrain mode = HpDrain::Game;
	std::uint64_t fastNs = 250'000'000;  // Fast's time
	std::uint64_t now = 0;               // the wall clock in nanoseconds; Fast only
};

// The frames from when `species` stands there to its cry, seen from the front on side 1 and from behind on side 0.
[[nodiscard]] std::uint32_t cryWait(const Pacing &pacing, std::uint16_t species, std::uint8_t side);
// The frames from when `species` stands there to what follows its animation: on side 1 the next line, on side 0 the menu.
[[nodiscard]] std::uint32_t entranceWait(const Pacing &pacing, std::uint16_t species, std::uint8_t side);

// A cry asked for whose species' delay is not over.
struct LateCry {
	Cry cry;
	std::uint32_t frames = 0;
};

// One thing the screen shows for a while.
// What Beat::cured names beside a status: no bits of the status word.
inline constexpr std::uint32_t kCuredConfusion = 1u << 30, kCuredLove = 1u << 31;

struct Beat {
	// Sound: asks for sequence `number`; Foe: hides the foe's sprite (number 0) or shows it (1); Cry: asks for species
	// `number`'s cry in mode `entry`, panned to `side`'s place; Stop: ends sequence `number`; Victory: its music starts.
	// Away: hides battler `side`'s sprite between a two-turn move's turns (number 1) or shows it again (0). Opening: the
	// OpeningPart `number` starts. Throw: ball `number` is thrown at the foe, `side` the shakes shown and `entry` whether
	// it catches (1). They take no frame. Learn: party member `side`'s level `number` brought a move that waits
	// (MoveQuestion), and the beat stays until BattlePlay takes it away. Trainer: the foes' trainer `side`, 0 or 1, slides
	// in (number 1) or out (0). Enter, no frame: `side`'s newcomer, `number` in the screen's `entering`, takes its place.
	// Stats: a level's window (battle-view.md, A level) with `stats`, what they gained with `number` 1; Confirm or Cancel
	// ends it. NextFoe, no frame: the foe's place is empty for BattleScreen::nextFoe (number 0), or its clock starts (1);
	// in a double battle also a switch's clock, DoubleScreen::switchedFoes' (kSwitchBegins), and its end (kSwitchEnds).
	// Pictures, no frame: move `number`'s animation by battler `side` on `other` starts, its second form with `entry` 1;
	// `stat` is Magnitude's number. PicturesEnd: lasts until it is over,
	// or for `entry` frames after its last command.
	// Scene, no frame: the battle's own script `number` (formats::move_animation::kBattleArchive) starts for battler `side`.
	// Doll, no frame: battler `side`'s is as the Doll `number` says.
	// OwnSwitch, no frame: BattleScreen::own's part `number` starts. Of a double battle's two of each, battler `side`'s.
	enum class Kind : std::uint8_t {
		Line, Drain, Wait, Exp, Level, SendIn, Sound, Foe, Cry, Stop, Victory, Opening, Throw, Trainer, Away, Learn, Enter,
		Stats, NextFoe, OwnSwitch, Pictures, PicturesEnd, Scene, Doll
	};
	Kind kind = Kind::Line;
	std::uint16_t bank = 0, entry = 0;  // Line: the message
	std::uint8_t side = 0;              // Line: whose name buffer 0 holds, kPlayerSide the player's, kFoeTrainer
	                                    // the foes' trainers' classes and names; Drain: whose HP
	std::uint16_t hp = 0;               // Drain: the HP it ends at; Level: with `number`, the HP it brings
	std::uint32_t frames = 0;           // Line and Wait: how long
	std::uint32_t out = 0;              // Line: when its letters are out; from then Confirm or Cancel ends it
	std::uint32_t number = 0;           // Level: the new maximum HP, 0 to leave both; Line: what buffer 1 holds; Exp: the player's total it fills to; Sound, Foe
	std::uint16_t item = 0;             // Line: when not 0, buffer 1 holds this item's name in place of `number`; with `other`, 2 and 1, or with `moveFirst` 1 and 2
	std::int8_t pan = 0;                // Sound: the game's pan, -127 (left) to 127; 0 plays it unpanned
	formats::move_animation::Sweep sweep{};  // Sound: how the pan moves
	std::uint16_t page = 0;                  // Line: the message's page
	std::uint16_t move = 0;                  // Line: when not 0, buffer 1 holds this move's name in place of `number`
	std::uint16_t species = 0;               // Line: when not 0, buffer 1 holds this species' name in place of `number`
	std::uint8_t ability = 0;                // Line: when not 0, buffer 1 holds this ability's name in place of `number`
	std::uint8_t stat = 0;                   // Line: when not 0, the stat this Stage is, in the buffer after those before
	std::uint8_t other = sim::battle::kNoBattler;  // Line: whose name buffer 2 holds, if a battler's
	std::uint8_t otherAbility = 0;           // Line: when not 0, buffer 3 holds this ability's name
	std::uint16_t otherMove = 0;             // Line: when not 0, buffer 2 holds this move's name
	std::uint8_t flavour = 0;                // Line: when not 0, buffer 2 holds the word for this berry's taste, from 1
	std::uint8_t type = 0;                   // Line: when not 0, buffer 2 holds the name of the type before this number
	std::uint32_t cured = 0;                 // Line: when not 0, the word for these status bits, or kCuredConfusion or
	                                         // kCuredLove, in the buffer after those before
	std::array<std::uint16_t, 6> stats{};    // Stats: as sim::battle::Gain has them
	bool moveFirst = false;                  // Line: `move`'s name, or `number`, is in buffer 0 and `side`'s name in
	                                         // buffer 1; with `item` and `move`, they are in 0 and 1
	std::uint32_t least = 0;                 // Line: the frames it stays however soon its letters are out (battle_screen_letters.h)
	bool operator==(const Beat &) const = default;

	static constexpr std::uint32_t kSwitchBegins = 2, kSwitchEnds = 3;  // NextFoe's `number`
};

// A battler's substitute on the screen: none, its doll in the battler's place, or aside for its owner's move.
enum class Doll : std::uint8_t { None, Stands, Aside };

inline constexpr std::uint8_t kPlayerSide = 4, kFoeTrainer = 5;  // past a double battle's battlers
inline constexpr std::uint8_t kFirstMember = 6;                  // and party member m is kFirstMember + m

// Pockets: the field's pocket screen, which BattlePlay steps and draws while it is up. Targets: a double battle's
// choice of the battler a move aims at.
enum class BattleMenu : std::uint8_t { None, Commands, Moves, Members, Pockets, Targets, Question, Forfeit };

// What the screen draws of the player's fighter beyond its battler: its moves' types and full PP, its gender (none:
// genderless), and its growth rate's totals by level (none: no EXP bar).
struct FighterLooks {
	std::array<std::uint8_t, 4> moveTypes{};
	std::array<std::uint8_t, 4> maxPp{};
	std::array<bool, 4> sendsBack{};  // Baton Pass, U-turn or Healing Wish: the members open to pick who comes in
	std::optional<bool> female;
	std::optional<formats::ExperienceTable> growth;
	bool traded = false;  // its original trainer is not the player: the boosted experience line
};
[[nodiscard]] FighterLooks fighterLooks(const sim::battle::Battler &battler, const sim::battle::Data &data, bool traded);

// The bag's item being used, while the members and then the moves are open to pick who and what it is for.
struct ItemUse {
	std::uint16_t item = 0;
	bool asksMove = false;            // it gives one move PP
	std::vector<FighterLooks> looks;  // the members', for their moves
};

struct BattleScreen {
	sim::battle::BattleState shown;            // what is drawn: HP as drained so far
	std::array<std::uint32_t, 2> drainHp{};    // the HP drawn, in 1/256
	std::deque<Beat> beats;
	std::uint32_t beatFrame = 0;
	std::optional<std::uint64_t> drainStart;   // Fast: when the drain began, and from what HP (1/256)
	std::uint32_t drainFrom = 0;
	std::optional<Beat> line;                  // the message the box shows
	std::uint8_t letterFrames = 4;             // the frames its letters come apart, as Pacing::letter
	std::optional<MessageBox> printing;        // its letters as a held key has them (printLine); none: as with no key
	BattleMenu menu = BattleMenu::None;
	std::uint8_t command = 0, move = 0;        // the cursor: Fight, Bag, Pokémon, Run in rows of two; moves the same
	std::uint8_t member = 0;                   // the cursor in the members, in rows of two
	// The player's party as the battle holds it, and the member out; the caller keeps them current. The fighter's
	// entry is drawn with the battle's HP.
	std::vector<sim::battle::Battler> party;
	std::uint8_t fighting = 0;
	std::uint32_t trainerId = 0;               // the player's: another's Pokémon has the boosted experience line
	bool mustSwitch = false;                   // the fighter fainted: the members, with no way back, until one is sent
	// Baton Pass's move slot while the members are open to pick who it passes to (battle-moves.md, Baton Pass).
	std::optional<std::uint8_t> passing;
	std::optional<ItemUse> itemUse;
	std::optional<sim::battle::Battler> coming;  // the member a SendIn beat brings out, and how it looks
	FighterLooks comingLooks;
	// By battler, who its Enter beats bring in, by the beat's number; the beat puts it in `shown` with the HP it has
	// then. The looks are the player's own newcomer's, when one comes in.
	std::array<std::vector<sim::battle::Battler>, 2> entering;
	std::optional<FighterLooks> enteringLooks;
	bool noEffect = false;                     // the box says the item would do nothing
	bool notice = false;                       // the box says a command is not there yet
	bool stays = false;                        // the members' screen says that the fighter can't be switched out
	bool ending = false;                       // the battle is over once the beats are shown
	bool won = false;                          // the victory's music has started
	bool done = false;                         // and they are
	// From the ROM's data: the player's moves' types and full PP, each side's gender (none: genderless).
	std::array<std::uint8_t, 4> moveTypes{};
	std::array<std::uint8_t, 4> maxPp{};
	std::array<bool, 4> sendsBack{};
	sim::battle::MoveBars bars{};  // of the moves the menu offers; the caller keeps them current
	bool reopens = false;          // the moves' menu opens again once the line is shown
	std::array<std::optional<bool>, 2> female{};
	// The player's: the experience drawn, and the totals of its growth rate by level (none: no EXP bar).
	std::uint32_t exp = 0;
	std::optional<formats::ExperienceTable> growth;
	bool traded = false;  // its original trainer is not the player: the boosted experience line
	std::vector<std::uint16_t> playerName;  // character codes, for lines that name the player
	bool foeHidden = false;                 // in the ball
	std::array<bool, 2> away{};             // by battler: between a two-turn move's turns, its sprite gone
	std::array<Doll, 2> dolls{};            // by battler
	std::optional<Beat> asksPictures;       // the last step's Pictures beat, for BattlePlay to start
	std::optional<MovePictures> moving;     // the move's animation while it plays
	std::optional<BattleOpening> opening;   // while the battle opens, until its first menu
	std::optional<NextFoe> nextFoe;         // a trainer's next Pokémon, from the fall of the one before until it is out
	OwnSwitch own;                          // the player's switch while it plays
	std::uint16_t comingBall = 0;           // what `coming` is in
	std::optional<BallThrow> thrown;        // the ball thrown at the foe, until it is gone; on a catch it stays
	std::array<std::uint16_t, 2> balls{};   // the items the two Pokémon come out of
	// The foe's trainer: class and name for the lines that name them, what they say in the battle, and how far their
	// picture is off its place to the right, none while it is not shown (battle-view.md, Trainers' lines).
	std::array<std::vector<std::uint16_t>, 2> trainerNames;
	TrainerLines trainerLines;
	bool trainerDue = true;  // the pass before the next turn's menu, when they may speak, has not come yet
	std::optional<std::uint32_t> trainerOff;
	std::uint8_t trainerShown = 0;  // which trainer it is: 0, a single battle has one
	std::optional<MoveQuestion> learn;     // while a Learn beat is first
	std::vector<std::uint16_t> sounds;      // what the last step's Sound beats asked for
	std::vector<Cry> cries;                 // and its Cry beats
	std::vector<LateCry> lateCries;
	std::vector<PannedSound> panned;        // and its Sound beats with a pan
	std::vector<std::uint16_t> stopped;     // and its Stop beats
	// SHIFT's question (battle.md, Battle style), from askSwitch until answered: the trainer's class and name for its
	// line, the cursor (0 Switch Pokémon, 1 Keep battling), and the answer for the caller to play (none: keep battling).
	std::optional<std::array<std::vector<std::uint16_t>, 2>> asking;
	std::uint8_t answerCursor = 0;  // also the forfeit question's: 0 yes, 1 no
	// A Frontier facility's battle (battle-view.md, The Frontier's battles): no bag, and RUN asks whether to forfeit.
	bool facility = false;
	std::optional<std::optional<std::uint8_t>> answered;

	// Takes the looks of the fighter in shown.battlers[0], its experience drawn as it has.
	void look(const FighterLooks &looks);
};

// A battler's gender by its species' ratio and its personality's low byte (battle-view.md, Playing): none for 255,
// female for 254, male for 0, else female when the byte is below the ratio.
[[nodiscard]] std::optional<bool> isFemale(const sim::battle::Battler &battler, const sim::battle::Data &data);

// The screen for a battle that has begun: the wild Pokémon appears, the player sends theirs out, then the menu.
[[nodiscard]] BattleScreen openBattle(const sim::battle::BattleState &state, const sim::battle::Data &data,
									 const BattleText &text, const Pacing &pacing);
// The opening as play shows it, in place of openBattle's beats (battle-view.md, Opening): the slide, the lines, the
// trainers' rows of balls, `party`'s and the foe's of `foes`, and both Pokémon coming out.
void playOpening(BattleScreen &screen, const std::vector<sim::battle::Battler> &party, std::size_t foes,
				 const BattleText &text, const Pacing &pacing);
// After the beats, a trainer's next Pokémon, screen.nextFoe, comes in (battle-view.md, The next Pokémon).
void playNextFoe(BattleScreen &screen, const BattleText &text, const Pacing &pacing);
// After the beats, the battle asks SHIFT's question about its next Pokémon, shown.battlers[1], whose place is empty until
// playNextFoe: Switch Pokémon opens the members (Cancel goes back), and Confirm on one standing and not out, or on Keep
// battling, puts the answer in `answered`. `trainer` names the class and name.
void askSwitch(BattleScreen &screen, std::uint16_t trainer, const sim::battle::Data &data, const BattleText &text,
			   const Pacing &pacing);
// One frame. Returns the player's choice when the menu takes one; the caller plays it and calls playTurn. Bag puts
// the menu at Pockets, which the caller steps (BattlePlay). On the commands and the moves, a move key (Move1 to
// Move4) picks that move, and `pointer`, over the picture of one DS screen, points and clicks (controls.md, The PC
// interface).
[[nodiscard]] std::optional<sim::wild::Choice> stepBattleScreen(BattleScreen &screen, input::Actions pressed,
																const Pacing &pacing, const DrainClock &clock = {},
																const input::Pointer &pointer = {});
// A Fast drain's bar as at `clock.now`, for a picture between steps; the drain still ends in a step.
void showDrain(BattleScreen &screen, const DrainClock &clock);
// A switch to party member `member`, before the turn it takes is played: unless the fighter fainted, the fighter is
// called back; then the member comes out (a SendIn beat) and its line. `looks` is the member's.
void playSwitch(BattleScreen &screen, std::uint8_t member, const FighterLooks &looks, const BattleText &text,
				const Pacing &pacing);
// Each move's animation's sounds, by the attacker's side (0 the player's, 1 the foe's; + kSecondForm for the turn a
// two-turn move strikes) and move number (move-animations.md); a move whose script was refused has none.
inline constexpr std::size_t kSecondForm = 2;
using MoveSounds = std::array<std::vector<std::vector<formats::move_animation::Sound>>, 2 * kSecondForm>;
[[nodiscard]] rom::Result<MoveSounds> readMoveSounds(const fs::Tree &tree);

// The turn just played, as beats: a thrown ball first (battle-view.md, Catching): the throw's line, the ball's sounds,
// the foe drawn into it, its shakes, then the catch's line or the foe breaking out and the line for the shakes; each
// move's message, its HP drain, a critical hit, its effectiveness or a miss, a
// faint; after a win, the experience gained, the EXP bar filling and each level reached; then the menu, or the end of
// the battle by `outcome`. `after` is the battle after the turn, none if it ended. With `sounds` and the battle scene
// on, each move's line asks for its animation's sounds as they come (play-audio.md, Move sounds).
void playTurn(BattleScreen &screen, const sim::battle::Turn &turn, const std::optional<sim::battle::BattleState> &after,
			  std::optional<sim::wild::Outcome> outcome, const sim::battle::Data &data, const BattleText &text,
			  const Pacing &pacing, const MoveSounds *sounds = nullptr);

// A battler's name in character codes: its nickname, or its species' name when it has none (a foe).
[[nodiscard]] std::vector<std::uint16_t> battlerName(const sim::battle::Battler &battler, const BattleText &text);
// The line `entry` of the trainers' bank said by the foe's trainer, who slides in, says it page by page and slides
// out, or stays in after the battle's end (`stays`).
void sayTrainer(BattleScreen &screen, std::uint16_t entry, bool stays, const BattleText &text, const Pacing &pacing);
// After a win over a trainer: the line that they are beaten, theirs (`entry`, none: they say nothing), and the prize's.
void playBeaten(BattleScreen &screen, std::uint32_t prize, std::optional<std::uint16_t> entry, const BattleText &text,
				const Pacing &pacing);
// Trainer `trainer`'s class and name, empty past the data.
[[nodiscard]] std::array<std::vector<std::uint16_t>, 2> trainerNames(std::uint16_t trainer, const sim::battle::Data &data,
																	 const BattleText &text);
// The screen's picture: the battle art (background, platforms and sprites, from `art`), the HP boxes as drained, the
// message box with the line shown or the menu's question, and the menu; the foe's trainer's picture `trainer` where
// the screen shows it; `opening` is what the battle's opening draws, none: it is drawn as if over.
[[nodiscard]] render::Picture battleScreenPicture(const BattleScreen &screen, const BattleArt &art,
												  const assets::HpBoxArt &boxes, const BattleText &text,
												  const formats::Image &trainer = {},
												  const OpeningArt *opening = nullptr);

// A double battle as the player sees and drives it (battle-view.md, Double battles): each standing battler of the
// player's, 0 then 2, is asked for a command; Fight leads to its moves, and a move that aims at one foe to the target
// grid (the other side's 3 and 1 above, the player's 0 and 2 below, only a standing foe taken). Cancel goes back a
// menu; on battler 2's commands, Cancel or its fourth command (Cancel in place of Run) goes back to battler 0's
// commands. Beat sides are battlers.
struct DoubleScreen {
	sim::battle::BattleState shown;  // what is drawn: HP as drained so far
	std::array<std::uint32_t, 4> drainHp{};   // in 1/256
	std::array<bool, 4> away{};               // as BattleScreen's
	std::array<Doll, 4> dolls{};
	std::optional<Beat> asksPictures;         // and these two
	std::optional<MovePictures> moving;
	std::deque<Beat> beats;
	std::uint32_t beatFrame = 0;
	std::optional<std::uint64_t> drainStart;
	std::uint32_t drainFrom = 0;
	std::optional<Beat> line;
	std::uint8_t letterFrames = 4;            // as BattleScreen's
	std::optional<MessageBox> printing;       // as BattleScreen's
	BattleMenu menu = BattleMenu::None;
	std::uint8_t asking = 0;                  // the battler the menu is for: 0 or 2
	std::uint8_t command = 0, move = 0;
	std::uint8_t target = 0;                  // the cursor in kDoubleTargets
	sim::battle::MoveBars bars{};             // as BattleScreen's, of the asked battler, and the next
	bool reopens = false;
	std::array<sim::battle::Choice, 2> chosen{};
	std::array<std::optional<bool>, 4> female{};
	std::array<FighterLooks, 2> looks{};      // battlers 0 and 2: their moves' types and full PP
	// The player's party as the battle holds it, and the members out as battlers 0 and 2; the caller keeps them current.
	std::vector<sim::battle::Battler> party;
	std::array<std::uint8_t, 2> out{};
	std::uint8_t member = 0;                    // the cursor in the members
	std::optional<std::uint8_t> sending;        // the member taken for shown.replacing, which the caller plays
	bool switching = false;                     // the members are open for the asked battler's switch by choice
	std::optional<sim::battle::Choice> passing;  // or for who comes in by this move of its: Baton Pass, U-turn or Healing Wish
	std::optional<sim::battle::BattleState> coming;  // the battle after the turn, drawn from its SendIn
	std::vector<sim::battle::Battler> entering;      // who the Enter beats bring in, by the beat's number
	// Who comes in for a fallen one (battle-view.md, In a double battle): the battlers, once every place of the player's
	// has its member; then the clocks of the foes' two and of each battler that goes back or is thrown.
	std::vector<std::uint8_t> comers;
	std::array<NextFoe, 2> nextFoes{};
	std::array<NextFoe, 2> switchedFoes{};  // who a trainer's switch brings in this turn: in `nextFoes` while it plays
	std::array<OwnSwitch, 4> own{};
	std::array<std::uint8_t, 2> foeParty{};    // the foes' trainers' party sizes
	std::optional<BattleOpening> opening;      // as BattleScreen's
	std::array<std::uint16_t, 4> balls{sim::battle::kPokeBall, sim::battle::kPokeBall, sim::battle::kPokeBall, sim::battle::kPokeBall};
	std::vector<std::uint16_t> sounds;  // what the last step's Sound beats asked for
	std::vector<Cry> cries;             // and its Cry beats
	std::vector<LateCry> lateCries;
	std::vector<PannedSound> panned;    // and its Sound beats with a pan
	std::vector<std::uint16_t> stopped;  // and its Stop beats
	bool notice = false;
	bool noEffect = false;               // as BattleScreen's
	bool stays = false;                  // as BattleScreen's, of the battler asked
	std::optional<ItemUse> itemUse;      // as BattleScreen's
	std::optional<BallThrow> thrown;     // as BattleScreen's, at battler `thrownAt`
	std::uint8_t thrownAt = 1;
	bool ending = false;
	bool won = false;  // the victory's music has started
	bool done = false;
	std::vector<std::uint16_t> playerName;
	// As BattleScreen's, for the one or two trainers: a second has empty names when there is none.
	std::array<std::array<std::vector<std::uint16_t>, 2>, 2> trainerNames;
	std::array<std::vector<std::uint16_t>, 2> partnerNames;  // a companion's class and name
	std::optional<std::uint32_t> trainerOff;
	std::uint8_t trainerShown = 0;
	std::optional<MoveQuestion> learn;  // as BattleScreen's
};
// What a battle's screen keeps from one turn's choice to the next, beside the battle's state.
struct BattleCursors {
	std::uint8_t command = 0, move = 0;
	TrainerLines::Said said;
	bool operator==(const BattleCursors &) const = default;
};
// The target grid by cursor: top left, top right, bottom left, bottom right.
inline constexpr std::array<std::uint8_t, 4> kDoubleTargets{3, 1, 0, 2};

// The foes' cries as a double battle opens, before its other beats, each after its species' delay and battler 3's a
// ball later (play-audio.md, Cries).
void cryFoes(DoubleScreen &screen, const Pacing &pacing);
// An item's frame with the members or their moves open (BattleMenu::Members, Moves; `itemUse` set): both choices once made.
std::optional<std::array<sim::battle::Choice, 2>> stepDoubleItem(DoubleScreen &screen, const input::Actions &pressed);
std::optional<std::array<sim::battle::Choice, 2>> stepDoubleMembers(DoubleScreen &screen, const input::Actions &pressed);
// The player's HP bars while a menu is open, with what battler 0's item gives while battler 2 is asked.
void showGiven(DoubleScreen &screen, const std::optional<sim::wild::Given> &given);
// The opening as play shows it (battle-view.md, Opening), before the first menu: `party` is the player's, and the
// foes' trainers' names and party sizes are the screen's. Not for a multi battle, whose own is not measured.
void playDoubleOpening(DoubleScreen &screen, const std::vector<sim::battle::Battler> &party, const BattleText &text, const Pacing &pacing);

// The screen for a double battle that has begun: the menu for the first standing battler. The opening's lines are
// not played (O84).
[[nodiscard]] DoubleScreen openDouble(const sim::battle::BattleState &state, const sim::battle::Data &data);
// One frame. Returns both choices once the last standing battler has its move and target; a fainted battler's is
// left at its default. A move the double battle does not play, or with no PP, is not taken. When the beats end with a
// battler waiting for a member (shown.replacing), the members show, with no way back, and Confirm on one that stands
// and is not out puts it in `sending`.
// The move keys and the pointer work as stepBattleScreen's, and the pointer on the targets too.
[[nodiscard]] std::optional<std::array<sim::battle::Choice, 2>> stepDoubleScreen(
	DoubleScreen &screen, input::Actions pressed, const sim::battle::Data &data, const Pacing &pacing,
	const DrainClock &clock = {}, const input::Pointer &pointer = {});
void showDrain(DoubleScreen &screen, const DrainClock &clock);
// The turn just played, as beats: each move's message once, then for each target it reached its drain, a critical
// hit, its effectiveness or a miss, and a faint; then each experience gain and level reached, by battler. `after` is
// the battle after the turn, none if it ended.
void playDoubleTurn(DoubleScreen &screen, const sim::battle::Turn &turn,
					const std::optional<sim::battle::BattleState> &after, const sim::battle::Data &data,
					const BattleText &text, const Pacing &pacing, const MoveSounds *sounds = nullptr,
					bool won = false);
// The member sent in for the battler that was waiting, `after` the battle as the replacement left it. `sending` is
// cleared. Once no battler waits, everyone who comes in does, in battler order (battle-view.md, In a double battle).
void playDoubleReplace(DoubleScreen &screen, const sim::battle::BattleState &after, const BattleText &text,
					   const Pacing &pacing);
// playBeaten after a double battle, by trainer: a lone one says their entries in turn; of two, the first says theirs and
// slides out before the second comes in.
void playBeaten(DoubleScreen &screen, std::uint32_t prize, const std::array<std::vector<std::uint16_t>, 2> &entries,
				const BattleText &text, const Pacing &pacing);
// The picture: `art`'s background, platforms and sprites, the four HP boxes as drained, the line or the asked
// battler's question, and the menu. `opening` has the balls of who comes in.
[[nodiscard]] render::Picture doubleScreenPicture(const DoubleScreen &screen, const DoubleArt &art,
												  const assets::HpBoxArt &boxes, const BattleText &text,
												  const std::array<formats::Image, 2> &trainers = {},
												  const OpeningArt *opening = nullptr);

// Whether a Pokémon of the player's shows a red HP bar, until the victory's music (play-audio.md, The low HP alarm).
[[nodiscard]] bool lowHp(const BattleScreen &screen);
[[nodiscard]] bool lowHp(const DoubleScreen &screen);

// The battle in pt_play's window: opens a BattleScreen when Game's battle begins (a DoubleScreen for a double one), steps it a frame at a
// time, plays the menu's choices through Game::choose, and draws the screen's picture over the whole screen. The background and
// platforms are those of Game::battlePlace.
class BattlePlay {
public:
	[[nodiscard]] static rom::Result<BattlePlay> create(const rom::Image &image, const fs::Tree &tree);
	// Whether the battle has the frame: Game has one, single or double, or the last one's messages are still shown.
	[[nodiscard]] bool active(const Game &game) const {
		return screen_.has_value() || doubleScreen_.has_value() || game.battle().has_value() || game.doubles().has_value() ||
			   game.moveWaiting().has_value();
	}
	// One frame: opens the screen if a battle began, steps it, and plays a choice. When Game refuses a choice, the menu
	// stays up and the error is returned.
	// `pointer` is over the battle's picture (stepBattleScreen); `held`, the actions held, by which a line prints faster.
	[[nodiscard]] rom::Result<void> step(Game &game, const input::Actions &pressed, std::uint64_t now = 0,
										 const input::Pointer &pointer = {}, const input::Actions &held = {});
	// Plays the way into each battle before it opens (battle-view.md, The way in); without this a battle opens at once.
	void playWaysIn() { waysIn_ = true; }
	// Whether the way in still needs the field's last picture, which scene() then draws from.
	[[nodiscard]] bool wantsField() const { return way_ && !wayDrawing_; }
	[[nodiscard]] rom::Result<void> takeField(render::Renderer &renderer, const render::Picture &field);
	// Opens the battle at its next step, for a way in that cannot be drawn.
	void skipWayIn() { endWayIn(); }
	// Whether scene() has a picture: the screen is open, or the way in has its field. A battle that began on this
	// frame's field step has none until its first step().
	[[nodiscard]] bool drawable() const { return screen_.has_value() || doubleScreen_.has_value() || wayDrawing_.has_value(); }
	// The frame's scene: the screen's picture over the whole screen. Its texture is the renderer's; forget() lets go of
	// it before the renderer goes.
	[[nodiscard]] rom::Result<render::Scene> scene(render::Renderer &renderer, std::uint64_t now = 0);
	void pictureEnded();
	void forget();
	// Closes the screen, for a battle play left (Game::leaveBattle).
	void close() { screen_.reset(), doubleScreen_.reset(), way_.reset(), wayDrawing_.reset(), entered_ = false; }
	// For a state loaded in the middle of a battle (time-machine.md): the screen closes, and the next step opens it at
	// the player's choice, with no way in, no opening and no line.
	void resume() { close(), resuming_ = true, cursors_.reset(); }
	// The same with the menu's cursors as they were at that choice, so that the next step takes a press.
	void resume(const BattleCursors &cursors) { resume(), cursors_ = cursors; }
	// At the choice (atChoice): what resume takes.
	[[nodiscard]] BattleCursors cursors() const;
	// The bag's places, kept between openings.
	[[nodiscard]] const PocketMemory &pocketMemory() const { return pocketMemory_; }
	void setPocketMemory(const PocketMemory &memory) { pocketMemory_ = memory; }
	// Whether the player is at a battle's first choice of a turn, where the game's state alone brings the battle back.
	[[nodiscard]] bool atChoice() const;
	void setDrain(HpDrain mode, std::uint64_t fastNs) { drain_.mode = mode, drain_.fastNs = fastNs; }
	[[nodiscard]] HpDrain drain() const { return drain_.mode; }
	// The ROM's battle data it read: species, moves and the rest.
	[[nodiscard]] const sim::battle::Data &data() const { return data_; }
	// The name lines such as a ball's throw give the player, in character codes.
	void setPlayerName(std::vector<std::uint16_t> name) { playerName_ = std::move(name); }
	// What the last step asked to be heard: the pocket screen's sounds and the throw's.
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }
	// Whether the victory's music has started, for the battle shown.
	[[nodiscard]] bool won() const;
	// lowHp of the screen that is open.
	[[nodiscard]] bool lowHp() const;
	// The cries the last step asked for (play-audio.md, Cries).
	[[nodiscard]] const std::vector<Cry> &cries() const { return cries_; }
	// The sounds with a pan the last step asked for: hits and moves' (play-audio.md, Pans).
	[[nodiscard]] const std::vector<PannedSound> &panned() const { return panned_; }
	// The sequences the last step's Stop beats ended.
	[[nodiscard]] const std::vector<std::uint16_t> &stopped() const { return stopped_; }
	[[nodiscard]] const std::optional<PocketScreen> &pockets() const { return pockets_; }
	[[nodiscard]] const std::optional<BattleScreen> &screen() const { return screen_; }
	[[nodiscard]] const std::optional<DoubleScreen> &doubleScreen() const { return doubleScreen_; }
	// The picture the last scene drew.
	[[nodiscard]] const render::Picture &drawn() const { return drawn_; }
	// The sprites of the battle on the screen, by side.
	[[nodiscard]] const std::array<assets::PokemonSprite, 2> &sprites() const { return art_.sprites; }

private:
	BattlePlay(const fs::Tree &tree, sim::battle::Data data, BattleText text, assets::HpBoxArt boxes,
			   assets::PlatformTables tables, const BallColors &ballColors, PocketArt pocketArt, MoveSounds moveSounds)
		: tree_(&tree), data_(std::move(data)), text_(std::move(text)), boxes_(std::move(boxes)), tables_(tables),
		  ballColors_(ballColors), pocketArt_(std::move(pocketArt)), moveSounds_(std::move(moveSounds)) {}
	// The pocket screen's frame: Confirm on an item is the choice, which Game may refuse (sim::wild::usable).
	// Medicine asks for a member first (BattleScreen::itemUse).
	[[nodiscard]] std::optional<sim::wild::Choice> stepPockets(const Game &game, const input::Actions &pressed);
	// The same for the asked battler of a double battle.
	[[nodiscard]] std::optional<std::array<sim::battle::Choice, 2>> stepDoublePockets(const Game &game, const input::Actions &pressed);
	// The pocket screen's frame, with its sounds; `menu` is what it leaves: None with an item, Commands closed.
	[[nodiscard]] std::optional<std::uint16_t> stepPocketMenu(const Game &game, const input::Actions &pressed, BattleMenu &menu);
	// Who the item can be for, when a member is asked for.
	[[nodiscard]] std::optional<ItemUse> itemUseOf(const Game &game, std::uint16_t item, const std::vector<sim::battle::Battler> &party) const;
	// The front pictures of the trainers the battle opens against, 0 for none.
	[[nodiscard]] rom::Result<void> loadTrainers(const std::array<std::uint16_t, 2> &trainers);
	// The way in's frame; whether it still has the screen.
	[[nodiscard]] bool stepWayIn(const Game &game);
	void endWayIn();
	// Starts the opening on `opened`, with its art.
	[[nodiscard]] rom::Result<void> open(const Game &game, BattleScreen &opened);
	[[nodiscard]] rom::Result<void> open(const Game &game, DoubleScreen &opened, bool shows);
	// The trainer's line before the next turn's menu, once both sides are out.
	void sayDue(const Game &game);
	// The frame of a Learn beat at the front of `beats`: opens the question the game waits with, steps it and gives the
	// game its answer; a beat nobody asks about goes. Returns whether a question had the frame.
	[[nodiscard]] rom::Result<bool> stepLearning(Game &game, std::deque<Beat> &beats, std::optional<MoveQuestion> &learn,
												 const input::Actions &pressed);
	// The switch to `member` on the open screen, and the ball a Pokémon of the player's is in.
	void playSwitchTo(const Game &game, std::uint8_t member);
	// The player's side's ball that a picture may show next is `ball`.
	rom::Result<void> loadBall(std::uint16_t ball);
	[[nodiscard]] static std::uint16_t ballOf(const sim::wild::State &wild, const sim::battle::Battler &battler);
	// The player's battlers' moves on the open screen as the game has them now.
	void showMoves(const Game &game);
	// step for a double battle: opens its screen and art, steps it, and plays both choices through Game::chooseDouble.
	[[nodiscard]] rom::Result<void> stepDouble(Game &game, const input::Actions &pressed, const input::Pointer &pointer, const input::Actions &held);

	const fs::Tree *tree_;
	sim::battle::Data data_;
	BattleText text_;
	assets::HpBoxArt boxes_;
	assets::PlatformTables tables_;
	BallColors ballColors_;
	PocketArt pocketArt_;
	std::optional<PocketScreen> pockets_;
	sim::bag::Bag bag_;  // the bag the pocket screen draws, as the last step saw it
	PocketMemory pocketMemory_;
	std::map<std::optional<std::uint16_t>, std::optional<ItemIcon>> itemIcons_;
	std::vector<std::uint16_t> playerName_;
	std::vector<std::uint16_t> sounds_;
	std::vector<Cry> cries_;
	std::vector<PannedSound> panned_;
	std::vector<std::uint16_t> stopped_;
	MoveSounds moveSounds_;
	Pacing pacing_;
	DrainClock drain_{.mode = HpDrain::Fast};
	std::optional<BattleScreen> screen_;
	BattleArt art_;
	OpeningArt opening_;             // the balls and the trainers, of the open battle
	std::uint16_t openingBall_ = 0;  // which ball its player's is
	struct WayIn {
		std::uint8_t way = 0;
		std::uint32_t elapsed = 0;
		std::vector<std::uint16_t> name;  // the foe's trainer's
		bool girl = false;                // the player
	};
	bool resuming_ = false;  // resume() was asked, and no screen has opened since
	std::optional<BattleCursors> cursors_;  // with it
	bool waysIn_ = false, entered_ = false;  // entered_: the battle on now has had its way in
	std::optional<WayIn> way_;
	std::optional<WayInDrawing> wayDrawing_, wayLeaving_, wayGone_;  // the last two as leaving_ and gone_
	std::array<formats::Image, 2> trainerPictures_;  // the foes' trainers, empty without one
	std::optional<DoubleScreen> doubleScreen_;
	DoubleArt doubleArt_;
	std::array<assets::SpriteChoice, 4> doubleSprites_{};  // what each sprite shows
	std::array<assets::SpriteChoice, 2> sprites_{};  // what art_'s sprites show
	render::Picture drawn_;
	std::shared_ptr<const render::Texture> texture_;
	// Textures replaced in this picture and the one before: the device may still read them.
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
	std::array<render::Vertex, 4> vertices_{};
	std::array<std::uint32_t, 6> indices_{0, 1, 2, 0, 2, 3};
	std::array<render::Batch, 1> batches_{};
};

}  // namespace pt::apps
