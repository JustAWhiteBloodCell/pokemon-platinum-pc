#include "apps/move_pictures_doubles.h"

#include <algorithm>

#include "apps/move_pictures_motion.h"

namespace pt::apps {

namespace {

constexpr std::int32_t kFullSize = 256;
constexpr std::uint8_t kFullLight = 16;

// The ring of the after-images and of the one that fades away, by the passes of a turn.
Ring ringOf(std::uint8_t battler, std::int32_t passes) {
	constexpr std::int32_t kWide = 32, kHigh = 8, kDown = 8;
	return {.passes = passes, .wide = battler % 2 == 1 ? -kWide : kWide, .high = kHigh, .down = kDown};
}

// The Pokémon goes round once, and after-images follow it.
constexpr std::int32_t kAfterImages = 2, kBehind = 2, kImageTurn = 10, kTurnLead = 1;  // a pass with nothing to see
constexpr std::uint8_t kImageUnder = 5;
DoublesShown afterImagesAt(std::uint8_t battler, std::int32_t pass) {
	const Ring ring = ringOf(battler, kImageTurn);
	const auto goes = [](std::int32_t p) { return p >= 1 && p <= kImageTurn; };
	const std::int32_t turned = pass - kTurnLead;
	DoublesShown out;
	out.moved = goes(turned) ? ringAt(turned, ring) : std::array{0, 0};
	for (std::int32_t n = 1; n <= kAfterImages; ++n) {
		if (const std::int32_t at = turned - n * kBehind; goes(at)) {
			out.doubles.push_back({.battler = battler, .at = ringAt(at, ring), .under = kImageUnder});
		}
	}
	return out;
}

// Only its double is seen: it goes round twice and fades, is away, and comes back where the ring ended.
constexpr std::int32_t kFadeTurn = 16, kFadeOut = 32, kBackFrom = 50, kFadeBack = 31, kFadesOver = 83;
DoublesShown fadesAwayAt(std::uint8_t battler, std::int32_t pass) {
	DoublesShown out{.moved = {}, .hidden = true, .doubles = {}};
	const Ring ring = ringOf(battler, kFadeTurn);
	const auto light = [](std::int32_t of) { return static_cast<std::uint8_t>(std::clamp<std::int32_t>(of, 0, kFullLight)); };
	if (pass <= kFadeOut) {
		out.doubles.push_back({.battler = battler, .at = ringAt(pass, ring), .own = light(kFullLight - 1 - pass / 2), .under = light((pass + 1) / 2)});
	} else if (pass >= kBackFrom) {
		const std::int32_t back = std::min(pass - kBackFrom, kFadeBack);
		out.doubles.push_back({.battler = battler, .at = ringAt(kFadeOut, ring), .own = light((back + 1) / 2), .under = light(kFullLight - 1 - back / 2)});
	}
	return out;
}

// Two pairs of doubles go out to both sides and back, a pass held at each end, one pair faster than the other and both
// faster each time; out for the last time, they fade.
constexpr std::int32_t kSpreadTo = 32;  // dots
struct Leg {
	std::int32_t fast, slow;  // passes from one end to the other
};
constexpr std::array<Leg, 9> kLegs{{{7, 10}, {6, 9}, {6, 9}, {5, 8}, {5, 8}, {4, 7}, {4, 7}, {3, 6}, {3, 6}}};
constexpr std::int32_t kSpreadGone = 10;  // passes of the fade, with the last one's light at none
constexpr std::int32_t kSpreadsOver = [] {
	std::int32_t out = kSpreadGone;
	for (const Leg &leg : kLegs) {
		out += leg.slow + 1;
	}
	return out;
}();
constexpr std::uint8_t kSpreadOwn = 8, kSpreadUnder = 6;
constexpr std::uint16_t kLightGrey = 196, kDarkGrey = 128;	// of 256
DoublesShown spreadsAt(std::uint8_t battler, std::int32_t pass) {
	std::int32_t step = pass;
	if (step < 1 || step > kSpreadsOver) {
		return {};
	}
	std::array<std::int32_t, 2> out{kSpreadTo, kSpreadTo};
	for (std::size_t n = 0; n < kLegs.size() && step >= 0; ++n) {
		const auto to = [&](std::int32_t passes) {
			const std::int32_t gone = kSpreadTo * std::min(step, passes) / passes;
			return n % 2 == 0 ? gone : kSpreadTo - gone;
		};
		out = {to(kLegs[n].fast), to(kLegs[n].slow)};
		step -= kLegs[n].slow + 1;
	}
	const auto faded = static_cast<std::uint8_t>(std::max(step + 1, 0));
	// The dark pair is the later and so the one on top: the player's fast one, a foe's slow one.
	const bool fastOnTop = battler % 2 == 0;
	const std::int32_t light = out[fastOnTop ? 1 : 0], dark = out[fastOnTop ? 0 : 1];
	DoublesShown shown;
	for (const auto &[right, grey] : {std::pair{-light, kLightGrey}, {light, kLightGrey}, {-dark, kDarkGrey}, {dark, kDarkGrey}}) {
		shown.doubles.push_back({.battler = battler,
								 .at = {right, 0},
								 .own = static_cast<std::uint8_t>(kSpreadOwn - std::min(faded, kSpreadOwn)),
								 .under = static_cast<std::uint8_t>(kSpreadUnder + faded),
								 .grey = grey});
	}
	return shown;
}

// A light double over the Pokémon: grows, and wavers in its width and to the sides, then shrinks faster.
constexpr std::int32_t kGrows = 7, kShrinks = 4, kSwellFirst = 2, kSwells = 13;
constexpr std::uint8_t kSwellUnder = 15;
DoublesShown swellsAt(std::uint8_t battler, std::int32_t pass) {
	constexpr std::int32_t kWider = kFullSize / 5, kHigher = kFullSize / 2, kWavers = kFullSize / 10;
	constexpr std::array<std::int32_t, 4> kSways{2, 0, -2, 0};
	const std::int32_t step = pass - kSwellFirst;
	if (step < 0 || step >= kSwells) {
		return {};
	}
	// Full after the seventh pass and at the next one; its own size for the last two.
	const std::int32_t grown = std::min(step + 1, kGrows), shrunk = std::clamp(step - kGrows, 0, kShrinks);
	const auto of = [&](std::int32_t whole) { return whole * grown / kGrows - whole * shrunk / kShrinks; };
	const std::int32_t wavers = step % 2 == 0 ? kWavers : -kWavers;
	return {.moved = {}, .hidden = false, .doubles = {{.battler = battler,
						 .at = {kSways[static_cast<std::size_t>(step) % kSways.size()], 0},
						 .wide = static_cast<std::uint32_t>(kFullSize + of(kWider) + wavers),
						 .high = static_cast<std::uint32_t>(kFullSize + of(kHigher)),
						 .under = kSwellUnder}}};
}

// A double half in the picture grows from its feet, stands a while and shrinks.
constexpr std::int32_t kStretchLead = 3, kStretchPasses = 9, kStretchHeld = 2, kStretchedOver = 24;
DoublesShown growsAt(std::uint8_t battler, std::int32_t pass, std::int32_t share) {
	constexpr std::uint8_t kHalf = 8;
	const std::int32_t step = pass - kStretchLead;
	if (step < 0 || step > 2 * kStretchPasses + kStretchHeld + 1) {
		return {};
	}
	const std::int32_t grown = std::min(step, kStretchPasses) - std::clamp(step - kStretchPasses - kStretchHeld, 0, kStretchPasses);
	const auto size = static_cast<std::uint32_t>(kFullSize + kFullSize * grown / (share * kStretchPasses));
	return {.moved = {}, .hidden = false, .doubles = {{.battler = battler, .wide = size, .high = size, .own = kHalf, .under = kHalf, .fromFoot = true}}};
}

// A larger light double comes up over the Pokémon, stands, and shrinks into it.
constexpr std::int32_t kLoomLead = 1, kLoomHeld = 42, kLoomShrinks = 8, kLoomOver = 54;
DoublesShown loomsAt(std::uint8_t battler, std::int32_t pass) {
	constexpr std::int32_t kOwn = 4, kUnder = 27, kStep = 2, kFullOwn = 16, kLeastUnder = 15, kMostUnder = 16, kTwentieths = 20;
	const std::int32_t step = pass - kLoomLead;
	if (step < 0 || step >= kLoomHeld + kLoomShrinks) {
		return {};
	}
	const std::int32_t larger = kLoomShrinks - std::max(step - kLoomHeld + 1, 0);	// twentieths of its own size
	const auto size = static_cast<std::uint32_t>(kFullSize + kFullSize * larger / kTwentieths);
	return {.moved = {}, .hidden = false, .doubles = {{.battler = battler,
						 .wide = size,
						 .high = size,
						 .own = static_cast<std::uint8_t>(std::min(kOwn + kStep * step, kFullOwn)),
						 .under = static_cast<std::uint8_t>(std::clamp(kUnder - kStep * step, kLeastUnder, kMostUnder))}}};
}

// A double half fades out, is drawn out upwards to twice its height and then to a line, and is gone.
constexpr std::int32_t kLeaveFirst = 2, kHalfLight = 8, kDrawnFrom = 10, kLineSteps = 4, kLandsFrom = 27;
constexpr MoveTint kHalfDark{0, 8};	 // black, of 16
DoublesShown leavesAt(std::uint8_t battler, std::int32_t pass) {
	constexpr std::int32_t kHighSteps = 8, kLineStep = 231, kQuarters = 4;
	const std::int32_t step = pass - kLeaveFirst, drawn = step - kDrawnFrom;
	if (step < 0 || drawn >= kHighSteps + kLineSteps) {
		return {};
	}
	const std::int32_t faded = std::min(step, kHalfLight), up = std::clamp(drawn, 0, kHighSteps), thin = std::max(drawn - kHighSteps + 1, 0);
	return {.moved = {},
			.hidden = false,
			.doubles = {{.battler = battler,
						 .wide = static_cast<std::uint32_t>(kFullSize - (kLineStep * thin + kQuarters - 1) / kQuarters),
						 .high = static_cast<std::uint32_t>(kFullSize + kFullSize * up / kHighSteps),
						 .own = static_cast<std::uint8_t>(kFullLight - faded),
						 .under = static_cast<std::uint8_t>(faded),
						 .fromFoot = true,
						 .tint = up > 0 ? kHalfDark : MoveTint{}}}};
}
// On the other: it drops as a line twice as high, takes its own shape, its frame's bottom where it is, and fades out.
constexpr std::int32_t kDrops = 8, kShapes = 8, kLandsOver = 25;
DoublesShown landsAt(std::uint8_t battler, std::int32_t pass) {
	constexpr std::int32_t kDropDots = 8, kLineWide = 51, kTenth = 10, kHalfFrame = 40;
	const std::int32_t shaped = std::clamp(pass - kDrops + 1, 0, kShapes), faded = std::clamp(pass - kDrops - kShapes + 1, 0, kHalfLight);
	if (pass >= kDrops + kShapes + kHalfLight) {
		return {};
	}
	const std::int32_t wide = shaped == 0 ? kLineWide : kFullSize * (2 + shaped) / kTenth, taller = kShapes - shaped;
	return {.moved = {},
			.hidden = false,
			.doubles = {{.battler = battler,
						 .at = {0, -kHalfFrame * taller / kShapes - kDropDots * std::max(kDrops - 1 - pass, 0)},
						 .wide = static_cast<std::uint32_t>(wide),
						 .high = static_cast<std::uint32_t>(kFullSize + kFullSize * taller / kShapes),
						 .own = static_cast<std::uint8_t>(kHalfLight - faded),
						 .under = static_cast<std::uint8_t>(kHalfLight + faded),
						 .tint = kHalfDark}}};
}

// The user darts to the right, a foe too, two grey doubles behind it at speeds of their own; then back the same way.
constexpr std::int32_t kLungeFirst = 3, kLungeBack = 13, kLungeOver = 24;
DoublesShown lungesAt(std::uint8_t battler, std::int32_t pass) {
	constexpr std::int32_t kFar = 48, kOwnPasses = 3, kFastPasses = 6, kSlowOut = 8, kSlowBack = 9;
	const std::int32_t out = pass - kLungeFirst, back = std::max(pass - kLungeBack, 0);
	if (out < 0 || pass >= kLungeOver) {
		return {};
	}
	const auto at = [&](std::int32_t there, std::int32_t again) {
		return back == 0 ? kFar * std::min(out, there) / there : kFar * std::max(again - back, 0) / again;
	};
	DoublesShown shown{.moved = {at(kOwnPasses, kOwnPasses), 0}, .hidden = false, .doubles = {}};
	// The fast one is over the other.
	for (const std::int32_t right : {at(kSlowOut, kSlowBack), at(kFastPasses, kFastPasses)}) {
		shown.doubles.push_back({.battler = battler, .at = {right, 0}, .own = kHalfLight, .under = kHalfLight, .grey = kLightGrey, .behind = true});
	}
	return shown;
}

// Minimize: three in the user's place, the first over the others, shrink into its feet one after another, three times;
// then all grow back, solid.
constexpr std::int32_t kDwindleOver = 72;
DoublesShown dwindlesAt(std::uint8_t battler, std::int32_t pass) {
	constexpr std::int32_t kSeen = 3, kFirst = 6, kAround = 21, kTimes = 3, kSteps = 5, kSmaller = 49, kRegrows = 66;
	constexpr std::int32_t kWhole = 17;	 // passes of a time until all have their size again
	constexpr std::array<std::int32_t, 3> kStarts{0, 5, 11};
	constexpr std::uint8_t kOwn = 12, kUnder = 6;
	if (pass < kSeen || pass > kDwindleOver) {
		return {};
	}
	DoublesShown shown{.moved = {}, .hidden = true, .doubles = {}};
	const std::int32_t since = pass - kFirst, time = std::min(since / kAround, kTimes - 1), at = since - time * kAround;
	const bool grows = pass >= kRegrows;
	for (std::size_t k = kStarts.size(); k-- > 0;) {
		std::int32_t steps = std::clamp(at - kStarts[k] + 1, 0, kSteps);
		if (grows) {
			steps = std::max(kSteps - (pass - kRegrows), 0);
		} else if (time < kTimes - 1 && at >= kWhole) {
			steps = 0;
		}
		const auto size = static_cast<std::uint32_t>(kFullSize - kSmaller * steps);
		shown.doubles.push_back({.battler = battler, .wide = size, .high = size, .own = grows ? kFullLight : kOwn,
								 .under = grows ? std::uint8_t{0} : kUnder, .fromFoot = true});
	}
	return shown;
}

// Brave Bird's: a double in the user's place, whose light goes in eighths; the script hides the user under it, and has it
// back before the double goes.
constexpr std::int32_t kFadeSteps = 8, kOutOver = 9, kInOver = 11;
DoublesShown fadesAt(std::uint8_t battler, std::int32_t gone) {
	const auto under = static_cast<std::uint8_t>(kFullLight * std::clamp(gone, 0, kFadeSteps) / kFadeSteps);
	return {.moved = {}, .hidden = false, .doubles = {{.battler = battler, .own = static_cast<std::uint8_t>(kFullLight - under), .under = under}}};
}

}  // namespace

std::int32_t doublePasses(DoubleKind kind) {
	switch (kind) {
	case DoubleKind::AfterImages: return kTurnLead + kImageTurn + kAfterImages * kBehind;
	case DoubleKind::FadesAway: return kFadesOver;
	case DoubleKind::Swells: return kSwellFirst + kSwells - 1;
	case DoubleKind::Spreads: return kSpreadsOver;
	case DoubleKind::GrowsByHalf:
	case DoubleKind::GrowsByFifth: return kStretchedOver;
	case DoubleKind::Looms: return kLoomOver;
	case DoubleKind::Leaves: return kLandsFrom - 1;
	case DoubleKind::Lands: return kLandsOver;
	case DoubleKind::Lunges: return kLungeOver;
	case DoubleKind::Dwindles: return kDwindleOver;
	case DoubleKind::FadesOut: return kOutOver;
	case DoubleKind::FadesIn: return kInOver;
	}
	return 0;
}

DoublesShown doublesAt(DoubleKind kind, std::uint8_t battler, std::int32_t pass) {
	if (pass < 0 || pass > doublePasses(kind)) {
		return {};
	}
	switch (kind) {
	case DoubleKind::AfterImages: return afterImagesAt(battler, pass);
	case DoubleKind::FadesAway: return fadesAwayAt(battler, pass);
	case DoubleKind::Swells: return swellsAt(battler, pass);
	case DoubleKind::Spreads: return spreadsAt(battler, pass);
	case DoubleKind::GrowsByHalf: return growsAt(battler, pass, 2);
	case DoubleKind::GrowsByFifth: return growsAt(battler, pass, 5);
	case DoubleKind::Looms: return loomsAt(battler, pass);
	case DoubleKind::Leaves: return leavesAt(battler, pass);
	case DoubleKind::Lands: return landsAt(battler, pass);
	case DoubleKind::Lunges: return lungesAt(battler, pass);
	case DoubleKind::Dwindles: return dwindlesAt(battler, pass);
	case DoubleKind::FadesOut: return fadesAt(battler, pass + 1);
	case DoubleKind::FadesIn: return fadesAt(battler, kFadeSteps - pass);
	}
	return {};
}

void DoublePlay::start(DoubleKind kind, std::uint8_t battler, std::uint8_t to) {
	kind_ = kind;
	battler_ = battler;
	to_ = to;
	pass_ = -1;
	passes_ = doublePasses(kind);
	now_ = {};
	tint_ = {};
}

std::vector<PokemonDouble> DoublePlay::doubles() const {
	std::vector<PokemonDouble> out = now_.doubles;
	for (PokemonDouble &d : out) {
		d.tint = tint_.strength != 0 ? tint_ : d.tint;
	}
	return out;
}

void DoublePlay::pass() {
	if (kind_ == DoubleKind::Leaves && pass_ >= passes_) {
		start(DoubleKind::Lands, to_);
	}
	if (pass_ > passes_) {
		return;
	}
	now_ = passes_ != 0 ? doublesAt(kind_, battler_, ++pass_) : DoublesShown{};
}

std::array<std::int32_t, 2> DoublePlay::moved(std::size_t battler) const {
	return battler == battler_ ? now_.moved : std::array{0, 0};
}

}  // namespace pt::apps
