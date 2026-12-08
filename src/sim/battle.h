#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "formats/move.h"
#include "formats/species.h"
#include "formats/trainer.h"
#include "rom/rom.h"
#include "sim/rng.h"

// A single battle, one Pokémon a side, turn by turn (docs/re/battle.md). Only what the harness has shown is played;
// anything else (a move effect, a speed tie, a stage whose accuracy ratio is unmeasured, a trainer AI flag or a
// situation nobody has run) is refused with an error that names it.
namespace pt::sim::battle {

using rom::Error;
using rom::Result;

inline constexpr std::uint8_t neutralStage = 6;
inline constexpr std::uint8_t runAway = 0x32;  // the ability that always escapes (battle.md, Running)
inline constexpr std::uint32_t paralysed = 0x40;  // the status word's bit (battle.md, Paralysis)
inline constexpr std::uint16_t paralysisChance = 6;  // the effect: damage, then the record's chance to paralyse
inline constexpr std::uint32_t confusionTurns = 0x7;  // the condition word's counter (battle.md, Confusion)
inline constexpr std::uint32_t curled = 0x40000000;   // the condition word's bit Defense Curl sets (battle.md, Battlers)
inline constexpr std::uint16_t confuse = 49;           // the effect: confuse the target
inline constexpr std::uint16_t confusionChance = 76;   // the effect: damage, then the record's chance to confuse
inline constexpr std::uint16_t drain = 3;              // the effect: damage, and the user regains half of it
inline constexpr std::uint32_t sleepTurns = 0x7;      // the status word's sleep counter (battle.md, Sleep)
inline constexpr std::uint16_t putToSleep = 1;         // the effect: the target falls asleep
inline constexpr std::uint16_t paralyse = 67;          // the effect: the target is paralysed (Thunder Wave)
inline constexpr std::uint16_t flinchChance = 31;      // the effect: damage, then the record's chance to flinch
inline constexpr std::uint16_t levelDamage = 87;       // the effect: damage equal to the user's level
inline constexpr std::uint16_t multiHit = 29;          // the effect: 2-5 strikes of damage
inline constexpr std::uint16_t sonicBoom = 130;        // the effect: 20 damage
inline constexpr std::uint16_t teleport = 153;         // the effect: flee a wild battle; fails in a trainer's
inline constexpr std::uint16_t luckyChant = 240;       // the effect: no critical hits on the user's side for 5 turns
inline constexpr std::uint16_t lockOn = 94;            // the effect: the user's next move at the target cannot miss
inline constexpr std::uint16_t recoil = 48;            // the effect: damage, and the user loses a quarter of it
inline constexpr std::uint16_t neverMiss = 17;         // the effect: damage with no accuracy check (Swift)
inline constexpr std::uint32_t poisoned = 0x08, burned = 0x10;  // the status word's bits (battle.md, Burn and poison)
inline constexpr std::uint16_t poisonChance = 2;       // the effect: damage, then the record's chance to poison
inline constexpr std::uint16_t burnChance = 4;         // the effect: damage, then the record's chance to burn
inline constexpr std::uint16_t burnAndThaw = 125;      // the effect: as burnChance; a frozen user thaws (Flame Wheel)
inline constexpr std::uint16_t stomp = 150;            // the effect: damage, then the record's chance to flinch
inline constexpr std::uint16_t twister = 146;          // the effect: damage, then the record's chance to flinch
inline constexpr std::uint16_t iceFang = 274;          // the effect: damage, then a chance to freeze and one to flinch
inline constexpr std::uint16_t flareBlitz = 253;       // the effect: recoil and a burn chance; a frozen user thaws
inline constexpr std::uint16_t trap = 42;              // the effect: damage, then the target is held (Wrap, Bind)
inline constexpr std::uint32_t trapTurns = 0xE000;     // the condition word's trap counter (battle.md, Wrap and Bind)
inline constexpr std::uint16_t bide = 26;              // the effect: two turns of storing damage, then twice it back
inline constexpr std::uint32_t bideLock = 0x1000, bideTurns = 0x300;  // the condition word's bits (battle.md, Bide)
enum Stage : std::uint8_t { Hp = 0, Attack, Defence, Speed, SpAttack, SpDefence, Accuracy, Evasion };
// Effects 68-73: damage, then the record's chance to lower one of the target's stages by 1 (battle.md, Stat drops by
// chance), in the order attack, defence, speed, special attack, special defence, accuracy.
inline constexpr std::uint16_t lowerChanceFirst = 68, lowerChanceLast = 73;

// The fields of a battler the turn reads and writes, as the game keeps them (battle.md, "Battlers").
struct Battler {
	std::uint16_t species = 0;
	std::array<std::uint8_t, 2> types{};
	std::uint8_t level = 1;
	std::uint16_t attack = 0, defence = 0, speed = 0, spAttack = 0, spDefence = 0;
	std::uint16_t hp = 0, maxHp = 0;
	std::array<std::uint16_t, 4> moves{};  // move ids, 0 for none
	std::array<std::uint8_t, 4> pp{};
	std::array<std::uint8_t, 8> stages{6, 6, 6, 6, 6, 6, 6, 6};  // indexed by Stage, 6 neutral
	std::uint32_t personality = 0;  // battler +0x68
	std::uint32_t ivs = 0;          // battler +0x14: HP, attack, defence, speed, special attack, special defence, 5 bits each
	std::uint16_t item = 0;         // held; a turn with one is refused
	std::uint8_t ability = 0;       // battler +0x27
	std::uint32_t status = 0;       // battler +0x6C: paralysed or the sleep counter; other conditions are refused
	std::uint32_t condition = 0;    // battler +0x70: the confusion counter and `curled`; other bits are refused. Not kept after
	                                // the battle or a switch
	std::uint32_t experience = 0;   // the party entry's total (battle.md, Experience); 0 for a foe
	std::array<std::uint8_t, 6> effort{};  // effort values, in the IVs' stat order
	std::uint32_t trainerId = 0;  // the original trainer's (saves.md, Party entry); 0 for a foe
	// The party entry's name in the game's character codes, 0xFFFF after the last (saves.md); all 0 for none, where
	// the species' name stands.
	std::array<std::uint16_t, 11> nickname{};
	bool operator==(const Battler &) const = default;
};

enum class Kind : std::uint8_t { Wild = 0, Trainer = 1 };


struct BattleState {
	Kind kind = Kind::Wild;
	std::array<Battler, 2> battlers{};  // 0 the player's, 1 the enemy's
	Lcg rng{};                          // the battle's own generator (0x022C1DE0 in the game)
	std::uint32_t aiFlags = 0;          // the trainer's (trainers.md); 0 for a wild battle
	// Whether a damaging move draws for a critical hit: bit 0 of the game's battle word +0x240C, clear. Set in the
	// first trainer battle, clear in the wild one; what sets it at a battle's start is not known (open-items.md, O38).
	bool criticals = true;
	std::uint32_t turns = 0;
	std::uint8_t escapes = 0;  // tries to run that reached the draw (battle.md, Running)
	// The enemy trainer's members that could come in, the one out not counted, in party order: the switch-out test
	// reads them (battle.md, The trainer's switch-out test).
	std::uint8_t reserves = 0;
	std::array<Battler, 5> reserve{};
	std::array<std::uint8_t, 5> reserveMember{};  // each one's place in the trainer's party
	std::uint8_t enemyMember = 0;                 // the place of the one out
	// The player's last move used on the enemy, hit or missed, 0 after a new enemy comes in; unknown after the
	// player's switch, where what the game keeps is not measured.
	std::uint16_t lastMove = 0;
	bool lastMoveUnknown = false;
	bool over = false;  // a battler fainted or the player ran; after a faint the game's draws are not known
	bool ran = false;
	bool caught = false;  // the player's ball caught the wild Pokémon; `over` is set too
	std::array<std::uint16_t, 2> stored{};  // the damage each battler took while it bides (battle.md, Bide)
	std::array<std::uint8_t, 2> chant{};     // Lucky Chant's turns left on each side (battle.md, Lucky Chant)
	std::array<std::uint8_t, 2> locked{};    // Lock-On's turns left on each battler, by the other (battle.md, Lock-On)
	bool operator==(const BattleState &) const = default;
};

// What the player chose, and optionally what the enemy must do this turn (force_enemy, as the harness's): the AI
// still chooses, drawing as it would, and the forced slot replaces its choice.
struct TurnInput {
	std::uint8_t playerSlot = 0;
	std::optional<std::uint8_t> enemySlot{};
	bool run = false;  // in place of a move
	std::optional<Battler> switchTo{};  // in place of a move: the party's Pokémon to send in (wild battles)
	std::optional<std::uint16_t> ball{};  // in place of a move: the ball's item thrown (wild battles)
	// In place of a move: an item, with the HP it restores to the fighter as it is chosen (0 for an item used on
	// another member)
	std::optional<std::uint16_t> heal{};
};

// One move as it was played, in order.
struct Action {
	std::uint8_t battler = 0, slot = 0;
	std::uint16_t move = 0;
	bool critical = false, hit = false;
	std::uint16_t damage = 0;
	bool paralysedTarget = false;  // the move's chance paralysed the target
	bool confusedTarget = false;   // the move confused the target
	std::uint16_t drained = 0;     // HP the user regained (battle.md, Drain)
	bool statusTarget = false;     // the target fell asleep, was paralysed by a status move, burned or poisoned
	bool lowered = false;          // the move's chance lowered one of the target's stages
	std::uint8_t strikes = 0;      // the strikes that landed, for a multi-hit move
	std::uint16_t recoiled = 0;    // HP the user lost to recoil (battle.md, Recoil)
	bool operator==(const Action &) const = default;
};

// What beating `foe` gave `winner`: experience and the levels it rose to, with the moves learnt on the way.
struct Gain {
	std::uint32_t experience = 0;
	std::uint8_t levels = 0;
	std::vector<std::uint16_t> learnt;
	bool operator==(const Gain &) const = default;
};
struct Turn {
	std::uint8_t enemyChoice = 0;  // the AI's slot, before any force
	std::vector<Action> actions;  // the moves used, in order; a battler fully paralysed has none
	std::array<bool, 2> fullyParalysed{};  // by side (battle.md, Paralysis)
	std::array<bool, 2> hurtItself{};      // by side, in its confusion (battle.md, Confusion)
	std::array<bool, 2> slept{};           // by side: asleep as its move came (battle.md, Sleep)
	std::array<bool, 2> frozen{};          // by side: frozen as its move came (battle.md, Freeze)
	std::array<bool, 2> flinched{};        // by side: a flinch chance passed against it this turn (battle.md, Flinching)
	std::array<std::uint16_t, 2> residual{};  // by side: HP lost to poison or a burn at the turn's end
	std::array<std::uint16_t, 2> squeezed{};  // by side: HP lost to a trap at the turn's end
	std::optional<Gain> gain{};  // set by sim::wild when the player's side wins: the fighter's
	struct MemberGain {
		std::uint8_t member = 0;  // of the party
		Gain gain;
	};
	std::vector<MemberGain> gains{};
	std::uint32_t moneyLost = 0;  // set by sim::wild when the player loses (battle.md, Losing)
	std::optional<std::uint8_t> enemySwitched{};  // the trainer's member it switched to, by party place
	std::uint32_t prize = 0;      // set by sim::wild when the player beats a trainer (battle.md, Prize money)
	// A ball thrown: its item, and the shakes that passed, 0-4; four, or a Master Ball, catch.
	struct Throw {
		std::uint16_t ball = 0;
		std::uint8_t shakes = 0;
		bool caught = false;
		bool operator==(const Throw &) const = default;
	};
	std::optional<Throw> thrown{};
	std::optional<std::uint16_t> healed{};  // the HP an item gave the fighter, when the turn's action was one
};

// The ROM's data a battle reads: move records by id and the type table (moves.md).
struct Data {
	std::vector<formats::move::Move> moves;
	formats::move::TypeTable types;
	std::vector<formats::SpeciesRecord> species;                // by species id; 0 is none
	std::vector<std::vector<formats::LearnedMove>> learnsets;  // the same
	std::vector<formats::trainer::Trainer> trainers;               // by trainer number
	std::vector<std::vector<formats::trainer::Member>> parties;    // the same
	std::vector<std::uint8_t> classGenders;  // by trainer class: 1 female (trainers.md, Building a trainer's Pokémon)
	std::vector<formats::ExperienceTable> growth;  // by growth rate (species.md, Experience tables)
	std::array<std::uint8_t, 9> lossRates{};       // by badge count (battle.md, Losing)
	std::vector<std::uint8_t> prizeRates;          // by trainer class (battle.md, Prize money)
};
// The prize rate of each trainer class, in the type table's overlay (16).
inline constexpr std::uint32_t prizeRatesAddress = 0x02270B20;
// The money a loss costs per badge count, in the type table's overlay (16).
inline constexpr std::uint32_t lossRatesAddress = 0x0226E564;
// The table of trainer classes' genders in the ARM9 code, one byte a class.
inline constexpr std::uint32_t classGendersAddress = 0x020F0714;

// The money a lost battle costs (battle.md, Losing): the rate of the badge count (the set bits of `badges`) × 4 × the
// highest level in the party, fainted members included, at least 1; never more than `money`.
[[nodiscard]] std::uint32_t moneyLost(std::span<const Battler> party, std::uint8_t badges, std::uint32_t money,
                                      const Data &data);

// A beaten trainer's prize (battle.md, Prize money): its class's rate × 4 × the level of the last member of its party
// as the trainer data gives it. An item that doubles it is not played (held items are refused).
[[nodiscard]] Result<std::uint32_t> prize(std::uint16_t trainer, const Data &data);

// Every move record and the type table, from the player's ROM.
[[nodiscard]] Result<Data> readData(const rom::Image &image);

// A wild Pokémon as the game builds it after the encounter's slot draw, from the field's generator (battle.md, "The
// wild Pokémon"): its nature, a personality value drawn again until it has that nature, its IVs, then one more draw;
// stats from base stats, IVs and nature with no effort values, full HP, the last four moves it learns by its level;
// the ability by abilityOf.
[[nodiscard]] Result<Battler> wildPokemon(Lcg &field, std::uint16_t species, std::uint8_t level, const Data &data);

// A Pokémon a script gives (game-scripts.md, Command 150), from four draws of the field's generator: the personality
// value's low and high halves, then the IVs' two 15-bit words; the rest as wildPokemon builds it.
[[nodiscard]] Result<Battler> givenPokemon(Lcg &field, std::uint16_t species, std::uint8_t level, const Data &data);

// The species' second ability when it has one and the personality is odd, else its first (battle.md, Running).
[[nodiscard]] std::uint8_t abilityOf(const formats::SpeciesRecord &species, std::uint32_t personality);

// A trainer's party as the game builds it (trainers.md, "Building a trainer's Pokémon"): for each member, a generator
// seeded with difficulty + level + species + the trainer's number gives, at its class-number-th draw, the personality's
// bits 8-23, and bits 0-7 are 0x78 for a female class and 0x88 otherwise; every IV is difficulty × 31 / 255; stats as a
// wild Pokémon's with the nature personality mod 25; moves the party's, or else the last four learnt by the level.
// The ability by abilityOf.
// Refused: a form, a non-zero byte 1. A held item is kept.
[[nodiscard]] Result<std::vector<Battler>> trainerParty(std::uint16_t trainer, const Data &data);
// Which of `party` a trainer sends in after `fainted` faints in a single battle, against `opponent` (battle.md, The
// trainer's next Pokémon); members at 0 HP are passed over. No draw. Refused: no member able to fight, a move the data
// does not have, and what the damage estimate does not play (held items and the abilities that change it).
[[nodiscard]] Result<std::size_t> nextMember(std::span<const Battler> party, const Battler &fainted,
                                             const Battler &opponent, const Data &data);
// The enemy's choice of slot, drawing from the battle's generator as the game does (battle.md, "The enemy's choice").
[[nodiscard]] Result<std::uint8_t> chooseEnemy(BattleState &state, const Data &data);

// After side `side`'s Pokémon fainted with the other standing: `newcomer` in, and its ability pass's two draws
// (battle.md, Switching, Fainting), so the battle goes on. Side 1 only in a trainer battle.
[[nodiscard]] Result<void> sendIn(BattleState &state, const Battler &newcomer, std::uint8_t side = 0);
// After the trainer's Pokémon fainted: the reserve battle::nextMember picks comes in (sendIn, side 1) and leaves the
// reserves. Returns its party place.
[[nodiscard]] Result<std::uint8_t> sendInNext(BattleState &state, const Data &data);

// The balls whose catch rate is measured (battle.md, Catching).
inline constexpr std::uint16_t masterBall = 1, ultraBall = 2, greatBall = 3, pokeBall = 4;
// A status as the game's battler keeps it at +0x6C: bits 0-2 sleep's turns, then poison, burn, freeze, paralysis and
// bad poison (battle.md, Catching).
inline constexpr std::uint32_t sleepBits = 0x07, freezeBit = 0x20, otherStatusBits = 0xD8;
// The catch value (battle.md, Catching): the species' rate × the ball's rate in tenths ÷ 10, rounded down, then
// × (3 × maximum HP − 2 × HP) ÷ (3 × maximum HP), rounded down, then × 2 for sleep or freeze or × 3 ÷ 2 for the other
// statuses. 255 or more
// catches with no draw. Refused: a ball whose rate is not measured, a maximum HP of 0.
[[nodiscard]] Result<std::uint32_t> catchValue(const Battler &foe, std::uint16_t ball, std::uint8_t rate,
                                               std::uint32_t status);
// A shake passes when its draw is below this: 1048560 ÷ the integer square root, taken twice, of 16711680 ÷ the
// catch value. A Master Ball's is 0x4103 whatever the value.
[[nodiscard]] std::uint16_t shakeThreshold(std::uint32_t value);

// One turn: the enemy's choice, the turn's opening draws, both moves in order, the closing draws. A run escapes or
// fails as battle.md, Running, says; a failed run gives the enemy its move, as a switch does (Switching). A ball
// draws for its shakes (battle.md, Catching) and, when it does not catch, gives the enemy its move as a failed run
// does. The enemy's status is taken as none, as the engine plays none. Refused: running from or throwing a ball in a
// trainer battle, switching in a trainer battle, a ball at equal speeds. An item heals the fighter at once, within its
// maximum, and the turn goes on as a failed ball's (battle.md, Healing items); refused at equal speeds and with a
// speed stage.
[[nodiscard]] Result<Turn> step(BattleState &state, const TurnInput &input, const Data &data);

// Experience, effort values and level-ups for the side that beat `foe` (battle.md, Experience): the foe's yield ×
// its level / 7, then × 3 / 2 in a trainer battle and × 3 / 2 again when `traded`; the foe's effort yield while the total stays within 510; for each
// level reached, stats again from base stats, IVs, effort values and nature, HP up by as much as its maximum, and the
// moves learnt at that level into empty slots. Refused: a species or growth rate the data does not have.
// `share`: how many of the party took part and stand; each gets the experience / share, rounded down, before the
// trainer and traded factors (battle.md, Switching).
[[nodiscard]] Result<Gain> gain(Battler &winner, const Battler &foe, Kind kind, const Data &data, bool traded = false,
                                std::uint8_t share = 1);

// The move effects the turn plays: plain damage (effect 0, a power, not a status move), and the stat-stage moves
// (statChange). statLowering is Growl and Leer's kind (18, 19), the stat moves every AI flag scores.
[[nodiscard]] bool damaging(const formats::move::Move &move);
[[nodiscard]] bool statLowering(const formats::move::Move &move);

// A move whose effect only changes one stage (battle.md, Stat-stage moves): which stage, by how much, and whose.
struct StatChange {
	Stage stage = Attack;
	std::int8_t amount = 0;
	bool self = false;  // the user's own stage, else the target's
	Stage also = Hp;    // a second stage changed by the same amount (Calm Mind), or Hp for none
};
[[nodiscard]] std::optional<StatChange> statChange(const formats::move::Move &move);
// The slot a battler in Bide's turns must use: the first holding a move of effect 26 (battle.md, Bide).
[[nodiscard]] std::optional<std::uint8_t> bideSlot(const Battler &battler, const Data &data);
// Whether the type chart gives `move` no effect on `target` (battle.md, Damage).
[[nodiscard]] bool untouched(const formats::move::Move &move, const Battler &target, const formats::move::TypeTable &types);
// The speed the turn order compares: staged, then a quarter when paralysed (battle.md, Paralysis).
[[nodiscard]] std::uint32_t orderSpeed(const Battler &battler);
// Whether `battler` is fully paralysed as its move begins; draws only when it is paralysed (battle.md, Paralysis).
[[nodiscard]] bool cannotMove(Lcg &rng, const Battler &battler);
// A paralysis-chance move's draw after it hits (battle.md, Paralysis): true when it paralysed the target, and
// Synchronize paralyses `user` too. A target with a status, or knocked out, still takes the draw.
[[nodiscard]] Result<bool> chanceToParalyse(Lcg &rng, Battler &user, Battler &target, const formats::move::Move &move);
// Whether `battler` sleeps through its move: the counter falls by 1, with no draw, and at 0 it wakes and moves
// (battle.md, Sleep).
[[nodiscard]] bool sleeps(Battler &battler);
// Whether a frozen `battler` stays frozen through its move `move` (battle.md, Freeze): one draw, 1 in 5 thaws, and
// Flame Wheel, Sacred Fire and Flare Blitz thaw it whatever the draw. False for a battler not frozen, with no draw.
[[nodiscard]] bool staysFrozen(Lcg &rng, Battler &battler, const formats::move::Move &move);
// Ice Fang's freeze chance after a hit (battle.md, Freeze): one draw, made for a target knocked out too.
[[nodiscard]] Result<bool> chanceToFreeze(Lcg &rng, const Battler &user, Battler &target,
                                          const formats::move::Move &move);
// A status move's effect on `target` once it lands (battle.md, Sleep; Paralysis): false when it fails on a target
// with a status. Sleep draws its length. Refused: the abilities and types that block it, until measured.
[[nodiscard]] Result<bool> inflict(Lcg &rng, Battler &target, const formats::move::Move &move,
                                   const formats::move::TypeTable &types);
// What a drain move's user regains for `dealt` HP of damage (battle.md, Drain).
[[nodiscard]] std::uint16_t drained(const Battler &user, std::uint16_t dealt);
// A confused battler's turn as its move begins (battle.md, Confusion): the counter falls, and while it lasts a draw
// decides whether it hurts itself instead of moving. True when it did. Refused: a battler that knocks itself out.
[[nodiscard]] Result<bool> hurtsItself(Lcg &rng, Battler &battler, const formats::move::TypeTable &types);
// Confuses `target` for 2-5 turns, drawing the length (battle.md, Confusion). Refused: Own Tempo.
[[nodiscard]] Result<void> confuseTarget(Lcg &rng, Battler &target);
// A flinch-chance move's draw after it hits (battle.md, Flinching): true when the target loses its move this turn,
// if it has not moved. The draw is made for a target knocked out too.
[[nodiscard]] Result<bool> chanceToFlinch(Lcg &rng, const Battler &user, const Battler &target,
                                          const formats::move::Move &move);
// A confusion-chance move's draw after it hits (battle.md, Confusion): true when it confused the target.
[[nodiscard]] Result<bool> chanceToConfuse(Lcg &rng, const Battler &user, Battler &target, const formats::move::Move &move);
// A burn or poison chance's draw after a hit, and the status it gives (battle.md, Burn and poison).
// A stat-drop chance after a hit (battle.md, Stat drops by chance): one draw, then the stage falls by 1 unless the
// target is down, at stage 0, or kept by Keen Eye. Refused: the abilities that change or block it, until measured.
[[nodiscard]] Result<bool> chanceToLower(Lcg &rng, const Battler &user, Battler &target,
                                        const formats::move::Move &move);
[[nodiscard]] Result<bool> chanceToBurnOrPoison(Lcg &rng, Battler &user, Battler &target,
                                               const formats::move::Move &move);
// The HP poison or a burn takes at the turn's end: an eighth of the maximum, at least 1; 0 without them.
[[nodiscard]] std::uint16_t residual(const Battler &b);
// A trap's turn end (battle.md, Wrap and Bind): the counter falls by 1 and, while it is not 0, the battler loses a
// sixteenth of its maximum HP, at least 1. Returns the HP to lose. Refused: Magic Guard.
[[nodiscard]] Result<std::uint16_t> squeeze(Battler &b);
// Wrap's or Bind's hold after a hit on a standing target not already held: the length draw, r % 4 + 3.
void hold(Lcg &rng, Battler &target);
// Whether the target's ability keeps a foe from lowering `stage` (battle.md, Stat-stage moves): Keen Eye (51) its
// accuracy. Refused: abilities said to keep other stages, until measured.
[[nodiscard]] Result<bool> keptByAbility(const Battler &target, Stage stage);
// Whether the move lands for this accuracy draw (battle.md, "Accuracy and evasion"). Refused: a move without an
// accuracy, a combined stage whose ratio is not measured.
[[nodiscard]] Result<bool> hits(const Battler &attacker, const Battler &defender, const formats::move::Move &move,
                                std::uint16_t draw);
// The trainer AI's score of each of `self`'s slots against `target` (battle.md, The enemy's choice): 100 for a move,
// -1 for an empty slot, then each set flag of `flags`, lowest first, drawing the chance draws as it goes. Neither the
// four values before nor the tie-break after are drawn here. In a double battle `partner` is self's ally: flag 7's
// strongest move must beat its moves too, and `targetPartner` is the target's ally, whose HP flag 7 reads. Refused: a
// move without PP, an effect or flag not measured. `turn` is the battle's turn, 0 for the first (flag 3 reads it).
// `chanting`: Lucky Chant is on self's side; `targetLocked`: anyone's Lock-On is on the target.
[[nodiscard]] Result<std::array<int, 4>> scoreMoves(Lcg &rng, const Battler &self, const Battler &target,
                                                    std::uint32_t flags, std::uint32_t turn, const Data &data,
                                                    const Battler *partner = nullptr,
                                                    const Battler *targetPartner = nullptr, bool chanting = false,
                                                    bool targetLocked = false);

// The damage formula (battle.md, "Damage"), stages applied to the stats first. `random` is 85-100. `spread`: a
// double battle's 3/4 for a move that reaches more than one battler (battle.md, Double battles: spread moves).
[[nodiscard]] Result<std::uint16_t> damage(const Battler &attacker, const Battler &defender,
                                           const formats::move::Move &move, const formats::move::TypeTable &types,
                                           bool critical, std::uint8_t random, bool spread = false);

// A battle's start (battle.md, "The battle's start"): the generator from `seed`, then the four draws as the battle
// opens and one ability pass's two, with a draw before and after the pass when the speeds are equal, so the first
// turn's choice is the next draw.
[[nodiscard]] BattleState begin(Kind kind, const Battler &player, const Battler &enemy, std::uint32_t seed,
                                bool criticals);
// One battler as bytes, as the battle state keeps it, for a party kept beside a battle; no version or checksum of its
// own. loadBattler reads at `at` and moves it past.
inline constexpr std::size_t battlerBytes = 2 + 2 + 1 + 10 + 4 + 8 + 4 + 8 + 4 + 4 + 2 + 1 + 4 + 4 + 4 + 6 + 4 + 22;
void saveBattler(std::vector<std::uint8_t> &out, const Battler &battler);
[[nodiscard]] Result<Battler> loadBattler(std::span<const std::uint8_t> bytes, std::size_t &at);
// Versioned and checksummed; another version, or a damaged state, is refused whole.
[[nodiscard]] std::vector<std::uint8_t> save(const BattleState &state);
[[nodiscard]] Result<BattleState> load(std::span<const std::uint8_t> bytes);

}  // namespace pt::sim::battle
