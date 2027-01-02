// The pictures of the move animations (docs/design/move-pictures.md) on scripts and an effect made here: a slide, a shake,
// a tint, the background, particles and the waits between them. With PT_ROM, every move's script is read and those drawn
// whole are played to their end; into PT_MOVE_PICTURES, the frames of the moves of PT_MOVES as PPMs.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "apps/move_pictures.h"
#include "formats/move_animation.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using apps::MovePictures;
using formats::move_animation::Step;
namespace particles = formats::particles;

namespace {

constexpr int kTick = 2;  // frames
constexpr std::size_t kMoves = 468;
// Frames from the script's start to its end in the game: each command's word timed by tools/harness/move_pictures.py.
constexpr std::array<std::pair<std::size_t, int>, 5> kInGame{{{33, 52}, {43, 76}, {52, 52}, {84, 118}, {123, 100}}};
constexpr int kLongest = 1200;	// frames: no script of a move drawn whole takes more

// A layer that is solid black all over, so that what is drawn on it adds up.
formats::Image solidBlack() {
	formats::Image out{256, 192, std::vector<std::uint8_t>(256 * 192 * 4)};
	for (std::size_t k = 3; k < out.rgba.size(); k += 4) {
		out.rgba[k] = 255;
	}
	return out;
}

void frames(MovePictures &p, int count) {
	for (int k = 0; k < count; ++k) {
		p.frame();
	}
}

// 24 dots in three passes, and the other way for a Pokémon of the foe's side, whoever attacks.
void pushes() {
	constexpr std::int32_t kOfAttacker = 258, kOfTarget = 264;
	const auto pushed = [](std::int32_t who, std::uint8_t attacker, std::uint8_t battler) {
		const std::vector<Step> script{{45, {52, 3, 3, 24, who}}, {1, {}}, {4, {}}};
		PT_CHECK(MovePictures::whole(script));
		MovePictures p(script, {}, {.attacker = attacker, .target = static_cast<std::uint8_t>(1 - attacker)});
		frames(p, 8 * kTick);
		return p.moved(battler)[0];
	};
	PT_CHECK(pushed(kOfAttacker, 0, 0) == 24 && pushed(kOfAttacker, 1, 1) == -24);
	PT_CHECK(pushed(kOfTarget, 0, 1) == -24 && pushed(kOfTarget, 1, 0) == 24);
	PT_CHECK(pushed(kOfAttacker, 0, 1) == 0);
}

// A Pokémon driven off: 144 dots away from the middle, a pass's way cut short; then back in its place.
void drivenOff() {
	const std::vector<Step> script{{45, {61, 2, 8, 20}}, {1, {}}, {45, {62, 1, 8}}, {1, {}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script) && !MovePictures::whole(std::vector<Step>{{45, {61, 2, 8, 0}}, {4, {}}}));
	for (const std::uint8_t target : {std::uint8_t{1}, std::uint8_t{0}}) {
		MovePictures p(script, {}, {.attacker = static_cast<std::uint8_t>(1 - target), .target = target});
		std::vector<std::int32_t> seen;
		while (!p.ended()) {
			p.frame();
			if (const std::int32_t x = std::abs(p.moved(target)[0]); seen.empty() || seen.back() != x) {
				seen.push_back(x);
			}
			PT_CHECK(p.moved(target)[0] * (target == 1 ? 1 : -1) >= 0 && p.moved(1 - target) == (std::array{0, 0}));
		}
		// Rounded down, so a dot more to the left.
		const std::int32_t more = target == 1 ? 0 : 1;
		PT_CHECK(seen.size() == 22 && seen[1] == 7 + more && seen[5] == 35 + more && seen[6] == 43 + more && seen[20] == 143 + more && seen.back() == 0);
	}
}

void slides() {
	// As Tackle: 4 passes by (14, -8), a wait, and back.
	const std::vector<Step> script{{45, {57, 4, 4, 14, -8, 258}}, {1, {}}, {45, {57, 4, 4, -14, 8, 258}}, {1, {}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script));
	MovePictures p(script, {}, {});
	frames(p, 2 * kTick);
	PT_CHECK(p.moved(0) == (std::array{0, 0}));	 // its first pass moves nothing
	frames(p, 2 * kTick);
	PT_CHECK(p.moved(0) == (std::array{7, -4}) && p.moved(1) == (std::array{0, 0}));
	frames(p, 2 * kTick);
	PT_CHECK(p.moved(0) == (std::array{14, -8}) && !p.ended());
	frames(p, 7 * kTick);
	PT_CHECK(p.moved(0) == (std::array{0, 0}) && p.ended());

	MovePictures foe(script, {}, {.attacker = 1, .target = 0});
	frames(foe, 6 * kTick);
	PT_CHECK(foe.moved(1) == (std::array{-14, 8}));
}

// 40 hides a battler and shows it again; one that strikes from where it went is not seen until then.
void hides() {
	const std::vector<Step> script{{45, {40, 2, 2, 1}}, {0, {1}}, {45, {40, 2, 2, 0}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script));
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{45, {40, 2, 2, 2}}, {4, {}}}));
	MovePictures p(script, {}, {});
	PT_CHECK(!p.hidden(0));
	frames(p, 2 * kTick);
	PT_CHECK(!p.hidden(0));	 // seen two passes after the command
	frames(p, kTick);
	PT_CHECK(p.hidden(0) == true && !p.hidden(1));
	while (!p.ended()) {
		p.frame();
	}
	PT_CHECK(p.hidden(0) == true);	// and so past the script's end
	frames(p, 2 * kTick);
	PT_CHECK(p.hidden(0) == false && !p.hidden(1));
	// With 0x800 a WHO names the sides' own battlers, whoever attacks: here the foe's first and second.
	MovePictures named({{45, {40, 2, 0x808, 1}}, {45, {40, 2, 0x810, 1}}, {4, {}}}, {}, {.attacker = 1, .target = 0, .doubles = true});
	frames(named, 3 * kTick);
	PT_CHECK(named.hidden(1) == true && named.hidden(3) == true && !named.hidden(0) && !named.hidden(2));
	const MovePictures back(script, {}, {.attacker = 1, .target = 0, .away = true});
	PT_CHECK(back.hidden(1) == true && !back.hidden(0));
}

