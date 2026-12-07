// Script files, level scripts and script numbers on synthetic data built here; and, when PT_ROM names the player's
// ROM, every file of its script archive.

#include <cstdlib>

#include "formats/gamescript.h"
#include "fs/tree.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;

namespace {

void appendRelative(Blob &b, std::size_t target) {
	// Relative to the end of the 4-byte offset being written.
	test::append32(b, static_cast<std::uint32_t>(static_cast<std::int64_t>(target) - static_cast<std::int64_t>(b.size() + 4)));
}

// Two entries. The first: jump-if to L1, end. L1: call SUB, jump END2. SUB: a movement for person 1, return.
// END2: end. The second entry: end. Then zero padding and the movement list.
Blob scriptFile() {
	Blob b;
	appendRelative(b, 10);
	appendRelative(b, 43);
	test::append16(b, 0xFD13);
	test::append16(b, formats::command::jumpIf);  // 10
	b.push_back(1);
	appendRelative(b, 19);
	test::append16(b, formats::command::end);  // 17
	test::append16(b, formats::command::call);  // 19: L1
	appendRelative(b, 31);
	test::append16(b, formats::command::jump);  // 25
	appendRelative(b, 41);
	test::append16(b, formats::command::move);  // 31: SUB
	test::append16(b, 1);
	appendRelative(b, 48);
	test::append16(b, formats::command::back);  // 39
	test::append16(b, formats::command::end);  // 41: END2
	test::append16(b, formats::command::end);  // 43: entry 1
	b.resize(48, 0);
	for (std::uint32_t v : {0x0Cu, 2u, 0xFEu, 0u})
		test::append16(b, v);
	return b;
}

void lengths() {
	auto at = [](std::initializer_list<std::uint8_t> bytes) {
		Blob b(bytes);
		return formats::operandLength(b, 0);
	};
	PT_CHECK(at({17, 0}) == 4 && at({44, 0}) == 1 && at({2, 0}) == 0);
	PT_CHECK(at({0x1D, 2, 4, 0}) == 4 && at({0x1D, 2, 0, 0}) == 6 && at({0x1D, 2, 9, 0}) == 2);  // 541 by mode
	PT_CHECK(at({0xCF, 1, 2}) == 3 && at({0xCF, 1, 1}) == 1);  // 463 by a mode byte
	PT_CHECK(at({0x89, 2, 0, 0}) == 14);  // 649, the loop
	PT_CHECK(!at({0x48, 3, 0, 0}));  // 840: past the table
	PT_CHECK(!at({0x1D, 2, 4}));  // a mode cut short
	PT_CHECK(!at({17}));
}

void walks() {
	Blob data = scriptFile();
	auto f = formats::readScriptFile(data);
	PT_CHECK(f.has_value());
	if (!f) {
		std::fprintf(stderr, "%s\n", f.error().message.c_str());
		return;
	}
	PT_CHECK((f->entries == std::vector<std::size_t>{10, 43}) && f->headerEnd == 10);
	PT_CHECK(f->commands.size() == 8 && f->commands.at(31).id == formats::command::move && f->commands.at(31).length == 6);
	PT_CHECK(f->movements.size() == 1 && f->movements.at(48).size() == 1 && f->movements.at(48)[0].action == 0x0C &&
	         f->movements.at(48)[0].count == 2);
	for (std::size_t n = 0; n < data.size(); ++n)
		PT_CHECK(!formats::readScriptFile(Blob(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(n))));

	// Without the marker, the table ends where it reaches the first entry.
	Blob bare;
	appendRelative(bare, 4);
	test::append16(bare, formats::command::end);
	auto b = formats::readScriptFile(bare);
	PT_CHECK(b && b->entries.size() == 1 && b->headerEnd == 4 && b->commands.size() == 1);
}

void refuses() {
	auto refused = [](Blob b) { return !formats::readScriptFile(b).has_value(); };
	Blob outside = scriptFile();
	test::put32(outside, 27, 0x1000);  // jump far past the file
	PT_CHECK(refused(outside));
	Blob inside = scriptFile();
	test::put32(inside, 27, static_cast<std::uint32_t>(-11));  // jump into the middle of the call's operand
	PT_CHECK(refused(inside));
	Blob header = scriptFile();
	test::put32(header, 27, static_cast<std::uint32_t>(-27));  // jump into the entry table
	PT_CHECK(refused(header));
	Blob unknown = scriptFile();
	test::put16(unknown, 41, 900);
	PT_CHECK(refused(unknown));
	Blob unended = scriptFile();
	test::put16(unended, 52, 0x0D);  // the list's end step is gone
	PT_CHECK(refused(unended));
	Blob onCode = scriptFile();
	test::put32(onCode, 35, static_cast<std::uint32_t>(-2));  // the list lands on the return command
	PT_CHECK(refused(onCode));
	PT_CHECK(refused(Blob{0x13, 0xFD}));  // no entries
}

void levelScripts() {
	Blob b{2};
	test::append32(b, 2000);
	b.push_back(1);
	test::append32(b, 1);
	b.push_back(0);  // 10: end of entries
	b.push_back(0);  // 11 is where the table starts: 1 past the end of the value
	b.resize(11);
	for (std::uint32_t v : {0x4001u, 1u, 5u, 0u})
		test::append16(b, v);
	b.resize(20, 0);
	auto l = formats::readLevelScripts(b);
	PT_CHECK(l && l->entries.size() == 2 && l->entries[0].type == 2 && l->entries[0].value == 2000 &&
	         l->rows.size() == 1 && l->rows[0].variable == 0x4001 && l->rows[0].script == 5);
	for (std::size_t n = 0; n < 19; ++n)
		PT_CHECK(!formats::readLevelScripts(Blob(b.begin(), b.begin() + static_cast<std::ptrdiff_t>(n))));
	Blob type = b;
	type[0] = 5;
	PT_CHECK(!formats::readLevelScripts(type));
	Blob trailing = b;
	trailing[19] = 1;
	PT_CHECK(!formats::readLevelScripts(trailing));
	Blob far = b;
	test::put32(far, 6, 0xFFFFFFF0);
	PT_CHECK(!formats::readLevelScripts(far));
	PT_CHECK(formats::readLevelScripts(Blob{0, 0, 0, 0}) && formats::readLevelScripts(Blob{0})->entries.empty());
}

void numbers() {
	auto is = [](formats::ScriptRef r, std::uint16_t f, std::uint16_t m, std::uint16_t e) {
		return r.file == f && r.messages == m && r.entry == e;
	};
	PT_CHECK(is(formats::resolveScript(2000, 7, 8), 211, 213, 0));
	PT_CHECK(is(formats::resolveScript(10493, 7, 8), 499, 541, 3));
	PT_CHECK(is(formats::resolveScript(9100, 7, 8), 0, 11, 0));
	PT_CHECK(is(formats::resolveScript(1999, 7, 8), 7, 8, 1998));
	PT_CHECK(is(formats::resolveScript(1, 7, 8), 7, 8, 0));
	PT_CHECK(is(formats::resolveScript(0, 7, 8), 402, 355, 0));
}

// The trainer line lookup: the trainer's pairs from their offset, the kind's index; none past their pairs; errors for
// a trainer past the offsets, an offset that is not a pair's.
void trainerLines() {
	Blob offsets, pairs;
	for (int o : {0, 0, 8, 4})
		test::append16(offsets, static_cast<std::uint16_t>(o));
	for (auto [t, k] : {std::pair<std::uint16_t, std::uint16_t>{1, 0}, {3, 2}, {2, 0}, {2, 6}})
		test::append16(pairs, t), test::append16(pairs, k);
	// The entry, -1 for none, -2 for an error.
	const auto line = [](const Blob &o, const Blob &p, std::uint16_t t, std::uint16_t k) {
		auto r = formats::trainerLine(o, p, t, k);
		return !r ? -2 : *r ? int{**r} : -1;
	};
	PT_CHECK(line(offsets, pairs, 1, 0) == 0);
	PT_CHECK(line(offsets, pairs, 2, 6) == 3);
	PT_CHECK(line(offsets, pairs, 3, 2) == 1);
	PT_CHECK(line(offsets, pairs, 1, 2) == -1);  // next pair is trainer 3's
	PT_CHECK(line(offsets, pairs, 0, 0) == -1);  // offset 0 is trainer 1's
	PT_CHECK(line(offsets, pairs, 4, 0) == -2);
	auto odd = offsets;
	odd[6] = 6;
	PT_CHECK(line(odd, pairs, 3, 2) == -2);
	const Blob cut(pairs.begin(), pairs.begin() + 14);
	PT_CHECK(line(offsets, cut, 2, 6) == -1);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("gamescript_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	fs::Tree tree(*image);
	auto scripts = tree.archive("fielddata/script/scr_seq.narc");
	PT_CHECK(scripts.has_value());
	if (!scripts)
		return;
	std::size_t commandFiles = 0, levelFiles = 0, empty = 0, commands = 0;
	for (std::size_t i = 0; i < scripts->size(); ++i) {
		auto m = *scripts->member(i);
		bool zero = true;
		for (auto byte : m)
			zero = zero && byte == 0;
		if (zero) {
			++empty;
			continue;
		}
		if (auto f = formats::readScriptFile(m)) {
			++commandFiles;
			commands += f->commands.size();
		} else if (formats::readLevelScripts(m)) {
			++levelFiles;
		} else {
			PT_CHECK(false);
			std::fprintf(stderr, "script file %zu: %s\n", i, f.error().message.c_str());
		}
	}
	PT_CHECK(commandFiles + levelFiles + empty == 1124 && commandFiles == 575);
	std::printf("gamescript_test: player's ROM: %zu command files (%zu commands), %zu level script files, %zu empty\n",
	            commandFiles, commands, levelFiles, empty);
}

}  // namespace

int main() {
	lengths();
	walks();
	refuses();
	levelScripts();
	numbers();
	trainerLines();
	playersRom();
	return test::finish("gamescript_test");
}
