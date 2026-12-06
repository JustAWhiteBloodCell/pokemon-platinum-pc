#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pt::cache {

using Bytes = std::vector<std::uint8_t>;

struct Converter {
	std::string_view name;  // letters, digits, '-' and '_': it names a folder
	// Raised on any change to what the converter makes, the parsing it does included: that is how entries go stale.
	std::uint32_t version = 0;
};

// One converted asset: what it was made from, by what, and how (CLAUDE.md, "Cache").
struct Key {
	std::string_view source;  // the SHA-256, in hex, of the bytes it was made from (sourceHash)
	Converter converter;
	std::string_view options;

	// Each part with its length before it, so that no two keys give the same text.
	[[nodiscard]] Bytes canonical() const;
};

// Converted assets in a folder, one file each, under a folder per converter. All of it can be made again: an entry that
// is missing, stale, damaged or unreadable is a miss, and losing the folder costs time only. Several processes may use
// it at once; an entry is written beside its place and renamed into it, so it is never seen half written.
class Store {
public:
	// Makes the folder if it is not there. Fails only if it cannot be used at all.
	[[nodiscard]] static std::expected<Store, std::string> open(std::filesystem::path root);

	[[nodiscard]] std::optional<Bytes> load(const Key &key) const;
	// False if it could not be written, which is not an error to the caller: the asset is made again next time.
	bool save(const Key &key, std::span<const std::uint8_t> data) const;

	// The entry, or else what build makes, which is then saved.
	template <typename Build>
	auto getOrBuild(const Key &key, Build &&build) -> decltype(build()) {
		if (auto found = load(key)) {
			++hits_;
			return std::move(*found);
		}
		++misses_;
		auto built = build();
		if (built && !save(key, *built)) {
			++failedSaves_;
		}
		return built;
	}

	// Deletes the entries of these converters made by another version, and what interrupted writes left over an hour
	// ago. Touches only regular files that begin as the store's own do, and only in these converters' folders. Says how
	// many it deleted.
	std::size_t prune(std::span<const Converter> current) const;

	[[nodiscard]] std::filesystem::path pathOf(const Key &key) const;
	std::size_t hits() const { return hits_; }
	std::size_t misses() const { return misses_; }
	std::size_t failedSaves() const { return failedSaves_; }

private:
	explicit Store(std::filesystem::path root) : root_(std::move(root)) {}

	std::filesystem::path root_;
	std::size_t hits_ = 0, misses_ = 0, failedSaves_ = 0;
};

}  // namespace pt::cache
