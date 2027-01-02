#include "apps/move_pictures_flat.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>

#include "apps/move_pictures_flat_signs.h"

namespace pt::apps {

namespace {

using Dots = std::array<std::int32_t, 2>;
constexpr std::int32_t kFullSize = 256, kTurn = 65536;
constexpr std::int32_t kFullLight = 16;

Dots plus(Dots a, Dots b) { return {a[0] + b[0], a[1] + b[1]}; }
constexpr std::int32_t sideOf(const FlatAim &aim) { return aim.foe ? -1 : 1; }
FlatLight light(std::int32_t own, std::int32_t under) {
	const auto of = [](std::int32_t v) { return static_cast<std::uint8_t>(std::clamp(v, 0, kFullLight)); };
	return {of(own), of(under)};
}

// So many steps, one a pass from `first` on.
struct Walk {
	std::int32_t first, steps;
	Dots step;
};
Dots walked(std::span<const Walk> walks, std::int32_t pass) {
	Dots out{};
	for (const Walk &w : walks) {
		const std::int32_t done = std::clamp(pass - w.first + 1, 0, w.steps);
		out = plus(out, {w.step[0] * done, w.step[1] * done});
	}
	return out;
}

// Foresight: it goes over the target by its corners and back to its middle, and fades.
constexpr std::int32_t kSearchFades = 83, kSearchOver = 106;
std::vector<FlatShown> searches(const FlatAim &aim, std::int32_t pass) {
	constexpr std::array<Walk, 6> kWalks{
		{{5, 8, {5, 5}}, {19, 8, {0, -10}}, {33, 8, {-10, 10}}, {47, 8, {0, -10}}, {61, 8, {10, 10}}, {75, 8, {-5, -5}}}};
	const std::int32_t faded = std::max(pass - kSearchFades + 1, 0);
	return {{.at = plus(aim.target, walked(kWalks, pass)), .light = light(kFullLight - faded, faded)}};
}

// Lock-On: from corner to corner to the middle, where it closes and blinks.
constexpr std::int32_t kAimCloses = 43, kAimOver = 84;
std::vector<FlatShown> aims(const FlatAim &aim, std::int32_t pass) {
	constexpr Dots kFrom{-40, -40};
	constexpr std::array<Walk, 4> kWalks{{{18, 4, {20, 20}}, {25, 4, {0, -20}}, {32, 4, {-20, 20}}, {39, 4, {10, -10}}}};
	constexpr std::array<Dots, 2> kBlinks{{{63, 68}, {73, 78}}};  // from, until
	if (std::ranges::any_of(kBlinks, [&](const Dots &b) { return pass >= b[0] && pass < b[1]; })) {
		return {};
	}
	const bool closes = pass >= kAimCloses;
	return {{.sequence = closes ? std::size_t{1} : std::size_t{0}, .time = closes ? 2 * (pass - kAimCloses) : 0,
			 .at = plus(aim.target, plus(kFrom, walked(kWalks, pass))), .light = light(kFullLight, kFullLight)}};
}

// Glare and Scary Face: the eyes grow by the user, open and fade.
constexpr std::int32_t kEyesGrow = 32, kEyesOver = 41;
std::vector<FlatShown> eyes(const FlatAim &aim, std::int32_t pass) {
	struct Way {
		std::int32_t right, from, to;
	};
	const Way way = aim.foe ? Way{-32, 22, 30} : Way{32, 8, -16};
	const std::int32_t step = std::min(pass + 1, kEyesGrow);
	constexpr double kSmall = 0.5, kLarge = 1.2;
	const double size = (kSmall + (kLarge - kSmall) * step / kEyesGrow) * kFullSize;
	const std::int32_t fades = pass - kEyesGrow;
	return {{.time = 2 * pass,
			 .at = {aim.user[0] + way.right, aim.user[1] + way.from + (way.to - way.from) * step / kEyesGrow},
			 .size = static_cast<std::uint32_t>(std::lround(size)),
			 .light = fades < 0 ? light(kFullLight, kFullLight) : light(14 - 2 * fades, fades < 3 ? 14 : 15 + fades / 7)}};
}

// Taunt's second: a mark that swells beside the target, twice.
constexpr std::int32_t kSwellOver = 21;
std::vector<FlatShown> swells(const FlatAim &aim, std::int32_t pass) {
	constexpr std::array<std::uint8_t, kSwellOver> kTenths{10, 11, 12, 13, 14, 14, 13, 12, 0, 0, 0, 0, 0, 12, 11, 12, 13, 14, 14, 13, 12};
	constexpr std::int32_t kSecond = 8, kFoeHigher = 14;
	const Dots off = pass < kSecond ? Dots{24, 6} : Dots{-24, -2};
	return {{.at = {aim.target[0] + off[0] * sideOf(aim), aim.target[1] + off[1] - (aim.foe ? kFoeHigher : 0)},
			 .size = static_cast<std::uint32_t>(kTenths[static_cast<std::size_t>(pass)] * kFullSize / 10)}};
}

// Mean Look: the eye throbs smaller and smaller, then stands over the target and closes.
constexpr std::int32_t kStareFades = 112, kStareOver = 121;
std::vector<FlatShown> stares(const FlatAim &aim, std::int32_t pass) {
	constexpr std::array<std::uint8_t, 21> kEighths{11, 10, 9, 8, 8, 9, 10, 11, 12, 12, 11, 10, 9, 8, 8, 9, 10, 11, 12, 12, 12};
	constexpr std::array<std::uint8_t, 30> kFifths{4, 3, 3, 4, 5, 5, 4, 3, 3, 4, 5, 5, 5, 2, 2, 3, 3, 2, 2, 3, 3, 3, 1, 1, 2, 2, 1, 1, 2, 2};
	constexpr std::int32_t kSmaller = static_cast<std::int32_t>(kEighths.size()), kStands = kSmaller + static_cast<std::int32_t>(kFifths.size());
	constexpr std::int32_t kOpen = 62;	// the time of the sequence's wide open eye
	// Each throb comes in over what was there.
	constexpr std::array<FlatLight, 8> kFirst{{{15, 0}, {14, 1}, {13, 2}, {13, 3}, {12, 3}, {11, 4}, {10, 5}, {10, 6}}};
	constexpr std::array<FlatLight, 5> kSecond{{{16, 0}, {14, 1}, {13, 3}, {11, 4}, {10, 6}}};
	constexpr std::array<FlatLight, 3> kLater{{{16, 0}, {13, 3}, {10, 6}}};
	constexpr std::int32_t kSecondFrom = 20, kThirdFrom = 33, kFourthFrom = 42;
	const auto from = [](std::span<const FlatLight> in, std::int32_t n) { return in[std::min(static_cast<std::size_t>(n), in.size() - 1)]; };
	FlatShown out{.time = kOpen, .at = aim.target};
	if (pass >= kStands) {
		const std::int32_t stood = pass - kStands, gone = 2 * std::max(pass - kStareFades + 1, 0);
		out.time = 2 * stood;
		out.light = gone > 0 ? light(kFullLight - gone, gone) : light(4 * (stood + 1), kFullLight - 4 * (stood + 1));
		return {out};
	}
	out.size = static_cast<std::uint32_t>(pass < kSmaller ? kEighths[static_cast<std::size_t>(pass)] * kFullSize / 8
														  : kFifths[static_cast<std::size_t>(pass - kSmaller)] * kFullSize / 5);
	out.light = pass < kSecondFrom	 ? from(kFirst, pass)
				: pass < kThirdFrom	 ? from(kSecond, pass - kSecondFrom)
				: pass < kFourthFrom ? from(kLater, pass - kThirdFrom)
									 : from(kLater, pass - kFourthFrom);
	return {out};
}

// Taunt: a beckoning hand in the middle of the screen, which comes and goes.
constexpr std::int32_t kBeckonFades = 44, kBeckonOver = 60;
std::vector<FlatShown> beckons(const FlatAim &aim, std::int32_t pass) {
	constexpr Dots kMiddle{128, 80};
	constexpr std::int32_t kMost = 15;
	const std::int32_t gone = std::clamp(pass - kBeckonFades + 1, 0, kMost), in = std::min(pass + 2, kMost);
	return {{.sequence = aim.foe ? std::size_t{1} : std::size_t{0}, .time = pass + 1, .at = kMiddle,
			 .light = gone > 0 ? light(kMost - gone, gone) : light(in, kMost - in)}};
}

// Metal Claw, Dragon Claw and Crush Claw: two cuts over the target, each of two pictures one under the other.
constexpr std::int32_t kClawsOver = 39;
std::vector<FlatShown> claws(const FlatAim &aim, std::int32_t pass) {
	constexpr std::int32_t kAside = 32, kLower = 32, kSecond = 10;
	std::vector<FlatShown> out;
	for (const std::int32_t n : {0, 1}) {
		const std::int32_t since = pass - n * kSecond;
		for (const std::int32_t down : {0, kLower}) {
			if (since >= 0) {
				out.push_back({.time = since + 1, .at = plus(aim.target, {n == 0 ? -kAside : kAside, down}), .mirrored = n == 0});
			}
		}
	}
	return out;
}

// Metronome: a finger that grows out of the user, wags three times and goes back.
constexpr std::int32_t kGrowPasses = 8, kWags = 3, kWag = 10, kGrowOver = 48;
std::vector<FlatShown> grows(const FlatAim &aim, std::int32_t pass) {
	constexpr std::int32_t kAside = 40, kSmall = 24, kTurnStep = kTurn / 36;  // ten degrees
	constexpr double kWay = 10.75, kPivot = 11.5;	// dots on each axis: of the way out; of the point it wags about
	constexpr std::array<std::int32_t, kWag> kSteps{0, 1, 2, 3, 4, 4, 3, 2, 1, 0};
	const std::int32_t wagged = pass - kGrowPasses, back = wagged - kWags * kWag;
	const std::int32_t out = back >= 0 ? std::max(kGrowPasses - 1 - back, 0) : std::min(pass + 1, kGrowPasses);
	const std::int32_t turns = wagged >= 0 && back < 0 ? kSteps[static_cast<std::size_t>(wagged % kWag)] : 0;
	const double angle = turns * 2 * std::numbers::pi * kTurnStep / kTurn, c = std::cos(angle) - 1, s = std::sin(angle);
	const double left = kWay * (kGrowPasses - out) / kGrowPasses;
	const double right = kAside - left + kPivot * c - kPivot * s, down = left - kPivot * s - kPivot * c;
	return {{.sequence = aim.foe ? std::size_t{1} : std::size_t{0},
			 .at = {static_cast<std::int32_t>(std::floor(aim.user[0] + sideOf(aim) * right)), static_cast<std::int32_t>(std::floor(aim.user[1] + down))},
			 .size = static_cast<std::uint32_t>(kSmall + (kFullSize - kSmall) * out / kGrowPasses),
			 .turn = -sideOf(aim) * turns * kTurnStep}};
}

// Bonemerang: over an arc to the target and back under another one.
constexpr std::int32_t kThrown = 8, kThrowSteps = 10, kReturnOver = 29;
std::vector<FlatShown> returns(const FlatAim &aim, std::int32_t pass) {
	// Dots below the straight line, by tenths of the way from the player's side.
	constexpr std::array<std::int32_t, kThrowSteps + 1> kOver{7, 0, -8, -13, -17, -17, -14, -8, 1, 11, 21},
		kUnder{8, 19, 29, 38, 44, 47, 47, 43, 38, 30, 22};
	const std::int32_t step = pass - kThrown;
	if (step < 0) {
		return {};
	}
	const bool back = step >= kThrowSteps;
	const std::int32_t along = back ? 2 * kThrowSteps - step : step + 1;  // from the user, of kThrowSteps
	const std::int32_t fromPlayer = aim.foe ? kThrowSteps - along : along;
	const auto line = [&](std::size_t k) { return aim.user[k] + static_cast<std::int32_t>(std::floor((aim.target[k] - aim.user[k]) * along / double{kThrowSteps})); };
	return {{.time = 2 * step, .at = {line(0), line(1) + (back ? kUnder : kOver)[static_cast<std::size_t>(fromPlayer)]}}};
}

// Ingrain: four roots come up about the user, one after another, and fade together.
constexpr std::int32_t kRootsFade = 108, kRootsOver = 123;
std::vector<FlatShown> roots(const FlatAim &aim, std::int32_t pass) {
	struct Root {
		Dots off;
		std::int32_t from;
		bool mirrored;
	};
	constexpr std::array<Root, 4> kRoots{{{{-40, 32}, 3, false}, {{32, 28}, 6, true}, {{40, 32}, 11, true}, {{-32, 28}, 18, false}}};
	constexpr std::int32_t kFoeLower = 8, kMost = 15;
	const std::int32_t gone = std::max(pass - kRootsFade + 1, 0);
	std::vector<FlatShown> out;
	for (const Root &r : kRoots) {
		if (pass >= r.from) {
			out.push_back({.time = pass - r.from, .at = plus(aim.user, {r.off[0], r.off[1] + (aim.foe ? kFoeLower : 0)}), .mirrored = r.mirrored,
						   .light = gone > 0 ? light(kMost - gone, gone) : FlatLight{}});
		}
	}
	return out;
}

// Fake Out: two hands over the target come to light, clap as their sequence has it, and go.
constexpr std::int32_t kClapFades = 47, kClapOver = 55;
std::vector<FlatShown> claps(const FlatAim &aim, std::int32_t pass) {
	constexpr std::int32_t kStep = 2;
	const std::int32_t gone = std::max(pass - kClapFades + 1, 0);
	const std::int32_t own = std::min(kStep * pass, kFullLight) - kStep * gone;
	return {{.time = 2 * std::max(pass - 1, 0), .at = aim.target, .light = light(own, kFullLight - own)}};
}

// The user grows half as high again as the eyes open, and shrinks back; the steps are rounded as task 42's.
FlatUser eyesUser(std::int32_t pass) {
	constexpr std::int32_t kGrows = 12, kHeld = 1, kHalf = kFullSize / 2, kParts = 4096;
	constexpr std::int32_t kStep = (kHalf * kParts + kGrows / 2) / kGrows;
	const std::int32_t step = pass + 1, back = step - kGrows - kHeld;
	if (step <= 0 || back > kGrows) {
		return {};
	}
	const std::int32_t parts = back <= 0 ? kFullSize * kParts + kStep * std::min(step, kGrows) : (kFullSize + kHalf) * kParts - kStep * back;
	return {.high = static_cast<std::uint32_t>(parts / kParts)};
}

// As the eye has closed and looks again, all else goes to white and back.
std::uint8_t stareFlash(std::int32_t pass) {
	constexpr std::int32_t kFirst = 82, kStep = 2, kOut = kFullLight / kStep;  // passes
	const std::int32_t step = pass - kFirst + 1;
	return static_cast<std::uint8_t>(kStep * std::max(kOut - std::abs(step - kOut), 0));
}

// The wave by its user: narrower and higher, stands, and goes wide and flat; behind the player's, before a foe's.
constexpr std::int32_t kWaveOver = 31;
std::vector<FlatShown> waves(const FlatAim &aim, std::int32_t pass) {
	constexpr std::int32_t kSteps = 12, kFalls = 17, kHoldOwn = 12, kBoth = 31;
	constexpr std::array<std::int32_t, 2> kNarrow{256, 153}, kHigh{12, 384}, kWide{153, 385}, kFlat{384, 24};	// from and to, of 256
	constexpr std::array<std::int32_t, 2> kOfPlayer{12, 32}, kOfFoe{-48, 40};  // from the user to its foot
	constexpr std::int32_t kFoot = 24;	// under its middle
	const std::int32_t rise = std::min(pass, kSteps), fall = std::clamp(pass - kFalls, 0, kSteps);
	const auto between = [](const std::array<std::int32_t, 2> &ends, std::int32_t step) { return (ends[0] * (kSteps - step) + ends[1] * step) / kSteps; };
	const bool falls = pass >= kFalls;
	const std::int32_t own = falls ? std::max(kHoldOwn - 1 - (pass - kFalls), 0) : std::min(pass + 1, kHoldOwn);
	const std::array<std::int32_t, 2> &from = aim.foe ? kOfFoe : kOfPlayer;
	const std::int32_t high = falls ? between(kFlat, fall) : between(kHigh, rise);
	return {{.sequence = aim.foe ? std::size_t{1} : std::size_t{0},
			 .at = {aim.user[0] + from[0], aim.user[1] + from[1] - kFoot * high / static_cast<std::int32_t>(kFullSize)},
			 .size = static_cast<std::uint32_t>(falls ? between(kWide, fall) : between(kNarrow, rise)),
			 .high = static_cast<std::uint32_t>(high),
			 .behind = !aim.foe,
			 .light = light(own, std::min(kBoth - own, kFullLight))}};
}

struct Handler {
	FlatKind kind;
	std::int32_t over, waits;  // passes from the first picture to the last one's end; and from the command to the script's going on
	std::vector<FlatShown> (*shown)(const FlatAim &, std::int32_t);
	std::uint8_t (*flash)(std::int32_t) = nullptr;
	FlatUser (*user)(std::int32_t) = nullptr;
};
constexpr std::array<Handler, 22> kHandlers{{{FlatKind::Grows, kGrowOver, 60, grows},
											 {FlatKind::Returns, kReturnOver, 42, returns},
											 {FlatKind::Eyes, kEyesOver, 45, eyes, nullptr, eyesUser},
											 {FlatKind::Searches, kSearchOver, 108, searches},
											 {FlatKind::Aims, kAimOver, 86, aims},
											 {FlatKind::Swells, kSwellOver, 34, swells},
											 {FlatKind::Stares, kStareOver, 124, stares, stareFlash},
											 {FlatKind::Claps, kClapOver, 58, claps},
											 {FlatKind::Beckons, kBeckonOver, 62, beckons},
											 {FlatKind::Claws, kClawsOver, 41, claws},
											 {FlatKind::Roots, kRootsOver, 125, roots},
											 {FlatKind::Paws, kPawsOver, 55, pawsAt},
											 {FlatKind::Hands, kHandsOver, 59, handsAt},
											 {FlatKind::Ball, kBallOver, 100, ballAt, nullptr, ballsUserAt},
											 {FlatKind::String, kStringOver, 119, stringAt},
											 {FlatKind::Points, kPointsOver, 75, pointsAt},
											 {FlatKind::Bubbles, kBubblesOver, 93, bubblesAt, nullptr, bubblesUserAt},
											 {FlatKind::Flames, kFlamesOver, 55, flamesAt},
											 {FlatKind::Crack, kCrackOver, 117, crackAt},
											 {FlatKind::Spoons, kSpoonsOver, 211, spoonsAt},
											 {FlatKind::Cups, kCupsOver, 121, cupsAt, nullptr, cupsUserAt},
											 {FlatKind::Wave, kWaveOver, 33, waves}}};
const Handler &handlerOf(FlatKind kind) { return *std::ranges::find(kHandlers, kind, &Handler::kind); }

}  // namespace

std::optional<FlatKind> flatKindOf(std::int32_t number) {
	const auto found = std::ranges::find_if(kHandlers, [&](const Handler &h) { return static_cast<std::int32_t>(h.kind) == number; });
	return found != kHandlers.end() && found->kind != FlatKind::Wave ? std::optional(found->kind) : std::nullopt;
}

std::int32_t flatPasses(FlatKind kind) { return handlerOf(kind).waits; }

std::vector<FlatShown> flatsAt(FlatKind kind, const FlatAim &aim, std::int32_t pass) {
	const Handler &handler = handlerOf(kind);
	return pass >= 0 && pass < handler.over ? handler.shown(aim, pass) : std::vector<FlatShown>{};
}

std::uint8_t flashAt(FlatKind kind, std::int32_t pass) {
	const Handler &handler = handlerOf(kind);
	return handler.flash != nullptr ? handler.flash(pass) : std::uint8_t{0};
}

FlatUser userAt(FlatKind kind, std::int32_t pass) {
	const Handler &handler = handlerOf(kind);
	return handler.user != nullptr ? handler.user(pass) : FlatUser{};
}

std::optional<std::size_t> cellAt(const formats::g2d::Animations &animations, std::size_t sequence, std::int32_t time) {
	if (sequence >= animations.sequences.size() || time < 0) {
		return std::nullopt;
	}
	constexpr std::uint32_t kGoesRound = 2;	 // the sequence's mode; any other holds its last frame
	const formats::g2d::Sequence &of = animations.sequences[sequence];
	std::int32_t whole = 0;
	for (const formats::g2d::Frame &f : of.frames) {
		whole += f.duration;
	}
	if (whole == 0) {
		return std::nullopt;
	}
	std::int32_t left = of.mode == kGoesRound ? time % whole : std::min(time, whole - 1);
	for (const formats::g2d::Frame &f : of.frames) {
		if (left < f.duration) {
			return f.element.cell;
		}
		left -= f.duration;
	}
	return std::nullopt;
}

void FlatPlay::start(FlatKind kind, const FlatAim &aim, std::shared_ptr<const FlatArt> art) {
	kind_ = kind;
	aim_ = aim;
	art_ = std::move(art);
	pass_ = 0;
}

std::vector<FlatPlay::Picture> FlatPlay::pictures() const {
	std::vector<Picture> out;
	if (!kind_ || !art_) {
		return out;
	}
	for (const FlatShown &s : flatsAt(*kind_, aim_, pass_ - kLead)) {
		const auto cell = cellAt(art_->animations, s.sequence, s.time);
		if (cell && *cell < art_->cells.size() && art_->cells[*cell] && s.size != 0) {
			out.push_back({art_->cells[*cell], s});
		}
	}
	return out;
}

}  // namespace pt::apps
