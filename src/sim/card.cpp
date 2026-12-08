#include "sim/card.h"

#include "formats/dex.h"

#include <algorithm>
#include <format>

namespace pt::sim::card {

namespace {

using rom::Error;
using rom::fits;
using rom::le16;
using rom::le32;

// The record's fields (trainer-card.md, The record).
constexpr std::size_t kNameAt = 0x08, kMoneyAt = 0x1C, kDexAt = 0x20, kScoreAt = 0x24, kIdAt = 0x28, kHoursAt = 0x2A,
					  kFameHourAt = 0x2C, kMinutesAt = 0x2E, kStartedAt = 0x2F, kFameAt = 0x32, kFameMinuteAt = 0x35,
					  kLinkedAt = 0x38, kWinsAt = 0x3C, kLossesAt = 0x40, kTradesAt = 0x44, kBadgesAt = 0x48, kSignatureAt = 0x68;
constexpr std::uint8_t kOwnBit = 0x01, kClockBit = 0x02, kFemaleBit = 0x04, kDexBit = 0x08;

// Each link count: the records it sums, and its most.
struct Sum {
	std::array<std::uint8_t, 6> ids;
	std::size_t count;
	std::uint32_t most;
};
constexpr Sum kLinked{{0x20, 0x19, 0x14, 0x18, 0x5B, 0x13}, 6, 999'999};
constexpr Sum kWins{{0x15, 0x1A}, 2, 9'999};
constexpr Sum kLosses{{0x16, 0x1B}, 2, 9'999};
constexpr Sum kTrades{{0x13, 0x18}, 2, 99'999};
constexpr std::uint16_t kScoreRecord = 1;

std::uint32_t sum(const std::array<std::uint32_t, formats::recordCount> &records, const Sum &s) {
	std::uint64_t total = 0;
	for (std::size_t i = 0; i < s.count; ++i) {
		total += records[s.ids[i]];
	}
	return static_cast<std::uint32_t>(std::min<std::uint64_t>(total, s.most));
}

bool bit(std::span<const std::uint8_t> bits, std::uint16_t species) {
	return (bits[(species - 1u) / 8u] >> (species - 1u) % 8u & 1) != 0;
}

bool flag(const formats::Save &save, std::uint16_t n) {
	return n / 8u < save.flags.size() && (save.flags[n / 8u] >> n % 8u & 1) != 0;
}

std::uint32_t dexCount(const formats::Save &save, std::span<const std::uint16_t> regional) {
	std::uint32_t count = 0;
	for (std::uint16_t s = 1; s <= formats::dex::speciesCount; ++s) {
		if (bit(save.dexSeen, s) && (save.dexNational != 0 || (s < regional.size() && regional[s] != 0))) {
			++count;
		}
	}
	return count;
}

constexpr std::array<std::uint16_t, 11> kNotCounted{151, 249, 250, 251, 385, 386, 489, 490, 491, 492, 493};
constexpr std::uint32_t kAllCaught = 482, kStarValue = 100, kStarCount = 50, kCountBits = 0xFFFFF;
constexpr std::uint16_t kFirstContestFlag = 0x968, kLastContestFlag = 0x96C;

}  // namespace

std::uint8_t stars(const formats::Save &save) {
	unsigned n = flag(save, kFameFlag) ? 1 : 0;
	std::uint32_t caught = 0;
	for (std::uint16_t s = 1; s <= formats::dex::speciesCount; ++s) {
		if (bit(save.dexCaught, s) && bit(save.dexSeen, s) && std::ranges::find(kNotCounted, s) == kNotCounted.end()) {
			++caught;
		}
	}
	n += caught >= kAllCaught ? 1 : 0;
	bool streak = false;
	for (std::size_t i = 0; i < save.starValues.size(); i += 2) {
		streak = streak || save.starValues[i] >= kStarValue;
	}
	n += streak ? 1 : 0;
	bool contest = false;
	for (std::uint16_t f = kFirstContestFlag; f <= kLastContestFlag; ++f) {
		contest = contest || flag(save, f);
	}
	n += contest ? 1 : 0;
	n += (save.starWord & kCountBits) >= kStarCount ? 1 : 0;
	return static_cast<std::uint8_t>(n);
}

Moment momentOf(std::uint64_t seconds) {
	std::uint64_t days = seconds / 86'400;
	const std::uint64_t rest = seconds % 86'400;
	Moment out;
	out.hour = static_cast<std::uint16_t>(rest / 3600);
	out.minute = static_cast<std::uint8_t>(rest / 60 % 60);
	unsigned year = 0;
	for (;;) {
		const unsigned length = year % 4 == 0 ? 366 : 365;  // 2000-2099 leap years are every fourth
		if (days < length || year == 255) {
			break;
		}
		days -= length;
		++year;
	}
	const std::array<unsigned, 12> months{31, year % 4 == 0 ? 29u : 28u, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	unsigned month = 0;
	while (month < 11 && days >= months[month]) {
		days -= months[month++];
	}
	out.date = Date{static_cast<std::uint8_t>(year), static_cast<std::uint8_t>(month + 1), static_cast<std::uint8_t>(days + 1)};
	return out;
}

Result<Card> build(const formats::Save &save, std::span<const std::uint16_t> regional) {
	// A new game has no records section yet: every record is 0.
	const bool none = std::ranges::all_of(save.records, [](std::uint8_t b) { return b == 0; });
	auto records = none ? Result<std::array<std::uint32_t, formats::recordCount>>{} : formats::readRecords(save.records);
	if (!records) {
		return std::unexpected(records.error());
	}
	Card c;
	c.region = save.region;
	c.stars = stars(save);
	c.female = save.gender != 0;
	c.dex = save.dexGiven != 0;
	c.name = save.name;
	c.money = save.money;
	c.dexCount = dexCount(save, regional);
	c.score = (*records)[kScoreRecord];
	c.id = static_cast<std::uint16_t>(save.trainerId);
	c.hours = save.playHours;
	c.minutes = save.playMinutes;
	c.started = momentOf(save.started).date;
	if (flag(save, kFameFlag)) {
		const Moment fame = momentOf(save.fameEntered);
		c.fame = fame.date;
		c.fameHour = fame.hour;
		c.fameMinute = fame.minute;
	}
	c.linked = sum(*records, kLinked);
	c.wins = sum(*records, kWins);
	c.losses = sum(*records, kLosses);
	c.trades = sum(*records, kTrades);
	for (std::size_t i = 0; i < c.badges.size(); ++i) {
		c.badges[i] = le32(save.cardCase, 4 * i) << 1 | (save.badges >> i & 1u);
	}
	std::copy_n(save.cardCase.begin() + formats::signatureAt, formats::signatureBytes, c.signature.begin());
	return c;
}

Result<Card> readRecord(rom::Bytes r) {
	if (!fits(r, 0, kRecordBytes)) {
		return std::unexpected(Error{std::format("card record: {} bytes, not {:#x}", r.size(), kRecordBytes)});
	}
	Card c;
	c.version = r[0];
	c.region = r[1];
	c.stars = r[3];
	c.own = (r[4] & kOwnBit) != 0;
	c.liveClock = (r[4] & kClockBit) != 0;
	c.female = (r[4] & kFemaleBit) != 0;
	c.dex = (r[4] & kDexBit) != 0;
	for (std::size_t i = 0; i < c.name.size(); ++i) {
		c.name[i] = le16(r, kNameAt + 2 * i);
	}
	c.money = le32(r, kMoneyAt);
	c.dexCount = le32(r, kDexAt);
	c.score = le32(r, kScoreAt);
	c.id = le16(r, kIdAt);
	c.hours = le16(r, kHoursAt);
	c.fameHour = le16(r, kFameHourAt);
	c.minutes = r[kMinutesAt];
	c.started = Date{r[kStartedAt], r[kStartedAt + 1], r[kStartedAt + 2]};
	c.fame = Date{r[kFameAt], r[kFameAt + 1], r[kFameAt + 2]};
	c.fameMinute = r[kFameMinuteAt];
	c.linked = le32(r, kLinkedAt);
	c.wins = le32(r, kWinsAt);
	c.losses = le32(r, kLossesAt);
	c.trades = le32(r, kTradesAt);
	for (std::size_t i = 0; i < c.badges.size(); ++i) {
		c.badges[i] = le32(r, kBadgesAt + 4 * i);
	}
	std::copy_n(r.begin() + kSignatureAt, formats::signatureBytes, c.signature.begin());
	return c;
}

}  // namespace pt::sim::card
