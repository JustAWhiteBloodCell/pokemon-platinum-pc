// The Pokédex's lists and regional order on synthetic data built here; and, when PT_ROM names the player's ROM, its
// own.

#include <algorithm>
#include <cstdlib>
#include <numeric>

#include "formats/dex.h"
#include "fs/tree.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;
namespace dex = formats::dex;

namespace {

Blob words(const std::vector<std::uint16_t> &v) {
	Blob b;
	for (const std::uint16_t w : v)
		test::append16(b, w);
	return b;
}

// 58 members that read: species s 10 + s tall and 20 + s heavy, shape s % 14; every list the national order but the
// groups, which share it out.
std::vector<Blob> members() {
	std::vector<Blob> m(dex::listMembers);
	for (std::uint32_t s = 0; s <= dex::speciesCount; ++s) {
		test::append32(m[0], 10 + s);
		test::append32(m[1], 20 + s);
		m[2].push_back(static_cast<std::uint8_t>(s % dex::shapeCount));
	}
	std::vector<std::uint16_t> all(dex::speciesCount);
	std::iota(all.begin(), all.end(), std::uint16_t{1});
	for (std::size_t i = 3; i <= 17; ++i)
		m[i] = words(all);
	for (std::size_t g = 18; g < dex::listMembers; ++g)
		m[g] = words({static_cast<std::uint16_t>(g)});
	return m;
}

dex::Result<dex::Lists> read(const std::vector<Blob> &m) {
	std::vector<rom::Bytes> spans(m.begin(), m.end());
	return dex::readLists(spans);
}

void lists() {
	auto m = members();
	auto l = read(m);
	PT_CHECK(l.has_value());
	if (!l)
		return;
	PT_CHECK(l->height[5] == 15 && l->weight[493] == 513 && l->shape[15] == 1 && l->national.size() == 493);
	PT_CHECK(l->initials[0] == dex::Species{18} && l->types[16] == dex::Species{43} && l->shapes[13] == dex::Species{57});

	auto fewer = m;
	fewer.pop_back();
	PT_CHECK(!read(fewer));
	auto shortHeight = m;
	shortHeight[0].pop_back();
	PT_CHECK(!read(shortHeight));
	auto shape = m;
	shape[2][7] = 14;
	PT_CHECK(!read(shape));
	auto zero = m;
	test::put16(zero[13], 0, 0);
	PT_CHECK(!read(zero));
	auto past = m;
	test::put16(past[20], 0, 494);
	PT_CHECK(!read(past));
	auto twice = m;
	test::put16(twice[11], 2, 1);
	PT_CHECK(!read(twice));
	auto odd = m;
	odd[30].push_back(0);
	PT_CHECK(!read(odd));
}

void regionalOrder() {
	auto order = dex::readRegionalOrder(words({493, 387, 388, 63}));
	PT_CHECK(order && *order == (dex::Species{387, 388, 63}));
	PT_CHECK(!dex::readRegionalOrder(words({493})));
	PT_CHECK(!dex::readRegionalOrder(words({493, 387, 387})));
	PT_CHECK(!dex::readRegionalOrder(words({493, 0})));
	Blob odd = words({493, 387});
	odd.push_back(1);
	PT_CHECK(!dex::readRegionalOrder(odd));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("dex_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	fs::Tree tree(*image);
	for (const char *name : {"application/zukanlist/zkn_data/zukan_data.narc",
							 "application/zukanlist/zkn_data/zukan_data_gira.narc"}) {
		auto archive = tree.archive(name);
		PT_CHECK(archive.has_value());
		if (!archive)
			continue;
		std::vector<rom::Bytes> m;
		for (std::size_t i = 0; i < archive->size(); ++i) {
			auto member = archive->member(i);
			PT_CHECK(member.has_value());
			if (member)
				m.push_back(*member);
		}
		auto l = dex::readLists(m);
		PT_CHECK(l.has_value());
		if (!l)
			continue;
		PT_CHECK(l->regional.size() == 210 && std::ranges::is_sorted(l->national));
		PT_CHECK(l->weight[l->heaviest.front()] == *std::ranges::max_element(l->weight));
		auto order = tree.member("poketool/shinzukan.narc", 0);
		auto regional = order ? dex::readRegionalOrder(*order) : std::unexpected(order.error());
		PT_CHECK(regional && *regional == l->regional);
	}
}

}  // namespace

int main() {
	lists();
	regionalOrder();
	playersRom();
	return test::finish("dex_test");
}
