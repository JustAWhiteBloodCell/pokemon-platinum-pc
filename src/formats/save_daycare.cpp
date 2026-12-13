#include <algorithm>
#include <format>

#include "formats/save.h"

// The Day Care's part of save section 8 (script-commands/400-499.md, The Day Care).
namespace pt::formats {

Result<void> readDayCare(Bytes block0, Save &s) {
	if (block0.size() < dayCareAt + dayCareEggAt + 4) {
		return std::unexpected(rom::Error{"save: block 0 ends before the Day Care"});
	}
	for (std::size_t n = 0; n < dayCareSlots; ++n) {
		const Bytes slot = block0.subspan(dayCareAt + dayCareSlotSize * n, dayCareSlotSize);
		DayCareSlot &d = s.dayCare[n];
		d = {};
		const Bytes entry = slot.first(boxEntrySize);
		if (std::ranges::any_of(entry, [](std::uint8_t v) { return v != 0; })) {
			auto m = readBoxMember(entry);
			if (!m) {
				return std::unexpected(rom::Error{std::format("the Day Care's slot {}: {}", n, m.error().message)});
			}
			if (m->species() != 0) {
				d.pokemon = *m;
			}
		}
		std::ranges::copy(slot.subspan(boxEntrySize, dayCareMailBytes), d.mail.begin());
		d.gained = rom::le32(slot, dayCareGainedAt);
	}
	s.eggWaiting = rom::le32(block0, dayCareAt + dayCareEggAt);
	return {};
}

void writeDayCare(std::uint8_t *block0, const Save &s) {
	const auto put32 = [](std::uint8_t *at, std::uint32_t v) {
		for (std::size_t i = 0; i < 4; ++i) {
			at[i] = static_cast<std::uint8_t>(v >> (8 * i));
		}
	};
	for (std::size_t n = 0; n < dayCareSlots; ++n) {
		std::uint8_t *slot = block0 + dayCareAt + dayCareSlotSize * n;
		const DayCareSlot &d = s.dayCare[n];
		if (d.pokemon) {
			const auto e = writeBoxMember(*d.pokemon);
			std::ranges::copy(e, slot);
		} else {
			std::fill_n(slot, boxEntrySize, std::uint8_t{0});
		}
		std::ranges::copy(d.mail, slot + boxEntrySize);
		put32(slot + dayCareGainedAt, d.gained);
	}
	put32(block0 + dayCareAt + dayCareEggAt, s.eggWaiting);
}

}  // namespace pt::formats
