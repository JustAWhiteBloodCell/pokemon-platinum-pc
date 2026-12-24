#pragma once

#include <functional>
#include <memory>
#include <string>

#include "sim/battle/data.h"
#include "sim/battle/state.h"

// Playing on where a rule is not measured (docs/design/battle-engine.md, Playing on). Without it such a turn is
// refused, as the tests, the recorded battles and pt_story need; with it the turn goes on by the nearest rule the
// engine has, so that no choice leaves the player in a battle that cannot go on. Not the game's rule: each use is told
// to `note`. It reads nothing but the battle, so the same state and choices still give the same turn.
namespace pt::sim::battle {

struct PlayOn {
	std::shared_ptr<const Data> plain;  // the data with no move effect and no held item; none in the plain data itself
	std::function<void(const std::string &)> note;  // told of each rule passed over
};

// Turns playing on in `data`, for good; `note` may be empty.
void playOnIn(Data &data, std::function<void(const std::string &)> note);

// A rule not measured: an error with `message`, or with playing on nothing, noted, and the caller goes on.
[[nodiscard]] Result<void> unmeasured(const Data &data, std::string message);
// Whether play goes on past `error`, noted.
[[nodiscard]] bool past(const Data &data, const Error &error);

// A part of a turn by the rules, or with playing on by the first of these that is not refused: the rules; with
// Data::plain; then with no ability either; then `least`, from the state as it was. `freed` first drops what the plain
// data cannot play.
using Part = std::function<Result<void>(const Data &)>;
[[nodiscard]] Result<void> orLess(BattleState &state, Turn &turn, const Data &data, const Part &part,
                                  const std::function<void()> &freed, const std::function<void()> &least);

}  // namespace pt::sim::battle