// A cry's waits by its length: most species' first is cut off, a short one's is not, the second plays out (the ten species
// measured are in move-pictures.md, Cries).
void cries() {
	constexpr double kShort = 14.6, kLong = 63.2;
	PT_CHECK(apps::cryHold(kShort, 9) == 18 && apps::cryHold(kShort, 10) == 20);
	PT_CHECK(apps::cryHold(kLong, 9) == 28 && apps::cryHold(kLong, 10) == 70 && apps::cryHold(0, 10) == 28);
	PT_CHECK(apps::cryHold(kLong, 7) == 24 && apps::cryHold(31.5, 7) == 24);
	const std::vector<Step> script{{65, {9, 0, 100}}, {66, {0}}, {65, {10, 0, 100}}, {0, {5}}, {66, {0}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script));
	MovePictures p(script, {}, {.cryFrames = kLong});
	int count = 0;
	for (; !p.ended() && count < kLongest; ++count) {
		p.frame();
	}
	PT_CHECK(count > 28 + 70 - kTick && count <= 28 + 70 + kTick);  // the wait of 14 frames is within the cry
}

// The script's end waits for its last sound, but not for ever.
void soundsHold() {
	const auto endOf = [](std::vector<Step> script, double frames) {
		script.push_back({4, {}});
		MovePictures p(std::move(script), {}, {.sounds = [frames](std::uint16_t) { return frames; }});
		int count = 0;
		for (; !p.ended() && count < kLongest; ++count) {
			p.frame();
		}
		return count;
	};
	const int silent = endOf({}, 60);
	PT_CHECK(silent <= kTick);
	PT_CHECK(endOf({{22, {1930, -117}}}, 60) - silent == 60 && endOf({{5, {1930}}}, 0) == silent);
	PT_CHECK(endOf({{26, {1930, 0, 9}}}, 60) - silent == 60 + 10 * kTick);
	PT_CHECK(endOf({{25, {1930, 0, 4, 3}}}, 60) - silent == 60 + 11 * kTick);
	PT_CHECK(endOf({{5, {1930}}}, std::numeric_limits<double>::infinity()) - silent == 90);
}

// The boxes go 2 frames into the lead and are back 8 after the end; a move that keeps them never loses them.
void hpBoxes() {
	const std::vector<Step> script{{0, {1}}, {4, {}}};
	PT_CHECK(MovePictures::leadOf(script) == MovePictures::kShortLead && MovePictures::leadOf(std::vector<Step>{{45, {78, 1, 0}}}) == MovePictures::kLead);
	// Two sets of pictures are two openings, one after the other; one later on is not waited for before the script begins.
	const Step opening{45, {78, 1, 0}}, load{51, {0, 3}}, wait{1, {}}, sound{22, {1930, 0}};
	PT_CHECK(MovePictures::leadOf(std::vector<Step>{opening, load, wait, opening, load, wait, sound}) == 2 * MovePictures::kLead);
	PT_CHECK(MovePictures::leadOf(std::vector<Step>{opening, load, wait, sound, opening}) == MovePictures::kLead);
	// The shadows go and come back with them, for a move of theirs.
	for (const bool none : {false, true}) {
		MovePictures s(script, {}, {.noShadows = none});
		PT_CHECK(!s.hidesShadows());
		s.frame();
		s.frame();
		PT_CHECK(s.hidesShadows() == none && !s.hidesHpBoxes());
		for (int frame = 0; frame < 300; ++frame) {
			s.frame();
		}
		PT_CHECK(s.ended() && !s.hidesShadows());
	}
	MovePictures p(script, {}, {.lead = 10, .keepsHpBoxes = false});
	p.frame();
	PT_CHECK(!p.hidesHpBoxes());
	p.frame();
	PT_CHECK(p.hidesHpBoxes());
	int count = 2;
	for (; !p.ended() && count < kLongest; ++count) {
		p.frame();
	}
	PT_CHECK(count > 10 && p.hidesHpBoxes());
	frames(p, 7);
	PT_CHECK(p.hidesHpBoxes());
	p.frame();
	PT_CHECK(!p.hidesHpBoxes());
	MovePictures kept(script, {}, {});
	frames(kept, 4);
	PT_CHECK(!kept.hidesHpBoxes());
}

