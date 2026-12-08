// Rowan's talk (docs/design/intro.md): its steps in the game's order with the ROM's lines, the branches of its menus,
// and the names it hands back. With PT_INTRO_PICTURES, pictures of its screens to compare with the game's.

#include <array>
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

// Frames with nothing pressed until the talk waits for a press.
void settle(apps::IntroTalk &t, const apps::IntroArt &art) {
	for (int i = 0; i < 2000 && apps::talkBusy(t, art); ++i) {
		apps::stepTalk(t, {}, art);
	}
}

void press(apps::IntroTalk &t, const apps::IntroArt &art, std::initializer_list<Action> actions) {
	for (const Action a : actions) {
		settle(t, art);
		input::Actions pressed;
		pressed.set(static_cast<std::size_t>(a));
		apps::stepTalk(t, pressed, art);
	}
}

// Confirm until the talk waits at a step of `kind` (or ends); the lines said on the way.
std::vector<std::uint16_t> until(apps::IntroTalk &t, const apps::IntroArt &art, apps::TalkOp::Kind kind) {
	std::vector<std::uint16_t> said;
	for (int i = 0; i < 200 && !t.done && apps::talkOps()[t.at].kind != kind; ++i) {
		settle(t, art);
		if (t.line && (said.empty() || said.back() != *t.line)) {
			said.push_back(*t.line);
		}
		press(t, art, {Action::Confirm});
	}
	settle(t, art);
	return said;
}

// tools/harness/intro_timing.py: line 0's letters, a held Confirm, and the fade before line 1.
void timing(const apps::IntroArt &art) {
	apps::IntroTalk t = apps::startTalk();
	PT_CHECK(t.letters == 1 && apps::talkBusy(t, art));
	for (int i = 0; i < 3; ++i) {
		apps::stepTalk(t, {}, art);
	}
	PT_CHECK(t.letters == 1);
	apps::stepTalk(t, {}, art);
	PT_CHECK(t.letters == 2);
	input::Actions confirm;
	confirm.set(static_cast<std::size_t>(Action::Confirm));
	apps::stepTalk(t, confirm, art, confirm);  // a press alone neither turns the page nor speeds it
	PT_CHECK(t.letters == 2 && t.page == 0);
	apps::stepTalk(t, {}, art, confirm);
	apps::stepTalk(t, {}, art, confirm);
	PT_CHECK(t.letters == 4);
	// To the last page of line 0, then the fade.
	while (t.line == 0u && !t.fading) {
		press(t, art, {Action::Confirm});
	}
	PT_CHECK(t.fading && t.line == 1u && apps::talkBrightness(t) == 0);
	int frames = 0;
	for (; apps::talkBrightness(t) < 16; ++frames) {
		apps::stepTalk(t, {}, art);
	}
	PT_CHECK(frames == apps::kFadeDelay + 16 * apps::kFadeStep);
	for (; t.letters == 0; ++frames) {
		apps::stepTalk(t, {}, art);
	}
	PT_CHECK(frames == 141);
}

// Steps until the line's first letter shows; the frames taken.
int toFirstLetter(apps::IntroTalk &t, const apps::IntroArt &art) {
	int frames = 0;
	for (; frames < 1000 && !(t.line && !t.change && t.letters > 0); ++frames) {
		apps::stepTalk(t, {}, art);
	}
	return frames;
}

