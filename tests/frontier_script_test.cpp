// The Battle Frontier's script files and scene table on synthetic data built here; and, when PT_ROM names the player's
// ROM, every file of fr_script.narc and the scene table (docs/re/frontier-scripts.md).

#include <cstdlib>

#include "formats/frontier_script.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using namespace pt::formats::frontier;
using test::Blob;

namespace {

void appendRelative(Blob &b, std::size_t target, std::size_t from) {
	test::append32(b, static_cast<std::uint32_t>(static_cast<std::int64_t>(target) - static_cast<std::int64_t>(from)));
}

// One entry at 8. 8: jump-if (b, W) to 24. 15: a list command (34, W) naming the list at 48. 21: end; 23 padding,
// never reached. 24: call 36. 30: jump 46. 36: move (x, w) with its movement at 56, relative to the move's end; 44:
// back. 46: end. 48: the list: one record (x, b) and its end, then padding. 56: a movement of one step and its end.
Blob walkFile() {
	Blob b;
	appendRelative(b, 8, 4);
	test::append16(b, 0xFD13);
	test::append16(b, 0);
	test::append16(b, command::jumpIf);  // 8
	b.push_back(1);
	appendRelative(b, 24, 15);
	test::append16(b, 34);  // 15
	appendRelative(b, 48, 21);
	test::append16(b, command::end);  // 21
	b.push_back(0);
	test::append16(b, command::call);  // 24
	appendRelative(b, 36, 30);
	test::append16(b, command::jump);  // 30
	appendRelative(b, 46, 36);
	test::append16(b, command::move);  // 36
	test::append16(b, 0x8000);
	appendRelative(b, 56, 44);
	test::append16(b, command::back);  // 44
	test::append16(b, command::end);   // 46
	test::append16(b, 0xEEEE);         // 48
	b.push_back(0);
	test::append16(b, 0xFD13);  // 51
	while (b.size() < 56) {
		b.push_back(0);
	}
	test::append16(b, 0x0C);  // 56
	test::append16(b, 2);
	test::append16(b, 0xFD13);  // 60
	return b;
}

void lengths() {
	PT_CHECK(operandLength(0) && *operandLength(0) == 0);
	PT_CHECK(operandLength(36) && *operandLength(36) == 4);
	PT_CHECK(operandLength(126) && *operandLength(126) == 6);  // b x h b
	PT_CHECK(operandLength(184) && *operandLength(184) == 12);
	PT_CHECK(!operandLength(204));
	PT_CHECK(operandKinds(40) == "xw" && operandKinds(500) == "?");
	PT_CHECK(takesList(34) && takesList(44) && !takesList(40));
}

void walks() {
	const Blob b = walkFile();
	auto f = readScriptFile(b);
	PT_CHECK(f.has_value());
	if (!f) {
		std::fprintf(stderr, "%s\n", f.error().message.c_str());
		return;
	}
	PT_CHECK(f->entries.size() == 1 && f->entries[0] == 8 && f->headerEnd == 6);
	PT_CHECK(f->commands.size() == 8 && f->commands.contains(46) && !f->commands.contains(23));
	PT_CHECK(f->lists == std::set<std::size_t>{48});
	PT_CHECK(f->movements.size() == 1 && f->movements.contains(56) && f->movements.at(56).size() == 1 &&
	         f->movements.at(56)[0].action == 0x0C && f->movements.at(56)[0].count == 2);
}

void refuses() {
	const Blob good = walkFile();
	// Truncated anywhere: refused, never read past the end.
	for (std::size_t n = 0; n < good.size(); ++n) {
		Blob cut(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n));
		PT_CHECK(!readScriptFile(cut));
	}
	Blob badId = good;
	badId[21] = 204;  // the end becomes a command past the table
	PT_CHECK(!readScriptFile(badId));
	Blob outside = good;
	outside[0] = 0xF0;  // the entry before the file
	outside[1] = outside[2] = outside[3] = 0xFF;
	PT_CHECK(!readScriptFile(outside));
	Blob jumpOut = good;
	jumpOut[14] = 0x7F;  // the jump-if's target past the end
	PT_CHECK(!readScriptFile(jumpOut));
	Blob overlap = good;
	overlap[32] = 9;  // the jump to 46 becomes one to 45, inside the back
	PT_CHECK(!readScriptFile(overlap));
	Blob noEnd = good;
	noEnd[60] = 0;  // the movement's end is gone
	PT_CHECK(!readScriptFile(noEnd));
	PT_CHECK(!readScriptFile(Blob{0x13, 0xFD, 0, 0}));  // no entries
}

void scenes() {
	Blob table(kSceneCount * kSceneStride, 0);
	table[3 * kSceneStride + 0x0C] = 1;
	table[3 * kSceneStride + 0x0E] = 0x6D;
	table[3 * kSceneStride + 0x0F] = 0x01;
	table[3 * kSceneStride + 0x16] = 2;  // the first layer: screen 2, tiles 0, colours 0x81
	table[3 * kSceneStride + 0x1A] = 0x81;
	for (std::size_t at = 0x1C; at < 0x22; ++at) {
		table[3 * kSceneStride + at] = 0xFF;  // no second layer
	}
	table[3 * kSceneStride + 0x22] = 1;
	auto s = sceneAt(table, 3);
	PT_CHECK(s && s->file == 1 && s->messages == 0x16D && s->layers[0] == (SceneLayer{2, 0, 0x81}) && !s->layers[1]);
	PT_CHECK(s && s->cameraScrolls && !s->backFollows);
	PT_CHECK(!sceneAt(table, kSceneCount));
	PT_CHECK(!sceneAt(Blob(kSceneStride * 3, 0), 3));
}

// The scene table: overlay 104 at 0x116B4 (frontier-scripts.md, Scenes).
constexpr rom::CodeTable kScenes{104, 0x116B4};

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("frontier_script_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	fs::Tree tree(*image);
	auto scripts = tree.archive("frontier/script/fr_script.narc");
	PT_CHECK(scripts.has_value());
	if (!scripts) {
		return;
	}
	std::size_t commands = 0;
	for (std::size_t i = 0; i < scripts->size(); ++i) {
		auto f = readScriptFile(*scripts->member(i));
		PT_CHECK(f.has_value());
		if (!f) {
			std::fprintf(stderr, "frontier script file %zu: %s\n", i, f.error().message.c_str());
			continue;
		}
		commands += f->commands.size();
	}
	PT_CHECK(scripts->size() == 11);
	auto table = rom::codeAt(*image, kScenes, kSceneCount * kSceneStride);
	PT_CHECK(table.has_value());
	if (table) {
		auto factory = sceneAt(*table, 3);
		PT_CHECK(factory && factory->file == 1 && factory->layers[0] == (SceneLayer{2, 0, 129}) &&
				 factory->layers[1] == (SceneLayer{3, 0, 129}) && factory->cameraScrolls && !factory->backFollows);
		for (std::uint8_t k = 0; k < kSceneCount; ++k) {
			auto s = sceneAt(*table, k);
			PT_CHECK(s && s->file < scripts->size());
		}
	}
	std::printf("frontier_script_test: player's ROM: %zu files, %zu commands\n", scripts->size(), commands);
}

}  // namespace

int main() {
	lengths();
	walks();
	refuses();
	scenes();
	playersRom();
	return test::finish("frontier_script_test");
}
