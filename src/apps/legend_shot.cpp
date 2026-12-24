#include "apps/legend_shot.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <optional>

namespace pt::apps {

namespace {

using Point = std::array<float, 3>;

// The timeline's parts (sim/legend_scene.cpp) by what happens in them.
enum Part : std::uint8_t {
	kArrival, kFirstLine, kSecondLine, kGlows, kDialgaComes, kPalkiaComes, kFlashes, kThirdLine, kFourthLine, kLeaving,
	kLakeBlack, kLakeFirst, kLakeSecond, kLakeThird, kLakeEnd,
	kReturn, kFifthLine, kPan, kSixthLine, kSeventhLine, kEighthLine, kHoleOpens, kNinthLine, kRoar, kTenthLine, kAttack,
	kEnd,
};
static_assert(kEnd + 1 == kLegendParts);

constexpr std::uint32_t kPass = 2;  // frames
constexpr float kLevels = 16;       // of brightness

constexpr std::array<LegendActor, static_cast<std::size_t>(LegendRole::Count)> kActors{{
	{46}, {24, {22, 23}, 2}, {79, {77, 78, 80, 81}, 4}, {66, {67}, 1}, {68, {69}, 1}, {61, {62}, 1, 63, 64}, {13, {14}, 1},
	{65}, {84, {82, 83}, 2},
	{60}, {59, {57, 58}, 2}, {45, {43, 44}, 2}, {17, {15, 16}, 2},
	{55, {54, 56}, 2}, {53, {51, 52}, 2}, {41, {40}, 1}, {42}, {26, {25, 27}, 2}, {29, {28, 30}, 2}, {32, {31, 33}, 2},
	{35, {34, 36}, 2}, {38, {37, 39}, 2},
}};

// Where they stand.
constexpr Point kDialgaAt{-50, 0, -50}, kPalkiaAt{50, 0, -50}, kPlayerAt{1, 0, 140}, kCyrusAt{1, 0, 60};
constexpr Point kLeftGlow{-48, -10, -70}, kRightGlow{48, -10, -70}, kLeftPortal{-48, -5, -70}, kRightPortal{48, -5, -70};
constexpr Point kShadowScale{1.2f, 1, 1.2f};
constexpr float kShadowNorth = 2, kShadowWest = 1;

// Scene 0 and 2's camera and scene 1's: the distance, how far it looks down, half the field of view, the planes.
struct Lens {
	float distance = 0;
	std::int32_t pitch = 0;  // 65536ths of a turn, down when below 0
	std::int32_t half = 0;
	float near = 0, far = 0;
};
constexpr std::int32_t kTurn = 65536;
constexpr Lens kPillarLens{0x13C805 / 4096.0f, 0xD602 - kTurn, 0xC01, 10, 1008};
constexpr Lens kLakeLens{200, 0x04FA, 0xA66, 0.1f, 2048};
constexpr float kLakeRise = 25;                    // of the target
constexpr float kFirstZ = 34, kCloserZ = -12;      // the target's, before and after the first move
constexpr std::uint32_t kMove = 60;                // passes a camera move takes
constexpr float kPitchStep = 20 * 0xB6 / 60.0f;    // a pass of the second move, 20 degrees in all
constexpr float kPanZ = 70, kPanBackZ = -80;
constexpr std::uint32_t kPanBack = 90;

assets::FieldCamera cameraOf(const Lens &lens, float pitched) {
	const auto radians = [](float a) { return a * 2 * std::numbers::pi_v<float> / kTurn; };
	const float pitch = radians(static_cast<float>(lens.pitch) + pitched), half = radians(static_cast<float>(lens.half));
	assets::FieldCamera out;
	out.offset = {0, -std::sin(pitch) * lens.distance, std::cos(pitch) * lens.distance};
	out.sin = std::sin(half);
	out.cos = std::cos(half);
	out.near = lens.near;
	out.far = lens.far;
	return out;
}

// The shake of scene 0's camera (the shake task): swings of the target's x, each `size` to one side and the next to the
// other, a mode from pass `from` after the first glow starts.
struct Swing {
	std::uint32_t from = 0;
	float size = 0;
	std::uint32_t passes = kPass;
};
constexpr std::uint32_t kSecondGlow = 60, kGlowPasses = 601, kDialgaPass = kGlowPasses, kPalkiaPass = kDialgaPass + 59,
						kStillPass = kPalkiaPass + 30;
constexpr std::array kSwings{Swing{0, 0, 2}, Swing{60, 2, 2}, Swing{120, 4, 2}, Swing{210, 6, 2}, Swing{kDialgaPass, 2, 2},
							 Swing{kPalkiaPass, 2, 4}};

float shaken(std::uint32_t pass) {
	float x = 0, side = -1;
	for (std::uint32_t at = 0; at < pass && at < kStillPass;) {
		const Swing &now = *std::prev(std::ranges::upper_bound(kSwings, at, {}, &Swing::from));
		const std::uint32_t taken = std::min(now.passes, pass - at);
		x += side * now.size * static_cast<float>(taken) / static_cast<float>(now.passes);
		side = -side;
		at += now.passes;
	}
	return x;
}

float share(std::uint32_t pass, std::uint32_t passes) {
	return std::min(1.0f, static_cast<float>(pass) / static_cast<float>(passes));
}

// Passes since `frame` of a part that has begun, none before it.
std::optional<std::uint32_t> since(const LegendClock &clock, const script::LegendRun &run, Part part,
								   std::uint32_t frame = 0) {
	if (run.part < part) {
		return std::nullopt;
	}
	const std::uint32_t from = clock.began[part] + frame;
	return clock.now < from ? std::nullopt : std::optional((clock.now - from) / kPass);
}

LegendShown stand(LegendRole role, Point at = {}) {
	LegendShown out;
	out.role = role;
	out.at = at;
	return out;
}
// With its first animations at `frames`, held on their last.
LegendShown once(LegendRole role, Point at, std::uint32_t pass) {
	LegendShown out = stand(role, at);
	out.frames.fill(pass);
	return out;
}

void shadow(LegendShot &shot, Point at, bool person) {
	LegendShown out = stand(LegendRole::Shadow, {at[0] - (person ? kShadowWest : 0), at[1], at[2] - kShadowNorth});
	out.scale = kShadowScale;
	shot.shown.push_back(out);
}

// A person `pass` passes into `repeats` of a row of the walk table: each entry shows for kEntryPasses passes, and the
// animation's frames are four to an entry.
constexpr std::uint32_t kEntryPasses = 16, kEntryFrames = 4;
std::uint32_t walked(const LegendWalks &walks, std::uint8_t mode, std::uint32_t pass, std::uint32_t repeats) {
	const std::uint32_t entry = std::min(pass / kEntryPasses, repeats * std::uint32_t{kLegendWalkFrames} - 1);
	return walks[mode - 1u][entry % kLegendWalkFrames] * kEntryFrames;
}

constexpr std::uint8_t kBackMode = 2;  // both people in scene 0

// The glow's size as a figure comes, a pass each, then 1.
constexpr std::array<float, 7> kPop{0, 0.3f, 0.6f, 1, 1.2f, 1.1f, 1};

void comes(LegendShot &shot, LegendRole role, Point at, std::uint32_t pass, std::uint32_t idle) {
	const float wide = kPop[std::min<std::size_t>(pass, kPop.size() - 1)];
	LegendShown out = stand(role, at);
	out.scale = {wide, 1, wide};
	out.frames[0] = idle / 2;  // half a frame a pass
	out.loops[0] = true;
	shot.shown.push_back(out);
	LegendShown under = stand(LegendRole::Shadow, {at[0], at[1], at[2] - kShadowNorth});
	under.scale = {wide, 1, wide};
	shot.shown.push_back(under);
}

// Scene 0's three flashes (states 9-12), in passes from the first: white up to a level, and down.
constexpr std::uint32_t kFlashTwo = 14, kFlashThree = 34, kFlashFades = 45, kPortalsGrow = 62;
float flash(std::uint32_t pass) {
	const auto one = [](std::uint32_t p, float top) {
		const auto up = static_cast<float>(p + 1);
		return up <= top ? up : std::max(0.0f, top - 2 * (up - top));
	};
	constexpr float kFirst = 8, kSecond = 12;
	if (pass < kFlashTwo) {
		return one(pass, kFirst) / kLevels;
	}
	if (pass < kFlashThree) {
		return one(pass - kFlashTwo, kSecond) / kLevels;
	}
	if (pass < kFlashFades) {
		return std::min(1.0f, static_cast<float>(2 * (pass - kFlashThree + 1)) / kLevels);
	}
	return std::max(0.0f, 1 - static_cast<float>(pass - kFlashFades + 1) / kLevels);
}

// The first scene, 3D from frame kPictureUp of the first part; its fade in, in frames of that part.
constexpr std::uint32_t kPictureUp = 51, kPictureLit = 73, kFirstMove = 77, kFirstPass = 54;
constexpr float kPortalLeast = 0.1f, kPortalMost = 0.8f, kPortalStep = 0x52 / 4096.0f;
constexpr std::uint32_t kFadeOut = 12;  // frames of a fade of 6 steps

void pillars(LegendShot &shot, const script::LegendRun &run, const LegendClock &clock, const LegendWalks &walks) {
	const std::uint32_t idle = since(clock, run, kArrival, kFirstPass).value_or(0);
	const std::uint32_t moved = std::min(since(clock, run, kArrival, kFirstMove).value_or(0), kMove);
	shot.camera = cameraOf(kPillarLens, 0);
	shot.target = {0, 0, kFirstZ + (kCloserZ - kFirstZ) * share(moved, kMove)};
	if (run.part == kArrival) {
		shot.black = run.frame < kPictureLit ? static_cast<float>(kPictureLit - run.frame) / (kPictureLit - kPictureUp) : 0;
	}
	shot.shown = {stand(LegendRole::Floor), stand(LegendRole::Pillars)};
	const auto glowing = since(clock, run, kGlows);
	if (glowing) {
		shot.target[0] = shaken(*glowing);
	}
	const auto dialga = since(clock, run, kDialgaComes), palkia = since(clock, run, kPalkiaComes);
	if (dialga) {
		comes(shot, LegendRole::Dialga, kDialgaAt, *dialga, idle);
	}
	if (palkia) {
		comes(shot, LegendRole::Palkia, kPalkiaAt, *palkia, idle);
	}
	const auto flashing = since(clock, run, kFlashes);
	if (flashing && *flashing >= kFlashFades) {
		// The glows are gone behind the white; the portals grow, and shrink after the last line.
		const auto growing = since(clock, run, kFlashes, kPortalsGrow * kPass).value_or(0);
		float wide = std::min(kPortalMost, kPortalLeast + kPortalStep * static_cast<float>(growing));
		if (run.part == kLeaving || (run.part == kFourthLine && run.over)) {
			const std::uint32_t closing = since(clock, run, kFourthLine).value_or(0);
			wide = std::max(kPortalLeast, wide - kPortalStep * static_cast<float>(closing));
		}
		for (const Point &at : {kLeftPortal, kRightPortal}) {
			LegendShown portal = once(LegendRole::Portal, at, growing);
			portal.loops[0] = true;
			portal.scale = {wide, 1, wide};
			shot.shown.push_back(portal);
		}
	} else {
		const std::uint32_t pass = glowing.value_or(0);
		shot.shown.push_back(once(LegendRole::Glow, kLeftGlow, pass));
		shot.shown.push_back(once(LegendRole::Glow, kRightGlow, pass > kSecondGlow ? pass - kSecondGlow : 0));
	}
	if (run.part == kFlashes) {
		shot.white = flash(run.frame / kPass);
	}
	for (const auto &[role, at] : {std::pair{LegendRole::Player, kPlayerAt}, std::pair{LegendRole::Cyrus, kCyrusAt}}) {
		shot.shown.push_back(once(role, at, walked(walks, kBackMode, idle, 1)));
	}
	shadow(shot, kPlayerAt, true);
	shadow(shot, kCyrusAt, true);
	if (run.part == kLeaving) {
		shot.black = share(run.frame, kFadeOut);
	}
}

// The second scene: a figure at a time, its passes and those of its sight.
struct LakeFigure {
	Part part;
	LegendRole role;
	std::uint32_t seen;  // passes before the white
};
constexpr std::array kLake{LakeFigure{kLakeFirst, LegendRole::Uxie, 211}, LakeFigure{kLakeSecond, LegendRole::Mesprit, 121},
						   LakeFigure{kLakeThird, LegendRole::Azelf, 121}};
constexpr std::uint32_t kLakeUp = 13;  // the frame of kLakeBlack the picture fades in from

void lake(LegendShot &shot, const script::LegendRun &run) {
	shot.camera = cameraOf(kLakeLens, 0);
	shot.target = {shaken(kStillPass), kLakeRise, kCloserZ};
	const std::uint32_t pass = run.frame / kPass;
	const auto now = std::ranges::find(kLake, run.part, &LakeFigure::part);
	const auto whiteAt = static_cast<std::uint32_t>(kLevels);
	if (run.part == kLakeBlack) {
		shot.shown.push_back(once(LegendRole::Uxie, {}, 0));
		shot.black = run.frame <= kLakeUp ? 1 : 1 - share(run.frame - kLakeUp, kFadeOut);
	} else if (now == kLake.end()) {
		shot.white = 1;  // after the third, to the end
	} else {
		// The next figure is under the white from its fullest.
		const auto next = std::next(now);
		const bool changed = pass >= now->seen + whiteAt;
		if (!changed) {
			shot.shown.push_back(once(now->role, {}, pass));
		} else if (next != kLake.end()) {
			shot.shown.push_back(once(next->role, {}, 0));
		}
		if (pass >= now->seen) {
			const std::uint32_t into = pass - now->seen + 1;
			const bool rising = into <= whiteAt || next == kLake.end();
			shot.white = rising ? share(into, whiteAt) : 1 - share(into - whiteAt, whiteAt);
		}
	}
	shot.shown.push_back(stand(LegendRole::Lights));
}

// The third scene: the passes of kHoleOpens on which its states begin (states 10-15).
constexpr std::uint32_t kHoleOpen = 91, kGiratinaRises = kHoleOpen + 151, kGiratinaWaits = kGiratinaRises + 81,
						kGiratinaTurns = kGiratinaWaits + 40;
constexpr std::uint32_t kReturnPass = 15, kSecondMove = 17, kReturnLit = 12;  // frames of kReturn
constexpr std::uint32_t kPrintsPan = 138, kSnaps = 28, kDims = 62, kDimEvery = 2, kCyrusWalks = 60, kCyrusSlides = 20;
constexpr float kDimmest = 6;
constexpr float kDeep = -90, kRise = 0.5f, kHalfway = -50, kSlow = 0.25f, kFast = 0.5f;
constexpr std::uint32_t kDialgaFlees = 40, kPalkiaFlees = 65, kDrawnBack = 101;
constexpr std::uint32_t kAttackPasses = 241;

float backed(std::uint32_t pass, std::uint32_t faster) {
	const std::uint32_t moved = std::min(pass, kDrawnBack);
	const std::uint32_t slow = std::min(moved, faster);
	return kSlow * static_cast<float>(slow) + kFast * static_cast<float>(moved - slow);
}

// Cyrus's four lists, the newest one begun: his frame, and how far he has walked.
struct Pose {
	std::uint32_t frame = 0;
	float south = 0;
};
Pose cyrus(const script::LegendRun &run, const LegendClock &clock, const LegendWalks &walks) {
	constexpr std::uint8_t kStands = 6, kTurns = 5, kWalks = 1, kSlides = 9;
	constexpr std::uint32_t kStandRepeats = 4, kWalkRepeats = 2, kStood = kStandRepeats * kLegendWalkFrames * kEntryPasses;
	constexpr std::uint32_t kWalked = kWalkRepeats * kLegendWalkFrames * kEntryPasses;
	const auto gone = [=](std::uint32_t pass) {
		const std::uint32_t moving = std::min(pass, kWalked);
		return moving > kEntryPasses ? kSlow * static_cast<float>(moving - kEntryPasses) : 0.0f;
	};
	if (const auto slides = since(clock, run, kHoleOpens, (kGiratinaTurns + kCyrusSlides) * kPass)) {
		return {walked(walks, kSlides, *slides, kWalkRepeats), gone(kWalked) + gone(*slides)};
	}
	if (const auto steps = since(clock, run, kHoleOpens, (kHoleOpen + kCyrusWalks) * kPass)) {
		return {walked(walks, kWalks, *steps, kWalkRepeats), gone(*steps)};
	}
	if (const auto turns = since(clock, run, kEighthLine)) {
		return {*turns < kStood ? walked(walks, kStands, *turns, kStandRepeats)
								: walked(walks, kTurns, *turns - kStood, kStandRepeats)};
	}
	if (const auto stands = since(clock, run, kPan, kPrintsPan)) {
		return {walked(walks, kStands, *stands, kStandRepeats)};
	}
	return {walked(walks, kBackMode, 0, 1)};
}

void giratina(LegendShot &shot, const script::LegendRun &run, const LegendClock &clock) {
	const std::uint32_t idle = since(clock, run, kReturn).value_or(0);
	const auto show = [&](LegendRole role, float y, std::uint32_t pass, bool looping) {
		LegendShown out = stand(role, {0, y, 0});
		out.frames = {pass, idle};
		out.loops = {looping, true};
		shot.shown.push_back(out);
	};
	const auto opening = since(clock, run, kHoleOpens);
	if (!opening || *opening < kHoleOpen) {
		return;
	}
	if (*opening < kGiratinaRises) {
		shot.shown.push_back(once(LegendRole::FirstHole, {}, *opening - kHoleOpen));
		return;
	}
	shot.shown.push_back(stand(LegendRole::Hole));
	const auto tenth = since(clock, run, kTenthLine), roars = since(clock, run, kNinthLine);
	const bool tenthOver = run.part > kTenthLine || (run.part == kTenthLine && run.over);
	const bool ninthOver = run.part > kNinthLine || (run.part == kNinthLine && run.over);
	if (tenthOver && tenth) {
		show(LegendRole::Attacking, 0, *tenth, false);
	} else if (run.part == kTenthLine && tenth) {
		show(LegendRole::Hovering, 0, *tenth, true);
	} else if (ninthOver && roars) {
		show(LegendRole::Roaring, 0, *roars, false);
	} else if (*opening >= kGiratinaTurns) {
		const std::uint32_t up = *opening - kGiratinaTurns;
		show(LegendRole::Risen, std::min(0.0f, kHalfway + kRise * static_cast<float>(up)), up, true);
	} else {
		const std::uint32_t up = *opening - kGiratinaRises;
		show(LegendRole::Rising, std::min(kHalfway, kDeep + kRise * static_cast<float>(up)), up, false);
	}
}

void pillarsAgain(LegendShot &shot, const script::LegendRun &run, const LegendClock &clock, const LegendWalks &walks) {
	const auto tilting = since(clock, run, kReturn, kSecondMove), panning = since(clock, run, kPan);
	const auto opening = since(clock, run, kHoleOpens);
	shot.camera = cameraOf(kPillarLens, kPitchStep * static_cast<float>(std::min(tilting.value_or(0), kMove)));
	shot.target = {shaken(kStillPass), 0,
				   kCloserZ + kPanZ * share(panning.value_or(0), kMove) +
					   kPanBackZ * share(opening.value_or(0), kPanBack)};
	const auto turned = since(clock, run, kHoleOpens, kGiratinaTurns * kPass);
	const std::uint32_t broken = turned.value_or(0);
	shot.shown = {stand(LegendRole::Floor), once(LegendRole::Pillars, {}, broken)};
	const auto roars = since(clock, run, kNinthLine);
	const bool ninthOver = run.part > kNinthLine || (run.part == kNinthLine && run.over);
	if (run.part < kTenthLine) {
		shot.shown.push_back(once(LegendRole::Rocks, {}, ninthOver ? roars.value_or(0) : 0));
	}
	LegendShown chain = once(LegendRole::Chain, {}, broken);
	chain.loops[1] = true;
	shot.shown.push_back(chain);
	giratina(shot, run, clock);

	const std::uint32_t idle = since(clock, run, kReturn).value_or(0);
	Point dialga = kDialgaAt, palkia = kPalkiaAt, south = kCyrusAt;
	dialga[2] -= backed(broken, kDialgaFlees);
	palkia[2] -= backed(broken, kPalkiaFlees);
	const Pose him = cyrus(run, clock, walks);
	south[2] += him.south;
	for (const auto &[role, at] : {std::pair{LegendRole::Dialga, dialga}, std::pair{LegendRole::Palkia, palkia}}) {
		LegendShown out = stand(role, at);
		out.frames[0] = idle / 2;
		out.loops[0] = true;
		shot.shown.push_back(out);
	}
	shot.shown.push_back(once(LegendRole::Player, kPlayerAt, walked(walks, kBackMode, 0, 1)));
	shot.shown.push_back(once(LegendRole::Cyrus, south, him.frame));
	shadow(shot, dialga, false);
	shadow(shot, palkia, false);
	shadow(shot, kPlayerAt, true);
	shadow(shot, south, true);

	if (run.part == kReturn) {
		shot.white = 1 - share(run.frame, kReturnLit);
	}
	const auto dimming = since(clock, run, kSeventhLine, kDims);
	if (dimming && (run.part > kSeventhLine || run.over)) {
		shot.black = std::min(kDimmest, static_cast<float>(*dimming / kDimEvery + 1)) / kLevels;
	}
	if (run.part == kEnd || (run.part == kAttack && run.frame / kPass >= kAttackPasses)) {
		shot.black = 1;
	}
}

// A sound on a frame of a part (the game's counters, two frames each).
struct Cue {
	Part part;
	std::uint32_t frame;
	std::uint16_t sound;
	std::int8_t pan = 0;
};
constexpr std::int8_t kLeft = -70, kRight = 70;
constexpr std::uint32_t passes(std::uint32_t n) { return n * kPass; }
constexpr std::array kCues{
	Cue{kGlows, passes(80), 0x6D2, kLeft},   Cue{kGlows, passes(135), 0x6D2, kRight},
	Cue{kGlows, passes(165), 0x6D3, kLeft},  Cue{kGlows, passes(220), 0x6D3, kRight},
	Cue{kGlows, passes(284), 0x6D5},         Cue{kGlows, passes(310), 0x6D4},
	Cue{kGlows, passes(338), 0x6D5},         Cue{kGlows, passes(375), 0x6D4},
	Cue{kGlows, passes(406), 0x6D5},         Cue{kGlows, passes(432), 0x6D4},
	Cue{kGlows, passes(470), 0x6D6, kLeft},  Cue{kGlows, passes(520), 0x6D6, kRight},
	Cue{kDialgaComes, 0, 0x6D7, kLeft},      Cue{kPalkiaComes, 0, 0x6D7, kRight},
	Cue{kLakeFirst, passes(101), 0x5C7},     Cue{kLakeSecond, passes(20), 0x5C7},     Cue{kLakeThird, passes(19), 0x5C7},
	Cue{kHoleOpens, passes(kHoleOpen + 15), 0x5C5},  Cue{kHoleOpens, passes(kHoleOpen + 45), 0x5C5},
	Cue{kHoleOpens, passes(kHoleOpen + 75), 0x5C5},  Cue{kHoleOpens, passes(kHoleOpen + 95), 0x5C5},
	Cue{kHoleOpens, passes(kHoleOpen + 115), 0x5C5}, Cue{kHoleOpens, passes(kHoleOpen + 130), 0x5C5},
	Cue{kHoleOpens, passes(kHoleOpen + 145), 0x5C5}, Cue{kHoleOpens, passes(kGiratinaTurns + 1), 0x5C6},
};

}  // namespace

const LegendActor &actorOf(LegendRole role) { return kActors.at(static_cast<std::size_t>(role)); }

void follow(LegendClock &clock, const script::LegendRun &run) {
	const bool same = clock.seen && clock.part == run.part && clock.over == run.over && clock.frame <= run.frame;
	clock.now += same ? run.frame - clock.frame : 1;
	if (!same) {
		clock.began.at(run.part) = clock.now - std::min(clock.now, run.frame);
		clock.seen = true;
	}
	clock.part = run.part;
	clock.over = run.over;
	clock.frame = run.frame;
}

rom::Result<LegendWalks> readLegendWalks(const rom::Image &image) {
	constexpr std::size_t kWord = 4, kRow = kWord * (kLegendWalkFrames + 1);
	auto code = rom::codeAt(image, kLegendWalkTable, kRow * kLegendWalks);
	if (!code) {
		return std::unexpected(code.error());
	}
	LegendWalks out{};
	for (std::size_t mode = 0; mode < out.size(); ++mode) {
		for (std::size_t k = 0; k < kLegendWalkFrames; ++k) {
			out[mode][k] = rom::le32(*code, mode * kRow + k * kWord);
		}
	}
	return out;
}

LegendShot legendShot(const script::LegendRun &run, const LegendClock &clock, const LegendWalks &walks) {
	LegendShot shot;
	if (run.part == kArrival && run.frame < kPictureUp) {
		return shot;
	}
	if (run.part < kLakeBlack) {
		pillars(shot, run, clock, walks);
	} else if (run.part < kReturn) {
		lake(shot, run);
	} else {
		pillarsAgain(shot, run, clock, walks);
	}
	return shot;
}

std::vector<PannedSound> legendSounds(const script::LegendRun &run) {
	std::vector<PannedSound> out;
	for (const Cue &cue : kCues) {
		if (cue.part == run.part && cue.frame == run.frame) {
			out.push_back({cue.sound, cue.pan, {}});
		}
	}
	return out;
}

}  // namespace pt::apps
