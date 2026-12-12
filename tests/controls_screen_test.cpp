// The controls screen (docs/design/controls.md, The controls screen): moving, rebinding by the next control pressed,
// conflicts, the refusals that keep the screen workable, clearing, reset, closing, the words and the picture.
#include "apps/controls_screen.h"
#include "rom_fixture.h"

#include <algorithm>
#include <cstdio>

using namespace pt;
using input::Action;
using input::Control;
using Device = input::Control::Device;

namespace {

input::Actions only(Action a) {
	input::Actions out;
	out.set(static_cast<std::size_t>(a));
	return out;
}

bool bound(const input::Bindings &b, Action a, const Control &c) {
	return std::ranges::find(b.controls(a), c) != b.controls(a).end();
}

void rebinding() {
	apps::ControlsScreen s = apps::openControls(input::Bindings::defaults());
	// Up from the first row wraps to Done; down again to Up, then to Down's row.
	apps::stepControls(s, only(Action::Up), std::nullopt);
	PT_CHECK(s.row == apps::kControlsDoneRow);
	apps::stepControls(s, only(Action::Down), std::nullopt);
	apps::stepControls(s, only(Action::Down), std::nullopt);
	PT_CHECK(s.row == static_cast<std::uint8_t>(Action::Down));
	// Confirm waits; the confirming press itself is not taken; the next control is bound to Down.
	const Control south{Device::Pad, "south", 0}, keyJ{Device::Key, "J", 0};
	apps::stepControls(s, only(Action::Confirm), south);
	PT_CHECK(s.waiting && !s.changed);
	apps::stepControls(s, {}, keyJ);
	PT_CHECK(!s.waiting && s.changed && bound(s.bindings, Action::Down, keyJ) && s.notice == "Down: J");
	// Taking another action's control says so.
	s.changed = false;
	const Control keyQ{Device::Key, "Q", 0};
	apps::stepControls(s, only(Action::Confirm), std::nullopt);
	apps::stepControls(s, {}, keyQ);
	PT_CHECK(bound(s.bindings, Action::Down, keyQ) && !bound(s.bindings, Action::Item, keyQ));
	PT_CHECK(s.notice == "Down: Q, taken from Item");
	// The screen's own control stops waiting and changes nothing; quit's is let be.
	const input::Bindings before = s.bindings;
	apps::stepControls(s, only(Action::Confirm), std::nullopt);
	apps::stepControls(s, {}, Control{Device::Pad, "back+start", 0});
	PT_CHECK(s.waiting && s.bindings == before);
	apps::stepControls(s, {}, Control{Device::Key, "F1", 0});
	PT_CHECK(!s.waiting && s.bindings == before && s.notice == "Not changed");
}

void refusals() {
	// Confirm's only pad control taken by Down would leave the screen with no pad confirm: refused.
	apps::ControlsScreen s = apps::openControls(input::Bindings::defaults());
	s.row = static_cast<std::uint8_t>(Action::Down);
	apps::stepControls(s, only(Action::Confirm), std::nullopt);
	apps::stepControls(s, {}, Control{Device::Pad, "south", 0});
	PT_CHECK(!s.changed && bound(s.bindings, Action::Confirm, Control{Device::Pad, "south", 0}));
	PT_CHECK(s.notice == "Not changed: Confirm would have no pad control");
	// Item clears an action's controls, but not one the screen needs.
	s.row = static_cast<std::uint8_t>(Action::Drain);
	apps::stepControls(s, only(Action::Item), std::nullopt);
	PT_CHECK(s.changed && s.bindings.controls(Action::Drain).empty());
	s.changed = false;
	s.row = static_cast<std::uint8_t>(Action::Cancel);
	apps::stepControls(s, only(Action::Item), std::nullopt);
	PT_CHECK(!s.changed && !s.bindings.controls(Action::Cancel).empty());
	// Reset puts back the defaults; Done, cancel and the screen's own action close it.
	s.row = apps::kControlsResetRow;
	apps::stepControls(s, only(Action::Confirm), std::nullopt);
	PT_CHECK(s.changed && s.bindings == input::Bindings::defaults() && !s.closed);
	s.row = apps::kControlsDoneRow;
	apps::stepControls(s, only(Action::Confirm), std::nullopt);
	PT_CHECK(s.closed);
	for (const Action close : {Action::Cancel, Action::Controls}) {
		apps::ControlsScreen t = apps::openControls(input::Bindings::defaults());
		apps::stepControls(t, only(close), std::nullopt);
		PT_CHECK(t.closed);
	}
}

void words() {
	// The Options screen's hint names item's pad control and key; with item cleared there is none.
	input::Bindings bindings = input::Bindings::defaults();
	PT_CHECK(apps::controlsHint(bindings) == "Y or Q Controls");
	for (const input::Control &control : std::vector(bindings.controls(Action::Item))) {
		bindings.unbind(control);
	}
	PT_CHECK(apps::controlsHint(bindings).empty());
	PT_CHECK(apps::actionWords(Action::Confirm) == "Confirm" && apps::actionWords(Action::Controls) == "Controls");
	PT_CHECK(apps::controlWords({Device::Pad, "south", 0}) == "A");
	PT_CHECK(apps::controlWords({Device::Pad, "back+start", 0}) == "View with Menu");
	PT_CHECK(apps::controlWords({Device::Pad, "dpup", 0}) == "D pad up");
	PT_CHECK(apps::controlWords({Device::Axis, "lefty", -1}) == "Left stick up");
	PT_CHECK(apps::controlWords({Device::Axis, "righttrigger", 1}) == "R2");
	PT_CHECK(apps::controlWords({Device::Key, "]", 0}) == "Right bracket");
	PT_CHECK(apps::controlWords({Device::Key, "Left Shift", 0}) == "Left Shift");
}

void picture() {
	// A font of blank letters: the picture's size, and the pad's buttons for the chosen action lit.
	formats::Font font;
	constexpr std::size_t kGlyphs = 0x200;
	font.glyphs.assign(kGlyphs, {});
	font.widths.assign(kGlyphs, 6);
	apps::ControlsScreen s = apps::openControls(input::Bindings::defaults());
	s.row = static_cast<std::uint8_t>(Action::Confirm);
	const render::Picture confirm = apps::controlsPicture(font, s);
	PT_CHECK(confirm.extent.width == apps::kControlsWidth && confirm.extent.height == apps::kControlsHeight);
	s.row = static_cast<std::uint8_t>(Action::Cancel);
	const render::Picture cancel = apps::controlsPicture(font, s);
	PT_CHECK(confirm.rgba != cancel.rgba);
	// A's centre (196, 128) is lit for confirm, B's (214, 110) for cancel.
	const auto at = [](const render::Picture &p, int x, int y) {
		const auto o = (static_cast<std::size_t>(y) * p.extent.width + static_cast<std::size_t>(x)) * render::kRgbaBytes;
		return std::array{p.rgba[o], p.rgba[o + 1], p.rgba[o + 2]};
	};
	PT_CHECK(at(confirm, 196, 128) == at(cancel, 214, 110) && at(confirm, 196, 128) != at(cancel, 196, 128));
}

}  // namespace

int main() {
	rebinding();
	refusals();
	words();
	picture();
	return test::finish("controls_screen_test");
}
