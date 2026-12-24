// The title screen's top screen (docs/design/title-screen.md): the blink of PRESS START, and the layers' order and
// blend, on art built here.

#include <cstdint>
#include <vector>

#include "apps/title_screen.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

// One 8 x 8 tile of colour index `v` everywhere, at `bits` a pixel.
formats::g2d::Tiles solid(std::uint8_t bits, std::uint8_t v) {
	formats::g2d::Tiles t;
	t.bits = bits;
	if (bits == 4) {
		t.data.assign(32, 0);  // tile 0 clear
		t.data.resize(64, static_cast<std::uint8_t>(v | v << 4));
	} else {
		t.data.assign(64, 0);
		t.data.resize(128, v);
	}
	return t;
}

// A 256 x 192 screen with tile 1 in the given rows of tiles (from, to), tile 0 elsewhere.
formats::g2d::Screen rows(unsigned from, unsigned to) {
	formats::g2d::Screen s;
	s.width = 256;
	s.height = 192;
	s.entries.resize(32 * 24);
	for (unsigned y = from; y < to; ++y) {
		for (unsigned x = 0; x < 32; ++x) {
			s.entries[y * 32 + x].tile = 1;
		}
	}
	return s;
}

std::uint16_t at(const render::Picture &p, unsigned x, unsigned y) {
	const std::uint8_t *c = &p.rgba[(std::size_t{y} * p.extent.width + x) * 4];
	return static_cast<std::uint16_t>(c[0] >> 3 | (c[1] >> 3) << 5 | (c[2] >> 3) << 10);
}

void blink() {
	PT_CHECK(!apps::pressStartShown(0));
	PT_CHECK(!apps::pressStartShown(65));
	PT_CHECK(apps::pressStartShown(66));
	PT_CHECK(apps::pressStartShown(97));
	PT_CHECK(!apps::pressStartShown(98));
	PT_CHECK(!apps::pressStartShown(129));
	PT_CHECK(apps::pressStartShown(130));
}

void layers() {
	apps::TitleArt art;
	art.bandTiles = solid(4, 1);
	art.logoTiles = solid(8, 3);
	art.colors = {0x7FFF, 0x0010};  // backdrop, the bands' and gradient's colour 1
	art.logoColors = {0, 0, 0, 0x03E0};
	art.bands = rows(0, 4);       // rows 0-3
	art.gradient = rows(2, 6);    // rows 2-5: over the bands in 2-3, alone in 4-5
	art.logo = rows(3, 4);        // row 3
	const render::Picture p = apps::titlePicture(art, 0);
	PT_CHECK(at(p, 0, 0) == 0x0010);    // the bands
	PT_CHECK(at(p, 0, 16) == 0x0014);   // 16 x 10/16 + 16 x 10/16 = 20 in red
	PT_CHECK(at(p, 0, 24) == 0x03E0);   // the logo in front
	PT_CHECK(at(p, 0, 32) == 0x0010);   // the gradient alone, not blended
	PT_CHECK(at(p, 0, 100) == 0x7FFF);  // the backdrop
}

input::Actions press(input::Action a) {
	input::Actions out;
	out.set(static_cast<std::size_t>(a));
	return out;
}

void menuKeys() {
	using apps::MainMenuChoice;
	using input::Action;
	apps::MainMenu menu{apps::ContinueInfo{}, 0, 0};
	PT_CHECK(apps::stepMainMenu(menu, press(Action::Up)) == MainMenuChoice::None && menu.cursor == 0);
	PT_CHECK(apps::stepMainMenu(menu, press(Action::Down)) == MainMenuChoice::None && menu.cursor == 1);
	PT_CHECK(apps::stepMainMenu(menu, press(Action::Down)) == MainMenuChoice::None && menu.cursor == 1);
	PT_CHECK(apps::stepMainMenu(menu, press(Action::Confirm)) == MainMenuChoice::NewGame);
	menu.cursor = 0;
	PT_CHECK(apps::stepMainMenu(menu, press(Action::Confirm)) == MainMenuChoice::Continue);
	PT_CHECK(apps::stepMainMenu(menu, press(Action::Cancel)) == MainMenuChoice::Back);
	PT_CHECK(menu.frame == 6);
	apps::MainMenu fresh;
	PT_CHECK(apps::stepMainMenu(fresh, press(Action::Down)) == MainMenuChoice::None && fresh.cursor == 0);
	PT_CHECK(apps::stepMainMenu(fresh, press(Action::Confirm)) == MainMenuChoice::NewGame);
}

