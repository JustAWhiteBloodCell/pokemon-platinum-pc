#include "formats/save.h"

// Save section 0x19, block 0 + 0x7F24, and section 22, + 0x64EC (saves.md, Block 0).
namespace pt::formats {

namespace {

// Today's number (+ 0 and + 4, the swarm's word; script-commands/200-299.md, Command 227; berries.md, A new day), the
// garden's picks (+ 0xC; 400-499.md, Commands 492 and 493), 539's mark (+ 0x14E; 500-599.md, Command 539) and a repel's
// steps left (+ 0x14F; field-menus.md, Repel).
constexpr std::size_t dayWordAt = 0x7F24;
constexpr std::size_t swarmWordAt = 0x7F28, gardenPicksAt = 0x7F30, swarmsStartedAt = 0x8072, repelAt = 0x8073;
// The roaming Pokémon's zones (+ 0xC8 and + 0xCC), records (+ 0xD0) and entries (+ 0x148).
constexpr std::size_t roamPresentAt = 0x7FEC, roamPreviousAt = 0x7FF0, roamersAt = 0x7FF4, roamerBytes = 0x14;
constexpr std::size_t roamerEntriesAt = 0x806C;
// The Poké Radar's best chains (+ 0xBC) and its charge (+ 0x150).
constexpr std::size_t radarChainsAt = 0x7FE0, radarChargeAt = 0x8074;

// Chatot's recorded cry: a u32, 1 when there is one, then its samples (sound.md, Chatot's recorded cry).
constexpr std::size_t chatterAt = 0x64EC, chatterCodesAt = chatterAt + 4;

}  // namespace

Result<void> readDaily(Bytes block0, Save &s) {
	if (block0.size() <= radarChargeAt) {
		return std::unexpected(rom::Error{"save: block 0 ends before section 0x19"});
	}
	s.swarmWord = rom::le32(block0, swarmWordAt);
	s.dayWord = rom::le32(block0, dayWordAt);
	for (std::size_t i = 0; i < s.gardenPicks.size(); ++i) {
		s.gardenPicks[i] = rom::le16(block0, gardenPicksAt + 2 * i);
	}
	s.swarmsStarted = block0[swarmsStartedAt];
	s.repel = block0[repelAt];
	s.radarCharge = block0[radarChargeAt];
	for (std::size_t i = 0; i < s.radarChains.size(); ++i) {
		s.radarChains[i] = {.species = rom::le16(block0, radarChainsAt + 4 * i),
							.length = rom::le16(block0, radarChainsAt + 4 * i + 2)};
	}
	s.roamPresent = rom::le32(block0, roamPresentAt);
	s.roamPrevious = rom::le32(block0, roamPreviousAt);
	for (std::size_t i = 0; i < s.roamers.size(); ++i) {
		const std::size_t at = roamersAt + roamerBytes * i;
		s.roamers[i] = {.zone = rom::le32(block0, at),
						.ivs = rom::le32(block0, at + 4),
						.personality = rom::le32(block0, at + 8),
						.species = rom::le16(block0, at + 0xC),
						.hp = rom::le16(block0, at + 0xE),
						.level = block0[at + 0x10],
						.status = block0[at + 0x11],
						.active = block0[at + 0x12],
						.entry = block0[roamerEntriesAt + i]};
	}
	if (rom::le32(block0, chatterAt) == 1) {
		const Bytes codes = block0.subspan(chatterCodesAt, chatterBytes);
		s.chatter.assign(codes.begin(), codes.end());
	}
	return {};
}

void writeDaily(std::uint8_t *block0, const Save &s) {
	const auto put32 = [&](std::size_t at, std::uint32_t v) {
		for (std::size_t i = 0; i < sizeof v; ++i) {
			block0[at + i] = static_cast<std::uint8_t>(v >> 8 * i);
		}
	};
	put32(swarmWordAt, s.swarmWord);
	put32(dayWordAt, s.dayWord);
	for (std::size_t i = 0; i < s.gardenPicks.size(); ++i) {
		block0[gardenPicksAt + 2 * i] = static_cast<std::uint8_t>(s.gardenPicks[i]);
		block0[gardenPicksAt + 2 * i + 1] = static_cast<std::uint8_t>(s.gardenPicks[i] >> 8);
	}
	block0[swarmsStartedAt] = s.swarmsStarted;
	block0[repelAt] = s.repel;
	block0[radarChargeAt] = s.radarCharge;
	for (std::size_t i = 0; i < s.radarChains.size(); ++i) {
		put32(radarChainsAt + 4 * i, s.radarChains[i].species | std::uint32_t{s.radarChains[i].length} << 16);
	}
	put32(roamPresentAt, s.roamPresent);
	put32(roamPreviousAt, s.roamPrevious);
	for (std::size_t i = 0; i < s.roamers.size(); ++i) {
		const std::size_t at = roamersAt + roamerBytes * i;
		const Save::Roamer &r = s.roamers[i];
		put32(at, r.zone);
		put32(at + 4, r.ivs);
		put32(at + 8, r.personality);
		put32(at + 0xC, r.species | std::uint32_t{r.hp} << 16);
		block0[at + 0x10] = r.level;
		block0[at + 0x11] = r.status;
		block0[at + 0x12] = r.active;
		block0[roamerEntriesAt + i] = r.entry;
	}
}

}  // namespace pt::formats
