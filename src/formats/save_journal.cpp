#include "formats/save_journal.h"

#include <algorithm>
#include <format>

namespace pt::formats {
namespace {

using rom::le16, rom::le32;

// A page's parts (saves.md, The journal).
constexpr std::size_t kDeedsAt = 4, kPokemonAt = 0x14, kTrainerAt = 0x18, kLinkAt = 0x1C;
static_assert(kLinkAt + journalLinkBytes == journalPageBytes);

// A field of a word: its first bit and its width.
struct Bits {
	unsigned at, width;
	[[nodiscard]] constexpr std::uint32_t mask() const { return (1u << width) - 1; }
	[[nodiscard]] constexpr std::uint32_t get(std::uint32_t word) const { return word >> at & mask(); }
	[[nodiscard]] constexpr std::uint32_t put(std::uint32_t value) const { return (value & mask()) << at; }
};
constexpr Bits kYear{0, 7}, kMonth{7, 4}, kWeekday{11, 3}, kDay{14, 5}, kZone{19, 13};
constexpr Bits kKind{0, 6}, kSecond{6, 10}, kValue{16, 16};

rom::Result<void> holds(std::size_t bytes) {
	constexpr std::size_t kEnd = journalAt + journalPages * journalPageBytes;
	if (bytes < kEnd) {
		return std::unexpected(rom::Error{std::format("save: block 0 of {:#x} bytes ends before the journal does", bytes)});
	}
	return {};
}

void put16(std::uint8_t *at, std::uint32_t v) {
	at[0] = static_cast<std::uint8_t>(v);
	at[1] = static_cast<std::uint8_t>(v >> 8);
}

void put32(std::uint8_t *at, std::uint32_t v) {
	put16(at, v);
	put16(at + 2, v >> 16);
}

}  // namespace

rom::Result<Journal> readJournal(rom::Bytes block0) {
	if (auto ok = holds(block0.size()); !ok) {
		return std::unexpected(ok.error());
	}
	Journal journal;
	for (std::size_t n = 0; n < journalPages; ++n) {
		const rom::Bytes from = block0.subspan(journalAt + n * journalPageBytes, journalPageBytes);
		JournalPage &page = journal[n];
		const std::uint32_t date = le32(from, 0);
		page.year = static_cast<std::uint8_t>(kYear.get(date));
		page.month = static_cast<std::uint8_t>(kMonth.get(date));
		page.weekday = static_cast<std::uint8_t>(kWeekday.get(date));
		page.day = static_cast<std::uint8_t>(kDay.get(date));
		page.zone = static_cast<std::uint16_t>(kZone.get(date));
		for (std::size_t i = 0; i < journalDeeds; ++i) {
			const std::uint32_t word = le32(from, kDeedsAt + 4 * i);
			page.deeds[i] = {static_cast<std::uint8_t>(kKind.get(word)), static_cast<std::uint16_t>(kSecond.get(word)),
							 static_cast<std::uint16_t>(kValue.get(word))};
		}
		page.pokemonKind = from[kPokemonAt];
		page.pokemonLook = from[kPokemonAt + 1];
		page.pokemonSpecies = le16(from, kPokemonAt + 2);
		page.trainer = le16(from, kTrainerAt);
		page.trainerZone = le16(from, kTrainerAt + 2);
		std::ranges::copy(from.subspan(kLinkAt), page.link.begin());
	}
	return journal;
}

rom::Result<void> writeJournal(std::span<std::uint8_t> block0, const Journal &journal) {
	if (auto ok = holds(block0.size()); !ok) {
		return ok;
	}
	for (std::size_t n = 0; n < journalPages; ++n) {
		std::uint8_t *to = block0.data() + journalAt + n * journalPageBytes;
		const JournalPage &page = journal[n];
		put32(to, kYear.put(page.year) | kMonth.put(page.month) | kWeekday.put(page.weekday) | kDay.put(page.day) |
					  kZone.put(page.zone));
		for (std::size_t i = 0; i < journalDeeds; ++i) {
			const JournalDeed &deed = page.deeds[i];
			put32(to + kDeedsAt + 4 * i, kKind.put(deed.kind) | kSecond.put(deed.second) | kValue.put(deed.value));
		}
		to[kPokemonAt] = page.pokemonKind;
		to[kPokemonAt + 1] = page.pokemonLook;
		put16(to + kPokemonAt + 2, page.pokemonSpecies);
		put16(to + kTrainerAt, page.trainer);
		put16(to + kTrainerAt + 2, page.trainerZone);
		std::ranges::copy(page.link, to + kLinkAt);
	}
	return {};
}

}  // namespace pt::formats
