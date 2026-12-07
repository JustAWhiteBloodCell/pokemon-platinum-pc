// Rowan's talk (docs/design/intro.md): its steps in the game's order with the ROM's lines, the branches of its menus,
// and the names it hands back. With PT_INTRO_PICTURES, pictures of its screens to compare with the game's.

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <vector>

#include "apps/intro_screen.h"
#include "rom_fixture.h"

using namespace pt;
using input::Action;

namespace {

void press(apps::IntroTalk &t, const apps::IntroArt &art, std::initializer_list<Action> actions) {
	for (const Action a : actions) {
		input::Actions pressed;
		pressed.set(static_cast<std::size_t>(a));
		apps::stepTalk(t, pressed, art);
	}
}

// Confirm until the talk waits at a step of `kind` (or ends); the lines said on the way.
std::vector<std::uint16_t> until(apps::IntroTalk &t, const apps::IntroArt &art, apps::TalkOp::Kind kind) {
	std::vector<std::uint16_t> said;
	for (int i = 0; i < 200 && !t.done && apps::talkOps()[t.at].kind != kind; ++i) {
		if (t.line && (said.empty() || said.back() != *t.line)) {
			said.push_back(*t.line);
		}
		press(t, art, {Action::Confirm});
	}
	return said;
}

void write(const char *folder, const char *name, const render::Picture &p) {
	if (std::FILE *f = std::fopen((std::string(folder) + "/" + name + ".ppm").c_str(), "wb")) {
		std::fprintf(f, "P6 %u %u 255\n", p.extent.width, p.extent.height);
		for (std::size_t i = 0; i < p.rgba.size(); i += 4) {
			std::fwrite(&p.rgba[i], 1, 3, f);
		}
		std::fclose(f);
	}
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("intro_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto art = apps::readIntroArt(tree);
	PT_CHECK(art.has_value());
	if (!art) {
		std::fprintf(stderr, "%s\n", art.error().message.c_str());
		return;
	}
	const char *folder = std::getenv("PT_INTRO_PICTURES");
	using K = apps::TalkOp::Kind;
	apps::IntroTalk t = apps::startTalk();
	PT_CHECK(t.figure == apps::Figure::None && !t.lit && t.line == 0);  // the first line on black
	if (folder) {
		write(folder, "engine_hello", apps::talkPicture(*art, t));
	}
	PT_CHECK((until(t, *art, K::InfoMenu) == std::vector<std::uint16_t>{0, 1}) && t.menuOpen);
	if (folder) {
		write(folder, "engine_info_menu", apps::talkPicture(*art, t));
	}
	// Adventure info: its line, then the menu again; no info goes on.
	press(t, *art, {Action::Down, Action::Confirm});
	PT_CHECK(t.line == 9 && !t.menuOpen);
	for (int i = 0; i < 20 && !t.menuOpen; ++i) {
		press(t, *art, {Action::Confirm});
	}
	PT_CHECK(t.menuOpen && apps::talkOps()[t.at].kind == K::InfoMenu && t.line == 1);
	press(t, *art, {Action::Up, Action::Up, Action::Confirm});  // wraps to the last row: no info
	PT_CHECK((until(t, *art, K::Ball) == std::vector<std::uint16_t>{16, 17}));
	press(t, *art, {Action::Confirm});  // the ball's touch
	PT_CHECK((until(t, *art, K::Gender) == std::vector<std::uint16_t>{19, 20, 21}) && t.figure == apps::Figure::Both);
	if (folder) {
		write(folder, "engine_both", apps::talkPicture(*art, t));
	}
	press(t, *art, {Action::Right, Action::Confirm});
	PT_CHECK(t.girl && t.figure == apps::Figure::Girl && t.line == 23);  // the girl's question
	PT_CHECK((until(t, *art, K::YesNo) == std::vector<std::uint16_t>{23}));
	press(t, *art, {Action::Down, Action::Confirm});  // NO: both stand again, the question again
	PT_CHECK(t.figure == apps::Figure::Both && t.line == 21);
	(void)until(t, *art, K::Gender);
	press(t, *art, {Action::Left, Action::Confirm});
	PT_CHECK(!t.girl && t.line == 22);
	(void)until(t, *art, K::YesNo);
	press(t, *art, {Action::Confirm});
	PT_CHECK(t.line == 24);
	(void)until(t, *art, K::NamePlayer);
	PT_CHECK(t.naming == false);
	apps::typeNaming(t.namingScreen, 0x12B);
	press(t, *art, {Action::Menu, Action::Confirm});
	PT_CHECK(!t.naming && (t.player == std::vector<std::uint16_t>{0x12B}) && t.line == 25);
	(void)until(t, *art, K::YesNo);
	press(t, *art, {Action::Cancel});  // B as NO: the name is cleared, back to the choice
	PT_CHECK(t.player.empty() && t.figure == apps::Figure::Both);
	(void)until(t, *art, K::Gender);
	press(t, *art, {Action::Confirm});
	(void)until(t, *art, K::NamePlayer);
	apps::typeNaming(t.namingScreen, 0x12C);
	press(t, *art, {Action::Menu, Action::Confirm});
	(void)until(t, *art, K::YesNo);
	press(t, *art, {Action::Confirm});
	PT_CHECK(t.figure == apps::Figure::Rowan && t.line == 27);
	PT_CHECK((until(t, *art, K::RivalMenu) == std::vector<std::uint16_t>{27, 28}) && t.figure == apps::Figure::Rival);
	if (folder) {
		write(folder, "engine_rival_menu", apps::talkPicture(*art, t));
	}
	press(t, *art, {Action::Down, Action::Confirm});  // the first given name
	PT_CHECK(!t.rival.empty() && t.line == 29 && !t.naming);
	(void)until(t, *art, K::YesNo);
	if (folder) {
		write(folder, "engine_rival_yes", apps::talkPicture(*art, t));
	}
	press(t, *art, {Action::Down, Action::Confirm});  // NO: asked his name again
	PT_CHECK(t.line == 28);
	(void)until(t, *art, K::RivalMenu);
	press(t, *art, {Action::Confirm});  // New name: the naming screen
	PT_CHECK(t.naming == true);
	apps::typeNaming(t.namingScreen, 0x12D);
	press(t, *art, {Action::Menu, Action::Confirm});
	PT_CHECK((t.rival == std::vector<std::uint16_t>{0x12D}) && t.line == 29);
	(void)until(t, *art, K::YesNo);
	press(t, *art, {Action::Confirm});
	PT_CHECK(t.line == 30 && t.figure == apps::Figure::Rowan);
	(void)until(t, *art, K::Done);
	PT_CHECK(t.done && t.figure == apps::Figure::Boy && (t.player == std::vector<std::uint16_t>{0x12C}));
}

}  // namespace

int main() {
	playersRom();
	return test::finish("intro_test");
}
