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

}  // namespace

std::int32_t doublePasses(DoubleKind kind) {
	switch (kind) {
	case DoubleKind::AfterImages: return kTurnLead + kImageTurn + kAfterImages * kBehind;
	case DoubleKind::FadesAway: return kFadesOver;
	case DoubleKind::Swells: return kSwellFirst + kSwells - 1;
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
	}
	return {};
}

void DoublePlay::start(DoubleKind kind, std::uint8_t battler) {
	kind_ = kind;
	battler_ = battler;
	pass_ = -1;
	passes_ = doublePasses(kind);
	now_ = {};
}

void DoublePlay::pass() {
	if (pass_ > passes_) {
		return;
	}
	now_ = passes_ != 0 ? doublesAt(kind_, battler_, ++pass_) : DoublesShown{};
}

std::array<std::int32_t, 2> DoublePlay::moved(std::size_t battler) const {
	return battler == battler_ ? now_.moved : std::array{0, 0};
}

}  // namespace pt::apps
