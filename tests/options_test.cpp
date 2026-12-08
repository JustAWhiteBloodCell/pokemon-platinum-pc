// The options word (docs/re/options.md): its fields, values past a row's count, the spare bit 15, and the text
// speeds' letter waits. Synthetic words only.

#include "rom_fixture.h"
#include "sim/options.h"

using namespace pt;
using sim::options::Options;
using sim::options::Row;

namespace {

void fields() {
	const Options fresh = sim::options::fromWord(sim::options::kNewGameWord);
	PT_CHECK(fresh == Options{} && fresh.at(Row::TextSpeed) == 1 && fresh.at(Row::Frame) == 0);
	// Fast, mono, scene off, set, L as A, frame 19.
	const std::uint16_t word = 2 | 1 << 4 | 1 << 6 | 1 << 7 | 2 << 8 | 19 << 10;
	const Options o = sim::options::fromWord(word);
	PT_CHECK(o.at(Row::TextSpeed) == 2 && o.at(Row::Sound) == 1 && o.at(Row::Style) == 1 && o.at(Row::Scene) == 1 &&
			 o.at(Row::Buttons) == 2 && o.at(Row::Frame) == 19);
	PT_CHECK(sim::options::toWord(o) == word);
	for (std::uint8_t f = 0; f < 20; ++f) {
		Options c;
		c.values[static_cast<std::size_t>(Row::Frame)] = f;
		PT_CHECK(sim::options::fromWord(sim::options::toWord(c)).at(Row::Frame) == f);
	}
}

void clamps() {
	// Text speed 15, sound 3, buttons 3, frame 31: each its row's last choice.
	const Options o = sim::options::fromWord(15 | 3 << 4 | 3 << 8 | 31 << 10);
	PT_CHECK(o.at(Row::TextSpeed) == 2 && o.at(Row::Sound) == 1 && o.at(Row::Buttons) == 2 && o.at(Row::Frame) == 19);
}

void spareBit() {
	const Options o = sim::options::fromWord(0x8001);
	PT_CHECK(o == Options{});
	PT_CHECK(sim::options::toWord(o, 0x8000) == 0x8001 && sim::options::toWord(o, 0x7FFF) == 0x0001);
}

void letters() {
	PT_CHECK(sim::options::letterFrames(0) == 8 && sim::options::letterFrames(1) == 4 && sim::options::letterFrames(2) == 1);
}

}  // namespace

int main() {
	fields();
	clamps();
	spareBit();
	letters();
	return test::finish("options_test");
}
