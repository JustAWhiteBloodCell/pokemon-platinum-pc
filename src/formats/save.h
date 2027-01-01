#pragma once

#include <array>
#include <optional>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "formats/berries.h"
#include "formats/save_journal.h"
#include "formats/save_parts.h"
#include "rom/rom.h"

// The game's battery save: halves, blocks, footers and checksums, and the fields of block 0 that the spec places
// (docs/re/saves.md), read and written.
namespace pt::formats {

using rom::Bytes;
using rom::Error;
using rom::Result;

inline constexpr std::size_t kFrontierChallengeBytes = 0x74;  // the Factory's, the longest seen (saves.md)
inline constexpr std::size_t saveChipSize = 0x80000;
inline constexpr std::size_t saveHalfSize = 0x40000;
// Section 16's Poffin case (block 0 + 0x52E8): 100 slots of 8 bytes, a slot free when its first byte is kNoPoffin
// (script-commands/400-499.md, Command 472).
inline constexpr std::size_t kPoffinCaseSlots = 100, kPoffinSlotBytes = 8, kPoffinCaseBytes = 800;
inline constexpr std::uint8_t kNoPoffin = 0x1E;
// The slots of `poffinCase` in use.
[[nodiscard]] inline std::uint8_t poffinsIn(std::span<const std::uint8_t> poffinCase) {
	std::uint8_t n = 0;
	for (std::size_t at = 0; at + kPoffinSlotBytes <= poffinCase.size(); at += kPoffinSlotBytes) {
		n = static_cast<std::uint8_t>(n + (poffinCase[at] != kNoPoffin));
	}
	return n;
}
// DeSmuME appends a footer of its own to the chip's bytes in a .dsv file; it is accepted and ignored.
inline constexpr std::size_t desmumeFooterSize = 122;
inline constexpr std::array<std::size_t, 2> saveBlockOffset{0x0, 0xCF2C};
inline constexpr std::array<std::size_t, 2> saveBlockSize{0xCF2C, 0x121E4};
inline constexpr std::size_t saveFooterSize = 0x14;
inline constexpr std::uint32_t saveFooterMagic = 0x20060623;

// CRC-16/CCITT: polynomial 0x1021, start 0xFFFF, no reflection, no final XOR.
std::uint16_t saveCrc16(Bytes data);

struct SaveFooter {
	std::uint32_t first = 0;   // goes up when both blocks are saved: a block 0 and a block 1 with the same one pair
	std::uint32_t second = 0;  // goes up at each save of its block
	std::uint32_t size = 0;
	std::uint32_t magic = 0;
	std::uint16_t block = 0;
	std::uint16_t crc = 0;
};

// The Hall of Fame (extra save block 0, saves.md, The Hall of Fame): two copies of fameBytes and a 16-byte footer;
// fameEntryCount entries in a ring, the ring's position and the count of entries ever made.
inline constexpr std::array<std::size_t, 2> fameAt{0x20000, 0x60000};
inline constexpr std::size_t fameBytes = 0x2AB0, fameFooterSize = 0x10, fameEntryCount = 30, fameEntryBytes = 0x16C;

// The Hall of Fame's count of entries ever made, from the newer copy whose footer and CRC hold, or 0 when neither
// does, as the game gives (script-commands/600-699.md, Command 655). Refuses a chip too short to hold both copies and
// a ring position past the ring.
Result<std::uint32_t> readFameEntries(Bytes chip);

// The extra save block 1 (saves.md, Extra block 1): two copies of hallBytes and a 16-byte footer, the data a u32 key
// and three columns of 495 u16 cells, cell n being species n's.
inline constexpr std::array<std::size_t, 2> hallAt{0x23000, 0x63000};
inline constexpr std::size_t hallBytes = 0xBA0, hallFooterSize = 0x10, hallCellCount = 494;
inline constexpr std::array<std::size_t, 3> hallColumnsAt{0x004, 0x3E2, 0x7C0};

// The block's cells by column, which 734, 804, 805 and 806 read.
using HallCells = std::array<std::array<std::uint16_t, hallCellCount>, hallColumnsAt.size()>;

// The cells of the copy of extra block 1 that the keys and the half section 10 keeps (in `block0`) name; all 0 when they
// name none that is valid. Refuses a chip too short to hold both copies.
Result<HallCells> readHallCells(Bytes chip, Bytes block0);
// Block 0's sections with a CRC of their own (saves.md, Section CRCs): makes it again in each one of `state` that
// differs from `loaded`, as the game does at a change. Both are block 0 without its footer.
void renewSectionCrcs(std::span<std::uint8_t> state, Bytes loaded);

// Block `id` (0 or 1) whole, footer included. Refuses a block whose footer does not name it, or whose CRC is wrong.
Result<SaveFooter> readSaveFooter(Bytes block, std::size_t id);

// Why a load does not give the newest save (saves.md, Halves and blocks).
enum class SaveFallback : std::uint8_t {
	None,
	Older,    // the blocks' copies do not make a whole newest save: the game says so, and its next save writes both blocks
	Damaged,  // a copy saved later than the loaded one is damaged: the game loads the older one and says nothing
};
// The copy of each block the game loads: its half and its footer. The two may lie in different halves.
struct SaveCopies {
	std::array<std::size_t, 2> halves{};
	std::array<SaveFooter, 2> footers{};
	SaveFallback fallback = SaveFallback::None;
};
// Refuses a short chip, one where a block has no valid copy, and one whose only block 0 pairs with neither block 1.
Result<SaveCopies> chooseSaveCopies(Bytes chip);
// Saves the two blocks' data (without footers) in `chip`, which `from` was chosen in, so that the next load gives them:
// block 0 goes over the copy that was not loaded, and so does block 1 when it changed or the load fell back to an older save.
// The loaded copies stay. Refuses data of another size, and counts that would keep an older copy in front.
Result<void> putSaveBlocks(std::span<std::uint8_t> chip, const SaveCopies &from, Bytes state, Bytes storage);

struct PartyMember {
	std::uint32_t personality = 0;
	std::uint16_t flags = 0;
	std::uint16_t checksum = 0;
	// Decrypted, in the order stored; which section is which depends on the personality value, and only one
	// order has been seen (docs/re/saves.md).
	std::array<std::array<std::uint8_t, 32>, 4> sections{};
	// Decrypted battle values: 0x64 bytes.
	std::array<std::uint8_t, 0x64> battle{};
	// Section 0-3 (A-D): where it is stored, by ((personality >> 13) & 31) mod 24 (docs/re/saves.md).
	const std::array<std::uint8_t, 32> &section(std::size_t which) const;
	std::array<std::uint8_t, 32> &section(std::size_t which) {
		return const_cast<std::array<std::uint8_t, 32> &>(std::as_const(*this).section(which));
	}
	std::uint16_t species() const { return word(section(0), 0); }
	std::uint16_t item() const { return word(section(0), 2); }  // held, 0 for none (A + 0x02)
	// Total experience (A +0x08) and effort values (A +0x10, six bytes in the IVs' stat order): saves.md.
	std::uint32_t experience() const {
		return static_cast<std::uint32_t>(word(section(0), 8)) | static_cast<std::uint32_t>(word(section(0), 10)) << 16;
	}
	std::uint8_t effort(std::size_t stat) const { return section(0)[0x10 + stat]; }
	// The original trainer's id (A +0x04) and the name (C +0, 11 character codes): saves.md.
	std::uint32_t trainerId() const {
		return static_cast<std::uint32_t>(word(section(0), 4)) | static_cast<std::uint32_t>(word(section(0), 6)) << 16;
	}
	std::array<std::uint16_t, 11> nickname() const {
		std::array<std::uint16_t, 11> out{};
		for (std::size_t i = 0; i < out.size(); ++i) {
			out[i] = word(section(2), 2 * i);
		}
		return out;
	}
	std::uint16_t move(std::size_t slot) const { return word(section(1), 2 * slot); }
	std::uint8_t pp(std::size_t slot) const { return section(1)[8 + slot]; }
	std::uint8_t ppUps(std::size_t slot) const { return section(1)[0x0C + slot]; }
	// The IVs, 5 bits each from bit 0: HP, attack, defence, speed, special attack, special defence (B +0x10, the
	// battler's +0x14 packing, battle.md); bits 30 and 31 are dropped.
	std::uint32_t ivs() const {
		const auto &b = section(1);
		return (static_cast<std::uint32_t>(b[0x10]) | static_cast<std::uint32_t>(b[0x11]) << 8 |
				static_cast<std::uint32_t>(b[0x12]) << 16 | static_cast<std::uint32_t>(b[0x13]) << 24) &
			   0x3FFFFFFFu;
	}
	// Bit 30 of the IV word (saves.md, Party entry).
	bool egg() const { return (section(1)[0x13] & 0x40) != 0; }
	std::uint8_t form() const { return static_cast<std::uint8_t>(section(1)[0x18] >> 3); }  // saves.md, Forms
	std::uint8_t level() const { return battle[4]; }
	std::uint16_t hp() const { return static_cast<std::uint16_t>(battle[6] | battle[7] << 8); }
	std::uint16_t maxHp() const { return static_cast<std::uint16_t>(battle[8] | battle[9] << 8); }
	// Attack, defence, speed, special attack, special defence.
	std::uint16_t stat(std::size_t i) const {
		return static_cast<std::uint16_t>(battle[0x0A + 2 * i] | battle[0x0B + 2 * i] << 8);
	}

private:
	static std::uint16_t word(const std::array<std::uint8_t, 32> &s, std::size_t at) {
		return static_cast<std::uint16_t>(s[at] | s[at + 1] << 8);
	}
};

inline constexpr std::size_t partyEntrySize = 0xEC;

// The script variables and flags the game keeps in its save (docs/re/game-scripts.md, saves.md).
inline constexpr std::uint16_t firstSavedVariable = 0x4000;
inline constexpr std::size_t savedVariableCount = 288;  // 0x4000-0x411F
inline constexpr std::size_t savedFlagBytes = 364;      // flags 0-2911; flag 0 is no flag

// The trainer card's sources in block 0 (docs/re/trainer-card.md): section 0's two dates, section 19 (the badges'
// polish words, then the signature) and section 20 (the records, stored encrypted).
inline constexpr std::size_t cardCaseBytes = 0x620, recordsBytes = 0x1BC, recordCount = 0x94;
inline constexpr std::size_t kStoreBytes = 200;  // section 12's store (script-commands/100-199.md, Command 133)
// Section 12's lists after the store (script-commands/100-199.md, Commands 135 and 143).
inline constexpr std::size_t kStoreListBytes = 40;
inline constexpr std::size_t kFrontierRecords = 100;  // section 23's u16 records below 0x64
inline constexpr std::size_t kCapsuleBytes = 0x120, kSealKinds = 80;  // section 21's capsules and seal counts
// The Fashion Case (script-commands/400-499.md, Commands 466, 467, 469 and 470; saves.md): a 4-bit count for each
// accessory below kCountedAccessories, eight to a word, then from + 0x20 a bit for each of the rest below kAccessories,
// then from + 0x28 a byte for each backdrop.
inline constexpr std::size_t kCountedAccessories = 61, kAccessories = 100, kBackdrops = 18;
inline constexpr std::size_t signatureAt = 0x20, signatureBytes = 0x600;

// The bag's pockets, in the order of the bag screen's tabs (docs/re/saves.md, "Bag").
enum class Pocket : std::uint8_t { items, medicine, balls, machines, berries, mail, battle, key };
inline constexpr std::size_t pocketCount = 8;

// A location record of save section 6 (docs/re/saves.md): five u32 words as the game keeps them, a zone, a warp of the
// zone, an x and a z tile and a facing. With a warp other than kNoWarp the player lands on that warp's tile, and the x
// and z are not read (field-movement.md, Warps that lead back).
inline constexpr std::uint32_t kNoWarp = 0xFFFFFFFF;
// A group record of section 17 (saves.md, Group records): the group's name and its leader's, 8 characters each, the
// leader's gender, a byte 541 sets to 2, an id and a word drawn from it.
inline constexpr std::size_t groupRecords = 6, groupNameLength = 8;
struct GroupRecord {
	std::array<std::uint16_t, groupNameLength> group{}, leader{};
	std::uint8_t gender = 0, version = 0;
	std::uint32_t id = 0, word = 0;
	bool operator==(const GroupRecord &) const = default;
};
struct LocationRecord {
	std::uint32_t zone = 0, warp = kNoWarp, x = 0, z = 0, facing = 0;
	bool operator==(const LocationRecord &) const = default;
};
// Where each pocket starts in block 0, and how many 4-byte slots it has.
inline constexpr std::size_t bagAt = 0x630;
inline constexpr std::array<std::size_t, pocketCount> pocketAt{0x000, 0x51C, 0x6BC, 0x35C, 0x5BC, 0x4EC, 0x6F8, 0x294};
inline constexpr std::array<std::size_t, pocketCount> pocketSlots{165, 40, 15, 100, 64, 12, 30, 50};

struct ItemSlot {
	std::uint16_t item = 0;
	std::uint16_t count = 0;
	bool operator==(const ItemSlot &) const = default;
};

// The PC's boxes, block 1 (saves.md, Boxes): the current box (u32) at +0, then 18 boxes of 30 entries of 0x88 bytes,
// a party entry without its battle values, from +4, a box every 0xFF0 bytes.
inline constexpr std::size_t boxCount = 18, boxSlots = 30, boxEntrySize = 0x88;
inline constexpr std::size_t currentBoxAt = 0, boxesAt = 4, boxStride = 0xFF0;
// Then each box's name, 20 character codes (0xFFFF ends it, zeros after), and each box's wallpaper, a byte.
inline constexpr std::size_t boxNamesAt = 0x11EE4, boxNameLength = 20, boxWallpapersAt = 0x121B4;
using BoxName = std::array<std::uint16_t, boxNameLength>;
// Section 32 (block 0 + 0xC7F0, by the section table in RAM): six party entries, which 596 counts
// (script-commands/500-599.md, Command 596; the Pal Park transfer, by the explainer's guess).
inline constexpr std::size_t transferAt = 0xC7F0, transferEntries = 6;

// Whether an entry was never written: personality and data all 0. The game's empty entries are encrypted and read as
// species 0; plain zeros fail their checksum there, and the game marks them at + 4 (docs/re/saves.md, The Day Care).
[[nodiscard]] bool neverWritten(Bytes entry);
// One 136-byte box entry, as readPartyMember with its battle values all 0. Refuses as readPartyMember does.
Result<PartyMember> readBoxMember(Bytes entry);
// The entry's 136 bytes, encrypted, as writePartyMember's first 136.
std::array<std::uint8_t, boxEntrySize> writeBoxMember(const PartyMember &m);

// A Day Care slot (script-commands/400-499.md, The Day Care): section 8 + 0xEC n holds a box entry, then the mail it
// came with (0x60 bytes, kept as read), then the experience it has gained since it was left (u32 at + 0xE8).
inline constexpr std::size_t dayCareSlots = 2, dayCareAt = 0x1654, dayCareSlotSize = 0xEC, dayCareMailBytes = 0x60;
inline constexpr std::size_t dayCareGainedAt = 0xE8, dayCareEggAt = 0x1D8;
struct DayCareSlot {
	std::optional<PartyMember> pokemon;  // none for an all-zero entry or species 0
	std::array<std::uint8_t, dayCareMailBytes> mail{};
	std::uint32_t gained = 0;
};
struct Save;
// The slots and the waiting egg from block 0's bytes, and into them. Reading refuses a damaged entry.
Result<void> readDayCare(Bytes block0, Save &s);
// Block 1's current box, slots, names and wallpapers (save_boxes.cpp); the block without its footer.
Result<void> readBoxBlock(Bytes storage, Save &s);
void writeBoxBlock(std::uint8_t *storage, const Save &s);
// Whether every entry of section 32 holds a Pokémon: not all zeros and a species read; a damaged entry is refused.
Result<bool> readTransferFull(Bytes block0);
void writeDayCare(std::uint8_t *block0, const Save &s);

// Save section 0x19, at block 0 + 0x7F24 (saves.md, Block 0): the swarm word, the Mansion garden's picks, 539's mark
// and the repel's steps. And section 22, Chatot's recorded cry.
inline constexpr std::size_t chatterBytes = 1000;
Result<void> readDaily(Bytes block0, Save &s);
void writeDaily(std::uint8_t *block0, const Save &s);
// Save section 5, the Pokétch, at block 0 + watchAt (script-commands/300-399.md, Commands 305-308): copied as it is;
// script::watch reads and writes its fields.
inline constexpr std::size_t watchAt = 0x1160, watchBytes = 0x118;
// Save section 30, Geonet (saves.md): its place in block 0 and its length, to section 31; its fields.
inline constexpr std::size_t geonetAt = 0xA4C0, geonetBytes = 0x1000;
// Save section 33 (block 0 + 0xCE80): the link contest record, a u16 by category (5) and place (4), category first.
inline constexpr std::size_t contestRecordAt = 0xCE80, contestRecordCounts = 20;
inline constexpr std::size_t geonetCountryAt = 5, geonetRegionAt = 6, geonetMarksAt = 7, geonetCountryMarks = 16;
Result<void> readWatch(Bytes block0, Save &s);
void writeWatch(std::uint8_t *block0, const Save &s);
// The journal, the mailbox, the honey trees, Chatot's cry and the television's records (save_journal.h, save_parts.h).
Result<void> readParts(Bytes block0, Save &s);
Result<void> writeParts(std::span<std::uint8_t> block0, const Save &s);

// One 236-byte party entry. Refuses an entry whose decrypted sections do not sum to its checksum.
Result<PartyMember> readPartyMember(Bytes entry);

// A Hall of Fame record of one party member (saves.md, The Hall of Fame): what the game copies from the party.
struct FameMember {
	std::uint16_t species = 0;
	std::uint8_t level = 0, form = 0;
	std::uint32_t personality = 0, trainerId = 0;
	std::array<std::uint16_t, 11> nickname{};
	std::array<std::uint16_t, 8> trainerName{};
	std::array<std::uint16_t, 4> moves{};
};
struct FameDate {
	std::uint16_t year = 0;
	std::uint8_t month = 0, day = 0;
};
FameMember fameMember(const PartyMember &m);

// The game clear's entry (script-commands/100-199.md, Command 176): the loaded copy's block, or a cleared one on a
// first clear or where no copy holds, gains `party`'s members that are not eggs (6 at most) and `date` at its ring
// position, which moves on, wrapping at 30, while the count grows; a count of 9,999 adds nothing. Both copies are
// then written with the loaded copy's counter and 1. Refuses a short chip and a ring position past the ring.
Result<void> addFameEntry(std::span<std::uint8_t> chip, std::span<const PartyMember> party, FameDate date,
                          bool firstClear);

// One entry of the Hall of Fame: its number, counted from the first ever made, its date and its members in order.
struct FameEntry {
	std::uint32_t number = 0;
	FameDate date;
	std::vector<FameMember> members;
};
// The entries the ring still holds, 30 at most, the newest first, of the copy readFameEntries counts; none where no
// copy holds. A record without a species is left out. Refuses a short chip and a ring position past the ring.
Result<std::vector<FameEntry>> readFameRecords(Bytes chip);
// The entry's 236 bytes, encrypted, with the checksum made again from the sections.
std::array<std::uint8_t, partyEntrySize> writePartyMember(const PartyMember &m);

// The Pokédex's caught and seen bits (saves.md, Pokédex): species n at bit (n - 1) % 8 of byte (n - 1) / 8.
inline constexpr std::size_t dexBytes = 0x40;
// The Unown forms the Pokédex has seen, in the order first seen, 0xFF after the last (script-commands/600-699.md,
// Command 644).
inline constexpr std::size_t unownForms = 28;
inline constexpr std::uint8_t noUnownForm = 0xFF;
inline constexpr std::size_t specialSlotBytes = 0x24;  // section 10 + 0x700 to + 0x723 (Save::specialSlot)

struct Save {
	// The copies read (SaveCopies), a half and a footer for each block.
	std::array<std::size_t, 2> halves{};
	std::array<SaveFooter, 2> footers{};
	SaveFallback fallback = SaveFallback::None;
	std::array<std::uint16_t, 8> name{};  // the game's character codes, 0xFFFF after the last
	std::uint32_t trainerId = 0;
	std::uint32_t money = 0;
	// The coins, section 1's u16 at + 0x24 (block 0 + 0x88; script-commands/600-699.md, Commands 680 and 681).
	std::uint16_t coins = 0;
	std::uint8_t gender = 0;  // the player's: 0 the boy, 1 the girl (only these two seen)
	std::uint8_t badges = 0;  // a bit per badge
	std::uint8_t look = 0;  // the player's look (the profile's +0x1B; new-game.md)
	std::uint16_t respawn = 0;  // where a lost battle wakes the player: 1-20 (docs/re/battle.md, Losing)
	std::uint8_t repel = 0;     // a repel's steps left (field-menus.md, Repel)
	std::uint16_t friendshipSteps = 0;  // of the 128 to the next friendship by walking (field-movement.md)
	std::uint8_t eggSteps = 0;  // the egg cycle's steps (field-movement.md, Egg cycles)
	// The Day Care's waiting egg, section 8 + 0x1D8: not 0 while one waits (script-commands/400-499.md, Command 447).
	std::uint32_t eggWaiting = 0;
	// The Day Care's two slots, section 8 (block 0 + 0x1654; script-commands/400-499.md, The Day Care).
	std::array<DayCareSlot, dayCareSlots> dayCare{};
	// The word that picks today's swarm (section 0x19 + 4; script-commands/200-299.md, Command 227), and 539's mark
	// (section 0x19 + 0x14E; 500-599.md, Command 539).
	std::uint32_t swarmWord = 0;
	std::uint32_t dayWord = 0;  // the word before it (section 0x19 + 0), which a new day writes with it (sim::daily)
	std::uint8_t swarmsStarted = 0;
	// The roaming Pokémon (encounters.md, Roaming Pokémon; section 0x19 + 0xC8 on): the player's zone when they last moved
	// and the one before, a record each and its entry of the zone table (+ 0x148).
	struct Roamer {
		std::uint32_t zone = 0, ivs = 0, personality = 0;
		std::uint16_t species = 0, hp = 0;
		std::uint8_t level = 0, status = 0, active = 0, entry = 0;
		bool operator==(const Roamer &) const = default;
	};
	std::uint32_t roamPresent = 0, roamPrevious = 0;
	// The Poké Radar (encounters.md; section 0x19 + 0x150 and + 0xBC): its charge, 50 at most, and the best chains.
	struct RadarChain {
		std::uint16_t species = 0, length = 0;
	};
	std::uint8_t radarCharge = 0;
	std::array<RadarChain, 3> radarChains{};
	std::array<Roamer, 6> roamers{};
	// The Pokémon Mansion garden's picks of its 16 species, today's then the previous (section 0x19 + 0xC;
	// script-commands/400-499.md, Commands 492 and 493); 0xFFFF for none.
	std::array<std::uint16_t, 2> gardenPicks{0xFFFF, 0xFFFF};
	std::vector<std::uint8_t> chatter;  // Chatot's recorded cry, section 22's chatterBytes, empty for none (read only)
	// The first Mystery Gift slot of save block 0x1F (block 0 + 0xB5C0; script-commands/500-599.md, Command 574): its
	// type, 0 for none, and its data's first u16, an item gift's item. Read only.
	std::uint16_t giftType = 0, giftItem = 0;
	bool extraSaveMade = false;  // bit 0 of section 10's byte + 0x74D, which 727 reads (read only)
	std::uint16_t playHours = 0;  // the play time (saves.md)
	std::uint8_t playMinutes = 0, playSeconds = 0;
	std::array<std::uint8_t, dexBytes> dexCaught{}, dexSeen{};
	std::array<std::uint8_t, unownForms> unownSeen{};  // section 7 + 0x10C (read only)
	// The Pokédex section's bytes + 0x31A (given) and + 0x31B (the national order), and bit 0x02 of the profile's
	// byte + 0x1D (pokedex.md, The save).
	std::uint8_t dexGiven = 0, dexNational = 0;
	std::uint16_t poisonSteps = 0;   // section 6 + 0x94 (block 0 + 0x1314): the field poison's, 0 to 3 in the game's own
	std::uint16_t runningShoes = 0;  // section 6 + 0x8E (block 0 + 0x130E): 1 once given (300-399.md, Command 346)
	std::uint8_t dexGenders = 0;  // section 7 + 0x318 (block 0 + 0x1640): the gender page, which 556 gives
	std::uint8_t dexLanguages = 0;  // section 7 + 0x319 (block 0 + 0x1641): other languages' entries, which 555 gives
	std::array<std::uint8_t, 2> birthday{};  // section 0 + 0xE: the console's birth month and day, which 642 reads
	std::uint8_t giftPhrase = 0;  // section 0 + 0x48 (block 0 + 0x48): 1 once 684 has run, read by the title's app
	std::uint8_t phraseWallpapers = 0;  // block 1 + 0x121C6: the wallpapers 585's phrases unlocked, a bit each
	// Section 17 (block 0 + 0x5610): the groups 541 keeps (saves.md, Group records). Written back.
	std::array<GroupRecord, groupRecords> groups{};
	// The phrase 782 edits, section 10 + 0x754 (block 0 + 0x2818): its kind, its sentence and its two words (0xFFFF
	// for none); and section 34 (block 0 + 0xCEB0): the greetings' and the trendy words' unlocked bits
	// (field-menus.md, The phrase screen). Written back.
	std::array<std::uint16_t, 4> phrase{};
	// 165's four answers, a topic each, section 23 + 0xABC (block 0 + 0x739C): as `phrase`, each. Written back.
	std::array<std::array<std::uint16_t, 4>, 4> interviewPhrases{};
	std::uint32_t greetingsUnlocked = 0, trendyUnlocked = 0;
	// Section 14 (block 0 + 0x4644): bit X when record X of its first 11 (0x74 bytes each) has the u32 0x2345 at its
	// start, and bit X when photo X of the 5 from + 0x4FC (0x98 bytes each) has it (script-commands/300-399.md,
	// Commands 302 and 303). Read only.
	std::uint16_t usedRecords = 0;
	// 304's word (script-commands/300-399.md, Command 304): written into record 0's block at + 0x40 as 0xFFFF, + 0x42
	// kept, the word, 0xFFFF; none leaves the block. Not read.
	std::optional<std::uint16_t> giftWord;
	std::uint8_t usedPhotos = 0;
	// Section 10's special slot, + 0x700 to + 0x723 (block 0 + 0x27C4): a u32 tag and its data, which 754 resets
	// (script-commands/700-799.md, Command 754). Written back.
	std::array<std::uint8_t, specialSlotBytes> specialSlot{};
	// The Hall of Fame's count of entries ever made (readFameEntries), or none where its ring position is past the
	// ring, where the game stops. Read only.
	std::optional<std::uint32_t> fameEntries = 0;
	// The extra save block 1's cells (readHallCells), all 0 where the extra save data is not made. Read only.
	HallCells hallCells{};
	// Whether all of section 32's entries hold a Pokémon (readTransferFull). Read only.
	bool transferFull = false;
	bool profileMark = false;
	// Bit 0 of the profile's byte + 0x1D (block 0 + 0x85), which 176 sets (script-commands/100-199.md, Command 176).
	bool clearMark = false;
	std::uint8_t region = 0;  // the profile's byte + 0x19 (trainer-card.md)
	std::uint16_t options = 0;  // section 1's options word, block 0 + 0x64 (options.md)
	// Section 0's two times, in seconds from 2000-01-01: the adventure's start (+ 0x34) and the first Hall of Fame
	// entry (+ 0x3C); trainer-card.md.
	std::uint64_t started = 0, fameEntered = 0;
	std::array<std::uint8_t, cardCaseBytes> cardCase{};
	std::array<std::uint8_t, recordsBytes> records{};  // as stored
	std::array<std::uint8_t, kAccessories> accessories{};  // the Fashion Case's counts, and 0 or 1 past the counted
	std::array<std::uint8_t, kBackdrops> backdrops{};  // the order each was got in, or 0x12 for none
	// What the card's stars test (trainer-card.md, Stars): section 23's first ten u16 (block 0 + 0x68E0) and section
	// 12's word at block 0 + 0x3CE8.
	std::array<std::uint16_t, 10> starValues{};
	// Section 23's first 100 u16 (block 0 + 0x68E0): the Battle Frontier's records by id (records-screen.md, The
	// Battle Frontier's record), of which starValues are the first ten.
	std::array<std::uint16_t, kFrontierRecords> frontier{};
	std::uint32_t starWord = 0;
	// Section 12's 200 bytes at + 0x810 (block 0 + 0x4470), of which 133 asks whether any is 0.
	std::array<std::uint8_t, kStoreBytes> store{};
	// Section 12's lists of 40 at + 0x8D8 (135's), + 0x950 (143's) and + 0x978 (paired with 143's), block 0 + 0x4538,
	// + 0x45B0 and + 0x45D8; written back.
	std::array<std::uint8_t, kStoreListBytes> storeSecond{}, storeThird{}, storeThirdPairs{};
	// How many of section 29's 32 friend entries of 12 bytes at + 0x40 (block 0 + 0x9C38) are in use: those whose first
	// u32 has bits 11 and 12 not both 0 (script-commands/600-699.md, Command 676); read only.
	std::uint8_t friends = 0;
	// Section 10's berry patch records as stored (docs/design/berries.md, State), at block 0 + 0x20C4; written back.
	berries::PatchRecords patchRecords{};
	// The game clock's record at block 0 + 0x10 (docs/design/berries.md, The state clock): whether it runs (a u32 not
	// 0), the last reading's year - 2000, month, day, weekday, hour, minute and second (a u32 each from + 4), and the
	// day count at + 0x20. Read and written back.
	struct Clock {
		bool running = false;
		std::array<std::uint8_t, 7> reading{};
		std::uint32_t days = 0;
		bool operator==(const Clock &) const = default;
	} clock{};
	// How many of section 16's 100 Poffin case slots of 8 bytes at + 0 (block 0 + 0x52E8) are in use: those whose first
	// byte is not kNoPoffin (script-commands/400-499.md, Command 472); read only.
	std::uint8_t poffins = 0;
	// The case's slots themselves, read and written (script-commands/600-699.md, Command 649).
	std::array<std::uint8_t, kPoffinCaseBytes> poffinCase{};
	// The shops of goods' holdings (shop-screen.md, Shops of goods): section 21 (block 0 + 0x6374) holds the seal
	// capsules, then the seal counts by id - 1; section 23's u16 at + 0x954 (block 0 + 0x7234) the Battle Points. The
	// store, the counts and the points are written back; the capsules are read only.
	std::array<std::uint8_t, kCapsuleBytes> capsules{};
	std::array<std::uint8_t, kSealKinds> sealCounts{};
	std::uint16_t battlePoints = 0;
	// Section 23's u16 at + 0x95C, read by 480, and its byte at + 0xBDB, read by 484 (script-commands/400-499.md,
	// Commands 480 and 484); read only.
	std::uint16_t frontierMarks = 0;
	std::uint8_t frontierByte = 0;
	// Section 23 + 0x8E0, the Frontier's challenge record, which the Battle Tower, Factory and Castle each lay out
	// their own way, written back; and + 0x954, the Tower's points record, of which only the flags at + 8 are written
	// back (script-commands/400-499.md, Commands 475 and 479; frontier-factory.md, The save).
	std::array<std::uint8_t, kFrontierChallengeBytes> frontierChallenge{};
	std::array<std::uint8_t, 0x18> towerPoints{};
	std::array<std::uint8_t, 2> towerRoom{};  // + 0xBDF and + 0xBDE, which 483 reads; read only
	std::uint8_t towerStored = 0;              // + 0xBDA, 1 when a downloaded Tower record is kept (477 15); read only
	// Section 27's byte at + 0xBA7, which 809 reads (script-commands/800-899.md, Command 809); read only.
	std::uint8_t linkKind = 0;
	// Section 23's bytes at + 0x1618, + 0x161C, + 0x1620 and + 0x1624, whose bits 709, 721, 725 and 732 clear
	// (script-commands/700-799.md, Commands 709 and 721, Commands 725 and 732); written back, with the records in
	// `frontier`.
	std::uint8_t factoryBits = 0, hallBits = 0, castleBits = 0, arcadeBits = 0;
	// The byte at + 0x1621, 1 once the Battle Castle's 160 39 has run (frontier-castle.md, 160's cases); written back.
	std::uint8_t castleVisited = 0;
	std::array<std::uint16_t, 8> rivalName{};  // as name
	// Section 10 + 0x734 (block 0 + 0x27F8): the word 625 writes on Route 224 and 626 reads, letters then 0xFFFF;
	// zeros on a new game. Written back.
	std::array<std::uint16_t, 11> stoneWord{};
	// Section 30 (block 0 + 0xA4C0), Geonet's (saves.md): + geonetCountryAt the player's country, 0 for none, then its
	// region, then from geonetMarksAt geonetCountryMarks bytes a country from country 1, a 2-bit mark a region, low
	// bits first. Written back.
	std::array<std::uint8_t, geonetBytes> geonet{};
	// Section 33, the link contest record (saves.md): read by 278, written back.
	std::array<std::uint16_t, contestRecordCounts> contestRecord{};
	// Section 5, the Pokétch, as stored (readWatch); written back.
	std::array<std::uint8_t, watchBytes> watch{};
	Journal journal{};
	Mailbox mailbox{};
	Honey honey{};
	ChatotCry chatotCry{};
	Television television{};
	std::vector<PartyMember> party;
	std::uint32_t zone = 0;
	// Section 6's record 2's zone, the zone the last map change left (block 0 + 0x12A8; script-commands/500-599.md,
	// Commands 512 and 284).
	std::uint32_t previousZone = 0;
	// Section 6 + 0x6A (block 0 + 0x12EA): the zone header's + 0x15 byte, written at each map entry; CONTINUE compares
	// it with the zone's (saves.md).
	std::uint8_t zoneByte = 0;
	// Section 6's record 3 (block 0 + 0x12BC): where a warp that leads back takes the player (field-movement.md, Warps
	// that lead back).
	LocationRecord returnPoint;
	// The bike's gear, section 6's u16 at + 0x8C (block 0 + 0x130C): 0 the steady gear, 1 the one that speeds up
	// (re/field-movement.md, The bicycle).
	std::uint16_t bikeGear = 0;
	// How the player rides, section 6's u16 at + 0x90 (block 0 + 0x1310): 0 on foot, 1 on the Bicycle, 2 on the water
	// (saves.md, The location).
	std::uint16_t ride = 0;
	// The music in place of the zone's, section 6's u16 at + 0x64 (block 0 + 0x12E4): the Bicycle's, the Cycling
	// Road's (703), or 0.
	std::uint16_t musicOverride = 0;
	// The player's record in section 11 has the bit of a person on a bridge (field-movement.md, Bridges).
	bool onBridge = false;
	// The item on Y, section 3's word at + 0x770 (block 0 + 0xDA0), 0 for none (re/field-movement.md, The bicycle).
	std::uint32_t registeredItem = 0;
	std::uint16_t x = 0, y = 0;  // where the player starts when the save is continued (block 0, 0x287E and 0x2882)
	std::int32_t height = 0;  // and how high, a tile 0x10000 (0x2884; 0x2880 counts it in half tiles)
	std::uint32_t facing = 0;  // the player's facing at Continue (0x2865): 0 up, 1 down, 2 left, 3 right
	std::array<std::uint16_t, savedVariableCount> variables{};  // variable 0x4000 + i
	std::array<std::uint8_t, savedFlagBytes> flags{};            // flag n at bit n % 8 of byte n / 8
	// Each pocket's slots in order, without the empty ones (item 0).
	std::array<std::vector<ItemSlot>, pocketCount> pockets{};
	// The PC's current box and every box slot, box by box; an all-zero slot, or one whose species is 0, is empty.
	std::uint32_t currentBox = 0;
	std::vector<std::optional<PartyMember>> boxes = std::vector<std::optional<PartyMember>>(boxCount * boxSlots);
	std::array<BoxName, boxCount> boxNames{};
	std::array<std::uint8_t, boxCount> wallpapers{};

