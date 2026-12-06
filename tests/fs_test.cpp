// Archives, LZ10 and the file tree on synthetic data; and, when PT_ROM names the player's ROM, every archive and
// member of it.

#include <cstdlib>

#include "fs/tree.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;
using test::put16;
using test::put32;

namespace {

std::string str(const auto &bytes) { return std::string(bytes.begin(), bytes.end()); }

void archiveReadsBack() {
	Blob data = test::buildArchive({test::text("abc"), {}, test::text("12345")});
	auto a = fs::Archive::read(data);
	PT_CHECK(a.has_value());
	if (!a)
		return;
	PT_CHECK(a->size() == 3);
	PT_CHECK(str(*a->member(0)) == "abc" && a->member(1)->empty() && str(*a->member(2)) == "12345");
	PT_CHECK(!a->member(3).has_value());
}

void archiveRefusesTruncated() {
	Blob data = test::buildArchive({test::text("abc"), test::text("12345")});
	for (std::size_t n = 0; n < data.size(); ++n)
		PT_CHECK(!fs::Archive::read(Blob(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(n))).has_value());
}

void archiveRefusesCorrupt() {
	const Blob good = test::buildArchive({test::text("abc"), test::text("12345")});
	auto corrupt = [&](auto change) {
		Blob data = good;
		change(data);
		return !fs::Archive::read(data).has_value();
	};
	constexpr std::size_t table = 16 + 8;  // the allocation table's data
	PT_CHECK(corrupt([](Blob &d) { d[0] = 'X'; }));
	PT_CHECK(corrupt([](Blob &d) { d[4] = 0xFF; d[5] = 0xFE; }));  // the other byte order
	PT_CHECK(corrupt([](Blob &d) { put32(d, 8, 1); }));  // size field
	PT_CHECK(corrupt([](Blob &d) { put16(d, 14, 2); }));  // chunk count
	PT_CHECK(corrupt([](Blob &d) { d[16] = 'X'; }));  // first chunk's tag
	PT_CHECK(corrupt([](Blob &d) { put32(d, 20, 4); }));  // chunk smaller than its header
	PT_CHECK(corrupt([](Blob &d) { put32(d, 20, 0x7FFFFFFF); }));  // chunk larger than the archive
	PT_CHECK(corrupt([&](Blob &d) { put16(d, table, 50); }));  // more members than the table holds
	PT_CHECK(corrupt([&](Blob &d) { put32(d, table + 4 + 8 + 4, 0x1000); }));  // member past the image
	PT_CHECK(corrupt([&](Blob &d) { put32(d, table + 4, 3); put32(d, table + 8, 1); }));  // start after end
}

void lz10() {
	// "ab", then copy 6 bytes from 2 back: the copy overlaps what it writes.
	Blob stream{0x10, 8, 0, 0, 0b00100000, 'a', 'b', (6 - 3) << 4, 1};
	auto d = fs::decodeLz10(stream);
	PT_CHECK(d && str(d->data) == "abababab" && d->consumed == stream.size());

	Blob data;
	for (int i = 0; i < 13; ++i)
		data.push_back(static_cast<std::uint8_t>(i));
	Blob s = test::lz10Literals(data);
	PT_CHECK(fs::unpackMember(s) == data);
	Blob padded = s;
	test::pad(padded, 4, 0);
	PT_CHECK(padded.size() != s.size() && fs::unpackMember(padded) == data);
	Blob tail = s;
	tail.push_back(1);
	PT_CHECK(!fs::unpackMember(tail));  // a non-zero byte after the stream
	Blob longTail = s;
	longTail.resize(s.size() + 8, 0);
	PT_CHECK(!fs::unpackMember(longTail));  // more than padding after the stream
	PT_CHECK(!fs::unpackMember(Blob{0x10, 0, 0, 0, 0, 0, 0, 0}));  // declared size zero
	PT_CHECK(!fs::unpackMember(test::text("plain data")));

	for (std::size_t n = 0; n < s.size(); ++n)
		PT_CHECK(!fs::decodeLz10(Blob(s.begin(), s.begin() + static_cast<std::ptrdiff_t>(n))).has_value());
	PT_CHECK(!fs::decodeLz10(Blob{0x10, 4, 0, 0, 0x80, 0x10, 0x05}).has_value());  // copy before the start
	PT_CHECK(!fs::decodeLz10(Blob{0x10, 3, 0, 0, 0x40, 'a', 0xF0, 0}).has_value());  // copy past the size
	PT_CHECK(!fs::decodeLz10(Blob{0x11, 1, 0, 0, 'a'}).has_value());
	// A declared size of 16 MiB with no data behind it ends in an error, not a long loop.
	PT_CHECK(!fs::decodeLz10(Blob{0x10, 0xFF, 0xFF, 0xFF, 0}).has_value());
}

void tree() {
	test::Dir root;
	Blob packed = test::lz10Literals(test::text("unpacked"));
	root.dirs["arc"].files["x.narc"] = test::buildArchive({test::text("raw"), packed});
	root.dirs["arc"].dirs["sub"].files["y.bin"] = test::text("y");
	root.files["top.bin"] = test::text("t");
	auto image = rom::Image::fromBytes(test::buildRom(root, {Blob(32, 0)}).image);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	fs::Tree t(*image);
	PT_CHECK(t.find("arc/sub/y.bin").has_value() && !t.find("arc/sub").has_value() && !t.find("nope").has_value());
	PT_CHECK((t.list("") == std::vector<std::string>{"arc/", "top.bin"}));
	PT_CHECK((t.list("arc/") == std::vector<std::string>{"sub/", "x.narc"}));
	PT_CHECK(str(*t.file("arc/sub/y.bin")) == "y");
	PT_CHECK(str(*t.member("arc/x.narc", 0)) == "raw");
	PT_CHECK(str(*t.member("arc/x.narc", 1)) == "unpacked");
	PT_CHECK(!t.member("arc/x.narc", 2).has_value());
	PT_CHECK(!t.archive("top.bin").has_value());
	PT_CHECK(!t.file("missing").has_value());
}

// Damaged images and archives, many times over with a fixed seed: every read ends in a value or an error, never out
// of bounds (the sanitizer build catches that) or in a loop.
void corruptionSweep() {
	test::Dir root;
	root.dirs["arc"].files["x.narc"] =
		test::buildArchive({test::text("raw"), test::lz10Literals(test::text("unpacked data")), {}});
	root.files["top.bin"] = test::text("t");
	const Blob good = test::buildRom(root, {Blob(32, 0)}).image;
	std::uint32_t state = 12345;
	auto next = [&] {
		state = state * 1664525u + 1013904223u;
		return state >> 8;
	};
	std::size_t opened = 0;
	for (int round = 0; round < 3000; ++round) {
		Blob image = good;
		for (int flips = 1 + static_cast<int>(next() % 4); flips > 0; --flips)
			image[0x4000 + next() % (image.size() - 0x4000)] = static_cast<std::uint8_t>(next());
		test::sealHeader(image);
		auto r = rom::Image::fromBytes(image);
		if (!r)
			continue;
		++opened;
		fs::Tree t(*r);
		if (auto a = t.archive("arc/x.narc"))
			for (std::size_t i = 0; i < a->size(); ++i)
				(void)t.member("arc/x.narc", i);
	}
	PT_CHECK(opened > 0);
}

// The player's ROM, when given: every archive reads, every member decodes or is plain, with the counts that
// tools/re/check_archives.py and check_compression.py report (docs/re/archives.md).
void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("fs_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		std::fprintf(stderr, "%s\n", image.error().message.c_str());
		return;
	}
	PT_CHECK(image->files().size() == 462 && image->overlays().size() == 122 && image->names().files.size() == 340);
	PT_CHECK(image->names().directories.size() == 89);
	std::size_t archives = 0, members = 0, packed = 0;
	std::vector<fs::Bytes> pending;
	for (std::size_t id = 0; id < image->files().size(); ++id)
		if (auto f = image->file(id); f && fs::Archive::looksLikeArchive(*f))
			pending.push_back(*f);
	while (!pending.empty()) {
		auto a = fs::Archive::read(pending.back());
		pending.pop_back();
		PT_CHECK(a.has_value());
		if (!a)
			continue;
		++archives;
		for (std::size_t i = 0; i < a->size(); ++i) {
			auto m = a->member(i);
			++members;
			if (fs::Archive::looksLikeArchive(*m))
				pending.push_back(*m);
			packed += fs::unpackMember(*m).has_value();
		}
	}
	PT_CHECK(archives == 217 && members == 53586 && packed == 2462);
	std::printf("fs_test: player's ROM: %zu archives, %zu members, %zu compressed\n", archives, members, packed);
}

}  // namespace

int main() {
	archiveReadsBack();
	archiveRefusesTruncated();
	archiveRefusesCorrupt();
	lz10();
	tree();
	corruptionSweep();
	playersRom();
	return test::finish("fs_test");
}
