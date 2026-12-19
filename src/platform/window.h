#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "input/controls.h"
#include "render/renderer.h"

struct SDL_Gamepad;
struct SDL_Joystick;

namespace pt::platform {

using render::Error;
using render::Extent;

class Presenter;

// What the player did, as the window saw it.
struct Event {
	enum class Kind { Quit, KeyDown, KeyUp, MouseDown, MouseUp, PadDown, PadUp, PadAxis, FocusLost, Text };
	Kind kind = Kind::Quit;
	// What changed. Keys: SDL's name of the key's place, as the US layout has it ("Tab", "F2", "]"). Mouse buttons,
	// gamepad buttons and axes: the names input::Control uses ("left", "south", "leftx"). Every gamepad counts as one.
	// Text: what was typed, in UTF-8, while text input is on.
	std::string key;
	bool repeat = false;  // a key held down that says so again
	float value = 0;      // an axis's position, -1 to 1
};

// What the event does to the controls (docs/design/controls.md): none for repeats, quitting and focus.
[[nodiscard]] std::optional<input::Change> change(const Event &event);

// An SDL3 window that shows a renderer's picture, letterboxed. Platform is the only module that uses SDL.
class Window {
	// A key only the class can make: its factory constructs through make_unique, which needs a public constructor.
	struct Made {
		explicit Made() = default;
	};

public:
	explicit Window(Made);
	// With the graphics interface asked for; Automatic is what render::choose picks.
	[[nodiscard]] static std::expected<std::unique_ptr<Window>, Error> create(const char *title, Extent size,
																			   render::Api api);
	Window(const Window &) = delete;
	Window &operator=(const Window &) = delete;
	~Window();

	const render::Device &device() const;

	// Shows what the renderer drew last, letterboxed to its shape. Waits for the display if the driver does. A frame
	// that cannot be shown (minimized, resizing) is skipped.
	[[nodiscard]] std::expected<void, Error> present(render::Renderer &renderer);
	void setTitle(const std::string &title);
	// The window fills its display, or goes back to a window.
	void toggleFullscreen();
	// Whether typing gives Text events as well as keys, with the system's keyboard layout and input methods.
	void setTextInput(bool on);
	// What happened since the last call.
	[[nodiscard]] std::vector<Event> events();
	// Where the mouse is over the picture shown last, and whether its left button went down since the last call
	// (input::Pointer; controls.md, The PC interface). Call after events().
	[[nodiscard]] input::Pointer pointer();
	// For checking a gamepad alone (pt_play --pad): a virtual gamepad that SDL announces as any other, whose button
	// `button` (input::Control's name, "south") is held from the `first`th call of events() to the `last`th. Refused
	// without the gamepad subsystem or a button of that name.
	struct PadPress {
		std::uint64_t first = 0, last = 0;
		std::string button;
	};
	[[nodiscard]] std::expected<void, Error> playPad(std::vector<PadPress> presses);
	[[nodiscard]] std::uint64_t polls() const { return polls_; }
	// Nanoseconds since some point, only ever growing: for pacing what is shown, never read by the simulation.
	[[nodiscard]] static std::uint64_t now();

private:
	struct CloseGamepad {
		void operator()(SDL_Gamepad *gamepad) const;
	};
	std::unique_ptr<Presenter> presenter_;
	std::vector<std::unique_ptr<SDL_Gamepad, CloseGamepad>> gamepads_;  // every one plugged in
	bool hasGamepads_ = false;  // the gamepad subsystem started
	struct CloseJoystick {
		void operator()(SDL_Joystick *joystick) const;
	};
	std::unique_ptr<SDL_Joystick, CloseJoystick> virtualPad_;  // playPad's
	std::vector<std::pair<PadPress, int>> padPresses_;  // with each one's SDL button
	std::uint64_t polls_ = 0;  // calls of events()
	Extent shown_{};  // the picture presented last
	std::optional<std::array<float, 2>> mouse_;  // in the window's coordinates, while it is over the window
	bool moved_ = false;    // the mouse moved since the last pointer()
	bool clicked_ = false;  // the left button went down since the last pointer()
	bool held_ = false;     // the left button is down
};

// The largest centered rectangle with the picture's shape that fits in outer.
struct Rect {
	std::int32_t x, y, width, height;
	bool operator==(const Rect &) const = default;
};
[[nodiscard]] Rect letterbox(Extent outer, Extent picture);

}  // namespace pt::platform
