// Actions and bindings: the defaults, rebinding, the bindings file and its errors, held and pressed actions from the
// platform's changes, and the field step's input made from them.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>
#include <unistd.h>

#include "input/controls.h"
#include "input/field_input.h"
#include "platform/window.h"

using namespace pt;
using input::Action;
using input::Control;
using Device = input::Control::Device;

namespace {

int failures = 0;

void check(bool ok, const char *what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what);
		++failures;
	}
}

Control key(const char *name) { return {Device::Key, name, 0}; }
input::Change press(Control control, float value = 1) { return {std::move(control), value}; }

bool errorHas(const input::Result<input::Bindings> &result, const char *text) {
	return !result && result.error().message.find(text) != std::string::npos;
}

void defaults() {
	const auto b = input::Bindings::defaults();
	for (std::size_t i = 0; i < input::kActions; ++i) {
		const auto action = static_cast<Action>(i);
		check(!b.controls(action).empty(), "every action has a default control");
		check(input::actionNamed(input::nameOf(action)) == action, "action names round-trip");
		for (const Control &c : b.controls(action)) {
			check(b.actionOf(c) == action, "a default control does one action");
		}
	}
	check(b.actionOf(key("Z")) == Action::Confirm, "Z confirms");
	// Every action from a pad alone (run as cancel held, as the DS's B held), and the engine's from a keyboard without
	// its F row.
	check(b.controls(Action::Run).size() == 1 && b.actionOf({Device::Pad, "west", 0}) == Action::Menu,
		  "the pad runs with cancel held, and west is the menu");
	for (std::size_t i = 0; i < input::kActions; ++i) {
		// Run is cancel held on the pad; the move keys are the keyboard's way to what the pad does in the menu
		// (controls.md, The PC interface).
		const auto action = static_cast<Action>(i);
		if (action == Action::Run || (action >= Action::Move1 && action <= Action::Move4)) {
			continue;
		}
		const auto &cs = b.controls(static_cast<Action>(i));
		check(std::ranges::any_of(cs, [](const Control &c) { return c.device != Device::Key && c.device != Device::Mouse; }),
		      "every action has a gamepad control");
	}
	for (const Action a : {Action::Screens, Action::Mode, Action::Drain}) {
		check(std::ranges::any_of(b.controls(a), [](const Control &c) {
			return c.device == Device::Key && !(c.name.size() > 1 && c.name[0] == 'F');
		}), "screens, mode and drain have a key outside the F row");
	}
	check(b.actionOf({Device::Axis, "lefty", -1}) == Action::Up, "the left stick up is up");
	check(!input::actionNamed("jump"), "no action named jump");
}

void controlsText() {
	for (const char *t : {"key:Z", "key:Left Shift", "key:,", "mouse:left", "pad:south", "pad:back+start", "axis:leftx-",
						  "axis:lefttrigger+"}) {
		const auto c = input::parseControl(t);
		check(c && input::text(*c) == t, t);
	}
	for (const char *t : {"", "Z", "key:", "mouse:wheel", "pad:select", "pad:back+back", "pad:start+south", "pad:back+", "axis:leftx", "axis:leftz+", "tv:on"}) {
		check(!input::parseControl(t), "a bad control is refused");
	}
}

void rebinding() {
	auto b = input::Bindings::defaults();
	check(b.bind(Action::Cancel, key("Z")) == Action::Confirm, "binding Z to cancel takes it from confirm");
	check(b.actionOf(key("Z")) == Action::Cancel, "Z cancels now");
	check(!b.bind(Action::Cancel, key("Z")), "binding it again changes nothing");
	check(b.unbind(key("Z")) && !b.actionOf(key("Z")), "unbind");
	check(!b.unbind(key("Z")), "unbinding a free control says so");
}

