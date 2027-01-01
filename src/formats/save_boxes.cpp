#include <algorithm>
#include <format>

#include "formats/save.h"

// Block 1, the PC's boxes (docs/re/saves.md, Boxes): the current box, the slots, the boxes' names and wallpapers; and
// block 0's section 32, the six Pokémon of the Pal Park transfer.
namespace pt::formats {
namespace {

using rom::le16, rom::le32, rom::fits;

// The byte of the wallpapers 585's phrases unlocked, a bit each (script-commands/500-599.md, Command 585).
constexpr std::size_t phraseWallpapersAt = 0x121C6;

std::unexpected<rom::Error> fail(std::string message) { return std::unexpected(rom::Error{std::move(message)}); }

void put16(std::uint8_t *at, std::uint32_t v) {
	at[0] = static_cast<std::uint8_t>(v);
	at[1] = static_cast<std::uint8_t>(v >> 8);
}

void put32(std::uint8_t *at, std::uint32_t v) {
	put16(at, v);
	put16(at + 2, v >> 16);
}

}  // namespace

bool neverWritten(Bytes entry) {
	constexpr std::size_t kDataAt = 8;
	return fits(entry, 0, boxEntrySize) && le32(entry, 0) == 0 &&
		   std::ranges::all_of(entry.subspan(kDataAt, boxEntrySize - kDataAt), [](std::uint8_t v) { return v == 0; });
}

Result<PartyMember> readBoxMember(Bytes entry) {
	if (entry.size() != boxEntrySize)
		return fail(std::format("save: a box entry of {} bytes, not {}", entry.size(), boxEntrySize));
	std::array<std::uint8_t, partyEntrySize> whole{};
	std::copy(entry.begin(), entry.end(), whole.begin());
	auto m = readPartyMember(whole);
	if (m)
		m->battle.fill(0);
	return m;
}

std::array<std::uint8_t, boxEntrySize> writeBoxMember(const PartyMember &m) {
	const auto whole = writePartyMember(m);
	std::array<std::uint8_t, boxEntrySize> e{};
	std::copy_n(whole.begin(), boxEntrySize, e.begin());
	return e;
}

Result<void> readBoxBlock(Bytes storage, Save &s) {
	if (!fits(storage, currentBoxAt, 4))
		return fail("save: block 1 ends before the current box");
	s.currentBox = le32(storage, currentBoxAt);
	if (!fits(storage, phraseWallpapersAt, 1))
		return fail("save: block 1 ends before its wallpapers' byte");
	s.phraseWallpapers = storage[phraseWallpapersAt];
	if (!fits(storage, boxWallpapersAt, boxCount))
		return fail("save: block 1 ends before the boxes' wallpapers");
	for (std::size_t box = 0; box < boxCount; ++box) {
		for (std::size_t i = 0; i < boxNameLength; ++i)
			s.boxNames[box][i] = le16(storage, boxNamesAt + box * 2 * boxNameLength + 2 * i);
		s.wallpapers[box] = storage[boxWallpapersAt + box];
	}
	if (s.currentBox >= boxCount)
		return fail(std::format("save: the current box is {}, past the last", s.currentBox));
	for (std::size_t i = 0; i < s.boxes.size(); ++i) {
		const std::size_t at = boxesAt + boxStride * (i / boxSlots) + boxEntrySize * (i % boxSlots);
		if (!fits(storage, at, boxEntrySize))
			return fail("save: the boxes run past block 1");
		const Bytes e = storage.subspan(at, boxEntrySize);
		if (neverWritten(e))
			continue;
		auto m = readBoxMember(e);
		if (!m)
			return fail(std::format("box {} slot {}: {}", i / boxSlots, i % boxSlots, m.error().message));
		if (m->species() != 0)
			s.boxes[i] = *m;
	}
	return {};
}

Result<bool> readTransferFull(Bytes block0) {
	if (!fits(block0, transferAt, transferEntries * partyEntrySize))
		return fail("save: block 0 ends before section 32");
	for (std::size_t i = 0; i < transferEntries; ++i) {
		const Bytes e = block0.subspan(transferAt + i * partyEntrySize, partyEntrySize);
		if (neverWritten(e))
			return false;
		auto m = readPartyMember(e);
		if (!m)
			return fail(std::format("save: section 32's entry {}: {}", i, m.error().message));
		if (m->species() == 0)
			return false;
	}
	return true;
}

void writeBoxBlock(std::uint8_t *storage, const Save &s) {
	put32(storage + currentBoxAt, s.currentBox);
	storage[phraseWallpapersAt] = s.phraseWallpapers;
	for (std::size_t box = 0; box < boxCount; ++box) {
		for (std::size_t i = 0; i < boxNameLength; ++i)
			put16(storage + boxNamesAt + box * 2 * boxNameLength + 2 * i, s.boxNames[box][i]);
		storage[boxWallpapersAt + box] = s.wallpapers[box];
	}
	for (std::size_t i = 0; i < s.boxes.size(); ++i) {
		std::uint8_t *at = storage + boxesAt + boxStride * (i / boxSlots) + boxEntrySize * (i % boxSlots);
		const auto e = writeBoxMember(s.boxes[i] ? *s.boxes[i] : PartyMember{});
		std::copy(e.begin(), e.end(), at);
	}
}

}  // namespace pt::formats
