// Command 177's screen (docs/design/hall-records.md): its keys, its mouse and its times over made entries, and with
// PT_ROM its pictures, which tools/harness/hall_records.py compares with the game's.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "apps/hall_records.h"
#include "apps/menu_draw.h"
#include "rom_fixture.h"

namespace {

using namespace pt;
using enum input::Action;

constexpr int kOpened = 200, kGap = 80;	 // hall_records.py's frames
constexpr std::uint16_t kChoose = 0x5DC, kLeave = 0x60E;

struct Shown {
	apps::HallRecords screen;
	std::vector<std::uint16_t> heard;  // sounds, and cries by species

	void step(std::optional<input::Action> key = std::nullopt, const input::Pointer &pointer = {}) {
		input::Actions pressed;
		if (key)
			pressed.set(static_cast<std::size_t>(*key));
		screen.step(pressed, pointer, heard);
		if (const auto cry = screen.cry())
			heard.push_back(*cry);
	}
	void rest(int frames) {
		for (int k = 0; k < frames; ++k)
			step();
	}
	void press(std::initializer_list<input::Action> keys) {
		for (const input::Action key : keys) {
			step(key);
			rest(kGap - 1);
		}
	}
	void click(float x, float y) {
		step(std::nullopt, input::Pointer{.at = std::array{x / 256, y / 192}, .moved = true, .clicked = true});
		rest(kGap - 1);
	}
	[[nodiscard]] std::pair<std::size_t, std::size_t> at() const { return {screen.shown().entry, screen.shown().member}; }
};

using At = std::pair<std::size_t, std::size_t>;
using Heard = std::vector<std::uint16_t>;

formats::FameEntry entry(std::uint32_t number, std::initializer_list<std::uint16_t> species) {
	formats::FameEntry out{.number = number, .date = {26, 1, 2}, .members = {}};
	for (const std::uint16_t s : species) {
		formats::FameMember m;
		m.species = s;
		m.level = 5;
		m.nickname.fill(0xFFFF);
		m.trainerName.fill(0xFFFF);
		out.members.push_back(m);
	}
	return out;
}

bool opened(Shown &s, const fs::Tree &tree, std::size_t glyphs, std::vector<formats::FameEntry> entries) {
	const auto open = s.screen.open(tree, std::move(entries), nullptr, glyphs);
	PT_CHECK(open.has_value());
	return open.has_value();
}

void keys(const fs::Tree &tree, std::size_t glyphs) {
	const std::vector<formats::FameEntry> three{entry(3, {1}), entry(2, {393, 201, 479}), entry(1, {387, 390})};
	Shown s;
	if (!opened(s, tree, glyphs, three))
		return;
	PT_CHECK(s.screen.black() == apps::kBlendFull);
	s.step(Cancel);	 // nothing is taken while it opens
	s.rest(kOpened);
	PT_CHECK(s.at() == At(0, 0) && s.screen.black() == 0 && s.heard == Heard{1});
	// Up from the first member goes to the older entry's last, Down past the last to the newer entry's first.
	s.press({Up});
	PT_CHECK(s.at() == At(1, 2));
	s.press({Up, Up});
	PT_CHECK(s.at() == At(1, 0));
	s.press({Down, Down, Down});
	PT_CHECK(s.at() == At(0, 0));
	PT_CHECK(s.heard == Heard({1, 479, 201, 393, 201, 479, 1}));
	// Left is older and Right newer, round the entries there are; the moves stay chosen.
	s.press({Confirm, Left, Down, Left});
	PT_CHECK(s.at() == At(2, 0) && s.screen.shown().moves);
	s.press({Left});
	PT_CHECK(s.at() == At(0, 0));
	s.press({Right, Confirm});
	PT_CHECK(s.at() == At(2, 0) && !s.screen.shown().moves);
	// While one entry follows another the old pictures go first, then the new ones come before the words.
	s.step(Right);
	PT_CHECK(s.at() == At(2, 0) && s.screen.shown().title && s.screen.shown().members);
	s.rest(5);
	PT_CHECK(!s.screen.shown().title && s.screen.shown().members);
	s.rest(5);
	PT_CHECK(s.at() == At(1, 0) && !s.screen.shown().members);
	s.rest(kGap);
	// The mouse: another member, the chosen one's moves, the title's halves, and nothing beside them.
	s.heard.clear();
	s.click(200, 56);
	PT_CHECK(s.at() == At(1, 2) && s.heard == Heard{479});
	s.click(200, 56);
	PT_CHECK(s.screen.shown().moves);
	s.click(100, 170);
	PT_CHECK(!s.screen.shown().moves);
	s.click(56, 112);  // the sixth member's place, empty here
	PT_CHECK(s.at() == At(1, 2));
	s.click(20, 10);
	PT_CHECK(s.at() == At(2, 0));
	s.click(240, 10);
	PT_CHECK(s.at() == At(1, 0));
	s.heard.clear();
	s.step(Cancel);
	PT_CHECK(s.heard == Heard{kLeave} && !s.screen.ended());
	s.rest(kGap);
	PT_CHECK(s.screen.ended() && s.screen.black() == apps::kBlendFull);
	// One entry alone has no other; none, or only one without members, ends at once.
	Shown one;
	if (opened(one, tree, glyphs, {entry(1, {1})})) {
		one.rest(kOpened);
		one.press({Left, Right, Up, Down, Confirm});
		PT_CHECK(one.at() == At(0, 0) && one.heard == Heard({1, kChoose}));
	}
	Shown none;
	PT_CHECK(opened(none, tree, glyphs, {}) && none.screen.ended());
	PT_CHECK(opened(none, tree, glyphs, {entry(1, {})}) && none.screen.ended());
}

// The records of the chip PT_HALL_CHIP names (hall_records.py --chip) as PPMs in PT_HALL_PICTURES, a case each.
void pictures(const rom::Image &image, const fs::Tree &tree) {
	const char *chipFile = std::getenv("PT_HALL_CHIP"), *folder = std::getenv("PT_HALL_PICTURES");
	auto party = apps::readPartyArt(tree);
	auto menu = apps::readMenuArt(tree);
	auto data = sim::battle::readData(image);
	PT_CHECK(party && menu && data);
	if (!party || !menu || !data)
		return;
	auto names = tree.member(apps::kBankArchive, 412);
	auto species = names ? formats::readBank(*names, party->font.glyphs.size()) : std::unexpected(rom::Error{"no names"});
	PT_CHECK(species.has_value());
	if (!species)
		return;
	std::vector<formats::FameEntry> entries{entry(3, {1}), entry(2, {393, 201, 479, 25, 150, 130}), entry(1, {387, 390})};
	if (chipFile != nullptr) {
		std::ifstream in(chipFile, std::ios::binary);
		const std::vector<std::uint8_t> chip{std::istreambuf_iterator<char>(in), {}};
		auto read = formats::readFameRecords(chip);
		PT_CHECK(read && read->size() == 3);
		if (!read)
			return;
		entries = std::move(*read);
	}
	const std::vector<std::pair<std::string, std::vector<input::Action>>> cases{
		{"open", {}},
		{"moves", {Confirm}},
		{"older", {Left}},
		{"older-1", {Left, Down}},
		{"older-2", {Left, Down, Down}},
		{"older-3", {Left, Down, Down, Down}},
		{"older-4", {Left, Down, Down, Down, Down}},
		{"older-5", {Left, Down, Down, Down, Down, Down}},
		{"older-moves", {Left, Confirm, Down}},
		{"last", {Up}},
		{"oldest", {Left, Left, Down}},
		{"newer", {Left, Left, Right}},
		{"past", {Up, Down}},
		{"nothing", {}},
	};
	for (const auto &[name, pressed] : cases) {
		Shown s;
		const auto open = s.screen.open(tree, entries, &*data, party->font.glyphs.size());
		PT_CHECK(open.has_value());
		if (!open)
			return;
		s.rest(kOpened);
		for (const input::Action key : pressed)
			s.press({key});
		const render::Picture out = s.screen.picture({.art = nullptr, .party = &*party, .menu = &*menu, .species = *species, .sprites = {}, .data = nullptr});
		PT_CHECK(out.extent.width == apps::kScreenWidth && out.extent.height == apps::kScreenHeight);
		if (folder == nullptr)
			continue;
		std::ofstream file(std::string(folder) + "/" + name + ".ppm", std::ios::binary);
		file << "P6 " << out.extent.width << " " << out.extent.height << " 255\n";
		for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes)
			file.write(reinterpret_cast<const char *>(&out.rgba[i]), render::kColorChannels);
	}
}

}  // namespace

int main() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("hall_records_test: PT_ROM not set, the player's ROM not read\n");
		return test::finish("hall_records_test");
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (image) {
		const fs::Tree tree(*image);
		auto party = apps::readPartyArt(tree);
		PT_CHECK(party.has_value());
		if (party)
			keys(tree, party->font.glyphs.size());
		pictures(*image, tree);
	}
	return test::finish("hall_records_test");
}
