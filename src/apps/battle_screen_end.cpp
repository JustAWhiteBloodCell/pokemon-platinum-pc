// The turn's end on the battle's screen: the lines, sounds and drains of the HP lost and gained there
// (battle-view.md, The turn's end).

#include "apps/battle_screen_parts.h"
#include "apps/battle_screen_held.h"
#include "apps/battle_screen_stages.h"

namespace pt::apps::battle_parts {
namespace {

using sim::battle::Turn;
using sim::battle::Weather;
using Kind = Turn::EndStep::Kind;

// The first of the line's forms, the player's.
constexpr std::uint16_t kPoisonLine = 73, kBurnLine = 95, kCurseLine = 424, kSeedLine = 296, kWeatherHurts = 285,
						kRingLine = 1030, kWishLine = 533, kHealedLine = 184, kFullLine = 187, kRootsLine = 539,
						kHeldLine = 262, kLetGoLine = 265, kHealBlockOverLine = 1060, kHealBlock = 377, kPerishLine = 439, kUproarLine = 311, kRousedLine = 305, kSleeplessLine = 323, kKeptUpLine = 326, kCalmLine = 314, kDryGainLine = 635, kDryLossLine = 1090, kAbilityCured = 717, kDozes = 47, kStaysAwake = 329, kOozed = 720, kSuppressed = 727;
constexpr std::uint8_t kDrySkin = std::to_underlying(sim::battle::Ability::DrySkin);
constexpr std::uint16_t kSandstorm = 201, kHail = 258, kAquaRing = 392;  // the moves whose names the lines say

// A sound of the step's animation, in frames from the animation's start.
struct Heard {
	std::uint32_t at;
	std::uint16_t number;
};

// How a loss, or Aqua Ring's gain, with its line first shows: the line, then its sound and the bar, in frames from the
// letters being out.
struct Loss {
	Kind kind;
	std::uint16_t line;
	std::uint16_t move;  // the move whose name the line says, 0 for none
	std::uint16_t sound;
	std::uint32_t soundAt, barAt;
	bool animated;       // the sound is the animation's, which the battle scene OFF leaves out
};
constexpr std::array kLosses{
	Loss{Kind::Ring, kRingLine, kAquaRing, 1956, 55, 150, true},
	Loss{Kind::Wish, kWishLine, 0, 1956, 55, 150, true},
	Loss{Kind::Poison, kPoisonLine, 0, 1979, 56, 148, true},
	Loss{Kind::Burn, kBurnLine, 0, 2010, 54, 116, true},
	Loss{Kind::Sand, kWeatherHurts, kSandstorm, kHitSound, 39, 78, false},
	Loss{Kind::Hail, kWeatherHurts, kHail, kHitSound, 39, 78, false},
	Loss{Kind::DryLoss, kDryLossLine, 0, kHitSound, 39, 78, false},
};

// The weather's own line as it goes on, before it hurts anyone, with its animation: its sound and the next step, in frames
// from the letters being out; and its line as it stops.
struct Sky {
	Weather weather;
	std::uint16_t line, sound;
	std::uint32_t soundAt, length;
	std::uint16_t stops;
};
constexpr std::array kSkies{Sky{Weather::Rain, 801, 2044, 70, 208, 803}, Sky{Weather::Sand, 805, 2022, 52, 172, 806},
							Sky{Weather::Sun, 808, 1532, 53, 200, 809}, Sky{Weather::Hail, 811, 2052, 80, 258, 812}};

// What lasted some turns on a side, or on both: its line as it is over, for the player's side and the foes'.
struct RunsOut {
	sim::battle::MoveId move;
	std::uint16_t line;
	bool named = true;  // the line says the move's name
	bool sided = true;
};
constexpr std::array kRunOut{
	RunsOut{sim::battle::MoveId::Reflect, 288},         RunsOut{sim::battle::MoveId::LightScreen, 288},
	RunsOut{sim::battle::MoveId::Mist, 288},            RunsOut{sim::battle::MoveId::Safeguard, 203, false},
	RunsOut{sim::battle::MoveId::Tailwind, 1232, false}, RunsOut{sim::battle::MoveId::LuckyChant, 1085, false},
	RunsOut{sim::battle::MoveId::Gravity, 1004, false, false},
};

// A curse, roots, a hold and Leech Seed show their animation first, `length` frames long.
struct Animation {
	std::array<Heard, 4> sounds;  // number 0: no more
	std::uint32_t length;
};
constexpr Animation kCurse{{{{43, 1830}, {69, 1830}, {95, 1830}}}, 168};
constexpr Animation kRoots{{{{37, 1908}, {73, 1908}, {91, 1999}, {213, 1908}}}, 274};
constexpr std::uint32_t kAnimatedBarAt = 41;  // the bar, from the line's letters being out
struct Held {
	std::uint16_t move;
	Animation animation;
};
constexpr std::array kHolds{
	Held{35, {{{{17, 1919}}}, 149}},                             // Wrap
	Held{20, {{{{41, 1919}}}, 107}},                             // Bind
	Held{83, {{{{15, 2034}}}, 169}},                             // Fire Spin
	Held{128, {{{{15, 1833}, {39, 1909}, {67, 1827}}}, 115}},    // Clamp
	Held{250, {{{{55, 2045}}}, 265}},                            // Whirlpool
	Held{328, {{{{17, 1923}}}, 197}},                            // Sand Tomb
	Held{463, {{{{77, 2104}}}, 271}},                            // Magma Storm
};
constexpr Animation kSeed{{{{43, 2003}, {185, 1956}}}, 297};
constexpr std::uint32_t kSeedGainAfter = 7, kSeedLineAfter = 12;

constexpr std::uint32_t kAfterBar = 1, kFallAfterBar = 6;  // from the bar's end to the next step, and a fall's more
constexpr std::uint32_t kStays = 40;      // a line with no bar after it, from its letters being out to the next step
constexpr std::uint32_t kFullAfter = 69;  // a wish's line, when there is nothing to heal

class Ends {
public:
	Ends(const EndScene &scene, const BattleText &text, const Pacing &pacing) : s_(scene), text_(text), pacing_(pacing) {}

