#include "apps/controls_screen.h"

#include "apps/menu_draw.h"
#include "apps/naming_screen.h"
#include "user/directories.h"

#include <algorithm>
#include <array>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace pt::apps {

namespace {

using input::Action;
using input::Control;

constexpr std::array<std::string_view, input::kActions> kActionWords{
	"Up",     "Down",    "Left", "Right",    "Confirm",    "Cancel",     "Run",  "Menu",       "Item",     "L",
	"R",      "Select",  "Start", "Faster",  "Slower",     "Screens",    "Mode", "HP drain",   "Save state", "Load state",
	"Quit",   "Fullscreen", "Controls", "Move 1", "Move 2", "Move 3", "Move 4", "Watch", "Next app", "Previous app",
	"Go back"};

// The pad's buttons by their place, as an Xbox pad and the Steam Deck print them.
constexpr std::array<std::pair<std::string_view, std::string_view>, 15> kPadWords{{{"south", "A"},
																				 {"east", "B"},
																				 {"west", "X"},
																				 {"north", "Y"},
																				 {"back", "View"},
																				 {"guide", "Guide"},
																				 {"start", "Menu"},
																				 {"leftstick", "L3"},
																				 {"rightstick", "R3"},
																				 {"leftshoulder", "L1"},
																				 {"rightshoulder", "R1"},
																				 {"dpup", "D pad up"},
																				 {"dpdown", "D pad down"},
																				 {"dpleft", "D pad left"},
																				 {"dpright", "D pad right"}}};

// Key names with letters the font is not known to have (only letters, digits and space are: text.md, Characters).
constexpr std::array<std::pair<std::string_view, std::string_view>, 12> kKeyWords{{{"[", "Left bracket"},
																				  {"]", "Right bracket"},
																				  {",", "Comma"},
																				  {".", "Period"},
																				  {"/", "Slash"},
																				  {"\\", "Backslash"},
																				  {";", "Semicolon"},
																				  {"'", "Apostrophe"},
																				  {"-", "Minus"},
																				  {"=", "Equals"},
																				  {"`", "Grave"},
																				  {"#", "Hash"}}};

template <std::size_t N>
std::string wordFor(const std::array<std::pair<std::string_view, std::string_view>, N> &table, std::string_view name) {
	const auto found = std::ranges::find(table, name, &std::pair<std::string_view, std::string_view>::first);
	return std::string(found == table.end() ? name : found->second);
}

// The pad's column of the list: a chord as View and the button, the D-pad's by their way alone.
std::string shortPadWords(const Control &control) {
	const std::string prefix = std::string(input::Controls::kModifier) + "+";
	const bool chord = control.device == Control::Device::Pad && control.name.starts_with(prefix);
	std::string_view button = std::string_view(control.name).substr(chord ? prefix.size() : 0);
	std::string words = control.device == Control::Device::Pad ? wordFor(kPadWords, button) : controlWords(control);
	if (button.starts_with("dp")) {
		words = words.substr(words.rfind(' ') + 1);
		words[0] = static_cast<char>(words[0] - 'a' + 'A');
	}
	return chord ? "View " + words : words;
}

// The actions the screen needs to be left: without one of these by key or by pad, the screen could not be worked
// or left with that device.
constexpr std::array kScreenActions{Action::Up, Action::Down, Action::Confirm, Action::Cancel, Action::Controls};

bool isPad(const Control &c) { return c.device == Control::Device::Pad || c.device == Control::Device::Axis; }
bool isKey(const Control &c) { return c.device == Control::Device::Key; }

// The screen action that `after` leaves with no key or no pad control, if any.
std::optional<std::pair<Action, bool>> stranded(const input::Bindings &after) {
	for (const Action a : kScreenActions) {
		const auto &controls = after.controls(a);
		if (std::ranges::none_of(controls, isPad)) {
			return std::pair{a, true};
		}
		if (std::ranges::none_of(controls, isKey)) {
			return std::pair{a, false};
		}
	}
	return std::nullopt;
}

// Takes `after` if it strands no screen action; else says which, and keeps the bindings.
bool takeIf(ControlsScreen &s, input::Bindings after, const std::string &done) {
	if (const auto lost = stranded(after)) {
		s.notice = "Not changed: " + actionWords(lost->first) + " would have no " + (lost->second ? "pad control" : "key");
		return false;
	}
	s.bindings = std::move(after);
	s.changed = true;
	s.notice = done;
	return true;
}

void bindPressed(ControlsScreen &s, const Control &control) {
	const auto action = static_cast<Action>(s.row);
	const auto &own = s.bindings.controls(Action::Controls);
	if (std::ranges::find(own, control) != own.end()) {
		s.waiting = false;
		s.notice = "Not changed";
		return;
	}
	const auto &quit = s.bindings.controls(Action::Quit);
	if (std::ranges::find(quit, control) != quit.end() && action != Action::Quit) {
		return;  // it quits, as it does anywhere
	}
	s.waiting = false;
	input::Bindings after = s.bindings;
	const std::optional<Action> had = after.bind(action, control);
	const std::string from = had ? ", taken from " + actionWords(*had) : "";
	takeIf(s, std::move(after), actionWords(action) + ": " + controlWords(control) + from);
}

}  // namespace