// intro.md, Figure changes: from a line's last press and from a menu's, the fades and the next line's first letter.
void changes(const apps::IntroArt &art) {
	using K = apps::TalkOp::Kind;
	input::Actions confirm;
	confirm.set(static_cast<std::size_t>(Action::Confirm));
	apps::IntroTalk t = apps::startTalk();
	// To line 27, Rowan standing.
	(void)until(t, art, K::InfoMenu);
	press(t, art, {Action::Up, Action::Confirm});
	(void)until(t, art, K::Gender);
	press(t, art, {Action::Confirm});
	(void)until(t, art, K::YesNo);
	press(t, art, {Action::Confirm});
	(void)until(t, art, K::NamePlayer);
	apps::typeNaming(t.namingScreen, 0x12B);
	press(t, art, {Action::Menu, Action::Confirm});
	(void)until(t, art, K::YesNo);
	press(t, art, {Action::Confirm});
	settle(t, art);
	PT_CHECK(t.line == 27u);
	while (apps::talkOps()[t.at].kind == K::Say && t.line == 27u) {
		settle(t, art);
		apps::stepTalk(t, confirm, art);
	}
	// The rival's change from a line's press: line 27 stays in the box, the line 28's first letter on P + 86.
	PT_CHECK(t.change && t.line == 27u && t.figure == apps::Figure::Rival);
	PT_CHECK(apps::changeLevel(9 - apps::kAfterLine, apps::kChangeOut) == 0 &&
			 apps::changeLevel(10 - apps::kAfterLine, apps::kChangeOut) == 1 &&
			 apps::changeLevel(40 - apps::kAfterLine, apps::kChangeOut) == 16);
	PT_CHECK(toFirstLetter(t, art) == 86 && t.line == 28u);
	// From the rival's YES (a menu's press): Rowan, then line 30's first letter on P + 145.
	(void)until(t, art, K::RivalMenu);
	press(t, art, {Action::Down, Action::Confirm});
	(void)until(t, art, K::YesNo);
	press(t, art, {Action::Confirm});
	PT_CHECK(t.change && !t.line && t.figure == apps::Figure::Rowan);
	PT_CHECK(toFirstLetter(t, art) == 145 && t.line == 30u);
	// Line 30's last press, then the closing (intro.md, The closing): it begins on B + 202 and ends the frame after
	// the screen is black.
	while (t.line == 30u && !t.change) {
		settle(t, art);
		apps::stepTalk(t, confirm, art);
	}
	int frames = 0;
	while (frames < 1000 && !t.closing) {
		apps::stepTalk(t, {}, art);
		++frames;
	}
	PT_CHECK(frames == apps::kAfterLine + 202 && t.closing == 0 && apps::talkBrightness(t) == 16);
	std::vector<std::uint8_t> levels;
	while (!t.done && levels.size() < 200) {
		apps::stepTalk(t, {}, art);
		levels.push_back(t.done ? 0 : apps::talkBrightness(t));
	}
	PT_CHECK(t.done && levels.size() == apps::kCloseEnd && levels[apps::kCloseDark - 2] == 16 &&
			 levels[apps::kCloseDark - 1] == 14 && levels[apps::kCloseDark + 8] == 3 && levels[apps::kCloseDark + 9] == 0);
}

void write(const char *folder, const char *name, const render::Picture &p);

// intro.md, The ball: from the ball's press to line 19's first letter, the Pokémon's path, and its leaving after line
// 19. With a folder, pictures of the ball's frames to compare with the game's.
void ball(const apps::IntroArt &art, const char *folder) {
	using K = apps::TalkOp::Kind;
	input::Actions confirm;
	confirm.set(static_cast<std::size_t>(Action::Confirm));
	apps::IntroTalk t = apps::startTalk();
	(void)until(t, art, K::InfoMenu);
	press(t, art, {Action::Down, Action::Down, Action::Confirm});
	(void)until(t, art, K::Ball);
	apps::stepTalk(t, confirm, art);
	PT_CHECK(t.ball == 0);
	int frames = 0;
	constexpr std::array<std::uint16_t, 6> kShots{56, 66, 86, 98, 126, 150};
	while (frames < 1000 && !(t.line == 19u && t.letters > 0)) {
		for (const std::uint16_t shot : kShots) {
			if (folder && t.ball == shot) {
				write(folder, ("engine_ball_" + std::to_string(shot)).c_str(), apps::talkPicture(art, t));
			}
		}
		apps::stepTalk(t, {}, art);
		++frames;
	}
	PT_CHECK(frames == apps::kBallSettled + 3 && t.ball == apps::kBallSettled);
	const apps::BallPose rising = apps::ballPose(54), landed = apps::ballPose(86), top = apps::ballPose(96),
						 end = apps::ballPose(127);
	PT_CHECK(!apps::ballPose(51).shown && rising.shown && rising.y == 102 && rising.x == 103 && rising.white == 9);
	PT_CHECK(landed.x == 88 && landed.y == 88 && top.x == 98 && top.y == 28 && end.x == 70 && end.y == 88 && end.tint == 1);
	while (t.line == 19u && !t.leaving) {
		settle(t, art);
		apps::stepTalk(t, confirm, art);
	}
	PT_CHECK(t.leaving == 0 && t.ball);
	frames = 0;
	while (frames < 1000 && !(t.line == 20u && t.letters > 0)) {
		apps::stepTalk(t, {}, art);
		++frames;
	}
	PT_CHECK(frames == apps::kAfterLine + apps::kLeaveLine && !t.ball);
}

