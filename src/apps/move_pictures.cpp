#include "apps/move_pictures.h"
#include "apps/move_pictures_emitters.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace pt::apps {

namespace {

using formats::move_animation::Step;
using Vector = ParticlePlay::Vector;

// The commands played here (move-animations.md, Commands; move-pictures.md, What a script draws).
enum Command : std::uint32_t {
	kWait = 0, kTaskWait = 1, kEnd = 4, kTurnSpeed = 17, kTask = 45, kParticleWait = 50,
	kLoad = 51, kFree = 53, kDepth = 62, kShowFlat = 78, kHoldFlat = 79, kFreeFlat = 80, kPutAway = 60,
	kKeepShown = 31, kLetGo = 32,
	kShowDouble = 81, kMakeDouble = 82, kFreeDouble = 83,
	kSetWord = 12, kShowBackground = 16, kLeaveBackground = 18, kSwapWait = 19, kBackgroundWait = 20, kClearWords = 67, kBringDoll = 68,
	kPlay = 5, kPlayPanned = 22, kPlaySwept = 24, kPlayAgain = 25, kPlayLater = 26, kCry = 65, kCryWait = 66,
};
constexpr std::array<std::uint32_t, 4> kHolding{kTaskWait, kSwapWait, kBackgroundWait, kParticleWait};
// Played by the sounds' reader, or with nothing to see: the opening's copies of the Pokémon among them.
constexpr std::array<std::uint32_t, 30> kPassed{2, 3, 5, 10, 11, 13, 15, 22, 24, 25, 26, kKeepShown, kLetGo, 44, 56, 57, 58, 59, 60, 64, 71, 72, kShowDouble, kMakeDouble, kFreeDouble,
												73, 74, 75, 76, 77};  // the last five load what a 78 names again
constexpr std::array<std::uint32_t, 23> kPlayed{kBringDoll, kTurnSpeed, kSetWord, kClearWords, kShowBackground, kLeaveBackground, kSwapWait, kBackgroundWait, kWait,
												kTaskWait, kEnd, kTask, kEmitter, kKeptEmitter, kEmitterOfUser,
												kParticleWait, kLoad, kFree, kDepth, kCry, kCryWait, kShowFlat, kFreeFlat};

constexpr std::size_t kCounted = 2;	 // a task's words come after its kind and their count

enum TaskKind : std::int32_t {
	kPeck = 4, kStrain = 5, kNudge = 51, kSqueeze = 53, kSpreads = 7, kAfterImages = 8, kDrill = 9, kCircle = 10, kSwells = 11, kCall = 13, kBend = 14, kVanish = 15, kLooms = 17, kDarken = 18, kSplash = 19, kDwindle = 22, kFadesAway = 23, kQuake = 24, kTilt = 25, kFlail = 27, kMagnitude = 28, kGrowUser = 31, kMemento = 32, kBackground = 33,
	kThrow = 30, kTint = 34, kFade = 38, kSink = 67, kGrowDouble = 35, kShake = 36, kSlant = 37, kHaunt = 20, kMelt = 12, kUnseen = 56, kAside = 77, kHide = 40, kShut = 41, kStretch = 42, kStartle = 43, kWater = 44, kMud = 45, kSway = 47, kCharge = 48, kWaveOfUser = 49, kBlink = 50, kPush = 52, kSlide = 57, kMimic = 58, kLunge = 59, kRing = 60, kDriveOff = 61, kPutBack = 62,
	kTintCopy = 63, kLine = 65, kArc = 66, kShakeGround = 68, kWave = 76, kGrey = 74, kCopy = 75, kShine = 83, kOpening = 78,
};
// How many words each has at least, and which of them are calculated with.
struct KnownTask {
	std::int32_t kind;
	std::size_t words;
	std::span<const std::size_t> numbers;
};
constexpr std::array<std::size_t, 3> kBackgroundNumbers{3, 4, 5}, kSlideNumbers{2, 3, 4};
constexpr std::array<std::size_t, 2> kPushNumbers{2, 3}, kGroundNumbers{2, 3};
constexpr std::array<std::size_t, 1> kWaveNumbers{2};
constexpr std::array<std::size_t, 3> kShortTintNumbers{3, 4, 6};	 // without a hold
constexpr std::array<std::size_t, 4> kTintNumbers{3, 4, 6, 7}, kShakeNumbers{2, 3, 4, 5}, kPathNumbers{3, 4, 6, 7};
// The first of a kind that is no longer than the command is taken.
constexpr std::array<KnownTask, 62> kTasks{{{kQuake, 2, {}},
										   {kPeck, 5, {}},
										   {kDrill, 2, {}},
										   {kCall, 2, {}},
										   {kSplash, 2, {}},
										   {kMemento, 2, {}},
										   {kSway, 2, {}},
										   {kCharge, 2, {}},
										   {kMimic, 2, {}},
										   {kLunge, 3, {}},
										   {kDwindle, 3, {}},
										   {kStrain, 2, {}},
										   {kSqueeze, 7, {}},
										   {kNudge, 5, {}},
										   {kFade, 8, {}},
										   {kSink, 7, {}},
										   {kBend, 2, {}},
										   {kVanish, 2, {}},
										   {kMagnitude, 3, {}},
										   {kWaveOfUser, 3, {}},
										   {kWater, 10, {}},
										   {kMud, 10, {}},
										   {kDriveOff, 4, {}},
										   {kPutBack, 3, {}},
										   {kCircle, 5, {}},
										   {kLooms, 2, {}},
										   {kDarken, 2, {}},
										   {kThrow, 2, {}},
										   {kGrowDouble, 10, {}},
										   {kSlant, 2, {}},
										   {kHaunt, 2, {}},
										   {kMelt, 2, {}},
										   {kUnseen, 4, {}},
										   {kAside, 7, {}},
										   {kTintCopy, 8, {}},
										   {kGrey, 3, {}},
										   {kCopy, 7, {}},
										   {kShut, 2, {}},
										   {kStartle, 2, {}},
										   {kSpreads, 2, {}},
										   {kFlail, 2, {}},
										   {kGrowUser, 2, {}},
										   {kBlink, 4, {}},
										   {kAfterImages, 2, {}},
										   {kSwells, 2, {}},
										   {kFadesAway, 2, {}},
										   {kRing, 5, {}},
										   {kShakeGround, 7, kGroundNumbers},
										   {kWave, 3, kWaveNumbers},
										   {kShine, 4, {}},
										   {kHide, 4, {}},
										   {kTilt, 2, {}},
										   {kLine, 8, kPathNumbers},
										   {kArc, 8, kPathNumbers},
										   {kBackground, 7, kBackgroundNumbers},
										   {kTint, 8, kTintNumbers},
										   {kTint, 7, kShortTintNumbers},
										   {kStretch, 10, {}},
										   {kShake, 7, kShakeNumbers},
										   {kPush, 5, kPushNumbers},
										   {kSlide, 6, kSlideNumbers},
										   {kOpening, 2, {}}}};

// The HP boxes and the shadows go this many frames after the first command, the lead's among them, and are back this many after the end.
constexpr std::uint32_t kBoxesGoAfter = 2, kBoxesBackAfter = 8;

constexpr std::uint32_t kLongestEnd = 90;  // frames the last command waits for a sound (move-animations.md, Flow)

// A move's own background (move-pictures.md): which of the ten words say how it goes, and 16's and 18's second operand.
constexpr std::size_t kSpeedRight = 0, kSpeedDown = 1, kThroughWhite = 4, kFoeTurnsSpeed = 6, kFoeHasOwn = 7;
constexpr std::int32_t kBackgroundStill = 1, kBackgroundScrolls = 0x20001, kBackgroundStops = 0x40001;

bool knownBackground(const Step &step) {
	const std::vector<std::int32_t> &o = step.operands;
	if (o.size() < 2) {
		return false;
	}
	if (step.command == kTurnSpeed) {
		return o.size() == 2 && (o[0] == 0 || o[0] == 1) && within(o[1], kMostNumber);	// right or down
	}
	if (step.command == kSetWord) {
		return o[0] >= 0 && o[0] < static_cast<std::int32_t>(MovePictures::kWords) && within(o[1], kMostNumber);
	}
	return o[0] >= 0 && o[0] < static_cast<std::int32_t>(kMoveBackgrounds) &&
		   (o[1] == kBackgroundStill || o[1] == (step.command == kShowBackground ? kBackgroundScrolls : kBackgroundStops));
}

bool hasTask(std::span<const Step> script, std::int32_t kind) {
	return std::ranges::any_of(script, [&](const Step &s) { return s.command == kTask && !s.operands.empty() && s.operands[0] == kind; });
}

// 81 to 83 with what the moves of these tasks give them: 82's Pokémon is the user (2) or the target (3). 81 puts a 75's
// copy away, and a 17 has other numbers of its own.
bool knownDouble(std::span<const Step> script, const Step &step) {
	const std::vector<std::int32_t> &o = step.operands;
	using Words = std::vector<std::int32_t>;
	if (step.command == kShowDouble && hasTask(script, kFade)) {
		return o == Words{0, 0} || o == Words{0, 1} || o == Words{4, 0} || o == Words{4, 1};
	}
	if ((step.command == kMakeDouble && o == Words{1, 1, 0}) || (step.command == kFreeDouble && o == Words{1} && hasTask(script, kHaunt))) {
		return hasTask(script, kHaunt);
	}
	if (step.command == kShowDouble && (o == Words{0, 0} || o == Words{1, 0})) {
		return hasTask(script, kCopy);
	}
	if ((step.command == kMakeDouble && o == Words{2, 1, 1}) || (step.command == kFreeDouble && o == Words{1} && hasTask(script, kLooms))) {
		return hasTask(script, kLooms);
	}
	if ((step.command == kMakeDouble && (o == Words{2, 1, 2} || o == Words{3, 1, 3})) || (step.command == kFreeDouble && o == Words{1})) {
		return hasTask(script, kMemento);
	}
	return step.command == kShowDouble	 ? o == std::vector<std::int32_t>{4, 0}
		   : step.command == kMakeDouble ? o.size() == 3 && (o[0] == 2 || o[0] == 3) && o[1] == 0 && o[2] == 4
										 : o == std::vector<std::int32_t>{0};
}

// 78's words: the slot, the kind, its files; then the tiles and the colours again, two zeros and the kind's own.
constexpr std::size_t kFlatWords = 6;
bool knownFlat(const Step &step) {
	const std::vector<std::int32_t> &o = step.operands;
	const bool held = step.command == kHoldFlat;  // task 49's, twice, and one is seen
	return o.size() >= kFlatWords && o[0] == 0 && (held ? o[1] == 0 || o[1] == 1 : flatKindOf(o[1]).has_value()) &&
		   std::ranges::all_of(std::span(o).subspan(2, 4), [](std::int32_t n) { return n >= 0 && n <= std::numeric_limits<std::uint16_t>::max(); });
}
FlatFiles flatFiles(std::span<const std::int32_t> o) {
	const auto at = [&](std::size_t n) { return static_cast<std::uint16_t>(o[n]); };
	return {at(2), at(3), at(4), at(5)};
}

// 62 SLOT 0: the moves give no other word.
bool knownDepth(const Step &step) { return step.operands.size() == 2 && step.operands[1] == 0; }

// 27 with more than a 0: the target goes to the side and back, as Flail alone has it.
constexpr std::array<std::int32_t, 7> kFlailsHit{kFlail, 5, 1, 2, 0, 0, 5};

// 42's words: who, 100, the width's share, 100, the height's share, 100, times | hold << 16, passes out | back << 16.
constexpr std::int32_t kWholeShare = 100, kLowHalf = 0xFFFF, kHalfBits = 16;
constexpr std::size_t kTintHold = 7;  // the tint's word that its short form is without

bool knownStretch(std::span<const std::int32_t> o) {
	const auto passes = [](std::int32_t n) { return n >= 1 && n <= kMostNumber; };
	const auto share = [](std::int32_t n) { return n >= 0 && n <= kMostNumber; };
	return o[3] == kWholeShare && o[5] == kWholeShare && o[7] == kWholeShare && share(o[4]) && share(o[6]) &&
		   (o[8] & kLowHalf) == 1 && share(o[8] >> kHalfBits) && passes(o[9] & kLowHalf) && passes(o[9] >> kHalfBits);
}

// 65's and 66's words: the kept emitter, dots right and up added to the end, 0, the passes, the arc's height (65 has one
// too and goes straight). Then 66 may have a 1, from the target to the user; and 65 a 0 and the passes of the way it does,
// the one it stops before | the first << 16, a stop of 0 for all.
constexpr std::size_t kPathWords = 8, kPathWay = 8, kPathPart = 9;
constexpr std::array<std::int32_t, 11> kWaves{kLine, 9, 0, 0, 0, 0, 19, 64, 0, 0, 1};	// Psywave's
PathShape pathPart(std::span<const std::int32_t> o) {
	PathShape out{.passes = o[6], .height = o[0] == kArc ? o[7] : 0, .last = o[6]};
	if (std::ranges::equal(o, kWaves)) {
		constexpr std::int32_t kLongest = 256;	// more than its emitter lives
		out.waves = true;
		out.last = kLongest;
	} else if (o[0] == kLine && o.size() > kPathPart) {
		out.first = o[kPathPart] >> kHalfBits;
		out.last = (o[kPathPart] & kLowHalf) != 0 ? (o[kPathPart] & kLowHalf) - 1 : o[6];
	}
	return out;
}
bool knownPath(std::span<const std::int32_t> o) {
	if (std::ranges::equal(o, kWaves)) {
		return true;
	}
	const std::size_t longest = o[0] == kArc ? kPathWay + 1 : kPathPart + 1;
	if ((o.size() != kPathWords && o.size() != longest) || o[5] != 0 || o[6] < 1) {
		return false;
	}
	const PathShape part = pathPart(o);
	const bool stops = o[0] == kArc || o.size() != longest || (o[kPathPart] & kLowHalf) <= o[6];
	const bool way = o.size() != longest || o[kPathWay] == 0 || (o[kPathWay] == 1 && o[0] == kArc);
	return way && stops && part.first >= 0 && part.first <= part.last && part.last <= part.passes;
}

// Peck's 4, and Skull Bash's two, which begin alike.
constexpr std::array<std::int32_t, 5> kPeckWords{kPeck, 3, 65535, 63714, 2};
constexpr std::array<std::int32_t, 4> kButtWords{65535, 68265, 10, 1};
// 38's two: the user fades out, and back in. 67's: into the ground, and out of it.
constexpr std::array<std::int32_t, 8> kFadesOut{kFade, 6, 1, 16, 0, 0, 16, 8}, kFadesIn{kFade, 6, 1, 0, 16, 16, 0, 8};
constexpr std::array<std::int32_t, 7> kSinks{kSink, 5, 2, 0, 0, 8, 10}, kRises{kSink, 5, 2, 0, 0, -8, 2};
// 68 with six words, Thunder's: nothing of it is seen over the move's own background.
constexpr std::array<std::int32_t, 8> kShakesUnseen{kShakeGround, 6, 3, 0, 1, 1, 0, 1};
// 77's two: out of sight to its own side, and in from there, in ten passes.
constexpr std::array<std::int32_t, 7> kGoesOut{kAside, 5, 1, 2, 10, 0, 0}, kComesIn{kAside, 5, 0, 2, 10, 0, 0};
constexpr std::int32_t kPastTheEdge = 144;
constexpr std::int32_t kShakesAgain = 3;	 // 68's last word, in Eruption alone
bool knownPeck(std::span<const std::int32_t> o) {
	const std::size_t whole = kCounted + kButtWords.size();
	return std::ranges::equal(o, kPeckWords) || (o.size() >= whole && std::ranges::equal(o.subspan(kCounted, kButtWords.size()), kButtWords));
}

constexpr std::int32_t kOwnBackground = 2;	 // 33's word for the background the move shows

// Whether a task's words are ones its kind was seen with, past their count and their size.
bool knownWords(std::span<const std::int32_t> o) {
	const auto light = [](std::int32_t n) { return n >= 0 && n <= 16; };
	switch (o[0]) {
	case kStretch: return knownStretch(o);
	case kHide: return o[3] == 0 || o[3] == 1;
	// Across, down, 0 or 1 (the same to see), how many times, 0 for the background.
	case kBackground: return o[2] == 0 || o[2] == kOwnBackground;
	case kShakeGround: return std::ranges::equal(o, kShakesUnseen) || (o.size() == 7 && (o[4] == 0 || o[4] == 1) && o[5] >= 1 && o[5] <= kMostNumber && (o[6] == 0 || o[6] == kShakesAgain));
	case kFade: return std::ranges::equal(o, kFadesOut) || std::ranges::equal(o, kFadesIn);
	case kSink: return std::ranges::equal(o, kSinks) || std::ranges::equal(o, kRises);
	case kRing: return o[3] >= 1 && o[3] <= kMostNumber && o[4] >= 1 && o[4] <= kMostNumber;
	case kFlail: return (o.size() == 3 && o[2] == 0) || std::ranges::equal(o, kFlailsHit);
	case kCircle: return o[2] >= 1 && o[2] <= kMostNumber && o[3] >= 1 && o[3] <= kMostNumber;
	case kGrowDouble: {
		constexpr std::array<std::int32_t, 10> kHalf{kGrowDouble, 8, 0, 8, 10, 15, 10, 1, 0x90009, 0}, kFifth{kGrowDouble, 8, 1, 8, 10, 12, 10, 1, 0x90009, 0};
		return std::ranges::equal(o, kHalf) || std::ranges::equal(o, kFifth);
	}
	// A copy's (8, the target) goes from one strength to another; 2 is a 35's double, which has one.
	case kTintCopy: return o[3] == 0 && o[4] == 1 && light(o[5]) && light(o[6]) && (o[2] == 8 || (o[2] == 2 && o[5] == o[6]));
	case kDrill:
	case kCall:
	case kSplash:
	case kBend:
	case kVanish:
	case kMemento:
	case kSway:
	case kCharge:
	case kMimic: return o.size() == 2;
	case kDwindle:
	case kLunge: return o.size() == 3 && o[2] == 0;
	case kMagnitude: return o.size() == 3 && o[2] == 1;
	case kWaveOfUser: return o.size() == 3 && (o[2] == 0 || o[2] == 1);
	case kWater: return std::ranges::equal(o, std::array<std::int32_t, 10>{kWater, 8, 48, 0, 256, -6, 6, 1, 20, 45});
	case kMud: return std::ranges::equal(o, std::array<std::int32_t, 10>{kMud, 8, 49, 0, 256, -6, 6, 1, 16, 45});
	case kDriveOff: return o.size() == 4 && o[3] >= 1 && o[3] <= kMostNumber;
	case kPeck: return knownPeck(o);
	case kStrain: return std::ranges::equal(o, std::array<std::int32_t, 6>{kStrain, 4, 70, 120, 10, 5});
	case kNudge: return o[2] == 1;
	case kSqueeze: return std::ranges::equal(o, std::array<std::int32_t, 7>{kSqueeze, 5, 70, 120, 10, 5, 15});
	case kGrey: return o[2] == 0 || o[2] == 1;
	case kAside: return std::ranges::equal(o, kComesIn) || std::ranges::equal(o, kGoesOut);
	case kUnseen: return o.size() == 4 && o[2] == 0 && o[3] == 0;
	case kCopy: return o.size() == 7 && (o[2] == 0 || o[2] == 1) && o[6] >= 0 && o[6] <= 3;
	case kBlink: return o[2] >= 1 && o[2] <= kMostNumber && o[3] == 0;
	case kTilt: return o.size() == 2 || (o.size() == 3 && o[2] == 1);
	case kLine:
	case kArc: return knownPath(o);
	default: return true;
	}
}

bool knownTask(const Step &step) {
	if (step.operands.size() < 2) {
		return false;
	}
	const auto task = std::ranges::find_if(
		kTasks, [&](const KnownTask &t) { return t.kind == step.operands[0] && step.operands.size() >= t.words; });
	return task != kTasks.end() && knownWords(step.operands) &&
		   std::ranges::all_of(task->numbers, [&](std::size_t n) { return within(step.operands[n], kMostNumber); });
}

}  // namespace

