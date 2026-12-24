#include "input/controls.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>

namespace pt::input {

namespace {

constexpr std::array<std::string_view, kActions> kNames{"up",     "down", "left", "right", "confirm", "cancel",
														"run",    "menu", "item", "l",      "r",      "select",
														"start",  "faster", "slower", "screens",
														"mode",   "drain", "save", "load", "quit",
														"fullscreen", "controls", "move1", "move2", "move3", "move4", "watch", "watchnext", "watchback",
														"rewind"};

constexpr std::array<std::pair<Control::Device, std::string_view>, 4> kDevices{
	{{Control::Device::Key, "key"}, {Control::Device::Mouse, "mouse"}, {Control::Device::Pad, "pad"}, {Control::Device::Axis, "axis"}}};

constexpr std::array<std::string_view, 5> kMouse{"left", "middle", "right", "x1", "x2"};
constexpr std::array<std::string_view, 15> kPad{"south",      "east",         "west",          "north",     "back",
												"guide",      "start",        "leftstick",     "rightstick", "leftshoulder",
												"rightshoulder", "dpup",      "dpdown",        "dpleft",    "dpright"};
constexpr std::array<std::string_view, 6> kAxes{"leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger"};

std::string_view trim(std::string_view s) {
	while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) {
		s.remove_prefix(1);
	}
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
		s.remove_suffix(1);
	}
	return s;
}

template <std::size_t N> bool among(const std::array<std::string_view, N> &names, std::string_view name) {
	return std::ranges::find(names, name) != names.end();
}

Control keyControl(std::string name) { return {Control::Device::Key, std::move(name), 0}; }
Control padControl(std::string name) { return {Control::Device::Pad, std::move(name), 0}; }
Control axisControl(std::string name, std::int8_t direction) { return {Control::Device::Axis, std::move(name), direction}; }

}  // namespace

std::string_view nameOf(Action action) { return kNames[static_cast<std::size_t>(action)]; }

std::optional<Action> actionNamed(std::string_view name) {
	for (std::size_t i = 0; i < kActions; ++i) {
		if (kNames[i] == name) {
			return static_cast<Action>(i);
		}
	}
	return std::nullopt;
}

std::string text(const Control &control) {
	std::string out;
	for (const auto &[device, name] : kDevices) {
		if (device == control.device) {
			out = std::string(name) + ":" + control.name;
		}
	}
	if (control.device == Control::Device::Axis) {
		out += control.direction < 0 ? "-" : "+";
	}
	return out;
}

Result<Control> parseControl(std::string_view text) {
	const auto colon = text.find(':');
	if (colon == std::string_view::npos || colon + 1 >= text.size()) {
		return std::unexpected(Error{"not a control: \"" + std::string(text) + "\" (say key:NAME, mouse:, pad: or axis:)"});
	}
	const std::string_view device = text.substr(0, colon);
	std::string_view name = text.substr(colon + 1);
	if (device == "key") {
		return keyControl(std::string(name));
	}
	if (device == "mouse") {
		if (!among(kMouse, name)) {
			return std::unexpected(Error{"no such mouse button: " + std::string(name)});
		}
		return Control{Control::Device::Mouse, std::string(name), 0};
	}
	if (device == "pad") {
		const auto plus = name.find('+');
		const bool chord = plus != std::string_view::npos && name.substr(0, plus) == Controls::kModifier;
		const std::string_view button = chord ? name.substr(plus + 1) : name;
		if (!among(kPad, button) || (chord && button == Controls::kModifier)) {
			return std::unexpected(Error{"no such gamepad button: " + std::string(name)});
		}
		return padControl(std::string(name));
	}
	if (device == "axis") {
		const char sign = name.back();
		name.remove_suffix(1);
		if ((sign != '+' && sign != '-') || !among(kAxes, name)) {
			return std::unexpected(Error{"not a gamepad axis and direction: " + std::string(text.substr(colon + 1)) +
										 " (say leftx-, lefty+ and so on)"});
		}
		return axisControl(std::string(name), sign == '-' ? -1 : 1);
	}
	return std::unexpected(Error{"no such device: " + std::string(device)});
}

