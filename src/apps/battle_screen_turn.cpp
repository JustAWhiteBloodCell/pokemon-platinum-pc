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
#include "apps/battle_screen_arrivals.h"
#include "apps/battle_screen_aids.h"
#include "apps/battle_screen_begins.h"
#include "apps/battle_screen_halts.h"
#include "apps/battle_screen_held.h"
#include "apps/battle_screen_statuses.h"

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
			  const Crier &cries, std::uint8_t side, const std::optional<Beat> &pictures) {
	using Kind = formats::move_animation::SoundKind;
	std::uint32_t now = 0, waited = 0, cryOver = 0;
	bool first = true;
	if (pictures) {
		now = used.out;	 // the lead is the pictures' own
		Beat shown = used;
		shown.frames = shown.out = now;
		beats.push_back(shown);
		beats.push_back(*pictures);
		first = false;
	}
	for (const formats::move_animation::Sound &s : sounds) {
		if (s.kind == Kind::CryWait) {
			waited += std::max(cryOver, s.frame + waited) - (s.frame + waited);
			continue;
		}
		const std::uint32_t at = used.out + leadOf(s) + s.frame + waited;
		if (first) {
			Beat shown = used;
			shown.frames = shown.out = at;
			beats.push_back(shown);
			first = false;
		} else if (at > now) {
			beats.push_back(wait(at - now));
		}
		now = std::max(now, at);
		if (s.kind == Kind::Cry) {
			cryOver = s.frame + waited + cryHold(cries.frames, s.mode);
		}
		beats.push_back(beatOf(s, cries.number, side));
	}
	if (first) {
		used.out = used.frames;  // the move's animation is not cut short
		beats.push_back(used);
	} else {
		beats.push_back(wait(std::max(used.frames, now + kAfterLastSound) - now));
	}
	if (pictures) {
		beats.push_back({.kind = Beat::Kind::PicturesEnd, .frames = kLongestPictures});
	}
}