	const std::vector<ItemSlot> &pocket(Pocket p) const { return pockets[static_cast<std::size_t>(p)]; }
	// How many of `item` the bag holds, over every pocket.
	std::uint32_t itemCount(std::uint16_t item) const;

	// Variable `id`, 0x4000-0x411F; any other id is refused.
	Result<std::uint16_t> variable(std::uint16_t id) const;
	// Flag `n`, 0-2911; flag 0 reads clear. A higher number is refused.
	Result<bool> flag(std::uint16_t n) const;
	// How many species the Pokédex has caught, or seen.
	std::size_t dexCaughtCount() const;
	std::size_t dexSeenCount() const;
};

// Section 20's records, decrypted (trainer-card.md, Records): ids below 0x47 are u32, the rest u16. Refused: a
// checksum that does not match the decrypted bytes.
Result<std::array<std::uint32_t, recordCount>> readRecords(Bytes section);
// `section` with its records set to `records` and encrypted again with its own key; the bytes past the records stay.
// A section of zeros (a new game's) is taken as all records 0 with key 0. Refused: a section of another size, a
// checksum that does not match, a u16 record past 16 bits.
Result<std::array<std::uint8_t, recordsBytes>> writeRecords(Bytes section, const std::array<std::uint32_t, recordCount> &records);

// Sets species `species`' bit in `bits`; species 0 and those past the bits are left alone.
void setDexBit(std::array<std::uint8_t, dexBytes> &bits, std::uint16_t species);

// A chip image of 0x80000 bytes, or a .dsv file (the same, then DeSmuME's footer). Each block is read from the copy
// the game loads (chooseSaveCopies).
Result<Save> readSave(Bytes file);
// Block 0's fields of Save alone, from its bytes without the footer (as in the game's memory); the halves, footers and
// block 1's fields stay as a new Save has them.
Result<Save> readBlockZero(Bytes block);

// `base` (as readSave takes it) with `s` saved in it the way the game alternates (putSaveBlocks): the loaded blocks with
// the fields above written from `s`. Bytes `s` does not hold are kept from `base`, and so is DeSmuME's footer. When
// the zone or the tile changes, the location tile (0x1288, 0x128C) is set to the tile, so that the map loads around the
// player. Refuses a party of more than six, a pocket with more items than its slots, a current box past the last and a
// box list of another length.
Result<std::vector<std::uint8_t>> writeSave(Bytes base, const Save &s);

}  // namespace pt::formats
