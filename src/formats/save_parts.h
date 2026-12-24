#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "rom/rom.h"

// Small sections of block 0 that play holds as a whole (docs/re/saves.md): the PC's mailbox (15), the honey trees (in
// 25), Chatot's cry (22) and the television (27). Each reader refuses a block that ends before its section does.
namespace pt::formats {

// Section 15: twenty records; one holds a mail when its kind is one of the twelve.
inline constexpr std::size_t mailboxAt = 0x4E80, mailboxRecords = 20, mailRecordBytes = 0x38, mailKinds = 12;
inline constexpr std::size_t mailKindAt = 7;
using MailRecord = std::array<std::uint8_t, mailRecordBytes>;
using Mailbox = std::array<MailRecord, mailboxRecords>;
[[nodiscard]] constexpr bool holdsMail(const MailRecord &record) { return record[mailKindAt] < mailKinds; }
[[nodiscard]] rom::Result<Mailbox> readMailbox(rom::Bytes block0);
[[nodiscard]] rom::Result<void> writeMailbox(std::span<std::uint8_t> block0, const Mailbox &mailbox);

// Section 25 + 0x10: the honey trees (script-commands/200-299.md, Commands 295-298).
inline constexpr std::size_t honeyAt = 0x7F34, honeyTrees = 21;
struct HoneyTree {
	std::int32_t minutes = 0;  // left until the honey is gone; 0 for a tree without
	std::uint8_t slot = 0, list = 0, group = 0, shake = 0;
	bool operator==(const HoneyTree &) const = default;
};
struct Honey {
	std::uint8_t last = 0;  // the tree slathered last
	std::array<HoneyTree, honeyTrees> trees{};
	bool operator==(const Honey &) const = default;
};
[[nodiscard]] rom::Result<Honey> readHoney(rom::Bytes block0);
[[nodiscard]] rom::Result<void> writeHoney(std::span<std::uint8_t> block0, const Honey &honey);

// Section 22: Chatot's cry, 2,000 samples of 4 bits, the low half of each byte first, played at 2,000 a second.
inline constexpr std::size_t chatotAt = 0x64EC, chatotBytes = 1000;
struct ChatotCry {
	bool recorded = false;
	std::array<std::uint8_t, chatotBytes> samples{};
	bool operator==(const ChatotCry &) const = default;
};
[[nodiscard]] rom::Result<ChatotCry> readChatotCry(rom::Bytes block0);
[[nodiscard]] rom::Result<void> writeChatotCry(std::span<std::uint8_t> block0, const ChatotCry &cry);

// Section 27: the television's records and notes, held as they are (saves.md, The television).
inline constexpr std::size_t tvAt = 0x8180, tvBytes = 0xBCC;  // without its CRC (Section CRCs)
using Television = std::array<std::uint8_t, tvBytes>;
[[nodiscard]] rom::Result<Television> readTelevision(rom::Bytes block0);
[[nodiscard]] rom::Result<void> writeTelevision(std::span<std::uint8_t> block0, const Television &tv);

}  // namespace pt::formats
