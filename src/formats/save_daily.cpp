#include "formats/save.h"

// Save section 0x19, block 0 + 0x7F24, and section 22, + 0x64EC (saves.md, Block 0).
namespace pt::formats {

namespace {

// Today's swarm word (+ 4; script-commands/200-299.md, Command 227), the garden's picks (+ 0xC; 400-499.md, Commands 492
// and 493), 539's mark (+ 0x14E; 500-599.md, Command 539) and a repel's steps left (+ 0x14F; field-menus.md, Repel).
constexpr std::size_t swarmWordAt = 0x7F28, gardenPicksAt = 0x7F30, swarmsStartedAt = 0x8072, repelAt = 0x8073;

// Chatot's recorded cry: a u32, 1 when there is one, then its samples (sound.md, Chatot's recorded cry).
constexpr std::size_t chatterAt = 0x64EC, chatterCodesAt = chatterAt + 4;

}  // namespace

Result<void> readDaily(Bytes block0, Save &s) {
	if (block0.size() <= repelAt) {
		return std::unexpected(rom::Error{"save: block 0 ends before section 0x19"});
	}
	s.swarmWord = rom::le32(block0, swarmWordAt);
	for (std::size_t i = 0; i < s.gardenPicks.size(); ++i) {
		s.gardenPicks[i] = rom::le16(block0, gardenPicksAt + 2 * i);
	}
	s.swarmsStarted = block0[swarmsStartedAt];
	s.repel = block0[repelAt];
	if (rom::le32(block0, chatterAt) == 1) {
		const Bytes codes = block0.subspan(chatterCodesAt, chatterBytes);
		s.chatter.assign(codes.begin(), codes.end());
	}
	return {};
}

void writeDaily(std::uint8_t *block0, const Save &s) {
	for (std::size_t i = 0; i < s.gardenPicks.size(); ++i) {
		block0[gardenPicksAt + 2 * i] = static_cast<std::uint8_t>(s.gardenPicks[i]);
		block0[gardenPicksAt + 2 * i + 1] = static_cast<std::uint8_t>(s.gardenPicks[i] >> 8);
	}
	block0[swarmsStartedAt] = s.swarmsStarted;
	block0[repelAt] = s.repel;
}

}  // namespace pt::formats
