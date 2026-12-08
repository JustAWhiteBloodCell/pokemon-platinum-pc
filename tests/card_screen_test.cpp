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

// With PT_ROM: the art reads, and the front, the back and a turn's frame differ.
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
}

}  // namespace

int main() {
	scales();
	turn();
	colon();
	playersRom();
	return test::finish("card_screen_test");
}
