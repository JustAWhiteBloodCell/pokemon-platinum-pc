#pragma once

// The turn's own parts, shared by turn*.cpp and by nothing else (turn.h is the interface).

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "sim/battle/play_on.h"
#include "sim/battle/turn.h"

namespace pt::sim::battle {

using formats::move::Move;

// By battler: the reserve a trainer's switch-out check brings in for it, in place of a move (battle-doubles.md, Multi
// battles: the switch-out check).
using TrainerSwaps = std::array<std::optional<std::size_t>, 4>;

// The parts the files share (each is described where it is defined).
void opening(BattleState &state);
void openAction(BattleState &state, HoldTable holds);
bool faintEnds(BattleState &state);
Result<void> acts(BattleState &state, std::uint8_t who, const Choice &choice, const Data &data,
                  const std::array<std::uint8_t, 4> &order, Turn &turn);
std::uint8_t playerSlot(const BattleState &s, std::uint8_t b, std::uint8_t slot, const Data &data);
bool sideOut(const BattleState &state);
bool battleEnds(const BattleState &state);
bool anyAllowed(const BattleState &s, std::uint8_t b, const Data &data);
std::uint8_t allowed(const BattleState &s, std::uint8_t b, const Choice &c, const Data &data);
void moveAtNothing(BattleState &state, std::uint8_t who, const Choice &choice, Turn &turn);
Result<void> alone(BattleState &state, std::uint8_t who, std::uint8_t slot, const Data &data, Turn &turn);
Result<void> playable(const Battler &b, const Data &data, bool doubles);
std::uint8_t lockedTarget(const BattleState &s, std::uint8_t who);
Result<const Move *> checked(const BattleState &s, std::uint8_t b, const Choice &c, const Data &data);
// What a battler does in a turn. Only two that do the same are compared by speed (battle.md, Both sides' actions).
enum class Act : std::uint8_t { Move, Item, Switch };
std::array<std::uint8_t, 4> sortForTurn(BattleState &state, const std::array<int, 4> &priority,
                                        const std::array<Act, 4> &acts, HoldTable holds);
// A ball's throw: the item, and the foe's catch value for it.
struct BallThrown {
	std::uint16_t item = 0;
	std::uint32_t value = 0;
};
// What the player's battlers do in a double battle in place of a move; a run and a ball are battler 0's.
struct PlayerActs {
	std::array<std::optional<Battler>, 2> swaps{};
	std::array<bool, 2> uses{};
	bool run = false;
	std::optional<BallThrown> ball{};
};
// Such an action at its place in the turn; false once it ended the battle.
// The foes' Pursuit at `leaver` as it goes out in a double battle (battle-doubles.md, A switch by choice): each foe of it
// that has yet to use the one it chose. They do not act again: `pursued`.
Result<void> pursueLeaver(BattleState &state, std::uint8_t leaver, const std::array<Choice, 4> &choice, const Data &data, Turn &turn,
                          std::array<bool, 4> &pursued);
// What lies on `battler`'s side meets it as it comes in: Stealth Rock, then Toxic Spikes.
// `mayFall`: what follows a fall to the rocks at this way in is measured (battle-moves-3.md, Onto what lies on a side).
Result<void> landOn(BattleState &state, std::uint8_t battler, const Data &data, bool mayFall = false);
[[nodiscard]] Result<bool> playInstead(BattleState &state, std::uint8_t who, const PlayerActs &instead, const Data &data, Turn &turn);
// An item's foe pick in a double battle, or a ball's: a draw with one foe standing too, and nothing reads the foe
// (battle-doubles.md, Items from the bag).
inline void itemPick(BattleState &state) {
	if (state.count != kSides) {
		state.rng.next();
	}
}
[[nodiscard]] bool actsForMove(const PlayerActs &instead, std::uint8_t battler);
Turn::Throw shaken(BattleState &state, const BallThrown &ball);
Result<void> fight(BattleState &state, const std::array<Choice, 4> &choice, const Data &data, Turn &turn,
                   const PlayerActs &instead = {}, const TrainerSwaps &trainerSwaps = {});
// Whether battler `b` must stay in, and no Shed Shell lets it go.
bool staysIn(const BattleState &state, std::uint8_t b, const Data &data);
bool getsAway(BattleState &state, const Data &data);
void comeIn(BattleState &state, std::uint8_t battler, const Battler &member, const Data &data);
// The member that takes `battler`'s place in this turn, or none.
const Battler *swapOf(const std::array<std::optional<Battler>, 2> &swaps, std::uint8_t battler);
Result<void> admittedRun(const BattleState &state, const Data &data);
Result<std::optional<BallThrown>> admittedItems(const BattleState &state, const TurnInput &input, const Data &data);
Result<void> admittedSwaps(const BattleState &state, const TurnInput &input, const Data &data);
Result<std::uint32_t> admitted(const BattleState &state, const TurnInput &input, const Data &data);
Result<Turn> stepSingle(BattleState &state, const TurnInput &input, const Data &data);
Result<Turn> stepDouble(BattleState &state, const TurnInput &input, const Data &data);
Result<void> weatherStep(BattleState &state, const Data &data, Turn &turn);
void uproarStep(BattleState &state, Turn &turn);
Result<void> rampageStep(BattleState &state, const Data &data, const Turn &turn);
Result<void> drowsyStep(BattleState &state, const Data &data);
Result<void> sapped(BattleState &state, std::uint8_t b, const Data &data, Turn &turn);
Result<void> endOfTurn(BattleState &state, const Data &data, Turn &turn, const std::array<std::uint8_t, 4> &order);
Result<void> closeTurn(BattleState &state, const Data &data, Turn &turn);
Result<void> closeFallen(BattleState &state, const Data &data, Turn &turn);
Result<void> giveGains(BattleState &state, Turn &turn);
// What each step ends with, in a battle over or not: the input's function goes, and Roost's Flying type comes back
// (battle-moves.md, Roost).
void stepEnds(BattleState &state, Turn &turn);
Result<std::uint8_t> chooseRoamer(BattleState &state, const Data &data);
bool flees(const BattleState &state, std::uint8_t who);
bool leaves(BattleState &state);
Result<Turn> run(BattleState &state, std::uint8_t enemySlot, const Data &data, Turn turn);
Result<Turn> enemyAlone(BattleState &state, BattleState next, std::uint8_t enemySlot, const Data &data,
                        Turn turn);
Result<std::uint32_t> throwable(const BattleState &state, std::uint16_t ball, const ThrowAt &at, const Data &data);
Result<Turn> thrown(BattleState &state, std::uint16_t ball, std::uint32_t value, std::uint8_t enemySlot,
                    const Data &data, Turn turn);
Result<Turn> trainerUsed(BattleState &state, std::uint16_t item, std::uint8_t playerSlot, const Data &data,
                         Turn turn);
Result<Turn> healed(BattleState &state, const TurnInput &input, std::uint8_t enemySlot, const Data &data,
                    Turn turn);
Result<Turn> switched(BattleState &state, const Battler &newcomer, std::uint8_t enemySlot, const Data &data,
                      Turn turn);
Result<Turn> bothAct(BattleState &state, const TurnInput &input, std::optional<std::size_t> enemySwitch,
                     std::optional<std::uint16_t> enemyItem, const Data &data, Turn turn);
Result<Turn> enemySwitched(BattleState &state, std::size_t index, std::uint8_t playerSlot, const Data &data,
                           Turn turn);
void enter(BattleState &state, const Battler &newcomer, std::uint8_t side, const Data &data);
std::uint32_t marshShare(std::uint32_t rate, std::uint8_t byte);
void moveByte(BattleState &s, std::uint8_t BattleState::*byte, int step);
Result<Turn> stepMarsh(BattleState &state, const TurnInput &input, const Data &data);



}  // namespace pt::sim::battle
