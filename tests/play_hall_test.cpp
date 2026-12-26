// Command 177 in play (docs/design/hall-records.md): the save's records open with the script's screen, take every frame
// while they are there, and B closes the script's screen after the way out.
#include <optional>
#include <string>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "rom_fixture.h"

using namespace pt;
#include "play.h"

namespace pt::play_test {

void hallLookedAt(const rom::Image &image, const apps::PlayOptions &base) {
	const fs::Tree tree(image);
	formats::PartyMember mine;
	mine.section(0)[0] = 25;
	mine.battle[4] = 6;
	auto chip = blankChip();
	PT_CHECK(formats::addFameEntry(chip, std::vector{mine, mine}, {26, 12, 25}, true).has_value());
	auto broken = blankChip();	// a copy that holds, its ring past the end
	PT_CHECK(formats::addFameEntry(broken, std::vector{mine}, {26, 12, 25}, true).has_value());
	for (const std::size_t at : formats::fameAt) {
		broken[at + 0x2AA8] = formats::fameEntryCount;
		test::put16(broken, at + formats::fameBytes + 14, formats::saveCrc16(rom::Bytes(broken).subspan(at, formats::fameBytes + 14)));
	}
	constexpr int kLong = 200;
	struct Case {
		std::vector<std::uint8_t> save;
		bool shows;
		std::size_t errors;
	};
	for (const Case &c : {Case{chip, true, 0}, Case{blankChip(), false, 0}, Case{{}, false, 0}, Case{broken, false, 1}}) {
		apps::PlayOptions o = base;
		o.saveFile = c.save;
		o.scripts.screen = script::Screen::HallOfFame;
		PT_CHECK(!apps::serveAtOnce(o.scripts) && o.scripts.screen);  // it stays for the menus
		auto game = apps::Game::create(image, o);
		auto menus = apps::FieldMenus::create(tree);
		PT_CHECK(game && menus);
		if (!game || !menus)
			return;
		std::vector<std::string> errors;
		const auto step = [&](std::optional<input::Action> key = std::nullopt) {
			input::Actions pressed;
			if (key)
				pressed.set(static_cast<std::size_t>(*key));
			return apps::stepMenusInPlay(*menus, **game, pressed, {}, errors);
		};
		PT_CHECK(step() && errors.size() == c.errors);
		PT_CHECK((*game)->scripts().screen.has_value() == c.shows);
		if (!c.shows)
			continue;
		for (int f = 0; f < kLong; ++f)
			PT_CHECK(step());
		PT_CHECK(menus->hall().screen.shown().member == 0 && menus->hall().screen.black() == 0);
		(void)step(input::Action::Down);
		PT_CHECK(menus->hall().screen.shown().member == 1 && menus->hall().screen.cry() == 25);
		(void)step(input::Action::Cancel);
		PT_CHECK(menus->sounds() == std::vector<std::uint16_t>{0x60E} && (*game)->scripts().screen);
		int frames = 0;
		while ((*game)->scripts().screen && frames < kLong) {
			(void)step();
			++frames;
		}
		PT_CHECK(frames == 20);
		(void)step();
		PT_CHECK(!menus->hall().screen.isOpen() && errors.empty());
	}
}

}  // namespace pt::play_test
