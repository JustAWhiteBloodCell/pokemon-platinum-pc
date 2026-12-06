#include "formats/model_container.h"

#include <algorithm>

#include "rom/bytes.h"

namespace pt::formats {

namespace {

Error tooShort(std::size_t at, std::size_t count, std::size_t size) {
	return Error{"a read of " + std::to_string(count) + " bytes at " + std::to_string(at) + " is past the end (" +
				 std::to_string(size) + " bytes)"};
}

}  // namespace

Result<std::uint8_t> Reader::u8(std::size_t at) const {
	if (!rom::fits(data_, at, 1)) {
		return std::unexpected(tooShort(at, 1, data_.size()));
	}
	return data_[at];
}

Result<std::uint16_t> Reader::u16(std::size_t at) const {
	if (!rom::fits(data_, at, 2)) {
		return std::unexpected(tooShort(at, 2, data_.size()));
	}
	return rom::le16(data_, at);
}

Result<std::uint32_t> Reader::u32(std::size_t at) const {
	if (!rom::fits(data_, at, 4)) {
		return std::unexpected(tooShort(at, 4, data_.size()));
	}
	return rom::le32(data_, at);
}

Result<std::int16_t> Reader::s16(std::size_t at) const {
	return u16(at).transform([](std::uint16_t v) { return static_cast<std::int16_t>(v); });
}

Result<std::int32_t> Reader::s32(std::size_t at) const {
	return u32(at).transform([](std::uint32_t v) { return static_cast<std::int32_t>(v); });
}

Result<Bytes> Reader::span(std::size_t at, std::size_t count) const {
	if (!rom::fits(data_, at, count)) {
		return std::unexpected(tooShort(at, count, data_.size()));
	}
	return data_.subspan(at, count);
}

Error within(std::string_view what, const Error &error) {
	return Error{std::string(what) + ": " + error.message};
}

Result<std::vector<NitroBlock>> readBlocks(Bytes data, std::string_view tag, std::uint16_t version, bool exact) {
	const Reader r(data);
	auto head = r.span(0, 16);
	if (!head) {
		return std::unexpected(within("header", head.error()));
	}
	if (!std::equal(tag.begin(), tag.end(), head->begin()) || (*head)[4] != 0xFF || (*head)[5] != 0xFE) {
		return std::unexpected(Error{"not a " + std::string(tag) + " file"});
	}
	const std::uint16_t got = rom::le16(*head, 6), headerSize = rom::le16(*head, 12), count = rom::le16(*head, 14);
	const std::uint32_t size = rom::le32(*head, 8);
	if (got != version) {
		return std::unexpected(Error{std::string(tag) + " version " + std::to_string(got) + ", not " + std::to_string(version)});
	}
	if (headerSize != 16 || count == 0 || (exact ? size != data.size() : size > data.size())) {
		return std::unexpected(Error{std::string(tag) + " header: sizes do not match the file"});
	}
	std::vector<NitroBlock> blocks;
	for (std::size_t i = 0; i < count; ++i) {
		auto offset = r.u32(16 + 4 * i);
		if (!offset) {
			return std::unexpected(within("block offsets", offset.error()));
		}
		auto blockSize = r.u32(*offset + 4);
		if (!blockSize || *blockSize < 8 || !rom::fits(data.first(size), *offset, *blockSize)) {
			return std::unexpected(Error{"block " + std::to_string(i) + " lies outside the file"});
		}
		NitroBlock block;
		std::copy_n(data.begin() + *offset, 4, block.tag.begin());
		block.data = data.subspan(*offset, *blockSize);
		blocks.push_back(block);
	}
	return blocks;
}

const NitroBlock *findBlock(const std::vector<NitroBlock> &blocks, std::string_view tag) {
	for (const NitroBlock &block : blocks) {
		if (std::string_view(block.tag.data(), 4) == tag) {
			return &block;
		}
	}
	return nullptr;
}

Result<std::vector<Named>> readDictionary(const Reader &r, std::size_t at, std::size_t entrySize, std::size_t *size) {
	const auto count = r.u8(at + 1);
	const auto total = r.u16(at + 2);
	const auto lookup = r.u16(at + 6);
	if (!count || !total || !lookup) {
		return std::unexpected(Error{"dictionary header past the end"});
	}
	if (*lookup != 12 + 4 * std::size_t{*count}) {
		return std::unexpected(Error{"dictionary with a lookup part of the wrong size"});
	}
	const auto esize = r.u16(at + *lookup);
	const auto dataSize = r.u16(at + *lookup + 2);
	if (!esize || !dataSize || *esize != entrySize || *dataSize != 4 + entrySize * *count ||
		*total != *lookup + *dataSize + 16 * std::size_t{*count}) {
		return std::unexpected(Error{"dictionary sizes do not add up"});
	}
	if (!r.span(at, *total)) {
		return std::unexpected(Error{"dictionary past the end"});
	}
	std::vector<Named> out;
	for (std::size_t i = 0; i < *count; ++i) {
		const Bytes name = *r.span(at + *lookup + *dataSize + 16 * i, 16);
		const auto end = std::find(name.begin(), name.end(), std::uint8_t{0});
		out.push_back({std::string(name.begin(), end), *r.span(at + *lookup + 4 + entrySize * i, entrySize)});
	}
	if (size != nullptr) {
		*size = *total;
	}
	return out;
}

}  // namespace pt::formats
