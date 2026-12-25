#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "input/controls.h"
#include "render/types.h"
#include "script/state.h"
#include "sim/field.h"

// The mouse on a script's prompts (controls.md, Text and choices): the YES/NO menu 62 shows, the choice menus and
// lists of 64-72, and a message waiting for A. The game draws all of them on the upper screen, which is the picture
// beside the field (tools/harness/lower_screen_prompts.py), so the mouse works on them where they are drawn. A
// script's cursor moves only on a direction pressed, so the pointer gives the field's step the presses the keys
// would: toward the row under it, one every other step so each is a new press, then A where a click asked for it.
namespace pt::apps {

// Where a script's menu was last drawn: its picture's top-left corner and size, the frame a tile around the window,
// and the first of a list's rows shown.
struct ScriptMenuPlace {
	std::array<std::int32_t, 2> at{};
	render::Extent extent{};
	std::size_t top = 0;
};

// The option of `menu` drawn under the pointer, if any: rows 16 pixels from a tile under the window's top, columns
// filled down first and as wide as the window shares out.
[[nodiscard]] std::optional<std::uint8_t> scriptOptionAt(const script::Menu &menu, const ScriptMenuPlace &place,
														 const input::Pointer &pointer);

class ScriptPointer {
public:
	// Once a picture: what the pointer asks for, by the prompt shown. Moving over a row aims the cursor there, a click
	// also asks for A once it is there; a click while a message is open and no menu is asks for A.
	void point(const script::ScriptState &scripts, const ScriptMenuPlace &place, const input::Pointer &pointer);
	// Each step: the direction toward the aim in `input`, and `confirm` where A is due. A direction from the keys
	// drops the aim.
	void step(const script::ScriptState &scripts, sim::FieldInput &input, bool &confirm);
	// Nothing asked for is still to be done.
	[[nodiscard]] bool idle() const { return !aim_ && !confirm_ && !pressedLast_; }

private:
	std::optional<std::uint8_t> aim_;
	bool confirm_ = false;
	bool pressedLast_ = false;  // the last step pressed a direction: this one lets it go
};

}  // namespace pt::apps
