#pragma once

// The move effects' own parts, shared by effects*.cpp and by nothing else (effects.h is the interface).

#include <array>
#include <cstdint>
#include <optional>

#include "sim/battle/ai.h"
#include "sim/battle/effects.h"

namespace pt::sim::battle {

using formats::move::Move;
using formats::move::TypeTable;

// What a handler reads and writes: one battler's move, after the before-move hooks and its PP.
struct Context {
	BattleState &state;
	std::uint8_t who;
	Choice choice;
	const Move &move;
	const Data &data;
	const std::array<std::uint8_t, 4> &speedOrder;
	Turn &turn;
	bool biding;       // a later turn of Bide
	std::uint16_t id;  // the move's number: the chosen one's, or the move Metronome called
	std::uint8_t hung = kNoBattler;  // the target whose Focus item left it 1 HP in this move (battle-moves.md, Held items)
	std::uint8_t reached = 0;  // the targets the move has struck before this one (battle-moves-2.md, Slash)
	// the move the user last used before this one (battle-moves.md, Protect and Detect)
	std::uint16_t previous = 0;
};

using Handler = Result<void> (*)(Context &);

// The battles a family is played in; a move in the others is refused before its handler (battle-moves.md, each
// move's section).
enum class Battles : std::uint8_t { Any, Singles };

// An effect family: its handler, the target fields it plays, and the battles it is played in.
struct Family {
	Handler handler;
	bool chosen = false, bothFoes = false, allOthers = false, user = false, userSide = false, field = false,
	     varies = false, ally = false, userOrAlly = false, foeSide = false, randomFoe = false;
	// its handler's accuracy draw meets a protection (battle-moves.md, Protect and Detect)
	bool aimed = false;
	Battles battles = Battles::Any;
};

// A party member that strikes with Beat Up: its place in the party, species and level.
struct Striker {
	std::uint8_t place = 0;
	std::uint16_t species = 0;
	std::uint8_t level = 0;
};

// The user's stages a damaging move's chance changes, each by `amount` (battle.md: AncientPower; Metal Claw;
// battle-moves.md, Steel Wing; Leaf Storm).
struct RaiseChance {
	Effect effect;
	std::array<Stage, 5> stages;
	std::size_t count;
	int amount = 1;
};

// The parts the effect files share (each is described where it is defined).
Result<bool> chanceToRaise(Lcg &rng, Battler &user, const Battler &target, const Move &move,
                           const RaiseChance &raise);
// Why a status move does nothing to its target by its type or ability, or Lands.
Outcome keptOff(const Battler &user, const Battler &target, const Move &move, const formats::move::TypeTable &types,
                Weather weather);
// Whether a status can take hold of `b`: not by its type, its ability (unless `pastAbility`) or Leaf Guard in sun.
bool reaches(std::uint32_t status, const Battler &b, Weather weather, bool pastAbility);
void passBack(std::uint32_t status, Battler &user, const Battler &target, Weather weather);
void synchronized(Battler &user, const Battler &target, const Move &move, Weather weather);
bool traceable(const BattleState &state, std::uint8_t battler);
std::uint16_t taken(Context &c, std::uint8_t target, std::uint32_t amount);
std::array<std::uint8_t, 2> foesOf(std::uint8_t b);
std::uint8_t aimAt(BattleState &s, std::uint8_t who, std::uint8_t chosen);
bool shielded(const Context &c, std::uint8_t target, const Move &m);
Result<bool> aimHits(Context &c, std::uint8_t target, const Move &m, bool again = false);
Result<bool> criticalHit(BattleState &s, std::uint8_t who, std::uint8_t target, const Move &move, const Data &data,
                         std::uint8_t reached = 0);
std::uint8_t randomFactor(BattleState &s);
Result<void> giveExperience(BattleState &s, const Battler &foe, const Data &data, Turn &turn);
void strike(Context &c, std::uint8_t target, std::uint16_t dealt);
Result<void> fainted(Context &c, std::uint8_t target);
void passAfterHit(Context &c);
Action actionOf(const Context &c, std::uint8_t target);
// Notes in the `actions` of the move just played what became of it and the statuses it brought, from the battlers `before` it.
void noteOutcomes(const Context &c, const std::array<Battler, 4> &before, std::span<Action> actions);
// The stage a stat-drop chance's move lowers.
Stage loweredBy(const Move &move);
// The user falls by its own move, whose last action says so.
Result<void> spent(Context &c);
// Battler `b`'s stage up or down by `amount`, as far as it goes, noted in `a` for the screen when it moves at all.
// `b` gains `amount` HP, or what it lacks: how many.
std::uint16_t healed(Battler &b, std::uint32_t amount);
bool moveStage(BattleState &s, Action &a, std::uint8_t b, Stage stage, int amount);
std::unexpected<Error> untouchable(const Context &c, std::uint8_t target);
bool guarded(const BattleState &s, std::uint8_t target);
Result<void> drainAfter(Context &c, std::uint8_t target, Action &a);
Result<void> recoil(Context &c, Action &a, std::uint16_t share);
Result<void> quarterRecoil(Context &c, std::uint8_t, Action &a);
Result<void> thirdRecoil(Context &c, std::uint8_t, Action &a);
Result<void> lowerOwnDefences(Context &c, std::uint8_t, Action &);
Result<void> wakeAfter(Context &c, std::uint8_t target, Action &);
Result<void> afterHit(Context &c, std::uint8_t target, Action &a);
Result<void> secondary(Context &c, std::uint8_t target, Action &a);
Result<void> touched(Context &c, std::uint8_t target, const Action &a);
Result<void> answered(Context &c, std::uint8_t target, const Action &a);
Result<void> touchUnmeasured(const Context &c, std::uint8_t target);
void burst(Context &c, std::uint8_t target);
bool unhurt(const Move &m, const Battler &target, const formats::move::TypeTable &types);
bool aloft(const Context &c, std::uint8_t target, const Move &m);
// Whether No Guard on either battler makes the move hit (battle.md, Abilities).
bool unguarded(const Context &c, std::uint8_t target);
Screened screenedAt(const BattleState &s, std::uint8_t target, const Move &m);
Result<void> crashed(Context &c, std::uint8_t target, Action &a, std::uint8_t random);
bool reaches(const BattleState &s, std::uint8_t who, std::uint8_t target, const Move &m);
bool spreadHit(const BattleState &s, std::uint8_t who, std::uint8_t target, const Move &m);
void breakScreens(Context &c, std::uint8_t target, const Action &a);
// Water Absorb and Volt Absorb (battle.md, Water Absorb and Volt Absorb): a hit `a` that the target's ability
// takes heals it a quarter of its HP, with no draw, and the move does nothing more. True when it did.
bool absorb(Context &c, std::uint8_t target, Action &a);
Result<void> hitOne(Context &c, std::uint8_t target);
// Whether `target`'s substitute took `damage` in its place, noted in the action (battle-moves-3.md, Substitute).
[[nodiscard]] Decoy hitSubstitute(BattleState &s, std::uint8_t target, std::uint16_t damage);
[[nodiscard]] bool struckSubstitute(Context &c, std::uint8_t target, Action &a, std::uint16_t damage);
Result<std::uint16_t> gyroBallPower(const Context &c, const Move &, std::uint8_t target);
Result<std::uint16_t> slapPower(const Context &c, const Move &m, std::uint8_t target);
Result<std::uint16_t> weightPower(const Context &c, const Move &, std::uint8_t target);
Result<std::uint16_t> revengePower(const Context &c, const Move &m, std::uint8_t target);
Result<std::uint16_t> paybackPower(const Context &c, const Move &m, std::uint8_t target);
Result<std::uint16_t> wringPower(const Context &c, const Move &, std::uint8_t target);
Result<std::uint16_t> brinePower(const Context &c, const Move &m, std::uint8_t target);
Result<std::uint16_t> assurancePower(const Context &c, const Move &m, std::uint8_t target);
Result<std::uint16_t> aloftPower(const Context &c, const Move &m, std::uint8_t target);
Result<std::uint16_t> undergroundPower(const Context &c, const Move &m, std::uint8_t target);
Result<std::uint16_t> furyPower(const Context &c, const Move &m, std::uint8_t);
Result<std::uint16_t> flailPower(const Context &c, const Move &, std::uint8_t);
Result<std::uint16_t> friendshipPower(const Context &c, const Move &m, std::uint8_t);
Result<Move> poweredAt(const Context &c, std::uint8_t target);
Result<void> playDamage(Context &c);
Result<void> playMagnitude(Context &c);
Result<void> playTriAttack(Context &c);
Result<void> playOneHit(Context &c);
Result<void> playRage(Context &c);
Result<void> playRollout(Context &c);
Result<void> playSelfdestruct(Context &c);
std::uint32_t strikes(Context &c);
Result<void> playMultiHit(Context &c);
std::vector<Striker> beatUpStrikers(const BattleState &s, std::uint8_t who);
Result<void> playBeatUp(Context &c);
Result<void> playFixed(Context &c);
Result<void> playCounter(Context &c);
Result<void> playStatus(Context &c);
Result<void> playTeeterDance(Context &c);
Result<bool> captivates(const Context &c, const Battler &foe);
Result<bool> passesGate(const Context &c, const Battler &foe);
Result<void> changeStats(Context &c, const StatChange change);
Result<void> playStat(Context &c);
Result<void> playMemento(Context &c);
Result<void> playBide(Context &c);
Result<void> playLock(Context &c);
Result<void> playForesight(Context &c);
Result<void> playMiracleEye(Context &c);
Result<void> playMagicCoat(Context &c);
Result<void> playYawn(Context &c);
Result<void> playPerishSong(Context &c);
Result<void> playMeanLook(Context &c);
Result<void> playFutureSight(Context &c);
Result<void> playImprison(Context &c);
Result<void> playUproar(Context &c);
Result<void> playRampage(Context &c);
Result<void> playMetronome(Context &c);
Result<void> playStockpile(Context &c);
void unpile(BattleState &s, std::uint8_t who);
Result<void> playSpitUp(Context &c);
Result<void> playSwallow(Context &c);
Result<void> playCopycat(Context &c);
Result<void> playAssist(Context &c);
Result<void> playMirrorMove(Context &c);
Result<void> playFollowMe(Context &c);
Result<void> playMark(Context &c);
Result<void> playMagnetRise(Context &c);
Result<void> playHaze(Context &c);
Result<void> playPsychUp(Context &c);
Result<void> playSwap(Context &c);
Result<void> playBellyDrum(Context &c);
Result<void> playNaturalGift(Context &c);
Result<void> playFocus(Context &c);
Result<void> playSafeguard(Context &c);
Result<void> playWish(Context &c);
Result<void> playCamouflage(Context &c);
Result<void> playPresent(Context &c);
Result<void> playConversion2(Context &c);
Result<void> playMist(Context &c);
Result<void> playChatter(Context &c);
Result<void> playWeather(Context &c);
Result<void> playStealthRock(Context &c);
Result<void> playToxicSpikes(Context &c);
Result<void> playSpikes(Context &c);
Result<void> playTailwind(Context &c);
Result<void> playChant(Context &c);
Result<void> playScreen(Context &c);
Result<void> playMorningSun(Context &c);
Result<void> playRest(Context &c);
bool hiddenAway(const Battler &b, const Data &data);
// Whether the move takes its user away for a turn before it strikes (kTwoTurnStrikes).
bool hides(const Move &m);
Result<void> playBounce(Context &c);
// Whether `m` charges a turn in sight of all, as SolarBeam.
bool chargesInSight(const Move &m);
Result<void> playCharging(Context &c);
Result<void> playLastResort(Context &c);
Result<void> playRoost(Context &c);
Result<void> playAcupressure(Context &c);
Result<void> playRefresh(Context &c);
Result<void> playHealBell(Context &c);
Result<void> playEmbargo(Context &c);
Result<void> playTrick(Context &c);
Result<void> playHealBlock(Context &c);
Result<void> playSubstitute(Context &c);
Result<void> playPainSplit(Context &c);
Result<void> playSnore(Context &c);
Result<void> playSketch(Context &c);
// Whether `target` is behind a substitute another battler's move meets (battle-moves.md, Substitute).
[[nodiscard]] bool behindSubstitute(const BattleState &s, std::uint8_t who, std::uint8_t target);
Result<void> playFling(Context &c);
Result<void> playRecycle(Context &c);
Result<void> playFailed(Context &c);
Result<void> playMissed(Context &c, Outcome why = Outcome::Misses);
Result<void> playDreamEater(Context &c);
Result<void> playFeint(Context &c);
Result<void> playProtect(Context &c);
Result<void> playCurse(Context &c);
Result<void> playSpite(Context &c);
Result<void> playTaunt(Context &c);
Result<void> playTorment(Context &c);
Result<void> playAttract(Context &c);
Result<void> playDestinyBond(Context &c);
Result<void> playSuckerPunch(Context &c);
Result<void> playRecharge(Context &c);
Result<void> playSwagger(Context &c);
Result<void> playGravity(Context &c);
Result<void> playMimic(Context &c);
Result<void> playSplash(Context &c);
Result<void> playCharge(Context &c);
Result<void> playEncore(Context &c);
Result<void> playDisable(Context &c);
Result<void> playHelpingHand(Context &c);
Result<void> playWorrySeed(Context &c);
Result<void> playRolePlay(Context &c);
Result<void> playLeechSeed(Context &c);
bool levelPasses(BattleState &s, const Battler &user, const Battler &foe);
Result<void> roarOut(Context &c, Action &a, std::uint8_t target);
Result<void> playRoar(Context &c);
Result<std::size_t> passedTo(Context &c, const Bench &bench);
Result<void> playBatonPass(Context &c);
Result<void> playHealingWish(Context &c);
Result<void> playGastroAcid(Context &c);
Result<void> playSnatch(Context &c);
Result<void> playGrudge(Context &c);
Result<void> playPsychoShift(Context &c);
bool grudges(const Context &c, std::uint8_t target);
void emptied(Context &c, bool grudged);
std::optional<std::uint8_t> snatcherOf(const Context &c);
Result<void> playSnatched(Context &c, std::uint8_t by);
Result<void> playUTurn(Context &c);
Result<void> playThief(Context &c);
Result<void> playTeleport(Context &c);
Result<void> play(Context &c, const Move &m);
// A move another move called (Metronome, Copycat, Assist, Mirror Move), played as `play` does; one that starts a lock
// on the user's later turns (Bide, a recharge, Rollout, Uproar, Petal Dance, a charge) is refused, as the game keeps
// the called move there and the engine's lock reads the user's slot (battle-moves.md, Metronome).
Result<void> playCalled(Context &called, const Move &m, std::uint16_t caller);
bool fits(const Family &f, const Move &m);
Result<bool> beforeMove(BattleState &s, std::uint8_t who, std::uint16_t id, const Data &data, Turn &turn);
Result<void> levitating(const BattleState &state, std::uint8_t who, const Move &m);
void noteMirrored(BattleState &state, const Turn &turn, std::size_t from, const Data &data);
Result<void> underGravity(const BattleState &state, std::uint8_t who, std::uint16_t id, const Move &m);
Result<void> playStruggle(Context &c);

const RaiseChance *raiseChanceOf(const Move &move);
const Family *familyOf(const Move &m);
// Whether `m`'s family, or its effect, is played in a double battle if `doubles`, else in a single one.
[[nodiscard]] bool playedIn(const Move &m, bool doubles);

}  // namespace pt::sim::battle
