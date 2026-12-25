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

namespace {

using sim::battle::Effect;

// Effects the engine plays as one turn's plain damage: only their strike is shown.
constexpr std::uint16_t kRazorWind = 39, kSkyAttack = 75, kSkullBash = 145;

constexpr std::array kTwoTurnsShown{
	TwoTurnShown{raw(Effect::Fly), 223, 100, 0},
	TwoTurnShown{raw(Effect::Dig), 226, 150, 62},
	TwoTurnShown{raw(Effect::Dive), 229, 132, 54},
	TwoTurnShown{raw(Effect::Bounce), 232, 66, 14},
	TwoTurnShown{raw(Effect::ShadowForce), 1082, 68, 54},
	TwoTurnShown{raw(Effect::SolarBeam), 214, 180},
	TwoTurnShown{kRazorWind},
	TwoTurnShown{kSkyAttack},
	TwoTurnShown{kSkullBash},
};

Beat awayBeat(std::uint8_t battler, bool gone) {
	Beat beat{Beat::Kind::Away};
	beat.side = battler;
	beat.number = gone ? 1 : 0;
	return beat;
}

}  // namespace

const TwoTurnShown *twoTurnShown(const sim::battle::Data &data, std::uint16_t move) {
	if (move >= data.moves.size()) {
		return nullptr;
	}
	const auto *row = std::ranges::find(kTwoTurnsShown, data.moves[move].effect, &TwoTurnShown::effect);
	return row != kTwoTurnsShown.end() ? row : nullptr;
}

bool leaves(const sim::battle::Data &data, const sim::battle::Action &action) {
	const TwoTurnShown *shown = twoTurnShown(data, action.move);
	return shown != nullptr && shown->line != 0 && action.target == action.battler;
}

const MoveSoundList &soundsFor(const MoveSounds *sounds, const Pacing &pacing, const sim::battle::Data &data,
							   const sim::battle::Action &action) {
	static const MoveSoundList none;
	const bool strikes = twoTurnShown(data, action.move) != nullptr && !leaves(data, action);
	const std::size_t row = (action.battler & 1u) + (strikes ? kSecondForm : 0);
	const bool animated = sounds != nullptr && pacing.move != pacing.moveNoScene && action.move < (*sounds)[row].size();
	return animated ? (*sounds)[row][action.move] : none;
}

void playLeaving(std::deque<Beat> &beats, const TwoTurnShown &shown, const Beat &said, const MoveSoundList &sounds,
				 std::uint8_t battler) {
	std::uint32_t now = 0;
	const auto at = [&](std::uint32_t frame, const Beat &beat) {
		if (frame > now) {
			beats.push_back(wait(frame - now));
			now = frame;
		}
		beats.push_back(beat);
	};
	for (const formats::move_animation::Sound &s : sounds) {
		at(kAnimationLead + s.frame, beatOf(s, 0, battler));
	}
	const std::uint32_t last = now;
	const bool animated = !sounds.empty();
	if (shown.gone) {
		at(animated ? last + *shown.gone : last, awayBeat(battler, true));
	}
	at(animated ? last + shown.lineAt : last, said);
}

void playBack(std::deque<Beat> &beats, bool sounded, std::uint8_t battler) {
	beats.insert(beats.end() - (sounded ? 1 : 0), awayBeat(battler, false));  // before the wait after the last sound
}

