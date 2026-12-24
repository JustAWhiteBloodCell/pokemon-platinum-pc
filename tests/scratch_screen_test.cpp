// Command 738's scratch-card screen (apps/scratch_screen.h; docs/design/field-menus.md, The scratch cards) with the pad
// and with the pen, on a made-up item table: the picks, the cards won, lost and given up, the draws and the time.

#include <cstdint>
#include <cstdio>

#include "apps/scratch_screen.h"
#include "rom_fixture.h"

using namespace pt;
using apps::ScratchScreen;
using apps::ScratchStage;
using input::Action;

namespace {

constexpr std::uint32_t kSeed = 0x12345678;
constexpr int kLimit = 5000;

sim::scratch::Items items() {
	sim::scratch::Items out{};
	for (std::size_t i = 0; i < out.size(); ++i) {
		out[i] = static_cast<std::uint16_t>(1000 + i);
	}
	return out;
}

input::Actions keys(std::initializer_list<Action> actions) {
	input::Actions out;
	for (const Action a : actions) {
		out.set(static_cast<std::size_t>(a));
	}
	return out;
}

void press(ScratchScreen &s, Action a) { s.step(keys({a}), keys({a})); }

// Idles until `stage`; the frames it took.
int until(ScratchScreen &s, ScratchStage stage) {
	int frames = 0;
	while (s.stage() != stage && frames < kLimit) {
		s.step({}, {});
		++frames;
	}
	PT_CHECK(s.stage() == stage);
	return frames;
}

void pickThree(ScratchScreen &s) {
	for (int k = 0; k < 3; ++k) {
		until(s, ScratchStage::Picking);
		press(s, Action::Confirm);  // the first pass reads nothing
		PT_CHECK(s.stage() == ScratchStage::Picking);
		s.step({}, {});
		if (k == 0) {
			press(s, Action::Left);  // stays on the first card
			press(s, Action::Right);
		}
		press(s, Action::Confirm);
		PT_CHECK(s.stage() == ScratchStage::Picked);
	}
	PT_CHECK((s.picks() == std::array<std::uint8_t, 3>{1, 1, 1}));  // one place three times
}

// Moves to `spot` and holds Confirm until it counts.
void rubWithPad(ScratchScreen &s, std::uint8_t spot) {
	for (int k = 0; k < 4 && s.spotCursor() != spot; ++k) {
		const int column = spot % 3 - s.spotCursor() % 3;
		press(s, column < 0 ? Action::Left : column > 0 ? Action::Right : spot < s.spotCursor() ? Action::Up : Action::Down);
	}
	PT_CHECK(s.spotCursor() == spot);
	const std::size_t before = s.film().count();
	for (int k = 0; k < 60 && s.film().count() == before; ++k) {
		s.step({}, keys({Action::Confirm}));
	}
	PT_CHECK(s.film().count() == before + 1);
}

void withPad() {
	ScratchScreen s(items(), kSeed);
	pickThree(s);
	PT_CHECK(s.seed() == kSeed);  // no draw until a card slides in
	sim::Lcg rng{kSeed};
	const auto first = sim::scratch::make(items(), rng);
	until(s, ScratchStage::Scratching);
	PT_CHECK(s.card() == first && s.seed() == rng.state && s.number() == 0);
	// The card's spots are 2 0 3 2 4 2 4 0 3: 0, 3 and a wild win.
	for (const std::uint8_t spot : {std::uint8_t{0}, std::uint8_t{3}, std::uint8_t{4}}) {
		rubWithPad(s, spot);
	}
	PT_CHECK(s.stage() == ScratchStage::Won && s.prizes()[0].item == first.prizes[2] && s.prizes()[0].count > 0);
	PT_CHECK(until(s, ScratchStage::CardOut) == 128);
	// The second card is asked about, kept, then given up.
	const auto second = sim::scratch::make(items(), rng);
	until(s, ScratchStage::Scratching);
	PT_CHECK(s.card() == second && s.number() == 1 && s.film().count() == 0);
	press(s, Action::Cancel);
	PT_CHECK(s.stage() == ScratchStage::Asking);
	press(s, Action::Cancel);
	PT_CHECK(s.stage() == ScratchStage::Scratching);
	press(s, Action::Cancel);
	press(s, Action::Confirm);
	PT_CHECK(s.stage() == ScratchStage::CardOut && s.prizes()[1] == sim::scratch::Prize{});
	(void)sim::scratch::make(items(), rng);
	until(s, ScratchStage::Scratching);
	press(s, Action::Cancel);
	press(s, Action::Confirm);
	PT_CHECK(s.stage() == ScratchStage::FadeOut && until(s, ScratchStage::Closed) == 42 && s.seed() == rng.state);
}

void withPen() {
	ScratchScreen s(items(), kSeed);
	for (int k = 0; k < 3; ++k) {
		until(s, ScratchStage::Picking);
		for (int f = 0; f < 3; ++f) {
			s.step({}, {}, apps::ScratchPoint{210, 100}, f == 0);
		}
		PT_CHECK(s.stage() == ScratchStage::Picked);
	}
	PT_CHECK((s.picks() == std::array<std::uint8_t, 3>{3, 3, 3}));
	until(s, ScratchStage::Scratching);
	s.step({}, {}, apps::ScratchPoint{120, 170}, true);  // the button
	PT_CHECK(s.stage() == ScratchStage::Asking);
	s.step({}, {}, apps::ScratchPoint{200, 110}, true);  // the second answer keeps the card
	PT_CHECK(s.stage() == ScratchStage::Scratching);
	s.step({}, {}, apps::ScratchPoint{60, 30});  // the pen still down does nothing until it is up
	PT_CHECK(!s.film().open(0));
	s.step({}, {});
	// Spots 0, 1 and 2 are 2, 0 and 3: a loss.
	for (std::size_t spot = 0; spot < 3; ++spot) {
		const auto area = sim::scratch::middleOf(spot);
		for (std::int32_t k = 0; k < area.width * area.height && s.film().count() == spot; ++k) {
			s.step({}, {}, apps::ScratchPoint{area.x + k % area.width, area.y + k / area.width});
		}
	}
	PT_CHECK(s.stage() == ScratchStage::Lost && s.prizes()[0] == sim::scratch::Prize{});
	PT_CHECK(!apps::onScratchButton({80, 170}, true) && apps::onScratchButton({80, 170}, false));
	PT_CHECK(!apps::stripCardAt({84, 100}) && !apps::scratchAnswerAt({0, 0}));
}

}  // namespace

int main() {
	withPad();
	withPen();
	return pt::test::finish("scratch_screen_test");
}