void shakesAndTints() {
	const std::vector<Step> shake{{45, {36, 5, 1, 0, 1, 2, 264}}, {1, {}}, {4, {}}};
	MovePictures p(shake, {}, {});
	frames(p, 4 * kTick);  // three passes before it shows
	std::vector<std::int32_t> places;
	for (int k = 0; k < 8; ++k) {
		frames(p, kTick);
		places.push_back(p.moved(1)[0]);
	}
	PT_CHECK(places == (std::vector<std::int32_t>{1, 0, -1, 0, 1, 0, -1, 0}));

	const std::vector<Step> tint{{45, {34, 6, 8, 0, 1, 31, 10, 0}}, {1, {}}, {4, {}}};
	MovePictures t(tint, {}, {});
	frames(t, 4 * kTick);
	PT_CHECK(t.tint(1).strength == 0);
	frames(t, 10 * kTick);
	PT_CHECK(t.tint(1) == (apps::MoveTint{31, 10}) && t.tint(0).strength == 0);
	frames(t, 2 * kTick);
	PT_CHECK(t.tint(1).strength == 10);	 // its peak stays two passes more
	frames(t, 11 * kTick);
	PT_CHECK(t.tint(1).strength == 0 && t.ended());

	const std::vector<Step> dark{{45, {33, 5, 0, 1, 0, 12, 0}}, {1, {}}, {45, {33, 5, 0, 1, 12, 0, 0}}, {1, {}}, {4, {}}};
	MovePictures d(dark, {}, {});
	frames(d, 13 * kTick);
	PT_CHECK(d.backdrop().strength == 12);
	frames(d, 14 * kTick);
	PT_CHECK(d.backdrop().strength == 0 && d.ended());
}

// An effect of one white dot, born on each of three steps and living for four, that goes up.
particles::Effect dot() {
	particles::Emitter e;
	e.burst = particles::kOne;
	e.emits = 3;
	e.life = 4;
	e.ownAxis = {0, particles::kOne, 0};	// its shape's axis is z, which its speed does not go along
	e.axisSpeed = 172;
	e.size = 2 * 172;
	e.widthRatio = particles::kOne;
	e.colour = 0x7FFF;
	e.alpha = 31;
	e.air = 128;
	e.endsItself = true;
	return {{e}, {{{1, 1, {255, 255, 255, 255}}, {}}}};
}

// 42: a battler's width and height go out and back (move-pictures.md, How a Pokémon stretches).
void stretches() {
	// The sizes the game had in move 254's first stretch and in 336's, by pass from the one after the start.
	using Size = std::pair<std::uint32_t, std::uint32_t>;
	const std::vector<Step> script{{45, {42, 8, 258, 100, 80, 100, 160, 100, 1, 5 | 5 << 16}}, {1, {}}, {4, {}}};
	const std::vector<Size> sizes{{245, 245}, {235, 276}, {224, 306}, {214, 337}, {204, 368}, {204, 368}, {214, 378},
								  {224, 347}, {235, 317}, {245, 286}, {255, 255}, {255, 255}, {256, 256}};
	PT_CHECK(MovePictures::whole(script));
	MovePictures p(script, {}, {});
	frames(p, 1);
	PT_CHECK(p.stretched(0) == Size(256, 256));
	for (const Size &size : sizes) {
		frames(p, 2);
		PT_CHECK(p.stretched(0) == size && p.stretched(1) == Size(256, 256));
	}
	PT_CHECK(p.ended());

	MovePictures held({{45, {42, 8, 264, 100, 80, 100, 150, 100, 1 | 20 << 16, 6 | 6 << 16}}, {1, {}}, {4, {}}}, {}, {});
	frames(held, 13);
	PT_CHECK(held.stretched(1) == Size(203, 353));
	frames(held, 2 * 21);
	PT_CHECK(held.stretched(1).second == 353);
	frames(held, 2);
	PT_CHECK(held.stretched(1) == Size(212, 362));
	frames(held, 2 * 7);
	PT_CHECK(held.stretched(1) == Size(256, 256) && held.ended());

	// Numbers that would divide by nothing, or that no move has, leave the move to its sounds.
	for (const auto &[word, value] : {std::pair<std::size_t, std::int32_t>{9, 5}, {9, 5 << 16}, {8, 2}, {8, -65535}, {4, -1}, {6, 5000}, {3, 0}}) {
		auto bad = script;
		bad[0].operands[word] = value;
		PT_CHECK(!MovePictures::whole(bad));
	}
}