std::vector<std::uint32_t> MovePictures::filesOf(std::span<const Step> script) {
	std::vector<std::uint32_t> out;
	for (const Step &step : script) {
		if (step.command == kLoad && step.operands.size() == 2) {
			out.push_back(static_cast<std::uint32_t>(step.operands[1]));
		}
	}
	return out;
}

std::vector<std::int32_t> MovePictures::backgroundsOf(std::span<const Step> script) {
	std::vector<std::int32_t> out;
	for (const Step &step : script) {
		const std::vector<std::int32_t> &o = step.operands;
		const bool water = step.command == kTask && o.size() > kCounted && (o[0] == kWater || o[0] == kMud);
		if (water || (step.command == kShowBackground && !o.empty())) {
			if (const std::int32_t number = o[water ? kCounted : 0]; !std::ranges::contains(out, number)) {
				out.push_back(number);
			}
		}
	}
	return out;
}

std::vector<FlatFiles> MovePictures::flatsOf(std::span<const Step> script) {
	std::vector<FlatFiles> out;
	for (const Step &step : script) {
		if ((step.command == kShowFlat || step.command == kHoldFlat) && knownFlat(step)) {
			out.push_back(flatFiles(step.operands));
		}
	}
	return out;
}

bool MovePictures::shines(std::span<const Step> script) {
	return std::ranges::any_of(script, [](const Step &s) { return s.command == kTask && !s.operands.empty() && s.operands[0] == kShine; });
}