Bindings Bindings::defaults() {
	Bindings b;
	const auto set = [&](Action action, std::initializer_list<Control> controls) {
		for (const Control &c : controls) {
			b.bind(action, c);
		}
	};
	set(Action::Up, {keyControl("Up"), keyControl("W"), padControl("dpup"), axisControl("lefty", -1)});
	set(Action::Down, {keyControl("Down"), keyControl("S"), padControl("dpdown"), axisControl("lefty", 1)});
	set(Action::Left, {keyControl("Left"), keyControl("A"), padControl("dpleft"), axisControl("leftx", -1)});
	set(Action::Right, {keyControl("Right"), keyControl("D"), padControl("dpright"), axisControl("leftx", 1)});
	set(Action::Confirm, {keyControl("Z"), keyControl("Space"), keyControl("Return"), padControl("south")});
	// The right mouse button backs out of the screens the mouse works (controls.md, The PC interface).
	set(Action::Cancel, {keyControl("X"), keyControl("Backspace"), padControl("east"), {Control::Device::Mouse, "right", 0}});
	// The pad runs with east held, as the DS runs with B held (field_input.h), so west is free for the menu, the DS's X.
	set(Action::Run, {keyControl("Left Shift")});
	set(Action::Menu, {keyControl("Tab"), padControl("west")});
	set(Action::Item, {keyControl("Q"), padControl("north")});
	set(Action::L, {keyControl("E"), padControl("leftshoulder")});
	set(Action::R, {keyControl("R"), padControl("rightshoulder")});
	set(Action::Select, {keyControl("Right Shift"), padControl("leftstick")});
	set(Action::Start, {keyControl("C"), padControl("start")});
	set(Action::Faster, {keyControl("]"), axisControl("righttrigger", 1)});
	set(Action::Slower, {keyControl("["), axisControl("lefttrigger", 1)});
	// The engine's: the F row, a key outside it for keyboards that need Fn there, and back with a pad button.
	const auto chord = [](std::string_view button) {
		return padControl(std::string(Controls::kModifier) + "+" + std::string(button));
	};
	set(Action::Screens, {keyControl("F2"), keyControl("V"), chord("dpleft")});
	set(Action::Mode, {keyControl("F3"), keyControl("M"), chord("dpright")});
	set(Action::Drain, {keyControl("F4"), keyControl("H"), chord("north")});
	set(Action::Save, {keyControl("F5"), chord("dpup")});
	set(Action::Load, {keyControl("F9"), chord("dpdown")});
	set(Action::Quit, {keyControl("Escape"), chord("start")});
	set(Action::Fullscreen, {keyControl("F11"), chord("south")});
	set(Action::Controls, {keyControl("F1"), padControl(std::string(Controls::kModifier))});
	set(Action::Move1, {keyControl("1")});
	set(Action::Move2, {keyControl("2")});
	set(Action::Move3, {keyControl("3")});
	set(Action::Move4, {keyControl("4")});
	set(Action::Watch, {keyControl("P"), chord("west")});
	set(Action::WatchNext, {keyControl("."), chord("rightshoulder")});
	set(Action::WatchBack, {keyControl(","), chord("leftshoulder")});
	set(Action::Rewind, {keyControl("F6"), chord("rightstick")});
	return b;
}

std::optional<Action> Bindings::bind(Action action, const Control &control) {
	const auto had = actionOf(control);
	if (had == action) {
		return std::nullopt;
	}
	unbind(control);
	byAction_[static_cast<std::size_t>(action)].push_back(control);
	return had;
}

bool Bindings::unbind(const Control &control) {
	for (auto &controls : byAction_) {
		if (const auto found = std::ranges::find(controls, control); found != controls.end()) {
			controls.erase(found);
			return true;
		}
	}
	return false;
}

