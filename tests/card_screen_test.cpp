// The trainer card's screen (docs/design/trainer-card.md): its ticks, the turn, the colon and closing; with PT_ROM,
// its art and pictures. tools/harness/card_picture.py compares the pictures with the game's.

#include <cstdio>
#include <cstdlib>

#include "apps/card_screen.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

input::Actions press(input::Action a) {
	input::Actions out;
	out.set(static_cast<std::size_t>(a));
	return out;
}

void scales() {
	const std::array<std::int32_t, 23> expected{0x1000, 0x1080, 0x1060, 0x1020, 0xFA0, 0xEA0, 0xCA0, 0x8A0, 0xA0,
												 0x24,   0x24,   0x24,   0x24,   0x24,  0x24,  0x24,  0x824, 0xC24,
												 0xE24,  0xF24,  0xFA4,  0xFE4,  0x1000};
	for (std::uint8_t t = 0; t < expected.size(); ++t) {
		PT_CHECK(apps::cardFlipScale(t) == expected[t]);
	}
}

void turn() {
	apps::CardScreen s = apps::openCardScreen({});
	apps::stepCardScreen(s, press(input::Action::Confirm));  // a tick: the turn starts
	PT_CHECK(s.flip == 1 && !s.back);
	int frames = 1;
	while (s.flip != 0 && frames < 100) {
		apps::stepCardScreen(s, press(input::Action::Cancel));  // not read while the card turns
		++frames;
		if (s.flip == apps::kCardTurnTick) {
			PT_CHECK(s.back);
		}
	}
	PT_CHECK(frames == 2 * apps::kCardFlipTicks + 1 && s.back && !s.closed);
	apps::stepCardScreen(s, press(input::Action::Cancel));  // not a tick: the press waits
	PT_CHECK(!s.closed);
	apps::stepCardScreen(s, {});
	PT_CHECK(s.closed);
}

void colon() {
	apps::CardScreen s = apps::openCardScreen({});
	PT_CHECK(s.colon && s.clock == apps::kCardClockStart);
	int frame = 0;
	while (s.colon && frame < 100) {
		apps::stepCardScreen(s, {});
		++frame;
	}
	PT_CHECK(frame == 21);  // 11 ticks
	while (!s.colon && frame < 200) {
		apps::stepCardScreen(s, {});
		++frame;
	}
	PT_CHECK(frame == 51);  // 15 ticks off
}

// Down shows the case; Confirm there starts the lid at the next tick, a step every second frame from 7 frames after
// it; Up goes back to the card. Keys wait while the lid moves.
void lid() {
	using input::Action;
	apps::CardScreen s = apps::openCardScreen({});
	PT_CHECK(s.frames == apps::kCardShineStart);
	apps::stepCardScreen(s, press(Action::Down));  // a tick
	PT_CHECK(s.showCase && s.flip == 0);
	apps::stepCardScreen(s, press(Action::Confirm));  // not a tick: waits
	PT_CHECK(s.lidMoving == 0 && s.flip == 0);
	apps::stepCardScreen(s, {});
	PT_CHECK(s.lidMoving == 1 && s.lid == 0 && s.flip == 0);
	std::vector<int> stepsAt;
	for (int f = 1; f <= 40 && s.lidMoving != 0; ++f) {
		const std::uint8_t before = s.lid;
		apps::stepCardScreen(s, press(f % 2 == 0 ? Action::Up : Action::Cancel));  // not read while it moves
		if (s.lid != before) {
			stepsAt.push_back(f);
		}
	}
	PT_CHECK(stepsAt.size() == apps::kCardLidSteps && stepsAt.front() == 7 && stepsAt.back() == 33);
	PT_CHECK(s.lid == apps::kCardLidSteps && s.showCase && !s.closed);
	apps::stepCardScreen(s, press(Action::Confirm));
	apps::stepCardScreen(s, {});
	PT_CHECK(s.lidMoving == -1);
	for (int f = 0; f < 40 && s.lidMoving != 0; ++f) {
		apps::stepCardScreen(s, {});
	}
	PT_CHECK(s.lid == 0);
	apps::stepCardScreen(s, press(Action::Up));
	PT_CHECK(!s.showCase);
	PT_CHECK(apps::cardLidScale(0) == 0x1000 && apps::cardLidScale(5) == 0xD80 && apps::cardLidScale(10) == 0x880 &&
			 apps::cardLidScale(14) == 0x80);
	PT_CHECK(apps::badgeLevel(99) == 0 && apps::badgeLevel(100) == 1 && apps::badgeLevel(169) == 2 &&
			 apps::badgeLevel(189) == 3 && apps::badgeLevel(199) == 4);
}

