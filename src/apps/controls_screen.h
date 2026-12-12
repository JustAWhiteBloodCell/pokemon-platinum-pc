#pragma once

#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/renderer.h"
#include "render/types.h"
#include "rom/rom.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <optional>
#include <string>

// The controls screen (docs/design/controls.md, The controls screen): every action with its controls, a picture of
// the pad showing the chosen action's buttons, and rebinding by pressing the new control. It changes only bindings;
// the caller stores them in controls.txt and gives them to its input::Controls.
namespace pt::apps {

// Its rows: one an action, in the actions' order, then Reset and Done.
inline constexpr std::size_t kControlsResetRow = input::kActions, kControlsDoneRow = input::kActions + 1;
inline constexpr std::size_t kControlsRows = input::kActions + 2;

struct ControlsScreen {
	input::Bindings bindings;
	std::uint8_t row = 0;
	bool waiting = false;   // the next control pressed goes to the row's action
	bool changed = false;   // bindings changed since the caller last stored them
	bool closed = false;
	std::string notice;     // what the last press did, in a line
};

[[nodiscard]] ControlsScreen openControls(const input::Bindings &bindings);

// One step: `pressed` are the actions pressed (by the screen's bindings), `control` the control pressed last, if any.
// Up and down move, wrapping; confirm on an action waits for a control, which is bound to it, taken from the action
// that had it; item clears the row's action; confirm on Reset puts back the defaults, on Done closes; cancel and the
// screen's own action close. While waiting, a control of the screen's own action stops waiting and one of quit is let
// be. A change that would leave up, down, confirm, cancel or the screen's own action with no key or no pad control
// (so no way back with one or the other) is refused, and the notice says so.
void stepControls(ControlsScreen &screen, const input::Actions &pressed, const std::optional<input::Control> &control);

// How the screen names an action ("Confirm") and a control ("A", "D pad up", "View with Menu", "Right bracket").
[[nodiscard]] std::string actionWords(input::Action action);
[[nodiscard]] std::string controlWords(const input::Control &control);
// The Options screen's hint: item's first pad control and first key, then "Controls" ("Y or Q Controls"); empty
// when item has neither.
[[nodiscard]] std::string controlsHint(const input::Bindings &bindings);

// The screen's picture, kControlsWidth x kControlsHeight: twice the DS's screen each way, shown over the whole of it.
inline constexpr std::uint32_t kControlsWidth = 512, kControlsHeight = 384;
[[nodiscard]] render::Picture controlsPicture(const formats::Font &font, const ControlsScreen &screen);

// The screen in a window's loop: the controls action opens it from anywhere; while it is open it has every press, and
// the caller's own screen waits. Changed bindings go to the caller's input::Controls at once and to `file`.
class ControlsView {
public:
	// The ROM's font (graphic/pl_font.narc member 0); no file: the bindings are kept until the game ends, not saved.
	static rom::Result<ControlsView> create(const fs::Tree &tree, std::optional<std::filesystem::path> file);
	// With the player's controls.txt (input::bindingsPath in user::configDirectory), if there is a folder for it.
	static rom::Result<ControlsView> forPlayer(const fs::Tree &tree);

	[[nodiscard]] bool open() const { return screen_.has_value(); }
	// Opens it on the controls action, or steps it if open, with the control pressed last. True while it is open:
	// the caller gives this step's presses to nothing else.
	bool step(input::Controls &controls, const input::Actions &pressed, const std::optional<input::Control> &last);
	// The screen over the whole window; it views this object until the next call.
	[[nodiscard]] rom::Result<render::Scene> scene(render::Renderer &renderer);
	[[nodiscard]] const std::optional<ControlsScreen> &screen() const { return screen_; }

private:
	ControlsView(formats::Font font, std::optional<std::filesystem::path> file);

	formats::Font font_;
	std::optional<std::filesystem::path> file_;
	std::optional<ControlsScreen> screen_;
	// The picture drawn now and the two before it, which the device may still be reading.
	std::deque<render::Texture> textures_;
	render::Picture shown_;
	std::array<render::Vertex, 4> vertices_{};
	std::array<std::uint32_t, 6> indices_{};
	std::array<render::Batch, 1> batches_{};
};

}  // namespace pt::apps
