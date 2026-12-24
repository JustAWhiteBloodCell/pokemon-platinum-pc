#include "sim/legend_scene.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>

namespace pt::sim {

namespace {

using script::LegendRun;
using script::LegendSprite;
using script::LegendSpriteMode;

enum class Does : std::uint8_t { Prints, Closes, Cries, DrawsUnused, PlacesSprites, StartsCircles };

// Something a part does on its frame `at`, counted as the part's frames are.
struct Event {
	std::uint16_t at = 0;
	Does does = Does::Prints;
	std::uint16_t value = 0;  // the entry printed, or the species
};

constexpr std::size_t kPartEvents = 4;
// A state of the game's scenes, or a few that no message parts. It lasts `frames`; one that waits for the message out
// counts them from the pass that sees the message over.
struct Part {
	std::uint16_t frames = 0;
	bool waits = false;
	std::array<Event, kPartEvents> events{};
	std::size_t count = 0;
};

constexpr Part part(std::uint16_t frames, bool waits, std::initializer_list<Event> events = {}) {
	Part out{frames, waits};
	for (const Event &e : events) {
		out.events.at(out.count++) = e;
	}
	return out;
}

constexpr bool kFixed = false, kWaits = true;
constexpr std::uint16_t kUxie = 480, kMesprit = 481, kAzelf = 482, kDialga = 483, kPalkia = 484, kGiratina = 487;

// The scene's timeline (script-commands/700-799.md, Command 763), each part with the scene and states it is.
constexpr std::array kParts{
	// Scene 0.
	part(195, kFixed, {{193, Does::Prints, 14}}),                      // from the command to state 2
	part(2, kWaits, {{0, Does::Closes}, {0, Does::Prints, 16}}),       // 3
	part(2, kWaits, {{0, Does::Closes}}),                              // 4
	part(1202, kFixed),                                                // 5-6
	part(118, kFixed, {{11, Does::Cries, kDialga}}),                   // 7
	part(60, kFixed, {{11, Does::Cries, kPalkia}}),                    // 8
	part(197, kFixed, {{195, Does::Prints, 18}}),                      // 9-13
	part(2, kWaits, {{0, Does::Closes}, {0, Does::Prints, 19}}),       // 14
	part(72, kWaits),                                                  // 15
	part(29, kFixed, {{12, Does::Closes}}),                            // 16-17
	// Scene 1.
	part(25, kFixed, {{0, Does::DrawsUnused}}),                        // 0-1
	part(486, kFixed, {{292, Does::Cries, kUxie}}),                    // 2-5, the first figure
	part(306, kFixed, {{240, Does::Cries, kMesprit}}),                 // 2-5, the second
	part(274, kFixed, {{202, Does::Cries, kAzelf}}),                   // 2-4, the third
	part(296, kFixed, {{294, Does::PlacesSprites}}),                   // 6, and scene 2's start
	// Scene 2.
	part(137, kFixed, {{135, Does::Prints, 20}}),                      // 0-3
	part(2, kWaits, {{0, Does::Closes}}),                              // 4
	part(140, kFixed, {{138, Does::Prints, 21}}),                      // 5-6
	part(2, kWaits, {{0, Does::Closes}, {0, Does::Prints, 22}}),       // 7
	part(84, kWaits, {{0, Does::Closes}, {28, Does::StartsCircles}, {82, Does::Prints, 23}}),  // 8
	part(2, kWaits, {{0, Does::Closes}}),                              // 9
	part(928, kFixed, {{804, Does::Cries, kDialga}, {854, Does::Cries, kPalkia}, {926, Does::Prints, 24}}),  // 10-15
	part(3, kWaits, {{0, Does::Closes}, {0, Does::Cries, kGiratina}}),  // 16
	part(242, kFixed, {{240, Does::Prints, 25}}),                      // 17
	part(2, kWaits, {{0, Does::Closes}}),                              // 18
	// 19-22: entry 26 is not waited for.
	part(609, kFixed, {{338, Does::Prints, 26}, {474, Does::Cries, kGiratina}, {481, Does::Closes}}),
	part(66, kFixed),                                                  // the scene's end, to the script
};

// What is heard but the cries (tools/harness/audio_legend_scene.py), by part and frame as the events.
struct HeardAt {
	std::uint8_t part = 0;
	std::uint16_t at = 0;
	LegendSound sound;
};
constexpr std::int8_t kLeft = -70, kRight = 70;
constexpr std::uint16_t kChime = 1477;
constexpr std::array kSounds{
	HeardAt{3, 156, {1746, kLeft}},  HeardAt{3, 266, {1746, kRight}},  HeardAt{3, 326, {1747, kLeft}},
	HeardAt{3, 436, {1747, kRight}}, HeardAt{3, 564, {1749}},          HeardAt{3, 616, {1748}},
	HeardAt{3, 672, {1749}},         HeardAt{3, 746, {1748}},          HeardAt{3, 808, {1749}},
	HeardAt{3, 860, {1748}},         HeardAt{3, 936, {1750, kLeft}},   HeardAt{3, 1036, {1750, kRight}},
	HeardAt{3, 1200, {1751, kLeft}}, HeardAt{4, 116, {1751, kRight}},  HeardAt{11, 202, {1479}},
	HeardAt{12, 40, {1479}},         HeardAt{13, 38, {1479}},          HeardAt{21, 210, {kChime}},
	HeardAt{21, 270, {kChime}},      HeardAt{21, 330, {kChime}},       HeardAt{21, 370, {kChime}},
	HeardAt{21, 410, {kChime}},      HeardAt{21, 440, {kChime}},       HeardAt{21, 470, {kChime}},
	HeardAt{21, 726, {1478}},
};

struct MusicAt {
	std::uint8_t part = 0;
	std::uint16_t at = 0;
	LegendMusic music;
};
constexpr std::uint16_t kMusicFade = 10;
constexpr std::array kMusic{
	MusicAt{10, 0, {LegendMusic::Plays::None, 0, kMusicFade}},
	MusicAt{10, 18, {LegendMusic::Plays::Own, 1065}},
	MusicAt{18, 1, {LegendMusic::Plays::None, 0, kMusicFade}},
	MusicAt{21, 180, {LegendMusic::Plays::Own, 1214}},
	MusicAt{24, 0, {LegendMusic::Plays::Own, 1215}},
	MusicAt{25, 481, {LegendMusic::Plays::None}},
	MusicAt{26, 58, {LegendMusic::Plays::Field}},
};

// Whether the part's frames count: always, or from the pass that sees its message over.
bool counts(const LegendRun &run) { return !kParts.at(run.part).waits || run.over; }

// A pass is two frames, and the first pass after a message's last key was taken sees the message over.
constexpr std::uint32_t kPassFrames = 2;
constexpr std::uint8_t kKeySeen = 2;
constexpr int kUnusedDraws = 6;  // two sets of three first targets the game draws and does not read

constexpr std::int32_t kPixel = 4096;
constexpr std::uint16_t kTurn = 360, kGrow = 8, kThird = kTurn / 3;  // degrees
constexpr std::uint16_t kCircleEnds = 12;  // a circle ends when its angle has come round to below this
constexpr std::int32_t kOvalX = 128, kOvalY = 48, kOvalWide = 64, kOvalHigh = 24, kCircleStep = 3;
constexpr std::int32_t kArrived = 10 * kPixel;
constexpr float kFlightStep = 3;
constexpr std::uint8_t kCounters = 3, kLargestSize = 2;
constexpr std::int32_t kFarthest = 500 * kPixel;  // a sprite never comes near this far from the screen's corner

// The game's sine table: kWaveSteps a turn, in 4096ths; the angle is rounded to 65536ths of a turn first.
std::int32_t wave(std::uint16_t degrees, double quarter) {
	constexpr std::uint32_t kAngles = 65536, kWaveSteps = 4096;
	const std::uint32_t index = (degrees * kAngles * 2 + kTurn) / (2 * kTurn) % kAngles / (kAngles / kWaveSteps);
	return static_cast<std::int32_t>(
		std::floor(std::sin((index / double{kWaveSteps} + quarter) * 2 * std::numbers::pi) * kPixel + 0.5));
}
std::int32_t sine(std::uint16_t degrees) { return wave(degrees, 0); }
std::int32_t cosine(std::uint16_t degrees) { return wave(degrees, 0.25); }

// The length of (dx, dy) in 4096ths, as the game's square root gives it: each square rounded, then the root.
std::int64_t lengthOf(std::int64_t dx, std::int64_t dy) {
	const auto squared = [](std::int64_t d) { return static_cast<std::uint64_t>((d * d + kPixel / 2) / kPixel); };
	const std::uint64_t whole = (squared(dx) + squared(dy)) << 32;
	auto root = static_cast<std::uint64_t>(std::sqrt(static_cast<double>(whole)));
	while (root * root > whole) {
		--root;
	}
	while ((root + 1) * (root + 1) <= whole) {
		++root;
	}
	return static_cast<std::int64_t>((root + (1u << 9)) >> 10);
}

// kFlightStep pixels of the way `d` of `length`, in the game's single-precision floats, rounded to the nearest 4096th.
std::int32_t towards(std::int64_t d, std::int64_t length) {
	const float way = static_cast<float>(d) / kPixel / (static_cast<float>(length) / kPixel);
	const double step = double{way * kFlightStep} * kPixel;
	return static_cast<std::int32_t>(step + (step > 0 ? 0.5 : -0.5));
}

std::uint16_t grown(std::uint16_t angle) { return static_cast<std::uint16_t>((angle + kGrow) % kTurn); }

void oval(LegendSprite &s, const LegendTargets &, Lcg &) {
	s.orbit = grown(s.orbit);
	s.x = kOvalX * kPixel + kOvalWide * sine(s.orbit);
	s.y = kOvalY * kPixel + kOvalHigh * cosine(s.orbit);
}

void flight(LegendSprite &s, const LegendTargets &targets, Lcg &rng) {
	const auto &to = targets[s.target];
	const std::int64_t dx = std::int64_t{to[0]} * kPixel - s.x, dy = std::int64_t{to[1]} * kPixel - s.y;
	const std::int64_t length = lengthOf(dx, dy);
	if (length < kArrived) {
		s.target = static_cast<std::uint8_t>(rng.next() % kLegendTargets);
		s.mode = LegendSpriteMode::Circle;
		return;
	}
	s.angle = grown(s.angle);
	s.x += towards(dx, length) + sine(s.angle);
	s.y += towards(dy, length) + cosine(s.angle);
}

void circle(LegendSprite &s, const LegendTargets &, Lcg &rng) {
	s.angle = grown(s.angle);
	if (s.angle < kCircleEnds) {
		s.counter = static_cast<std::uint8_t>((s.counter + 1) % kCounters);
		for (std::uint8_t &size : s.size) {
			const std::uint16_t draw = rng.next();  // made for counter 0 too, whose sizes are 1
			size = static_cast<std::uint8_t>((s.counter == 0 ? 0 : draw % s.counter) + 1);
		}
		s.mode = LegendSpriteMode::Flight;
	}
	s.x += kCircleStep * s.size[0] * sine(s.angle);
	s.y += kCircleStep * s.size[1] * cosine(s.angle);
}

using SpriteStep = void (*)(LegendSprite &, const LegendTargets &, Lcg &);
constexpr std::array<SpriteStep, 4> kSpriteSteps{nullptr, oval, flight, circle};  // by LegendSpriteMode

void placeSprites(LegendRun &run, Lcg &rng) {
	run.spriteFrame = 0;
	for (std::size_t i = 0; i < run.sprites.size(); ++i) {
		LegendSprite &s = run.sprites[i];
		s = {};
		s.orbit = s.angle = static_cast<std::uint16_t>(i * kThird);
		s.counter = static_cast<std::uint8_t>(i);
		s.target = static_cast<std::uint8_t>(rng.next() % kLegendTargets);
	}
}

void happen(const Event &e, LegendRun &run, Lcg &rng, LegendFrame &out) {
	switch (e.does) {
	case Does::Prints:
		out.prints = e.value;
		return;
	case Does::Closes:
		out.closes = true;
		return;
	case Does::Cries:
		out.cries.push_back(e.value);
		return;
	case Does::DrawsUnused:
		for (int i = 0; i < kUnusedDraws; ++i) {
			(void)rng.next();
		}
		return;
	case Does::PlacesSprites:
		placeSprites(run, rng);
		return;
	case Does::StartsCircles:
		for (LegendSprite &s : run.sprites) {
			s.mode = LegendSpriteMode::Circle;
		}
		return;
	}
}

// The first part whose frames find the sprites placed; and the last, by which they are gone.
constexpr std::size_t kSpritesPlaced = 14, kSpritesGone = kParts.size() - 1;
static_assert(kParts[kSpritesPlaced].events[0].does == Does::PlacesSprites);

// The sprites move on the frame after they are placed, on the next, and then on every second frame.
void stepSprites(LegendRun &run, const LegendTargets &targets, Lcg &rng) {
	const std::uint32_t frame = run.spriteFrame++;
	if (frame != 1 && (frame == 0 || frame % kPassFrames != 0)) {
		return;
	}
	for (LegendSprite &s : run.sprites) {
		kSpriteSteps[static_cast<std::size_t>(s.mode)](s, targets, rng);
	}
}

}  // namespace

rom::Result<LegendTargets> readLegendTargets(const rom::Image &image) {
	constexpr std::size_t kPairBytes = 4;
	auto code = rom::codeAt(image, kLegendTargetTable, kLegendTargets * kPairBytes);
	if (!code) {
		return std::unexpected(code.error());
	}
	LegendTargets out{};
	for (std::size_t i = 0; i < out.size(); ++i) {
		for (std::size_t axis = 0; axis < 2; ++axis) {
			const std::size_t at = i * kPairBytes + axis * 2;
			out[i][axis] = static_cast<std::int16_t>((*code)[at] | (*code)[at + 1] << 8);
		}
	}
	return out;
}

LegendFrame stepLegend(LegendRun &run, const LegendTargets &targets, Lcg &rng, bool taken) {
	LegendFrame out;
	const Part &now = kParts.at(run.part);
	if (now.waits && !run.over) {
		if (run.taken > 0) {
			run.taken = std::min<std::uint8_t>(run.taken + 1, kKeySeen);
		} else if (taken) {
			run.taken = 1;
		}
		if (run.taken == kKeySeen && run.frame % kPassFrames == 0) {
			run.over = true;
			run.frame = 0;
		}
	}
	const bool counting = counts(run);
	bool placed = run.part > kSpritesPlaced;
	if (counting) {
		for (std::size_t i = 0; i < now.count; ++i) {
			const Event &e = now.events[i];
			if (e.at == run.frame) {
				happen(e, run, rng, out);
			}
			placed = placed || (e.does == Does::PlacesSprites && run.frame >= e.at);
		}
	}
	if (placed && run.part < kSpritesGone) {
		stepSprites(run, targets, rng);
	}
	++run.frame;
	if (counting && run.frame >= now.frames) {
		out.ended = run.part + 1u == kParts.size();
		if (!out.ended) {
			++run.part;
			run.frame = 0;
			run.taken = 0;
			run.over = false;
		}
	}
	return out;
}

std::vector<LegendSound> legendSounds(const LegendRun &run) {
	std::vector<LegendSound> out;
	for (const HeardAt &h : kSounds) {
		if (counts(run) && h.part == run.part && h.at + 1u == run.frame) {
			out.push_back(h.sound);
		}
	}
	return out;
}

LegendMusic legendMusic(const LegendRun &run) {
	LegendMusic out;
	for (const MusicAt &m : kMusic) {
		if (m.part < run.part || (m.part == run.part && counts(run) && m.at < run.frame)) {
			out = m.music;
		}
	}
	return out;
}

bool legendValid(const LegendRun &run) {
	return run.part < kParts.size() && run.taken <= kKeySeen &&
		   std::ranges::all_of(run.sprites, [](const LegendSprite &s) {
			   const auto far = [](std::int32_t v) { return v < -kFarthest || v > kFarthest; };
			   const auto size = [](std::uint8_t v) { return v == 0 || v > kLargestSize; };
			   return !far(s.x) && !far(s.y) && s.mode >= LegendSpriteMode::Oval && s.mode <= LegendSpriteMode::Circle &&
					  s.orbit < kTurn && s.angle < kTurn && s.counter < kCounters && s.target < kLegendTargets &&
					  std::ranges::none_of(s.size, size);
		   });
}

}  // namespace pt::sim
