#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "fs/archive.h"
#include "rom/rom.h"

// The ROM's files as one tree, by path, and the members of its archives (docs/re/files.md).
namespace pt::fs {

class Tree {
public:
	// The image must outlive the tree.
	explicit Tree(const rom::Image &image);

	// The image, for tables in the ARM9 code.
	const rom::Image &image() const { return *image_; }
	// A named file's FAT id, by its full path ("dir/sub/name"). Overlays have no names.
	std::optional<std::uint16_t> find(std::string_view path) const;
	// The files and directories directly in a directory ("" is the root, otherwise "dir/sub/"), sorted by name.
	std::vector<std::string> list(std::string_view directory) const;

	Result<Bytes> file(std::size_t id) const { return image_->file(id); }
	Result<Bytes> file(std::string_view path) const;
	// A file read as an archive.
	Result<Archive> archive(std::string_view path) const;
	// An archive member's data, decoded when it is compressed.
	Result<std::vector<std::uint8_t>> member(std::string_view archivePath, std::size_t index) const;

private:
	const rom::Image *image_;
	std::map<std::string, std::uint16_t, std::less<>> byPath_;
};

}  // namespace pt::fs