std::string actionWords(Action action) { return std::string(kActionWords[static_cast<std::size_t>(action)]); }

std::string controlsHint(const input::Bindings &bindings) {
	std::vector<std::string> ways;
	const auto &controls = bindings.controls(Action::Item);
	for (const auto device : {Control::Device::Pad, Control::Device::Key}) {
		const auto found = std::ranges::find(controls, device, &Control::device);
		if (found != controls.end()) {
			ways.push_back(device == Control::Device::Pad ? shortPadWords(*found) : controlWords(*found));
		}
	}
	if (ways.empty()) {
		return {};
	}
	return (ways.size() == 1 ? ways[0] : ways[0] + " or " + ways[1]) + " " + actionWords(Action::Controls);
}

std::string controlWords(const Control &control) {
	switch (control.device) {
	case Control::Device::Key:
		return wordFor(kKeyWords, control.name);
	case Control::Device::Mouse:
		return "Mouse " + control.name;
	case Control::Device::Pad: {
		const std::string prefix = std::string(input::Controls::kModifier) + "+";
		if (control.name.starts_with(prefix)) {
			return "View with " + wordFor(kPadWords, std::string_view(control.name).substr(prefix.size()));
		}
		return wordFor(kPadWords, control.name);
	}
	case Control::Device::Axis: {
		const bool left = control.name.starts_with("left"), trigger = control.name.ends_with("trigger");
		if (trigger) {
			return left ? "L2" : "R2";
		}
		const bool across = control.name.ends_with("x");
		const std::string_view way = across ? (control.direction < 0 ? "left" : "right") : (control.direction < 0 ? "up" : "down");
		return std::string(left ? "Left stick " : "Right stick ") + std::string(way);
	}
	}
	return control.name;
}

ControlsScreen openControls(const input::Bindings &bindings) {
	ControlsScreen s;
	s.bindings = bindings;
	s.notice = "Choose an action, then press its new control";
	return s;
}

void stepControls(ControlsScreen &s, const input::Actions &pressed, const std::optional<Control> &control) {
	if (s.waiting) {
		if (control) {
			bindPressed(s, *control);
		}
		return;
	}
	const auto rows = static_cast<int>(kControlsRows);
	if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
		const int step = input::has(pressed, Action::Up) ? -1 : 1;
		s.row = static_cast<std::uint8_t>((s.row + step + rows) % rows);
		return;
	}
	if (input::has(pressed, Action::Cancel) || input::has(pressed, Action::Controls)) {
		s.closed = true;
		return;
	}
	const bool onAction = s.row < input::kActions;
	if (input::has(pressed, Action::Item) && onAction) {
		const auto action = static_cast<Action>(s.row);
		input::Bindings after = s.bindings;
		for (const Control &c : s.bindings.controls(action)) {
			after.unbind(c);
		}
		takeIf(s, std::move(after), actionWords(action) + ": no controls");
		return;
	}
	if (!input::has(pressed, Action::Confirm)) {
		return;
	}
	if (onAction) {
		s.waiting = true;
		s.notice = "Press the new control for " + actionWords(static_cast<Action>(s.row));
	} else if (s.row == kControlsResetRow) {
		takeIf(s, input::Bindings::defaults(), "Back to the defaults");
	} else {
		s.closed = true;
	}
}

// The picture -------------------------------------------------------------------------------------------------------

