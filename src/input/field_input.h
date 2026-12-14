#pragma once

#include "input/controls.h"
#include "sim/field.h"

// The field step's input from the actions held (docs/design/controls.md). Up is north, -z; opposite directions held
// together cancel. Which of two axes wins when both are held is the field's rule (sim::FieldInput), not this. Run is
// the DS's B held, so `run` or `cancel` held runs.
namespace pt::input {

inline sim::FieldInput fieldInput(const Actions &held) {
	const auto axis = [&](Action less, Action more) {
		return static_cast<std::int8_t>((has(held, more) ? 1 : 0) - (has(held, less) ? 1 : 0));
	};
	return {axis(Action::Left, Action::Right), axis(Action::Up, Action::Down), has(held, Action::Run) || has(held, Action::Cancel)};
}

}  // namespace pt::input
