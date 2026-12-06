#include "fs/archive.h"

#include <array>
#include <format>
#include <string_view>

namespace pt::fs {
namespace {

using rom::fits;
using rom::le16;
using rom::le32;

constexpr std::size_t headerSize = 16;
constexpr std::size_t chunkHeaderSize = 8;
constexpr std::uint8_t lz10Tag = 0x10;

std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{std::move(message)}); }

bool tagIs(Bytes data, std::size_t offset, std::string_view tag) {
	if (!fits(data, offset, tag.size()))
		return false;
	for (std::size_t i = 0; i < tag.size(); ++i)
		if (data[offset + i] != static_cast<std::uint8_t>(tag[i]))
			return false;
	return true;
}

}  // namespace

bool Archive::looksLikeArchive(Bytes data) { return tagIs(data, 0, "NARC"); }

Result<Archive> Archive::read(Bytes data) {
	if (!fits(data, 0, headerSize) || !looksLikeArchive(data))
		return fail("archive: no NARC header");
	if (data[4] != 0xFE || data[5] != 0xFF || le16(data, 6) != 0x0100)
		return fail("archive: byte order mark or version is not FE FF, 0100");
	if (le32(data, 8) != data.size())
		return fail(std::format("archive: size field {:#x} is not the data's size {:#x}", le32(data, 8), data.size()));
	if (le16(data, 12) != headerSize || le16(data, 14) != 3)
		return fail("archive: header is not 16 bytes with three chunks");
	constexpr std::array<std::string_view, 3> tags{"BTAF", "BTNF", "GMIF"};
	std::array<Range, 3> chunks{};
	std::size_t at = headerSize;
	for (std::size_t i = 0; i < tags.size(); ++i) {
		if (!fits(data, at, chunkHeaderSize) || !tagIs(data, at, tags[i]))
			return fail(std::format("archive: chunk {} is not {}", i, tags[i]));
		std::uint32_t size = le32(data, at + 4);
		if (size < chunkHeaderSize || !fits(data, at, size))
			return fail(std::format("archive: chunk {} of {:#x} bytes does not fit", tags[i], size));
		chunks[i] = {static_cast<std::uint32_t>(at + chunkHeaderSize), static_cast<std::uint32_t>(at + size)};
		at += size;
	}
	Range table = chunks[0];
	if (table.size() < 4)
		return fail("archive: allocation table has no count");
	std::size_t count = le16(data, table.start);
	if (count * 8 > table.size() - 4)
		return fail(std::format("archive: allocation table cannot hold {} members", count));
	Range image = chunks[2];
	Archive archive;
	archive.data_ = data;
	archive.members_.resize(count);
	for (std::size_t i = 0; i < count; ++i) {
		std::uint32_t start = le32(data, table.start + 4 + 8 * i);
		std::uint32_t end = le32(data, table.start + 8 + 8 * i);
		if (end < start || end > image.size())
			return fail(std::format("archive: member {} at {:#x}-{:#x} is outside an image of {:#x} bytes", i, start,
			                        end, image.size()));
		archive.members_[i] = {image.start + start, image.start + end};
	}
	return archive;
}

Result<Bytes> Archive::member(std::size_t index) const {
	if (index >= members_.size())
		return fail(std::format("archive: no member {} of {}", index, members_.size()));
	return data_.subspan(members_[index].start, members_[index].size());
}

Result<Decoded> decodeLz10(Bytes stream) {
	if (!fits(stream, 0, 4) || stream[0] != lz10Tag)
		return fail("LZ10: no header");
	std::size_t size = static_cast<std::size_t>(le32(stream, 0) >> 8);
	Decoded out;
	out.data.reserve(size);
	std::size_t at = 4;
	while (out.data.size() < size) {
		if (!fits(stream, at, 1))
			return fail("LZ10: stream ends early");
		std::uint8_t flags = stream[at++];
		for (int bit = 7; bit >= 0 && out.data.size() < size; --bit) {
			if ((flags >> bit & 1) == 0) {
				if (!fits(stream, at, 1))
					return fail("LZ10: stream ends early");
				out.data.push_back(stream[at++]);
				continue;
			}
			if (!fits(stream, at, 2))
				return fail("LZ10: stream ends early");
			std::size_t length = (stream[at] >> 4) + 3u;
			std::size_t back = ((stream[at] & 0xFu) << 8 | stream[at + 1]) + 1u;
			at += 2;
			if (back > out.data.size())
				return fail("LZ10: a copy reaches before the start");
			if (length > size - out.data.size())
				return fail("LZ10: a copy runs past the declared size");
			// One byte at a time: a copy may read what it has just written.
			for (std::size_t i = 0; i < length; ++i)
				out.data.push_back(out.data[out.data.size() - back]);
		}
	}
	out.consumed = at;
	return out;
}

std::optional<std::vector<std::uint8_t>> unpackMember(Bytes member) {
	if (!fits(member, 0, 4) || member[0] != lz10Tag || (le32(member, 0) >> 8) == 0)
		return std::nullopt;
	auto decoded = decodeLz10(member);
	if (!decoded)
		return std::nullopt;
	std::size_t used = decoded->consumed;
	std::size_t padded = (used + 3) / 4 * 4;
	if (member.size() != used && member.size() != padded)
		return std::nullopt;
	for (std::size_t i = used; i < member.size(); ++i)
		if (member[i] != 0)
			return std::nullopt;
	return std::move(decoded->data);
}

}  // namespace pt::fs