	void show(const Turn::EndStep &step) {
		const std::uint8_t b = step.battler;
		if (step.kind == Kind::WeatherOn || step.kind == Kind::WeatherOff) {
			const auto sky = std::ranges::find(kSkies, static_cast<Weather>(step.weather), &Sky::weather);
			if (sky != kSkies.end()) {
				rage(*sky, step.kind == Kind::WeatherOn);
			}
			return;
		}
		if (step.kind == Kind::Over) {
			runOut(step);
			return;
		}
		if (step.kind == Kind::Gains) {
			s_.gains(step);
			return;
		}
		if (b >= s_.hp.size()) {
			return;
		}
		if (step.kind == Kind::Item) {
			tellHeld({.beats = s_.beats, .text = text_, .pacing = pacing_, .who = s_.who, .form = s_.form, .trainer = {}}, step.held, s_.hp);
			return;
		}
		if (step.kind == Kind::Foreseen) {
			s_.foreseen(step);
			return;
		}
		if (step.kind == Kind::Berry) {
			s_.eat(b);
			return;
		}
		const auto loss = std::ranges::find(kLosses, step.kind, &Loss::kind);
		if (step.kind == Kind::Wish && s_.hp[b] == step.hp) {
			s_.beats.push_back(said(kWishLine, b, kFullAfter));
			s_.beats.push_back(said(kFullLine, b, kStays));
		} else if (loss != kLosses.end()) {
			lose(*loss, step);
			if (step.kind == Kind::Wish) {
				s_.beats.push_back(said(kHealedLine, b, kStays));
			}
		} else if (step.kind == Kind::Curse) {
			animated(kCurse, said(kCurseLine, b, kAnimatedBarAt), step);
		} else if (step.kind == Kind::Roots) {
			animated(kRoots, said(kRootsLine, b, kAnimatedBarAt), step);
		} else if (step.kind == Kind::Hold) {
			hold(step);
		} else if (step.kind == Kind::LetGo && step.move != 0) {
			s_.beats.push_back(said(kLetGoLine, b, kStays, {.move = step.move}));
		} else if (step.kind == Kind::HealBlockOver) {
			s_.beats.push_back(said(kHealBlockOverLine, b, kStays, {.move = kHealBlock}));
		} else if (step.kind == Kind::Seed) {
			seed(step);
		} else if (step.kind == Kind::DryGain) {
			drain(b, step.hp);
			s_.beats.push_back(said(kDryGainLine, b, kStays, {.ability = kDrySkin}));
		} else if (step.kind == Kind::Uproar) {
			s_.beats.push_back(said(step.count != 0 ? kUproarLine : kCalmLine, b, kStays));
		} else if (step.kind == Kind::Perish) {
			s_.beats.push_back(said(kPerishLine, b, kStays, {.number = step.count}));
			drain(b, step.hp);
		}
		if (step.kind == Kind::Cured) {
			say({.beats = s_.beats, .text = text_, .pacing = pacing_, .who = s_.who, .form = s_.form, .trainer = {}},
				{.entry = static_cast<std::uint16_t>(kAbilityCured + s_.form(b)), .side = b, .ability = s_.who(b).ability, .cured = step.cured});
		}
		if (step.kind == Kind::Roused || step.kind == Kind::Sleepless || step.kind == Kind::KeptUp) {
			s_.beats.push_back(said(step.kind == Kind::Roused ? kRousedLine : step.kind == Kind::Sleepless ? kSleeplessLine : kKeptUpLine, b, kStays));
		}
		if (step.kind == Kind::Dozes || step.kind == Kind::StaysAwake) {
			const bool awake = step.kind == Kind::StaysAwake;
			say({.beats = s_.beats, .text = text_, .pacing = pacing_, .who = s_.who, .form = s_.form, .trainer = {}},
				{.entry = static_cast<std::uint16_t>((awake ? kStaysAwake : kDozes) + s_.form(b)), .side = b,
				 .ability = awake ? s_.who(b).ability : std::uint8_t{0}});
		}
		if (step.kind == Kind::Seed && step.oozed && step.gainerHp == 0) {
			fall(step.gainer);
		}
		if (step.hp == 0) {
			fall(b);
		}
	}

private:
	[[nodiscard]] bool scene() const { return pacing_.move != pacing_.moveNoScene; }

