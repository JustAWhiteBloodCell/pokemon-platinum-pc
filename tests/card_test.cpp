// The trainer card's record from the save (docs/re/trainer-card.md) on synthetic saves: the records' cipher, dates,
// stars, the Pokédex count, the link sums and the badges. tools/harness/card_picture.py with card_screen_view
// compares the record with the game's.

#include <cstdio>
#include <vector>

#include "rom_fixture.h"
#include "sim/card.h"

using namespace pt;

namespace {

using Records = std::array<std::uint32_t, formats::recordCount>;

// A records section as the game stores it: the values, their byte sum as the checksum, encrypted from the seed made
// of the checksum and `key`.
std::array<std::uint8_t, formats::recordsBytes> sealed(const Records &values, std::uint16_t key) {
	std::array<std::uint8_t, formats::recordsBytes> s{};
	auto put = [&](std::size_t at, std::uint32_t v, std::size_t bytes) {
		for (std::size_t i = 0; i < bytes; ++i) {
			s[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
		}
	};
	for (std::size_t id = 0; id < values.size(); ++id) {
		if (id < 0x47) {
			put(4 * id, values[id], 4);
		} else {
			put(0x11C + 2 * (id - 0x47), values[id], 2);
		}
	}
	std::uint16_t sum = 0;
	for (std::size_t i = 4; i < 0x1B8; ++i) {
		sum = static_cast<std::uint16_t>(sum + s[i]);
	}
	put(0x1B8, sum, 2);
	put(0x1BA, key, 2);
	std::uint32_t x = sum | std::uint32_t{key} << 16;
	for (std::size_t i = 4; i < 0x1B8; i += 2) {
		x = x * 0x41C64E6Du + 0x6073u;
		const auto v = static_cast<std::uint16_t>(static_cast<std::uint32_t>(s[i] | s[i + 1] << 8) ^ (x >> 16));
		s[i] = static_cast<std::uint8_t>(v);
		s[i + 1] = static_cast<std::uint8_t>(v >> 8);
	}
	return s;
}

void setFlag(formats::Save &s, std::uint16_t n) { s.flags[n / 8u] = static_cast<std::uint8_t>(s.flags[n / 8u] | 1u << n % 8u); }

void mark(std::array<std::uint8_t, formats::dexBytes> &bits, std::uint16_t species) { formats::setDexBit(bits, species); }

void records() {
	Records values{};
	values[0] = 7;
	values[1] = 123456789;
	values[0x46] = 0xFFFFFFFF;
	values[0x47] = 0xBEEF;
	values[0x93] = 3;
	const auto bytes = sealed(values, 0x1234);
	auto read = formats::readRecords(bytes);
	PT_CHECK(read && *read == values);
	auto broken = bytes;
	broken[0x20] ^= 1;
	PT_CHECK(!formats::readRecords(broken));
	PT_CHECK(!formats::readRecords(std::span(bytes).first(0x1B0)));

	// Written back with the same key: the result reads as the new values.
	Records next = values;
	next[1] = 5;
	next[0x93] = 0xFFFF;
	auto stored = sealed(values, 0x1234);
	auto written = formats::writeRecords(stored, next);
	PT_CHECK(written && *written == sealed(next, 0x1234));
	PT_CHECK(written && formats::readRecords(*written) == next);
	PT_CHECK(formats::writeRecords(stored, values) == stored);
	// A new game's section of zeros takes key 0.
	const std::array<std::uint8_t, formats::recordsBytes> blank{};
	auto fresh = formats::writeRecords(blank, next);
	PT_CHECK(fresh && *fresh == sealed(next, 0) && formats::readRecords(*fresh) == next);
	Records wide = values;
	wide[0x47] = 0x10000;
	PT_CHECK(!formats::writeRecords(stored, wide));
	PT_CHECK(!formats::writeRecords(broken, values));
	PT_CHECK(!formats::writeRecords(std::span(bytes).first(0x1B0), values));
}

void moments() {
	const sim::card::Moment start = sim::card::momentOf(820584273);  // the harness clock's 2026-01-01 12:04:33
	PT_CHECK((start.date == sim::card::Date{26, 1, 1}) && start.hour == 12 && start.minute == 4);
	PT_CHECK((sim::card::momentOf(0).date == sim::card::Date{0, 1, 1}));
	PT_CHECK((sim::card::momentOf(59 * 86400).date == sim::card::Date{0, 2, 29}));  // 2000 is a leap year
	PT_CHECK((sim::card::momentOf((366 + 59) * 86400).date == sim::card::Date{1, 3, 1}));
	const sim::card::Moment fame = sim::card::momentOf(1005167133);  // 2031-11-07 21:05:33
	PT_CHECK((fame.date == sim::card::Date{31, 11, 7}) && fame.hour == 21 && fame.minute == 5);
}

void stars() {
	formats::Save s;
	PT_CHECK(sim::card::stars(s) == 0);
	setFlag(s, sim::card::kFameFlag);
	PT_CHECK(sim::card::stars(s) == 1);
	setFlag(s, 0x96B);
	setFlag(s, 0x968);
	PT_CHECK(sim::card::stars(s) == 2);  // one star for any of the five flags
	s.starValues[3] = 100;
	PT_CHECK(sim::card::stars(s) == 2);  // the odd values are not tested
	s.starValues[8] = 100;
	PT_CHECK(sim::card::stars(s) == 3);
	s.starWord = 0xFFF00031;
	PT_CHECK(sim::card::stars(s) == 3);  // only the low 20 bits count: 49
	s.starWord = 50;
	PT_CHECK(sim::card::stars(s) == 4);
	for (std::uint16_t species = 1; species <= 493; ++species) {
		if (species != 151 && species != 249 && species != 250 && species != 251 && species != 385 && species != 386 &&
			species < 489) {
			mark(s.dexCaught, species);
			mark(s.dexSeen, species);
		}
	}
	PT_CHECK(sim::card::stars(s) == 5);
	s.dexCaught[0] = static_cast<std::uint8_t>(s.dexCaught[0] & ~1u);
	PT_CHECK(sim::card::stars(s) == 4);
}

void built() {
	formats::Save s;
	s.name = {0x12B, 0x12B, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
	s.trainerId = 0x12345678;
	s.money = 3500;
	s.gender = 1;
	s.region = 2;
	s.badges = 0x05;
	s.playHours = 12;
	s.playMinutes = 34;
	s.dexGiven = 1;
	s.started = 820584273;
	s.fameEntered = 1005167133;
	for (std::size_t i = 0; i < 8; ++i) {
		s.cardCase[4 * i] = static_cast<std::uint8_t>(140 + i);
	}
	s.cardCase[formats::signatureAt] = 0xFF;
	Records values{};
	values[1] = 23;
	values[0x20] = 1, values[0x19] = 2, values[0x14] = 3, values[0x18] = 4, values[0x5B] = 5, values[0x13] = 6;
	values[0x15] = 7, values[0x1A] = 8, values[0x16] = 9, values[0x1B] = 10;
	s.records = sealed(values, 0x55AA);
	mark(s.dexSeen, 387);  // regional
	mark(s.dexSeen, 1);    // not regional
	std::vector<std::uint16_t> regional(494, 0);
	regional[387] = 1;
	auto c = sim::card::build(s, regional);
	PT_CHECK(c.has_value());
	if (!c) {
		return;
	}
	PT_CHECK(c->version == 12 && c->region == 2 && c->own && c->liveClock && c->female && c->dex);
	PT_CHECK(c->name == s.name && c->id == 0x5678 && c->money == 3500 && c->score == 23);
	PT_CHECK(c->hours == 12 && c->minutes == 34);
	PT_CHECK(c->dexCount == 1);
	PT_CHECK((c->started == sim::card::Date{26, 1, 1}));
	PT_CHECK(c->fame.month == 0 && c->fameHour == 0);  // no Hall of Fame flag
	PT_CHECK(c->linked == 21 && c->wins == 15 && c->losses == 19 && c->trades == 10);
	PT_CHECK(c->badges[0] == (140u << 1 | 1) && c->badges[1] == 141u << 1 && c->badges[2] == (142u << 1 | 1));
	PT_CHECK(c->signature[0] == 0xFF && c->signature[1] == 0);
	s.dexNational = 1;
	setFlag(s, sim::card::kFameFlag);
	values[0x15] = 9'999;
	s.records = sealed(values, 0x55AA);
	c = sim::card::build(s, regional);
	PT_CHECK(c && c->dexCount == 2);
	PT_CHECK(c && (c->fame == sim::card::Date{31, 11, 7}) && c->fameHour == 21 && c->fameMinute == 5);
	PT_CHECK(c && c->wins == 9'999);  // capped
	s.records = {};
	c = sim::card::build(s, regional);
	PT_CHECK(c && c->score == 0 && c->linked == 0);  // a new game's records
	s.records[0x10] = 1;
	PT_CHECK(!sim::card::build(s, regional));
}

void record() {
	std::vector<std::uint8_t> r(sim::card::kRecordBytes);
	r[0] = 12, r[1] = 2, r[3] = 4, r[4] = 0x0F;
	r[0x8] = 0x2B, r[0x9] = 0x01;
	r[0x1C] = 0xAC, r[0x1D] = 0x0D;
	r[0x28] = 0x75, r[0x29] = 0x71;
	r[0x2F] = 26, r[0x30] = 1, r[0x31] = 1;
	r[0x48] = 0x18, r[0x49] = 0x01;
	auto c = sim::card::readRecord(r);
	PT_CHECK(c && c->stars == 4 && c->female && c->dex && c->name[0] == 0x12B && c->money == 3500 && c->id == 29045);
	PT_CHECK(c && (c->started == sim::card::Date{26, 1, 1}) && c->badges[0] == 0x118);
	r.pop_back();
	PT_CHECK(!sim::card::readRecord(r));
}

}  // namespace

int main() {
	records();
	moments();
	stars();
	built();
	record();
	return test::finish("card_test");
}