namespace {

constexpr std::uint16_t rgb15(int r, int g, int b) { return static_cast<std::uint16_t>(r | g << 5 | b << 10); }
constexpr std::uint16_t kBack = rgb15(3, 4, 6), kPanel = rgb15(6, 7, 10), kButton = rgb15(11, 12, 15),
						kLit = rgb15(31, 17, 2), kInk = rgb15(31, 31, 31), kShadow = rgb15(10, 10, 12),
						kDim = rgb15(19, 20, 23), kBar = rgb15(9, 12, 20);

void fill(render::Picture &out, int x0, int y0, int w, int h, std::uint16_t c) {
	for (int y = y0; y < y0 + h; ++y) {
		for (int x = x0; x < x0 + w; ++x) {
			putPixel15(out, x, y, c);
		}
	}
}

void disc(render::Picture &out, int cx, int cy, int r, std::uint16_t c) {
	for (int y = -r; y <= r; ++y) {
		for (int x = -r; x <= r; ++x) {
			if (x * x + y * y <= r * r) {
				putPixel15(out, cx + x, cy + y, c);
			}
		}
	}
}

std::vector<std::uint16_t> codes(std::string_view words) {
	std::vector<std::uint16_t> out;
	for (const char c : words) {
		if (const auto code = typedCode(static_cast<unsigned char>(c))) {
			out.push_back(*code);
		}
	}
	return out;
}

int write(render::Picture &out, const formats::Font &font, std::string_view words, int x, int y,
		  std::uint16_t ink = kInk, int width = 0) {
	auto letters = codes(words);
	while (width > 0 && !letters.empty() && lettersWidth(font, letters) > width) {
		letters.pop_back();
	}
	return static_cast<int>(writeLetters(out, font, letters, x, y, ink, kShadow));
}

void centred(render::Picture &out, const formats::Font &font, std::string_view words, int cx, int y, std::uint16_t ink) {
	write(out, font, words, cx - static_cast<int>(lettersWidth(font, codes(words))) / 2, y, ink);
}

// The pad's parts in the picture, Xbox-like (a Steam Deck's buttons are in the same places around its screen).
enum class Shape : std::uint8_t { Box, Round };
struct Part {
	std::string_view control;  // a pad button, or an axis name for the sticks and triggers
	Shape shape;
	int x, y, w, h;            // a box's top left and size; a round part's centre and radius (w)
	std::string_view label;
};
constexpr int kPadTop = 40;
constexpr std::array<Part, 19> kParts{{
	{"lefttrigger", Shape::Box, 24, kPadTop, 52, 14, "L2"},
	{"righttrigger", Shape::Box, 180, kPadTop, 52, 14, "R2"},
	{"leftshoulder", Shape::Box, 24, kPadTop + 18, 60, 14, "L1"},
	{"rightshoulder", Shape::Box, 172, kPadTop + 18, 60, 14, "R1"},
	{"leftx", Shape::Round, 62, kPadTop + 70, 18, 0, "L"},
	{"rightx", Shape::Round, 162, kPadTop + 118, 18, 0, "R"},
	{"dpup", Shape::Box, 86, kPadTop + 94, 16, 16, ""},
	{"dpdown", Shape::Box, 86, kPadTop + 126, 16, 16, ""},
	{"dpleft", Shape::Box, 70, kPadTop + 110, 16, 16, ""},
	{"dpright", Shape::Box, 102, kPadTop + 110, 16, 16, ""},
	{"back", Shape::Box, 98, kPadTop + 60, 24, 12, ""},
	{"start", Shape::Box, 134, kPadTop + 60, 24, 12, ""},
	{"north", Shape::Round, 196, kPadTop + 52, 10, 0, "Y"},
	{"west", Shape::Round, 178, kPadTop + 70, 10, 0, "X"},
	{"east", Shape::Round, 214, kPadTop + 70, 10, 0, "B"},
	{"south", Shape::Round, 196, kPadTop + 88, 10, 0, "A"},
	{"leftstick", Shape::Round, 62, kPadTop + 70, 8, 0, ""},
	{"rightstick", Shape::Round, 162, kPadTop + 118, 8, 0, ""},
	{"guide", Shape::Round, 128, kPadTop + 48, 7, 0, ""},
}};

// Whether a part shows one of the action's controls: its button, alone or with View, or its axis either way.
bool lit(const Part &part, const std::vector<Control> &controls) {
	return std::ranges::any_of(controls, [&](const Control &c) {
		if (c.device == Control::Device::Pad) {
			const std::string prefix = std::string(input::Controls::kModifier) + "+";
			const std::string_view name = std::string_view(c.name).starts_with(prefix)
											  ? std::string_view(c.name).substr(prefix.size())
											  : std::string_view(c.name);
			return name == part.control || (part.control == input::Controls::kModifier && name != c.name);
		}
		if (c.device == Control::Device::Axis) {
			const std::string_view stick = std::string_view(c.name).substr(0, c.name.size() - 1);
			return part.control == c.name || (part.control.ends_with("x") && stick == part.control.substr(0, part.control.size() - 1));
		}
		return false;
	});
}

void drawPad(render::Picture &out, const formats::Font &font, const std::vector<Control> &controls) {
	constexpr int kBodyX = 16, kBodyW = 224, kBodyTop = kPadTop + 34, kBodyH = 116;
	fill(out, kBodyX, kBodyTop, kBodyW, kBodyH, kPanel);
	disc(out, kBodyX + 30, kBodyTop + kBodyH, 30, kPanel);
	disc(out, kBodyX + kBodyW - 30, kBodyTop + kBodyH, 30, kPanel);
	for (const Part &p : kParts) {
		const std::uint16_t c = lit(p, controls) ? kLit : kButton;
		if (p.shape == Shape::Box) {
			fill(out, p.x, p.y, p.w, p.h, c);
			centred(out, font, p.label, p.x + p.w / 2, p.y - 1, kInk);
		} else {
			disc(out, p.x, p.y, p.w, c);
			centred(out, font, p.label, p.x, p.y - 8, kInk);
		}
	}
	centred(out, font, "View", 110, kPadTop + 74, kDim);
	centred(out, font, "Menu", 146, kPadTop + 74, kDim);
}

}  // namespace

