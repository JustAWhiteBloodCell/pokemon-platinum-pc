// SHA-256 against the standard's examples, and the store: hits and misses, entries refused when damaged, stale or
// another key's, writes that leave nothing half done, and prune touching only what is the store's.
#include <chrono>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

#include "cache/sha256.h"
#include "cache/store.h"

using namespace pt;
namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

cache::Bytes bytes(std::string_view text) { return cache::Bytes(text.begin(), text.end()); }

void testSha256() {
	check(cache::hex(cache::sha256(bytes(""))) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "empty");
	check(cache::hex(cache::sha256(bytes("abc"))) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "abc");
	check(cache::hex(cache::sha256(bytes("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"))) ==
			  "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
		  "56 bytes: the length goes into a second block");
	check(cache::hex(cache::sha256(cache::Bytes(1'000'000, 'a'))) ==
			  "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0",
		  "a million a");
}

void testKeys() {
	const cache::Key a{"ab", {"conv", 1}, "c"}, b{"a", {"bconv", 1}, "c"};
	check(a.canonical() != b.canonical(), "parts cannot slide into one another");
	const cache::Key c{"ab", {"conv", 2}, "c"}, d{"ab", {"conv", 1}, "d"};
	check(a.canonical() != c.canonical() && a.canonical() != d.canonical(), "version and options are in the key");
}

fs::path freshFolder() {
	const fs::path root = fs::temp_directory_path() / ("pt-cache-test-" + std::to_string(::getpid()));
	fs::remove_all(root);
	return root;
}

void overwrite(const fs::path &path, std::size_t at, std::uint8_t value) {
	std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
	file.seekp(static_cast<std::streamoff>(at));
	file.put(static_cast<char>(value));
}

void testStore(const fs::path &root) {
	auto store = cache::Store::open(root);
	check(store.has_value(), "open");
	if (!store) {
		return;
	}
	const cache::Key key{"0123", {"texture", 3}, "scale=4"};
	check(!store->load(key), "empty at first");
	check(store->save(key, bytes("converted")), "save");
	check(store->load(key) == bytes("converted"), "load what was saved");
	check(store->save(key, bytes("again")) && store->load(key) == bytes("again"), "saving again replaces it");
	check(store->save(key, {}) && store->load(key) == cache::Bytes{}, "empty data is data");
	check(!store->load({"0123", {"texture", 4}, "scale=4"}), "another version misses");
	check(!store->load({"0123", {"texture", 3}, "scale=1"}), "other options miss");
	check(!store->save({"0123", {"../out", 1}, ""}, bytes("x")), "a converter name that is no folder name is refused");

	// Damage of any one byte, or a cut anywhere, makes it a miss.
	store->save(key, bytes("converted"));
	const fs::path path = store->pathOf(key);
	const auto size = static_cast<std::size_t>(fs::file_size(path));
	bool allMiss = true;
	for (std::size_t at = 0; at < size; ++at) {
		store->save(key, bytes("converted"));
		std::ifstream in(path, std::ios::binary);
		in.seekg(static_cast<std::streamoff>(at));
		const auto was = static_cast<std::uint8_t>(in.get());
		in.close();
		overwrite(path, at, static_cast<std::uint8_t>(was ^ 0x40));
		allMiss = allMiss && !store->load(key);
	}
	check(allMiss, "every damaged byte is a miss");
	bool cutsMiss = true;
	for (std::size_t length = 0; length < size; ++length) {
		store->save(key, bytes("converted"));
		fs::resize_file(path, length);
		cutsMiss = cutsMiss && !store->load(key);
	}
	check(cutsMiss, "every cut is a miss");

	// Another key's good entry under this key's name is not this key's.
	const cache::Key other{"4567", {"texture", 3}, "scale=4"};
	store->save(other, bytes("other"));
	fs::copy_file(store->pathOf(other), path, fs::copy_options::overwrite_existing);
	check(!store->load(key), "another key's entry under this name is a miss");

	int built = 0;
	const auto build = [&]() -> std::expected<cache::Bytes, std::string> {
		++built;
		return bytes("built");
	};
	fs::remove(path);
	auto first = store->getOrBuild(key, build);
	auto second = store->getOrBuild(key, build);
	check(first == bytes("built") && second == bytes("built") && built == 1, "getOrBuild builds once");
	check(store->hits() == 1 && store->misses() == 1 && store->failedSaves() == 0, "counts");
	auto failing = store->getOrBuild(cache::Key{"89", {"texture", 3}, ""},
									 []() -> std::expected<cache::Bytes, std::string> { return std::unexpected("bad"); });
	check(!failing && !store->load(cache::Key{"89", {"texture", 3}, ""}), "a failed build saves nothing");

	bool noPartials = true;
	for (const auto &entry : fs::recursive_directory_iterator(root)) {
		noPartials = noPartials && !entry.path().filename().string().contains(".partial-");
	}
	check(noPartials, "writes leave nothing beside the entries");
}

void testPrune(const fs::path &root) {
	auto store = cache::Store::open(root);
	if (!store) {
		return;
	}
	const cache::Key old{"aa", {"model", 1}, ""}, current{"bb", {"model", 2}, ""}, otherConverter{"cc", {"sound", 1}, ""};
	store->save(old, bytes("1"));
	store->save(current, bytes("2"));
	store->save(otherConverter, bytes("3"));
	const fs::path folder = root / "model";
	{
		std::ofstream(folder / "notes.txt") << "not the store's";
	}
	// What an interrupted write left: the store's beginning under a partial name. One old, one new.
	fs::copy_file(store->pathOf(current), folder / "x.entry.partial-old");
	fs::copy_file(store->pathOf(current), folder / "x.entry.partial-new");
	fs::last_write_time(folder / "x.entry.partial-old", fs::file_time_type::clock::now() - std::chrono::hours(2));
	fs::create_directory(folder / "sub.entry");

	const std::vector<cache::Converter> now{{"model", 2}};
	check(store->prune(now) == 2, "prune deletes the old version and the old partial write");
	check(!fs::exists(store->pathOf(old)) && store->load(current) == bytes("2"), "the current version stays");
	check(store->load(otherConverter) == bytes("3"), "converters not named are left alone");
	check(fs::exists(folder / "notes.txt") && fs::exists(folder / "sub.entry"), "what is not the store's is left alone");
	check(fs::exists(folder / "x.entry.partial-new") && !fs::exists(folder / "x.entry.partial-old"), "a recent partial stays");
}

void testUnusable(const fs::path &root) {
	const fs::path file = root / "a-file";
	{
		std::ofstream(file) << "x";
	}
	check(!cache::Store::open(file / "below").has_value(), "a folder that cannot be made");
	check(!cache::Store::open(file).has_value(), "a file is no folder");
}

}  // namespace

int main() {
	testSha256();
	testKeys();
	const fs::path root = freshFolder();
	testStore(root / "store");
	testPrune(root / "prune");
	testUnusable(root);
	fs::remove_all(root);
	return failures == 0 ? 0 : 1;
}
