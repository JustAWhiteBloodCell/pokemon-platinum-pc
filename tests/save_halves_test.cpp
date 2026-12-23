// Which copy of each block a load takes and where a save goes (docs/re/saves.md, Halves and blocks), on synthetic
// chips: each block has a copy in each half, valid or not, with the two counts of its footer.

#include <array>
#include <optional>

#include "formats/save.h"
#include "rom_fixture.h"
#include "save_fixture.h"

using namespace pt;
using formats::SaveFallback;
using test::Blob;
using namespace test::save;

namespace {

using Halves = std::array<std::size_t, 2>;
constexpr std::uint32_t kLast = 0xFFFFFFFF;
constexpr std::array<std::uint32_t, 2> kMoney{1000, 2000};  // of the lower and the upper block 0

struct Copy {
	std::uint32_t first, second;
	bool damaged = false;
};
using Copies = std::array<std::optional<Copy>, 2>;  // a block's in the lower and the upper half; none: never written

Blob built(const Copies &state, const Copies &boxes) {
	Blob c(formats::saveChipSize, 0xFF);
	for (std::size_t half = 0; half < 2; ++half) {
		fillHalf(c, half, kMoney[half], 1);
		c[half * saveHalfSize + saveBlockOffset[1]] = static_cast<std::uint8_t>(half);  // the current box
		for (std::size_t id = 0; id < 2; ++id) {
			const auto &copy = id == 0 ? state[half] : boxes[half];
			const std::size_t at = half * saveHalfSize + saveBlockOffset[id];
			if (!copy) {
				std::fill_n(c.begin() + static_cast<std::ptrdiff_t>(at), saveBlockSize[id], 0xFF);
				continue;
			}
			seal(c, half, id, copy->first, copy->second);
			if (copy->damaged) {
				c[at + 0x7C] ^= 1;
			}
		}
	}
	return c;
}

struct Case {
	const char *name;
	Copies state, boxes;
	std::optional<Halves> loads;  // none: refused
	SaveFallback fallback = SaveFallback::None;
};

constexpr auto none = std::nullopt;
constexpr Copy bad(std::uint32_t first, std::uint32_t second) { return {first, second, true}; }

const std::array kCases{
	Case{"first save", {none, Copy{1, 1}}, {none, Copy{1, 1}}, Halves{1, 1}},
	Case{"block 0 saved again", {Copy{1, 2}, Copy{1, 1}}, {none, Copy{1, 1}}, Halves{0, 1}},
	Case{"both saved, then block 0", {Copy{2, 2}, Copy{2, 3}}, {Copy{2, 2}, Copy{1, 1}}, Halves{1, 0}},
	Case{"the first word leads", {Copy{3, 1}, Copy{2, 9}}, {Copy{3, 1}, Copy{2, 9}}, Halves{0, 0}},
	Case{"the first word wraps", {Copy{0, 5}, Copy{kLast, 4}}, {Copy{0, 5}, Copy{kLast, 4}}, Halves{0, 0}},
	Case{"the second word wraps", {Copy{4, kLast}, Copy{4, 0}}, {Copy{4, 1}, none}, Halves{1, 0}},
	Case{"a tie takes the lower", {Copy{1, 1}, Copy{1, 1}}, {Copy{1, 1}, Copy{1, 1}}, Halves{0, 0}},
	Case{"newest block 0 damaged, both blocks saved", {bad(2, 2), Copy{1, 1}}, {Copy{2, 2}, Copy{1, 1}}, Halves{1, 1},
		 SaveFallback::Older},
	Case{"newest block 0 damaged, one block 1", {bad(1, 2), Copy{1, 1}}, {none, Copy{1, 1}}, Halves{1, 1},
		 SaveFallback::Damaged},
	Case{"newest block 1 damaged", {Copy{2, 2}, Copy{1, 1}}, {bad(2, 2), Copy{1, 1}}, Halves{1, 1}, SaveFallback::Older},
	Case{"an older copy damaged", {Copy{2, 2}, bad(1, 1)}, {Copy{2, 2}, none}, Halves{0, 0}},
	Case{"one block 0, the newest boxes its own", {Copy{2, 2}, bad(1, 1)}, {Copy{2, 2}, Copy{1, 1}}, Halves{0, 0},
		 SaveFallback::Older},
	Case{"one of each in two halves", {Copy{1, 2}, bad(1, 1)}, {none, Copy{1, 1}}, Halves{0, 1}, SaveFallback::Older},
	Case{"one block 0 of neither block 1's save", {Copy{5, 5}, bad(1, 1)}, {Copy{3, 3}, Copy{2, 2}}, none},
	Case{"no block 0", {bad(1, 2), bad(1, 1)}, {none, Copy{1, 1}}, none},
	Case{"no block 1", {Copy{1, 2}, Copy{1, 1}}, {none, bad(1, 1)}, none},
	Case{"never saved", {none, none}, {none, none}, none},
};

void chooses() {
	for (const Case &c : kCases) {
		const Blob chip = built(c.state, c.boxes);
		const auto got = formats::chooseSaveCopies(chip);
		const bool right = got ? c.loads == got->halves && c.fallback == got->fallback : !c.loads;
		if (!right) {
			std::fprintf(stderr, "save_halves_test: %s: %s\n", c.name, got ? "other copies" : got.error().message.c_str());
		}
		PT_CHECK(right);
		const auto save = formats::readSave(chip);
		PT_CHECK(save.has_value() == c.loads.has_value());
		if (save && c.loads) {
			PT_CHECK(save->money == kMoney[(*c.loads)[0]] && save->currentBox == (*c.loads)[1]);
		}
	}
	Blob shortChip = built(kCases[0].state, kCases[0].boxes);
	shortChip.pop_back();
	PT_CHECK(!formats::chooseSaveCopies(shortChip));
}

bool sameCopy(const Blob &a, const Blob &b, std::size_t half, std::size_t id) {
	const std::size_t at = half * saveHalfSize + saveBlockOffset[id];
	return std::equal(a.begin() + static_cast<std::ptrdiff_t>(at),
					  a.begin() + static_cast<std::ptrdiff_t>(at + saveBlockSize[id]), b.begin() + static_cast<std::ptrdiff_t>(at));
}

// From every chip that loads: a save leaves the loaded copy of each block, and the next load gives what was saved.
void savesOverTheOther() {
	for (const Case &c : kCases) {
		if (!c.loads) {
			continue;
		}
		const Blob before = built(c.state, c.boxes);
		auto save = formats::readSave(before);
		PT_CHECK(save.has_value());
		if (!save) {
			continue;
		}
		save->money = 77;
		const auto out = formats::writeSave(before, *save);
		PT_CHECK(out.has_value());
		if (!out) {
			std::fprintf(stderr, "save_halves_test: %s: %s\n", c.name, out.error().message.c_str());
			continue;
		}
		const auto back = formats::readSave(*out);
		PT_CHECK(back && back->money == 77 && back->currentBox == (*c.loads)[1] && back->fallback == SaveFallback::None);
		PT_CHECK(sameCopy(before, *out, (*c.loads)[0], 0) && sameCopy(before, *out, (*c.loads)[1], 1));
		// The extra blocks past the two blocks are left alone.
		for (std::size_t half = 0; half < 2; ++half) {
			const auto from = static_cast<std::ptrdiff_t>(half * saveHalfSize + saveBlockOffset[1] + saveBlockSize[1]);
			const auto to = static_cast<std::ptrdiff_t>((half + 1) * saveHalfSize);
			PT_CHECK(std::equal(before.begin() + from, before.begin() + to, out->begin() + from));
		}
	}
}

// Three saves in a row: with the boxes as they are only block 0 is written, to its halves in turn; a changed box
// writes both.
void alternates() {
	const auto save = [](const Blob &chip, std::uint8_t box) -> Blob {
		auto s = formats::readSave(chip);
		PT_CHECK(s.has_value());
		if (!s) {
			return chip;
		}
		s->currentBox = box;
		const auto out = formats::writeSave(chip, *s);
		PT_CHECK(out.has_value());
		return out ? Blob(out->begin(), out->end()) : chip;
	};
	const auto is = [](const Blob &chip, Halves halves, Copy state, Copy boxes) {
		const auto c = formats::chooseSaveCopies(chip);
		return c && c->halves == halves && c->footers[0].first == state.first && c->footers[0].second == state.second &&
			   c->footers[1].first == boxes.first && c->footers[1].second == boxes.second;
	};
	Blob c = save(built({none, Copy{1, 1}}, {none, Copy{1, 1}}), 5);  // the fixture's zero slots become blank ones too
	PT_CHECK(is(c, {0, 0}, {2, 2}, {2, 2}));
	c = save(c, 5);
	PT_CHECK(is(c, {1, 0}, {2, 3}, {2, 2}));
	c = save(c, 5);
	PT_CHECK(is(c, {0, 0}, {2, 4}, {2, 2}));
	c = save(c, 6);
	PT_CHECK(is(c, {1, 1}, {3, 5}, {3, 3}));
}

// A section with a CRC of its own gets it again when it changes, and keeps a wrong one when it does not.
void sectionCrcs() {
	constexpr std::size_t kAt = 0xCE80, kCovered = 0x2C, kOtherAt = 0xCEC0;
	Blob loaded(saveBlockSize[0] - saveFooterSize, 0), state = loaded;
	state[kAt] = 3;
	formats::renewSectionCrcs(state, loaded);
	PT_CHECK(rom::le16(state, kAt + kCovered) == formats::saveCrc16(rom::Bytes(state).subspan(kAt, kCovered)));
	PT_CHECK(rom::le16(state, kOtherAt + 0x44) == 0);
}

}  // namespace

int main() {
	chooses();
	savesOverTheOther();
	alternates();
	sectionCrcs();
	return test::finish("save_halves_test");
}