// 34 without its last word has no hold.
void shortTint() {
	MovePictures s({{45, {34, 5, 8, 0, 2, 31, 10}}, {1, {}}, {4, {}}}, {}, {});
	MovePictures l({{45, {34, 6, 8, 0, 2, 31, 10, 0}}, {1, {}}, {4, {}}}, {}, {});
	for (int k = 0; k < 200; ++k) {
		frames(s, 1);
		frames(l, 1);
		PT_CHECK(s.tint(1) == l.tint(1) && s.ended() == l.ended());
	}
	PT_CHECK(s.ended());
}

void emitters() {
	const MovePictures::Files files{{63, std::make_shared<particles::Effect>(dot())}};
	const std::vector<Step> script{{51, {0, 63}}, {46, {0, 0, 4}}, {50, {}}, {53, {0}}, {4, {}}};
	PT_CHECK(MovePictures::whole(script) && MovePictures::filesOf(script) == std::vector<std::uint32_t>{63});
	MovePictures p(script, files, {});
	frames(p, 4 * kTick);
	formats::Image out = solidBlack();
	p.draw(out);
	const auto at = [&](std::size_t x, std::size_t y) { return out.rgba[(y * 256 + x) * 4]; };
	PT_CHECK(at(187, 77) == 255 && at(10, 10) == 0);  // the foe's place
	frames(p, 10 * kTick);
	PT_CHECK(p.ended());

	MovePictures without(script, {}, {});  // a file that did not load: the script still ends
	frames(without, 2 * kTick);
	PT_CHECK(without.ended());
	MovePictures wrong({{51, {0, 63}}, {46, {0, 9, 4}}, {50, {}}, {4, {}}}, files, {});	 // no emitter 9
	frames(wrong, 2 * kTick);
	PT_CHECK(wrong.ended());
}

// 48 has an emitter for each battler that can use the move: here only one of the six is in the file.
void emitterOfUser() {
	const MovePictures::Files files{{63, std::make_shared<particles::Effect>(dot())}};
	constexpr std::array<std::size_t, 4> kOf{0, 3, 1, 4};
	for (std::uint8_t user = 0; user < 4; ++user) {
		for (std::size_t n = 0; n < 6; ++n) {
			std::vector<std::int32_t> words{0, 9, 9, 9, 9, 9, 9, 18};
			words[1 + n] = 0;
			const std::vector<Step> script{{51, {0, 63}}, {72, {41}}, {48, words}, {50, {}}, {4, {}}};
			PT_CHECK(MovePictures::whole(script));
			MovePictures p(script, files, {.attacker = user, .target = static_cast<std::uint8_t>(user ^ 1u), .doubles = true});
			frames(p, 4 * kTick);
			formats::Image out = solidBlack();
			p.draw(out);
			PT_CHECK((out.rgba != solidBlack().rgba) == (n == kOf[user]));
		}
	}
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{48, {0, 1, 2, 3, 4, 5, 6, 3}}, {4, {}}}));
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{48, {0, 1, 2, -3, 4, 5, 6, 18}}, {4, {}}}));
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{48, {0, 1, 2, 18}}, {4, {}}}));
}

// The tables' layout, on an overlay made here: each word says where it was written.
void tables() {
	constexpr std::size_t kPlaces = 0x1A640, kWays = 0x19A8C, kLast = 0x19F9C, kAcross = 0x1935C;
	std::vector<std::uint8_t> overlay(kPlaces + 6 * 12 * 2 * 12);
	const auto put = [&](std::size_t at, std::uint32_t v) {
		for (std::size_t k = 0; k < 4; ++k) {
			overlay[at + k] = static_cast<std::uint8_t>(v >> 8 * k);
		}
	};
	constexpr std::size_t kVector = 12;
	put(kPlaces + ((1 * 12 + 11) * 2 + 1) * kVector + 4, 5432);	 // the foe's kind 11, second column, y
	put(kPlaces + ((1 * 12 + 11) * 2) * kVector + 4, 1);		 // the other camera's
	put(kWays + (0 * 6 + 1) * kVector, 3776);
	put(kWays + (0 * 6 + 1) * kVector + 8, 3064);
	put(kLast + (5 * 6 + 2) * kVector + 4, 1936);			 // DIRECTION 20's, from battler 3 to 0
	put(kAcross + 3 * 16, 2688);							 // DIRECTION 6's, from battler 0 to 3
	put(kAcross + 3 * 16 + 8, 1536);
	constexpr std::size_t kBackgrounds = 0x18D08, kRow = 5 * 4;
	put(kBackgrounds + 50 * kRow, 166);
	put(kBackgrounds + 50 * kRow + 4, 337);
	put(kBackgrounds + 50 * kRow + 8, 168);
	put(kBackgrounds + 50 * kRow + 12, 167);
	const auto read = apps::readMoveTables(overlay);
	PT_CHECK(read && read->backgrounds[50].tiles == 166 && read->backgrounds[50].colours == 337);
	PT_CHECK(read && read->backgrounds[50].screens == (std::array<std::uint16_t, 2>{168, 167}));
	PT_CHECK(read && read->places[1][11] == (apps::MoveTables::Vector{0, 5432, 0}));
	PT_CHECK(read && read->ways[4][0][1] == (apps::MoveTables::Vector{3776, 0, 1532}));
	PT_CHECK(read && read->ways[7][5][2] == (apps::MoveTables::Vector{0, 1936, 0}));
	PT_CHECK(read && read->across[2][5] == (apps::MoveTables::Vector{2688, 0, 1536}));	 // its depth whole
	PT_CHECK(read && read->across[5][2] == (apps::MoveTables::Vector{-2688, 0, -1536}));
	put(kBackgrounds + 50 * kRow, 0x10000);	 // a member past any archive
	PT_CHECK(!apps::readMoveTables(overlay));
	put(kBackgrounds + 50 * kRow, 166);
	overlay.pop_back();
	PT_CHECK(!apps::readMoveTables(overlay) && !apps::readMoveTables(rom::Bytes{}));
}

