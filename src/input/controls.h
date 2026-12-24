#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// What the player does, and what they press to do it (docs/design/pc.md R3, docs/design/controls.md). The game's
// buttons have no fixed meaning here: keys, mouse buttons and gamepad controls are bound to actions, and the step's
// input is made from the actions held. Nothing here knows SDL: the platform names what was pressed.
namespace pt::input {

struct Error {
	std::string message;
};
template <typename T> using Result = std::expected<T, Error>;

enum class Action : std::uint8_t {
	// The game's: what the player does in it.
	Up,
	Down,
	Left,
	Right,
	Confirm,  // talk, choose, the DS's A
	Cancel,   // back out, the DS's B
	Run,      // held while moving
	Menu,     // the field menu, the DS's X
	Item,     // the registered item, the DS's Y
	L,        // the DS's L: page through lists, the PC's boxes
	R,        // the DS's R
	Select,   // the DS's Select: move or register in the party and the bag
	Start,    // the DS's Start, which the field leaves alone unless the game's option START = X is on
	// The engine's: what the PC version adds (pc.md R1, R2, R5).
	Faster,
	Slower,
	Screens,  // one screen or both
	Mode,     // Accurate or Enhanced
	Drain,    // the HP bar's drain: the game's or fast (pc.md R5)
	Save,     // save the state
	Load,     // load it back
	Quit,
	Fullscreen,  // the window fills the display, or not
	Controls,    // the controls screen: every action's controls, and rebinding them
	// The PC interface's (controls.md, The PC interface): a battle's first to fourth move, at once.
	Move1,
	Move2,
	Move3,
	Move4,
	Watch,      // the Pokétch's panel: shown, given focus, hidden (poketch.md, The panel)
	WatchNext,  // its next app
	WatchBack,  // its previous app
	Rewind,     // the time machine: back in play (time-machine.md)
};
inline constexpr std::size_t kActions = 31;

// The name used in the bindings file: "up", "confirm", "faster".
std::string_view nameOf(Action action);
std::optional<Action> actionNamed(std::string_view name);

// Something the player presses. Keys by SDL's name of the key's place on a US layout ("Z", "Left", "Space"); mouse
// buttons "left", "middle", "right", "x1", "x2"; gamepad buttons by place ("south", "east", "west", "north", "start",
// "back", "leftshoulder", "rightshoulder", "leftstick", "rightstick", "dpup", "dpdown", "dpleft", "dpright"); gamepad
// axes ("leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger") with the direction that counts. A gamepad
// button pressed while "back" is held is its own control, "back+NAME" ("back+start"): back is the pad's modifier, so
// a pad with no F keys reaches the engine's actions, and the button alone keeps its own action. "back" alone is
// pressed when it is let go with no chord made while it was held.
struct Control {
	enum class Device : std::uint8_t { Key, Mouse, Pad, Axis };
	Device device = Device::Key;
	std::string name;
	std::int8_t direction = 0;  // axes only: -1 or 1
	auto operator<=>(const Control &) const = default;
};

// As in the bindings file: "key:Z", "mouse:left", "pad:south", "axis:leftx-", "axis:lefttrigger+".
std::string text(const Control &control);
Result<Control> parseControl(std::string_view text);

// Which controls do each action. A control does one action at most, so no press means two things.
class Bindings {
public:
	// Keyboard and gamepad, as docs/design/controls.md lists them.
	static Bindings defaults();

	// Binds the control to the action, taking it from the action that had it, which is returned.
	std::optional<Action> bind(Action action, const Control &control);
	// Takes the control from whatever action has it; false if none did.
	bool unbind(const Control &control);
	const std::vector<Control> &controls(Action action) const { return byAction_[static_cast<std::size_t>(action)]; }
	std::optional<Action> actionOf(const Control &control) const;

	// The bindings file: one line an action, "action = control, control", in the actions' order; '#' starts a comment.
	std::string save() const;
	// A file that does not parse is refused whole, with the line that is wrong. An action it names has the controls
	// it lists, none if none; an action it does not name (a file older than the action) has its default controls,
	// less those the file binds to another action.
	static Result<Bindings> parse(std::string_view text);

	bool operator==(const Bindings &) const = default;

private:
	std::array<std::vector<Control>, kActions> byAction_;
};

// The bindings file in the player's configuration folder (user::configDirectory).
std::filesystem::path bindingsPath(const std::filesystem::path &configFolder);
// The player's bindings: the defaults when there is no file yet; an error when the file cannot be read or parsed.
Result<Bindings> loadBindings(const std::filesystem::path &path);
// Written beside its place and renamed into it, so a cut-off write leaves the old file.
Result<void> storeBindings(const std::filesystem::path &path, const Bindings &bindings);

using Actions = std::bitset<kActions>;
inline bool has(const Actions &actions, Action action) { return actions.test(static_cast<std::size_t>(action)); }

// Where the mouse is over the picture shown, and whether its left button went down since the last step
// (controls.md, The PC interface). Not an action: it is not bound, and the left button keeps its own bindings.
struct Pointer {
	// Across the letterboxed picture and down it, each from 0 to 1; none outside it or with the window not focused.
	std::optional<std::array<float, 2>> at;
	bool moved = false;    // the mouse moved since the last step
	bool clicked = false;  // over the picture
	bool held = false;     // the left button is down, over the picture

	bool operator==(const Pointer &) const = default;
};

// What the platform says happened to a control: a button pressed (1) or let go (0), or an axis's new position, -1 to 1.
struct Change {
	Control control;  // direction 0 for an axis: the change is for both of its directions
	float value = 0;
};

// The controls held now, and so the actions held. Fed changes as they come, read once a step.
class Controls {
public:
	explicit Controls(Bindings bindings) : bindings_(std::move(bindings)) {}

	void apply(const Change &change);
	// Lets go of everything: the window lost focus, and the presses that end while it is away are never seen.
	void releaseAll();

	// The actions held now.
	Actions held() const;
	// The actions pressed since the last call, held or not now: a press shorter than a step still counts once.
	Actions takePressed();
	// The control last pressed since the last call, bound or not (the controls screen's new control).
	std::optional<Control> takeLastPressed();

	const Bindings &bindings() const { return bindings_; }
	void setBindings(Bindings bindings);

	// How far an axis must lean to count as pressed.
	static constexpr float kDeadZone = 0.5f;
	// The gamepad button that makes the others' chords (Control).
	static constexpr std::string_view kModifier = "back";

private:
	bool down(const Control &control) const;

	Bindings bindings_;
	std::vector<std::pair<Control, float>> values_;  // buttons held, and axes, by control; small, so searched in order
	Actions pressed_;
	std::optional<Control> lastPressed_;
	bool chorded_ = false;  // a chord was made while the modifier is held
};

}  // namespace pt::input