namespace {

using sim::battle::Effect;

constexpr std::array kTwoTurnsShown{
	TwoTurnShown{raw(Effect::Fly), 223, 100, 0},
	TwoTurnShown{raw(Effect::Dig), 226, 150, 62},
	TwoTurnShown{raw(Effect::Dive), 229, 132, 54},
	TwoTurnShown{raw(Effect::Bounce), 232, 66, 14},
	TwoTurnShown{raw(Effect::ShadowForce), 1082, 68, 54},
	TwoTurnShown{raw(Effect::SolarBeam), 214, 180},
	TwoTurnShown{raw(Effect::RazorWind), 211, 174},
	TwoTurnShown{raw(Effect::SkyAttack), 220, 118},
	TwoTurnShown{raw(Effect::SkullBash), 217, 154},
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

// Present's heal: a hit with no harm and no substitute in its way (battle-moves-2.md, Present).
static bool gives(const sim::battle::Data &data, const sim::battle::Action &action) {
	return action.move < data.moves.size() && data.moves[action.move].effect == raw(Effect::Present) && action.hit &&
		   action.outcome == sim::battle::Outcome::Lands && action.damage == 0 && action.decoy == sim::battle::Decoy::None;
}

// Whether the action plays its animation's second form.
static bool strikes(const sim::battle::Data &data, const sim::battle::Action &action) {
	return (twoTurnShown(data, action.move) != nullptr && !leaves(data, action)) ||
		   action.bides == sim::battle::Action::Bides::Frees || gives(data, action);
}

static bool animated(const MoveSounds *sounds, const Pacing &pacing, const sim::battle::Action &action) {
	return sounds != nullptr && pacing.move != pacing.moveNoScene && action.move < sounds->front().size();
}

const MoveSoundList &soundsFor(const MoveSounds *sounds, const Pacing &pacing, const sim::battle::Data &data,
							   const sim::battle::Action &action) {
	static const MoveSoundList none;
	const std::size_t row = (action.battler & 1u) + (strikes(data, action) ? kSecondForm : 0);
	return animated(sounds, pacing, action) && action.move < (*sounds)[row].size() ? (*sounds)[row][action.move] : none;
}

std::optional<Beat> picturesFor(const MoveSounds *sounds, const Pacing &pacing, const sim::battle::Data &data,
								const sim::battle::Action &action) {
	if (!animated(sounds, pacing, action)) {
		return std::nullopt;
	}
	Beat beat{.kind = Beat::Kind::Pictures, .side = action.battler, .number = action.move};
	beat.entry = strikes(data, action) ? 1 : 0;
	beat.other = action.target;
	beat.stat = static_cast<std::uint8_t>(action.told);
	return beat;
}

void playLeaving(const StageTeller &teller, const sim::battle::Action &action, const TwoTurnShown &shown, const Beat &said,
				 const MoveSoundList &sounds, const std::optional<Beat> &pictures) {
	std::deque<Beat> &beats = teller.beats;
	const std::uint8_t battler = action.battler;
	std::uint32_t now = 0;
	const auto at = [&](std::uint32_t frame, const Beat &beat) {
		if (frame > now) {
			beats.push_back(wait(frame - now));
			now = frame;
		}
		beats.push_back(beat);
	};
	const bool animated = !sounds.empty(), drawn = animated && pictures;
	if (drawn) {
		beats.push_back(*pictures);
	}
	for (const formats::move_animation::Sound &s : sounds) {
		at(leadOf(s) + s.frame, beatOf(s, 0, battler));
	}
	const std::uint32_t last = now;
	if (drawn) {
		at(last + shown.lineAt, {.kind = Beat::Kind::PicturesEnd, .frames = kLongestPictures});
	}
	if (shown.gone) {  // the pictures hide the user themselves: an Away beat before their end would take it out of them
		at(animated && !drawn ? last + *shown.gone : now, awayBeat(battler, true));
	}
	at(animated && !drawn ? last + shown.lineAt : now, said);
	bool waits = false;
	tellStages(teller, action, waits, {});  // Skull Bash's rise
}

void playBack(std::deque<Beat> &beats, bool sounded, std::uint8_t battler) {
	const bool drawn = !beats.empty() && beats.back().kind == Beat::Kind::PicturesEnd;
	beats.insert(beats.end() - (sounded ? drawn ? 2 : 1 : 0), awayBeat(battler, false));  // before the wait after the last sound
}

void playDrivenOff(std::deque<Beat> &beats, const sim::battle::Data &data, const sim::battle::Action &action) {
	const bool drawn = !beats.empty() && beats.back().kind == Beat::Kind::PicturesEnd;
	if (const auto gone = goneBy(data, action); drawn && landed(action) && gone) {
		beats.push_back(awayBeat(*gone, true));
	}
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

constexpr std::uint32_t kBerryDrainAt = 186, kBerryAfterDrain = 6;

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

void playEating(std::deque<Beat> &beats, const Pacing &pacing, std::uint32_t until) {
	if (pacing.move == pacing.moveNoScene) {
		return;
	}
	std::uint32_t now = 0;
	for (const auto &[at, number] : kBerrySounds) {
		beats.push_back(wait(at - now));
		beats.push_back(sound(number));
		now = at;
	}
	beats.push_back(wait(until - now));
}

void playBerry(std::deque<Beat> &beats, const BattleText &text, const Pacing &pacing, std::uint8_t battler,
			   std::uint16_t form, std::size_t nameLength, std::uint16_t item, std::uint16_t hp) {
	playEating(beats, pacing, kBerryDrainAt);
	beats.push_back({Beat::Kind::Drain, 0, 0, battler, hp, 0});
	beats.push_back(wait(kBerryAfterDrain));
	Beat said = line(text, pacing, kBattleBank, static_cast<std::uint16_t>(kRestoredWith + form), battler, kBerryHold,
					 nameLength, itemName(text, item).size());
	said.item = item;
	beats.push_back(said);
}

static std::vector<std::uint16_t> statName(const Beat &line, const BattleText &text) {
	return line.stat < text.stages.size() ? text.stages[line.stat] : std::vector<std::uint16_t>{};
}

// The word a line has for the status `bits`.
static std::vector<std::uint16_t> ailmentName(std::uint32_t bits, const BattleText &text) {
	using namespace sim::battle;
	constexpr std::array<std::uint32_t, 7> kWords{kSleepBits, kPoisoned | kBadlyPoisoned, kBurned, kParalysed, kFreezeBit, kCuredConfusion, kCuredLove};  // bank 219's order
	const auto word = static_cast<std::size_t>(std::ranges::find_if(kWords, [&](std::uint32_t w) { return (bits & w) != 0; }) - kWords.begin());
	return word < std::min(kWords.size(), text.ailments.size()) ? characters(text.ailments[word]) : std::vector<std::uint16_t>{};
}

std::vector<std::uint16_t> secondBuffer(const Beat &line, const BattleText &text) {
	if (line.move != 0 && line.ability == 0) {  // an ability's line names the move after it
		return line.move < text.movesInLines.size() ? characters(text.movesInLines[line.move]) : std::vector<std::uint16_t>{};
	}
	if (line.species != 0) {
		return line.species < text.species.size() ? characters(text.species[line.species]) : std::vector<std::uint16_t>{};
	}
	if (line.ability != 0) {
		return line.ability < text.abilities.size() ? characters(text.abilities[line.ability]) : std::vector<std::uint16_t>{};
	}
	if (line.stat != 0 && line.item == 0) {  // else the item's, and the stat after it
		return statName(line, text);
	}
	return line.item != 0 ? itemName(text, line.item) : numberCodes(line.number);
}

void laterBuffers(MessageBuffers &buffers, const Beat &line, const BattleText &text,
				  const std::function<std::vector<std::uint16_t>(std::uint8_t)> &name) {
	std::size_t next = line.ability != 0 ? 2 : 1;
	if (line.other != sim::battle::kNoBattler) {
		buffers[next++] = name(line.other);
		if (line.item != 0) {
			buffers[next++] = itemName(text, line.item);
			if (line.moveFirst) {
				std::swap(buffers[1], buffers[2]);
				return;
			}
		}
	}
	if (line.otherAbility != 0) {
		buffers[next++] = secondBuffer({.ability = line.otherAbility}, text);
	}
	if (line.type != 0 && line.type <= text.types.size()) {
		buffers[2] = characters(text.types[line.type - 1u]);
	}
	if (line.otherMove != 0) {
		buffers[2] = secondBuffer({.move = line.otherMove}, text);
	}
	if (line.cured != 0) {
		buffers[next] = ailmentName(line.cured, text);
	}
	if (line.stat != 0 && line.item != 0) {
		buffers[2] = statName(line, text);
	} else if (line.stat != 0 && line.ability != 0) {
		buffers[next] = statName(line, text);
	} else if (line.move != 0 && line.ability != 0) {
		buffers[next] = secondBuffer({.move = line.move}, text);
	} else if (line.move != 0 && line.other != sim::battle::kNoBattler) {
		buffers[next] = secondBuffer({.move = line.move}, text);
	} else if (line.move != 0 && line.number != 0) {
		buffers[next] = numberCodes(line.number);  // the PP a move lost
	}
	if (line.flavour != 0 && line.flavour <= text.flavours.size()) {
		buffers[2] = characters(text.flavours[line.flavour - 1u]);
	}
	if (line.moveFirst && line.move != 0 && line.item != 0) {  // an item and the move, with no battler
		buffers[0] = itemName(text, line.item);
	} else if (line.moveFirst) {
		std::swap(buffers[0], buffers[1]);
	}
}

void playMarshThrow(BattleScreen &screen, const sim::battle::Turn::Marsh &marsh, const BattleText &text,
					const Pacing &pacing) {
	struct Lines {
		sim::battle::MarshAction action;
		std::uint16_t threw, both, one;  // the second line by which of the catch and flee bytes the draw moves
		std::uint32_t frames;            // from the first line to the second, the throw's animation in it
	};
	using sim::battle::MarshAction;
	constexpr std::array<Lines, 2> kLines{{{MarshAction::Bait, 851, 852, 853, 466}, {MarshAction::Mud, 854, 855, 856, 326}}};
	const auto *lines = std::ranges::find(kLines, *marsh.threw, &Lines::action);
	if (lines == kLines.end()) {
		return;
	}
	const std::uint16_t species = screen.shown.battlers[1].species;
	Beat threw = line(text, pacing, kBattleBank, lines->threw, kPlayerSide, 0, screen.playerName.size(),
					  secondBuffer({.species = species}, text).size());
	threw.species = species;
	threw.frames = std::max(lines->frames, threw.out);
	screen.beats.push_back(threw);
	const std::uint16_t answer = marsh.pick != 0 ? lines->both : lines->one;
	screen.beats.push_back(line(screen, text, pacing, kBattleBank, answer, 1, pacing.hold));
}

void playLevel(std::deque<Beat> &beats, Beat grew, const sim::battle::Gain &gain, std::size_t k, const Pacing &pacing) {
	// From the letters being out: the jingle, and the first window as it ends.
	constexpr std::uint32_t kJingleAt = 2, kWindowAt = 180, kAfterWindows = 6;
	constexpr std::uint16_t kLevelJingle = 1155;
	if (k + 1 >= gain.stats.size()) {
		beats.push_back(grew);
		return;
	}
	const auto &before = gain.stats[k], &after = gain.stats[k + 1];
	grew.frames = grew.out + kJingleAt;
	beats.push_back(grew);
	beats.push_back(sound(kLevelJingle));
	beats.push_back(wait(kWindowAt - kJingleAt));
	Beat window{.kind = Beat::Kind::Stats, .frames = pacing.waited, .number = 1};
	for (std::size_t row = 0; row < after.size(); ++row) {
		window.stats[row] = static_cast<std::uint16_t>(after[row] - std::min(after[row], before[row]));
	}
	beats.push_back(window);
	beats.push_back(sound(kPageSound));
	window.number = 0;
	window.stats = after;
	beats.push_back(window);
	beats.push_back(sound(kPageSound));
	beats.push_back(wait(kAfterWindows));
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

std::optional<Battler> benched(const BattleState &state, std::uint8_t side, std::uint8_t member) {
	const auto &places = side == 0 ? state.playerBenchMember : state.reserveMember;
	const auto end = places.begin() + std::min<std::ptrdiff_t>(side == 0 ? state.playerReserves : state.reserves, std::ssize(places));
	const auto at = std::find(places.begin(), end, member);
	const auto &bench = side == 0 ? state.playerBench : state.reserve;
	return at == end ? std::nullopt : std::optional(bench[static_cast<std::size_t>(at - places.begin())]);
}

}  // namespace battle_parts

namespace {

// Party member `member`'s experience (battle-view.md, Playing): its line, then each level reached and the moves it
// brings. The fighter's bar fills on the way; one on the bench has the lines alone.
// `risen`: what the member already gained this turn.
struct Risen {
	std::uint32_t experience = 0;
	std::uint8_t levels = 0;
};

void playGain(BattleScreen &screen, const sim::battle::Gain &gain, std::uint8_t member, const BattleText &text,
			  const Pacing &pacing, Risen &risen) {
	const bool fighter = member == screen.fighting && !screen.coming;
	if (gain.experience == 0 || (!fighter && member >= screen.party.size())) {
		return;
	}
	const Battler &gainer = fighter ? screen.shown.battlers[0] : screen.party[member];
	const auto side = static_cast<std::uint8_t>(fighter ? 0 : kFirstMember + member);
	const std::size_t nameLength = battlerName(gainer, text).size();
	const bool traded = fighter ? screen.traded : gainer.trainerId != screen.trainerId;
	const auto first = static_cast<std::uint8_t>(gainer.level + risen.levels);
	std::uint8_t level = first;
	const std::uint32_t from = screen.exp + risen.experience;
	risen.experience += gain.experience;
	risen.levels = static_cast<std::uint8_t>(risen.levels + gain.levels);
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
		playLevel(screen.beats, grew, gain, static_cast<std::size_t>(level - first) - 1, pacing);
		playLearnt(screen.beats, gain, level, side, nameLength, member, text, pacing);
	};
	if (!fighter) {
		for (std::uint8_t k = 0; k < gain.levels; ++k) {
			reach();
		}
		return;
	}
	const std::uint32_t to = from + gain.experience;
	while (screen.growth && level < 100) {
		const std::uint32_t next = (*screen.growth)[level + 1];
		screen.beats.push_back({Beat::Kind::Exp, 0, 0, 0, 0, 0, 0, std::min(to, next)});
		if (to < next) {
			break;
		}
		reach();
	}
}

// The members that come in during a turn (battle-view.md, Who comes in). While its beats are made the newcomer is in
// `shown`, so that the lines after it have its name and types; `finish` puts back who is drawn as the beats begin.
class Newcomers {
public:
	Newcomers(BattleScreen &screen, const sim::battle::Turn &turn, const std::optional<BattleState> &after,
			  std::array<std::uint16_t, 2> &hp, const StageTeller &teller)
		: screen_(screen), after_(after), hp_(hp), teller_(teller), before_(screen.shown), forced_{turn.playerForcedIn, turn.forcedIn}, turn_(turn) {
		screen_.entering = {};
		screen_.enteringLooks.reset();
		screen_.nextFoe.reset();
		if (turn.enemySwitched) {
			enter(1, *turn.enemySwitched);
		}
	}
	// After `action`: who it forced or passed in.
	void afterAction(const sim::battle::Data &data, const sim::battle::Action &action) {
		for (std::uint8_t side = 0; side < 2; ++side) {
			if (forced_[side] && emptiedBy(data, action) == side) {
				bring(side, dragsOut(data, action), turn_.gaveItself[side].has_value());
			}
		}
	}
	void afterActions() {
		for (std::uint8_t side = 0; side < 2; ++side) {
			if (forced_[side]) {
				bring(side, false, false);
			}
		}
	}
	// The trainer's member that falls to Spikes or the rocks as it is sent in after a faint; the next has the row of balls and the
	// question.
	void fell(const sim::battle::Turn::Fallen &fallen) {
		push(1, fallen.as);
		screen_.shown.battlers[1] = fallen.as;
		screen_.shown.arrivals[1] = {.species = fallen.as.species, .rocks = static_cast<std::uint16_t>(fallen.as.hp - fallen.pricked), .pricked = fallen.pricked};
		in_[1] = fallen.member;
		const auto &names = screen_.trainerNames;
		if (!names[1].empty()) {  // a Frontier's trainer has no name in the bank
			Beat said{.bank = kBattleBank, .entry = kSentOut, .side = kFoeTrainer};
			said.out = teller_.pacing.letter * lettersOf(teller_.text, kBattleBank, kSentOut,
														 {names[0].size(), names[1].size(), battlerName(fallen.as, teller_.text).size(), 0});
			said.frames = said.out + teller_.pacing.hold;
			screen_.beats.push_back(said);
		}
		tellComing(teller_, 1, std::array<std::uint8_t, 1>{0}, screen_.shown, fallen.as.hp);
		tellFall(teller_, 1);
		hp_[1] = 0;
	}
	// At the turn's end: the trainer's next Pokémon, and whoever's HP the beats did not bring to the battle's.
	void finish(bool switched) {
		screen_.shown = before_;
		if (!after_) {
			return;
		}
		const std::array<std::uint8_t, 2> members{after_->playerMember, after_->enemyMember};
		std::array<std::uint8_t, 2> drawn{switched ? members[0] : before_.playerMember, before_.enemyMember};
		screen_.shown = *after_;
		for (std::uint8_t side = 0; side < 2; ++side) {
			auto &entering = screen_.entering[side];
			const Battler &now = after_->battlers[side];
			if (in_[side] && *in_[side] == members[side]) {
				const std::uint16_t came = entering.back().hp;
				entering.back() = now;
				entering.back().hp = came;
			}
			if (in_[side].value_or(drawn[side]) != members[side] || hp_[side] != now.hp) {
				push(side, now);
				if (side == 1 && after_->kind == sim::battle::Kind::Trainer && in_[1].value_or(drawn[1]) != members[1]) {
					screen_.nextFoe = NextFoe{.row = nextRow(*after_)};
					screen_.beats.push_back({.kind = Beat::Kind::NextFoe});
				}
			}
			screen_.shown.battlers[side] = entering.empty() ? now : before_.battlers[side];
			screen_.shown.battlers[side].hp = before_.battlers[side].hp;
		}
	}
	[[nodiscard]] const BattleState &before() const { return before_; }

private:
	// The member forced or passed in, with what is said of it; `dragged` by Roar, `wished` in by Healing Wish.
	void bring(std::uint8_t side, bool dragged, bool wished) {
		enter(side, *std::exchange(forced_[side], std::nullopt));
		if (wished) {
			tellWish(teller_, side, hp_);
		}
		tellBrought(teller_, side, dragged, std::array<std::uint8_t, 1>{static_cast<std::uint8_t>(side ^ 1u)}, screen_.shown, hp_);
	}
	void enter(std::uint8_t side, std::uint8_t member) {
		const std::optional<Battler> bench = benched(before_, side, member);
		if (!bench && !after_) {
			return;
		}
		push(side, bench ? *bench : after_->battlers[side]);
		screen_.shown.battlers[side] = screen_.entering[side].back();
		in_[side] = member;
	}
	void push(std::uint8_t side, const Battler &in) {
		screen_.beats.push_back({.kind = Beat::Kind::Enter, .side = side,
								 .number = static_cast<std::uint32_t>(screen_.entering[side].size())});
		screen_.entering[side].push_back(in);
		hp_[side] = in.hp;
	}

	BattleScreen &screen_;
	const std::optional<BattleState> &after_;
	std::array<std::uint16_t, 2> &hp_;
	const StageTeller &teller_;
	BattleState before_;
	std::array<std::optional<std::uint8_t>, 2> forced_;
	const sim::battle::Turn &turn_;
	std::array<std::optional<std::uint8_t>, 2> in_;  // the last to come in, by party place
};

}  // namespace

void playTurn(BattleScreen &screen, const sim::battle::Turn &turn, const std::optional<BattleState> &after,
			  std::optional<sim::wild::Outcome> outcome, const sim::battle::Data &data, const BattleText &text,
			  const Pacing &pacing, const MoveSounds *sounds) {
	screen.shown.arrivals = after ? after->arrivals : decltype(after->arrivals){};
	std::array<std::uint16_t, 2> hp{screen.coming ? static_cast<std::uint16_t>(screen.coming->hp - lostToHazards(screen.shown, 0, *screen.coming))
												  : screen.shown.battlers[0].hp, screen.shown.battlers[1].hp};
	if (turn.thrown) {
		playThrow(screen, *turn.thrown, text, pacing);
	}
	if (turn.marsh && turn.marsh->threw) {
		playMarshThrow(screen, *turn.marsh, text, pacing);
	}
	if (turn.marsh && after) {
		screen.beats.push_back(line(screen, text, pacing, kBattleBank, kWatching, 1, pacing.hold));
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
	const StageTeller teller = tellerOf(screen, text, pacing);
	// A wild foe's end starts the victory's music at once, a trainer's after the experience (play-audio.md, The
	// battles' music).
	const bool won = outcome == sim::wild::Outcome::Won, wild = screen.shown.kind == sim::battle::Kind::Wild;
	bool gained = false, grown = false;
	std::array<Risen, 6> already{};  // by party place
	const auto gainsFrom = [&](std::size_t from, std::size_t to) {
		for (std::size_t k = from; k < std::min(to, turn.gains.size()); ++k) {
			playGain(screen, turn.gains[k].gain, turn.gains[k].member, text, pacing, already.at(turn.gains[k].member));
		}
	};
	const auto gain = [&] {
		if (std::exchange(gained, true)) {
			return;
		}
		if (won && wild) {
			screen.beats.push_back({Beat::Kind::Victory});
		}
		if (!turn.gains.empty()) {
			gainsFrom(turn.wishGains, turn.fallen.empty() ? turn.gains.size() : turn.fallen.front().gains);
		} else if (turn.gain) {
			playGain(screen, *turn.gain, screen.fighting, text, pacing, already.at(screen.fighting));
		}
	};
	tellAids(teller, turn, true, hp);
	if (screen.coming && hp[0] == 0) {  // the newcomer fell to the rocks
		tellFall(teller, 0);
	}
	Newcomers newcomers(screen, turn, after, hp, teller);
	if (turn.enemySwitched) {
		tellComing(teller, 1, std::array<std::uint8_t, 1>{0}, screen.shown, hp[1]);
		hp[1] = static_cast<std::uint16_t>(hp[1] - lostToHazards(screen.shown, 1, screen.shown.battlers[1]));
		if (hp[1] == 0) {
			tellFall(teller, 1);
			gain();
		}
	}
	tellAids(teller, turn, false, hp);
	const sim::battle::Action *last = nullptr;
	for (const sim::battle::Action &action : turn.actions) {
		if (action.foreseen) {
			break;  // the last, told at the turn's end
		}
		if (const auto *done = std::exchange(last, &action)) {
			newcomers.afterAction(data, *done);
		}
		tellBefore(teller, turn, static_cast<std::size_t>(&action - turn.actions.data()), hp, data, sounds);
		const std::uint8_t self = action.battler & 1, other = self ^ 1;
		const std::uint16_t form = formOf(self, screen.shown);
		const MoveSoundList &heard = soundsFor(sounds, pacing, data, action);
		const std::optional<Beat> pictures = picturesFor(sounds, pacing, data, action);
		const TwoTurnShown *twoTurn = twoTurnShown(data, action.move);
		if (leaves(data, action)) {
			playLeaving(teller, action, *twoTurn,
						line(screen, text, pacing, kBattleBank, static_cast<std::uint16_t>(twoTurn->line + form), self, pacing.hold),
						heard, pictures);
			eat(self);
			continue;
		}
		const formats::move::Move *move = action.move < data.moves.size() ? &data.moves[action.move] : nullptr;
		const std::uint32_t factor = move != nullptr && move->power > 0 ? effectiveness(move->type, screen.shown.battlers[other], data) : 100;
		// A move that misses or does nothing has no animation (battle-view.md, Playing).
		const bool lands = landed(action) && factor != 0;
		// One that finds a stage at its limit or kept says so first, and is then animated if another moves.
		bool stays = tellsFirst({&action, 1});
		const bool waits = stays || numbered(action, data);
		const std::uint8_t sayer = beginner(action) & 1;
		const Beat says = usedLine(action, formOf(sayer, screen.shown));
		const Beat used = line(screen, text, pacing, says.bank, says.entry, sayer,
							   lands && !waits ? usedHold(pacing, data, action.move) : pacing.statusNoScene);
		playUsed(screen.beats, used, lands && !waits ? heard : MoveSoundList{}, crierOf(screen.shown.battlers[self], pacing), self,
				 lands && !waits ? pictures : std::nullopt);
		playDrivenOff(screen.beats, data, action);
		if (twoTurn != nullptr) {
			playBack(screen.beats, lands && !heard.empty(), self);
		}
		const auto animate = [&] {
			playUsed(screen.beats, wait(usedHold(pacing, data, action.move)), heard, crierOf(screen.shown.battlers[self], pacing), self, pictures);
		};
		if (numbered(action, data)) {
			tellNumber(teller, action);
			if (lands) {
				animate();
			}
		}
		if (!landed(action)) {
			tellFailure(teller, action, hp);
			tellSpent(teller, action, hp);
			eat(self);
			continue;
		}
		tellHit(teller, action, factor, hp, animate, struckItems(teller, turn, static_cast<std::size_t>(&action - turn.actions.data()), hp));
		tellRoused(teller, action, other);
		tellBegun(teller, action, data, hp);
		tellHalts(teller, turn, static_cast<std::size_t>(&action - turn.actions.data()), hp, true);
		tellStages(teller, action, stays, animate);
		tellGiven(teller, action, hp);
		const bool costFall = tellTouchLosses(teller, turn, static_cast<std::size_t>(&action - turn.actions.data()), hp);
		eat(self);
		eat(other);
		tellFalls(teller, action, hp, hp[other] == 0, costFall);
		if (turn.gaveItself[self] && emptiedBy(data, action) == self) {  // Healing Wish's user falls before its next comes in
			tellWished(teller, self, hp);
			gainsFrom(0, self == 1 ? turn.wishGains : 0);
		}
		if (hp[other] == 0) {
			break;
		}
	}
	newcomers.afterActions();
	tellHalts(teller, turn, turn.actions.size(), hp);
	for (const std::uint8_t b : {std::uint8_t{0}, std::uint8_t{1}}) {
		if (!eatsAtEnd(turn, b)) {
			eat(b);
		}
	}
	const bool told = std::ranges::any_of(turn.ends, [](const auto &e) {
		return e.kind == sim::battle::Turn::EndStep::Kind::Gains;
	});
	if (hp[1] == 0 && !told) {  // else as the turn's end tells of it
		gain();
	}
	const auto who = [&](std::uint8_t b) -> const Battler & {
		return b == 0 && screen.coming ? *screen.coming : screen.shown.battlers[b];
	};
	playEnds({.beats = screen.beats, .hp = hp, .who = who, .form = [&](std::uint8_t b) { return formOf(b, screen.shown); },
			  .eat = eat, .gains = [&](const sim::battle::Turn::EndStep &step) {
				  const std::size_t before = screen.beats.size();
				  gain();
				  // The last level's HP shows at once, as the steps after it go on from there.
				  const auto risen = std::find_if(screen.beats.rbegin(), screen.beats.rend() - static_cast<std::ptrdiff_t>(before),
												  [](const Beat &b) { return b.kind == Beat::Kind::Level; });
				  if (risen != screen.beats.rend() - static_cast<std::ptrdiff_t>(before) && step.maxHp != 0) {
					  risen->hp = hp[0] = step.hp;
					  risen->number = step.maxHp;
					  grown = true;
				  }
			  },
			  .foreseen = [&](const sim::battle::Turn::EndStep &step) { tellForeseen(teller, turn.actions.at(step.count), hp); }},
			 turn.ends, text, pacing);
	gain();
	for (std::size_t k = 0; k < turn.fallen.size(); ++k) {
		newcomers.fell(turn.fallen[k]);
		gainsFrom(turn.fallen[k].gains, k + 1 < turn.fallen.size() ? turn.fallen[k + 1].gains : turn.gains.size());
	}
	if (won && !wild) {
		screen.beats.push_back({Beat::Kind::Victory});
	}
	if (outcome == sim::wild::Outcome::Ran) {
		// By who left, or for want of a ball (battle.md, A roamer's flight and The Great Marsh's battle).
		const bool foeFled = turn.foeFled || (turn.marsh && turn.marsh->fled);
		const bool ballsOut = turn.marsh && turn.marsh->ballsOut;
		const std::uint16_t words = foeFled ? kFoeFled : ballsOut ? kNoBallsLeft : kGotAway;
		if (!turn.ran || !tellSlipped(tellerOf(screen, text, pacing), screen.bars)) {
			screen.beats.push_back(line(screen, text, pacing, kBattleBank, words, foeFled ? 1 : 0, pacing.hold));
		}
	}
	// PP and stages as the turn left them; HP is drawn as the beats drain it.
	newcomers.finish(screen.coming.has_value());
	if (after) {
		const BattleState &before = newcomers.before();
		if (!screen.coming && screen.growth && turn.gain) {
			screen.shown.battlers[0].level = before.battlers[0].level;  // its Level beats raise it
			if (grown) {
				screen.shown.battlers[0].maxHp = before.battlers[0].maxHp;
			}
		}
		if (screen.coming) {
			// The fighter stays drawn until its SendIn beat.
			if (!turn.playerForcedIn) {
				const std::uint16_t comingHp = screen.coming->hp;
				screen.coming = after->battlers[0];
				screen.coming->hp = comingHp;
			}
			screen.shown.battlers[0] = before.battlers[0];
		}
		settleAway(screen.beats, screen.away, *after, data);
	}
	screen.ending = screen.ending || !after;
	playDolls(screen.beats, screen.dolls, after);
}

}  // namespace pt::apps
