// The cartridge readers on synthetic images: well-formed ones read back; truncated, corrupt and unsupported ones are
// refused with an error that says why.

#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;
using test::put16;
using test::put32;

namespace {

test::Dir sampleTree() {
	test::Dir root;
	root.files["a.bin"] = Blob(5, 'x');
	root.files["f.bin"] = Blob{'w'};
	root.dirs["d"].files["b.bin"] = Blob{'y', 'y'};
	root.dirs["d"].dirs["e"].files["c.bin"] = Blob{'z', 'z', 'z'};
	return root;
}

test::Built sample() { return test::buildRom(sampleTree(), {Blob(32, 0), Blob(64, 0)}); }

bool refused(const Blob &image) { return !rom::Image::fromBytes(image).has_value(); }

void readsBack() {
	auto image = rom::Image::fromBytes(sample().image);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	PT_CHECK(image->header().gameCode == "CPUE");
	PT_CHECK(image->overlays().size() == 2);
	PT_CHECK(image->overlays()[1].ramSize == 64 && image->overlays()[1].fileId == 1 && !image->overlays()[1].compressed);
	PT_CHECK(image->files().size() == 6);
	const auto &names = image->names();
	PT_CHECK(names.directories.size() == 3);
	PT_CHECK(names.files.size() == 4 && names.files.begin()->first == 2);
	std::map<std::string, std::uint16_t> ids;
	for (const auto &[id, path] : names.files)
		ids[path] = id;
	PT_CHECK(ids.contains("a.bin") && ids.contains("f.bin") && ids.contains("d/b.bin") && ids.contains("d/e/c.bin"));
	auto c = image->file(ids["d/e/c.bin"]);
	PT_CHECK(c && std::string(c->begin(), c->end()) == "zzz");
	PT_CHECK(!image->file(6).has_value());
	PT_CHECK(names.directories[2].path == "d/e/" && names.directories[2].parent == 1);
}

void refusesOtherGames() {
	auto other = test::buildRom(sampleTree(), {}, "ADAE");
	auto r = rom::Image::fromBytes(other.image);
	PT_CHECK(!r && r.error().message.find("ADAE") != std::string::npos);
	PT_CHECK(refused(test::buildRom(sampleTree(), {}, "CPUE", 1).image));
	// A header naming a game in unprintable bytes is still refused by name, safely.
	PT_CHECK(refused(test::buildRom(sampleTree(), {}, std::string_view("\x01\xFF\0\n", 4)).image));
}

void refusesTruncated() {
	Blob image = sample().image;
	for (std::size_t n : {std::size_t{0}, std::size_t{1}, std::size_t{0x1FF}, std::size_t{0x200}, std::size_t{0x4000}})
		PT_CHECK(refused(Blob(image.begin(), image.begin() + static_cast<std::ptrdiff_t>(n))));
	// Every cut that loses part of a table or a file is refused: the used size is the last file's end.
	std::size_t used = rom::le32(image, 0x80);
	for (std::size_t n = 0x4000; n < used; n += 7)
		PT_CHECK(refused(Blob(image.begin(), image.begin() + static_cast<std::ptrdiff_t>(n))));
}

void refusesCorrupt() {
	test::Built b = sample();
	auto corrupt = [&](auto change) {
		Blob image = b.image;
		change(image);
		test::sealHeader(image);
		return refused(image);
	};
	// The header CRC is checked before anything else is believed.
	Blob bad = b.image;
	bad[0x0D] ^= 1;
	PT_CHECK(refused(bad));
	PT_CHECK(corrupt([&](Blob &i) { put32(i, b.fatOffset, 0xFFFFFFF0); }));  // file starts past the end
	PT_CHECK(corrupt([&](Blob &i) { put32(i, b.fatOffset + 4, 0); }));  // file ends before it starts
	PT_CHECK(corrupt([&](Blob &i) { put32(i, 0x4C, 7); }));  // FAT size not a multiple of 8
	PT_CHECK(corrupt([&](Blob &i) { put32(i, 0x54, 31); }));  // overlay table size not a multiple of 32
	PT_CHECK(corrupt([&](Blob &i) { put32(i, b.overlayOffset + 24, 99); }));  // overlay names a missing file
	PT_CHECK(corrupt([&](Blob &i) { put32(i, 0x40, 0xFFFFFFFF); }));  // FNT offset wraps around
	PT_CHECK(corrupt([&](Blob &i) { put32(i, 0x44, 9); }));  // FNT cut short
	PT_CHECK(corrupt([&](Blob &i) { put32(i, 0x2C, 0xFFFFFFFF); }));  // ARM9 code past the end
	PT_CHECK(corrupt([&](Blob &i) { put16(i, b.fntOffset + 6, 0); }));  // no directories
	PT_CHECK(corrupt([&](Blob &i) { put16(i, b.fntOffset + 6, 0x2000); }));  // more directories than ids
	PT_CHECK(corrupt([&](Blob &i) { put32(i, b.fntOffset, 0xFFFF); }));  // name list past the table
	PT_CHECK(corrupt([&](Blob &i) { put16(i, b.fntOffset + 8 + 6, 0xF001); }));  // a directory is its own parent
	PT_CHECK(corrupt([&](Blob &i) { put16(i, b.fntOffset + 4, 6); }));  // root's files run past the FAT
	PT_CHECK(corrupt([&](Blob &i) { put16(i, b.fntOffset + 8 + 4, 2); }));  // a file named twice
	PT_CHECK(corrupt([&](Blob &i) {  // a name with a byte outside printable ASCII
		i[b.fntOffset + rom::le32(i, b.fntOffset) + 1] = 0x01;
	}));
	PT_CHECK(corrupt([&](Blob &i) {  // a subdirectory's list pointing back at the root's: a cycle
		put32(i, b.fntOffset + 8, rom::le32(i, b.fntOffset));
	}));
}

void unreachableDirectoryIsRefused() {
	// Three directory entries, but the root lists none: the other two are never reached.
	Blob fnt;
	for (std::uint32_t v : {24u, 0x00030000u, 24u, 0xF0000000u, 24u, 0xF0000000u})
		test::append32(fnt, v);
	fnt.push_back(0);
	PT_CHECK(!rom::readNames(fnt, 0).has_value());
}

void crc() {
	// CRC-16/MODBUS of "123456789" is 0x4B37.
	Blob digits = test::text("123456789");
	PT_CHECK(rom::crc16(digits) == 0x4B37);
}

}  // namespace

