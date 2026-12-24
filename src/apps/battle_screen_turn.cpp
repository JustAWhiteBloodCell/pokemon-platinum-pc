// A single battle's turn on its screen: the moves used, their sounds, berries and what follows.

#include "apps/battle_screen.h"

#include "apps/menu_draw.h"

#include <algorithm>
#include <ranges>
#include <string>
#include <span>
#include <string_view>
#include <utility>

#include "sim/options.h"

#include "apps/battle_screen_parts.h"

namespace pt::apps {

using namespace battle_parts;

namespace battle_parts {

namespace {

// The beat of a move animation's sound; `cries` as playUsed's.
Beat beatOf(const formats::move_animation::Sound &s, std::uint16_t cries, std::uint8_t side) {
	using Kind = formats::move_animation::SoundKind;
	if (s.kind == Kind::Cry) {
		return cry(cries, s.mode, side);
	}
	Beat beat = sound(s.number, static_cast<std::int8_t>(std::clamp(s.pan, -127, 127)));
	beat.kind = s.kind == Kind::Stop ? Beat::Kind::Stop : Beat::Kind::Sound;
	beat.sweep = s.sweep;
	return beat;
}

}  // namespace

void playUsed(std::deque<Beat> &beats, Beat used, const std::vector<formats::move_animation::Sound> &sounds,
			  std::uint16_t cries, std::uint8_t side) {
	using Kind = formats::move_animation::SoundKind;
	std::uint32_t now = 0, waited = 0;
	bool first = true;
	for (const formats::move_animation::Sound &s : sounds) {
		if (s.kind == Kind::CryWait) {
			waited += kCryWaitFrames;
			continue;
		}
		const std::uint32_t at = used.out + kAnimationLead + s.frame + waited;
		if (first) {
			Beat shown = used;
			shown.frames = shown.out = at;
			beats.push_back(shown);
			first = false;
		} else if (at > now) {
			beats.push_back(wait(at - now));
		}
		now = std::max(now, at);
		beats.push_back(beatOf(s, cries, side));
	}
	if (first) {
		used.out = used.frames;  // the move's animation is not cut short
		beats.push_back(used);
	} else {
		beats.push_back(wait(std::max(used.frames, now + kAfterLastSound) - now));
	}
}

}  // namespace battle_parts

namespace {

// A held berry's heal (battle-view.md, Held items): with the battle scene on, its animation's sounds at these frames
// from the line before it ending; the HP bar fills from kBerryDrainAt, and kBerryAfterDrain later its line shows,
// for kBerryHold once its letters are out.
constexpr std::uint16_t kRestoredWith = 899;

constexpr std::array<std::pair<std::uint32_t, std::uint16_t>, 3> kBerrySounds{{{11, 2026}, {59, 2026}, {107, 1807}}};

constexpr std::uint32_t kBerryDrainAt = 186, kBerryAfterDrain = 6, kBerryHold = 30;

}  // namespace

namespace battle_parts {

std::optional<std::uint16_t> berryHeal(const Battler &shown, const std::optional<BattleState> &after, std::size_t b,
									   std::uint16_t hp, std::uint16_t berried) {
	const bool usedUp = !after || after->battlers[b].item == 0;
	if (berried == 0 || shown.item == 0 || !usedUp || hp == 0 || 2u * hp > shown.maxHp) {
		return std::nullopt;
	}
	return static_cast<std::uint16_t>(std::min<std::uint32_t>(shown.maxHp, std::uint32_t{hp} + berried));
}

void playBerry(std::deque<Beat> &beats, const BattleText &text, const Pacing &pacing, std::uint8_t battler,
			   std::uint16_t form, std::size_t nameLength, std::uint16_t item, std::uint16_t hp) {
	if (pacing.move != pacing.moveNoScene) {
		std::uint32_t now = 0;
		for (const auto &[at, number] : kBerrySounds) {
			beats.push_back(wait(at - now));
			beats.push_back(sound(number));
			now = at;
		}
		beats.push_back(wait(kBerryDrainAt - now));
	}
	beats.push_back({Beat::Kind::Drain, 0, 0, battler, hp, 0});
	beats.push_back(wait(kBerryAfterDrain));
	Beat said = line(text, pacing, kBattleBank, static_cast<std::uint16_t>(kRestoredWith + form), battler, kBerryHold,
					 nameLength, itemName(text, item).size());
	said.item = item;
	beats.push_back(said);
}

}  // namespace battle_parts

void playTurn(BattleScreen &screen, const sim::battle::Turn &turn, const std::optional<BattleState> &after,
			  std::optional<sim::wild::Outcome> outcome, const sim::battle::Data &data, const BattleText &text,
			  const Pacing &pacing, const MoveSounds *sounds) {
	std::array<std::uint16_t, 2> hp{screen.coming ? screen.coming->hp : screen.shown.battlers[0].hp, screen.shown.battlers[1].hp};
	if (turn.thrown) {
		playThrow(screen, *turn.thrown, text, pacing);
	}
	// After a move the user's berry, then the target's; at the turn's end any other (battle-moves.md, Held items).
	std::array<bool, 2> eaten{};
	const auto eat = [&](std::uint8_t side) {
		const Battler &b = screen.shown.battlers[side];
		const bool other = eaten[side] || (side == 0 && screen.coming);  // a switch's newcomer is not drawn yet
		const auto to = other ? std::nullopt : berryHeal(b, after, side, hp[side], turn.berried[side]);
		if (to) {
			playBerry(screen.beats, text, pacing, side, formOf(side, screen.shown), battlerName(b, text).size(), b.item, *to);
			hp[side] = *to;
			eaten[side] = true;
		}
	};
	for (const sim::battle::Action &action : turn.actions) {
		const std::uint8_t self = action.battler & 1, other = self ^ 1;
		const std::uint16_t form = formOf(self, screen.shown);
		Beat used = line(screen, text, pacing, kMoveUseMessages, static_cast<std::uint16_t>(3 * action.move + form), self,
						 usedHold(pacing, data, action.move));
		const bool animated = sounds != nullptr && pacing.move != pacing.moveNoScene && action.move < (*sounds)[self].size();
		playUsed(screen.beats, used, animated ? (*sounds)[self][action.move] : std::vector<formats::move_animation::Sound>{},
				 cryOf(screen.shown.battlers[self]), self);
		if (!action.hit) {
			screen.beats.push_back(line(screen, text, pacing, kBattleBank, static_cast<std::uint16_t>(kMissed + form), self, pacing.hold));
			eat(self);
			continue;
		}
		const formats::move::Move *move = action.move < data.moves.size() ? &data.moves[action.move] : nullptr;
		const std::uint32_t factor = move != nullptr && move->power > 0 ? effectiveness(move->type, screen.shown.battlers[other], data) : 100;
		if (action.damage > 0) {
			hp[other] = static_cast<std::uint16_t>(hp[other] > action.damage ? hp[other] - action.damage : 0);
			screen.beats.push_back(hitSound(factor, other));
			screen.beats.push_back({Beat::Kind::Drain, 0, 0, other, hp[other], 0});
			screen.beats.push_back({Beat::Kind::Wait, 0, 0, 0, 0, pacing.afterDrain});
			if (action.critical) {
				screen.beats.push_back(line(screen, text, pacing, kBattleBank, kCritical, other, pacing.hold));
			}
		}
		if (factor == 0) {
			screen.beats.push_back(line(screen, text, pacing, kBattleBank,
										static_cast<std::uint16_t>(kNoEffect + formOf(other, screen.shown)), other, pacing.hold));
		} else if (factor > 100 && action.damage > 0) {
			screen.beats.push_back(line(screen, text, pacing, kBattleBank, kSuper, other, pacing.hold));
		} else if (factor < 100 && action.damage > 0) {
			screen.beats.push_back(line(screen, text, pacing, kBattleBank, kNotVery, other, pacing.hold));
		}
		eat(self);
		eat(other);
		if (hp[other] == 0) {
			const Battler &fainted = other == 0 && screen.coming ? *screen.coming : screen.shown.battlers[other];
			screen.beats.push_back(cry(cryOf(fainted), kCryFaint, other));
			screen.beats.push_back({Beat::Kind::Wait, 0, 0, 0, 0, pacing.faint});
			screen.beats.push_back(line(screen, text, pacing, kBattleBank,
										static_cast<std::uint16_t>(kFainted + formOf(other, screen.shown)), other, pacing.hold));
			break;
		}
	}
	eat(0);
	eat(1);
	// A wild foe's end starts the victory's music at once, a trainer's after the experience (play-audio.md, The
	// battles' music).
	const bool won = outcome == sim::wild::Outcome::Won, wild = screen.shown.kind == sim::battle::Kind::Wild;
	if (won && wild) {
		screen.beats.push_back({Beat::Kind::Victory});
	}
	if (turn.gain && turn.gain->experience > 0) {
		std::uint8_t level = screen.shown.battlers[0].level;
		std::uint32_t total = screen.exp;
		Beat gained = line(screen, text, pacing, kBattleBank, screen.traded ? kBoosted : kGained, 0, pacing.hold);
		gained.number = turn.gain->experience;
		screen.beats.push_back(gained);
		const std::uint32_t to = total + turn.gain->experience;
		while (screen.growth && level < 100) {
			const std::uint32_t next = (*screen.growth)[level + 1];
			screen.beats.push_back({Beat::Kind::Exp, 0, 0, 0, 0, 0, 0, std::min(to, next)});
			if (to < next) {
				break;
			}
			++level;
			screen.beats.push_back({Beat::Kind::Level, 0, 0, 0, 0, 0, 0, 0});
			Beat grew = line(screen, text, pacing, kBattleBank, kGrew, 0, pacing.hold);
			grew.number = level;
			screen.beats.push_back(grew);
		}
	}
	if (won && !wild) {
		screen.beats.push_back({Beat::Kind::Victory});
	}
	if (outcome == sim::wild::Outcome::Ran) {
		screen.beats.push_back(line(screen, text, pacing, kBattleBank, kGotAway, 0, pacing.hold));
	}
	if (after) {
		// PP and stages as the turn left them; HP is drawn as the beats drain it.
		const BattleState before = screen.shown;
		screen.shown = *after;
		screen.shown.battlers[0].hp = before.battlers[0].hp;
		screen.shown.battlers[1].hp = before.battlers[1].hp;
		if (screen.coming) {
			// The fighter stays drawn until its SendIn beat.
			const std::uint16_t comingHp = screen.coming->hp;
			screen.coming = after->battlers[0];
			screen.coming->hp = comingHp;
			screen.shown.battlers[0] = before.battlers[0];
		}
	} else {
		screen.ending = true;
	}
}

}  // namespace pt::apps