bool MovePictures::whole(std::span<const Step> script) {
	for (std::size_t n = 0; n < script.size(); ++n) {
		const Step &step = script[n];
		if (step.command >= kShowDouble && step.command <= kFreeDouble && !knownDouble(script, step)) {
			return false;
		}
		if ((step.command == kKeepShown || step.command == kLetGo) && !hasTask(script, kSlant) && !hasTask(script, kHaunt) && !hasTask(script, kMelt)) {
			return false;
		}
		if (step.command == kHoldFlat && (!hasTask(script, kWaveOfUser) || !knownFlat(step))) {
			return false;
		}
		if (step.command == kTask && !step.operands.empty() && step.operands[0] == kWaveOfUser && !std::ranges::contains(script, kHoldFlat, &Step::command)) {
			return false;
		}
		if (step.command == kHoldFlat || step.command == kBlock || std::ranges::contains(kPassed, step.command)) {
			continue;
		}
		if (step.command == kCry && step.operands.empty()) {
			return false;
		}
		if (step.command == kWait && (step.operands.empty() || !within(step.operands[0], kMostNumber))) {
			return false;
		}
		if ((step.command == kTurnSpeed || step.command == kSetWord || step.command == kShowBackground || step.command == kLeaveBackground) && !knownBackground(step)) {
			return false;
		}
		if (!std::ranges::contains(kPlayed, step.command) || (step.command == kShowFlat && !knownFlat(step)) || (step.command == kDepth && !knownDepth(step)) || (step.command == kTask && !knownTask(step)) ||
			(std::ranges::contains(kEmitters, step.command) && !knownEmitter(script, n))) {
			return false;
		}
	}
	return true;
}

