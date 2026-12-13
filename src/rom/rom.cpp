#include "rom/rom.h"

#include <cstdio>
#include <algorithm>
#include <format>
#include <memory>
#include <utility>

namespace pt::rom {
namespace {

constexpr std::size_t fatEntrySize = 8;
constexpr std::size_t overlayEntrySize = 32;
constexpr std::size_t directoryEntrySize = 8;
constexpr std::uint16_t firstDirectoryId = 0xF000;
// Directory ids are 0xF000 + index, so there can be no more than this many.
constexpr std::size_t maxDirectories = 0x1000;
constexpr int maxDepth = 64;
// The largest DS cartridge is 512 MiB (capacity byte 12); refuse to read more.
constexpr std::uintmax_t maxImageSize = std::uintmax_t{512} << 20;

std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{std::move(message)}); }

Range rangeAt(Bytes header, std::size_t offset) {
	std::uint32_t start = le32(header, offset);
	std::uint32_t size = le32(header, offset + 4);
	return {start, static_cast<std::uint32_t>(std::min<std::uint64_t>(std::uint64_t{start} + size, UINT32_MAX))};
}

Code codeAt(Bytes header, std::size_t offset) {
	return {le32(header, offset), le32(header, offset + 4), le32(header, offset + 8), le32(header, offset + 12)};
}

Result<void> inside(Bytes image, Range range, const char *what) {
	// rangeAt clamps an overflowing end to UINT32_MAX, which no image reaches.
	if (range.end < range.start || !fits(image, range.start, range.size()))
		return fail(std::format("{} at {:#x}-{:#x} is outside the image of {:#x} bytes", what, range.start, range.end,
		                        image.size()));
	return {};
}

std::string printable(std::string_view text) {
	std::string out;
	for (char c : text)
		out += c >= 0x20 && c < 0x7F ? c : '?';
	return out;
}

class NameReader {
public:
	NameReader(Bytes fnt, std::size_t fileCount, std::size_t directoryCount)
		: fnt_(fnt), fileCount_(fileCount), visited_(directoryCount, false) {
		names_.directories.resize(directoryCount);
	}

	Result<void> walk(std::uint16_t index, std::string path, std::uint16_t parent, int depth) {
		if (depth > maxDepth)
			return fail("FNT: directory tree deeper than 64");
		if (visited_[index])
			return fail(std::format("FNT: directory {:#x} is reached twice", firstDirectoryId + index));
		visited_[index] = true;
		std::size_t entry = directoryEntrySize * index;
		std::uint32_t offset = le32(fnt_, entry);
		std::uint16_t fileId = le16(fnt_, entry + 4);
		Directory &dir = names_.directories[index];
		dir.path = path;
		dir.parent = parent;
		dir.firstFile = fileId;
		std::vector<std::pair<std::uint16_t, std::string>> children;
		for (std::size_t at = offset;;) {
			if (!fits(fnt_, at, 1))
				return fail(std::format("FNT: name list of directory {:#x} runs past the table", 0xF000 + index));
			std::uint8_t lead = fnt_[at++];
			if (lead == 0)
				break;
			std::size_t length = lead & 0x7Fu;
			if (!fits(fnt_, at, length))
				return fail("FNT: a name runs past the table");
			std::string name(reinterpret_cast<const char *>(fnt_.data() + at), length);
			at += length;
			for (char c : name)
				if (c < 0x20 || c >= 0x7F || c == '/')
					return fail("FNT: a name has bytes outside printable ASCII");
			if ((lead & 0x80) != 0) {
				if (!fits(fnt_, at, 2))
					return fail("FNT: a directory id runs past the table");
				std::uint16_t child = le16(fnt_, at);
				at += 2;
				if (child <= firstDirectoryId || std::size_t{child} - firstDirectoryId >= visited_.size())
					return fail(std::format("FNT: directory id {:#x} out of range", child));
				children.emplace_back(static_cast<std::uint16_t>(child - firstDirectoryId), path + name + "/");
			} else {
				if (fileId >= fileCount_)
					return fail(std::format("FNT: names file {}, past the FAT's {} files", fileId, fileCount_));
				if (names_.files.contains(fileId))
					return fail(std::format("FNT: names file {} twice", fileId));
				names_.files.emplace(fileId, path + name);
				names_.directories[index].files.push_back(fileId);
				++fileId;
			}
		}
		for (auto &[child, childPath] : children) {
			if (le16(fnt_, directoryEntrySize * child + 6) != firstDirectoryId + index)
				return fail(std::format("FNT: directory {:#x} does not name its parent {:#x}", firstDirectoryId + child,
				                        firstDirectoryId + index));
			names_.directories[index].directories.push_back(child);
			if (auto r = walk(child, std::move(childPath), index, depth + 1); !r)
				return r;
		}
		return {};
	}

