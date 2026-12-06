#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "rom/rom.h"

// The game's archive container (NARC) and its compression (docs/re/archives.md).
namespace pt::fs {

using rom::Bytes;
using rom::Error;
using rom::Range;
using rom::Result;

// An archive's members, as ranges into the archive's bytes. Holds no data: the caller keeps the bytes alive.
class Archive {
public:
	[[nodiscard]] static Result<Archive> read(Bytes data);
	// Whether the data starts like an archive, before reading it.
	static bool looksLikeArchive(Bytes data);

	std::size_t size() const { return members_.size(); }
	// The member's bytes as stored, compressed or not.
	Result<Bytes> member(std::size_t index) const;

private:
	Bytes data_;
	std::vector<Range> members_;
};

// Decodes an LZ10 stream. Returns the output and how many input bytes the stream took.
struct Decoded {
	std::vector<std::uint8_t> data;
	std::size_t consumed = 0;
};
Result<Decoded> decodeLz10(Bytes stream);

// The rule for archive members (archives.md, Compression): the decoded data when the member is LZ10, nothing when it
// is stored as it is. Never an error: a member that is not a clean LZ10 stream is plain data.
std::optional<std::vector<std::uint8_t>> unpackMember(Bytes member);

}  // namespace pt::fs
