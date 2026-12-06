// Event files on synthetic data built here; and, when PT_ROM names the player's ROM, every one of them in it.

#include <cstdlib>

#include "formats/event.h"
#include "fs/tree.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;

namespace {

Blob eventFile() {
	Blob b;
	test::append32(b, 1);  // signs
	for (std::uint32_t v : {7u, 2u})
		test::append16(b, v);
	for (std::uint32_t v : {40u, 50u, 0u})
		test::append32(b, v);
	test::append16(b, 4);
	test::append16(b, 0);
	test::append32(b, 1);  // people
	for (std::uint32_t v : {3u, 85u, 15u, 1u, 600u, 2001u, 2u, 5u, 0u, 0u, 1u, 2u, 10u, 11u, 0u, 1u})
		test::append16(b, v);
	test::append32(b, 2);  // warps
	for (std::uint32_t v : {4u, 5u, 12u, 1u, 0u, 0u, 6u, 7u, 0xFFFu, 0u, 0u, 0u})
		test::append16(b, v);
	test::append32(b, 1);  // triggers
	for (std::uint32_t v : {9u, 1u, 2u, 3u, 4u, 0u, 1u, 0x4010u})
		test::append16(b, v);
	return b;
}

void reads() {
	Blob data = eventFile();
	auto e = formats::readEvents(data);
	PT_CHECK(e.has_value());
	if (!e)
		return;
	PT_CHECK(e->signs.size() == 1 && e->signs[0].script == 7 && e->signs[0].x == 40 && e->signs[0].z == 50 &&
	         e->signs[0].facing == 4);
	const auto &p = e->people.at(0);
	PT_CHECK(p.id == 3 && p.look == 85 && p.flag == 600 && p.script == 2001 && p.rangeX == 1 && p.x == 10 && p.z == 11 &&
	         p.height == 1);
	PT_CHECK(e->warps.size() == 2 && e->warps[0].zone == 12 && e->warps[0].arrival == 1 &&
	         e->warps[1].zone == formats::Warp::elsewhere);
	PT_CHECK(e->triggers.size() == 1 && e->triggers[0].width == 3 && e->triggers[0].variable == 0x4010 &&
	         e->triggers[0].value == 1);
	for (std::size_t n = 0; n < data.size(); ++n)
		PT_CHECK(!formats::readEvents(Blob(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(n))));
	PT_CHECK(formats::readEvents(Blob(16, 0)).has_value());
}

void refuses() {
	Blob data = eventFile();
	auto refusedWith = [&](std::size_t at, std::uint32_t v) {
		Blob b = data;
		test::put16(b, at, v);
		return !formats::readEvents(b).has_value();
	};
	PT_CHECK(refusedWith(4 + 6, 1));  // sign word 6
	PT_CHECK(refusedWith(4 + 18, 1));  // sign word 18
	PT_CHECK(refusedWith(28 + 18, 1));  // person word 18
	PT_CHECK(refusedWith(28 + 28, 1));  // person word 28
	PT_CHECK(refusedWith(64 + 8, 1));  // warp tail
	PT_CHECK(refusedWith(92 + 10, 1));  // trigger word 10
	PT_CHECK(refusedWith(92 + 6, 0));  // empty trigger area
	Blob longer = data;
	longer.push_back(0);
	PT_CHECK(!formats::readEvents(longer));
	Blob many = data;
	test::put32(many, 0, 0x10000000);
	PT_CHECK(!formats::readEvents(many));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("event_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	fs::Tree tree(*image);
	auto files = tree.archive("fielddata/eventdata/zone_event.narc");
	PT_CHECK(files.has_value());
	if (!files)
		return;
	std::size_t read = 0, people = 0, warps = 0;
	for (std::size_t i = 0; i < files->size(); ++i) {
		auto e = formats::readEvents(*files->member(i));
		PT_CHECK(e.has_value());
		if (!e)
			continue;
		++read;
		people += e->people.size();
		warps += e->warps.size();
	}
	PT_CHECK(read == 534 && people == 3555 && warps == 1213);
	std::printf("event_test: player's ROM: %zu files, %zu people, %zu warps\n", read, people, warps);
}

}  // namespace

int main() {
	reads();
	refuses();
	playersRom();
	return test::finish("event_test");
}