	Result<Names> finish() {
		for (std::size_t i = 0; i < visited_.size(); ++i)
			if (!visited_[i])
				return fail(std::format("FNT: directory {:#x} is not reached from the root", firstDirectoryId + i));
		return std::move(names_);
	}

private:
	Bytes fnt_;
	std::size_t fileCount_;
	std::vector<bool> visited_;
	Names names_;
};

}  // namespace

Result<Header> readHeaderFields(Bytes first) {
	if (first.size() < headerSize)
		return fail(std::format("the image has {} bytes, fewer than a header's {}", first.size(), headerSize));
	Bytes h = first.first(headerSize);
	if (crc16(h.first(0x15E)) != le16(h, 0x15E))
		return fail("header CRC does not match: not a DS image, or a damaged one");
	Header header;
	header.gameCode.assign(reinterpret_cast<const char *>(h.data() + 0x0C), 4);
	header.capacityShift = h[0x14];
	header.version = h[0x1E];
	header.arm9 = codeAt(h, 0x20);
	header.arm7 = codeAt(h, 0x30);
	header.fnt = rangeAt(h, 0x40);
	header.fat = rangeAt(h, 0x48);
	header.arm9Overlays = rangeAt(h, 0x50);
	header.arm7Overlays = rangeAt(h, 0x58);
	header.banner = le32(h, 0x68);
	header.used = le32(h, 0x80);
	return header;
}

Result<Header> readHeader(Bytes image) {
	auto fields = readHeaderFields(image);
	if (!fields)
		return fields;
	Header header = *fields;
	for (auto [code, what] : {std::pair{header.arm9, "ARM9 code"}, std::pair{header.arm7, "ARM7 code"}}) {
		Range range{code.romOffset, static_cast<std::uint32_t>(std::min<std::uint64_t>(
		                                std::uint64_t{code.romOffset} + code.size, UINT32_MAX))};
		if (auto r = inside(image, range, what); !r)
			return std::unexpected(r.error());
	}
	for (auto [range, what] : {std::pair{header.fnt, "file name table"}, std::pair{header.fat, "file allocation table"},
	                           std::pair{header.arm9Overlays, "ARM9 overlay table"},
	                           std::pair{header.arm7Overlays, "ARM7 overlay table"}})
		if (auto r = inside(image, range, what); !r)
			return std::unexpected(r.error());
	return header;
}

Result<void> checkSupported(const Header &header) {
	if (header.gameCode != "CPUE" || header.version != 0)
		return fail(std::format("this ROM is game code {} version {}; only Pokemon Platinum (US), game code CPUE "
		                        "version 0, is supported",
		                        printable(header.gameCode), header.version));
	return {};
}

Result<std::vector<Range>> readFat(Bytes image, const Header &header) {
	if (header.fat.size() % fatEntrySize != 0)
		return fail(std::format("FAT size {:#x} is not a multiple of 8", header.fat.size()));
	std::vector<Range> files(header.fat.size() / fatEntrySize);
	for (std::size_t i = 0; i < files.size(); ++i) {
		std::size_t at = header.fat.start + fatEntrySize * i;
		files[i] = {le32(image, at), le32(image, at + 4)};
		if (files[i].end < files[i].start || !fits(image, files[i].start, files[i].size()))
			return fail(std::format("file {} at {:#x}-{:#x} is outside the image", i, files[i].start, files[i].end));
	}
	return files;
}