// With PT_ROM: the art reads, and the front, the back and a turn's frame differ.
// The mouse: a click on the card turns it, one at its foot shows the case; on the case the lid's button is pressed
// where the harness tapped it, and the band at the top shows the card. A pointer that does not click presses nothing.
void pointing() {
	using input::Action;
	const auto click = [](int x, int y, bool clicked = true) {
		return input::Pointer{std::array<float, 2>{(static_cast<float>(x) + 0.5f) / 256.0f,
												   (static_cast<float>(y) + 0.5f) / 192.0f},
							  true, clicked, clicked};
	};
	apps::CardScreen s;
	PT_CHECK(apps::pointedCard(s, {}, click(128, 96)) == press(Action::Confirm));
	PT_CHECK(apps::pointedCard(s, {}, click(128, 96, false)) == input::Actions{});
	PT_CHECK(apps::pointedCard(s, {}, click(128, 180)) == press(Action::Down));
	s.showCase = true;
	PT_CHECK(apps::pointedCard(s, {}, click(135, 165)) == press(Action::Confirm));
	PT_CHECK(apps::pointedCard(s, {}, click(20, 100)) == input::Actions{});
	PT_CHECK(apps::pointedCard(s, {}, click(20, 10)) == press(Action::Up));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("card_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto art = apps::readCardArt(tree);
	PT_CHECK(art.has_value());
	if (!art) {
		return;
	}
	sim::card::Card card;
	card.name = {0x12B, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
	card.started = {26, 1, 1};
	apps::CardScreen s = apps::openCardScreen(card);
	const render::Picture front = apps::cardPicture(*art, s);
	PT_CHECK(front.extent.width == 256 && front.extent.height == 192 && front.rgba.size() == 256 * 192 * 4);
	s.back = true;
	const render::Picture back = apps::cardPicture(*art, s);
	s.flip = 7;
	const render::Picture turning = apps::cardPicture(*art, s);
	PT_CHECK(front.rgba != back.rgba && back.rgba != turning.rgba);
	s = apps::openCardScreen(card);
	s.colon = false;
	PT_CHECK(apps::cardPicture(*art, s).rgba != front.rgba);
	// The case: the lid shut, open with no badge, open with one; a shine's frames differ.
	s = apps::openCardScreen(card);
	const render::Picture shut = apps::badgeCasePicture(*art, s);
	PT_CHECK(shut.extent.width == 256 && shut.extent.height == 192 && shut.rgba.size() == 256 * 192 * 4);
	s.lid = apps::kCardLidSteps;
	const render::Picture empty = apps::badgeCasePicture(*art, s);
	s.card.badges[0] = 1 + 2 * 195;
	const render::Picture one = apps::badgeCasePicture(*art, s);
	s.frames += 4;
	PT_CHECK(shut.rgba != empty.rgba && empty.rgba != one.rgba && apps::badgeCasePicture(*art, s).rgba != one.rgba);
}

}  // namespace

int main() {
	pointing();
	scales();
	turn();
	colon();
	lid();
	playersRom();
	return test::finish("card_screen_test");
}
