#include "apps/move_pictures_emitters.h"

#include <algorithm>

#include "apps/move_pictures.h"

namespace pt::apps {

namespace {

using formats::move_animation::Step;
using Vector = ParticlePlay::Vector;

// Where an emitter stands (46's place).
enum Place : std::int32_t { kOfFile = 0, kAttacker = 3, kTarget = 4, kByBlock = 17, kOfFilesUser = 18, kAttackersSide = 19, kTargetsSide = 20 };
constexpr std::size_t kPlaceBlock = 7, kOffsetBlock = 5;  // with their counts

// A battler's place in the effects' units, by battler: a single battle's two, a double battle's four.
constexpr std::array<Vector, 2> kSinglePlaces{{{-10240, -6400, 64}, {10240, 3072, -5248}}};
constexpr std::array<Vector, 4> kDoublePlaces{
	{{-15360, -6272, 64}, {13568, 2944, -5248}, {-7552, -6912, -1024}, {6912, 4096, -7344}}};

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
// And some that are one point whoever uses the move, or one by the first Pokémon's side.
struct FixedStart {
	std::int32_t start;
	std::array<Vector, 2> places;
};
constexpr std::array<FixedStart, 5> kFixedStarts{{{28, {{{11488, 0, 0}, {11488, 0, 0}}}},
												  {30, {{{-11020, -3488, 0}, {10880, 7656, 0}}}},
												  {31, {{{-5760, -4352, 0}, {9488, -1984, 0}}}},
												  {32, {{{-4608, -4480, 0}, {7624, 2248, 0}}}},
												  {33, {{{-5000, -6000, 0}, {-5000, -6000, 0}}}}}};
const FixedStart *fixedStart(std::int32_t start) {
	const auto found = std::ranges::find(kFixedStarts, start, &FixedStart::start);
	return found != kFixedStarts.end() ? &*found : nullptr;
}
const KindStart *kindStart(std::int32_t start) {
	const auto found = std::ranges::find_if(kKindStarts, [&](const KindStart &k) { return start - k.start == 0 || start - k.start == 1; });
	return found != kKindStarts.end() ? &*found : nullptr;
}
// DIRECTION, the axis its speed goes along: two values each for a table of MoveTables::ways, and some of their own.
enum Direction : std::int32_t { kFilesOwn = 0, kBetweenSides = 5, kAcrossTo = 6, kUpBetweenSides = 24, kLowBetweenSides = 26 };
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
	return d == kFilesOwn || d == kBetweenSides || isAcross(d) || d == kUpBetweenSides || d == kLowBetweenSides || wayOf(d) != nullptr;
}
// DIRECTION 26's, from the player's side and from the foe's.
constexpr std::array<Vector, 2> kLowWays{{{3776, 2112, 0}, {-6000, -2200, 0}}}, kUpWays{{{2864, 3752, 0}, {-2945, 1454, 0}}};	// and 24's

// The way of a direction from one battler to another; zeros for none.
Vector wayFrom(const MoveTables &tables, std::int32_t direction, std::uint8_t from, std::size_t fromRow,
			   std::size_t toRow) {
	const std::size_t side = foes(from) ? 1 : 0;
	if (direction == kBetweenSides) {
		return tables.ways[kFromTo][side][1 - side];
	}
	if (direction == kUpBetweenSides) {
		return kUpWays[side];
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

// The last word of a place's block: how its slot's particles are seen. 4 is a contest's, and seen as from the front.
constexpr std::size_t kView = 6;
constexpr std::int32_t kAslant = 1, kFromBelow = 4, kToUsersSide = 8;
constexpr std::array<std::array<std::int32_t, 2>, 2> kUsersSides{{{-6936, -4832}, {9080, 5536}}};

// BITS of a place's block: each has a block of its own after the others, lowest first, with the point it sets.
constexpr std::int32_t kSetsMagnet = 16, kSetsGather = 4096;
constexpr std::array<std::int32_t, 2> kPointBits{kSetsMagnet, kSetsGather};
constexpr std::size_t kPointBlock = 6;	// with its count: what, 0, and of what the share, over what; 0
enum Point : std::int32_t { kFirst = 1, kFrom = 2, kTo = 3, kShareOfTo = 4 };

// 48's emitters for its user's battler: three for each side.
std::size_t emitterOfUser(std::uint8_t user) { return (foes(user) ? 3u : 0u) + user / 2u % 2u; }
constexpr std::size_t kUsersWords = 8;  // 48: the slot, the six, the place
// The blocks between a place's block and its points'.
std::size_t pointsAfter(const std::vector<std::int32_t> &block) { return block[3] >= kAtOffset && block[3] <= kToPlus ? 2 : 1; }

}  // namespace

std::optional<EmitterWords> emitterWords(const Step &step, std::uint8_t user) {
	const std::vector<std::int32_t> &o = step.operands;
	if (step.command == kEmitterOfUser) {
		return o.size() == kUsersWords ? std::optional(EmitterWords{o[0], 0, o[1 + emitterOfUser(user)], o[kUsersWords - 1]}) : std::nullopt;
	}
	if (o.size() < (step.command == kKeptEmitter ? 4u : 3u)) {
		return std::nullopt;
	}
	return step.command == kKeptEmitter ? EmitterWords{o[0], o[1], o[2], o[3]} : EmitterWords{o[0], 0, o[1], o[2]};
}

bool knownEmitter(std::span<const Step> script, std::size_t at) {
	const auto words = emitterWords(script[at]);
	if (!words) {
		return false;
	}
	const std::int32_t place = words->place;
	if (script[at].command == kEmitterOfUser) {
		const auto slotAndSix = std::span(script[at].operands).first(kUsersWords - 1);
		return place == kOfFilesUser && std::ranges::all_of(slotAndSix, [](std::int32_t n) { return n >= 0; });
	}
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
		return start == kAtFromToo || kindStart(start) != nullptr || fixedStart(start) != nullptr;
	}
	if (start < kAtOffset) {
		return true;
	}
	const auto *offset = blockAfter(script, at, 1, kOffsetBlock);
	return offset != nullptr &&
		   std::ranges::all_of(std::span(*offset).subspan(2, 3), [](std::int32_t n) { return within(n, kMostOffset); });
}

Vector MovePictures::placeOf(std::uint8_t battler) const {
	return use_.doubles ? kDoublePlaces[battler % kDoublePlaces.size()] : kSinglePlaces[battler % kSinglePlaces.size()];
}

std::size_t MovePictures::rowOf(std::uint8_t battler) const {
	return use_.doubles ? kSinglePlaces.size() + battler % kDoublePlaces.size() : battler % kSinglePlaces.size();
}

void MovePictures::startEmitter(std::size_t at) {
	const EmitterWords words = *emitterWords(script_[at], use_.attacker);	// whole() saw it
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
		aim.eye.aslant = block[kView] == kAslant;
		aim.eye.fromBelow = block[kView] == kFromBelow;
		if (block[kView] == kToUsersSide) {
			aim.eye.looksAt = kUsersSides[foes(use_.attacker) ? 1 : 0];
		}
		if (start == kAtFrom || start == kAtFromToo || start == kFromPlus) {
			place = placeOf(from);
		} else if (start == kAtTo || start == kToPlus) {
			place = placeOf(to);
		}
		if (const FixedStart *fixed = fixedStart(start)) {
			place = fixed->places[foes(from) ? 1 : 0];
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

}  // namespace pt::apps
