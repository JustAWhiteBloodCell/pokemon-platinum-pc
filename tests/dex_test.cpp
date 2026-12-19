// The Pokédex's lists and regional order, and what the screen lists, on synthetic data built here; and, when PT_ROM
// names the player's ROM, its own, with the cases tools/harness/dex_list.py ran.

#include <algorithm>
#include <cstdlib>
#include <numeric>

#include "formats/dex.h"
#include "fs/tree.h"
#include "rom_fixture.h"
#include "sim/dex.h"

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

// 58 members that read: species s 10 + s tall and 20 + s heavy, shape s % 14, size value k (member 3 + k) 100 k + s;
// every list the national order but the groups, which share it out.
std::vector<Blob> members() {
	std::vector<Blob> m(dex::listMembers);
	for (std::uint32_t s = 0; s <= dex::speciesCount; ++s) {
		test::append32(m[0], 10 + s);
		test::append32(m[1], 20 + s);
		m[2].push_back(static_cast<std::uint8_t>(s % dex::shapeCount));
		for (std::size_t k = 0; k < dex::Lists{}.sizes.size(); ++k)
			test::append16(m[3 + k], static_cast<std::uint16_t>(100 * k + s));
	}
	std::vector<std::uint16_t> all(dex::speciesCount);
	std::iota(all.begin(), all.end(), std::uint16_t{1});
	for (std::size_t i = 11; i <= 17; ++i)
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
	PT_CHECK(l->sizes[0][387] == 387 && l->sizes[7][1] == 701 && l->sizes[1].size() == 494);
	PT_CHECK(l->initials[0] == dex::Species{18} && l->types[16] == dex::Species{43} && l->shapes[13] == dex::Species{57});

	auto fewer = m;
	fewer.pop_back();
	PT_CHECK(!read(fewer));
	auto shortHeight = m;
	shortHeight[0].pop_back();
	PT_CHECK(!read(shortHeight));
	auto shortSize = m;
	shortSize[9].pop_back();
	PT_CHECK(!read(shortSize));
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

sim::dex::Bits bits(std::initializer_list<std::uint16_t> species) {
	sim::dex::Bits b{};
	for (const std::uint16_t s : species)
		sim::dex::mark(b, s);
	return b;
}

std::vector<std::uint16_t> speciesOf(const sim::dex::Listing &l) {
	std::vector<std::uint16_t> out;
	for (const auto &e : l.entries)
		out.push_back(e.species);
	return out;
}

using Rows = std::vector<std::optional<std::uint16_t>>;

void listing() {
	using sim::dex::Search;
	using sim::dex::Sort;
	dex::Lists l;
	l.national = {1, 2, 3, 4, 5, 6};
	l.regional = {3, 1, 5, 2};
	l.byName = {5, 3, 1, 2, 4, 6};
	l.heaviest = {2, 1, 3, 4, 5, 6};
	l.lightest = l.tallest = l.shortest = l.national;
	l.initials[0] = {5, 1};
	l.types[0] = {1, 2, 3};
	l.shapes[0] = {3, 5};
	const auto seen = bits({1, 2, 3, 5}), caught = bits({2, 3, 4});

	auto regional = sim::dex::list(l, seen, caught, false, {}, false);
	PT_CHECK(regional && regional->entries == (std::vector<sim::dex::Entry>{{3, true}, {1, false}, {5, false}, {2, true}}));
	PT_CHECK(regional && regional->rows == (Rows{0, 1, 2, 3}) && regional->caught() == 2);
	auto national = sim::dex::list(l, seen, caught, true, {}, false);
	PT_CHECK(national && speciesOf(*national) == (std::vector<std::uint16_t>{1, 2, 3, 5}));
	PT_CHECK(national && national->rows == (Rows{0, 1, 2, std::nullopt, 3}));
	auto searching = sim::dex::list(l, seen, caught, true, {}, true);
	PT_CHECK(searching && searching->rows == (Rows{0, 1, 2, 3}));

	auto name = sim::dex::list(l, seen, caught, true, {.sort = Sort::name}, false);
	PT_CHECK(name && speciesOf(*name) == (std::vector<std::uint16_t>{5, 3, 1, 2}) && name->rows == (Rows{0, 1, 2, 3}));
	auto heavy = sim::dex::list(l, seen, caught, true, {.sort = Sort::heaviest}, false);
	PT_CHECK(heavy && speciesOf(*heavy) == (std::vector<std::uint16_t>{2, 3}));
	auto initials = sim::dex::list(l, seen, caught, true, {.initials = 1}, false);
	PT_CHECK(initials && speciesOf(*initials) == (std::vector<std::uint16_t>{1, 5}));
	auto type = sim::dex::list(l, seen, caught, true, {.sort = Sort::name, .type1 = 1}, false);
	PT_CHECK(type && speciesOf(*type) == (std::vector<std::uint16_t>{3, 2}));
	auto shape = sim::dex::list(l, seen, caught, false, {.shape = 1}, false);
	PT_CHECK(shape && speciesOf(*shape) == (std::vector<std::uint16_t>{3, 5}));
	auto none = sim::dex::list(l, seen, caught, true, {.type2 = 2}, false);
	PT_CHECK(none && none->entries.empty() && none->rows.empty());
	auto unseen = sim::dex::list(l, {}, caught, true, {}, false);
	PT_CHECK(unseen && unseen->rows.empty());

	PT_CHECK(!sim::dex::list(l, seen, caught, true, {.initials = 10}, false));
	PT_CHECK(!sim::dex::list(l, seen, caught, true, {.type1 = 18}, false));
	PT_CHECK(!sim::dex::list(l, seen, caught, true, {.shape = 15}, false));
	PT_CHECK(!sim::dex::list(l, seen, caught, true, {.sort = static_cast<Sort>(6)}, false));
	sim::dex::Bits b{};
	sim::dex::mark(b, 0);
	sim::dex::mark(b, 513);
	PT_CHECK(b == sim::dex::Bits{} && !sim::dex::marked(b, 0) && !sim::dex::marked(b, 513));
}

// The section's layout, and the records dex_records.py saw the game write for given Pokémon (each form 0, English),
// then the rule's other branches.
void records() {
	using sim::dex::Sighting;
	const dex::Record fresh;
	const auto bytes = dex::writeRecord(fresh);
	PT_CHECK(bytes[0] == 0xFE && bytes[3] == 0xBE && bytes[0x43] == 0xFF && bytes[0x83] == 0xFF && bytes[0x42] == 0);
	PT_CHECK(bytes[0x108] == 0xFF && bytes[0x10B] == 0xFF && bytes[0x127] == 0xFF && bytes[0x128] == 0);
	PT_CHECK(bytes[0x31B] == 0 && bytes[0x31C] == 0xFF && bytes[0x321] == 0xFF && bytes[0x322] == 0);
	auto back = dex::readRecord(bytes);
	PT_CHECK(back && *back == fresh);
	auto changed = bytes;
	changed[0x31B] = 1;
	changed[0x200] = 6;
	auto read = dex::readRecord(changed);
	PT_CHECK(read && read->national == 1 && read->languages[0xD8] == 6 && dex::writeRecord(*read) == changed);
	PT_CHECK(!dex::readRecord(rom::Bytes(bytes).first(dex::recordSize - 1)));
	changed[0] = 0;
	PT_CHECK(!dex::readRecord(changed));


	dex::Record r;
	sim::dex::recordCatch(r, Sighting{403, 1, 0});
	sim::dex::recordCatch(r, Sighting{403, 2, 1});
	PT_CHECK(!sim::dex::marked(r.gender, 403) && sim::dex::marked(r.otherGender, 403) && r.languages[403] == 2);
	PT_CHECK(sim::dex::marked(r.caught, 403) && sim::dex::marked(r.seen, 403));
	dex::Record f;
	sim::dex::recordCatch(f, Sighting{403, 1, 1});
	sim::dex::recordCatch(f, Sighting{403, 2, 0});
	PT_CHECK(sim::dex::marked(f.gender, 403) && !sim::dex::marked(f.otherGender, 403));
	for (int i = 0; i < 3; ++i)
		sim::dex::recordCatch(r, Sighting{201, static_cast<std::uint32_t>(i)});
	PT_CHECK(r.unown[0] == 0 && r.unown[1] == 0xFF);
	sim::dex::recordCatch(r, Sighting{327, 0x1234, 1});
	sim::dex::recordCatch(r, Sighting{327, 0x5678, 1});
	PT_CHECK(r.spinda == 0x1234);
	sim::dex::recordCatch(r, Sighting{81, 9, 2});
	PT_CHECK(!sim::dex::marked(r.gender, 81) && !sim::dex::marked(r.otherGender, 81));
	for (const std::uint16_t s : {std::uint16_t{412}, std::uint16_t{422}, std::uint16_t{479}})
		sim::dex::recordCatch(r, Sighting{s});
	PT_CHECK(r.burmy == 0xFC && r.shellos == 0xFC && r.rotom == 0xFFFFFFF8);

	sim::dex::see(r, Sighting{422, 0, 0, 1});
	sim::dex::see(r, Sighting{422, 0, 0, 0});
	sim::dex::see(r, Sighting{412, 0, 1, 1});
	sim::dex::see(r, Sighting{412, 0, 1, 0});
	sim::dex::see(r, Sighting{479, 0, 2, 5});
	sim::dex::see(r, Sighting{201, 0, 2, 7});
	sim::dex::see(r, Sighting{386, 0, 2, 2});
	sim::dex::see(r, Sighting{386, 0, 2, 3});
	sim::dex::see(r, Sighting{487, 0, 2, 1});
	PT_CHECK(r.shellos == 0xFE && r.burmy == 0xF4 && r.rotom == 0xFFFFFFE8 && r.unown[1] == 7);
	PT_CHECK(r.caught.back() == 0x32 && r.seen.back() == 0xFF && r.giratina == 0xFF);
	PT_CHECK(sim::dex::marked(r.seen, 386) && !sim::dex::marked(r.caught, 386) && r.languages[386] == 0);
	const auto before = r;
	sim::dex::see(r, Sighting{0});
	sim::dex::recordCatch(r, Sighting{494});
	PT_CHECK(r == before);
	sim::dex::recordCatch(r, Sighting{25, 0, 0, 0, 6});
	PT_CHECK(r.languages[25] == 0 && sim::dex::marked(r.caught, 25));
}

// Area lists built here; the groups dex_area.py saw the page load (time 1); the banks dex_entry.py saw.
void areas() {
	std::vector<Blob> m(dex::areaFirst + dex::areaGroups * dex::areaSpecies);
	for (auto &b : m)
		test::append32(b, 0);
	Blob &starly = m[dex::areaFirst + 6 * dex::areaSpecies + 396];
	starly.clear();
	for (const std::uint32_t a : {12u, 16u, 0u})
		test::append32(starly, a);
	const auto read = [](const std::vector<Blob> &v) {
		std::vector<rom::Bytes> spans(v.begin(), v.end());
		return dex::readAreas(spans);
	};
	auto a = read(m);
	PT_CHECK(a && (*a)[6][396] == (std::vector<std::uint8_t>{12, 16}) && (*a)[0][396].empty());
	auto fewer = m;
	fewer.pop_back();
	PT_CHECK(!read(fewer));
	for (const std::uint32_t bad : {51u, 11u, 12u}) {
		auto wrong = m;
		Blob &b = wrong[dex::areaFirst + 6 * dex::areaSpecies + 396];
		test::put32(b, 4, bad);
		PT_CHECK(!read(wrong));
	}
	auto open = m;
	open[10].assign({1, 0, 0, 0});
	PT_CHECK(!read(open));
	auto odd = m;
	odd[10].push_back(0);
	PT_CHECK(!read(odd));
	dex::Record r;
	PT_CHECK((sim::dex::entryText(r, 2) == sim::dex::EntryText{706, 711, 710, 708}));
	PT_CHECK(sim::dex::entryText(r, 1)->entry == 705 && sim::dex::entryText(r, 5)->entry == 702 &&
			 sim::dex::entryText(r, 4)->entry == 703 && sim::dex::entryText(r, 7)->entry == 704);
	PT_CHECK(!sim::dex::entryText(r, 6) && !sim::dex::entryText(r, 0));
	sim::dex::mark(r.seen, 487);
	PT_CHECK((sim::dex::entryText(r, 3) == sim::dex::EntryText{701, 711, 709, 707}));
	r.giratina = 0xFC;
	PT_CHECK((sim::dex::entryText(r, 2) == sim::dex::EntryText{706, 711, 710, 708}));
	PT_CHECK((sim::dex::areaGroups(1, false) == std::array<std::uint8_t, 4>{1, 6, 3, 8}));
	PT_CHECK((sim::dex::areaGroups(1, true) == std::array<std::uint8_t, 4>{1, 6, 4, 9}));
}

// The lists dex_list.py saw the game build: Turtwig, Piplup and Psyduck caught; Chimchar, Starly and Bidoof seen;
// Shinx's caught bit without its seen bit.
void romListing(const dex::Lists &l) {
	using sim::dex::Search;
	using sim::dex::Sort;
	using V = std::vector<std::uint16_t>;
	const auto seen = bits({387, 390, 393, 396, 399, 54}), caught = bits({387, 393, 54, 403});
	const auto got = [&](bool national, Search s, bool searching = false) {
		auto r = sim::dex::list(l, seen, caught, national, s, searching);
		PT_CHECK(r.has_value());
		return r ? *r : sim::dex::Listing{};
	};
	auto regional = got(false, {});
	PT_CHECK(speciesOf(regional) == (V{387, 390, 393, 396, 399, 54}) && regional.caught() == 3);
	const auto psyduck = static_cast<std::size_t>(std::ranges::find(l.regional, 54) - l.regional.begin());
	PT_CHECK(regional.rows.size() == psyduck + 1 && regional.rows[3] == 1 && !regional.rows[4] && regional.rows[12] == 4);
	PT_CHECK(regional.rows.back() == 5);
	auto national = got(true, {});
	PT_CHECK(speciesOf(national) == (V{54, 387, 390, 393, 396, 399}) && national.rows.size() == 399);
	PT_CHECK(national.rows[53] == 0 && national.rows[386] == 1 && !national.rows[0]);
	PT_CHECK(speciesOf(got(true, {.sort = Sort::name})) == (V{399, 390, 393, 54, 396, 387}));
	PT_CHECK(speciesOf(got(true, {.sort = Sort::heaviest})) == (V{54, 387, 393}));
	PT_CHECK(speciesOf(got(true, {.sort = Sort::lightest})) == (V{393, 387, 54}));
	PT_CHECK(speciesOf(got(true, {.sort = Sort::tallest})) == (V{54, 387, 393}));
	PT_CHECK(speciesOf(got(true, {.sort = Sort::shortest})) == (V{387, 393, 54}));
	PT_CHECK(got(false, {}, true).rows.size() == 6);
	PT_CHECK(speciesOf(got(false, {.type1 = 12})) == (V{387}) && speciesOf(got(false, {.type2 = 12})) == (V{387}));
	PT_CHECK(got(false, {.type1 = 10}).entries.empty() && got(false, {.type1 = 11, .type2 = 12}).entries.empty());
	PT_CHECK(speciesOf(got(true, {.sort = Sort::name, .type1 = 11})) == (V{393, 54}));
	PT_CHECK(speciesOf(got(false, {.initials = 1})) == (V{390, 399}));
	PT_CHECK(speciesOf(got(true, {.sort = Sort::name, .initials = 6})) == (V{393, 54}));
	PT_CHECK(got(false, {.initials = 5}).entries.empty());
	const auto starly = static_cast<std::uint8_t>(l.shape[396] + 1);
	PT_CHECK(speciesOf(got(false, {.shape = starly})) == (V{396}));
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
		romListing(*l);
	}
	auto enc = tree.archive("application/zukanlist/zkn_data/zukan_enc_platinum.narc");
	PT_CHECK(enc.has_value());
	if (enc) {
		std::vector<rom::Bytes> m;
		for (std::size_t i = 0; i < enc->size(); ++i)
			if (auto member = enc->member(i))
				m.push_back(*member);
		auto a = dex::readAreas(m);
		PT_CHECK(a && (*a)[1][396] == std::vector<std::uint8_t>{17} && (*a)[9][396] == (std::vector<std::uint8_t>{14, 15}));
	}
}

}  // namespace

int main() {
	lists();
	regionalOrder();
	listing();
	records();
	areas();
	playersRom();
	return test::finish("dex_test");
}
