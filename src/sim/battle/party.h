#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "sim/battle/damage.h"

// Pokémon as the game builds them, and what a battle gives or costs (battle.md, The wild Pokémon; Experience).
namespace pt::sim::battle {

// The money a lost battle costs (battle.md, Losing): the rate of the badge count (the set bits of `badges`) × 4 × the
// highest level in the party, fainted members included, at least 1; never more than `money`.
[[nodiscard]] std::uint32_t moneyLost(std::span<const Battler> party, std::uint8_t badges, std::uint32_t money,
                                      const Data &data);

// A beaten trainer's prize (battle.md, Prize money): its class's rate × 4 × the level of the last member of its party
// as the trainer data gives it.
[[nodiscard]] Result<std::uint32_t> prize(std::uint16_t trainer, const Data &data);
// Whether a battler on the player's side, a partner's too, holds an Amulet Coin, whatever keeps the item from acting.
[[nodiscard]] bool holdsCoin(const BattleState &state, const Data &data);
// What `state`'s battle pays times its prize: twice where a foe fell beside a coin, and twice again in a double battle against
// one trainer.
[[nodiscard]] std::uint32_t prizeTimes(const BattleState &state, bool twoTrainers);

// A wild Pokémon as the game builds it after the encounter's slot draw, from the field's generator (battle.md, "The
// wild Pokémon"): its nature, a personality value drawn again until it has that nature, its IVs, then one more draw;
// stats from base stats, IVs and nature with no effort values, full HP, the last four moves it learns by its level;
// the ability by abilityOf.
[[nodiscard]] Result<Battler> wildPokemon(Lcg &field, std::uint16_t species, std::uint8_t level, const Data &data);

// A Pokémon a script gives (script-commands/100-199.md, Command 150), from four draws of the field's
// generator: the personality value's low and high halves, then the IVs' two 15-bit words; the rest as
// wildPokemon builds it.
[[nodiscard]] Result<Battler> givenPokemon(Lcg &field, std::uint16_t species, std::uint8_t level, const Data &data);

// A Pokémon of a fixed personality and IVs, as an in-game trade builds it (trade.md, The swap); the rest as wildPokemon
// builds it.
[[nodiscard]] Result<Battler> fixedPokemon(std::uint16_t species, std::uint8_t level, std::uint32_t personality,
                                           std::uint32_t ivs, const Data &data);

// Its maximum HP is 1 at any level (evolution.md, The copy).
inline constexpr std::uint16_t kShedinja = 292;

// Stats from base stats, IVs, effort values, level and nature (personality mod 25) (battle.md, The wild Pokémon and
// Experience). The base stats are kept in the order HP, attack, defence, speed, special attack, special defence, as
// the IVs.
void setStats(Battler &b, const formats::SpeciesRecord &record);

// Whether a Pokémon of this personality is shiny to the trainer of this id: the four halves xor to under 8
// (docs/design/battle-view.md, Colours).
[[nodiscard]] bool isShiny(std::uint32_t personality, std::uint32_t trainerId);

// The species' second ability when it has one and the personality is odd, else its first (battle.md, Running).
[[nodiscard]] std::uint8_t abilityOf(const formats::SpeciesRecord &species, std::uint32_t personality);

// A trainer's party as the game builds it (trainers.md, "Building a trainer's Pokémon"): for each member, a generator
// seeded with difficulty + level + species + the trainer's number gives, at its class-number-th draw, the personality's
// bits 8-23, and bits 0-7 are 0x78 for a female class and 0x88 otherwise; every IV is difficulty × 31 / 255; stats as a
// wild Pokémon's with the nature personality mod 25; moves the party's, or else the last four learnt by the level.
// The ability by abilityOf.
// Refused: a form, a non-zero byte 1. A held item is kept.
[[nodiscard]] Result<std::vector<Battler>> trainerParty(std::uint16_t trainer, const Data &data);

// Balls the rules name (battle.md, Catching); the last is the highest ball's item.
inline constexpr std::uint16_t kMasterBall = 1, kUltraBall = 2, kGreatBall = 3, kPokeBall = 4, kLuxuryBall = 11,
							   kHealBall = 14, kLastBall = 16;
inline constexpr std::uint16_t kSafariBall = 5;  // the Great Marsh's (battle.md, The Great Marsh's battle)

// The catch value (battle.md, Catching): the species' rate × the ball's factor in tenths (balls.h) ÷ 10, rounded down, then
// × (3 × maximum HP − 2 × HP) ÷ (3 × maximum HP), rounded down, then × 2 for sleep or freeze or × 3 ÷ 2 for the other
// statuses. 255 or more catches with no draw. Refused: a maximum HP of 0.
[[nodiscard]] Result<std::uint32_t> catchValue(const Battler &foe, std::uint32_t tenths, std::uint32_t rate,
                                               std::uint32_t status);

// A shake passes when its draw is below this: 1048560 ÷ the integer square root, taken twice, of 16711680 ÷ the
// catch value. A Master Ball's is 0x4103 whatever the value.
[[nodiscard]] std::uint16_t shakeThreshold(std::uint32_t value);

// Friendship's steps by band, below 100, 100 to 199, 200 and up (battle.md, Friendship): a level-up in battle; a
// faint; a faint with the foe at least kFaintGap levels above.
inline constexpr std::array<int, 3> kLevelUpFriendship{5, 3, 2}, kFaintFriendship{-1, -1, -1},
	kFaintAboveFriendship{-5, -5, -10};
inline constexpr unsigned kFaintGap = 30;
// The start of a battle against a trainer of one of these classes raises every party member's friendship by
// kLeaderFriendship (battle.md, Friendship).
inline constexpr std::array<std::uint8_t, 13> kLeaderClasses{62, 64, 65, 66, 67, 68, 69, 74, 75, 76, 77, 78, 79};
inline constexpr std::array<int, 3> kLeaderFriendship{3, 2, 1};
// Friendship after a change of `steps` by its band, within 0 and 255.
[[nodiscard]] std::uint8_t befriended(std::uint8_t friendship, const std::array<int, 3> &steps);
// `member`'s friendship after a rise of `steps` by its band at `place`: a step above 0 gains 1 in a Luxury Ball and 1
// where its egg was had (battle.md, Friendship).
[[nodiscard]] std::uint8_t raised(const Battler &member, const std::array<int, 3> &steps, std::uint8_t place);

// Who shares a foe's experience (battle.md, Experience shared): the members that were out against it and stand, and
// those that hold an Exp. Share and stand. With one held, each group splits half of it, else the first splits all.
inline constexpr std::uint8_t kTopLevel = 100;  // where experience ends
struct GainTerms {
	std::uint8_t out = 1, holders = 0;
	bool wasOut = true;  // the winner is of the first group; its own item says whether it is of the second
	bool traded = false;
	std::uint8_t place = 0;  // the battle's (BattleState::place), for the friendship
};
// Whether `member` gains from a won battle: it stands below level 100, and was out or holds an Exp. Share.
[[nodiscard]] bool gains(const Battler &member, bool wasOut, const Data &data);

// Experience, effort values and level-ups for the side that beat `foe` (battle.md, Experience): the foe's yield ×
// its level / 7, split by `terms`, then × 3 / 2 each for a held Lucky Egg, a trainer battle and a Pokémon of another
// trainer; the foe's effort yield while
// the total stays within 510; for each level reached, stats again from base stats, IVs, effort values and nature,
// HP up by as much as its maximum, the friendship up by its band (kLevelUpFriendship), and the moves learnt at that
// level into empty slots. Refused: a species or growth rate the data does not have.
// A move that finds four known is not learnt, nor any after it: Gain::waits says where learnMoves goes on.
[[nodiscard]] Result<Gain> gain(Battler &winner, const Battler &foe, Kind kind, const Data &data, const GainTerms &terms = {});

// Items found after a won battle (battle.md, Items found after a battle), by the battle's generator: each member in order
// that is no egg and holds nothing may find one if its ability is Pickup or Honey Gather, fallen or not.
inline constexpr std::uint16_t kHoney = 94;
void findItems(std::span<Battler> party, Lcg &rng, const Data &data);

// Goes through `b`'s learnset from `from` to the end of its level, level by level and each in the learnset's order
// (battle.md, Experience): a known move is passed over, one with an empty slot is learnt, into `learnt`, and one that
// finds four known ends it: its place is returned. Refused: a species with no learnset or a move the data does not have.
[[nodiscard]] Result<std::optional<LearnPlace>> learnMoves(Battler &b, LearnPlace from, const Data &data,
                                                           std::vector<Learnt> &learnt);
// The move at `place`, for which learnMoves found four known, takes `slot` at full PP, or is given up with none; then
// learnMoves goes on after it. Refused, and `b` unchanged: a place with no move, a slot past the fourth.
[[nodiscard]] Result<std::optional<LearnPlace>> answerMove(Battler &b, LearnPlace place, std::optional<std::uint8_t> slot,
                                                           const Data &data, std::vector<Learnt> &learnt);
// One level from an item (items.md, Party use): the experience that level begins with, the stats again, HP up by as
// much as its maximum, for a fainted one too, and the level's moves as by gain. Refused, and `b` unchanged: at
// kTopLevel, a species or growth rate the data does not have.
[[nodiscard]] Result<Gain> levelUp(Battler &b, const Data &data);

}  // namespace pt::sim::battle