void settleAway(std::deque<Beat> &beats, std::span<const bool> away, const BattleState &after,
				const sim::battle::Data &data) {
	for (std::uint8_t b = 0; b < std::min<std::size_t>(after.count, away.size()); ++b) {
		const Battler &x = after.battlers[b];
		const bool gone = airborne(x, data) || underground(x, data) || underwater(x, data) || vanished(x, data);
		bool last = away[b];
		for (const Beat &beat : beats) {
			last = beat.kind == Beat::Kind::Away && beat.side == b ? beat.number != 0 : last;
		}
		if (gone != last) {
			beats.push_back(awayBeat(b, gone));
		}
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

std::vector<std::uint16_t> secondBuffer(const Beat &line, const BattleText &text) {
	if (line.move != 0) {
		return line.move < text.moves.size() ? characters(text.moves[line.move]) : std::vector<std::uint16_t>{};
	}
	return line.item != 0 ? itemName(text, line.item) : numberCodes(line.number);
}

void playLearnt(std::deque<Beat> &beats, const sim::battle::Gain &gain, std::uint8_t level, std::uint8_t side,
				std::size_t nameLength, std::uint8_t member, const BattleText &text, const Pacing &pacing) {
	for (const sim::battle::Learnt &learnt : gain.learnt) {
		if (learnt.level != level) {
			continue;
		}
		Beat named{.move = learnt.move};
		const std::size_t moveLength = secondBuffer(named, text).size();
		Beat said = line(text, pacing, kBattleBank, kLearnt, side, pacing.hold, nameLength, moveLength);
		said.move = learnt.move;
		beats.push_back(said);
	}
	if (gain.waits && level >= gain.waits->level) {
		beats.push_back({.kind = Beat::Kind::Learn, .side = member, .number = level});
	}
}

}  // namespace battle_parts

namespace {

// Party member `member`'s experience (battle-view.md, Playing): its line, then each level reached and the moves it
// brings. The fighter's bar fills on the way; one on the bench has the lines alone.
void playGain(BattleScreen &screen, const sim::battle::Gain &gain, std::uint8_t member, const BattleText &text,
			  const Pacing &pacing) {
	const bool fighter = member == screen.fighting && !screen.coming;
	if (gain.experience == 0 || (!fighter && member >= screen.party.size())) {
		return;
	}
	const Battler &gainer = fighter ? screen.shown.battlers[0] : screen.party[member];
	const auto side = static_cast<std::uint8_t>(fighter ? 0 : kFirstMember + member);
	const std::size_t nameLength = battlerName(gainer, text).size();
	const bool traded = fighter ? screen.traded : gainer.trainerId != screen.trainerId;
	std::uint8_t level = gainer.level;
	Beat gained = line(text, pacing, kBattleBank, traded ? kBoosted : kGained, side, pacing.hold, nameLength);
	gained.number = gain.experience;
	screen.beats.push_back(gained);
	const auto reach = [&] {
		++level;
		if (fighter) {
			screen.beats.push_back({Beat::Kind::Level, 0, 0, 0, 0, 0, 0, 0});
		}
		Beat grew = line(text, pacing, kBattleBank, kGrew, side, pacing.hold, nameLength);
		grew.number = level;
		screen.beats.push_back(grew);
		playLearnt(screen.beats, gain, level, side, nameLength, member, text, pacing);
	};
	if (!fighter) {
		for (std::uint8_t k = 0; k < gain.levels; ++k) {
			reach();
		}
		return;
	}
	const std::uint32_t to = screen.exp + gain.experience;
	while (screen.growth && level < 100) {
		const std::uint32_t next = (*screen.growth)[level + 1];
		screen.beats.push_back({Beat::Kind::Exp, 0, 0, 0, 0, 0, 0, std::min(to, next)});
		if (to < next) {
			break;
		}
		reach();
	}
}

}  // namespace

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
		const MoveSoundList &heard = soundsFor(sounds, pacing, data, action);
		const TwoTurnShown *twoTurn = twoTurnShown(data, action.move);
		if (leaves(data, action)) {
			playLeaving(screen.beats, *twoTurn,
						line(screen, text, pacing, kBattleBank, static_cast<std::uint16_t>(twoTurn->line + form), self, pacing.hold),
						heard, self);
			eat(self);
			continue;
		}
		const formats::move::Move *move = action.move < data.moves.size() ? &data.moves[action.move] : nullptr;
		const std::uint32_t factor = move != nullptr && move->power > 0 ? effectiveness(move->type, screen.shown.battlers[other], data) : 100;
		// A move that misses or does nothing has no animation (battle-view.md, Playing).
		const bool lands = action.hit && factor != 0;
		const Beat used = line(screen, text, pacing, kMoveUseMessages, static_cast<std::uint16_t>(3 * action.move + form), self,
							   lands ? usedHold(pacing, data, action.move) : pacing.statusNoScene);
		playUsed(screen.beats, used, lands ? heard : MoveSoundList{}, cryOf(screen.shown.battlers[self]), self);
		if (twoTurn != nullptr) {
			playBack(screen.beats, lands && !heard.empty(), self);
		}
		if (!action.hit) {
			screen.beats.push_back(line(screen, text, pacing, kBattleBank, static_cast<std::uint16_t>(kMissed + form), self, pacing.hold));
			eat(self);
			continue;
		}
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
	if (!turn.gains.empty()) {
		for (const sim::battle::Turn::MemberGain &g : turn.gains) {
			playGain(screen, g.gain, g.member, text, pacing);
		}
	} else if (turn.gain) {
		playGain(screen, *turn.gain, screen.fighting, text, pacing);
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
		if (!screen.coming && screen.growth && turn.gain) {
			screen.shown.battlers[0].level = before.battlers[0].level;  // its Level beats raise it
		}
		if (screen.coming) {
			// The fighter stays drawn until its SendIn beat.
			const std::uint16_t comingHp = screen.coming->hp;
			screen.coming = after->battlers[0];
			screen.coming->hp = comingHp;
			screen.shown.battlers[0] = before.battlers[0];
		}
		settleAway(screen.beats, screen.away, *after, data);
	} else {
		screen.ending = true;
	}
}

}  // namespace pt::apps
