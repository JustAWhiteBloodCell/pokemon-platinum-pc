#include "fs/tree.h"

#include <algorithm>
#include <format>

namespace pt::fs {

Tree::Tree(const rom::Image &image) : image_(&image) {
	for (const auto &[id, path] : image.names().files)
		byPath_.emplace(path, id);
}

std::optional<std::uint16_t> Tree::find(std::string_view path) const {
	auto it = byPath_.find(path);
	if (it == byPath_.end())
		return std::nullopt;
	return it->second;
}

std::vector<std::string> Tree::list(std::string_view directory) const {
	std::vector<std::string> out;
	for (const rom::Directory &dir : image_->names().directories) {
		if (dir.path != directory)
			continue;
		for (std::uint16_t child : dir.directories)
			out.push_back(image_->names().directories[child].path.substr(dir.path.size()));
		for (std::uint16_t id : dir.files)
			out.push_back(image_->names().files.at(id).substr(dir.path.size()));
	}
	std::sort(out.begin(), out.end());
	return out;
}

Result<Bytes> Tree::file(std::string_view path) const {
	auto id = find(path);
	if (!id)
		return std::unexpected(Error{std::format("no file {} in the ROM", path)});
	return image_->file(*id);
}

Result<Archive> Tree::archive(std::string_view path) const {
	auto bytes = file(path);
	if (!bytes)
		return std::unexpected(bytes.error());
	auto archive = Archive::read(*bytes);
	if (!archive)
		return std::unexpected(Error{std::format("{}: {}", path, archive.error().message)});
	return archive;
}

Result<std::vector<std::uint8_t>> Tree::member(std::string_view archivePath, std::size_t index) const {
	auto archive = this->archive(archivePath);
	if (!archive)
		return std::unexpected(archive.error());
	auto bytes = archive->member(index);
	if (!bytes)
		return std::unexpected(Error{std::format("{}: {}", archivePath, bytes.error().message)});
	if (auto unpacked = unpackMember(*bytes))
		return std::move(*unpacked);
	return std::vector<std::uint8_t>(bytes->begin(), bytes->end());
}

}  // namespace pt::fs
