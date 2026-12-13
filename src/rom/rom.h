#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "rom/bytes.h"

// The cartridge image: header, file name and allocation tables, ARM9 overlays (docs/re/rom.md).
namespace pt::rom {

struct Error {
	std::string message;
};

template <class T> using Result = std::expected<T, Error>;

// Where a piece of the image is: [start, end).
struct Range {
	std::uint32_t start = 0;
	std::uint32_t end = 0;
	std::uint32_t size() const { return end - start; }
};

struct Code {
	std::uint32_t romOffset = 0;
	std::uint32_t entry = 0;
	std::uint32_t ramAddress = 0;
	std::uint32_t size = 0;
};

struct Header {
	std::string gameCode;  // four ASCII characters
	std::uint8_t version = 0;
	std::uint8_t capacityShift = 0;  // the image is 128 KiB << this
	Code arm9;
	Code arm7;
	Range fnt;
	Range fat;
	Range arm9Overlays;
	Range arm7Overlays;
	std::uint32_t banner = 0;
	std::uint32_t used = 0;
};

struct Overlay {
	std::uint32_t id = 0;
	std::uint32_t ramAddress = 0;
	std::uint32_t ramSize = 0;
	std::uint32_t bssSize = 0;
	std::uint32_t staticInitStart = 0;
	std::uint32_t staticInitEnd = 0;
	std::uint32_t fileId = 0;
	std::uint32_t compressedSize = 0;
	bool compressed = false;
};

struct Directory {
	std::string path;  // "" for the root, else ends with '/'
	std::uint16_t parent = 0;  // index; the root names itself
	std::uint16_t firstFile = 0;
	std::vector<std::uint16_t> directories;  // indices
	std::vector<std::uint16_t> files;  // file ids
};

struct Names {
	std::vector<Directory> directories;  // by index; directory id is 0xF000 + index
	std::map<std::uint16_t, std::string> files;  // file id to full path
};

// The bytes of the header at the start of an image.
inline constexpr std::size_t headerSize = 0x200;

// Each reader checks what it reads against the image and returns an error naming what is wrong.
Result<Header> readHeader(Bytes image);
// The header from its own bytes alone (headerSize of them or more): the CRC is checked, but not whether the code and
// tables lie inside an image. Enough to tell which game a file is without reading all of it.
Result<Header> readHeaderFields(Bytes first);
Result<std::vector<Range>> readFat(Bytes image, const Header &header);
Result<std::vector<Overlay>> readOverlays(Bytes image, const Header &header);
Result<Names> readNames(Bytes fnt, std::size_t fileCount);

// The only ROM the engine runs until another is checked (docs/architecture.md D4).
Result<void> checkSupported(const Header &header);

// A whole image, read and checked.
class Image {
public:
	[[nodiscard]] static Result<Image> load(const std::filesystem::path &path);
	[[nodiscard]] static Result<Image> fromBytes(std::vector<std::uint8_t> data);

	const Header &header() const { return header_; }
	const std::vector<Range> &files() const { return files_; }
	const std::vector<Overlay> &overlays() const { return overlays_; }
	const Names &names() const { return names_; }
	Bytes bytes() const { return data_; }
	// A file's bytes, by FAT id.
	Result<Bytes> file(std::size_t id) const;

private:
	std::vector<std::uint8_t> data_;
	Header header_;
	std::vector<Range> files_;
	std::vector<Overlay> overlays_;
	Names names_;
};

// A table the engine reads from the game's code: the overlay that holds it (none for ARM9) and its offset there, not a
// RAM address (docs/steering/code.md, Numbers). The RE doc that uses a table names the same constant.
struct CodeTable {
	std::optional<std::uint32_t> overlay;
	std::uint32_t offset = 0;
};

// `size` bytes of a table: ARM9 as the image holds it, or an overlay's file. Refused: a table past its code's end, an
// overlay the image does not have, and a compressed overlay.
[[nodiscard]] Result<Bytes> codeAt(const Image &image, CodeTable table, std::size_t size);

}  // namespace pt::rom