std::optional<Action> Bindings::actionOf(const Control &control) const {
	for (std::size_t i = 0; i < kActions; ++i) {
		if (std::ranges::find(byAction_[i], control) != byAction_[i].end()) {
			return static_cast<Action>(i);
		}
	}
	return std::nullopt;
}

std::string Bindings::save() const {
	std::string out = "# pokemon-platinum-pc controls: one line an action, \"action = control, control\".\n"
					  "# Controls: key:NAME (SDL's key names), mouse:left, pad:south, axis:leftx- (docs/design/controls.md).\n";
	for (std::size_t i = 0; i < kActions; ++i) {
		out += std::string(kNames[i]) + " =";
		for (std::size_t k = 0; k < byAction_[i].size(); ++k) {
			out += (k == 0 ? " " : ", ") + text(byAction_[i][k]);
		}
		out += "\n";
	}
	return out;
}

Result<Bindings> Bindings::parse(std::string_view text) {
	Bindings out;
	Actions named;
	std::size_t number = 0;
	while (!text.empty()) {
		const auto end = std::min(text.find('\n'), text.size());
		const std::string_view line = trim(text.substr(0, end));
		text.remove_prefix(std::min(end + 1, text.size()));
		++number;
		const auto fail = [&](const std::string &why) {
			return std::unexpected(Error{"line " + std::to_string(number) + ": " + why});
		};
		if (line.empty() || line.front() == '#') {
			continue;
		}
		const auto equals = line.find('=');
		if (equals == std::string_view::npos) {
			return fail("not \"action = controls\"");
		}
		const auto action = actionNamed(trim(line.substr(0, equals)));
		if (!action) {
			return fail("no such action: " + std::string(trim(line.substr(0, equals))));
		}
		if (has(named, *action)) {
			return fail("a second line for " + std::string(nameOf(*action)));
		}
		named.set(static_cast<std::size_t>(*action));
		// Controls are separated by a comma and a space, so a key named "," can be bound too.
		std::string_view rest = trim(line.substr(equals + 1));
		while (!rest.empty()) {
			const auto comma = rest.find(", ", 1);
			auto control = parseControl(trim(rest.substr(0, comma)));
			if (!control) {
				return fail(control.error().message);
			}
			if (const auto other = out.actionOf(*control)) {
				return fail(input::text(*control) + " is bound to " + std::string(nameOf(*other)) + " already");
			}
			out.bind(*action, *control);
			rest = comma == std::string_view::npos ? std::string_view{} : trim(rest.substr(comma + 2));
		}
	}
	const Bindings defaults = Bindings::defaults();
	for (std::size_t i = 0; i < kActions; ++i) {
		if (named.test(i)) {
			continue;
		}
		for (const Control &c : defaults.byAction_[i]) {
			if (!out.actionOf(c)) {
				out.bind(static_cast<Action>(i), c);
			}
		}
	}
	return out;
}

std::filesystem::path bindingsPath(const std::filesystem::path &configFolder) { return configFolder / "controls.txt"; }

Result<Bindings> loadBindings(const std::filesystem::path &path) {
	std::error_code error;
	if (!std::filesystem::exists(path, error)) {
		if (error) {
			return std::unexpected(Error{path.string() + ": " + error.message()});
		}
		return Bindings::defaults();
	}
	std::ifstream in(path, std::ios::binary);
	std::stringstream contents;
	contents << in.rdbuf();
	if (!in && !in.eof()) {
		return std::unexpected(Error{path.string() + ": cannot be read"});
	}
	auto parsed = Bindings::parse(contents.str());
	if (!parsed) {
		return std::unexpected(Error{path.string() + ": " + parsed.error().message});
	}
	return parsed;
}

