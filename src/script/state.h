#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "formats/ball_capsules.h"
#include "formats/mail.h"
#include "formats/save_journal.h"
#include "formats/save_parts.h"
#include "script/watch.h"
#include "frontier/state.h"
#include "script/state_requests.h"
#include "script/tower.h"

// What the game's running scripts read and change (docs/design/script-runner.md): one context per running script, the
// variables and the flags. Sizes are the bounds the game's own lookups check (docs/re/game-scripts.md).
namespace pt::script {

inline constexpr std::uint16_t kNoGardenPick = 0xFFFF;
inline constexpr std::uint16_t kChatotSpecies = 441;
inline constexpr std::size_t kChatterBytes = 1000;
// The scratch cards 738's screen plays, one after another (script-commands/700-799.md, Command 738).
inline constexpr std::size_t kCards = 3;

// The TV's items in a quarter hour, and the slot before any (script-commands/500-599.md, Command 565).
inline constexpr std::size_t kTvItems = 4;
inline constexpr std::uint16_t kNoTvSlot = 0xFFFF;
// The main MT's draws play hands one step's scripts (Input::mainDraws).
inline constexpr std::size_t kMainDraws = 4;
// The field poison's step count's top: sim::poison::kStride less 1 (field-movement.md, Poison).
inline constexpr std::uint16_t kPoisonStepsTop = 3;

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
	// Chatot's recorded cry, save section 22's kChatterBytes (sound.md, Chatot's recorded cry), empty for none; and the
	// rate factor 76 drew for it last.
	std::vector<std::uint8_t> chatter;
	std::uint16_t chatterRate = 0;
	bool microphoneOn = false;  // from 90 to 91
	// Asked by 824: person 0xF is lifted to a height set by their tile x; the field makes it and clears this.
	bool lift = false;
	// Asked by 817: the people with ids `kRaisedIds` go up to `kRaisedTiles`; the field makes it and clears this.
	bool raise = false;
	// Asked by 813, 814, 818 and 825, in order; the field makes them and clears this.
	std::vector<GroundShow> groundShows;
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
	// The person 618 makes blink, while its script waits: each phase's end asks `peopleShown` for the next.
	std::optional<Blink> blink;
	// Asked by 693; the field keeps it as its escape point and clears this.
	std::optional<EscapePoint> escapePoint;
	// Asked by 540, in order: the roaming Pokémon (0 to kRoamers - 1) to start, for whoever keeps the save to make
	// and place, and clear this.
	std::vector<std::uint8_t> roamersStarted;
	// Asked by 387, in order: the berry (1 to kBerries) to plant in the tree the script runs for, for whoever keeps
	// the save to plant and clear this.
	std::vector<std::uint8_t> berriesPlanted;
	// Asked by 386: the mulch (1 to kMulches, or 0 for none) to lay in the tree the script runs for; and by 389: that
	// tree's berries are picked and its record cleared. Whoever keeps the save makes the changes, the pick first, then
	// the mulch, then `berriesPlanted`, and clears these.
	std::optional<std::uint8_t> mulchLaid;
	bool berriesPicked = false;
	// The watering can, from 388 0 to 388 1. The field moves it on (sim/berries_watering.h) and the script waits.
	std::optional<Watering> watering;
	// Made by 649, for whoever keeps the save to put in the Poffin case's first free slots, in order, and clear.
	std::vector<Poffin> poffinsMade;
	// Given by 304: the word for record 0 of save section 14, for whoever keeps the save to write and clear.
	std::optional<std::uint16_t> giftWord;
	// Opened by the screen commands (game-scripts.md, Screens); whoever runs the screen clears this when it is left,
	// and the script goes on. Play runs none of them yet (O153).
	std::optional<Screen> screen;
	// Frames since `screen` opened, counted while it is open, for whoever draws it.
	std::uint16_t screenFrames = 0;
	// The variable 782's phrase screen and 580's screen answer in, 0 for none (script-commands/700-799.md, Command 782;
	// 500-599.md, Command 580).
	std::uint16_t screenVariable = 0;
	// The variables 580's screen writes its two words to (phraseWordsChosen), or 579's its one (the first).
	std::array<std::uint16_t, 2> screenWords{};
	// Set by 574 mode 4: whoever keeps the save gives the first waiting Mystery Gift, marks its slot received and
	// clears this. Play gives none yet (O154).
	bool mysteryGiftGiven = false;
	// 539's mark (save section 0x19 + 0x14E; script-commands/500-599.md, Command 539): play gives the save's and
	// writes it back.
	bool swarmsStarted = false;
	// Today's number (save section 0x19 + 0 and + 4), which picks the day's swarm: none until a day passes in play, as
	// the save's own stands till then (sim::daily; 200-299.md, Command 227).
	std::optional<std::uint32_t> dayNumber{};
	// The Pokémon Mansion garden's picks of its species, today's then the previous (save section 0x19 + 0xC;
	// script-commands/400-499.md, Commands 492 and 493): 492 moves them on and 493 reads today's; 0xFFFF for none, as a
	// new game has.
	std::array<std::uint16_t, 2> gardenPicks{kNoGardenPick, kNoGardenPick};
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
	// The Pokétch, save section 5 (script-commands/300-399.md, Commands 305-308; docs/design/poketch.md).
	script::watch::Watch watch;
	// The cut-in 197 started, for whoever draws it, until it is over.
	std::optional<CutIn> cutIn;
	// 198's spin, for the field, until its last turn.
	std::optional<OutfitSpin> outfitSpin;
	// The player wears the contest outfit (look 0xBA, the girl's 0xBB), from `kOutfitLookFrame` of 198's spin, for the
	// field. What takes it off is not read (O231).
	bool contestOutfit = false;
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
	// Asked by 107 (script-commands/100-199.md, Command 107), in sixteenths of a tile: the field shifts the player's
	// drawing by this, moves the camera by as much more, and clears this.
	std::optional<std::array<std::uint16_t, 3>> playerShift;
	// The break 670 started, for whoever draws it, until it is over.
	std::optional<Break> breakEffect;
	// The shake 617 started, for whoever draws the person, until it is over.
	std::optional<PersonShake> personShake;
	// 109's changes, in order, for the field to apply.
	std::vector<MovementSet> movementSets;
	// Changes to the bag (123, 124), in order, until whoever keeps the bag applies them; the bag's answers see them.
	std::vector<ItemChange> items;
	// Changes to the seal case (148), in order, until play applies them; 148's later answers see them.
	std::vector<SealChange> seals;
	// Species 794 and 520 marked seen (1 to kLastSpecies), in order, for play to set their Pokédex bits at the step's end.
	std::vector<std::uint16_t> seenSpecies;
	// The bytes 131 put in save section 12's store, in order, for play to write each in the first byte at 0 at the
	// step's end; 131's and 133's later answers see them. At most kStoreSlots.
	std::vector<std::uint8_t> storeAdds;
	// The entries 135 and 143 put in section 12's other lists, in order, for play to write at the step's end as it
	// writes `storeAdds`; their later answers see them. At most kStoreListSlots of each list.
	std::vector<ListAdd> listAdds;
	// The picture 520 or 652 shows, until 521 closes it.
	std::optional<SpeciesPicture> picture;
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
	// Each Letters buffer's codes, without their end: the game copies the name into the word as the command runs, so
	// a member taken away later keeps its name there (script-commands/400-499.md, Command 431).
	std::array<std::vector<std::uint16_t>, bufferCount> bufferLetters{};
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
	// The Battle Frontier scene 708 started, until it is over (frontier-scripts.md, The engine).
	std::optional<frontier::State> frontier;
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
	// The TV's quarter hour (script-commands/500-599.md, Command 565): which slot (Input::TvNow::slot) the items and
	// the watched mark belong to; 565 clears them when the slot is another.
	std::uint16_t tvSlot = kNoTvSlot;
	std::array<std::uint8_t, kTvItems> tvShown{};
	bool tvWatched = false;
	// The main MT's draws the scripts took in this step, from Input::mainDraws; whoever keeps the MT advances it by
	// these and clears this.
	std::uint8_t mainDraws = 0;
	// Asked by 503 (script-commands/500-599.md, Command 503): whoever holds the party clears the whole status of each
	// member whose bit is set, by party slot, and clears this.
	std::uint8_t cures = 0;
	// Poison in the field's step count, 0 to kPoisonStepsTop (field-movement.md, Poison); the save's field block.
	std::uint16_t poisonSteps = 0;
	// Asked by 808: whoever holds the party sets each Giratina's form so, and clears this (O130).
	std::optional<GiratinaForms> giratinaForms;
	// Asked by 611 (script-commands/600-699.md, Command 611): whoever holds the party sets every Deoxys's form to this
	// and its stats to the form's, and clears this.
	std::optional<std::uint8_t> deoxysForm;
	// Asked by 797 (script-commands/700-799.md, Command 797): whoever keeps the party sets the forms of Rotom, Giratina
	// and Shaymin to 0, and when this is true first clears each held Griseous Orb (item 112), which 797 put in the bag.
	// Play does both in the next frame (Game::orbReturned).
	std::optional<bool> orbsBack;
	// Asked by 432, 420 and 424: whoever keeps the party and the Day Care does it, then clears this.
	std::optional<DayCareAsk> dayCareAsk;
	// 406's member, which its summary screen shows first and 407 gives back: the member on screen when it closed. No
	// one draws the screen yet, so it closes at once on the member it opened on (O215).
	std::optional<std::uint8_t> summaryShown;
	// Changes to the player's look gathered by 203 (bits of the game's request word), until 204 hands them over.
	std::uint16_t playerChanges = 0;
	// Whether the player wears the look of handing over the Pokémon: 204 sets it by bit 8 of its changes, and clears it
	// by bit 0 (script-commands/200-299.md, Commands 203 and 204).
	bool handingOver = false;
	// The healing machine at work, from 571 until its script goes on.
	std::optional<HealMachine> healMachine;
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
	// The sequence 87 plays, while it is the current music, which 81 stops and 84 and 85 fade in place of the field's:
	// until 81, 80, 82 or another zone (play-audio.md, Command 87).
	std::optional<std::uint16_t> musicOver;
	// The music 703 holds in place of the zone's (the game keeps it in the location block's + 0x64; script-commands/
	// 700-799.md, Command 703), 0 for none, until the next zone entry. Not put in the save: the zone's field start
	// runs 703 again after a Continue.
	std::uint16_t heldMusic = 0;
	// 201's slope bit (bit 0x8 of the player's avatar word; script-commands/200-299.md, Command 201): on the Cycling
	// Road the bike rolls down the slope and cannot be got off. Not saved; a warp or a load clears it.
	bool slopeRide = false;
	// Counted up by 82, wrapping: a change starts the field music again from its beginning, for whoever plays music.
	std::uint8_t musicStarts = 0;
	// Set by 84 and 85, for whoever plays the music.
	VolumeFade musicVolume;
	// Set by 819 (script-commands/800-899.md, Command 819): sound player 1's volume byte, for whoever plays the field's
	// music, which it scales on top of `musicVolume` (guess: player 1 is the field's music).
	std::uint8_t fieldVolume = fullVolume;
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
	// 345 and 346); play loads and saves them.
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
	// The Battle Tower's work block, from 475 to 476 (script-commands/400-499.md, Commands 474-478).
	std::optional<TowerWork> tower;
	// Save section 23 + 0x8E0, the Frontier's challenge record, as the save holds it; the Tower's 475 and the
	// Factory's 103 10, 21 and 22 write it and play keeps it.
	std::array<std::uint8_t, kChallengeBytes> frontierChallenge{};
	// The Tower points record (section 23 + 0x954) once a command (477, 479, the Frontier's 132) or a new day changed
	// it, over the save's; its battle points (+ 0) are kept as pointsNow instead.
	std::optional<std::array<std::uint8_t, kTowerPointsBytes>> towerPoints;
	// The journal's newest page (saves.md, The journal), written only while flag `kJournalFlag` is set: 461 and play add
	// to it; and the wild battles won since the last map load, which its line of a beaten Pokémon counts.
	formats::JournalPage journal{};
	std::uint8_t mapWins = 0;
	// What the open mart's visit bought and sold so far (script::journal::traded), for the journal's line.
	std::uint8_t martBought = 0, martSold = 0;
	// The honey trees (script-commands/200-299.md, Commands 295-298): play gives the save's, takes the clock's minutes off
	// them and writes them back.
	formats::Honey honey{};
	// The tree 298 made stand still, until 297 takes its Pokémon; the save does not hold it.
	std::optional<std::uint8_t> stillTree{};
	// Save section 27's group 1, which 568 reads, and group 2, which 566 writes.
	std::array<Record, kGroupEntries> group1{}, group2{};
	// Section 27's bytes that 568 gives for kinds 2, 7, 11, 13, 14 and 19, in that order (`kGroup1Kinds`); what
	// writes them is not known but for kind 13's, which 636 sets (O60).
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
	// The money 419 took (script-commands/400-499.md, Command 419), for whoever holds the money to take, never past
	// what it holds, and clear; 113 and 427 count it as gone.
	std::uint32_t moneyTaken = 0;
	// Whether 176's game clear is the first (flag 0x964 clear before it), for whoever writes the Hall of Fame entry,
	// which clears the Hall of Fame first then (script-commands/100-199.md, Command 176).
	bool firstClear = false;
	// 60 asked for the field menu to open when the script ends (script-commands/000-099.md, Command 60), for whoever
	// opens it to clear.
	bool menuAfter = false;
	// The coins (block 0 + 0x88), which 681 reads and 680 takes from; none where no save gives them, and those then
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
	// The gains 442 asked, in order; whoever keeps the party adds each with its bonuses and clears these.
	std::vector<FriendshipGain> friendshipGains;
	// The moves 457 forgot and 745 taught, in order; whoever keeps the party makes each change and clears these. 456,
	// 458, 741 and 742 read them over the party's.
	std::vector<MoveChange> moveChanges;
	// 748's window of a tutor move's costs, at its tile, until 749 closes it (script-commands/700-799.md, Commands
	// 742, 748 and 749).
	struct TutorCosts {
		std::uint8_t x = 0, y = 0;
		std::uint16_t move = 0;
		std::array<std::uint8_t, 4> costs{};
		bool operator==(const TutorCosts &) const = default;
	};
	std::optional<TutorCosts> tutorCosts;
	// The contest 250 set up, until 251 closes it (script-commands/200-299.md, The Contest Hall): its rank, category,
	// mode and the party slot entered, the computer entrants' rows of the entrants' table (Input::contestEntrants) for
	// records 1-3, and the field generator as 250 found it, which 251 puts back.
	struct Contest {
		std::uint8_t rank = 0, category = 0, mode = 0, slot = 0;
		std::array<std::uint16_t, 3> entrants{};
		std::uint32_t seedBefore = 0;
		std::uint16_t flashFrames = 0;  // 273's flashes' frames left, counted down each frame; 274 waits for 0
		bool flashBit = false;          // which of the rank's two lists they follow
		// 250's first two draws (the field generator's high halves), from which the game takes the theme and the
		// third judge (docs/re/contest.md, C11).
		std::uint16_t stageDraw = 0, judgeDraw = 0;
		// Each record's place, 0 for first, once the stage (257) has run.
		std::optional<std::array<std::uint8_t, 4>> places;
		bool operator==(const Contest &) const = default;
	};
	std::optional<Contest> contest;
	// Save section 34's u32 at + 4, bit n the trendy word n learned, which 637 sets and 639 reads; none where no save
	// gives it, and those then fail (script-commands/600-699.md, Commands 637 and 639). Whoever keeps the save writes
	// it back.
	std::optional<std::uint32_t> trendyWords;
	// Block 1's byte + 0x121C6, bit n the wallpaper n a phrase of 585 unlocked; none where no save gives it, and 585
	// then fails (script-commands/500-599.md, Command 585). Whoever keeps the save writes it back.
	std::optional<std::uint8_t> phraseWallpapers;
	// Set by 684 (script-commands/600-699.md, Command 684): whoever keeps the save writes 1 to section 0 + 0x48.
	bool giftPhrase = false;
	// Save section 17's group records (541), play's from the save; none where play gives none, and 541 then fails.
	std::optional<GroupRecords> groups;
	// Save section 30, Geonet's (517), play's from the save; written back.
	std::optional<GeonetRecord> geonet;
	// 634's trip while its screen is open, for play to run (apps::stepLighthouseView).
	std::optional<LighthouseView> lighthouseView;
	// 763's scene while its screen is open, for play to run (sim::stepLegend).
	std::optional<LegendRun> legend;
	// 165's interview while its screen is open, and its saved phrases, play's from the save; written back.
	std::optional<InterviewRun> interview;
	std::optional<InterviewPhrases> interviewPhrases;
	// The PC's mailbox (435, 436; docs/design/mail.md), play's from the save, and the letters its GIVE put in the
	// party's hands since; written back. None where play gives none, and 436 then fails.
	std::optional<formats::Mailbox> mailbox;
	std::vector<formats::HeldMail> letters;
	// The party's Ball Capsules (169; docs/design/ball-capsules.md), play's from the save; written back.
	std::vector<formats::HeldCapsule> heldCapsules;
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
	// Play's, set as the first script starts and cleared when none runs.
	std::optional<ScriptStart> startedAt;
	Refused refused;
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
	std::optional<ContestPick> contestPick;  // from 404 until 405
	// From 477's case 30, or mode 4 of 716, 722 or 729, until whoever runs the party screen calls teamPicked, which sets the picks that 31, 720, 724 or 731 reads: the
	// party slots in the order picked, or none when the screen was left.
	std::optional<TeamPickAsk> teamPickScreen;
	std::optional<std::vector<std::uint8_t>> teamPick;
	// 187's naming screen, for a party member, or 625's, for the stone's word.
	std::optional<Naming> naming;
	// The stone's word (save section 10 + 0x734) that 625 writes and 626 buffers; none where no save is given.
	std::optional<StoneWord> stoneWord;
	// From 553 until kTradeFrames after it (tradeMade, then tradeFrame).
	std::optional<TradeDemo> tradeDemo;
	// Asked by 714: the Eterna Gym's turn to this count (1 to kGymTurns), for the field to show and clear
	// (script-commands/700-799.md, Commands 713 and 714).
	std::optional<std::uint8_t> gymTurn;
	// The lift of a Hearthome zone is up: save section 10's map block, with kind 2, data byte 0
	// (script-commands/300-399.md, Command 369). 369 puts it down; 370 sets it by the player's height, and its ride is
	// not made yet (O110).
	bool liftUp = false;
	// The map block has kind 2 (369), which turns on the dark rooms' sight (map-blocks.md, Kind 2).
	bool hearthomeBlock = false;
	// The map block has kind 4 (372), which lets the player push the Veilstone Gym's bags (map-blocks.md, Kind 4).
	bool veilstoneBlock = false;
	// Data word 0 of save section 10's map block when 371 gave it kind 3: 24 bits from a table of the ROM
	// (script-commands/300-399.md, Command 371). The Canalave Gym's lifts read them (map-blocks.md).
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
	// The battle points box (script-commands/600-699.md, Commands 660, 661 and 662), kept as the money box is, from 660
	// until 661. Nothing draws it yet (O117).
	std::optional<MoneyBox> pointsBox;
	// The battle points after this step's 664 and 665, for whoever keeps them to take; none where neither ran.
	std::optional<std::uint16_t> pointsNow;
	// The scratch cards' prizes (script-commands/700-799.md, Commands 738, 739 and 740), from 738 until 739: each
	// card's item and count, 0 where it did not win, for whoever runs 738's screen to write.
	struct CardPrizes {
		std::array<std::uint16_t, kCards> items{}, counts{};
		bool operator==(const CardPrizes &) const = default;
	};
	std::optional<CardPrizes> cardPrizes;
	// The lift of Iron Island or the Pokémon League (script-commands/600-699.md, Commands 603 and 604): save section
	// 10's map block with kind 7, its row of the game's lift table (kLiftRows) and the floor it stands at, 0 below and
	// 1 above; none while the block holds another kind. The field rides it (sim::FieldState::lift; field-movement.md,
	// Lifts).
	// `movable` is the block's u32 at + 8, which 603 writes and 605 reads: the lift can ride from where it was set up
	// (not the League's one-way lift at floor 1).
	struct Lift {
		std::uint8_t row = 0, floor = 0;
		bool movable = true;
		bool operator==(const Lift &) const = default;
	};
	std::optional<Lift> rideLift;
	// A trainer who saw the player: the field fills one or two before it starts the sight script (sim::kSightScript), and
	// 182-185 read them (script-commands/100-199.md, Commands 182-185). Both are dropped when no script runs.
	struct Sighting {
		std::uint8_t distance = 0;  // tiles from the trainer to the player, as the field gives it
		std::uint8_t direction = 0;  // the trainer's facing toward the player (the field's facing numbers)
		std::uint16_t script = 0;  // the trainer's own script
		std::uint16_t trainer = 0;
		SightKind kind = SightKind::One;  // slot 0's is the one 184 reads
		std::uint16_t person = 0;  // the trainer's index in the zone's people events, by which the field moves it
		bool walking = false;  // set by 182; the field clears it when the trainer's walk to the player ends
		bool operator==(const Sighting &) const = default;
	};
	std::array<std::optional<Sighting>, kSightSlots> sightings;
	// The prop animation 572 started, until it ends.
	std::optional<PropAnimation> propAnimation;
	std::optional<PropRounds> propRounds;
	// 602's balls, until they are gone (drawn only where the zone has the machine).
	std::optional<LeagueProp> leagueProp;
	// 200's ask (script-commands/200-299.md, Command 200): true to get on the bike, false to get off, for the field.
	std::optional<bool> bikeAsked;
	// The message is the field's, not a script's: the registered item's (field-movement.md, The bicycle). It
	// holds the player until it is closed by A, B or a direction.
	bool fieldNote = false;
	// Asked by 332: the respawn id a loss wakes the player at (0: none asked), for whoever holds it to take and clear
	// (script-commands/300-399.md, Command 332).
	std::uint16_t respawnGiven = 0;
	// The weather effect 717 asked to draw in place of the zone's; the zone's weather word does not change
	// (weather.md draws it; a new zone clears it: script-commands/700-799.md, Command 717).
	std::optional<std::uint8_t> drawnWeather;
	// The Pastoria Gym's water level, 0-2: save section 10's map block with kind 1, data byte 0
	// (script-commands/300-399.md, Commands 367 and 372); none while the block holds another kind. 367 sets it to
	// kStartingWaterLevel.
	std::optional<std::uint8_t> waterLevel;
	// 368's press, until its script goes on: the water on its way to waterLevel.
	std::optional<WaterMove> waterMove;
	// The Great Marsh tram's stop, 0-2: save section 10's map block with kind 6, its u16 at + 4
	// (script-commands/500-599.md, Commands 526 and 528); none while the block holds another kind.
	std::optional<std::uint8_t> tramStop;
	// 527's ride to that stop, until it is over (stepTram).
	std::optional<TramRide> tramRide;
	// 573's trip, until it is over (stepSail).
	std::optional<Sail> sail;
	// The walkways of zones 154-156: save section 10's map block with kind 5, its u32 at + 4 (the rotation) and + 8
	// (the room) (script-commands/300-399.md, Commands 373 and 374); none while the block holds another kind.
	std::optional<Walkways> walkways;
	// The Great Marsh's balls, steps and record. Nothing walks the Marsh, counts its steps or catches yet (O123).
	Marsh marsh;

