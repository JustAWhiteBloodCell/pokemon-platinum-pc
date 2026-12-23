// The Battle Factory's rental and swap screens' rules (frontier-factory.md, The screens), keyed as the harness runs
// that observed them: each key sequence ends with the answers the game wrote to W + 0x4DC.

#include <initializer_list>

#include "frontier/commands.h"
#include "rom_fixture.h"

using namespace pt;
using namespace pt::frontier;

namespace {

using Answers = std::array<std::uint16_t, kFactoryRentals>;
namespace pad = script::pad;

struct Screen {
	State state;
	explicit Screen(FactoryScreen kind) {
		state.factory = FactoryWork{};
		FactoryScreenState s;
		s.kind = kind;
		state.factoryScreen = s;
	}
	// Presses each key in its own frame; whether the screen is closed after the last.
	bool keys(std::initializer_list<std::uint16_t> keys) {
		bool closed = false;
		for (const std::uint16_t k : keys) {
			const auto stepped = stepFactoryScreen(state, k);
			PT_CHECK(stepped.has_value());
			closed = stepped.value_or(true);
		}
		return closed;
	}
	const FactoryScreenState &s() const { return *state.factoryScreen; }
};

void rental() {
	Screen r(FactoryScreen::Rental);
	PT_CHECK(!r.keys({pad::a, pad::down, pad::a, pad::right, pad::right, pad::a, pad::down, pad::a, pad::right, pad::a,
					  pad::down, pad::a}));
	PT_CHECK(r.s().step == ScreenStep::Confirm && r.s().taken == 3);
	PT_CHECK(r.keys({pad::a}) && !r.state.factoryScreen && r.state.factory->picks == (Answers{0, 2, 3, 0, 0, 0}));

	Screen wrap(FactoryScreen::Rental);
	PT_CHECK(!wrap.keys({pad::left, pad::b}) && wrap.s().cursor == 5 && wrap.s().taken == 0);
	PT_CHECK(!wrap.keys({pad::a, pad::b}) && wrap.s().step == ScreenStep::Choose);
	PT_CHECK(!wrap.keys({pad::a, pad::down, pad::a, pad::b}) && wrap.s().taken == 0);

	// NO at the confirm gives back the last taken; REMOVE takes a pick out and the later ones move up.
	Screen no(FactoryScreen::Rental);
	PT_CHECK(!no.keys({pad::a, pad::down, pad::a, pad::right, pad::right, pad::a, pad::down, pad::a, pad::right, pad::a,
					   pad::down, pad::a, pad::down, pad::a}));
	PT_CHECK(no.s().step == ScreenStep::Choose && no.s().taken == 2 && no.s().cursor == 3);
	PT_CHECK(!no.keys({pad::left, pad::left, pad::left, pad::a, pad::down, pad::a}));
	PT_CHECK(no.s().taken == 1 && no.s().picks[0] == 2);
}

void swap() {
	Screen s(FactoryScreen::Swap);
	PT_CHECK(!s.keys({pad::right, pad::right, pad::a, pad::down, pad::a}) && s.s().step == ScreenStep::Foe);
	PT_CHECK(!s.keys({pad::right, pad::right, pad::a}) && s.s().step == ScreenStep::Accept);
	PT_CHECK(s.keys({pad::a}) && s.state.factory->picks == (Answers{2, 2, 0, 0, 0, 0}));

	Screen first(FactoryScreen::Swap);
	PT_CHECK(first.keys({pad::right, pad::a, pad::down, pad::a, pad::a, pad::a}));
	PT_CHECK(first.state.factory->picks == (Answers{1, 0, 0, 0, 0, 0}));

	Screen cancel(FactoryScreen::Swap);
	PT_CHECK(!cancel.keys({pad::b}) && cancel.s().step == ScreenStep::Cancel);
	PT_CHECK(cancel.keys({pad::a}) && cancel.state.factory->picks == (Answers{kNoSwap, kNoSwap, 0, 0, 0, 0}));

	// Left from the first ball is CANCEL; on the foe side BACK goes back to the ball given, and NO returns there.
	Screen back(FactoryScreen::Swap);
	PT_CHECK(!back.keys({pad::left}) && back.s().cursor == 3);
	PT_CHECK(!back.keys({pad::right, pad::right, pad::a, pad::down, pad::a, pad::right, pad::right, pad::right}));
	PT_CHECK(back.s().step == ScreenStep::Foe && back.s().cursor == 3);
	PT_CHECK(!back.keys({pad::a}) && back.s().step == ScreenStep::Choose && back.s().cursor == 1);
	PT_CHECK(!back.keys({pad::a, pad::down, pad::a, pad::b, pad::down, pad::a}) && back.s().step == ScreenStep::Foe);
}

void refusals() {
	State none;
	none.factoryScreen = FactoryScreenState{};
	PT_CHECK(!stepFactoryScreen(none, pad::a).has_value());
	State closed;
	PT_CHECK(stepFactoryScreen(closed, pad::a).value_or(false));
}

}  // namespace

int main() {
	rental();
	swap();
	refusals();
	return test::finish("frontier_screen_test");
}