MovePictures::MovePictures(std::vector<Step> script, Files files, MoveUse use)
	: script_(std::move(script)), files_(std::move(files)), use_(use) {
	if (use_.away || use_.goes) {
		hidden_[use_.attacker % kBattlers] = use_.away;
	}
	if (std::ranges::any_of(script_, [](const Step &s) { return s.command == kTask && std::ranges::equal(s.operands, kComesIn); })) {
		slid_[use_.attacker % kBattlers][0] = foes(use_.attacker) ? kPastTheEdge : -kPastTheEdge;
	}
}

std::vector<formats::move_animation::PictureWait> MovePictures::waitsOf(const std::vector<Step> &script, const Files &files) {
	MovePictures play(script, files, {});
	std::map<std::size_t, std::uint16_t> held;	// by the step it stands at: a loop comes to a word more than once
	for (std::uint32_t frame = 0; !play.ended_; ++frame) {
		if (frame >= kLongest) {
			return {};
		}
		play.frame();
		const bool waits = play.at_ < script.size() && play.waits_ == 0 &&
						   std::ranges::contains(kHolding, script[play.at_].command);
		if (waits && !play.ended_) {
			++held[play.at_];
		}
	}
	std::map<std::uint16_t, std::uint16_t> byWord;
	for (const auto &[step, frames] : held) {
		auto &most = byWord[script[step].word];
		most = std::max(most, frames);
	}
	std::vector<formats::move_animation::PictureWait> out;
	for (const auto &[word, frames] : byWord) {
		out.push_back({word, frames});
	}
	return out;
}