// An emitter at another kind of place, whose particle goes the way from the attacker to the target, or back.
void waysAndKinds() {
	auto made = std::make_shared<apps::MoveTables>();
	made->places[0][1] = {-4096 * 64 / 24, 0, 0};	 // 64 dots left of the middle
	made->places[1][1] = {4096 * 64 / 24, 0, 0};
	for (auto &table : made->ways) {
		table[0][1] = {8 * particles::kOne, 0, 0};
		table[1][0] = {-8 * particles::kOne, 0, 0};
	}
	made->across = made->ways[0];
	made->ways[1][0][1][1] = made->ways[1][1][0][1] = 400 * particles::kOne;	// DIRECTION 10 leaves its own table's y
	const MovePictures::Files files{{63, std::make_shared<particles::Effect>(dot())}};
	const auto leftAfter = [&](std::int32_t who, std::int32_t direction, apps::MoveUse use) {
		const std::vector<Step> script{{51, {0, 63}}, {46, {0, 0, 17}}, {55, {6, 0, who, 6, direction, 0, 0}}, {50, {}}, {4, {}}};
		PT_CHECK(MovePictures::whole(script));
		use.tables = made;
		MovePictures p(script, files, use);
		frames(p, 5 * kTick);
		formats::Image out = solidBlack();
		p.draw(out);
		int left = 256;
		for (int y = 0; y < 192; ++y) {
			for (int x = 0; x < left; ++x) {
				left = out.rgba[static_cast<std::size_t>(y * 256 + x) * 4] != 0 ? x : left;
			}
		}
		return left;
	};
	const int still = leftAfter(2, 0, {}), foes = leftAfter(2, 0, {.attacker = 1, .target = 0});
	PT_CHECK(std::abs(still - 64) <= 2 && std::abs(foes - 192) <= 2);	// the first Pokémon's
	// The player's go to the right of the place, the foe's to its left, 8 dots a step.
	const int right = leftAfter(2, 1, {}), left = leftAfter(2, 1, {.attacker = 1, .target = 0});
	PT_CHECK(right > still - 2 && right < still + 20 && left < foes - 4);
	if (left >= foes - 4 || right <= still - 2) {
		std::printf("move_pictures_test: from %d to %d, from %d to %d\n", still, right, foes, left);
	}
	// Each other direction has a way of its own; that of 26 is not in the tables and is shorter.
	for (const std::int32_t direction : {2, 5, 6, 7, 8, 10, 12, 14, 16, 18, 20, 21}) {
		PT_CHECK(leftAfter(2, direction, {}) == right && leftAfter(2, direction, {.attacker = 1, .target = 0}) == left);
	}
	PT_CHECK(leftAfter(2, 26, {.attacker = 1, .target = 0}) < foes);
	PT_CHECK(leftAfter(2, 24, {}) != still && leftAfter(2, 24, {.attacker = 1, .target = 0}) < foes);
	for (const std::int32_t direction : {3, 4, 22, 25, 27, -1, 4096}) {
		PT_CHECK(!MovePictures::whole(std::vector<Step>{{46, {0, 0, 17}}, {55, {6, 0, 2, 6, direction, 0, 0}}, {4, {}}}));
	}
	PT_CHECK(leftAfter(2, 1, {.attacker = 0, .target = 0}) == still);  // a move at its own user: no way at all
	PT_CHECK(std::abs(leftAfter(1, 0, {}) - foes) <= 1);  // WHO 1: the two turned round
}