Result<std::vector<Overlay>> readOverlays(Bytes image, const Header &header) {
	if (header.arm9Overlays.size() % overlayEntrySize != 0)
		return fail(std::format("ARM9 overlay table size {:#x} is not a multiple of 32", header.arm9Overlays.size()));
	std::vector<Overlay> overlays(header.arm9Overlays.size() / overlayEntrySize);
	for (std::size_t i = 0; i < overlays.size(); ++i) {
		std::size_t at = header.arm9Overlays.start + overlayEntrySize * i;
		Overlay &o = overlays[i];
		o.id = le32(image, at);
		o.ramAddress = le32(image, at + 4);
		o.ramSize = le32(image, at + 8);
		o.bssSize = le32(image, at + 12);
		o.staticInitStart = le32(image, at + 16);
		o.staticInitEnd = le32(image, at + 20);
		o.fileId = le32(image, at + 24);
		std::uint32_t packed = le32(image, at + 28);
		o.compressedSize = packed & 0xFFFFFF;
		o.compressed = (packed >> 24 & 1) != 0;
	}
	return overlays;
}

Result<Names> readNames(Bytes fnt, std::size_t fileCount) {
	if (fnt.size() < directoryEntrySize)
		return fail("FNT is shorter than one directory entry");
	std::size_t count = le16(fnt, 6);
	if (count == 0 || count > maxDirectories || !fits(fnt, 0, directoryEntrySize * count))
		return fail(std::format("FNT: directory count {} does not fit the table", count));
	NameReader reader(fnt, fileCount, count);
	if (auto r = reader.walk(0, "", 0, 0); !r)
		return std::unexpected(r.error());
	return reader.finish();
}

Result<Image> Image::load(const std::filesystem::path &path) {
	std::error_code ec;
	std::uintmax_t size = std::filesystem::file_size(path, ec);
	if (ec)
		return fail(std::format("cannot read {}: {}", path.string(), ec.message()));
	if (size > maxImageSize)
		return fail(std::format("{} has {} bytes, more than any DS cartridge", path.string(), size));
	std::unique_ptr<std::FILE, int (*)(std::FILE *)> file(std::fopen(path.c_str(), "rb"), &std::fclose);
	std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
	if (!file || std::fread(data.data(), 1, data.size(), file.get()) != data.size())
		return fail(std::format("cannot read {}", path.string()));
	return fromBytes(std::move(data));
}

Result<Image> Image::fromBytes(std::vector<std::uint8_t> data) {
	Image image;
	image.data_ = std::move(data);
	Bytes bytes = image.data_;
	auto header = readHeader(bytes);
	if (!header)
		return std::unexpected(header.error());
	if (auto r = checkSupported(*header); !r)
		return std::unexpected(r.error());
	auto files = readFat(bytes, *header);
	if (!files)
		return std::unexpected(files.error());
	auto overlays = readOverlays(bytes, *header);
	if (!overlays)
		return std::unexpected(overlays.error());
	for (const Overlay &o : *overlays)
		if (o.fileId >= files->size())
			return fail(std::format("overlay {} names file {}, past the FAT", o.id, o.fileId));
	auto names = readNames(bytes.subspan(header->fnt.start, header->fnt.size()), files->size());
	if (!names)
		return std::unexpected(names.error());
	image.header_ = std::move(*header);
	image.files_ = std::move(*files);
	image.overlays_ = std::move(*overlays);
	image.names_ = std::move(*names);
	return image;
}

Result<Bytes> Image::file(std::size_t id) const {
	if (id >= files_.size())
		return fail(std::format("no file {}: the FAT has {}", id, files_.size()));
	return Bytes(data_).subspan(files_[id].start, files_[id].size());
}

Result<Bytes> codeAt(const Image &image, CodeTable table, std::size_t size) {
	if (!table.overlay) {
		const Code &arm9 = image.header().arm9;
		const Bytes all = image.bytes();
		if (std::size_t{arm9.romOffset} + arm9.size > all.size() ||
		    !fits(all.subspan(arm9.romOffset, arm9.size), table.offset, size))
			return fail(std::format("the ARM9 table at offset {:#x}, {} bytes, lies outside the code", table.offset, size));
		return all.subspan(arm9.romOffset + table.offset, size);
	}
	const auto &all = image.overlays();
	const auto ov = std::ranges::find(all, *table.overlay, &Overlay::id);
	if (ov == all.end() || ov->compressed)
		return fail(std::format("overlay {} is missing or compressed", *table.overlay));
	auto code = image.file(ov->fileId);
	if (!code)
		return std::unexpected(code.error());
	if (!fits(*code, table.offset, size))
		return fail(std::format("offset {:#x}, {} bytes, lies outside overlay {}", table.offset, size, *table.overlay));
	return code->subspan(table.offset, size);
}

}  // namespace pt::rom