// Tables in the code by overlay and offset: ARM9 and an overlay read; past the end, a missing or compressed overlay
// refused.
void codeTables() {
	Blob second(64, 0);
	for (std::size_t i = 0; i < second.size(); ++i)
		second[i] = static_cast<std::uint8_t>(i);
	test::Built built = test::buildRom(sampleTree(), {Blob(32, 0), second});
	auto image = rom::Image::fromBytes(built.image);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	PT_CHECK(rom::codeAt(*image, {std::nullopt, 0}, 0x100).has_value());
	PT_CHECK(!rom::codeAt(*image, {std::nullopt, 0xF0}, 0x20).has_value());
	auto part = rom::codeAt(*image, {1, 0x20}, 4);
	PT_CHECK(part && (*part)[0] == 0x20 && (*part)[3] == 0x23);
	PT_CHECK(rom::codeAt(*image, {1, 0}, 64).has_value());
	PT_CHECK(!rom::codeAt(*image, {1, 0x30}, 0x20).has_value());
	PT_CHECK(!rom::codeAt(*image, {7, 0}, 1).has_value());
	put32(built.image, built.overlayOffset + 32 + 28, 1u << 24);  // overlay 1 marked compressed
	auto packed = rom::Image::fromBytes(built.image);
	PT_CHECK(packed && !rom::codeAt(*packed, {1, 0}, 4).has_value());
}

int main() {
	readsBack();
	refusesOtherGames();
	refusesTruncated();
	refusesCorrupt();
	unreachableDirectoryIsRefused();
	crc();
	codeTables();
	return test::finish("rom_test");
}