// The point its particles are drawn to, from the script's own block for the bit.
void points() {
	auto effect = dot();
	effect.emitters[0].gather = particles::GatherBlock{.point = {}, .share = particles::kOne};	// there in one step
	effect.emitters[0].axisSpeed = 0;
	const MovePictures::Files files{{63, std::make_shared<particles::Effect>(effect)}};
	const auto middleOf = [&](std::vector<std::int32_t> point) {
		const std::vector<Step> script{{51, {0, 63}}, {46, {0, 0, 17}}, {55, {6, 0, 2, 1, 0, 4096, 0}}, {55, std::move(point)}, {50, {}}, {4, {}}};
		PT_CHECK(MovePictures::whole(script));
		MovePictures p(script, files, {});
		frames(p, 5 * kTick);
		formats::Image out = solidBlack();
		p.draw(out);
		int right = -1;
		for (int k = 0; k < 256 * 192; ++k) {
			right = out.rgba[static_cast<std::size_t>(k) * 4] != 0 ? std::max(right, k % 256) : right;
		}
		return right;
	};
	// The foe stands 59 dots right of the middle, 128.
	PT_CHECK(std::abs(middleOf({5, 3, 0, 0, 0, 0}) - 187) <= 3);
	PT_CHECK(std::abs(middleOf({5, 4, 0, 1, 2, 0}) - 157) <= 3);
	const auto wholeWith = [](std::int32_t bits, std::vector<Step> blocks) {
		std::vector<Step> script{{46, {0, 0, 17}}, {55, {6, 0, 2, 1, 0, bits, 0}}};
		script.insert(script.end(), blocks.begin(), blocks.end());
		return MovePictures::whole(script);
	};
	PT_CHECK(wholeWith(16 | 4096, {{55, {5, 3, 0, 0, 0, 0}}, {55, {5, 3, 0, 0, 0, 0}}}));
	PT_CHECK(!wholeWith(16 | 4096, {{55, {5, 3, 0, 0, 0, 0}}}));  // a block short
	PT_CHECK(!wholeWith(16, {{55, {5, 4, 0, 1, 0, 0}}}) && !wholeWith(16, {{55, {5, 9, 0, 0, 0, 0}}}) && !wholeWith(2, {{55, {5, 3, 0, 0, 0, 0}}}));
}

// A child that lives one step is drawn at its parent, never where the parent was.
// A looping colour goes on from its round's end, and not from its start again: Swallow's, as in the game's memory.
void colourLoops() {
	constexpr std::array<std::uint16_t, 14> kColours{0x7FFF, 0x7FF8, 0x7FF1, 0x7F8D, 0x7EAD, 0x7DAD, 0x7FF8,
													 0x7FF1, 0x7F8D, 0x7EAD, 0x7DAD, 0x7FF8, 0x7FF1, 0x7F8D};
	particles::Effect effect = dot();
	particles::Emitter &e = effect.emitters[0];
	e.emits = 1;
	e.axisSpeed = 0;
	e.life = 14;
	e.round = 5;
	e.colour = 0x7FED;
	e.colours = particles::ColourBlock{.start = 0x7FFF, .end = 0x7DAD, .a = 0, .b = 128, .c = 255, .loops = true, .blends = true};
	apps::ParticlePlay play(effect);
	play.start(0, {});
	std::vector<std::uint16_t> seen;
	for (int k = 0; k < 20; ++k) {
		play.step();
		formats::Image out = solidBlack();
		apps::drawParticles(out, play);
		const std::uint8_t *dot = &out.rgba[(96 * 256 + 128) * 4];
		const auto colour = static_cast<std::uint16_t>(dot[0] >> 3 | dot[1] >> 3 << 5 | dot[2] >> 3 << 10);
		if (colour != 0) {
			seen.push_back(colour);
		}
	}
	PT_CHECK(std::ranges::equal(seen, kColours));
}

// Particles over each other: on an empty dot of the layer the alpha is the most of them, on a solid one they add up.
void overEachOther() {
	particles::Effect effect = dot();
	particles::Emitter &e = effect.emitters[0];
	e.emits = 1;
	e.alpha = 15;
	e.axisSpeed = 0;  // in one place
	const auto middle = [&](particles::Fx burst, formats::Image layer) {
		e.burst = burst;
		apps::ParticlePlay play(effect);
		play.start(0, {});
		for (int k = 0; k < 3; ++k) {  // it is seen from the third
			play.step();
		}
		apps::drawParticles(layer, play);
		const std::size_t at = (96 * 256 + 128) * 4;
		return std::array<int, 2>{layer.rgba[at], layer.rgba[at + 3]};
	};
	const formats::Image empty{256, 192, std::vector<std::uint8_t>(256 * 192 * 4)};
	constexpr particles::Fx kOne = 4096;
	const auto one = middle(kOne, empty), three = middle(3 * kOne, empty);
	PT_CHECK(one[0] == 255 && one[1] == 255 * 15 / 31 && three == one);
	const auto oneOver = middle(kOne, solidBlack()), threeOver = middle(3 * kOne, solidBlack());
	PT_CHECK(oneOver[0] == 255 * 15 / 31 && threeOver[0] > 3 * oneOver[0] / 2 && threeOver[1] == 255);
}

void childOfOneStep(bool fades) {
	particles::Effect effect = dot();
	particles::Emitter &e = effect.emitters[0];
	e.emits = 1;
	e.ownAxis = {particles::kOne, 0, 0};
	e.axisSpeed = 20 * 172;
	e.air = 128;
	e.parentsHidden = true;
	particles::ChildBlock child;
	child.life = child.count = child.every = 1;
	child.size = 63;
	child.fades = fades;  // whole in its one step all the same
	e.child = child;
	apps::ParticlePlay play(effect);
	play.start(0, {});
	bool seen = false;
	for (int k = 0; k < 10; ++k) {
		play.step();
		formats::Image out = solidBlack();
		apps::drawParticles(out, play);
		int left = 256, right = -1;
		for (int n = 0; n < 256 * 192; ++n) {
			if (out.rgba[static_cast<std::size_t>(n) * 4] != 0) {
				left = std::min(left, n % 256);
				right = std::max(right, n % 256);
			}
		}
		seen = seen || right >= 0;
		PT_CHECK(right - left < 10);  // one, as its parent goes 20 dots a step
	}
	PT_CHECK(seen);
}

