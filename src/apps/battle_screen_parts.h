#pragma once

// What battle_screen*.cpp share and nothing else uses: the messages, sounds and cries the battle screens queue, their
// timing, and the HP drain's frames.

#include <algorithm>
#include <array>
#include <deque>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "apps/battle_screen.h"
#include "apps/menu_draw.h"
#include "assets/battle_art.h"
#include "formats/sound.h"
#include "sim/options.h"

namespace pt::apps::battle_parts {

using input::Action;

using rom::Error;

using rom::Result;

using sim::battle::Battler;

using sim::battle::BattleState;

// Entries of the battle's bank (battle-view.md, Playing). A message about a battler has three forms, the player's,
// a wild one's and a trainer's, one after another.
constexpr std::uint16_t kWildAppeared = 965, kChallenged = 969, kSentOut = 972, kWithdrew = 989, kTrainerUsed = 858, kGo = 979, kWhatWill = 921, kCommandWords = 924, kPpWord = 938,
						kHpNumbers = 937, kMissed = 12, kNoEffect = 27, kFainted = 30, kCritical = 774,
						kNotVery = 779, kSuper = 780, kGotAway = 781, kFoeFled = 784, kNoBallsLeft = 850, kWatching = 849, kNoRunning = 793, kCantEscape = 794, kPreventsEscape = 40, kGained = 1,
						kNoItems = 593, kForfeitQuestion = 955, kForfeited = 956, kYesNoWords = 940,
						kBoosted = 2, kGrew = 3, kLearnt = 4, kSwitchQuestion = 835, kSwitchWords = 1215, kCancelWord = 928, kThrew = 857, kBrokeFree = 863, kCaught = 867;
// A double battle's opening: two trainers' challenge, one trainer's two Pokémon, two trainers' and the player's.
constexpr std::uint16_t kBothChallenged = 992, kSentBoth = 973, kWildPair = 967, kPartnerAndGo = 993, kEachSent = 991, kGoBoth = 978;

// Where a menu's four entries are drawn, in rows of two (Fight and Bag over Pokémon and Run; the moves; the double
// battle's targets): each column's and row's text, its left edge and top. The cursor is drawn kCursorLead to the left
// of the text. An entry takes the mouse from its cursor across `width` and kEntryHeight down (controls.md, The PC
// interface).
struct EntryGrid {
	std::array<std::int64_t, 2> columns, rows;
	std::int64_t width;
	[[nodiscard]] constexpr std::int64_t x(std::uint8_t entry) const { return columns[entry % 2]; }
	[[nodiscard]] constexpr std::int64_t y(std::uint8_t entry) const { return rows[(entry / 2) % 2]; }
};
constexpr std::int64_t kCursorLead = 8, kEntryHeight = 16;
constexpr EntryGrid kCommandGrid{{160, 208}, {156, 172}, 48}, kMoveGrid{{24, 96}, {156, 172}, 72},
					kTargetGrid{{24, 152}, {156, 172}, 128};

// The entry of `grid` under the pointer, over a picture of one DS screen; none off them.
[[nodiscard]] inline std::optional<std::uint8_t> entryAt(const EntryGrid &grid, const input::Pointer &pointer) {
	if (!pointer.at) {
		return std::nullopt;
	}
	const double x = static_cast<double>((*pointer.at)[0]) * kScreenWidth;
	const double y = static_cast<double>((*pointer.at)[1]) * kScreenHeight;
	for (std::uint8_t entry = 0; entry < 4; ++entry) {
		const auto left = static_cast<double>(grid.x(entry) - kCursorLead), top = static_cast<double>(grid.y(entry));
		if (x >= left && x < left + static_cast<double>(grid.width) && y >= top && y < top + kEntryHeight) {
			return entry;
		}
	}
	return std::nullopt;
}

// The pointer on a menu of four entries as the presses it stands for (controls.md, The PC interface): the mouse moved
// over an entry puts the cursor there; a click on one puts it there and confirms, and nothing else is pressed.
[[nodiscard]] inline input::Actions pointAt(const EntryGrid &grid, std::uint8_t &cursor, input::Actions pressed,
											const input::Pointer &pointer) {
	const std::optional<std::uint8_t> entry = entryAt(grid, pointer);
	if (entry && (pointer.moved || pointer.clicked)) {
		cursor = *entry;
	}
	if (entry && pointer.clicked) {
		pressed.reset();
		pressed.set(static_cast<std::size_t>(Action::Confirm));
	}
	return pressed;
}

// The move key pressed, Move1 to Move4 as slot 0 to 3; none without one.
[[nodiscard]] inline std::optional<std::uint8_t> moveKey(const input::Actions &pressed) {
	constexpr std::array kMoveKeys{Action::Move1, Action::Move2, Action::Move3, Action::Move4};
	for (std::uint8_t slot = 0; slot < kMoveKeys.size(); ++slot) {
		if (input::has(pressed, kMoveKeys[slot])) {
			return slot;
		}
	}
	return std::nullopt;
}

// Confirm alone: what a move key presses on the moves it opens.
[[nodiscard]] inline input::Actions confirmOnly() {
	input::Actions out;
	out.set(static_cast<std::size_t>(Action::Confirm));
	return out;
}

// From the end of the player's line in a wild battle to the throw, and how long a trainer without a name stands
// (ours: a Frontier battle's opening is not measured).
constexpr std::uint32_t kGoToThrow = 7, kUnnamedStands = 100;

// The throw's sounds and its frames from the throw's sound (battle-view.md, Catching).
constexpr std::uint16_t kThrowSound = 0x70A, kOpenSound = 0x708, kShakeSound = 0x5FE, kBreakSound = 0x706,
						kClickSound = 0x709;

constexpr std::array<std::pair<std::uint32_t, std::uint16_t>, 5> kDropSounds{
	{{186, 0x5E6}, {200, 0x5E6}, {212, 0x5E7}, {220, 0x5E8}, {224, 0x5E9}}};

constexpr std::uint32_t kThrowAfterLine = 8, kCaughtLineAfter = 54, kBreakToLine = 21, kBreakLeast = 72;

// A move's animation (play-audio.md, Move sounds): frames from its line's letters being out to its script's time 0,
// as Tackle's and Growl's opening commands wait; a sound of a script without them is `early` by the difference.
constexpr std::uint32_t kAnimationLead = MovePictures::kLead;
constexpr std::uint32_t leadOf(const formats::move_animation::Sound &s) { return static_cast<std::uint32_t>(static_cast<std::int32_t>(kAnimationLead) - s.early); }
// The frames a move's line stays after its last sound, at least: between the game's last sound and the hit there are 25
// to 85 (a guess for the moves not run).
constexpr std::uint32_t kAfterLastSound = 25;
// The frames after which a move's pictures are given up: no script drawn whole takes more.
constexpr std::uint32_t kLongestPictures = MovePictures::kLongest;

// Frames between a double battle's two foes' balls as it opens, and so their cries (battle-view.md, The delay before a
// cry).
constexpr std::uint32_t kDoubleCryGap = 25;

// A hit's sound by its effectiveness (play-audio.md, Hits).
constexpr std::uint16_t kHitSound = 1790, kNotVeryHitSound = 1789, kSuperHitSound = 1788;

constexpr std::uint16_t kBattleBank = kBattleMessages;

// The Great Marsh's commands in the battle bank (battle.md, The Great Marsh's battle), in the menu's order: BALL, BAIT,
// MUD and RUN, which the menu's four places choose (`likely`: the words are the bank's, the places not measured).
constexpr std::array<std::uint16_t, 4> kMarshWords{931, 932, 933, 936};

using MarshKind = sim::wild::Choice::Kind;

constexpr std::array<MarshKind, 4> kMarshChoices{MarshKind::Ball, MarshKind::Bait, MarshKind::Mud, MarshKind::Run};

// Character codes (text.md, Characters).
constexpr std::uint16_t kCapitalA = 0x12B, kSpace = 0x1DE;

inline std::uint16_t formOf(std::uint8_t side, const BattleState &state) {
	return side == 0 ? 0 : state.kind == sim::battle::Kind::Trainer ? 2 : 1;
}

// The same in a double battle: the player's form for 0 and 2.
inline std::uint16_t doubleForm(sim::battle::Kind kind, std::uint8_t battler) {
	return battler % 2 == 0 ? 0 : kind == sim::battle::Kind::Wild ? 1 : 2;
}

inline std::array<std::uint8_t, 4> rgba(std::uint16_t c) {
	const auto five = [&](int shift) { return static_cast<std::uint8_t>((c >> shift & 31) << 3 | (c >> shift & 31) >> 2); };
	return {five(0), five(5), five(10), 255};
}

inline const formats::Message *messageOf(const BattleText &text, std::uint16_t bank, std::uint16_t entry) {
	const std::vector<formats::Message> *b = bank == kBattleBank ? &text.battle : bank == kMoveUseMessages ? &text.moveUse
											: bank == kTrainerLines ? &text.trainerLines : nullptr;
	return b != nullptr && entry < b->size() ? &(*b)[entry] : nullptr;
}

// How many of a page's letters (apps::lettersOf) a box begun `frames` frames ago has printed, at `each` frames a letter
// and with no key held.
[[nodiscard]] std::size_t lettersAfter(const formats::Message &message, std::uint16_t page, const MessageBuffers &buffers,
									   std::uint8_t each, std::uint32_t frames);

// How many frames the message box has printed its line for (battle-view.md, Letters): the frames of the line's beat or
// of the new move's question. None, the whole text, for what stays once the beat is over and for a menu's line.
template <typename Screen>
std::optional<std::uint32_t> printingFor(const Screen &screen) {
	if (screen.learn) {
		return screen.learn->answer || screen.learn->row ? std::nullopt : std::optional{screen.learn->frame};
	}
	const bool line = screen.beatFrame > 0 && !screen.beats.empty() && screen.beats.front().kind == Beat::Kind::Line;
	return line ? std::optional{screen.beatFrame} : std::nullopt;
}

// The letters a line shows with buffers of these lengths.
inline std::uint32_t lettersOf(const BattleText &text, std::uint16_t bank, std::uint16_t entry, std::array<std::size_t, 4> lengths) {
	const formats::Message *m = messageOf(text, bank, entry);
	if (m == nullptr) {
		return 0;
	}
	std::uint32_t n = 0;
	for (const formats::Token &t : m->tokens) {
		n += t.kind == formats::Token::Kind::Character ? 1u
			 : t.kind == formats::Token::Kind::Command && t.code >> 8 == 0x01 && !t.params.empty() && t.params[0] < lengths.size()
				 ? static_cast<std::uint32_t>(lengths[t.params[0]])
				 : 0u;
	}
	return n;
}

inline Beat line(const BattleText &text, const Pacing &pacing, std::uint16_t bank, std::uint16_t entry, std::uint8_t side,
		  std::uint32_t after, std::size_t name, std::size_t second = 0) {
	const std::uint32_t out = lettersOf(text, bank, entry, {name, second}) * pacing.letter;
	const formats::Message *m = messageOf(text, bank, entry);
	const bool waits = m != nullptr && !m->tokens.empty() && m->tokens.back().kind == formats::Token::Kind::Layout &&
					   m->tokens.back().code == formats::text::pageWait;
	return {Beat::Kind::Line, bank, entry, side, 0, out + (waits ? pacing.waited : after), out};
}

// How long a move's line stays after its letters: its animation's, or with the scene OFF a status move's (kind 2)
// shorter than another's.
inline std::uint32_t usedHold(const Pacing &pacing, const sim::battle::Data &data, std::uint16_t move) {
	constexpr std::uint8_t kStatusKind = 2;
	const bool status = move < data.moves.size() && data.moves[move].kind == kStatusKind;
	return pacing.move == pacing.moveNoScene && status ? pacing.statusNoScene : pacing.move;
}

inline Beat line(const BattleScreen &screen, const BattleText &text, const Pacing &pacing, std::uint16_t bank,
		  std::uint16_t entry, std::uint8_t side, std::uint32_t after) {
	return line(text, pacing, bank, entry, side, after, battlerName(screen.shown.battlers[side], text).size());
}

inline std::vector<std::uint16_t> itemName(const BattleText &text, std::uint16_t item) {
	return item < text.items.size() ? characters(text.items[item]) : std::vector<std::uint16_t>{};
}

inline Beat sound(std::uint16_t id, std::int8_t pan = 0) {
	return {Beat::Kind::Sound, 0, 0, 0, 0, 0, 0, id, 0, pan};
}

// The game's pan of battler `side`'s place: the player's side on the left.
inline std::int8_t panOf(std::uint8_t side) {
	return (side & 1) == 0 ? kCryPanPlayer : kCryPanFoe;
}

// The number `battler` cries as (play-audio.md, Cries).
inline std::uint16_t cryOf(const Battler &battler) { return formats::sound::cryNumber(battler.species, battler.form); }

// A move's user as its animation has it cry: the number, and the frames its wave lasts, 0 for not known.
struct Crier {
	std::uint16_t number = 0;
	double frames = 0;
};
Crier crierOf(const Battler &battler, const Pacing &pacing);
// Sets the pacing's lengths; without them a cry holds its move as long as most do, and a sound does not.
void readSoundFrames(Pacing &pacing, const fs::Tree &tree);

// The cry of `number` (cryOf), in `mode`, from `side`'s place.
inline Beat cry(std::uint16_t number, std::uint8_t mode, std::uint8_t side) {
	return {Beat::Kind::Cry, 0, mode, side, 0, 0, 0, number};
}

// The sound of a hit on battler `target` whose effectiveness is `factor` percent, from the target's place.
inline Beat hitSound(std::uint32_t factor, std::uint8_t target) {
	return sound(factor > 100 ? kSuperHitSound : factor < 100 ? kNotVeryHitSound : kHitSound, panOf(target));
}

// A Sound beat heard: unpanned with `sounds`, else with `panned`.
inline void hear(std::vector<std::uint16_t> &sounds, std::vector<PannedSound> &panned, const Beat &beat) {
	if (beat.pan == 0 && beat.sweep.every == 0) {
		sounds.push_back(static_cast<std::uint16_t>(beat.number));
	} else {
		panned.push_back({static_cast<std::uint16_t>(beat.number), beat.pan, beat.sweep});
	}
}

// Does what `beat` asks for, if it is one of those that take no frame, but for Foe; whether it is.
template <typename Screen>
bool heard(Screen &screen, const Beat &beat) {
	switch (beat.kind) {
	case Beat::Kind::Sound:
		hear(screen.sounds, screen.panned, beat);
		return true;
	case Beat::Kind::Cry:
		screen.cries.push_back({static_cast<std::uint16_t>(beat.number), static_cast<std::uint8_t>(beat.entry), panOf(beat.side)});
		return true;
	case Beat::Kind::Stop:
		screen.stopped.push_back(static_cast<std::uint16_t>(beat.number));
		return true;
	case Beat::Kind::Victory:
		screen.won = true;
		return true;
	case Beat::Kind::Pictures:
	case Beat::Kind::Scene:
		screen.asksPictures = beat;
		return true;
	case Beat::Kind::Doll:
		screen.dolls[beat.side % screen.dolls.size()] = static_cast<Doll>(beat.number);
		return true;
	case Beat::Kind::PicturesEnd:
		if (beat.entry != 0 && screen.asksPictures) {
			return false;  // they start this frame
		}
		if (screen.moving && !(beat.entry != 0 && screen.moving->ended() && screen.moving->sinceEnd() >= beat.entry)) {
			return false;
		}
		screen.beatFrame = 0;
		return true;
	case Beat::Kind::Away:
		screen.away[beat.side % screen.away.size()] = beat.number != 0;
		return true;
	default:
		return false;
	}
}

// One frame of a Trainer beat; whether it was the last.
template <typename Screen>
bool slideTrainer(Screen &screen, const Beat &beat, const Pacing &pacing) {
	const std::uint32_t gone = std::min(++screen.beatFrame, pacing.trainerSlide);
	const bool finished = gone == pacing.trainerSlide;
	screen.trainerShown = beat.side;
	screen.trainerOff = beat.number != 0 ? pacing.trainerSlide - gone : gone;
	if (finished && beat.number == 0) {
		screen.trainerOff.reset();
	}
	return finished;
}

// A Pokémon appears with a weak cry at half its HP or less (play-audio.md, Cries).
inline std::uint8_t appearingCry(const Battler &battler) {
	return 2 * std::uint32_t{battler.hp} <= battler.maxHp ? kCryWeak : kCryPlain;
}

// `battler` stands there on `side`: it cries, now or after its species' delay.
template <typename Screen>
void appears(Screen &screen, const Battler &battler, std::uint8_t side, const Pacing &pacing) {
	const Cry now{cryOf(battler), appearingCry(battler), panOf(side)};
	const std::uint32_t frames = cryWait(pacing, battler.species, side);
	if (frames == 0) {
		screen.cries.push_back(now);
	} else {
		screen.lateCries.push_back({now, frames});
	}
}

// One frame of the cries that wait.
template <typename Screen>
void stepLateCries(Screen &screen) {
	for (LateCry &late : screen.lateCries) {
		if (--late.frames == 0) {
			screen.cries.push_back(late.cry);
		}
	}
	std::erase_if(screen.lateCries, [](const LateCry &late) { return late.frames == 0; });
}

inline Beat part(OpeningPart which) {
	return {.kind = Beat::Kind::Opening, .number = static_cast<std::uint32_t>(which)};
}

inline Beat wait(std::uint32_t frames) {
	return {Beat::Kind::Wait, 0, 0, 0, 0, frames};
}

// The thrown ball's beats, timed from the throw's sound as the game's (battle-view.md, Catching). A catch shows three
// shakes whatever the draws.
template <typename Screen>
void playThrow(Screen &screen, const sim::battle::Turn::Throw &thrown, const BattleText &text, const Pacing &pacing, std::uint8_t target = 1) {
	Beat threw = line(text, pacing, kBattleBank, kThrew, kPlayerSide, kThrowAfterLine, screen.playerName.size(),
					  itemName(text, thrown.ball).size());
	threw.item = thrown.ball;
	threw.out = threw.frames;  // the throw is not cut short
	screen.beats.push_back(threw);
	const std::uint8_t shakes = thrown.caught ? 3 : std::min<std::uint8_t>(thrown.shakes, 3);
	Beat ball{Beat::Kind::Throw};
	ball.number = thrown.ball;
	ball.side = shakes;
	ball.entry = thrown.caught ? 1 : 0;
	const std::uint32_t sooner = BallThrow{.ball = thrown.ball}.earlier();
	// Each event at its frame from the throw's sound, in order; a Wait between each two.
	std::vector<std::pair<std::uint32_t, Beat>> events{{0, sound(kThrowSound)}, {0, ball}, {kOpenAt, sound(kOpenSound)},
														{kFoeGoneAt, {Beat::Kind::Foe, 0, 0, 0, 0, 0, 0, 0}}};
	for (const auto &[at, id] : kDropSounds) {
		events.emplace_back(at - sooner, sound(id));
	}
	for (std::uint8_t k = 0; k < shakes; ++k) {
		events.emplace_back(kFirstShakeAt + kShakeEvery * k - sooner, sound(kShakeSound));
	}
	std::uint32_t end = 0;
	if (thrown.caught) {
		end = kFirstShakeAt + kShakeEvery * (shakes - 1) + kClickAfterShake - sooner;
		events.emplace_back(end, sound(kClickSound));
		end += kCaughtLineAfter;
	} else {
		end = kBreakAt[shakes] - sooner;
		events.emplace_back(end, sound(kBreakSound));
		events.emplace_back(end + kOutAfterBreak, Beat{Beat::Kind::Foe, 0, 0, 0, 0, 0, 0, 1});
		const Battler &foe = screen.shown.battlers[target];
		const std::uint32_t late = cryWait(pacing, foe.species, target);
		events.emplace_back(end + kOutAfterBreak + kGrownAt + late, cry(cryOf(foe), appearingCry(foe), target));
		end += std::max({kBreakToLine + entranceWait(pacing, foe.species, target), kBreakLeast, kOutAfterBreak + kGrownAt + late});
	}
	std::uint32_t now = 0;
	for (const auto &[at, beat] : events) {
		if (at > now) {
			screen.beats.push_back(wait(at - now));
			now = at;
		}
		screen.beats.push_back(beat);
	}
	screen.beats.push_back(wait(end - now));
	if (thrown.caught) {
		screen.beats.push_back({Beat::Kind::Victory});
		screen.beats.push_back(line(text, pacing, kBattleBank, kCaught, target, pacing.hold, battlerName(screen.shown.battlers[target], text).size()));
	} else {
		screen.beats.push_back(line(text, pacing, kBattleBank, static_cast<std::uint16_t>(kBrokeFree + shakes), 0, pacing.hold,
								   battlerName(screen.shown.battlers[0], text).size()));
	}
}

// The move's factor against the battler, in tenths of tenths: 100 for normal (moves.md, Type table).
inline std::uint32_t effectiveness(std::uint8_t type, const Battler &target, const sim::battle::Data &data) {
	std::uint32_t factor = 100;
	const std::size_t rows = std::min(data.types.split, data.types.rows.size());
	for (std::size_t k = 0; k < (target.types[0] == target.types[1] ? 1u : 2u); ++k) {
		for (std::size_t r = 0; r < rows; ++r) {
			const formats::move::TypeRow &row = data.types.rows[r];
			if (row.attacker == type && row.defender == target.types[k]) {
				factor = factor * row.factor / 10;
			}
		}
	}
	return factor;
}

inline std::uint16_t hpOf(const BattleScreen &screen, std::size_t side) {
	return static_cast<std::uint16_t>((screen.drainHp[side] + 255) / 256);
}

// How a battler with no HP leaves the picture (battle-view.md, Playing): the rows its sprite has sunk, all of them once
// its fainted line shows or none is to come, and whether its box is gone.
struct Leaving {
	std::uint32_t sunk = assets::kSpriteSize;
	bool boxGone = true;
	bool operator==(const Leaving &) const = default;
};
Leaving leavingOf(const std::deque<Beat> &beats, std::uint32_t beatFrame, std::uint8_t battler);

// Which of the foes' trainers, 0 or 1, foe `battler` is: one trainer has both.
std::size_t trainerOf(const DoubleScreen &screen, std::uint8_t battler);
// A double battle's battler `battler` goes back or comes out from here on, or stands again.
Beat ownPart(std::uint8_t battler, OwnSwitch::Part which);
// `in` comes out of its ball for the player's side's battler `b`; the next beat is `after` frames from the line's last
// letter, and the cry's delay.
void sendOwn(DoubleScreen &screen, std::uint8_t b, const sim::battle::Battler &in, std::uint32_t after, const BattleText &text,
			 const Pacing &pacing);
// Everyone who comes in for a fallen one, `after` having them, one after the other in battler order.
void playComers(DoubleScreen &screen, const sim::battle::BattleState &after, const BattleText &text, const Pacing &pacing);

// What the names in `entry` stand for, a line of a double battle's opening or another with the foes' trainers' names.
MessageBuffers doubleOpeningNames(const DoubleScreen &screen, std::uint16_t entry, const BattleText &text);

// The party member `member` as `state` has it on `side`'s bench.
std::optional<Battler> benched(const BattleState &state, std::uint8_t side, std::uint8_t member);

// The battler whose place `action` can give to another member: its user's, for Baton Pass or U-turn, or its target's, for
// Roar and Whirlwind.
std::optional<std::uint8_t> emptiedBy(const sim::battle::Data &data, const sim::battle::Action &action);
// Whether it was dragged out: by Roar or Whirlwind.
bool dragsOut(const sim::battle::Data &data, const sim::battle::Action &action);
// The battler whose sprite a move's pictures leave away: Roar's target, Teleport's user.
std::optional<std::uint8_t> goneBy(const sim::battle::Data &data, const sim::battle::Action &action);

// Whether `a` and `b` are the same Pokémon.
inline bool sameOne(const Battler &a, const Battler &b) {
	return a.species == b.species && a.personality == b.personality;
}

// Does an Enter beat.
void enter(BattleScreen &screen, const Beat &beat);

// `picture` sunk `rows` behind its lowest drawn row.
formats::Image sunkPicture(const formats::Image &picture, std::uint32_t rows);

// Fast's HP at clock.now, from `hp`, the HP drawn; starts the drain's time on its first call.
std::uint32_t fastHp(std::optional<std::uint64_t> &start, std::uint32_t &from, std::uint32_t hp, const Beat &beat,
					 const DrainClock &clock);

// One frame of a Drain beat on `hp` (1/256) toward beat.hp; whether it is there.
bool drainFrame(std::uint32_t &hp, std::optional<std::uint64_t> &start, std::uint32_t &from, std::uint32_t &frame,
				const Beat &beat, std::uint32_t max, const Pacing &pacing, const DrainClock &clock);

// The move's line `used`, split where its animation's sounds come: the line until the first, then waits between them;
// the line stays shown through the waits. The animation starts as the line's letters are out, and with it its pictures
// (picturesFor), if any; what follows waits for their end. Its cry is `cries`'s (crierOf).
void playUsed(std::deque<Beat> &beats, Beat used, const std::vector<formats::move_animation::Sound> &sounds,
			  const Crier &cries, std::uint8_t side, const std::optional<Beat> &pictures = std::nullopt);

using MoveSoundList = std::vector<formats::move_animation::Sound>;

// How the screen shows a two-turn move (battle-view.md, Two-turn moves).
struct TwoTurnShown {
	std::uint16_t effect;
	std::uint16_t line = 0;                // the player's form of the line that ends its first turn; 0: not measured
	std::uint32_t lineAt = 0;              // frames from the first turn's last sound to it
	std::optional<std::uint32_t> gone{};   // and to the user's sprite leaving; none: it stays
};
const TwoTurnShown *twoTurnShown(const sim::battle::Data &data, std::uint16_t move);

// Whether `action` is a two-turn move's first turn: it aims at its own user.
bool leaves(const sim::battle::Data &data, const sim::battle::Action &action);

// The sounds of the action's animation; none with the battle scene OFF.
const MoveSoundList &soundsFor(const MoveSounds *sounds, const Pacing &pacing, const sim::battle::Data &data,
							   const sim::battle::Action &action);

// The Pictures beat of the action's animation; none with the battle scene OFF.
std::optional<Beat> picturesFor(const MoveSounds *sounds, const Pacing &pacing, const sim::battle::Data &data,
								const sim::battle::Action &action);
// A script the pictures are drawn whole of, with its effects' files; none for any other.
struct WholeScript {
	std::vector<formats::move_animation::Step> script;
	MovePictures::Files files;
};
std::optional<WholeScript> readWhole(rom::Bytes script, formats::move_animation::Form form, bool foe, const fs::Archive &effects,
									 bool atPartner = false);
// Starts the pictures the step asked for and steps those that play by one frame.
void stepPictures(std::optional<Beat> &asked, std::optional<MovePictures> &moving, bool doubles, const fs::Tree &tree,
				  const sim::battle::Data &data, std::span<const Battler> battlers, const Pacing &pacing);
// Puts what they do now on the stage, which must not outlive them.
void stageMove(BattleStage &stage, const std::optional<MovePictures> &moving);

// A two-turn move's first turn: its animation with no line, the user gone from the screen, then the line `said`, which waits
// for the animation's `pictures`, if any.
struct StageTeller;
void playLeaving(const StageTeller &teller, const sim::battle::Action &action, const TwoTurnShown &shown, const Beat &said,
				 const MoveSoundList &sounds, const std::optional<Beat> &pictures);

// What is told before action `i` of a turn: what halted others, and the move that called this one with its own animation
// (battle-view.md, A move that calls another).
void tellBefore(const StageTeller &teller, const sim::battle::Turn &turn, std::size_t i, std::span<std::uint16_t> hp,
				const sim::battle::Data &data, const MoveSounds *sounds);

// After playUsed of a two-turn move's strike: the user is back at its last sound.
void playBack(std::deque<Beat> &beats, bool sounded, std::uint8_t battler);

// After playUsed of a move that sends its target back: it does not come into view again once its animation is over.
void playDrivenOff(std::deque<Beat> &beats, const sim::battle::Data &data, const sim::battle::Action &action);

// Ends a turn's beats with every battler shown or gone as `after` has it; `away` is as the beats begin.
void settleAway(std::deque<Beat> &beats, std::span<const bool> away, const BattleState &after, const sim::battle::Data &data);

// The dolls of substitutes (battle_screen_doll.cpp). Ends a turn: its beats get the doll's coming, its stepping aside for
// each move of its owner and its return, and end with each battler's as `after` has it; `dolls` is as the beats begin.
void playDolls(std::deque<Beat> &beats, std::span<const Doll> dolls, const std::optional<BattleState> &after);
// Battler `b`'s doll fades and the battler slides in, `after` frames before what follows.
void fadeDoll(std::deque<Beat> &beats, std::uint8_t b, std::uint32_t after);
// The dolls in the places of the battlers they stand for, and the one that a move's pictures have just brought.
void standDolls(std::span<assets::PokemonSprite> sprites, std::span<const Doll> dolls, const std::optional<MovePictures> &moving,
				const std::array<assets::PokemonSprite, 2> &pictures);

// The HP battler `b` (drawn as `shown`, at `hp` so far this turn) ends at if it eats its berry now: it holds an item
// the turn used up (or the battle ended), it got HP back from it, and it stands at half its maximum or less.
std::optional<std::uint16_t> berryHeal(const Battler &shown, const std::optional<BattleState> &after, std::size_t b,
									   std::uint16_t hp, std::uint16_t berried);

// A held berry eaten, up to `until` frames from the line before it ending; nothing with the battle scene off. Its line stays
// kBerryHold once its letters are out.
inline constexpr std::uint32_t kBerryHold = 30;
void playEating(std::deque<Beat> &beats, const Pacing &pacing, std::uint32_t until);

void playBerry(std::deque<Beat> &beats, const BattleText &text, const Pacing &pacing, std::uint8_t battler,
			   std::uint16_t form, std::size_t nameLength, std::uint16_t item, std::uint16_t hp);

// The screen the turn's end plays on: who each battler is as drawn then, the first of whose three forms its lines take,
// its HP after the beats so far, and what shows a berry eaten and the experience of a foe that fell.
struct EndScene {
	std::deque<Beat> &beats;
	std::span<std::uint16_t> hp;
	std::function<const Battler &(std::uint8_t)> who;
	std::function<std::uint16_t(std::uint8_t)> form;
	std::function<void(std::uint8_t)> eat;
	std::function<void(const sim::battle::Turn::EndStep &)> gains, foreseen;
};
// Whether battler `b` eats its berry among the turn's end's steps, not before them.
bool eatsAtEnd(const sim::battle::Turn &turn, std::uint8_t b);
// What the turn's end did, in its order (battle-view.md, The turn's end).
void playEnds(const EndScene &scene, const std::vector<sim::battle::Turn::EndStep> &steps, const BattleText &text,
			  const Pacing &pacing);

// The line `grew` of the level `gain` brings as its `k`th, from 0, its jingle, and its two windows (battle-view.md, A level).
void playLevel(std::deque<Beat> &beats, Beat grew, const sim::battle::Gain &gain, std::size_t k, const Pacing &pacing);
// The window of a Stats beat over the picture; nothing for another.
void drawStats(render::Picture &out, const std::deque<Beat> &beats, const BattleText &text);

// The moves of `gain` that level `level` brought: a line for each learnt, and a Learn beat of party member `member` from
// the first that waits on. `side` and `nameLength` are the lines'.
void playLearnt(std::deque<Beat> &beats, const sim::battle::Gain &gain, std::uint8_t level, std::uint8_t side,
				std::size_t nameLength, std::uint8_t member, const BattleText &text, const Pacing &pacing);

// A line's buffer 1: its item's, move's or stat's name and the like, else its number.
std::vector<std::uint16_t> secondBuffer(const Beat &line, const BattleText &text);
// Its buffers 2 and 3, where it has them: another battler, by `name`, and that one's ability or a stat's name.
void laterBuffers(MessageBuffers &buffers, const Beat &line, const BattleText &text,
				  const std::function<std::vector<std::uint16_t>(std::uint8_t)> &name);

// A throw of bait or mud in the Great Marsh and what the wild Pokémon makes of it (battle.md, The Great Marsh's battle).
void playMarshThrow(BattleScreen &screen, const sim::battle::Turn::Marsh &marsh, const BattleText &text,
					const Pacing &pacing);

// The menu for the first standing battler of the player's from `from` on, or the end of asking. In a multi battle
// the partner's battler 2 chooses for itself (battle-doubles.md, Multi battles): only battler 0 is asked.
bool ask(DoubleScreen &screen, std::uint8_t from);
// Whether the move in `slot` of `self`, the battler at `side`, is barred: its line is shown, and then the moves' menu opens again
// (battle-view.md, A barred move).
bool refused(BattleScreen &screen, const Battler &self, std::uint8_t slot, const Pacing &pacing);
bool refused(DoubleScreen &screen, const Battler &self, std::uint8_t slot, const Pacing &pacing);
// The moves' menu, after such a line; false after any other.
bool reopened(BattleScreen &screen);
bool reopened(DoubleScreen &screen);
// The slot Fight plays with no menu of moves: a held one, or any with no move left, whose line is shown then.
std::optional<std::uint8_t> playedAtOnce(BattleScreen &screen, const Pacing &pacing);
std::optional<std::uint8_t> playedAtOnce(DoubleScreen &screen, const Pacing &pacing);
// The line for a run that is barred from wild Pokémon (battle.md, Kept in), or none; no turn is taken.
std::optional<Beat> barredFromRunning(const BattleState &state, const sim::battle::MoveBars &bars, const Pacing &pacing);
// The asked battler's choice is `made`: the next battler is asked, or both choices are the turn's.
std::optional<std::array<sim::battle::Choice, 2>> choose(DoubleScreen &screen, const sim::battle::Choice &made);

}  // namespace pt::apps::battle_parts
