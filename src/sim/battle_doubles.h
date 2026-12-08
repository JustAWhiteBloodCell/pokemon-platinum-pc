#pragma once

#include "sim/battle.h"

// The double battle's names the apps use, until they take the engine's own (docs/design/battle-engine.md, One engine).
namespace pt::sim::battle::doubles {

using DoubleState = BattleState;
using battle::Action;
using battle::aimed;
using battle::Choice;
using battle::load;
using battle::played;
using battle::replace;
using battle::save;
using battle::step;
using battle::Turn;

}  // namespace pt::sim::battle::doubles
