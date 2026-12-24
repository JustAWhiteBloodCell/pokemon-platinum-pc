#include "formats/save_parts.h"

#include <algorithm>
#include <format>

#include "formats/save.h"

namespace pt::formats {
namespace {

using rom::le32;

rom::Result<void> holds(std::size_t bytes, std::size_t end, const char *part) {
	if (bytes < end) {
		return std::unexpected(rom::Error{std::format("save: block 0 of {:#x} bytes ends before {} does", bytes, part)});
	}
	return {};
}

// The honey section's tree records, after the last tree's byte and three it does not use.
constexpr std::size_t kTreesAt = honeyAt + 4, kTreeBytes = 8, kHoneyEnd = kTreesAt + honeyTrees * kTreeBytes;
constexpr std::size_t kCryAt = chatotAt + 4, kCryEnd = kCryAt + chatotBytes;
constexpr std::size_t kMailboxEnd = mailboxAt + mailboxRecords * mailRecordBytes, kTvEnd = tvAt + tvBytes;

void put32(std::uint8_t *at, std::uint32_t v) {
	for (unsigned i = 0; i < 4; ++i) {
		at[i] = static_cast<std::uint8_t>(v >> 8 * i);
	}
}

}  // namespace

rom::Result<Mailbox> readMailbox(rom::Bytes block0) {
	if (auto ok = holds(block0.size(), kMailboxEnd, "the mailbox"); !ok) {
		return std::unexpected(ok.error());
	}
	Mailbox mailbox;
	for (std::size_t i = 0; i < mailboxRecords; ++i) {
		std::ranges::copy(block0.subspan(mailboxAt + i * mailRecordBytes, mailRecordBytes), mailbox[i].begin());
	}
	return mailbox;
}

rom::Result<void> writeMailbox(std::span<std::uint8_t> block0, const Mailbox &mailbox) {
	auto ok = holds(block0.size(), kMailboxEnd, "the mailbox");
	for (std::size_t i = 0; ok && i < mailboxRecords; ++i) {
		std::ranges::copy(mailbox[i], block0.subspan(mailboxAt + i * mailRecordBytes).begin());
	}
	return ok;
}

rom::Result<Honey> readHoney(rom::Bytes block0) {
	if (auto ok = holds(block0.size(), kHoneyEnd, "the honey trees"); !ok) {
		return std::unexpected(ok.error());
	}
	Honey honey{block0[honeyAt], {}};
	for (std::size_t i = 0; i < honeyTrees; ++i) {
		const rom::Bytes from = block0.subspan(kTreesAt + i * kTreeBytes, kTreeBytes);
		honey.trees[i] = {static_cast<std::int32_t>(le32(from, 0)), from[4], from[5], from[6], from[7]};
	}
	return honey;
}

rom::Result<void> writeHoney(std::span<std::uint8_t> block0, const Honey &honey) {
	if (auto ok = holds(block0.size(), kHoneyEnd, "the honey trees"); !ok) {
		return ok;
	}
	block0[honeyAt] = honey.last;
	for (std::size_t i = 0; i < honeyTrees; ++i) {
		std::uint8_t *to = block0.data() + kTreesAt + i * kTreeBytes;
		const HoneyTree &tree = honey.trees[i];
		put32(to, static_cast<std::uint32_t>(tree.minutes));
		to[4] = tree.slot;
		to[5] = tree.list;
		to[6] = tree.group;
		to[7] = tree.shake;
	}
	return {};
}

rom::Result<ChatotCry> readChatotCry(rom::Bytes block0) {
	if (auto ok = holds(block0.size(), kCryEnd, "Chatot's cry"); !ok) {
		return std::unexpected(ok.error());
	}
	ChatotCry cry{le32(block0, chatotAt) == 1, {}};
	std::ranges::copy(block0.subspan(kCryAt, chatotBytes), cry.samples.begin());
	return cry;
}

rom::Result<void> writeChatotCry(std::span<std::uint8_t> block0, const ChatotCry &cry) {
	if (auto ok = holds(block0.size(), kCryEnd, "Chatot's cry"); !ok) {
		return ok;
	}
	// Only 1 is a recording; another word of a strange file stays as it is.
	if ((le32(block0, chatotAt) == 1) != cry.recorded) {
		put32(block0.data() + chatotAt, cry.recorded ? 1 : 0);
	}
	std::ranges::copy(cry.samples, block0.subspan(kCryAt).begin());
	return {};
}

rom::Result<Television> readTelevision(rom::Bytes block0) {
	if (auto ok = holds(block0.size(), kTvEnd, "the television's records"); !ok) {
		return std::unexpected(ok.error());
	}
	Television tv;
	std::ranges::copy(block0.subspan(tvAt, tvBytes), tv.begin());
	return tv;
}

rom::Result<void> writeTelevision(std::span<std::uint8_t> block0, const Television &tv) {
	auto ok = holds(block0.size(), kTvEnd, "the television's records");
	if (ok) {
		std::ranges::copy(tv, block0.subspan(tvAt).begin());
	}
	return ok;
}

rom::Result<void> readParts(rom::Bytes block0, Save &s) {
	const auto take = [](auto read, auto &into) -> rom::Result<void> {
		if (!read) {
			return std::unexpected(read.error());
		}
		into = *read;
		return {};
	};
	return take(readJournal(block0), s.journal)
		.and_then([&] { return take(readMailbox(block0), s.mailbox); })
		.and_then([&] { return take(readHoney(block0), s.honey); })
		.and_then([&] { return take(readChatotCry(block0), s.chatotCry); })
		.and_then([&] { return take(readTelevision(block0), s.television); });
}

rom::Result<void> writeParts(std::span<std::uint8_t> block0, const Save &s) {
	return writeJournal(block0, s.journal)
		.and_then([&] { return writeMailbox(block0, s.mailbox); })
		.and_then([&] { return writeHoney(block0, s.honey); })
		.and_then([&] { return writeChatotCry(block0, s.chatotCry); })
		.and_then([&] { return writeTelevision(block0, s.television); });
}

}  // namespace pt::formats