std::uint32_t MovePictures::leadOf(std::span<const Step> script) {
	const auto opens = [](const Step &s) { return s.command == kTask && !s.operands.empty() && s.operands[0] == kOpening; };
	constexpr std::array<std::uint32_t, 7> kOfOpening{kTaskWait, kLoad, 56, 57, 58, 59, kPutAway};
	const auto first = std::ranges::find_if_not(script, [&](const Step &s) { return opens(s) || std::ranges::contains(kOfOpening, s.command); });
	const auto openings = static_cast<std::uint32_t>(std::count_if(script.begin(), first, opens));
	return openings != 0 ? kLead * openings : hasTask(script, kOpening) ? kLead : kShortLead;
}

bool MovePictures::showsStage() const { return frames_ >= kBoxesGoAfter && (!ended_ || sinceEnd_ < kBoxesBackAfter); }
bool MovePictures::hidesHpBoxes() const { return !use_.keepsHpBoxes && showsStage(); }
bool MovePictures::hidesShadows() const { return use_.noShadows && showsStage(); }

void MovePictures::frame() {
	if (frames_++ < use_.lead) {
		return;
	}
	sinceEnd_ += ended_ ? 1 : 0;
	if (!odd_) {
		tick();
	}
	odd_ = !odd_;
}

void MovePictures::tick() {
	for (auto &[slot, play] : slots_) {
		play.step();
	}
	for (Freed &f : freed_) {
		f.play.step();
		--f.steps;
	}
	std::erase_if(freed_, [](const Freed &f) { return f.steps <= 0; });
	std::erase_if(hides_, [&](Hide &h) {
		for (std::size_t b = 0; h.waits == 0 && b < kBattlers; ++b) {
			hidden_[b] = (h.who >> b & 1) != 0 ? h.hidden : hidden_[b];
		}
		return --h.waits < 0;
	});
	ringed_ = ringNext_;
	grey_ = greyNext_;
	doubles_.pass();
	copies_.pass();
	flat_.pass();
	if (flat_.user().gone) {
		hidden_[use_.attacker % kBattlers] = true;
	}
	water_.pass();
	if (ended_) {
		return;
	}
	background_.pass();
	std::erase_if(tasks_, [&](Task &task) { return std::visit([&](auto &t) { return pass(t); }, task); });
	if (waits_ > 0) {
		--waits_;
	}
	cryTicks_ -= cryTicks_ > 0 ? 1 : 0;
	if (waits_ == 0) {
		run();
	}
}