void file() {
	auto b = input::Bindings::defaults();
	b.bind(Action::Menu, key(","));
	const auto parsed = input::Bindings::parse(b.save());
	check(parsed && *parsed == b, "save and parse round-trip, a key named ',' too");

	const auto partial = input::Bindings::parse("# mine\n\nconfirm = key:J\n");
	check(partial && partial->controls(Action::Confirm).size() == 1 &&
	      partial->controls(Action::Cancel) == input::Bindings::defaults().controls(Action::Cancel),
	      "an action named has what it lists; one not named its defaults");
	// A file from before drain and fullscreen: those take their defaults, less a control the file gave another.
	auto old = input::Bindings::defaults();
	for (const Action a : {Action::Drain, Action::Fullscreen}) {
		for (const Control &c : std::vector<Control>(old.controls(a))) {
			old.unbind(c);
		}
	}
	old.bind(Action::Menu, key("H"));
	std::string text;
	for (std::string_view line : std::views::split(old.save(), '\n') | std::views::transform([](auto r) {
			 return std::string_view(r.begin(), r.end());
		 })) {
		if (!line.starts_with("drain") && !line.starts_with("fullscreen")) {
			text += std::string(line) + "\n";
		}
	}
	const auto older = input::Bindings::parse(text);
	check(older && older->actionOf(key("F4")) == Action::Drain && older->actionOf(key("H")) == Action::Menu &&
	      older->actionOf(key("F11")) == Action::Fullscreen, "an older file takes the new actions' defaults");
	const auto none = input::Bindings::parse("drain =\n");
	check(none && none->controls(Action::Drain).empty(), "an action named with no controls keeps none");
	check(errorHas(input::Bindings::parse("jump = key:J"), "line 1: no such action"), "unknown action");
	check(errorHas(input::Bindings::parse("\nconfirm = key"), "line 2:"), "bad control, with its line");
	check(errorHas(input::Bindings::parse("confirm = key:J\nconfirm = key:K"), "second line"), "duplicate line");
	check(errorHas(input::Bindings::parse("confirm = key:J\ncancel = key:J"), "already"), "a control bound twice");
	check(errorHas(input::Bindings::parse("confirm key:J"), "not \"action"), "no equals sign");
}

void stored() {
	const auto folder = std::filesystem::temp_directory_path() / ("pt_controls_test_" + std::to_string(::getpid()));
	std::filesystem::remove_all(folder);
	std::filesystem::create_directories(folder);
	const auto path = input::bindingsPath(folder);
	const auto missing = input::loadBindings(path);
	check(missing && *missing == input::Bindings::defaults(), "no file gives the defaults");

	auto b = input::Bindings::defaults();
	b.bind(Action::Run, key("J"));
	check(input::storeBindings(path, b).has_value(), "store");
	const auto loaded = input::loadBindings(path);
	check(loaded && *loaded == b, "load what was stored");
	check(!std::filesystem::exists(path.string() + ".partial"), "no partial file left");

	std::ofstream(path) << "run = key:J\nwalk = key:K\n";
	check(errorHas(input::loadBindings(path), "line 2"), "a damaged file is an error, with its line");
	std::filesystem::remove_all(folder);
}

