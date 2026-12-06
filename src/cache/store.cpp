#include "cache/store.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <random>

#include "cache/sha256.h"

namespace pt::cache {

namespace fs = std::filesystem;

namespace {

// An entry: magic, the SHA-256 of all that follows it, the converter's version, the key's length, the key, the data.
// The version is outside the key too, so that prune can read it without taking the key apart.
constexpr std::array<std::uint8_t, 8> kMagic{'P', 'T', 'C', 'A', 'C', 'H', 'E', '1'};
constexpr std::size_t kDigestAt = kMagic.size(), kVersionAt = kDigestAt + 32, kKeyAt = kVersionAt + 8;
constexpr std::string_view kEntry = ".entry", kPartial = ".partial-";

void put32(Bytes &out, std::uint32_t value) {
	for (int i = 0; i < 4; ++i) {
		out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
	}
}

std::uint32_t get32(std::span<const std::uint8_t> in, std::size_t at) {
	return std::uint32_t{in[at]} | std::uint32_t{in[at + 1]} << 8 | std::uint32_t{in[at + 2]} << 16 | std::uint32_t{in[at + 3]} << 24;
}

bool validName(std::string_view name) {
	return !name.empty() && name.size() <= 64 && std::ranges::all_of(name, [](char c) {
		return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
	});
}

// The whole file, if it can be read; anything else is nothing.
std::optional<Bytes> readFile(const fs::path &path, std::size_t most = SIZE_MAX) {
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		return std::nullopt;
	}
	Bytes out;
	std::array<char, 65536> buffer{};
	while (out.size() < most) {
		in.read(buffer.data(), static_cast<std::streamsize>(std::min(buffer.size(), most - out.size())));
		if (in.gcount() <= 0) {
			break;
		}
		out.insert(out.end(), buffer.begin(), buffer.begin() + in.gcount());
	}
	if (in.bad()) {
		return std::nullopt;
	}
	return out;
}

bool isStoreFile(std::span<const std::uint8_t> bytes) {
	return bytes.size() >= kKeyAt && std::ranges::equal(bytes.first(kMagic.size()), kMagic);
}

// A name for a partial write that no other writer, in this process or another, picks.
std::string partialName() {
	static std::atomic<std::uint64_t> counter{0};
	thread_local const std::uint64_t salt = std::random_device{}() * 0x100000000ull + std::random_device{}();
	return std::string(kPartial) + std::to_string(salt) + "-" + std::to_string(counter++);
}

}  // namespace

Bytes Key::canonical() const {
	Bytes out;
	const auto part = [&](std::string_view text) {
		put32(out, static_cast<std::uint32_t>(text.size()));
		out.insert(out.end(), text.begin(), text.end());
	};
	part(source);
	part(converter.name);
	put32(out, 4);
	put32(out, converter.version);
	part(options);
	return out;
}

std::expected<Store, std::string> Store::open(fs::path root) {
	std::error_code error;
	fs::create_directories(root, error);
	if (error || !fs::is_directory(root, error)) {
		return std::unexpected("cannot use the cache folder " + root.string() + (error ? ": " + error.message() : ""));
	}
	return Store(std::move(root));
}

fs::path Store::pathOf(const Key &key) const {
	return root_ / std::string(key.converter.name) / (hex(sha256(key.canonical())) + std::string(kEntry));
}

std::optional<Bytes> Store::load(const Key &key) const {
	if (!validName(key.converter.name)) {
		return std::nullopt;
	}
	auto bytes = readFile(pathOf(key));
	if (!bytes || !isStoreFile(*bytes)) {
		return std::nullopt;
	}
	const std::span<const std::uint8_t> all(*bytes);
	const Digest digest = sha256(all.subspan(kVersionAt));
	if (!std::ranges::equal(digest, all.subspan(kDigestAt, 32))) {
		return std::nullopt;
	}
	// A file under another key's name, by a collision of names or by hand, is not this key's.
	const Bytes canonical = key.canonical();
	const std::uint32_t keyLength = get32(all, kVersionAt + 4);
	if (get32(all, kVersionAt) != key.converter.version || keyLength != canonical.size() ||
		all.size() - kKeyAt < keyLength || !std::ranges::equal(all.subspan(kKeyAt, keyLength), canonical)) {
		return std::nullopt;
	}
	return Bytes(bytes->begin() + static_cast<std::ptrdiff_t>(kKeyAt + keyLength), bytes->end());
}

bool Store::save(const Key &key, std::span<const std::uint8_t> data) const {
	if (!validName(key.converter.name)) {
		return false;
	}
	const Bytes canonical = key.canonical();
	Bytes file(kMagic.begin(), kMagic.end());
	file.resize(kVersionAt);
	put32(file, key.converter.version);
	put32(file, static_cast<std::uint32_t>(canonical.size()));
	file.insert(file.end(), canonical.begin(), canonical.end());
	file.insert(file.end(), data.begin(), data.end());
	const Digest digest = sha256(std::span(file).subspan(kVersionAt));
	std::ranges::copy(digest, file.begin() + kDigestAt);

	const fs::path target = pathOf(key);
	std::error_code error;
	fs::create_directories(target.parent_path(), error);
	if (error) {
		return false;
	}
	const fs::path partial = target.parent_path() / (target.filename().string() + partialName());
	{
		std::ofstream out(partial, std::ios::binary | std::ios::trunc);
		out.write(reinterpret_cast<const char *>(file.data()), static_cast<std::streamsize>(file.size()));
		if (!out.flush()) {
			out.close();
			fs::remove(partial, error);
			return false;
		}
	}
	fs::rename(partial, target, error);
	if (error) {
		fs::remove(partial, error);
		return false;
	}
	return true;
}

std::size_t Store::prune(std::span<const Converter> current) const {
	std::size_t deleted = 0;
	for (const Converter &converter : current) {
		if (!validName(converter.name)) {
			continue;
		}
		std::error_code error;
		for (fs::directory_iterator it(root_ / std::string(converter.name), error), end; !error && it != end; it.increment(error)) {
			std::error_code fileError;
			if (!it->is_regular_file(fileError) || fileError) {
				continue;
			}
			const std::string name = it->path().filename().string();
			const auto head = readFile(it->path(), kKeyAt);
			if (!head || !isStoreFile(*head)) {
				continue;  // not the store's: left alone
			}
			bool stale = false;
			if (name.contains(kPartial)) {
				const auto written = it->last_write_time(fileError);
				stale = !fileError && fs::file_time_type::clock::now() - written > std::chrono::hours(1);
			} else if (name.ends_with(kEntry)) {
				stale = get32(*head, kVersionAt) != converter.version;
			}
			if (stale && fs::remove(it->path(), fileError)) {
				++deleted;
			}
		}
	}
	return deleted;
}

}  // namespace pt::cache