void MovePictures::run() {
	while (at_ < script_.size()) {
		const Step &step = script_[at_];
		if (held(step)) {
			return;
		}
		switch (step.command) {
		case kLoad:
			if (const auto file = files_.find(static_cast<std::uint32_t>(step.operands[1])); file != files_.end() && file->second) {
				slots_.insert_or_assign(step.operands[0], ParticlePlay(*file->second));
			}
			break;
		case kFree:
			if (auto freed = slots_.extract(step.operands[0]); !freed.empty()) {
				freed_.push_back({std::move(freed.mapped())});
			}
			break;
		case kBringDoll: doll_ = true; break;
		case kDepth:
			if (const auto slot = slots_.find(step.operands[0]); slot != slots_.end()) {
				slot->second.deepen();
			}
			break;
		case kEmitter:
		case kKeptEmitter:
		case kEmitterOfUser: startEmitter(at_); break;
		case kTask: startTask(step.operands); break;
		case kShowFlat: startFlat(*flatKindOf(step.operands[1]), step.operands); break;  // whole() saw it
		case kFreeFlat: flat_.stop(); break;
		case kTurnSpeed: background_.speed(static_cast<std::size_t>(step.operands[0]), step.operands[1] * scrollsBack()); break;
		case kShowDouble:
		case kPutAway:
			if (!step.operands.empty()) {
				copies_.putAway(step.operands[0]);
			}
			break;
		case kClearWords: words_ = {}; break;
		case kSetWord: words_[static_cast<std::size_t>(step.operands[0])] = step.operands[1]; break;
		case kShowBackground: showBackground(step.operands); break;
		case kLeaveBackground: background_.leave(words_[kThroughWhite] != 0); break;
		case kWait: waits_ = std::max(step.operands[0], 0) + 2; break;
		case kCry: cryTicks_ = cryHold(use_.cryFrames, static_cast<std::uint8_t>(step.operands[0])) / kTickFrames; break;
		default: startSound(step); break;
		}
		++at_;
		if (waits_ > 0) {
			return;
		}
	}
	ended_ = true;
}

// The pans and the numbers are the sounds' reader's (soundsOf); here only when the last one is over.
void MovePictures::startSound(const Step &step) {
	const std::vector<std::int32_t> &o = step.operands;
	double later = 0;
	if (step.command == kPlayAgain && o.size() >= 4) {
		later = (1 + (std::max(o[3], 1) - 1.0) * (o[2] + 1.0)) * kTickFrames;
	} else if (step.command == kPlayLater && o.size() >= 3) {
		later = (o[2] + 1.0) * kTickFrames;
	} else if (step.command != kPlay && step.command != kPlayPanned && step.command != kPlaySwept) {
		return;
	}
	if (use_.sounds && !o.empty()) {
		soundsOver_ = std::max(soundsOver_, frames_ + later + use_.sounds(static_cast<std::uint16_t>(o[0])));
	}
}

bool MovePictures::held(const Step &step) {
	if (step.command == kBackgroundWait) {
		return background_.busy();
	}
	if (step.command == kSwapWait) {
		return background_.leadsToSwap();
	}
	if (step.command == kTaskWait) {
		return tasksBusy();
	}
	if (step.command == kCryWait) {
		return cryTicks_ > 0;
	}
	if (step.command == kEnd) {
		atEnd_ = atEnd_.value_or(frames_);
		if (soundsOver_ > frames_ && frames_ - *atEnd_ < kLongestEnd) {
			return true;
		}
	}
	if (step.command == kParticleWait || step.command == kEnd) {
		return std::ranges::any_of(slots_, [](const auto &s) { return s.second.plays(); }) || (step.command == kEnd && tasksBusy());
	}
	return false;
}

std::int32_t MovePictures::scrollsBack() const { return foes(use_.attacker) && words_[kFoeTurnsSpeed] != 0 ? -1 : 1; }

void MovePictures::showBackground(std::span<const std::int32_t> o) {
	const bool foe = foes(use_.attacker);
	const std::int32_t way = o[1] != kBackgroundScrolls ? 0 : scrollsBack();
	const auto found = use_.backgrounds.find(o[0]);
	background_.show(found != use_.backgrounds.end() ? found->second[foe && words_[kFoeHasOwn] != 0 ? 1 : 0] : nullptr,
					 {words_[kSpeedRight] * way, words_[kSpeedDown] * way}, words_[kThroughWhite] != 0);
}

