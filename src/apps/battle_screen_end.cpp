// The turn's end on the battle's screen: the lines, sounds and drains of the HP lost and gained there
// (battle-view.md, The turn's end).

#include "apps/battle_screen_parts.h"

namespace pt::apps::battle_parts {
namespace {

using sim::battle::Turn;
using Kind = Turn::EndStep::Kind;

// The first of the line's forms, the player's.
constexpr std::uint16_t kPoisonLine = 73, kBurnLine = 95, kCurseLine = 424, kSeedLine = 296, kWeatherHurts = 285,
						kRingLine = 1030;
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
	Loss{Kind::Poison, kPoisonLine, 0, 1979, 56, 148, true},
	Loss{Kind::Burn, kBurnLine, 0, 2010, 54, 116, true},
	Loss{Kind::Sand, kWeatherHurts, kSandstorm, kHitSound, 39, 78, false},
	Loss{Kind::Hail, kWeatherHurts, kHail, kHitSound, 39, 78, false},
};

// The weather's own line, before it hurts anyone, with its animation: its sound and the next step, in frames from the
// letters being out.
struct Sky {
	Kind kind;
	std::uint16_t line, sound;
	std::uint32_t soundAt, length;
};
constexpr std::array kSkies{Sky{Kind::SandOn, 805, 2022, 52, 172}, Sky{Kind::HailOn, 811, 2052, 80, 258}};

// A curse and Leech Seed show their animation first, `length` frames long.
constexpr std::array<Heard, 3> kCurseSounds{{{43, 1830}, {69, 1830}, {95, 1830}}};
constexpr std::uint32_t kCurseLength = 168, kCurseBarAt = 41;
constexpr std::array<Heard, 2> kSeedSounds{{{43, 2003}, {185, 1956}}};
constexpr std::uint32_t kSeedLength = 297, kSeedGainAfter = 7, kSeedLineAfter = 12;

constexpr std::uint32_t kAfterBar = 1, kFallAfterBar = 6;  // from the bar's end to the next step, and a fall's more

class Ends {
public:
	Ends(const EndScene &scene, const BattleText &text, const Pacing &pacing) : s_(scene), text_(text), pacing_(pacing) {}

	void show(const Turn::EndStep &step) {
		const std::uint8_t b = step.battler;
		if (const auto sky = std::ranges::find(kSkies, step.kind, &Sky::kind); sky != kSkies.end()) {
			rage(*sky);
			return;
		}
		if (step.kind == Kind::Gains) {
			s_.gains(step);
			return;
		}
		if (b >= s_.hp.size()) {
			return;
		}
		if (step.kind == Kind::Berry) {
			s_.eat(b);
			return;
		}
		if (const auto loss = std::ranges::find(kLosses, step.kind, &Loss::kind); loss != kLosses.end()) {
			lose(*loss, step);
		} else if (step.kind == Kind::Curse) {
			animate(kCurseSounds, kCurseLength, b);
			s_.beats.push_back(said(kCurseLine, b, kCurseBarAt));
			drain(b, step.hp);
			s_.beats.push_back(wait(kAfterBar));
		} else if (step.kind == Kind::Seed) {
			seed(step);
		} else {
			drain(b, step.hp);  // its line and sound are not measured (O41)
		}
		if (step.hp == 0) {
			fall(b);
		}
	}

private:
	[[nodiscard]] bool scene() const { return pacing_.move != pacing_.moveNoScene; }

	[[nodiscard]] Beat said(std::uint16_t first, std::uint8_t b, std::uint32_t after) const {
		return line(text_, pacing_, kBattleBank, static_cast<std::uint16_t>(first + s_.form(b)), b, after,
					battlerName(s_.who(b), text_).size());
	}
	void drain(std::uint8_t b, std::uint16_t hp) {
		if (s_.hp[b] != hp) {
			s_.hp[b] = hp;
			s_.beats.push_back({.kind = Beat::Kind::Drain, .side = b, .hp = hp});
		}
	}
	void animate(std::span<const Heard> sounds, std::uint32_t length, std::uint8_t b) {
		if (!scene()) {
			return;
		}
		std::uint32_t now = 0;
		for (const Heard &h : sounds) {
			s_.beats.push_back(wait(h.at - now));
			s_.beats.push_back(sound(h.number, panOf(b)));
			now = h.at;
		}
		s_.beats.push_back(wait(length - now));
	}
	void rage(const Sky &sky) {
		s_.beats.push_back(line(text_, pacing_, kBattleBank, sky.line, 0, scene() ? sky.soundAt : pacing_.hold, 0));
		if (scene()) {
			s_.beats.push_back(sound(sky.sound));
			s_.beats.push_back(wait(sky.length - sky.soundAt));
		}
	}
	void lose(const Loss &loss, const Turn::EndStep &step) {
		Beat words = said(loss.line, step.battler, loss.soundAt);
		if (loss.move != 0) {
			const std::size_t move = secondBuffer({.move = loss.move}, text_).size();
			words = line(text_, pacing_, kBattleBank, words.entry, step.battler, loss.soundAt, move,
						 battlerName(s_.who(step.battler), text_).size());
			words.move = loss.move;
			words.moveFirst = loss.line == kWeatherHurts;
		}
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
		animate(kSeedSounds, kSeedLength, step.battler);
		drain(step.battler, step.hp);
		if (step.gainer < s_.hp.size() && s_.hp[step.gainer] != step.gainerHp) {
			s_.beats.push_back(wait(kSeedGainAfter));
			drain(step.gainer, step.gainerHp);
		}
		s_.beats.push_back(wait(kSeedLineAfter));
		s_.beats.push_back(said(kSeedLine, step.battler, pacing_.hold));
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
