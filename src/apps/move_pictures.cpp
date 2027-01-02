#include "apps/move_pictures.h"

#include <algorithm>
#include <utility>

namespace pt::apps {

namespace {

using formats::move_animation::Step;
using Vector = ParticlePlay::Vector;

// The commands played here (move-animations.md, Commands; move-pictures.md, What a script draws).
enum Command : std::uint32_t {
	kWait = 0, kTaskWait = 1, kEnd = 4, kTask = 45, kEmitter = 46, kKeptEmitter = 47, kParticleWait = 50, kLoad = 51, kFree = 53, kBlock = 55,
	kSetWord = 12, kShowBackground = 16, kLeaveBackground = 18, kBackgroundWait = 20, kClearWords = 67,
	kPlay = 5, kPlayPanned = 22, kPlaySwept = 24, kPlayAgain = 25, kPlayLater = 26, kCry = 65, kCryWait = 66,
};
// Played by the sounds' reader, or with nothing to see: the opening's copies of the Pokémon among them.
constexpr std::array<std::uint32_t, 19> kPassed{2, 3, 5, 10, 11, 13, 15, 22, 24, 25, 26, 44, 56, 57, 58, 59, 60, 64, 71};
constexpr std::array<std::uint32_t, 16> kPlayed{kSetWord, kClearWords, kShowBackground, kLeaveBackground, kBackgroundWait, kWait,
												kTaskWait, kEnd, kTask, kEmitter, kKeptEmitter,
												kParticleWait, kLoad, kFree, kCry, kCryWait};

enum TaskKind : std::int32_t {
	kQuake = 24, kTilt = 25, kBackground = 33, kTint = 34, kShake = 36, kHide = 40, kStretch = 42, kPush = 52, kSlide = 57, kRing = 60,
	kLine = 65, kArc = 66, kShakeGround = 68, kOpening = 78,
};
// How many words each has at least, and which of them are calculated with.
struct KnownTask {
	std::int32_t kind;
	std::size_t words;
	std::span<const std::size_t> numbers;
};
constexpr std::array<std::size_t, 3> kBackgroundNumbers{3, 4, 5}, kSlideNumbers{2, 3, 4};
constexpr std::array<std::size_t, 2> kPushNumbers{2, 3}, kGroundNumbers{2, 3};
constexpr std::array<std::size_t, 3> kShortTintNumbers{3, 4, 6};	 // without a hold
constexpr std::array<std::size_t, 4> kTintNumbers{3, 4, 6, 7}, kShakeNumbers{2, 3, 4, 5}, kPathNumbers{3, 4, 6, 7};
// The first of a kind that is no longer than the command is taken.
constexpr std::array<KnownTask, 15> kTasks{{{kQuake, 2, {}},
										   {kRing, 5, {}},
										   {kShakeGround, 7, kGroundNumbers},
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

// The scripts are the ROM's: a number further from 0 than these makes its move not whole, so none can overflow. The
// game's own reach 160 in a task, 96 in a wait and 27520 in an offset.
constexpr std::int32_t kMostNumber = 1024, kMostOffset = 0x8000;

bool within(std::int32_t number, std::int32_t most) { return number >= -most && number <= most; }

// Where an emitter stands (46's place).
enum Place : std::int32_t { kOfFile = 0, kAttacker = 3, kTarget = 4, kByBlock = 17, kAttackersSide = 19, kTargetsSide = 20 };
constexpr std::size_t kPlaceBlock = 7, kOffsetBlock = 5;  // with their counts

// The HP boxes go this many frames after the first command, the lead's among them, and are back this many after the end.
constexpr std::uint32_t kBoxesGoAfter = 2, kBoxesBackAfter = 8;

constexpr std::uint32_t kLongestEnd = 90;  // frames the last command waits for a sound (move-animations.md, Flow)
constexpr std::uint8_t kWholeTint = 16;
constexpr std::int32_t kTickFrames = 2;	 // of the script
constexpr std::int32_t kPeakPasses = 2;	 // a tint keeps its strongest this long past its hold

// A battler's place in the effects' units, by battler: a single battle's two, a double battle's four.
constexpr std::array<Vector, 2> kSinglePlaces{{{-10240, -6400, 64}, {10240, 3072, -5248}}};
constexpr std::array<Vector, 4> kDoublePlaces{
	{{-15360, -6272, 64}, {13568, 2944, -5248}, {-7552, -6912, -1024}, {6912, 4096, -7344}}};

// A move's own background (move-pictures.md): which of the ten words say how it goes, and 16's and 18's second operand.
constexpr std::size_t kSpeedRight = 0, kSpeedDown = 1, kThroughWhite = 4, kFoeTurnsSpeed = 6, kFoeHasOwn = 7;
constexpr std::int32_t kBackgroundStill = 1, kBackgroundScrolls = 0x20001, kBackgroundStops = 0x40001;

bool knownBackground(const Step &step) {
	const std::vector<std::int32_t> &o = step.operands;
	if (o.size() < 2) {
		return false;
	}
	if (step.command == kSetWord) {
		return o[0] >= 0 && o[0] < static_cast<std::int32_t>(MovePictures::kWords) && within(o[1], kMostNumber);
	}
	return o[0] >= 0 && o[0] < static_cast<std::int32_t>(kMoveBackgrounds) &&
		   (o[1] == kBackgroundStill || o[1] == (step.command == kShowBackground ? kBackgroundScrolls : kBackgroundStops));
}

bool foes(std::uint8_t battler) { return battler % 2 == 1; }

// 42's words: who, 100, the width's share, 100, the height's share, 100, times | hold << 16, passes out | back << 16.
constexpr std::uint32_t kFixedBattlers = 0x800;	 // in a task's WHO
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
PathShape pathPart(std::span<const std::int32_t> o) {
	PathShape out{.passes = o[6], .height = o[0] == kArc ? o[7] : 0, .last = o[6]};
	if (o[0] == kLine && o.size() > kPathPart) {
		out.first = o[kPathPart] >> kHalfBits;
		out.last = (o[kPathPart] & kLowHalf) != 0 ? (o[kPathPart] & kLowHalf) - 1 : o[6];
	}
	return out;
}
bool knownPath(std::span<const std::int32_t> o) {
	const std::size_t longest = o[0] == kArc ? kPathWay + 1 : kPathPart + 1;
	if ((o.size() != kPathWords && o.size() != longest) || o[5] != 0 || o[6] < 1) {
		return false;
	}
	const PathShape part = pathPart(o);
	const bool stops = o[0] == kArc || o.size() != longest || (o[kPathPart] & kLowHalf) <= o[6];
	const bool way = o.size() != longest || o[kPathWay] == 0 || (o[kPathWay] == 1 && o[0] == kArc);
	return way && stops && part.first >= 0 && part.first <= part.last && part.last <= part.passes;
}

// Whether a task's words are ones its kind was seen with, past their count and their size.
bool knownWords(std::span<const std::int32_t> o) {
	switch (o[0]) {
	case kStretch: return knownStretch(o);
	case kHide: return o[3] == 0 || o[3] == 1;
	// Across, down, 0 or 1 (the same to see), how many times, 0 for the background.
	case kShakeGround: return o.size() == 7 && (o[4] == 0 || o[4] == 1) && o[5] >= 1 && o[5] <= kMostNumber && o[6] == 0;
	case kRing: return o[3] >= 1 && o[3] <= kMostNumber && o[4] >= 1 && o[4] <= kMostNumber;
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

// A block after step `at`, or none; `past` blocks further on.
const std::vector<std::int32_t> *blockAfter(std::span<const Step> script, std::size_t at, std::size_t past, std::size_t size) {
	const std::size_t n = at + 1 + past;
	return n < script.size() && script[n].command == kBlock && script[n].operands.size() >= size ? &script[n].operands : nullptr;
}

// START of a place's block: which Pokémon the emitter stands at.
enum Start : std::int32_t {
	kStartOfFile = 0, kAtFrom = 1, kAtTo = 2, kAtOffset = 3, kFromPlus = 4, kToPlus = 5, kAtFromToo = 34
};
// From 6 on, one value at the first Pokémon and the next at the second, each pair of another kind of MoveTables::places.
struct KindStart {
	std::int32_t start;
	std::size_t kind;
};
constexpr std::array<KindStart, 10> kKindStarts{
	{{6, 1}, {8, 11}, {10, 2}, {14, 3}, {16, 4}, {18, 5}, {20, 6}, {22, 7}, {24, 8}, {26, 9}}};
const KindStart *kindStart(std::int32_t start) {
	const auto found = std::ranges::find_if(kKindStarts, [&](const KindStart &k) { return start - k.start == 0 || start - k.start == 1; });
	return found != kKindStarts.end() ? &*found : nullptr;
}
// DIRECTION, the axis its speed goes along: two values each for a table of MoveTables::ways, and some of their own.
enum Direction : std::int32_t { kFilesOwn = 0, kBetweenSides = 5, kAcrossTo = 6, kLowBetweenSides = 26 };
struct WayOf {
	std::int32_t direction;
	std::size_t table;
};
constexpr std::size_t kFromTo = 4;	// the table of DIRECTION 1
constexpr std::int32_t kSplit = 10;	 // it has its table's x, and the y and z of kSplitHeight
constexpr std::size_t kSplitHeight = 0;
constexpr std::array<WayOf, 8> kWayOf{{{1, kFromTo}, {8, 0}, {kSplit, 1}, {12, 3}, {14, 5}, {16, 2}, {18, 6}, {20, 7}}};
const WayOf *wayOf(std::int32_t direction) {
	const auto found = std::ranges::find_if(
		kWayOf, [&](const WayOf &w) { return direction == w.direction || direction == w.direction + 1; });
	return found != kWayOf.end() ? &*found : nullptr;
}
bool isAcross(std::int32_t direction) { return direction == kAcrossTo || direction == kAcrossTo + 1; }
bool knownDirection(std::int32_t d) {
	return d == kFilesOwn || d == kBetweenSides || isAcross(d) || d == kLowBetweenSides || wayOf(d) != nullptr;
}
// DIRECTION 26's, from the player's side and from the foe's.
constexpr std::array<Vector, 2> kLowWays{{{3776, 2112, 0}, {-6000, -2200, 0}}};

// The way of a direction from one battler to another; zeros for none.
Vector wayFrom(const MoveTables &tables, std::int32_t direction, std::uint8_t from, std::size_t fromRow,
			   std::size_t toRow) {
	const std::size_t side = foes(from) ? 1 : 0;
	if (direction == kBetweenSides) {
		return tables.ways[kFromTo][side][1 - side];
	}
	if (direction == kLowBetweenSides) {
		return kLowWays[side];
	}
	if (isAcross(direction)) {
		return tables.across[fromRow][toRow];
	}
	const WayOf *way = wayOf(direction);
	if (way == nullptr) {
		return {};
	}
	Vector out = tables.ways[way->table][fromRow][toRow];
	if (way->direction == kSplit) {
		const Vector &height = tables.ways[kSplitHeight][fromRow][toRow];
		out = {out[0], height[1], height[2]};
	}
	return out;
}

// The last word of a place's block: how its slot's particles are seen. The others are a contest's, and seen as from the front.
constexpr std::size_t kView = 6;
constexpr std::int32_t kAslant = 1;

// BITS of a place's block: each has a block of its own after the others, lowest first, with the point it sets.
constexpr std::int32_t kSetsMagnet = 16, kSetsGather = 4096;
constexpr std::array<std::int32_t, 2> kPointBits{kSetsMagnet, kSetsGather};
constexpr std::size_t kPointBlock = 6;	// with its count: what, 0, and of what the share, over what; 0
enum Point : std::int32_t { kFirst = 1, kFrom = 2, kTo = 3, kShareOfTo = 4 };

// 46 and 47: the file's slot, the number a task calls the emitter by (a plain one's is 0), the emitter and its place.
struct EmitterWords {
	std::int32_t slot = 0, kept = 0, number = 0, place = 0;
};
std::optional<EmitterWords> emitterWords(const Step &step) {
	const std::vector<std::int32_t> &o = step.operands;
	if (o.size() < (step.command == kKeptEmitter ? 4u : 3u)) {
		return std::nullopt;
	}
	return step.command == kKeptEmitter ? EmitterWords{o[0], o[1], o[2], o[3]} : EmitterWords{o[0], 0, o[1], o[2]};
}

// The blocks between a place's block and its points'.
std::size_t pointsAfter(const std::vector<std::int32_t> &block) { return block[3] >= kAtOffset && block[3] <= kToPlus ? 2 : 1; }

bool knownEmitter(std::span<const Step> script, std::size_t at) {
	const auto words = emitterWords(script[at]);
	if (!words) {
		return false;
	}
	const std::int32_t place = words->place;
	if (place != kByBlock) {
		return place == kOfFile || place == kAttacker || place == kTarget || place == kAttackersSide || place == kTargetsSide;
	}
	const auto *block = blockAfter(script, at, 0, kPlaceBlock);
	if (block == nullptr || !knownDirection((*block)[4]) ||
		((*block)[5] & ~(kSetsMagnet | kSetsGather)) != 0) {
		return false;
	}
	std::size_t past = pointsAfter(*block);
	for (const std::int32_t bit : kPointBits) {
		if (((*block)[5] & bit) == 0) {
			continue;
		}
		const auto *point = blockAfter(script, at, past++, kPointBlock);
		if (point == nullptr || (*point)[1] < kFirst || (*point)[1] > kShareOfTo ||
			((*point)[1] == kShareOfTo && ((*point)[4] < 1 || !within((*point)[3], kMostNumber)))) {
			return false;
		}
	}
	const std::int32_t start = (*block)[3];
	if (start > kToPlus || start < kStartOfFile) {
		return start == kAtFromToo || kindStart(start) != nullptr;
	}
	if (start < kAtOffset) {
		return true;
	}
	const auto *offset = blockAfter(script, at, 1, kOffsetBlock);
	return offset != nullptr &&
		   std::ranges::all_of(std::span(*offset).subspan(2, 3), [](std::int32_t n) { return within(n, kMostOffset); });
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
		if (step.command == kShowBackground && !step.operands.empty() && !std::ranges::contains(out, step.operands[0])) {
			out.push_back(step.operands[0]);
		}
	}
	return out;
}

bool MovePictures::whole(std::span<const Step> script) {
	for (std::size_t n = 0; n < script.size(); ++n) {
		const Step &step = script[n];
		if (step.command == kBlock || std::ranges::contains(kPassed, step.command)) {
			continue;
		}
		if (step.command == kCry && step.operands.empty()) {
			return false;
		}
		if (step.command == kWait && (step.operands.empty() || !within(step.operands[0], kMostNumber))) {
			return false;
		}
		if ((step.command == kSetWord || step.command == kShowBackground || step.command == kLeaveBackground) && !knownBackground(step)) {
			return false;
		}
		if (!std::ranges::contains(kPlayed, step.command) || (step.command == kTask && !knownTask(step)) ||
			((step.command == kEmitter || step.command == kKeptEmitter) && !knownEmitter(script, n))) {
			return false;
		}
	}
	return true;
}

MovePictures::MovePictures(std::vector<Step> script, Files files, MoveUse use)
	: script_(std::move(script)), files_(std::move(files)), use_(use) {
	if (use_.away) {
		hidden_[use_.attacker % kBattlers] = true;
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
						   (script[play.at_].command == kTaskWait || script[play.at_].command == kBackgroundWait || script[play.at_].command == kParticleWait);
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

bool MovePictures::hidesHpBoxes() const {
	return !use_.keepsHpBoxes && frames_ >= kBoxesGoAfter && (!ended_ || sinceEnd_ < kBoxesBackAfter);
}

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
		case kEmitter:
		case kKeptEmitter: startEmitter(at_); break;
		case kTask: startTask(step.operands); break;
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
	if (step.command == kTaskWait) {
		return !tasks_.empty();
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
		return std::ranges::any_of(slots_, [](const auto &s) { return s.second.plays(); }) || (step.command == kEnd && !tasks_.empty());
	}
	return false;
}

std::uint32_t MovePictures::whoOf(std::uint32_t word) const {
	const auto bit = [](std::uint8_t b) { return 1u << b; };
	const std::uint32_t there = use_.doubles ? 0xF : 0x3, attacker = bit(use_.attacker), target = bit(use_.target);
	if ((word & kFixedBattlers) != 0) {	 // the sides' first and second, whoever attacks
		return ((word & 2) >> 1 | (word & 4) | (word & 8) >> 2 | (word & 16) >> 1) & there;
	}
	std::uint32_t out = 0;
	out |= (word & 2) != 0 ? attacker : 0;
	out |= (word & 4) != 0 ? bit(use_.attacker ^ 2) : 0;
	out |= (word & 8) != 0 ? target : 0;
	out |= (word & 16) != 0 ? bit(use_.target ^ 2) : 0;
	out |= (word & 32) != 0 ? ~attacker : 0;
	out |= (word & 64) != 0 ? ~0u : 0;
	return out & there;
}

void MovePictures::showBackground(std::span<const std::int32_t> o) {
	const bool foe = foes(use_.attacker);
	const std::int32_t way = o[1] != kBackgroundScrolls ? 0 : foe && words_[kFoeTurnsSpeed] != 0 ? -1 : 1;
	const auto found = use_.backgrounds.find(o[0]);
	background_.show(found != use_.backgrounds.end() ? found->second[foe && words_[kFoeHasOwn] != 0 ? 1 : 0] : nullptr,
					 {words_[kSpeedRight] * way, words_[kSpeedDown] * way}, words_[kThroughWhite] != 0);
}

void MovePictures::startTask(std::span<const std::int32_t> o) {
	constexpr std::size_t kCounted = 2;	 // its words come after its kind and their count, and the rest are 0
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
		tasks_.push_back(Fade{.gap = o[3], .from = o[4], .to = o[5], .colour = static_cast<std::uint16_t>(o[6]), .at = o[4]});
		break;
	case kTilt: {
		const bool other = o.size() > 2;  // the target
		tasks_.push_back(Tilting{.battler = (other ? use_.target : use_.attacker) % kBattlers, .side = foes(use_.attacker) ? -1 : 1});
		break;
	}
	case kHide:
		hides_.push_back({.who = who(2), .hidden = o[3] == 1});
		break;
	case kQuake: tasks_.push_back(Quaking{}); break;
	case kRing: tasks_.push_back(Ringing{.who = who(2), .turns = o[3], .passes = o[4]}); break;
	case kShakeGround:
		background_.shake({o[2], o[3]}, o[5]);
		tasks_.push_back(GroundShake{});
		break;
	case kLine:
	case kArc: startPath(o); break;
	default: break;	 // the opening: nothing to see
	}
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
	tasks_.push_back(Travel{.passes = shape.last - shape.first + (shape.last < shape.passes ? 1 : 0)});
	if (const auto kept = kept_.find(o[2]); kept != kept_.end()) {
		if (const auto slot = slots_.find(kept->second.slot); slot != slots_.end()) {
			slot->second.follow(kept->second.id, emitterPath(shape));
		}
	}
}

bool MovePictures::pass(Tilting &t) {
	constexpr std::int32_t kAbout = 16;	 // dots from its middle, away from the side it leans to
	const Tilt now = tiltAt(++t.done);
	const std::int32_t steps = now.steps * t.side;
	turned_[t.battler] = {steps * kTiltStep, steps == 0 ? 0 : steps > 0 ? -kAbout : kAbout};
	tilted_[t.battler] = now.down;
	return t.done > kTiltPasses;
}

bool MovePictures::pass(Ringing &t) {
	const bool over = ++t.done > t.turns * t.passes;
	for (std::size_t b = 0; b < kBattlers; ++b) {
		ringNext_[b] = (t.who >> b & 1) == 0 ? ringNext_[b] : over ? std::array{0, 0} : ringAt(t.done, t.passes);
	}
	return over;
}

bool MovePictures::pass(Quaking &t) {
	const Quake now = quakeAt(++t.done);
	constexpr std::uint16_t kWhite = 0x7FFF, kBlack = 0;
	shaken_.fill({now.pokemon, 0});
	ground_ = now.ground;
	backdrop_ = {now.white ? kWhite : kBlack, now.strength};
	return t.done >= kQuakePasses;
}

bool MovePictures::pass(Shake &t) {
	if (t.waits > 0) {
		--t.waits;
		return false;
	}
	// Out, back, out the other way, back.
	constexpr std::array<std::int32_t, 4> kWays{1, 0, -1, 0};
	const std::int32_t way = kWays[static_cast<std::size_t>(t.part % 4)];
	const bool over = t.part >= 4 * t.times;
	for (std::size_t b = 0; b < kBattlers; ++b) {
		shaken_[b] = (t.who >> b & 1) == 0 ? shaken_[b] : over ? std::array{0, 0} : std::array{t.x * way, t.y * way};
	}
	++t.part;
	t.waits = std::max(t.gap - 1, 0);
	return over;
}

bool MovePictures::pass(Slide &t) {
	if (++t.done > t.passes) {
		return true;
	}
	for (std::size_t b = 0; b < kBattlers; ++b) {
		if ((t.who >> b & 1) != 0) {
			const std::int32_t x = t.bySide && foes(static_cast<std::uint8_t>(b)) ? -t.x : t.x;
			slid_[b] = {t.from[b][0] + x * t.done / t.passes, t.from[b][1] + t.y * t.done / t.passes};
		}
	}
	return false;
}

bool MovePictures::pass(Stretch &t) {
	++t.done;
	// Out, a pass and the hold, back, a pass, then its own size again.
	const std::int32_t turned = t.done - t.out - 1 - t.hold;
	const bool over = turned >= t.back + 2;
	if (!over && ((t.done > t.out && turned < 1) || turned > t.back)) {
		return false;
	}
	constexpr std::int32_t kParts = 4096;  // a pass's change is rounded to the nearest of them
	const auto partsOf = [](std::int32_t change, std::int32_t passes) {
		return (change * kParts * 2 + (change < 0 ? -passes : passes)) / (2 * passes);
	};
	const auto at = [&](std::size_t axis) {
		const std::int32_t change = t.to[axis] - kFullStretch;
		const std::int32_t parts = turned < 1 ? kFullStretch * kParts + partsOf(change, t.out) * t.done
											  : t.to[axis] * kParts + partsOf(-change, t.back) * turned;
		return parts;
	};
	std::int32_t wide = at(0), high = at(1);
	if (turned < 1) {
		// The first pass gives the height the width's change; the height's own starts from there.
		high += partsOf(t.to[0] - kFullStretch, t.out) - partsOf(t.to[1] - kFullStretch, t.out);
	}
	if (over) {
		wide = high = kFullStretch * kParts;
	}
	const auto shown = [](std::int32_t parts) { return static_cast<std::uint32_t>(std::max(parts, 0) / kParts); };
	for (std::size_t b = 0; b < kBattlers; ++b) {
		if ((t.who >> b & 1) != 0) {
			stretched_[b] = {shown(wide), shown(high)};
		}
	}
	return over;
}

bool MovePictures::pass(Fade &t) {
	if (t.waits > 0) {
		--t.waits;
		return false;
	}
	const auto show = [&] {
		const MoveTint now{t.colour, static_cast<std::uint8_t>(std::clamp<std::int32_t>(t.at, 0, kWholeTint))};
		if (t.who == 0 && !t.returns) {
			backdrop_ = now;
		}
		for (std::size_t b = 0; b < kBattlers; ++b) {
			if ((t.who >> b & 1) != 0) {
				tints_[b] = now;
			}
		}
	};
	if (t.over) {
		return true;  // one pass after the last change
	}
	const std::int32_t goal = t.back ? t.from : t.to;
	std::int32_t change = 1;
	if (t.who == 0) {
		// The background's goes by frames: one step every gap + 1, or larger ones for a gap under 0.
		const std::int32_t every = std::max(t.gap, 0) + 1;
		t.frames += kTickFrames;
		change = t.frames / every * (t.gap < 0 ? 1 - t.gap : 1);
		t.frames %= every;
	} else {
		t.waits = t.gap;
	}
	t.at += std::clamp(goal - t.at, -change, change);
	show();
	if (t.at != goal) {
		return false;
	}
	if (t.returns && !t.back) {
		t.back = true;
		t.waits += t.hold + kPeakPasses;
		return false;
	}
	t.back = false;
	t.over = --t.times <= 0;
	return false;
}

Vector MovePictures::placeOf(std::uint8_t battler) const {
	return use_.doubles ? kDoublePlaces[battler % kDoublePlaces.size()] : kSinglePlaces[battler % kSinglePlaces.size()];
}

std::size_t MovePictures::rowOf(std::uint8_t battler) const {
	return use_.doubles ? kSinglePlaces.size() + battler % kDoublePlaces.size() : battler % kSinglePlaces.size();
}

void MovePictures::startEmitter(std::size_t at) {
	const EmitterWords words = *emitterWords(script_[at]);	// whole() saw it
	const auto slot = slots_.find(words.slot);
	if (slot == slots_.end() || words.number < 0) {
		return;
	}
	Vector place{};
	ParticleAim aim;
	if (words.place == kAttacker) {
		place = placeOf(use_.attacker);
	} else if (words.place == kTarget) {
		place = placeOf(use_.target);
	} else if (words.place == kAttackersSide || words.place == kTargetsSide) {
		place = kSinglePlaces[foes(words.place == kAttackersSide ? use_.attacker : use_.target) ? 1 : 0];
	} else if (words.place == kByBlock) {
		const std::vector<std::int32_t> &block = *blockAfter(script_, at, 0, kPlaceBlock);	// whole() saw it
		const bool turned = (block[2] & 1) != 0;  // from the target to the attacker
		const std::uint8_t from = turned ? use_.target : use_.attacker, to = turned ? use_.attacker : use_.target;
		const std::int32_t start = block[3];
		aim.aslant = block[kView] == kAslant;
		if (start == kAtFrom || start == kAtFromToo || start == kFromPlus) {
			place = placeOf(from);
		} else if (start == kAtTo || start == kToPlus) {
			place = placeOf(to);
		}
		if (const KindStart *kind = kindStart(start)) {
			const std::uint8_t there = start == kind->start ? from : to;
			place = use_.tables ? use_.tables->places[rowOf(there)][kind->kind] : placeOf(there);
		}
		if (use_.tables && block[4] != kFilesOwn) {
			const Vector lies = wayFrom(*use_.tables, block[4], from, rowOf(from), rowOf(to));
			// To itself it is zero, and the particles keep only their speed from the middle (Howl). One that is not known is
			// left to the file.
			aim.way = lies == Vector{} && from != to ? std::nullopt : std::optional(lies);
		}
		if (start >= kAtOffset && start <= kToPlus) {
			const std::vector<std::int32_t> &offset = *blockAfter(script_, at, 1, kOffsetBlock);
			const std::int32_t side = foes(from) && offset[1] != 1 ? -1 : 1;
			for (std::size_t k = 0; k < place.size(); ++k) {
				place[k] += side * offset[2 + k];
			}
		}
		std::size_t past = pointsAfter(block);
		for (const std::int32_t bit : kPointBits) {
			if ((block[5] & bit) == 0) {
				continue;
			}
			const std::vector<std::int32_t> &point = *blockAfter(script_, at, past++, kPointBlock);
			Vector there = placeOf(point[1] == kFirst || point[1] == kFrom ? from : to);
			for (std::size_t k = 0; k < there.size(); ++k) {
				there[k] = point[1] == kShareOfTo ? there[k] * point[3] / point[4] : there[k];
				// The game leaves the magnet's depth as it is (particles.md, Places and ways).
				there[k] -= bit == kSetsMagnet && k == 2 ? 0 : place[k];
			}
			(bit == kSetsMagnet ? aim.magnet : aim.gather) = there;
		}
	}
	kept_[words.kept] = {words.slot, slot->second.start(static_cast<std::size_t>(words.number), place, aim)};
}

std::array<std::int32_t, 2> MovePictures::moved(std::size_t battler) const {
	const auto of = [&](std::size_t axis) { return slid_[battler][axis] + shaken_[battler][axis] + ringed_[battler][axis]; };
	return {of(0), of(1) + tilted_[battler]};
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