void MovePictures::startTask(std::span<const std::int32_t> o) {
	words_ = {};
	for (std::size_t k = 0; k < kWords && kCounted + k < o.size(); ++k) {
		words_[k] = std::clamp(o[kCounted + k], -kMostNumber, kMostNumber);	 // as 12's are
	}
	const auto who = [&](std::size_t n) { return whoOf(static_cast<std::uint32_t>(o[n])); };
	switch (o[0]) {
	case kShake: tasks_.push_back(Shake{.x = o[2], .y = o[3], .gap = o[4], .times = o[5], .who = who(6)}); break;
	case kSlide: {
		const std::int32_t way = foes(use_.attacker) ? -1 : 1;	// a foe goes the other way on both axes
		tasks_.push_back(Slide{.passes = std::max(o[2], 1), .who = who(5), .x = o[3] * way, .y = o[4] * way, .from = slid_});
		break;
	}
	case kPush:
		tasks_.push_back(Slide{.passes = std::max(o[2], 1), .who = who(4), .x = o[3], .from = slid_, .bySide = true});
		break;
	case kNudge: tasks_.push_back(Nudging{.who = who(4), .x = o[3]}); break;
	case kDriveOff: {
		tasks_.push_back(Slide{.passes = o[3], .who = who(2), .x = -kPastTheEdge, .from = slid_, .bySide = true, .inParts = true});
		break;
	}
	case kPutBack:
		for (std::size_t b = 0; b < kBattlers; ++b) {
			slid_[b] = (who(2) >> b & 1) != 0 ? std::array{0, 0} : slid_[b];
		}
		break;
	case kStretch:
		tasks_.push_back(Stretch{.who = who(2),
								 .to = {kFullStretch * o[4] / kWholeShare, kFullStretch * o[6] / kWholeShare},
								 .out = o[9] & kLowHalf, .hold = o[8] >> kHalfBits, .back = o[9] >> kHalfBits});
		break;
	case kTint:
		tasks_.push_back(Fade{.who = who(2), .gap = o[3], .to = o[6], .hold = o.size() > kTintHold ? o[kTintHold] : 0, .times = o[4],
							  .colour = static_cast<std::uint16_t>(o[5]), .returns = true, .waits = kSlowLead});
		break;
	case kBackground:
		tasks_.push_back(Fade{.gap = o[3], .from = o[4], .to = o[5], .colour = static_cast<std::uint16_t>(o[6]), .overOwn = o[2] == kOwnBackground, .at = o[4], .waits = o[2] == kOwnBackground ? kOwnLead : 0});
		break;
	case kFlail: {
		const bool hit = o.size() > 3;	// the target is, and goes to the side
		tasks_.push_back(Flailing{.battler = (hit ? use_.target : use_.attacker) % kBattlers, .hit = hit});
		break;
	}
	case kCircle: tasks_.push_back(Circling{.who = who(4), .turns = o[2], .passes = o[3]}); break;
	case kPeck:
		if (std::ranges::equal(o, kPeckWords)) {
			pose(PoseKind::Pecked, use_.target);
		} else {
			pose(PoseKind::Butts, use_.attacker);
		}
		break;
	case kStrain: pose(PoseKind::Strains, use_.attacker); break;
	case kSqueeze: pose(PoseKind::Squeezes, use_.attacker); break;
	case kBend: pose(PoseKind::Bends, use_.attacker); break;
	case kVanish: pose(PoseKind::Vanishes, use_.attacker); break;
	case kDrill: pose(PoseKind::Drills, use_.attacker); break;
	case kCall: pose(PoseKind::Calls, use_.attacker); break;
	case kSplash: pose(PoseKind::Splashes, use_.attacker); break;
	case kSway: pose(PoseKind::Sways, use_.attacker); break;
	case kCharge:
		pose(PoseKind::Charges, use_.attacker);
		pose(PoseKind::Charged, use_.target);
		break;
	case kMemento: doubles_.start(DoubleKind::Leaves, use_.attacker, use_.target); break;
	case kMagnitude: startMagnitude(); break;
	case kWaveOfUser:  // whole() saw a 79
		startFlat(FlatKind::Wave, std::ranges::find(script_, kHoldFlat, &Step::command)->operands);
		break;
	case kWater: startWater(WaterKind::Surf, o[2]); break;
	case kMud: startWater(WaterKind::Mud, o[2]); break;
	case kDwindle: doubles_.start(DoubleKind::Dwindles, use_.attacker); break;
	case kLunge: doubles_.start(DoubleKind::Lunges, use_.attacker); break;
	case kLooms: doubles_.start(DoubleKind::Looms, use_.attacker); break;
	case kDarken: tasks_.push_back(Darkening{.battler = use_.target % kBattlers}); break;
	case kThrow: tasks_.push_back(Throwing{}); break;
	case kGrowDouble: doubles_.start(o[2] == 0 ? DoubleKind::GrowsByHalf : DoubleKind::GrowsByFifth, o[2] == 0 ? use_.attacker : use_.target); break;
	case kSlant: copies_.slant(use_.target); break;
	case kMelt: copies_.melt(use_.attacker); break;
	case kUnseen: break;  // nothing of it is seen
	case kAside: tasks_.push_back(Slide{.passes = o[4], .who = who(3), .x = o[2] == 1 ? -kPastTheEdge : kPastTheEdge, .from = slid_, .bySide = true, .inParts = true}); break;
	case kHaunt: {
		constexpr std::int32_t kHalfFrame = 40;
		copies_.haunt(use_.target, use_.middles[use_.target % kBattlers][1] - kHalfFrame);
		break;
	}
	case kTintCopy:
		if (o[2] == 2) {
			doubles_.tint({static_cast<std::uint16_t>(o[7]), static_cast<std::uint8_t>(o[6])});
		} else {
			copies_.tint(who(2), o[5], o[6], static_cast<std::uint16_t>(o[7]));
		}
		break;
	case kGrey: greyNext_ = o[2] == 1; break;
	case kCopy: {
		const auto battler = static_cast<std::uint8_t>((o[6] % 2 == 0 ? use_.attacker : use_.target) ^ (o[6] & 2));
		if (use_.doubles || o[6] < 2) {
			copies_.show(o[2], battler);
		}
		break;
	}
	case kGrowUser: tasks_.push_back(Growing{.battler = use_.attacker % kBattlers}); break;
	case kShut: tasks_.push_back(Shutting{}); break;
	case kStartle: tasks_.push_back(Startled{.battler = use_.target % kBattlers}); break;
	case kBlink: tasks_.push_back(Blinking{.battler = use_.attacker % kBattlers, .times = o[2]}); break;
	case kSpreads: doubles_.start(DoubleKind::Spreads, use_.attacker); break;
	case kTilt: {
		const bool other = o.size() > 2;  // the target
		tasks_.push_back(Tilting{.battler = (other ? use_.target : use_.attacker) % kBattlers, .side = foes(use_.attacker) ? -1 : 1});
		break;
	}
	case kHide:
		hides_.push_back({.who = who(2), .hidden = o[3] == 1});
		break;
	case kAfterImages: doubles_.start(DoubleKind::AfterImages, use_.attacker); break;
	case kSwells: doubles_.start(DoubleKind::Swells, use_.target); break;
	case kFadesAway: doubles_.start(DoubleKind::FadesAway, use_.attacker); break;
	case kQuake: tasks_.push_back(Quaking{}); break;
	case kRing: tasks_.push_back(Ringing{.who = who(2), .turns = o[3], .passes = o[4]}); break;
	case kFade: doubles_.start(o[3] == 0 ? DoubleKind::FadesIn : DoubleKind::FadesOut, use_.attacker); break;
	case kSink: tasks_.push_back(Sinking{.battler = use_.attacker % kBattlers, .gap = o[6], .rises = o[5] < 0}); break;
	case kShakeGround:
		if (std::ranges::equal(o, kShakesUnseen)) {
			break;
		}
		background_.shake({o[2], o[3]}, o[5], o[6]);
		tasks_.push_back(GroundShake{});
		break;
	case kShine:
		shinePass_ = 0;
		tasks_.push_back(Shining{});
		break;
	case kWave:
		background_.wave(o[2]);
		tasks_.push_back(Wave{});
		break;
	case kLine:
	case kArc: startPath(o); break;
	default: break;	 // the opening and Mimic's copy: nothing to see
	}
}