render::Picture controlsPicture(const formats::Font &font, const ControlsScreen &s) {
	render::Picture out{{kControlsWidth, kControlsHeight}, {}};
	out.rgba.assign(std::size_t{kControlsWidth} * kControlsHeight * render::kRgbaBytes, 0);
	fill(out, 0, 0, static_cast<int>(kControlsWidth), static_cast<int>(kControlsHeight), kBack);
	write(out, font, "Controls", 16, 10);
	const bool onAction = s.row < input::kActions;
	const auto chosen = onAction ? s.bindings.controls(static_cast<Action>(s.row)) : std::vector<Control>{};
	drawPad(out, font, chosen);

	// The chosen action's controls, a line each, under the pad.
	constexpr int kDetailTop = 200, kLine = 16, kDetailLines = 6;
	if (onAction) {
		write(out, font, actionWords(static_cast<Action>(s.row)), 16, kDetailTop, kLit);
		int line = 1;
		for (const Control &c : chosen) {
			if (line == kDetailLines) {
				break;
			}
			write(out, font, controlWords(c), 24, kDetailTop + kLine * line++, kInk, 216);
		}
		if (chosen.empty()) {
			write(out, font, "None", 24, kDetailTop + kLine, kDim);
		}
	}
	// The notice, in lines as wide as the column.
	constexpr int kNoticeWidth = 232, kNoticeLines = 2;
	std::string rest = s.notice;
	for (int n = 0; n < kNoticeLines && !rest.empty(); ++n) {
		std::size_t cut = rest.size();
		while (cut > 0 && lettersWidth(font, codes(rest.substr(0, cut))) > kNoticeWidth) {
			const std::size_t space = rest.rfind(' ', cut - 1);
			cut = space == std::string::npos ? 0 : space;
		}
		if (cut == 0) {
			cut = rest.size();
		}
		write(out, font, rest.substr(0, cut), 16, kDetailTop + kLine * (kDetailLines + n), s.waiting ? kLit : kDim,
			  kNoticeWidth);
		rest = rest.substr(std::min(rest.size(), cut + 1));
	}
	write(out, font, "Confirm change  Item clear", 16, 348, kDim);
	write(out, font, "Cancel or View close", 16, 364, kDim);

	// The list: an action, its first key and its first pad control. It scrolls to keep the cursor's row shown.
	constexpr int kListX = 256, kListTop = 8, kKeyX = 352, kPadX = 432, kRowH = 15;
	constexpr std::size_t kRowsShown = (kControlsHeight - kListTop) / kRowH;
	const std::size_t first = s.row < kRowsShown ? 0 : s.row + 1 - kRowsShown;
	for (std::size_t row = first; row < std::min(kControlsRows, first + kRowsShown); ++row) {
		const int y = kListTop + kRowH * static_cast<int>(row - first);
		if (row == s.row) {
			fill(out, kListX - 4, y, 256, kRowH, s.waiting ? kLit : kBar);
		}
		if (row == kControlsResetRow) {
			write(out, font, "Reset to defaults", kListX, y);
			continue;
		}
		if (row == kControlsDoneRow) {
			write(out, font, "Done", kListX, y);
			continue;
		}
		const auto &controls = s.bindings.controls(static_cast<Action>(row));
		write(out, font, actionWords(static_cast<Action>(row)), kListX, y, kInk, kKeyX - kListX - 4);
		const auto key = std::ranges::find_if(controls, isKey);
		const auto pad = std::ranges::find_if(controls, isPad);
		write(out, font, key == controls.end() ? "" : controlWords(*key), kKeyX, y, kDim, kPadX - kKeyX - 4);
		write(out, font, pad == controls.end() ? "" : shortPadWords(*pad), kPadX, y, kDim, 508 - kPadX);
	}
	return out;
}