// The title, then the menu with a save, or NEW GAME at once without one; B goes back to the title.
void flow() {
	using apps::MainMenuChoice;
	using input::Action;
	apps::TitleFlow none;
	PT_CHECK(apps::stepTitleFlow(none, {}) == MainMenuChoice::None && none.titleFrame == 1);
	PT_CHECK(apps::stepTitleFlow(none, press(Action::Confirm)) == MainMenuChoice::NewGame && !none.inMenu);
	PT_CHECK(none.frames == 2);
	apps::TitleFlow saved;
	saved.menu.save = apps::ContinueInfo{};
	PT_CHECK(apps::stepTitleFlow(saved, press(Action::Confirm)) == MainMenuChoice::None && saved.inMenu);
	PT_CHECK(apps::stepTitleFlow(saved, press(Action::Down)) == MainMenuChoice::None && saved.menu.cursor == 1);
	PT_CHECK(apps::stepTitleFlow(saved, press(Action::Cancel)) == MainMenuChoice::None && !saved.inMenu);
	PT_CHECK(saved.titleFrame == 0);
	PT_CHECK(apps::stepTitleFlow(saved, press(Action::Confirm)) == MainMenuChoice::None && saved.menu.cursor == 0);
	PT_CHECK(apps::stepTitleFlow(saved, press(Action::Confirm)) == MainMenuChoice::Continue);
	PT_CHECK(saved.frames == 5);
}

// What the flow plays, as tools/harness/audio_title.py saw of the game: the title's music, its fade and the cry with
// A, a sound for each key that does something in the menu, and the music again back at the title.
void heard() {
	using input::Action;
	apps::AudioCue music, leaving, sound;
	music.music = 1173;
	leaving.fadeOut = 120;
	leaving.cries = {487};
	sound.sounds = {1500};
	apps::TitleFlow flow;
	flow.menu.save = apps::ContinueInfo{};
	const auto after = [&](input::Actions keys) {
		(void)apps::stepTitleFlow(flow, keys);
		return flow.cue;
	};
	PT_CHECK(after({}) == music && after({}) == music);
	PT_CHECK(after(press(Action::Confirm)) == leaving);
	PT_CHECK(after({}) == apps::AudioCue{} && after(press(Action::Up)) == apps::AudioCue{});
	PT_CHECK(after(press(Action::Down)) == sound && after(press(Action::Down)) == apps::AudioCue{});
	PT_CHECK(after(press(Action::Cancel)) == sound && after({}) == music);
	PT_CHECK(after(press(Action::Confirm)) == leaving && after(press(Action::Confirm)) == sound);
}

// The save's notice: the game's lines for an older save, ours for a damaged one, none for a whole one; it stands
// between the title and the first menu until A or B, and not again.
void notice() {
	using apps::MainMenuChoice;
	using formats::SaveFallback;
	using input::Action;
	using Kind = formats::Token::Kind;
	constexpr std::uint16_t kLineBreak = 0xE000, kNewBox = 0x25BC;
	apps::MainMenuArt art;
	art.olderSave.tokens = {{Kind::Character, 0x12B, {}}, {Kind::Layout, kLineBreak, {}}, {Kind::Character, 0x12C, {}}, {Kind::Character, 0x12D, {}},
							{Kind::Layout, kNewBox, {}}};
	PT_CHECK(apps::saveNoticeLines(art, SaveFallback::None).empty());
	const apps::NoticeLines older = apps::saveNoticeLines(art, SaveFallback::Older);
	PT_CHECK(older.size() == 2 && older[0].size() == 1 && older[1].size() == 2 && older[1][1] == 0x12D);
	const apps::NoticeLines damaged = apps::saveNoticeLines(art, SaveFallback::Damaged);
	PT_CHECK(damaged.size() == 2 && !damaged[0].empty() && !damaged[1].empty());
	for (const Action key : {Action::Confirm, Action::Cancel}) {
		apps::TitleFlow flow;
		flow.menu.save = apps::ContinueInfo{};
		flow.notice = older;
		PT_CHECK(apps::stepTitleFlow(flow, press(Action::Confirm)) == MainMenuChoice::None && flow.inMenu);
		PT_CHECK(apps::stepTitleFlow(flow, press(Action::Down)) == MainMenuChoice::None && !flow.notice.empty());
		PT_CHECK(flow.menu.cursor == 0 && flow.menu.frame == 0);
		PT_CHECK(apps::stepTitleFlow(flow, press(key)) == MainMenuChoice::None && flow.inMenu && flow.notice.empty());
		PT_CHECK(apps::stepTitleFlow(flow, press(Action::Confirm)) == MainMenuChoice::Continue);
	}
}

void pulse() {
	PT_CHECK(apps::cursorRed(0) == 1 && apps::cursorRed(1) == 1 && apps::cursorRed(2) == 3);
	PT_CHECK(apps::cursorRed(29) == 29 && apps::cursorRed(30) == 31 && apps::cursorRed(32) == 29);
	PT_CHECK(apps::cursorRed(59) == 3 && apps::cursorRed(60) == 1 && apps::cursorRed(99) == 23);
}

}  // namespace

int main() {
	blink();
	layers();
	menuKeys();
	flow();
	heard();
	notice();
	pulse();
	return test::finish("title_screen_test");
}