void MovePictures::startWater(WaterKind kind, std::int32_t background) {
	const auto found = use_.backgrounds.find(background);
	const bool foe = foes(use_.attacker);
	water_.start(kind, foe, found != use_.backgrounds.end() ? found->second[foe ? 1 : 0] : nullptr);
}

// As far as its number less two, all the Pokémon one way and the ground the other, and that up and down too from 5 on.
void MovePictures::startMagnitude() {
	constexpr std::int32_t kLess = 2, kTimes = 10, kGap = 1;
	const std::int32_t across = std::max(use_.told - kLess, 0), down = std::max(across - kLess, 0);
	tasks_.push_back(Shake{.x = across, .gap = kGap, .times = kTimes, .who = use_.doubles ? 0xFu : 0x3u});
	background_.shake({across, down}, kTimes);
	tasks_.push_back(GroundShake{});
}

void MovePictures::startFlat(FlatKind kind, std::span<const std::int32_t> o) {
	const auto art = use_.flats.find(flatFiles(o));
	flat_.start(kind, {use_.middles[use_.attacker % kBattlers], use_.middles[use_.target % kBattlers], foes(use_.attacker)},
				art != use_.flats.end() ? art->second : nullptr);
}

// From the user's place to the target's in whole dots; a foe's user has what is added to the end the other way.
void MovePictures::startPath(std::span<const std::int32_t> o) {
	const bool back = o[0] == kArc && o.size() > kPathWay && o[kPathWay] == 1;
	const Vector from = placeOf(back ? use_.target : use_.attacker), to = placeOf(back ? use_.attacker : use_.target);
	const std::int32_t side = foes(use_.attacker) ? -1 : 1;
	constexpr std::int32_t kUnitsADot = 172;
	PathShape shape = pathPart(o);
	for (std::size_t k = 0; k < shape.from.size(); ++k) {
		shape.from[k] = from[k] / kUnitsADot;
		shape.to[k] = to[k] / kUnitsADot + side * o[3 + k];
	}
	const std::int32_t last = std::min(shape.last, shape.passes);
	tasks_.push_back(Travel{.passes = last - shape.first + (last < shape.passes ? 1 : 0)});
	if (const auto kept = kept_.find(o[2]); kept != kept_.end()) {
		if (const auto slot = slots_.find(kept->second.slot); slot != slots_.end()) {
			slot->second.follow(kept->second.id, emitterPath(shape));
		}
	}
}

void MovePictures::draw(formats::Image &out) const {
	for (const Freed &f : freed_) {
		drawParticles(out, f.play);
	}
	for (const auto &[slot, play] : slots_) {
		drawParticles(out, play);
	}
}

}  // namespace pt::apps
