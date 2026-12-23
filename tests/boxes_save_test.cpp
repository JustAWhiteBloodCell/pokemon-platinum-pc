// The save's PC boxes (block 1) and section 32's transfer (docs/re/saves.md, Boxes; src/formats/save_boxes.cpp).
#include <algorithm>

#include "formats/save.h"
#include "rom_fixture.h"
#include "save_fixture.h"

using namespace pt;
using test::Blob;
using namespace test::save;

namespace {

// Block 1's boxes: the current box and slots read, written back, and refused when broken.
void boxes() {
	using formats::boxStride, formats::boxEntrySize, formats::boxesAt;
	Blob c = chip();
	std::size_t block1 = saveHalfSize + saveBlockOffset[1];
	auto slotAt = [&](std::size_t box, std::size_t slot) { return block1 + boxesAt + box * boxStride + slot * boxEntrySize; };
	Blob e = entry(0x01020304, 12);
	std::copy_n(e.begin(), boxEntrySize, c.begin() + static_cast<std::ptrdiff_t>(slotAt(3, 2)));
	test::put32(c, block1, 3);
	seal(c, 1, 1, 1);
	auto s = formats::readSave(c);
	PT_CHECK(s.has_value());
	if (!s)
		return;
	PT_CHECK(s->currentBox == 3 && s->boxes.size() == formats::boxCount * formats::boxSlots);
	PT_CHECK(std::ranges::count_if(s->boxes, [](const auto &m) { return m.has_value(); }) == 1);
	const auto &boxed = s->boxes[3 * formats::boxSlots + 2];
	PT_CHECK(boxed && boxed->personality == 0x01020304 && boxed->sections == formats::readPartyMember(e)->sections);
	PT_CHECK(boxed && std::ranges::equal(formats::writeBoxMember(*boxed), std::span(e).first(boxEntrySize)));

	// Written: a slot moved to box 17's last and the current box 17.
	s->boxes[formats::boxCount * formats::boxSlots - 1] = boxed;
	s->boxes[3 * formats::boxSlots + 2].reset();
	s->currentBox = 17;
	// Box 2's name and wallpaper, read from block 1 + 0x11EE4 + 2 × 0x28 and + 0x121B4 + 2, written back.
	s->boxNames[2] = {0x12B, 0x12C, 0xFFFF};
	s->wallpapers[2] = 7;
	auto out = formats::writeSave(c, *s);
	PT_CHECK(out.has_value());
	if (!out)
		return;
	auto r = formats::readSave(*out);
	PT_CHECK(r && r->boxNames[2][1] == 0x12C && r->boxNames[2][2] == 0xFFFF && r->wallpapers[2] == 7 &&
	         r->wallpapers[3] == 0);
	PT_CHECK(out->at(saveBlockOffset[1] + formats::boxNamesAt + 2 * 0x28) == 0x2B &&
	         out->at(saveBlockOffset[1] + formats::boxWallpapersAt + 2) == 7);
	PT_CHECK(r && r->halves[0] == 0 && r->halves[1] == 0);
	PT_CHECK(r && r->currentBox == 17 && !r->boxes[3 * formats::boxSlots + 2] &&
	         r->boxes.back() && r->boxes.back()->personality == 0x01020304);
	// A vacated slot holds the blank entry, as the game's empty slots do; so do the party's past its count.
	const auto blank = formats::writeBoxMember(formats::PartyMember{});
	PT_CHECK(std::ranges::equal(std::span(*out).subspan(saveBlockOffset[1] + boxesAt + 3 * boxStride + 2 * boxEntrySize, boxEntrySize), blank));
	PT_CHECK(blank[0] == 0 && blank[6] == 0 && blank[0x0A] != 0);
	const auto blankParty = formats::writePartyMember(formats::PartyMember{});
	PT_CHECK(std::ranges::equal(std::span(*out).subspan(0xA0 + 2 * formats::partyEntrySize, formats::partyEntrySize), blankParty));
	formats::Save bad = *s;
	bad.currentBox = formats::boxCount;
	PT_CHECK(!formats::writeSave(c, bad));
	bad = *s;
	bad.boxes.pop_back();
	PT_CHECK(!formats::writeSave(c, bad));

	// A current box past the last, or a slot with a bad checksum, refuses the half.
	Blob far = c;
	test::put32(far, block1, formats::boxCount);
	seal(far, 1, 1, 1);
	PT_CHECK(!formats::readSave(far));
	Blob broken = c;
	broken[slotAt(3, 2) + 6] ^= 1;
	seal(broken, 1, 1, 1);
	auto b = formats::readSave(broken);
	PT_CHECK(!b && b.error().message.find("box 3") != std::string::npos);
}

// Section 32 (block 0 + 0xC7F0): 596 answers 1 only when all six entries hold a Pokémon
// (tools/harness/script_transfer_full.py: 0 and 5 entries gave 0, 6 gave 1).
void transfer() {
	const std::size_t section = saveHalfSize + formats::transferAt;
	Blob c = chip();
	PT_CHECK(formats::readSave(c) && !formats::readSave(c)->transferFull);
	const Blob e = entry(0x01020304, 12);
	for (std::size_t i = 0; i < formats::transferEntries; ++i) {
		std::ranges::copy(e, c.begin() + static_cast<std::ptrdiff_t>(section + i * entrySize));
		seal(c, 1, 0, 1);
		auto s = formats::readSave(c);
		PT_CHECK(s && s->transferFull == (i + 1 == formats::transferEntries));
	}
	c[section + 6] ^= 1;  // entry 0's checksum
	seal(c, 1, 0, 1);
	PT_CHECK(!formats::readSave(c));
}

}  // namespace

int main() {
	boxes();
	transfer();
	return test::finish("boxes_save_test");
}