// A child of ten steps fades as the game's did in move 117.
void childFades() {
	constexpr std::array<int, 10> kAlphas{31, 27, 24, 21, 18, 15, 12, 9, 6, 3};	 // in the game's memory, by step, of 31
	particles::Effect effect = dot();
	particles::Emitter &e = effect.emitters[0];
	e.emits = e.life = 1;
	e.parentsHidden = e.endsItself = true;
	particles::ChildBlock child;
	child.life = 10;
	child.count = 1;
	child.every = 200;	// one child alone
	child.size = 63;
	child.fades = true;
	e.child = child;
	apps::ParticlePlay play(effect);
	play.start(0, {});
	std::vector<int> seen;
	for (int k = 0; k < 16; ++k) {
		play.step();
		formats::Image out = solidBlack();
		apps::drawParticles(out, play);
		int most = 0;
		for (std::size_t n = 0; n < out.rgba.size(); n += 4) {
			most = std::max<int>(most, out.rgba[n]);
		}
		if (most > 0) {
			seen.push_back(most);
		}
	}
	PT_CHECK(seen.size() == kAlphas.size());
	for (std::size_t k = 0; k < std::min(seen.size(), kAlphas.size()); ++k) {
		PT_CHECK(std::abs(32 * seen[k] / seen[0] - (kAlphas[k] + 1)) <= 1);
	}
}

// The air slows a child too (particles.md, A particle's step): with an air of 0 to three quarters a step, so that it gets no
// further than three of its first steps. They start at up to 24 dots a step.
void childSlows() {
	particles::Effect effect = dot();
	particles::Emitter &e = effect.emitters[0];
	e.emits = e.life = 1;
	e.parentsHidden = e.endsItself = true;
	e.air = 0;
	particles::ChildBlock child;
	child.life = 20;
	child.count = 40;
	child.every = 200;	// forty children at once
	child.size = 127;  // twice the parent's, eight dots across
	child.randomSpeed = 4096;
	e.child = child;
	apps::ParticlePlay play(effect);
	play.start(0, {});
	for (int k = 0; k < 16; ++k) {
		play.step();
	}
	formats::Image out = solidBlack();
	apps::drawParticles(out, play);
	int lit = 0, furthest = 0;
	for (std::uint32_t n = 0; n < out.width * out.height; ++n) {
		if (out.rgba[std::size_t{n} * 4] > 0) {
			++lit;
			furthest = std::max(furthest, std::abs(static_cast<int>(n % out.width) - static_cast<int>(out.width / 2)));
		}
	}
	PT_CHECK(lit > 0 && furthest > 36 && furthest <= 80);
}

void notWhole() {
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{47, {0, 0, 0}}, {4, {}}}));	 // no place
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{45, {58, 3, 0, 0, 0}}, {4, {}}}));
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{45, {57, 1, 4}}, {4, {}}}));
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{46, {0, 0, 17}}, {4, {}}}));					  // no block
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{46, {0, 0, 17}}, {55, {6, 0, 2, 2, 22, 0, 0}}}));  // a direction
	PT_CHECK(!MovePictures::whole(std::vector<Step>{{46, {0, 0, 17}}, {55, {6, 0, 2, 12, 0, 0, 0}}}));	// a kind
}

// The scripts are the ROM's: numbers at the ends of a word must not be calculated with.
void extremes() {
	constexpr std::array<std::int32_t, 4> kExtremes{std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max(),
													-1025, 1025};
	const std::vector<std::pair<Step, std::vector<std::size_t>>> numbers{
		{{0, {5}}, {0}},
		{{45, {36, 5, 1, 0, 1, 2, 264}}, {2, 3, 4, 5}},
		{{45, {57, 4, 4, 14, -8, 258}}, {2, 3, 4}},
		{{45, {52, 3, 3, 24, 258}}, {2, 3}},
		{{45, {34, 6, 8, 0, 1, 31, 10, 0}}, {3, 4, 6, 7}},
		{{45, {33, 5, 0, 1, 0, 12, 0}}, {3, 4, 5}},
	};
	for (const auto &[step, places] : numbers) {
		PT_CHECK(MovePictures::whole(std::vector<Step>{step, {4, {}}}));
		for (const std::size_t n : places) {
			for (const std::int32_t extreme : kExtremes) {
				Step changed = step;
				changed.operands[n] = extreme;
				PT_CHECK(!MovePictures::whole(std::vector<Step>{changed, {4, {}}}));
			}
			for (const std::int32_t most : {-1024, 1024}) {	 // the last that are taken play without an overflow
				Step changed = step;
				changed.operands[n] = most;
				MovePictures p({changed, {1, {}}, {4, {}}}, {}, {});
				frames(p, kLongest);
			}
		}
	}
	const auto at = [](std::int32_t x) { return std::vector<Step>{{46, {0, 0, 17}}, {55, {6, 0, 2, 5, 0, 0, 0}}, {55, {4, 0, x, 0, 0}}}; };
	PT_CHECK(MovePictures::whole(at(27520)) && MovePictures::whole(at(-0x8000)));
	PT_CHECK(!MovePictures::whole(at(0x8001)) && !MovePictures::whole(at(kExtremes[0])) && !MovePictures::whole(at(kExtremes[1])));
	// A colour or the Pokémon's bits are never calculated with.
	PT_CHECK(MovePictures::whole(std::vector<Step>{{45, {34, 6, -1, 0, 1, -1, 10, 0}}, {4, {}}}));
}