	bool operator==(const ScriptState &) const = default;
};

// Drops every running script, as after an error (play.md, After an error): what they showed, held or asked for and had
// not been given is gone, so the player sees the field and walks on. What they already did stays.
void dropScripts(ScriptState &s);

// Answers 150: the party took the gift (`added`) or was full.
Result<void> giftTaken(ScriptState &s, bool added);

// Closes the starter screen 180 opened with the starter at `cursor` (0-2) picked.
Result<void> chooseStarter(ScriptState &s, std::uint8_t cursor);

// Closes 477's team pick with `slots` (ask.size distinct party slots, in the order picked), or none when it was left.
Result<void> teamPicked(ScriptState &s, std::optional<std::vector<std::uint8_t>> slots);

// Closes the party screen 677 opened with member `slot` picked, or none (403 then gives kNoPartyPick). With `summary`,
// for 404's pick only and with a slot, the member was picked to see its summary (405's second variable 1).
Result<void> choosePartyMember(ScriptState &s, std::optional<std::uint8_t> slot, bool summary = false);

// Closes 580's screen (script-commands/500-599.md, Command 580): with two words chosen, `screenVariable` gets 1 and
// `screenWords`' variables the words; with none (B, or the words as they were) it is left as 580 set it.
Result<void> phraseWordsChosen(ScriptState &s, std::optional<std::array<std::uint16_t, 2>> words);
// Closes 579's screen (script-commands/500-599.md, Command 579) as phraseWordsChosen closes 580's, with one word.
Result<void> phraseWordChosen(ScriptState &s, std::optional<std::uint16_t> word);

// Closes 187's or 625's naming screen: `written` when a new nickname went into the member, or a word into
// `stoneWord`, else it was kept.
Result<void> nameChosen(ScriptState &s, bool written);

// Closes 541's name entry (script-commands/500-599.md, Command 541): a name that a record's group name already is gives
// 2; another becomes record 0's group name and gives 0; none, or an empty one, leaves `screenVariable`'s 1.
Result<void> groupNamed(ScriptState &s, std::optional<GroupText> name);

// Closes 517's Geonet (script-commands/500-599.md, Command 517): with a place registered, it becomes the player's and
// is marked kGeonetRegistered. Refused with no Geonet open, a country 0 or past the marks, or a region past 4 x
// kGeonetCountryMarks.
Result<void> geonetClosed(ScriptState &s, std::optional<std::pair<std::uint8_t, std::uint8_t>> registered);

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

// Save section 10's map block, emptied: no kind holds it (docs/re/map-blocks.md).
void emptyMapBlock(ScriptState &s);

std::vector<std::uint8_t> save(const ScriptState &s);
Result<ScriptState> load(std::span<const std::uint8_t> bytes);

}  // namespace pt::script
