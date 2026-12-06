#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "rom/rom.h"

// The container that models, texture sets and joint animations share: a header, tagged blocks, and name dictionaries
// (docs/re/models.md, "The container"). Every read is checked; anything that does not fit is an error.
namespace pt::formats {

using rom::Bytes;
using rom::Error;
using rom::Result;

// Little-endian reads that fail instead of reading past the end.
class Reader {
public:
	explicit Reader(Bytes data) : data_(data) {}

	Bytes data() const { return data_; }
	Result<std::uint8_t> u8(std::size_t at) const;
	Result<std::uint16_t> u16(std::size_t at) const;
	Result<std::uint32_t> u32(std::size_t at) const;
	Result<std::int16_t> s16(std::size_t at) const;
	Result<std::int32_t> s32(std::size_t at) const;
	Result<Bytes> span(std::size_t at, std::size_t count) const;

private:
	Bytes data_;
};

struct NitroBlock {
	std::array<char, 4> tag{};
	Bytes data;  // the whole block, its tag and size included
};

// Reads the header: the file's tag and version must be those given. `exact`: the size must be the data's, not less.
Result<std::vector<NitroBlock>> readBlocks(Bytes data, std::string_view tag, std::uint16_t version, bool exact = true);

// The block with this tag, or nothing.
const NitroBlock *findBlock(const std::vector<NitroBlock> &blocks, std::string_view tag);

struct Named {
	std::string name;
	Bytes entry;  // entrySize bytes
};

// A name dictionary at `at`; its entries must be entrySize bytes. `size` receives the dictionary's size.
Result<std::vector<Named>> readDictionary(const Reader &reader, std::size_t at, std::size_t entrySize, std::size_t *size = nullptr);

// "what: " before an error's message, to say where in a file it was.
Error within(std::string_view what, const Error &error);

}  // namespace pt::formats