	// What a line's second buffer holds.
	struct Second {
		std::uint16_t move = 0;
		std::uint8_t ability = 0;
		std::optional<std::uint8_t> number{};
	};
	[[nodiscard]] Beat said(std::uint16_t first, std::uint8_t b, std::uint32_t after) const {
		return said(first, b, after, Second{});
	}
	[[nodiscard]] Beat said(std::uint16_t first, std::uint8_t b, std::uint32_t after, Second second) const {
		Beat named;
		named.move = second.move;
		named.ability = second.ability;
		named.number = second.number.value_or(0);
		const bool any = second.move != 0 || second.ability != 0 || second.number;
		Beat out = line(text_, pacing_, kBattleBank, static_cast<std::uint16_t>(first + s_.form(b)), b, after,
						battlerName(s_.who(b), text_).size(), any ? secondBuffer(named, text_).size() : 0);
		out.move = named.move;
		out.ability = named.ability;
		out.number = named.number;
		return out;
	}
	void drain(std::uint8_t b, std::uint16_t hp) {
		if (s_.hp[b] != hp) {
			s_.hp[b] = hp;
			s_.beats.push_back({.kind = Beat::Kind::Drain, .side = b, .hp = hp});
		}
	}
	void animate(const Animation &animation, std::uint8_t b) {
		if (!scene()) {
			return;
		}
		std::uint32_t now = 0;
		for (const Heard &h : animation.sounds) {
			if (h.number == 0) {
				break;
			}
			s_.beats.push_back(wait(h.at - now));
			s_.beats.push_back(sound(h.number, panOf(b)));
			now = h.at;
		}
		s_.beats.push_back(wait(animation.length - now));
	}
	void animated(const Animation &animation, const Beat &words, const Turn::EndStep &step) {
		animate(animation, step.battler);
		s_.beats.push_back(words);
		drain(step.battler, step.hp);
		s_.beats.push_back(wait(kAfterBar));
	}
	void hold(const Turn::EndStep &step) {
		const auto held = std::ranges::find(kHolds, step.move, &Held::move);
		if (held == kHolds.end()) {
			drain(step.battler, step.hp);  // the move is not known (Turn::EndStep::move)
			return;
		}
		animated(held->animation, said(kHeldLine, step.battler, kAnimatedBarAt, {.move = step.move}), step);
	}
	void runOut(const Turn::EndStep &step) {
		const auto *ends = std::ranges::find(kRunOut, static_cast<sim::battle::MoveId>(step.move), &RunsOut::move);
		if (ends == kRunOut.end()) {
			return;
		}
		Beat named{.move = ends->named ? step.move : std::uint16_t{0}};
		Beat out = line(text_, pacing_, kBattleBank, static_cast<std::uint16_t>(ends->line + (ends->sided ? step.battler % 2u : 0u)),
						step.battler, kStays, ends->named ? secondBuffer(named, text_).size() : 0);
		out.move = named.move;
		out.moveFirst = ends->named;
		s_.beats.push_back(out);
	}
	void rage(const Sky &sky, bool goesOn) {
		if (!goesOn) {
			s_.beats.push_back(line(text_, pacing_, kBattleBank, sky.stops, 0, kStays, 0));
			return;
		}
		s_.beats.push_back(line(text_, pacing_, kBattleBank, sky.line, 0, scene() ? sky.soundAt : pacing_.hold, 0));
		if (scene()) {
			s_.beats.push_back(sound(sky.sound));
			s_.beats.push_back(wait(sky.length - sky.soundAt));
		}
	}
	void lose(const Loss &loss, const Turn::EndStep &step) {
		Beat words = said(loss.line, step.battler, loss.soundAt,
						  {.move = loss.move, .ability = step.kind == Kind::DryLoss ? kDrySkin : std::uint8_t{0}});
		words.moveFirst = loss.line == kWeatherHurts;
		const bool heard = scene() || !loss.animated;
		if (!heard) {
			words.frames = words.out + pacing_.hold;
		}
		s_.beats.push_back(words);
		if (heard) {
			s_.beats.push_back(sound(loss.sound, panOf(step.battler)));
			s_.beats.push_back(wait(loss.barAt - loss.soundAt));
		}
		drain(step.battler, step.hp);
		s_.beats.push_back(wait(kAfterBar));
	}
	void seed(const Turn::EndStep &step) {
		animate(kSeed, step.battler);
		drain(step.battler, step.hp);
		if (step.gainer < s_.hp.size() && s_.hp[step.gainer] != step.gainerHp) {
			s_.beats.push_back(wait(kSeedGainAfter));
			drain(step.gainer, step.gainerHp);
		}
		s_.beats.push_back(wait(kSeedLineAfter));
		if (!step.oozed || step.gainer >= s_.hp.size()) {
			s_.beats.push_back(said(kSeedLine, step.battler, pacing_.hold));
			return;
		}
		const StageTeller teller{.beats = s_.beats, .text = text_, .pacing = pacing_, .who = s_.who, .form = s_.form, .trainer = {}};
		say(teller, {.entry = kOozed, .side = step.gainer});
		if (const std::uint8_t ability = s_.who(step.gainer).ability; ability == std::to_underlying(sim::battle::Ability::MagicGuard)) {
			say(teller, {.entry = static_cast<std::uint16_t>(kSuppressed + pairForm(s_.form(step.gainer), s_.form(step.battler))),
						 .side = step.gainer, .ability = ability, .other = step.battler, .otherAbility = s_.who(step.battler).ability});
		}
	}
	void fall(std::uint8_t b) {
		s_.beats.push_back(wait(kFallAfterBar));
		s_.beats.push_back(cry(cryOf(s_.who(b)), kCryFaint, b));
		s_.beats.push_back(wait(pacing_.faint));
		s_.beats.push_back(said(kFainted, b, pacing_.hold));
	}

	const EndScene &s_;
	const BattleText &text_;
	const Pacing &pacing_;
};

}  // namespace

bool eatsAtEnd(const Turn &turn, std::uint8_t b) {
	return std::ranges::any_of(turn.ends, [b](const Turn::EndStep &e) { return e.kind == Kind::Berry && e.battler == b; });
}

void playEnds(const EndScene &scene, const std::vector<Turn::EndStep> &steps, const BattleText &text, const Pacing &pacing) {
	Ends ends(scene, text, pacing);
	for (const Turn::EndStep &step : steps) {
		ends.show(step);
	}
}

}  // namespace pt::apps::battle_parts