// The talk's sound (intro.md, Sound): each page's press, the music after line 0, a menu's moves and choice, the ball's
// sound and its Pokémon's cry, and the cue pt_play hears of them (talkCue).
void sound(const apps::IntroArt &art) {
	using K = apps::TalkOp::Kind;
	using Sounds = std::vector<std::uint16_t>;
	input::Actions confirm, down;
	confirm.set(static_cast<std::size_t>(Action::Confirm));
	down.set(static_cast<std::size_t>(Action::Down));
	apps::IntroTalk t = apps::startTalk();
	int presses = 0;
	while (t.line != 1u && !t.musicIn && presses < 20) {
		settle(t, art);
		apps::stepTalk(t, confirm, art);
		PT_CHECK(t.sounds == Sounds{apps::kSelectSound} && !t.musicStarts);
		++presses;
	}
	PT_CHECK(presses == static_cast<int>(apps::pagesOf(art.talk[0])) && t.musicIn);
	for (int f = 1; f < apps::kMusicAfter; ++f) {
		apps::stepTalk(t, {}, art);
		PT_CHECK(!t.musicStarts && t.sounds.empty());
	}
	apps::stepTalk(t, {}, art);
	PT_CHECK(t.musicStarts && !t.musicIn && apps::talkCue(t).music == apps::kTalkMusic);
	(void)until(t, art, K::InfoMenu);
	apps::stepTalk(t, down, art);
	PT_CHECK(t.sounds == Sounds{apps::kSelectSound} && t.cursor == 1);
	apps::stepTalk(t, down, art);
	apps::stepTalk(t, confirm, art);
	PT_CHECK(t.sounds == Sounds{apps::kSelectSound} && !t.menuOpen);
	(void)until(t, art, K::Ball);
	apps::stepTalk(t, confirm, art);
	PT_CHECK(t.ball == 0 && t.sounds.empty());
	Sounds heard;
	std::optional<std::uint16_t> cryAt;
	for (std::uint16_t f = 1; f <= apps::kBallSettled; ++f) {
		apps::stepTalk(t, {}, art);
		PT_CHECK(t.sounds.empty() || (f == apps::kBallSoundFrame && t.sounds == Sounds{apps::kBallSound}));
		heard.insert(heard.end(), t.sounds.begin(), t.sounds.end());
		if (t.cry) {
			PT_CHECK(*t.cry == apps::kBallSpecies && !cryAt);
			PT_CHECK(apps::talkCue(t).cries == std::vector<std::uint16_t>{apps::kBallSpecies});
			cryAt = f;
		}
	}
	PT_CHECK(heard == Sounds{apps::kBallSound} && cryAt == apps::kBallCryFrame);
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
	timing(*art);
	changes(*art);
	ball(*art, folder);
	sound(*art);
	apps::IntroTalk t = apps::startTalk();
	PT_CHECK(t.figure == apps::Figure::None && !t.lit && t.line == 0);  // the first line on black
	settle(t, *art);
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
	settle(t, *art);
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
	settle(t, *art);
	PT_CHECK(t.player.empty() && t.figure == apps::Figure::Both);
	(void)until(t, *art, K::Gender);
	press(t, *art, {Action::Confirm});
	(void)until(t, *art, K::NamePlayer);
	apps::typeNaming(t.namingScreen, 0x12C);
	press(t, *art, {Action::Menu, Action::Confirm});
	(void)until(t, *art, K::YesNo);
	press(t, *art, {Action::Confirm});
	settle(t, *art);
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
	settle(t, *art);
	PT_CHECK(t.line == 30 && t.figure == apps::Figure::Rowan);
	input::Actions confirm;
	confirm.set(static_cast<std::size_t>(Action::Confirm));
	// Line 30's last press fades the music kFadeAfter frames on.
	int sinceSound = -1, fades = 0;
	while (!t.done && !t.closing) {
		apps::stepTalk(t, apps::talkBusy(t, *art) ? input::Actions{} : confirm, *art);
		sinceSound = t.sounds == std::vector<std::uint16_t>{apps::kSelectSound} ? 0 : sinceSound + 1;
		if (t.musicFades) {
			PT_CHECK(sinceSound == apps::kFadeAfter && fades++ == 0);
		}
	}
	PT_CHECK(fades == 1);
	for (std::uint16_t k = 0; k < apps::kShrinkSteps.size(); ++k) {
		while (*t.closing < apps::kShrinkSteps[k]) {
			apps::stepTalk(t, {}, *art);
		}
		if (folder) {
			write(folder, ("engine_shrink_" + std::to_string(k + 1)).c_str(), apps::talkPicture(*art, t));
		}
	}
	(void)until(t, *art, K::Done);
	PT_CHECK(t.done && t.figure == apps::Figure::Boy && (t.player == std::vector<std::uint16_t>{0x12C}));
}

}  // namespace

int main() {
	playersRom();
	return test::finish("intro_test");
}