Result<void> storeBindings(const std::filesystem::path &path, const Bindings &bindings) {
	std::error_code error;
	std::filesystem::create_directories(path.parent_path(), error);
	if (error) {
		return std::unexpected(Error{path.parent_path().string() + ": " + error.message()});
	}
	const std::filesystem::path partial = path.string() + ".partial";
	{
		std::ofstream out(partial, std::ios::binary | std::ios::trunc);
		const std::string text = bindings.save();
		out.write(text.data(), static_cast<std::streamsize>(text.size()));
		if (!out) {
			return std::unexpected(Error{partial.string() + ": cannot be written"});
		}
	}
	std::filesystem::rename(partial, path, error);
	if (error) {
		return std::unexpected(Error{path.string() + ": " + error.message()});
	}
	return {};
}

void Controls::apply(const Change &change) {
	Control key = change.control;
	if (key.device == Control::Device::Axis) {
		key.direction = 0;
	}
	// A button pressed while the modifier is held is its chord; let go, it is whichever of the two is held.
	if (key.device == Control::Device::Pad && key.name != kModifier) {
		const Control chord{Control::Device::Pad, std::string(kModifier) + "+" + key.name, 0};
		const bool chordHeld = std::ranges::any_of(values_, [&](const auto &v) { return v.first == chord; });
		if (change.value > 0.5f ? down({Control::Device::Pad, std::string(kModifier), 0}) : chordHeld) {
			key = chord;
		}
	}
	auto found = std::ranges::find_if(values_, [&](const auto &v) { return v.first == key; });
	const float before = found == values_.end() ? 0.0f : found->second;
	if (found == values_.end()) {
		values_.emplace_back(key, change.value);
	} else {
		found->second = change.value;
	}
	// A press is an edge from not counting to counting: for an axis, in either of its directions.
	const auto press = [&](const Control &control, bool was, bool is) {
		if (!was && is) {
			lastPressed_ = control;
			if (const auto action = bindings_.actionOf(control)) {
				pressed_.set(static_cast<std::size_t>(*action));
			}
		}
	};
	// The modifier alone is pressed as it is let go, if no chord was made while it was held.
	const bool modifier = key.device == Control::Device::Pad && key.name == kModifier;
	if (key.device == Control::Device::Pad && !modifier && key.name.starts_with(kModifier)) {
		chorded_ = chorded_ || change.value > 0.5f;
	}
	if (modifier) {
		if (before <= 0.5f && change.value > 0.5f) {
			chorded_ = false;
		} else if (before > 0.5f && change.value <= 0.5f && !chorded_) {
			press(key, false, true);
		}
	} else if (key.device == Control::Device::Axis) {
		for (const std::int8_t d : {std::int8_t{-1}, std::int8_t{1}}) {
			press({Control::Device::Axis, key.name, d}, before * d > kDeadZone, change.value * d > kDeadZone);
		}
	} else {
		press(key, before > 0.5f, change.value > 0.5f);
	}
	std::erase_if(values_, [](const auto &v) { return v.second == 0; });
}

void Controls::releaseAll() { values_.clear(); }

bool Controls::down(const Control &control) const {
	Control key = control;
	if (key.device == Control::Device::Axis) {
		key.direction = 0;
	}
	const auto found = std::ranges::find_if(values_, [&](const auto &v) { return v.first == key; });
	if (found == values_.end()) {
		return false;
	}
	return control.device == Control::Device::Axis ? found->second * control.direction > kDeadZone : found->second > 0.5f;
}

Actions Controls::held() const {
	Actions out;
	for (std::size_t i = 0; i < kActions; ++i) {
		const auto &controls = bindings_.controls(static_cast<Action>(i));
		// The modifier alone acts as it is let go, never held.
		out.set(i, std::ranges::any_of(controls, [&](const Control &c) {
			return !(c.device == Control::Device::Pad && c.name == kModifier) && down(c);
		}));
	}
	return out;
}

Actions Controls::takePressed() {
	const Actions out = pressed_;
	pressed_.reset();
	return out;
}

std::optional<Control> Controls::takeLastPressed() { return std::exchange(lastPressed_, std::nullopt); }

void Controls::setBindings(Bindings bindings) {
	bindings_ = std::move(bindings);
	pressed_.reset();
}

}  // namespace pt::input