void keep(const std::string &folder, std::size_t move, int frame, const MovePictures &p) {
	formats::Image out{256, 192, std::vector<std::uint8_t>(256 * 192 * 4, 96)};
	p.draw(out);
	std::ofstream file(std::format("{}/o{}-{:04}.ppm", folder, move, frame), std::ios::binary);
	file << "P6 256 192 255\n";
	for (std::size_t k = 0; k < out.rgba.size(); k += 4) {
		file.write(reinterpret_cast<const char *>(&out.rgba[k]), 3);
	}
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		return;
	}
	const auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto scripts = tree.archive(formats::move_animation::kArchive);
	auto effects = tree.archive(particles::kMoveArchive);
	PT_CHECK(scripts && effects);
	if (!scripts || !effects) {
		return;
	}
	std::vector<std::size_t> kept;
	const char *folder = std::getenv("PT_MOVE_PICTURES"), *moves = std::getenv("PT_MOVES");
	std::istringstream named(moves != nullptr ? moves : "");
	for (std::size_t move = 0; named >> move;) {
		kept.push_back(move);
	}
	std::size_t whole = 0;
	for (std::size_t move = 1; move < kMoves; ++move) {
		const auto script = scripts->member(move);
		const auto steps = script ? formats::move_animation::stepsOf(*script) : std::unexpected(script.error());
		PT_CHECK(steps.has_value());
		const auto foes = script ? formats::move_animation::stepsOf(*script, formats::move_animation::Form::First, true)
								 : std::unexpected(script.error());
		PT_CHECK(foes.has_value() && steps && MovePictures::whole(*foes) == MovePictures::whole(*steps));
		if (!steps || !MovePictures::whole(*steps)) {
			continue;
		}
		if (const auto beside = formats::move_animation::stepsOf(*script, formats::move_animation::Form::First, false, true); !beside || !MovePictures::whole(*beside)) {
			std::printf("move_pictures_test: move %zu at the user's partner is not drawn whole\n", move);
		}
		++whole;
		MovePictures::Files files;
		for (const std::uint32_t n : MovePictures::filesOf(*steps)) {
			const auto bytes = effects->member(n);
			auto effect = bytes ? particles::read(*bytes) : std::unexpected(bytes.error());
			PT_CHECK(effect.has_value());
			if (effect) {
				files[n] = std::make_shared<particles::Effect>(std::move(*effect));
			}
		}
		// The six measured one by one before their pictures were drawn (move-animations.md, The waits).
		for (const auto &held : formats::move_animation::pictureWaitsOf(move)) {
			const auto waits = MovePictures::waitsOf(*steps, files);
			const auto at = std::ranges::find(waits, held.word, &formats::move_animation::PictureWait::word);
			PT_CHECK(at != waits.end() && std::abs(at->frames - held.frames) <= 2);
			std::printf("move_pictures_test: move %zu holds its sounds %d frames, %d in the game\n", move,
						at != waits.end() ? int{at->frames} : -1, int{held.frames});
		}
		MovePictures p(*steps, files, {});
		int frame = 0;
		for (; frame < kLongest && !p.ended(); ++frame) {
			p.frame();
			if (folder != nullptr && std::ranges::contains(kept, move) && frame % 2 == 0) {
				keep(folder, move, frame, p);
			}
		}
		if (!p.ended()) {
			std::printf("move_pictures_test: move %zu does not end\n", move);
		}
		PT_CHECK(p.ended());
		if (const auto *row = std::ranges::find(kInGame, move, &std::pair<std::size_t, int>::first); row != kInGame.end()) {
			PT_CHECK(frame - 1 == row->second);
			std::printf("move_pictures_test: move %zu: %d frames, %d in the game\n", move, frame - 1, row->second);
		}
	}
	std::printf("move_pictures_test: %zu of %zu moves drawn whole\n", whole, kMoves - 1);
	PT_CHECK(whole > 0);
}

}  // namespace

int main() {
	slides();
	drivenOff();
	hides();
	pushes();
	stretches();
	shortTint();
	shakesAndTints();
	emitters();
	emitterOfUser();
	tables();
	waysAndKinds();
	points();
	childOfOneStep(false);
	childOfOneStep(true);
	childFades();
	childSlows();
	overEachOther();
	colourLoops();
	notWhole();
	cries();
	soundsHold();
	hpBoxes();
	extremes();
	playersRom();
	return test::finish("move_pictures_test");
}