void heldAndPressed() {
	input::Controls c(input::Bindings::defaults());
	c.apply(press(key("Z")));
	c.apply(press(key("Z"), 0));
	check(input::has(c.takePressed(), Action::Confirm), "a press shorter than a step counts");
	check(!input::has(c.held(), Action::Confirm), "and is not held");
	check(c.takePressed().none(), "and counts once");

	c.apply(press(key("Left")));
	c.apply(press(key("A")));
	c.apply(press(key("Left"), 0));
	check(input::has(c.held(), Action::Left), "left held while one of its controls is");

	c.apply(press({Device::Axis, "leftx", 0}, 0.3f));
	check(!input::has(c.held(), Action::Right), "inside the dead zone");
	c.apply(press({Device::Axis, "leftx", 0}, 0.9f));
	check(input::has(c.held(), Action::Right) && input::has(c.takePressed(), Action::Right), "the stick right");
	c.apply(press({Device::Axis, "leftx", 0}, -0.9f));
	const auto pressed = c.takePressed();
	check(!input::has(c.held(), Action::Right) && input::has(pressed, Action::Left), "the stick swung left");

	c.releaseAll();
	check(c.held().none() && c.takePressed().none(), "focus lost lets go of all");

	c.apply(press({Device::Mouse, "x1", 0}));
	check(c.held().none(), "an unbound control does nothing");

	// Back is the pad's modifier: start with it held quits, start alone is the DS's Start.
	c.releaseAll();
	(void)c.takePressed();
	c.apply(press({Device::Pad, "back", 0}));
	c.apply(press({Device::Pad, "start", 0}));
	auto chord = c.takePressed();
	check(input::has(chord, Action::Quit) && !input::has(chord, Action::Start), "back and start quit");
	c.apply(press({Device::Pad, "back", 0}, 0));
	check(input::has(c.held(), Action::Quit), "the chord is held until its button is let go");
	c.apply(press({Device::Pad, "start", 0}, 0));
	check(c.held().none(), "and then let go");
	c.apply(press({Device::Pad, "start", 0}));
	chord = c.takePressed();
	check(input::has(chord, Action::Start) && !input::has(chord, Action::Quit), "start alone is start");
	c.apply(press({Device::Pad, "back", 0}));
	c.apply(press({Device::Pad, "start", 0}, 0));
	check(c.held().none(), "start pressed before back is let go as itself");

	// Back alone opens the controls screen as it is let go; not when a chord was made while it was held.
	c.releaseAll();
	(void)c.takePressed();
	(void)c.takeLastPressed();
	c.apply(press({Device::Pad, "back", 0}));
	check(c.takePressed().none() && c.held().none(), "back alone does nothing while held");
	c.apply(press({Device::Pad, "back", 0}, 0));
	check(input::has(c.takePressed(), Action::Controls), "back let go alone is the controls screen");
	check(c.takeLastPressed() == Control{Device::Pad, "back", 0}, "and is the control last pressed");
	c.apply(press({Device::Pad, "back", 0}));
	c.apply(press({Device::Pad, "start", 0}));
	c.apply(press({Device::Pad, "start", 0}, 0));
	c.apply(press({Device::Pad, "back", 0}, 0));
	auto chorded = c.takePressed();
	check(input::has(chorded, Action::Quit) && !input::has(chorded, Action::Controls), "back + start only quits");
	check(c.takeLastPressed() == Control{Device::Pad, "back+start", 0}, "the chord was the control last pressed");
	// The control last pressed, bound or not; taken once.
	c.apply(press({Device::Mouse, "x1", 0}));
	check(c.takeLastPressed() == Control{Device::Mouse, "x1", 0} && !c.takeLastPressed(), "an unbound control, once");
	c.apply(press({Device::Axis, "rightx", 0}, -0.9f));
	check(c.takeLastPressed() == Control{Device::Axis, "rightx", -1}, "an axis with its direction");
}

void field() {
	input::Actions held;
	auto f = input::fieldInput(held);
	check(f.dx == 0 && f.dz == 0 && !f.run, "nothing held");
	held.set(static_cast<std::size_t>(Action::Up));
	held.set(static_cast<std::size_t>(Action::Right));
	held.set(static_cast<std::size_t>(Action::Run));
	f = input::fieldInput(held);
	check(f.dx == 1 && f.dz == -1 && f.run, "up is -z, right is +x, run");
	held.set(static_cast<std::size_t>(Action::Left));
	check(input::fieldInput(held).dx == 0, "left and right cancel");
	input::Actions cancel;
	cancel.set(static_cast<std::size_t>(Action::Cancel));
	check(input::fieldInput(cancel).run, "cancel held runs, as the DS's B held does");
}

void platformChanges() {
	using Kind = platform::Event::Kind;
	const auto down = platform::change({Kind::KeyDown, "Z"});
	check(down && down->control == key("Z") && down->value == 1, "a key down");
	check(!platform::change({Kind::KeyDown, "Z", true}), "a key's repeat is not a change");
	const auto axis = platform::change({Kind::PadAxis, "lefty", false, -0.75f});
	check(axis && axis->control == Control{Device::Axis, "lefty", 0} && axis->value == -0.75f, "an axis");
	const auto mouse = platform::change({Kind::MouseUp, "right"});
	check(mouse && mouse->control.device == Device::Mouse && mouse->value == 0, "a mouse button up");
	check(!platform::change({Kind::FocusLost, ""}), "focus is not a control");
}

}  // namespace

int main() {
	defaults();
	controlsText();
	rebinding();
	file();
	stored();
	heldAndPressed();
	field();
	platformChanges();
	if (failures == 0) {
		std::printf("controls: all passed\n");
	}
	return failures == 0 ? 0 : 1;
}