ControlsView::ControlsView(formats::Font font, std::optional<std::filesystem::path> file)
	: font_(std::move(font)), file_(std::move(file)) {
	constexpr std::uint8_t kFull = 255;
	vertices_ = {{{{-1, -1, 0.5f}, {kFull, kFull, kFull, kFull}, {0, 0}},
				  {{1, -1, 0.5f}, {kFull, kFull, kFull, kFull}, {1, 0}},
				  {{1, 1, 0.5f}, {kFull, kFull, kFull, kFull}, {1, 1}},
				  {{-1, 1, 0.5f}, {kFull, kFull, kFull, kFull}, {0, 1}}}};
	indices_ = {0, 1, 2, 0, 2, 3};
}

rom::Result<ControlsView> ControlsView::create(const fs::Tree &tree, std::optional<std::filesystem::path> file) {
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto bytes = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = bytes ? formats::readFont(*bytes) : std::unexpected(bytes.error());
	if (!font) {
		return std::unexpected(rom::Error{"the controls screen's font: " + font.error().message});
	}
	return ControlsView(std::move(*font), std::move(file));
}

rom::Result<ControlsView> ControlsView::forPlayer(const fs::Tree &tree) {
	const auto folder = user::configDirectory(user::processEnvironment());
	return create(tree, folder ? std::optional(input::bindingsPath(*folder)) : std::nullopt);
}

bool ControlsView::step(input::Controls &controls, const input::Actions &pressed,
						const std::optional<input::Control> &last) {
	if (!screen_) {
		if (!input::has(pressed, Action::Controls)) {
			return false;
		}
		screen_ = openControls(controls.bindings());
		return true;
	}
	stepControls(*screen_, pressed, last);
	if (screen_->changed) {
		screen_->changed = false;
		controls.setBindings(screen_->bindings);
		if (!file_) {
			screen_->notice += "; not saved: no configuration folder";
		} else if (auto stored = input::storeBindings(*file_, screen_->bindings); !stored) {
			screen_->notice = "Not saved: " + stored.error().message;
		}
	}
	if (screen_->closed) {
		screen_.reset();
	}
	return true;
}

rom::Result<render::Scene> ControlsView::scene(render::Renderer &renderer) {
	if (!screen_) {
		return std::unexpected(rom::Error{"the controls screen is not open"});
	}
	render::Picture drawn = controlsPicture(font_, *screen_);
	if (textures_.empty() || drawn.rgba != shown_.rgba) {
		auto texture = renderer.makeTexture(drawn, {render::Filter::Nearest, true});
		if (!texture) {
			return std::unexpected(rom::Error{texture.error().message});
		}
		textures_.push_back(std::move(*texture));
		shown_ = std::move(drawn);
	}
	constexpr std::size_t kKept = 3;
	while (textures_.size() > kKept) {
		textures_.pop_front();
	}
	batches_ = {{{0, static_cast<std::uint32_t>(indices_.size()), {&textures_.back(), render::Blend::None}}}};
	return render::Scene{vertices_, indices_, {batches_}, {}};
}

}  // namespace pt::apps
