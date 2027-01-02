#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "rom/rom.h"
#include "sim/battle/constants.h"
#include "sim/rng.h"

// The battle state: battlers, the turn's inputs and outputs, and saving them (docs/design/battle-engine.md).
namespace pt::sim::battle {

using rom::Error;
using rom::Result;

enum Stage : std::uint8_t { Hp = 0, Attack, Defence, Speed, SpAttack, SpDefence, Accuracy, Evasion };

// The fields of a battler the turn reads and writes, as the game keeps them (battle.md, "Battlers").
struct Battler {
	std::uint16_t species = 0;
	std::array<std::uint8_t, 2> types{};
	std::uint8_t level = 1;
	std::uint16_t attack = 0, defence = 0, speed = 0, spAttack = 0, spDefence = 0;
	std::uint16_t hp = 0, maxHp = 0;
	std::array<std::uint16_t, 4> moves{};  // move ids, 0 for none
	std::array<std::uint8_t, 4> pp{};
	std::array<std::uint8_t, 4> ppUps{};  // each move's PP Ups, up to kPpUpsMost (saves.md, Party entry: B + 0x0C)
	std::array<std::uint8_t, 8> stages{6, 6, 6, 6, 6, 6, 6, 6};  // indexed by Stage, 6 neutral
	std::uint32_t personality = 0;  // battler +0x68
	std::uint32_t ivs = 0;          // battler +0x14: HP, attack, defence, speed, special attack, special defence, 5 bits each
	std::uint16_t item = 0;         // held; a turn with one is refused
	std::uint8_t ability = 0;       // battler +0x27
	bool kindled = false;           // Flash Fire has taken a Fire move (battle.md, Flash Fire). Not kept after a switch
	std::uint32_t status = 0;       // battler +0x6C: the status bits (constants.h); others are refused
	std::uint32_t condition = 0;    // battler +0x70: the confusion counter and `kCurled`; other bits are refused. Not kept after
	                                // the battle or a switch
	std::uint32_t moveEffects = 0;  // battler +0x80: Imprison's marks and Magnet Rise's bit; other bits are refused. Not
	                                // kept after a switch
	std::uint32_t counters = 0;     // battler +0x8C: Magnet Rise's turns; other bits are refused. Not kept after a switch
	std::uint16_t called = 0;       // the move another move called that holds it (battle-moves.md, Metronome). Not kept after a switch
	std::uint32_t experience = 0;   // the party entry's total (battle.md, Experience); 0 for a foe
	std::array<std::uint8_t, 6> effort{};  // effort values, in the IVs' stat order
	std::uint32_t trainerId = 0;  // the original trainer's (saves.md, Party entry); 0 for a foe
	// The party entry's name in the game's character codes, 0xFFFF after the last (saves.md); all 0 for none, where
	// the species' name stands.
	std::array<std::uint16_t, 11> nickname{};
	// The party entry's friendship (saves.md, Party entry: block A +0x0C); the species' base value for one built here.
	// A level-up in battle raises it (battle.md, Friendship).
	std::uint8_t friendship = 0;
	// An egg (saves.md, Party entry: bit 30 of the IV word), as 151 gives one (script-commands/100-199.md,
	// Command 151); its friendship counts the egg's cycles. An egg never fights.
	bool egg = false;
	std::uint8_t form = 0;  // its form (saves.md, Party entry: B + 0x18 bits 3-7); 0 for most species
	// The ball it came in (saves.md, Party entry: D + 0x1B), an item id; 0 for a trainer's.
	std::uint8_t ball = 0;
	// Where its egg was had (saves.md, Party entry: D + 0x16, or B + 0x1C where that is "far away"); 0 for none.
	// A friendship rise at this place gains 1 (battle.md, Friendship).
	std::uint16_t eggPlace = 0;
	bool operator==(const Battler &) const = default;
};

// What it loses as it leaves the field, falls or comes in, its stages and its status aside.
inline void forgetEffects(Battler &b) {
	b.condition = 0;
	b.moveEffects = 0;
	b.counters = 0;
	b.called = 0;
	b.kindled = false;
}

inline constexpr std::uint8_t kPpUpsMost = 3;
// The most PP of a move: its base, and a fifth of it for each PP Up (items.md, PP Up and PP Max).
[[nodiscard]] constexpr std::uint8_t mostPp(std::uint8_t base, std::uint8_t ups) {
	constexpr unsigned kFifths = 5;
	return static_cast<std::uint8_t>(base + unsigned{base} * ups / kFifths);
}
// A slot with a new move: `pp` of it and no PP Ups. A slot emptied, the moves after it going up one.
inline void setMove(Battler &b, std::size_t slot, std::uint16_t move, std::uint8_t pp) {
	b.moves[slot] = move;
	b.pp[slot] = pp;
	b.ppUps[slot] = 0;
}
inline void dropMove(Battler &b, std::size_t slot) {
	const auto from = static_cast<std::ptrdiff_t>(slot);
	std::shift_left(b.moves.begin() + from, b.moves.end(), 1);
	std::shift_left(b.pp.begin() + from, b.pp.end(), 1);
	std::shift_left(b.ppUps.begin() + from, b.ppUps.end(), 1);
	setMove(b, b.moves.size() - 1, 0, 0);
}

// Whether a party member can be sent in: not fainted and not an egg.
[[nodiscard]] inline bool able(const Battler &b) { return b.hp > 0 && !b.egg; }
// The stages the battler's eight are raised above neutral in all; lowered ones count 0 (battle-moves.md,
// Punishment).
[[nodiscard]] inline std::uint32_t raisedStages(const Battler &b) {
	std::uint32_t raised = 0;
	for (std::uint8_t stage : b.stages) {
		raised += stage > kNeutralStage ? stage - kNeutralStage : 0;
	}
	return raised;
}

enum class Kind : std::uint8_t { Wild = 0, Trainer = 1 };

inline constexpr std::uint8_t kNoBattler = 4;  // in a field that names a battler: none
inline constexpr std::uint8_t kFormMost = 31;  // a form is 5 bits (saves.md, Party entry)
inline constexpr std::uint8_t kDoubleCount = 4;  // the battlers of a double battle
inline constexpr std::size_t kPartyPlaces = 6;    // the places of a party
inline constexpr std::uint8_t kSides = 2;  // the player's side (even battlers) and the foes' (odd)
// The Great Marsh's catch and flee bytes: their start and their most (battle.md, The Great Marsh's battle).
inline constexpr std::uint8_t kMarshStart = 6, kMarshMost = 12;
// The Great Marsh's menu, in place of a move (battle.md, The Great Marsh's battle).
enum class MarshAction : std::uint8_t { Ball, Bait, Mud, Run };

// A battle of 2 or 4 battlers (docs/design/battle-engine.md, One engine). Even battlers are the player's, odd ones the
// foe's; the battler opposite b is b ^ 1. A single battle uses battlers 0 and 1 only.
// What Toxic Spikes did as a battler came in (battle-moves-3.md, Toxic Spikes).
enum class SpikesMet : std::uint8_t { None, Poisoned, BadlyPoisoned, TakenUp, KeptOff };

// What a battler met and showed as it last came in, for the screen (docs/design/battle-view.md, What is said as one comes in).
struct Arrival {
	std::uint16_t species = 0;             // who; 0 for nobody since the last turn began
	std::uint16_t rocks = 0;               // HP lost to Stealth Rock
	std::uint16_t pricked = 0;             // HP lost to Spikes, before the rocks
	SpikesMet spikes = SpikesMet::None;    // Toxic Spikes
	std::uint8_t traced = 0;               // the ability Trace took, 0 for none
	std::uint8_t tracedFrom = kNoBattler;
	std::uint8_t ability = 0;              // the ability a message names, 0 for none
	std::uint16_t told = 0;                // what it shows: Forewarn's move, Frisk's item
	bool operator==(const Arrival &) const = default;
};

struct BattleState {
	Kind kind = Kind::Wild;
	std::uint8_t count = 2;             // 2 or 4
	std::array<Battler, 4> battlers{};  // 0 and 2 the player's, 1 and 3 the foe's
	Lcg rng{};                          // the battle's own generator (battle.md, The battle's generator)
	std::uint32_t aiFlags = 0;          // the trainer's (trainers.md); 0 for a wild battle
	// A multi battle (battle-doubles.md, Multi battles): battler 2 is an AI partner's and battler 3 a second
	// trainer's, each with its own trainer's AI flags. Only battler 0's party gains experience.
	bool multi = false;
	// Two single trainers against both of the player's battlers (battle-doubles.md, Two single trainers): battler 3
	// is a second trainer's as in a multi battle, and battler 2 the player's. Never with `multi`.
	bool twoTrainers = false;
	std::uint32_t partnerFlags = 0;
	std::uint32_t secondFlags = 0;
	// Whether a damaging move draws for a critical hit: bit 0 of the game's battle word +0x240C, clear. Set in the
	// first trainer battle, clear in the wild one; what sets it at a battle's start is not known (open-items.md, O38).
	bool criticals = true;
	std::uint32_t turns = 0;
	bool over = false;  // one side has no battler standing, or the player ran or caught the foe
	bool ran = false;
	bool caught = false;  // the player's ball caught the wild Pokémon; `over` is set too
	std::uint32_t playerId = 0;  // the player's trainer id: a member with another's gains the traded bonus
	// A single battle.
	std::uint8_t escapes = 0;  // tries to run that reached the draw (battle.md, Running)
	// The enemy trainer's members that could come in, the one out not counted, in party order: the switch-out test
	// reads them (battle.md, The trainer's switch-out test).
	std::uint8_t reserves = 0;
	std::array<Battler, 5> reserve{};
	std::array<std::uint8_t, 5> reserveMember{};  // each one's place in the trainer's party
	std::uint8_t enemyMember = 0;                 // the place of the one out
	std::uint8_t enemyParty = 0;                  // the trainer's party size, fainted members too; Roar's pick
	// The player's last move used on the enemy, hit or missed, 0 after the enemy's own action or a new enemy comes in;
	// unknown after a switch the player's move makes, where what the game keeps is not measured.
	std::uint16_t lastMove = 0;
	bool lastMoveUnknown = false;
	// The player's members able to come in, those out not counted, each in playerBench in party order, for
	// Roar's switch (battle-moves.md, Roar and Whirlwind); a double battle may keep only the count.
	std::uint8_t playerReserves = 0;
	std::array<Battler, 5> playerBench{};
	std::array<std::uint8_t, 5> playerBenchMember{};  // each one's place in the player's party
	std::uint8_t playerMember = 0;                    // the place of the one out: battler 0's
	std::uint8_t partnerMember = 0;                   // in a double battle, battler 2's place
	std::uint8_t playerParty = 0;                     // the party size, fainted members too
	// The moves of the members that fell and are no longer out, by party (fallenParty) and place, 0s at the others: Assist
	// reads them (battle-moves-2.md, Assist).
	std::array<std::array<std::array<std::uint16_t, 4>, kPartyPlaces>, kDoubleCount> fallen{};
	// In a single battle, the foe's HP as anyone last came in, on either side: the line that calls the player's fighter
	// back goes by it (battle-view.md, The player's switch).
	std::uint16_t foeHpSeen = 0;
	bool coined = false;  // a foe fell while the player's side held an Amulet Coin (battle.md, Prize money)
	// A double battle.
	std::uint8_t replacing = kNoBattler;   // the fainted player battler waiting for a member (replace)
	// By battler: who holds it with Wrap or Bind; the hold ends when that battler faints or leaves
	// (battle-moves.md, Wrap and Bind).
	std::array<std::uint8_t, 4> trapper{kNoBattler, kNoBattler, kNoBattler, kNoBattler};
	// By battler: the move that holds it, for the lines at the turn's end; it means nothing for a battler not held.
	std::array<std::uint16_t, 4> trapMove{};
	// By battler, while it bides: the damage taken, and the last battler that dealt it (battle-moves.md,
	// Bide).
	std::array<std::uint16_t, 4> stored{};
	std::array<std::uint8_t, 4> struckBy{kNoBattler, kNoBattler, kNoBattler, kNoBattler};
	std::array<std::uint8_t, 2> chant{};  // Lucky Chant's turns left by side (battle-moves.md, Lucky Chant)
	// By battler: Lock-On's turns left on it, and the battler whose lock it is (battle-moves.md, Lock-On).
	std::array<std::uint8_t, 4> locked{};
	std::array<std::uint8_t, 4> lockedBy{kNoBattler, kNoBattler, kNoBattler, kNoBattler};
	// By slot: Future Sight's turns left before it lands there, its user, its move and the damage worked out at use
	// (battle-moves.md, Future Sight). The slot is hit, whoever stands in it then.
	std::array<std::uint8_t, 4> foreseen{};
	std::array<std::uint8_t, 4> foreseenBy{kNoBattler, kNoBattler, kNoBattler, kNoBattler};
	std::array<std::uint16_t, 4> foreseenMove{}, foreseenDamage{};
	// By side: a Future Sight is due there (the side word's 0x10). Kept when it would land on an empty slot.
	std::array<bool, 2> foreseeing{};
	// Each slot's speed as the last turn-order compare stored it; Gyro Ball reads these (battle-moves.md,
	// Gyro Ball). 0 until the first compare.
	std::array<std::uint32_t, 4> compared{};
	// By battler: the draw of the last turn's opening, or of the battle's, that the next order reads for its Quick Claw
	// (battle-moves.md, Held items).
	std::array<std::uint16_t, 4> claw{};
	// By battler: the move its Choice item holds it to, the last it used that it ended with the item, or 0
	// (battle-moves.md, Held items).
	std::array<std::uint16_t, 4> chosen{};
	// By battler: the turn it came in on, which Fake Out's test compares with `turns` (battle-moves.md, Fake
	// Out).
	std::array<std::uint32_t, 4> arrived{};
	// By battler: its types before Roost took Flying away; given back when the step ends or it is switched out,
	// so this is empty between steps (battle-moves.md, Roost).
	std::array<std::optional<std::array<std::uint8_t, 2>>, 4> roosted{};
	// By side: the battler whose Follow Me draws the other side's single-target moves this turn
	// (battle-moves.md, Follow Me).
	std::array<std::uint8_t, 2> followed{kNoBattler, kNoBattler};
	// By side, then Reflect and Light Screen (kReflect, kLightScreen): the screen's turns left, 0 for none
	// (battle-moves.md, Reflect and Light Screen).
	std::array<std::array<std::uint8_t, 2>, 2> screens{};
	// By battler: the move it last used, which Mimic copies and Spite cuts (battle-moves.md, Mimic; Spite); 0
	// for none since it came in, or when its last action ran no move.
	std::array<std::uint16_t, 4> used{};
	std::uint8_t gravity = 0;  // Gravity's turns left, 0 for none (battle-moves.md, Gravity)
	// Safeguard's turns left by side, 0 for none (battle-moves.md, Safeguard)
	std::array<std::uint8_t, 2> safeguard{};
	// By battler: Protect's uses in a row, 0-3 (battle-moves.md, Protect and Detect); 0 as a battler comes
	// in.
	std::array<std::uint8_t, 4> protects{};
	// By battler: Taunt's turns left, 0 for none; moves of power 0 are barred while it runs (battle-moves.md,
	// Taunt).
	std::array<std::uint8_t, 4> taunted{};
	// By battler: the turn ends left before Charge's mark goes, 0 for none (battle-moves.md, Charge); 0 as it
	// comes in.
	std::array<std::uint8_t, 4> charged{};
	// By battler: the move Encore holds it to, 0 for none, that move's slot, and the count the turn ends lower
	// (battle-moves.md, Encore); none as it comes in.
	std::array<std::uint16_t, 4> encored{};
	std::array<std::uint8_t, 4> encoreSlot{}, encoreLeft{};
	// By battler: the target of its last choice, which an encored battler keeps (battle-moves.md, Encore).
	std::array<std::uint8_t, 4> aimedAt{};
	// By battler: Rollout's uses left in its chain, while the lock is on (battle-moves.md, Rollout); none as
	// it comes in.
	std::array<std::uint8_t, 4> rolls{};
	// The last move any battler used, which Copycat calls; 0 before the first (battle-moves.md, Copycat).
	std::uint16_t battleLast = 0;
	// By battler: the last move with the mirror flag aimed at it, hit or missed, which Mirror Move plays (battle.md,
	// Mirror Move); none as it comes in.
	std::array<std::uint16_t, 4> mirrored{};
	// By battler: Stockpile's count, and the Defense and Sp. Def stages it added (battle-moves.md, Stockpile,
	// Spit Up and Swallow); none as it comes in.
	std::array<std::uint8_t, 4> stockpile{}, piledDefence{}, piledSpDefence{};
	// By battler: the move Disable bars, 0 for none, and the count the turn ends lower (battle-moves.md,
	// Disable); none as it comes in.
	std::array<std::uint16_t, 4> disabled{};
	std::array<std::uint8_t, 4> disableLeft{};
	// By battler: Fury Cutter's hits in a row, up to kFuryMost (battle-moves-2.md, Fury Cutter); none as it
	// comes in.
	std::array<std::uint8_t, 4> furyCuts{};
	// By battler: Perish Song's count, read with kPerishing in the move-effect word; at the turn's end 1 off, and at
	// 0 the battler faints (battle-moves.md, Perish Song)
	std::array<std::uint8_t, 4> perish{};
	// Tailwind's turn ends left by side, 0 for none (battle-moves.md, Tailwind)
	std::array<std::uint8_t, 2> tailwind{};
	// the field's weather, and its turn ends left (battle-moves.md, Sandstorm)
	Weather weather = Weather::None;
	std::uint8_t weatherLeft = 0;
	std::array<bool, 2> rocks{};  // by side: Stealth Rock's rocks lie there (battle-moves.md, Stealth Rock)
	// by side: Toxic Spikes' layers there (battle-moves.md, Toxic Spikes)
	std::array<std::uint8_t, 2> toxicSpikes{};
	std::array<std::uint8_t, 2> spikes{};  // by side: Spikes' layers there (battle-moves-4.md, Spikes)
	// by battler: the held item it used up, which Recycle gives back; 0 for none (battle-moves.md, Recycle)
	std::array<std::uint16_t, 4> usedItem{};
	// By side, a bit for each place of its party: its item was knocked off, so it takes none by Trick, and has its own again after the
	// battle (battle-moves-3.md, Knock Off)
	std::array<std::uint8_t, 2> knocked{};
	// By battler: the moves it has used since it came in, in order, Last Resort not counted; 0 past the last
	// (battle-moves.md, Last Resort)
	std::array<std::array<std::uint16_t, 4>, 4> usedMoves{};
	// The Great Marsh's battle (battle.md, The Great Marsh's battle): the balls left; the catch and flee
	// bytes that bait and mud move, 0-12; and whether the wild Pokémon flees this turn, drawn as the menu
	// opened.
	bool marsh = false;
	std::uint16_t balls = 0;
	std::uint8_t marshCatch = kMarshStart, marshFlee = kMarshStart;
	bool fleeing = false;
	// The wild Pokémon roams (battle.md, A roamer's flight): it leaves at its place in a turn, `fleeing` as it chose to.
	bool roamer = false;
	// The trainer's bag items, 0 for an empty slot, and how many it had as the battle began, which opens the
	// later slots (battle.md, The trainer's items); then the second of two foe trainers'.
	std::array<std::uint16_t, 4> trainerItems{};
	std::uint8_t trainerItemCount = 0;
	std::array<std::uint16_t, 4> secondItems{};
	std::uint8_t secondItemCount = 0;
	// The second of two foe trainers (battler 3; twoFoes): the members its trainer has left to send in and their places
	// in its party, as reserve and reserveMember are battler 1's (battle-doubles.md, Multi battles: a foe's
	// replacement).
	std::uint8_t secondReserves = 0;
	std::array<Battler, 5> secondReserve{};
	std::array<std::uint8_t, 5> secondReserveMember{};
	std::uint8_t secondMember = 0;  // the place of the one out; a multi battle's partner's is partnerMember
	// A multi battle's partner (battler 2): the same, from the partner's party (battle-doubles.md, Multi battles: the
	// partner's replacement).
	std::uint8_t partnerReserves = 0;
	std::array<Battler, 5> partnerReserve{};
	std::array<std::uint8_t, 5> partnerReserveMember{};
	// In a double battle, by battler: the last move used on it since it came in and since its own last action, landed or
	// missed, 0 for none, and who used it; a multi battle's switch-out check reads them (battle-doubles.md, Multi
	// battles: the switch-out check).
	std::array<std::uint16_t, 4> aimedLast{};
	std::array<std::uint8_t, 4> aimedLastBy{};
	// By battler: the last move aimed at it and that move's type, move 0 for none. A move at one battler or at the
	// foes writes it as it lands and clears it as it misses, has no effect or fails; a move at its user, a side or the
	// field clears it (battle-moves-2.md, Conversion 2).
	std::array<std::uint16_t, 4> aimedBy{};
	std::array<std::uint8_t, 4> aimedType{};
	// By battler: the moves the trainer's AI has seen it use since it came in, in order, 0 past the last
	// (battle.md, The AI's seen moves).
	std::array<std::array<std::uint16_t, 4>, 4> seen{};
	// By battler: the ability a message has named since it came in, 0 for none; the trainer's AI then knows it (battle.md,
	// The AI's memory of an ability).
	std::array<std::uint8_t, 4> shownAbility{};
	// By battler: the ability it came in with, once a move or Trace gave it another, 0 before; it has that one again as it
	// leaves (battle.md, Trace).
	std::array<std::uint8_t, 4> ownAbility{};
	// By battler: whether it came in as its side's action of turn `arrived`, so its own first turn is the next; Truant
	// counts from there (battle.md, Truant).
	std::array<bool, 4> cameInTurn{};
	// The battlers in the order of the last sort by speed, in which a pass goes over them (battle.md, Trace).
	std::array<std::uint8_t, 4> speedOrder{0, 1, 2, 3};
	// By battler; cleared as a turn begins.
	std::array<Arrival, 4> arrivals{};
	// Mist's turns left by side, 0 for none (battle-moves.md, Mist).
	std::array<std::uint8_t, 2> mist{};
	// By battler: its substitute's HP while the condition word has kSubstitute (battle-moves.md, Substitute).
	std::array<std::uint16_t, 4> substitute{};
	// By battler place: Wish's turn ends left, 0 for none; at 0 the battler there heals (battle-moves.md, Wish).
	std::array<std::uint8_t, 4> wish{};
	// The battle's terrain, as a caught Pokémon's (saves.md), kNoTerrain where it is not known; Camouflage reads it
	// (battle-moves.md, Camouflage).
	std::uint8_t terrain = kNoTerrain;
	// The battle's place, the zone's (saves.md, as a caught Pokémon's met place); a rise in friendship of a member
	// whose egg was had here gains 1 (battle.md, Friendship).
	std::uint8_t place = 0;
	bool operator==(const BattleState &) const = default;
};

// Whether battlers 1 and 3 are two trainers', each with its own party and AI flags.
[[nodiscard]] inline bool twoFoes(const BattleState &state) {
	return state.multi || state.twoTrainers;
}

// A battler's choice: its move slot and the battler it aims at. A move that takes no target ignores it.
struct Choice {
	std::uint8_t slot = 0;
	std::uint8_t target = 1;
	// With the player's Baton Pass: the party place of the member that comes in (battle-moves.md, Baton
	// Pass)
	std::optional<std::uint8_t> passTo{};
	// In a double battle, in place of a move: the party place of the member that takes the battler's place
	// (battle-doubles.md, A switch by choice).
	std::optional<std::uint8_t> switchTo{};
	bool run = false;  // in place of a move: battler 0's, beside a companion against two wild Pokémon
	// In a double battle, in place of a move: a bag item, a ball or one for a member (battle-doubles.md, Items from the bag).
	struct Use {
		std::uint16_t item = 0;
		std::uint8_t member = 0, moveSlot = 0;  // by party place; of its moves, for an item that gives one move PP
		bool operator==(const Use &) const = default;
	};
	std::optional<Use> use{};
	bool operator==(const Choice &) const = default;
};

// What the player chose, and optionally what the enemy must do this turn (force_enemy, as the harness's): the AI
// still chooses, drawing as it would, and the forced slot replaces its choice. A switch, a ball or an item is
// a single battle's only.
// What a ball's factor looks at besides the battle (sim/battle/balls.h).
struct ThrowAt {
	std::uint8_t hour = 12;
	bool caughtBefore = false;  // the Pokédex has the foe's species as caught
	std::uint8_t foe = 1;       // the battler it is thrown at
};

// The player's battler and its side's Mist as an item leaves them (sim/battle_medicine.h). The enemy chooses first,
// against the battler as it was (battle.md, Healing items).
struct Treated {
	Battler battler{};
	std::uint8_t mist = 0;
	std::uint16_t item = 0;  // for the screens (Turn::Aid)
};

struct Turn;
struct TurnInput {
	std::array<Choice, 2> player{};  // battlers 0 and 2; a fainted battler's is ignored
	std::optional<std::uint8_t> enemySlot{};  // battler 1's, in a single battle
	bool run = false;  // in place of a move
	std::array<std::optional<Battler>, 2> swaps{};  // in a double battle: who takes battler 0's and 2's place
	std::optional<Battler> switchTo{};  // in place of a move: the party's Pokémon to send in (wild battles)
	std::optional<std::uint16_t> ball{};  // in place of a move: the ball's item thrown (wild battles)
	std::optional<MarshAction> marsh{};  // the Great Marsh's battle: its only action
	// In place of a move: an item, with the HP it restores to the fighter as it is chosen (0 for an item used on
	// another member)
	std::optional<std::uint16_t> heal{};
	std::optional<Treated> treated{};  // with a `heal` of 0: what the item made of the fighter
	ThrowAt throwAt{};                 // with `ball`
	// In a double battle: whose action is a bag item, and what the items made of battlers 0 and 2, once the foes have
	// chosen. A `ball` there is battler 0's.
	std::array<bool, 2> uses{};
	std::array<std::optional<Treated>, 2> treatedAt{};
	// A double battle's: the standing members on the bench that hold an Exp. Share, who take their part of the
	// experience (battle.md, Items that change the experience)
	std::uint8_t benchHolders = 0;
	// A single battle's: called when a trainer's Pokémon has fallen at the turn's end with a member left, before the
	// steps still to come, to give its experience (battle.md, The order at the turn's end). It may be called again after
	// the state it changed was put back (play_on.h), so it starts from its own copy each time.
	std::function<Result<void>(BattleState &, Turn &)> foeFell{};
};

// One move as it was played, in order: one per target it reached.
// What a move or an ability did to a battler's stage, for the screen's lines (battle-view.md, Stat changes).
struct StageNote {
	// Limit: it was at its highest or lowest. BothLimit: so were both the move changes, told as one. Kept: by its ability.
	enum class Kind : std::uint8_t { Moved, Limit, BothLimit, Kept };
	Kind kind = Kind::Moved;
	std::uint8_t battler = 0;
	std::uint8_t stage = 0;   // a Stage
	std::int8_t amount = 0;   // as the move asks, though less may be left to go
	bool operator==(const StageNote &) const = default;
};

// What a status, the confusion or the love a move brought is, for the screen.
enum class Ailment : std::uint8_t { Sleep, Poison, BadPoison, Burn, Freeze, Paralysis, Confusion, Love };
struct Given {
	Ailment ailment = Ailment::Sleep;
	std::uint8_t battler = 0;       // who has it now
	std::uint8_t by = kNoBattler;   // whose ability brought it, if one did
	bool operator==(const Given &) const = default;
};
// Why a move did nothing to its target, for the screen (Avoided: a miss of a move at both foes); Lands where it did, or where
// the action has no word on it. By its ability: Kept, a status; Ineffective, Yawn; MoveIneffective, a move named; Kindles, Flash
// Fire's first. Sleep that an uproar keeps off: Sleepless, its own; KeptUp, another's.
enum class Outcome : std::uint8_t { Lands, Misses, Avoided, Fails, Protected, Safeguarded, Misted, Already, Absorbed, Full, Unaffected, Kept,
                                     Ineffective, MoveIneffective, Kindles, Sleepless, KeptUp };

// Whether a substitute took the hit, and faded by it.
enum class Decoy : std::uint8_t { None, Hit, Gone };

// One strike of a move of several.
struct Blow {
	std::uint16_t damage = 0;
	bool critical = false;
	Decoy decoy = Decoy::None;
	bool operator==(const Blow &) const = default;
};

struct Action {
	std::uint8_t battler = 0, slot = 0, target = 1;
	std::uint16_t move = 0;
	std::uint16_t calledBy = 0;  // Metronome, Copycat, Assist or Mirror Move, which called the move this turn; else 0
	bool critical = false, hit = false;
	std::uint16_t damage = 0;
	bool paralysedTarget = false;  // the move's chance kParalysed the target
	bool confusedTarget = false;   // the move confused the target
	std::uint16_t drained = 0;     // HP the user regained by a drain or its own healing move (battle.md, Drain)
	bool statusTarget = false;     // the target fell asleep, was kParalysed by a status move, kBurned, kPoisoned or frozen
	bool thawed = false, woken = false;  // the hit thawed the target; woke it (Wake-Up Slap)
	bool lowered = false;          // the move's chance lowered one of the target's stages
	bool raisedSelf = false;       // the move's chance raised the user's five stats
	bool inflicted = false;        // a status move put the target to sleep, kParalysed or confused it
	std::uint8_t strikes = 0;      // the strikes that landed, for a multi-hit move
	std::uint16_t recoiled = 0;    // HP the user lost to recoil or Liquid Ooze, or paid for Curse, Substitute or Belly Drum
	bool oozed = false;            // it drained a battler with Liquid Ooze
	std::uint16_t absorbed = 0;    // HP the target regained by Water Absorb or Volt Absorb (battle.md)
	std::vector<StageNote> stages{};  // in order
	Outcome outcome = Outcome::Lands;
	std::optional<Ailment> has{};  // Already: what; Kept: what was kept off
	std::vector<Given> given{};  // in order
	bool calm = false;           // its ability kept the confusion off, though the move landed (Swagger)
	// What Rapid Spin ended of its user's: a hold `by` a battler, its Leech Seed, or what lay on its side.
	struct Blown {
		std::uint16_t move = 0;
		std::uint8_t by = kNoBattler;
		bool operator==(const Blown &) const = default;
	};
	std::vector<Blown> blown{};  // in order
	bool holds = false;          // the target's hold began with it (battle-moves.md, Wrap and Bind)
	bool spent = false;          // the user's HP went into it whole (Self-Destruct, Memento), and this is its last action
	std::vector<Blow> blows{};   // a multi-hit move's strikes, in order
	using Decoy = battle::Decoy;
	Decoy decoy = Decoy::None;   // of a multi-hit move, each of its blows' instead
	// Knock Off, Bug Bite, Pluck: the target's item, which it lost, or kept by its Sticky Hold.
	struct Taken {
		std::uint16_t item = 0;
		bool kept = false;
		bool operator==(const Taken &) const = default;
	};
	std::optional<Taken> taken{};
	std::optional<std::array<std::uint16_t, 2>> swapped{};  // Trick's: what the user holds now, and its target
	std::uint16_t told = 0;      // what its line names: Disable's, Mimic's, Sketch's or Spite's move, Stockpile's count, Worry Seed's ability, Magnitude's number
	std::uint8_t cut = 0;        // the PP Spite took
	// Which of Bide's later turns it is, and that an uproar began with it.
	enum class Bides : std::uint8_t { No, Stores, Frees };
	Bides bides = Bides::No;
	bool uproars = false;
	std::optional<std::uint8_t> brought{};   // the party place of who came in by it: Roar, Baton Pass, U-turn, Healing Wish
	std::uint8_t snatchedFrom = kNoBattler;  // whose move `battler` took with its Snatch (battle-moves-4.md, Snatch)
	std::uint16_t emptied = 0;   // the move that lost its PP to the fallen target's Grudge
	std::optional<std::uint8_t> recoloured{};  // the type the target took from it with Color Change
	bool foreseen = false;       // Future Sight or Doom Desire landing at the turn's end, as EndStep::Kind::Foreseen says when
	bool operator==(const Action &) const = default;
};

// What a battler's status did as its move came, for the screen (battle-view.md, Halts), in the order it came.
// What a battler's item did, for the screen (battle-moves.md, Held items). GoesFirst: Quick Claw; HangsOn: a Focus item;
// Weakens: a berry, the move `what`; Heals: a little; Feeds: a berry, whose taste `what`, if not 0, it dislikes, confused if `amount`; Costs: Life Orb; Raises: the
// Stage `what` by `amount`; Restores: White Herb; Pumps: it is out for critical hits; Refills: the move `what`'s PP.
struct HeldNote {
	enum class Kind : std::uint8_t {
		GoesFirst, HangsOn, Weakens, Heals, Feeds, Hurts, Costs, Poisons, Burns, Raises, Restores, Pumps, Refills, Hastens, Charges, Aims, Frees, Stings, Endears,
	};
	Kind kind = Kind::GoesFirst;
	std::uint8_t battler = 0;
	std::uint16_t item = 0;
	std::uint16_t hp = 0;  // what it has after it, where it changed
	std::uint16_t what = 0;
	std::uint8_t amount = 0;
	std::uint8_t other = kNoBattler;  // Stings: whose item it is; Endears: who falls in love
	bool operator==(const HeldNote &) const = default;
};

struct Halt {
	// Dazed, InLove: told whether it then moves or not. Thaws: by the draw; Melts: by its own move. Eats: a held berry
	// that cures it, after the action before. Soothed: its ability ends what it keeps off, then too.
	enum class Kind : std::uint8_t {
		Frozen, Thaws, Melts, Loafs, Recharges, Flinches, Sleeps, Wakes, Roused, Disabled, Taunted, HealBlocked, Dazed, ClearsUp, HurtsItself, Paralysed,
		InLove, HeldByLove, Eats, Soothed, Item,
	};
	Kind kind = Kind::Frozen;
	std::uint8_t battler = 0;
	std::size_t before = 0;             // the place in Turn::actions it comes before
	std::uint16_t move = 0;             // the move that came
	std::uint16_t hp = 0;               // HurtsItself: what it has left
	std::uint8_t other = kNoBattler;    // InLove: with whom
	std::uint16_t item = 0;             // Eats, with the status bits that went and whether its confusion did
	std::uint32_t cured = 0;            // Soothed has these two as well; neither for love
	bool calmed = false;
	HeldNote held{};                    // Item
	bool bitten = false;                // what a berry eaten by the action `before` gave its user, told within it (battle-moves-3.md, Bug Bite and Pluck)
	bool operator==(const Halt &) const = default;
};

// HP a mover lost to the ability of who it touched, Rough Skin or Aftermath, for the screen.
struct TouchLoss {
	std::size_t action = 0;  // the place in Turn::actions of the move that touched
	std::uint8_t battler = 0, by = 0;
	std::uint8_t ability = 0;
	std::uint16_t hp = 0;    // what it has left
	bool operator==(const TouchLoss &) const = default;
};

// A place in a species' learnset, which a level-up goes through: the moves of `level`, from entry `entry` on.
struct LearnPlace {
	std::uint8_t level = 0;
	std::uint8_t entry = 0;
	bool operator==(const LearnPlace &) const = default;
};
// A move that took an empty slot, and the level that brought it.
struct Learnt {
	std::uint16_t move = 0;
	std::uint8_t level = 0;
	bool operator==(const Learnt &) const = default;
};
// What beating `foe` gave `winner`: experience and the levels it rose to, with the moves learnt on the way, and the
// first move that found four known, from which on the player is asked (sim::wild::State::learning).
struct Gain {
	std::uint32_t experience = 0;
	std::uint8_t levels = 0;
	std::vector<Learnt> learnt;
	std::optional<LearnPlace> waits{};
	// Maximum HP, Attack, Defence, Sp. Atk, Sp. Def and Speed before the first level and after each; none with no level.
	std::vector<std::array<std::uint16_t, 6>> stats{};
	bool operator==(const Gain &) const = default;
};

struct Turn {
	std::uint8_t enemyChoice = 0;  // a single battle's AI slot, before any force
	std::array<Choice, 2> enemy{};  // a double battle's battlers 1 and 3, as the AI chose
	std::optional<Choice> partner{};  // a multi battle's battler 2, as the AI chose; input.player[1] is not read
	std::vector<Action> actions;  // the moves used, in order; a battler that did not move has none
	std::vector<Halt> halts;
	std::vector<TouchLoss> touchLosses{};
	// By battler: its HP as the turn's moves began (battle-moves.md, Assurance).
	std::array<std::uint16_t, 4> opened{};
	std::array<bool, 4> fullyParalysed{};  // by battler (battle.md, Paralysis)
	std::array<bool, 4> hurtItself{};      // by battler, in its confusion (battle.md, Confusion)
	std::array<bool, 4> slept{};           // by battler: asleep as its move came (battle.md, Sleep)
	std::array<bool, 4> frozen{};          // by battler: frozen as its move came (battle.md, Freeze)
	std::array<bool, 4> infatuated{};      // by battler: its move stopped by infatuation (battle.md)
	std::array<bool, 4> orbed{};           // by battler: taken down by its own Life Orb (battle-moves.md, Items that act in a turn)
	std::array<bool, 4> driven{};          // by battler: came in by Roar before the one it took the place of moved, so it does not act
	std::array<bool, 4> bonded{};          // by battler: taken down by a foe's Destiny Bond (battle-moves.md)
	// By player battler: the friendship its party entry takes for fainting this turn; the battler's own copy keeps
	// its value (battle.md, Friendship).
	std::array<std::optional<std::uint8_t>, 4> faintFriendship{};
	std::array<bool, 4> loafed{};          // by battler: its action lost to Truant (battle.md, Abilities)
	// by battler: its action spent recharging (battle-moves.md, Recharge)
	std::array<bool, 4> recharged{};
	std::array<bool, 4> missed{};          // by battler: the accuracy of the move played last, or a hidden place, kept it off
	std::array<bool, 4> aimed{};           // by battler: its move has had its accuracy tested
	std::array<bool, 4> flinched{};        // by battler: a flinch chance passed against it (battle.md, Flinching)
	std::array<std::uint16_t, 4> residual{};  // by battler: HP lost to poison or a burn at the turn's end
	std::array<std::uint16_t, 4> squeezed{};  // by battler: HP lost to a trap at the turn's end
	// by battler: HP lost to a curse at the turn's end (battle-moves.md, Curse)
	std::array<std::uint16_t, 4> cursed{};
	std::array<std::uint16_t, 4> ringed{};    // by battler: HP Aqua Ring gave back at the turn's end
	std::array<std::uint16_t, 4> wished{};    // by battler: HP a Wish gave at the turn's end
	std::array<std::uint16_t, 4> sapped{};    // by battler: HP lost to Leech Seed at the turn's end
	std::array<std::uint16_t, 4> sanded{};    // by battler: HP lost to sand or hail at the turn's end
	// By battler: the move it chose this turn and has not used yet, 0 for none (battle-moves.md, Sucker
	// Punch).
	std::array<std::uint16_t, 4> pending{};
	// By battler: the bag item its trainer used on it in place of its move, 0 for none (battle.md, The trainer's items).
	std::array<std::uint16_t, 4> trainerItem{};
	// By battler: protected this turn by Protect or Detect, until Feint lifts it (battle-moves.md, Protect
	// and Detect).
	std::array<bool, 4> shielded{};
	// By battler: Magic Coat took this turn and has bounced nothing yet (battle-moves-2.md, Magic Coat).
	std::array<bool, 4> coated{};
	// By battler: Snatch took this turn and has taken nothing yet.
	std::array<bool, 4> snatching{};
	// By battler: a partner's Helping Hand took on it this turn (battle-moves.md, Helping Hand).
	std::array<bool, 4> helped{};
	// by battler: Endure took this turn, so a hit leaves it 1 HP (battle-moves.md, Endure)
	std::array<bool, 4> endured{};
	// By battler: its move was barred as it came, by Disable or, of power 0, by Taunt (battle.md: Disable;
	// Taunt).
	std::array<bool, 4> barred{};
	// By battler: the battlers still to act when its move came, itself counted; 0 where not counted (battle.md,
	// Protect and Detect).
	std::array<std::uint8_t, 4> left{};
	// By battler, then physical and special (MoveKind): the damage of the last such hit it took this turn, and
	// who dealt it (battle-moves.md, Counter and Mirror Coat).
	struct Struck {
		std::uint16_t damage = 0;
		std::uint8_t from = kNoBattler;
		bool operator==(const Struck &) const = default;
	};
	std::array<std::array<Struck, 2>, 4> struck{};
	// By battler: the last hit of either class it took this turn (battle-moves-2.md, Metal Burst).
	std::array<Struck, 4> lastStruck{};
	// by battler: HP a held item gave back (battle-moves.md, Held items)
	std::array<std::uint16_t, 4> berried{};
	std::optional<Gain> gain{};  // set by sim::wild when the player's side wins a single battle: the fighter's
	// Experience given: in a double battle by the engine as each foe falls, to each standing player battler; in a
	// single battle by sim::wild, to each party member that took part.
	struct MemberGain {
		std::uint8_t battler = 0;  // 0 or 2, in a double battle; kNoBattler for a member on the bench
		Gain gain;
		std::uint8_t member = 0;  // of the party: the one out at that time, in a double battle
	};
	std::vector<MemberGain> gains{};
	std::uint8_t benchHolders = 0;  // the input's
	std::function<Result<void>(BattleState &, Turn &)> foeFell{};  // the input's while the turn is played
	// A double battle's foes as they fell, each with the groups that shared it, for the bench (sim::wild).
	struct Shared {
		Battler foe;
		std::uint8_t out = 0, holders = 0;
	};
	std::vector<Shared> shared{};
	std::uint32_t moneyLost = 0;  // set by sim::wild when the player loses (battle.md, Losing)
	std::optional<std::uint8_t> enemySwitched{};  // the trainer's member it switched to, by party place
	// The same in a double battle beside or against two trainers, by battler.
	std::array<std::optional<std::uint8_t>, 4> switchedIn{};
	// By the player's place: the HP a battler going out was left with by a foe's Pursuit (battle-moves.md, Pursuit).
	std::array<std::optional<std::uint16_t>, 2> leftWith{};
	std::vector<std::uint8_t> switchOrder;  // a double battle's battlers that went out by choice, the player's too, in order
	// The trainer's member Roar or Baton Pass brought in, by party place.
	std::optional<std::uint8_t> forcedIn{};
	// By battler: Healing Wish's user as it fell, with its friendship after that; who came in for it is `forcedIn` or `playerForcedIn` (battle-moves-4.md, Healing Wish).
	std::array<std::optional<Battler>, 4> gaveItself{};
	std::size_t wishGains = 0;  // how many of `gains` came as the foe's user fell
	// The player's member Roar or Baton Pass brought in, by party place.
	std::optional<std::uint8_t> playerForcedIn{};
	std::uint32_t prize = 0;      // set by sim::wild when the player beats a trainer (battle.md, Prize money)
	// A ball thrown: its item, and the shakes that passed, 0-4; four, or a Master Ball, catch.
	struct Throw {
		std::uint16_t ball = 0;
		std::uint8_t shakes = 0;
		bool caught = false;
		bool operator==(const Throw &) const = default;
	};
	std::optional<Throw> thrown{};
	bool ran = false;      // battler 0 got away by a run, which ends it
	bool foeFled = false;  // a roamer left, which ends the battle as a run does (battle.md, A roamer's flight)
	// A bag item used on a battler that is out, by the player or by its trainer, and what it changed (screens): in the order used.
	struct Aid {
		std::uint16_t item = 0;
		std::uint8_t battler = 0;
		std::uint16_t hp = 0;          // the battler's after it
		std::uint32_t cured = 0;       // the status bits that went
		bool calmed = false, unloved = false;  // its confusion ended, or its love
		bool broad = false;            // the item cures more than one of these
		bool heals = false;            // and gives HP too
		std::uint8_t raised = 0;       // the Stage it raised, 0 for none
		bool guards = false, focuses = false;
		bool operator==(const Aid &) const = default;
	};
	std::vector<Aid> aids{};
	std::array<std::optional<std::uint16_t>, 2> used{};  // a double battle's: the HP items gave battlers 0 and 2
	std::optional<std::uint16_t> healed{};  // the HP an item gave the fighter, when the turn's action was one
	// The Great Marsh's battle: the balls left after the turn; bait's or mud's draw % 10; the wild Pokémon
	// fled; the last ball missed.
	struct Marsh {
		std::uint16_t balls = 0;
		std::uint8_t pick = 0;
		bool fled = false, ballsOut = false;
		std::optional<MarshAction> threw{};  // Bait or Mud, when the turn's action was one
		bool operator==(const Marsh &) const = default;
	};
	std::optional<Marsh> marsh{};
	// What the turn's end did to the battlers' HP, in the order it came (battle.md, The order at the turn's end), for
	// the screen. Future Sight's landing is not among them.
	struct EndStep {
		// WeatherOn: `weather` goes on, before it hurts anyone; WeatherOff: it stops. Gains: a trainer's Pokémon fell in the
		// steps before it, with a member left, and gives its experience here: `battler`, the fighter, has the HP it left.
		// DryLoss and DryGain: Dry Skin in sun and in rain; LetGo: a hold ends; Perish: `count` is told, and at 0 it falls.
		// Over: what `move` began is over, on battler `battler`'s side. Uproar: `count` turns left, 0 as it calms down.
		// Dozes: Yawn puts it to sleep; StaysAwake: its ability does not let it, Sleepless: its own uproar, KeptUp: another's; Roused: an uproar woke it. Foreseen: the turn's action `count` lands. Cured: the battler's ability ended its status, the bits `cured`.
		enum class Kind : std::uint8_t {
			WeatherOn, WeatherOff, Gains, Wish, Sand, Hail, DryLoss, DryGain, Ring, Roots, Berry, Seed, Poison, Burn, Curse,
			Hold, LetGo, HealBlockOver, Perish, Over, Uproar, Foreseen, Cured, Dozes, StaysAwake, Sleepless, KeptUp, Roused, Item,
		};
		Kind kind = Kind::WeatherOn;
		std::uint8_t battler = 0;
		std::uint16_t hp = 0;                 // the battler's after it
		std::uint16_t maxHp = 0;              // Gains: the battler's
		std::uint8_t gainer = kNoBattler;     // Seed: who it feeds, or hurts if `oozed`
		std::uint16_t gainerHp = 0;           // and their HP after it
		std::uint8_t weather = 0;             // WeatherOn, WeatherOff: a Weather
		std::uint16_t move = 0;               // Hold, LetGo: the move that holds; Over
		std::uint8_t count = 0;               // Perish: before it falls; Uproar; Foreseen
		std::uint32_t cured = 0;
		bool oozed = false;                   // Seed: at Liquid Ooze
		HeldNote held{};                      // Item
	bool operator==(const EndStep &) const = default;
	};
	std::vector<EndStep> ends{};

	// The trainer's members sent in after the turn's faint that fell to Spikes or the rocks at once, in order (battle-moves-3.md,
	// Onto what lies on a side).
	struct Fallen {
		std::uint8_t member = 0;    // by party place
		Battler as{};               // as it came in, with the HP it then lost
		std::uint16_t pricked = 0;  // how much of that to Spikes
		std::size_t gains = 0;      // where its experience begins in `gains`
		bool operator==(const Fallen &) const = default;
	};
	std::vector<Fallen> fallen{};
};

// Goes up with every change to the bytes of the state or of a battler; what keeps a battler elsewhere keeps it too.
inline constexpr std::uint32_t kStateVersion = 77;

// One battler as bytes, as the battle state keeps it, for a party kept beside a battle; no version or checksum of its
// own. loadBattler reads at `at` and moves it past.
inline constexpr std::size_t kBattlerBytes =
	2 + 2 + 1 + 10 + 4 + 8 + 4 + 4 + 8 + 4 + 4 + 2 + 1 + 1 + 4 + 4 + 4 + 4 + 4 + 2 + 6 + 4 + 22 + 1 + 1 + 1 + 1 + 2;

void saveBattler(std::vector<std::uint8_t> &out, const Battler &battler);

[[nodiscard]] Result<Battler> loadBattler(std::span<const std::uint8_t> bytes, std::size_t &at);

// Versioned and checksummed; another version, or a damaged state, is refused whole.
[[nodiscard]] std::vector<std::uint8_t> save(const BattleState &state);

[[nodiscard]] Result<BattleState> load(std::span<const std::uint8_t> bytes);

}  // namespace pt::sim::battle
