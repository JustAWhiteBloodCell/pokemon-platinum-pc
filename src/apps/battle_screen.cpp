#include "apps/battle_screen.h"

#include <algorithm>
#include <ranges>
#include <string>
#include <span>
#include <string_view>
#include <utility>

#include "sim/options.h"

namespace pt::apps {

namespace {

using input::Action;
using rom::Error;
using rom::Result;
using sim::battle::Battler;
using sim::battle::BattleState;

// Entries of the battle's bank (battle-view.md, Playing). A message about a battler has three forms, the player's,
// a wild one's and a trainer's, one after another.
constexpr std::uint16_t kWildAppeared = 965, kGo = 979, kWhatWill = 921, kCommandWords = 924, kPpWord = 938,
						kHpNumbers = 937, kMissed = 12, kNoEffect = 27, kFainted = 30, kCritical = 774,
						kNotVery = 779, kSuper = 780, kGotAway = 781, kNoRunning = 793, kGained = 1,
						kBoosted = 2, kGrew = 3, kComeBack = 985, kSwitchQuestion = 835, kSwitchWords = 1215, kCancelWord = 928, kThrew = 857, kBrokeFree = 863, kCaught = 867;
// The throw's sounds and its frames from the throw's sound (battle-view.md, Catching).
constexpr std::uint16_t kThrowSound = 0x70A, kOpenSound = 0x708, kShakeSound = 0x5FE, kBreakSound = 0x706,
						kClickSound = 0x709;
constexpr std::array<std::pair<std::uint32_t, std::uint16_t>, 5> kDropSounds{
	{{186, 0x5E6}, {200, 0x5E6}, {212, 0x5E7}, {220, 0x5E8}, {224, 0x5E9}}};
constexpr std::uint32_t kThrowAfterLine = 8, kOpenAt = 39, kInBallAt = 62, kFirstShakeAt = 272, kShakeEvery = 70,
						kClickAfterShake = 64, kCaughtLineAfter = 54, kBreakAfterLine = 80;
// A move's animation (play-audio.md, Move sounds): frames from its line's letters being out to its script's time 0,
// as Tackle's and Growl's opening commands wait; and the frames a cry wait (command 66) stands for, Starly's cry in
// mode 9.
constexpr std::uint32_t kAnimationLead = 10, kCryWaitFrames = 28;
// Frames between a double battle's two foes' cries as it opens: ours, not measured.
constexpr std::uint32_t kDoubleCryGap = 30;
// A hit's sound by its effectiveness (play-audio.md, Hits).
constexpr std::uint16_t kHitSound = 1790, kNotVeryHitSound = 1789, kSuperHitSound = 1788;
// When the ball breaks open after `shakes` shakes, from the throw's sound.
constexpr std::array<std::uint32_t, 4> kBreakAt{285, 355, 425, 505};
constexpr std::uint16_t kBattleBank = kBattleMessages;
// The Great Marsh's commands in the battle bank (battle.md, The Great Marsh's battle), in the menu's order: BALL, BAIT,
// MUD and RUN, which the menu's four places choose (`likely`: the words are the bank's, the places not measured).
constexpr std::array<std::uint16_t, 4> kMarshWords{931, 932, 933, 936};
using MarshKind = sim::wild::Choice::Kind;
constexpr std::array<MarshKind, 4> kMarshChoices{MarshKind::Ball, MarshKind::Bait, MarshKind::Mud, MarshKind::Run};
// Character codes (text.md, Characters).
constexpr std::uint16_t kDigit0 = 0x121, kCapitalA = 0x12B, kSpace = 0x1DE;

std::uint16_t formOf(std::uint8_t side, const BattleState &state) {
	return side == 0 ? 0 : state.kind == sim::battle::Kind::Trainer ? 2 : 1;
}

std::array<std::uint8_t, 4> rgba(std::uint16_t c) {
	const auto five = [&](int shift) { return static_cast<std::uint8_t>((c >> shift & 31) << 3 | (c >> shift & 31) >> 2); };
	return {five(0), five(5), five(10), 255};
}

std::vector<std::uint16_t> charactersOf(const formats::Message &message) {
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		}
	}
	return out;
}

const formats::Message *messageOf(const BattleText &text, std::uint16_t bank, std::uint16_t entry) {
	const std::vector<formats::Message> *b = bank == kBattleBank ? &text.battle : bank == kMoveUseMessages ? &text.moveUse : nullptr;
	return b != nullptr && entry < b->size() ? &(*b)[entry] : nullptr;
}

// The letters a line shows with buffers of these lengths.
std::uint32_t lettersOf(const BattleText &text, std::uint16_t bank, std::uint16_t entry, std::array<std::size_t, 3> lengths) {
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

Beat line(const BattleText &text, const Pacing &pacing, std::uint16_t bank, std::uint16_t entry, std::uint8_t side,
		  std::uint32_t after, std::size_t name, std::size_t second = 0) {
	const std::uint32_t out = lettersOf(text, bank, entry, {name, second}) * pacing.letter;
	const formats::Message *m = messageOf(text, bank, entry);
	const bool waits = m != nullptr && !m->tokens.empty() && m->tokens.back().kind == formats::Token::Kind::Layout &&
					   m->tokens.back().code == formats::text::pageWait;
	return {Beat::Kind::Line, bank, entry, side, 0, out + (waits ? pacing.waited : after), out};
}

Beat line(const BattleScreen &screen, const BattleText &text, const Pacing &pacing, std::uint16_t bank,
		  std::uint16_t entry, std::uint8_t side, std::uint32_t after) {
	return line(text, pacing, bank, entry, side, after, battlerName(screen.shown.battlers[side], text).size());
}

std::vector<std::uint16_t> itemName(const BattleText &text, std::uint16_t item) {
	return item < text.items.size() ? charactersOf(text.items[item]) : std::vector<std::uint16_t>{};
}

Beat sound(std::uint16_t id, std::int8_t pan = 0) {
	return {Beat::Kind::Sound, 0, 0, 0, 0, 0, 0, id, 0, pan};
}

// The game's pan of battler `side`'s place: the player's side on the left.
std::int8_t panOf(std::uint8_t side) {
	return (side & 1) == 0 ? kCryPanPlayer : kCryPanFoe;
}

// Species `species`'s cry, in `mode`, from `side`'s place.
Beat cry(std::uint16_t species, std::uint8_t mode, std::uint8_t side) {
	return {Beat::Kind::Cry, 0, mode, side, 0, 0, 0, species};
}

// The sound of a hit on battler `target` whose effectiveness is `factor` percent, from the target's place.
Beat hitSound(std::uint32_t factor, std::uint8_t target) {
	return sound(factor > 100 ? kSuperHitSound : factor < 100 ? kNotVeryHitSound : kHitSound, panOf(target));
}

// A Sound beat heard: unpanned with `sounds`, else with `panned`.
void hear(std::vector<std::uint16_t> &sounds, std::vector<PannedSound> &panned, const Beat &beat) {
	if (beat.pan == 0) {
		sounds.push_back(static_cast<std::uint16_t>(beat.number));
	} else {
		panned.push_back({static_cast<std::uint16_t>(beat.number), beat.pan});
	}
}

// A Pokémon appears with a weak cry at half its HP or less (play-audio.md, Cries).
std::uint8_t appearingCry(const Battler &battler) {
	return 2 * std::uint32_t{battler.hp} <= battler.maxHp ? kCryWeak : kCryPlain;
}

Beat wait(std::uint32_t frames) {
	return {Beat::Kind::Wait, 0, 0, 0, 0, frames};
}

// The thrown ball's beats, timed from the throw's sound as the game's (battle-view.md, Catching). A catch shows three
// shakes whatever the draws.
void playThrow(BattleScreen &screen, const sim::battle::Turn::Throw &thrown, const BattleText &text, const Pacing &pacing) {
	Beat threw = line(text, pacing, kBattleBank, kThrew, kPlayerSide, kThrowAfterLine, screen.playerName.size(),
					  itemName(text, thrown.ball).size());
	threw.item = thrown.ball;
	threw.out = threw.frames;  // the throw is not cut short
	screen.beats.push_back(threw);
	const std::uint8_t shakes = thrown.caught ? 3 : std::min<std::uint8_t>(thrown.shakes, 3);
	// Each event at its frame from the throw's sound, in order; a Wait between each two.
	std::vector<std::pair<std::uint32_t, Beat>> events{{0, sound(kThrowSound)}, {kOpenAt, sound(kOpenSound)},
														{kInBallAt, {Beat::Kind::Foe, 0, 0, 0, 0, 0, 0, 0}}};
	for (const auto &[at, id] : kDropSounds) {
		events.emplace_back(at, sound(id));
	}
	for (std::uint8_t k = 0; k < shakes; ++k) {
		events.emplace_back(kFirstShakeAt + kShakeEvery * k, sound(kShakeSound));
	}
	std::uint32_t end = 0;
	if (thrown.caught) {
		end = kFirstShakeAt + kShakeEvery * (shakes - 1) + kClickAfterShake;
		events.emplace_back(end, sound(kClickSound));
		end += kCaughtLineAfter;
	} else {
		end = kBreakAt[shakes];
		events.emplace_back(end, sound(kBreakSound));
		events.emplace_back(end, Beat{Beat::Kind::Foe, 0, 0, 0, 0, 0, 0, 1});
		end += kBreakAfterLine;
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
		screen.beats.push_back(line(screen, text, pacing, kBattleBank, kCaught, 1, pacing.hold));
	} else {
		screen.beats.push_back(line(screen, text, pacing, kBattleBank, static_cast<std::uint16_t>(kBrokeFree + shakes), 0,
									pacing.hold));
	}
}

// The move's factor against the battler, in tenths of tenths: 100 for normal (moves.md, Type table).
std::uint32_t effectiveness(std::uint8_t type, const Battler &target, const sim::battle::Data &data) {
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

std::uint16_t hpOf(const BattleScreen &screen, std::size_t side) {
	return static_cast<std::uint16_t>((screen.drainHp[side] + 255) / 256);
}

}  // namespace

Result<BattleText> readBattleText(const fs::Tree &tree) {
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto box = readMessageArt(tree);
	auto banks = tree.archive("msgdata/pl_msg.narc");
	if (!font || !box || !banks) {
		return std::unexpected(!font ? font.error() : !box ? box.error() : banks.error());
	}
	BattleText out{std::move(*font), std::move(*box), {}, {}, {}, {}, {}, {}, {}, {}};
	const std::array<std::pair<std::uint16_t, std::vector<formats::Message> *>, 8> wanted{{
		{kBattleBank, &out.battle}, {kMoveUseMessages, &out.moveUse}, {kSpeciesNames, &out.species},
		{kMoveNames, &out.moves}, {kTypeNames, &out.types}, {kItemNameBank, &out.items},
		{kTrainerNames, &out.trainerNames}, {kTrainerClasses, &out.trainerClasses}}};
	for (const auto &[n, into] : wanted) {
		auto file = banks->member(n);
		auto bank = file ? formats::readBank(*file, out.font.glyphs.size()) : std::unexpected(file.error());
		if (!bank) {
			return std::unexpected(Error{"message bank " + std::to_string(n) + ": " + bank.error().message});
		}
		*into = std::move(*bank);
	}
	return out;
}

std::vector<std::uint16_t> battlerName(const Battler &battler, const BattleText &text) {
	std::vector<std::uint16_t> nickname;
	for (const std::uint16_t code : battler.nickname) {
		if (code == 0xFFFF || code == 0) {
			break;
		}
		nickname.push_back(code);
	}
	if (!nickname.empty()) {
		return nickname;
	}
	return battler.species < text.species.size() ? charactersOf(text.species[battler.species]) : std::vector<std::uint16_t>{};
}

std::optional<bool> isFemale(const Battler &battler, const sim::battle::Data &data) {
	const std::uint8_t ratio = battler.species < data.species.size() ? data.species[battler.species].genderRatio : 0;
	if (ratio == 255) {
		return std::nullopt;
	}
	return ratio == 254 || (ratio != 0 && (battler.personality & 0xFF) < ratio);
}

FighterLooks fighterLooks(const Battler &battler, const sim::battle::Data &data, bool traded) {
	FighterLooks looks;
	for (std::size_t k = 0; k < 4; ++k) {
		const std::uint16_t move = battler.moves[k];
		if (move != 0 && move < data.moves.size()) {
			looks.moveTypes[k] = data.moves[move].type;
			looks.maxPp[k] = data.moves[move].pp;
			const auto effect = static_cast<sim::battle::Effect>(data.moves[move].effect);
			using sim::battle::Effect;
			looks.sendsBack[k] = effect == Effect::BatonPass || effect == Effect::UTurn;
		}
	}
	looks.female = isFemale(battler, data);
	const std::uint16_t species = battler.species;
	if (species < data.species.size() && data.species[species].growthRate < data.growth.size()) {
		looks.growth = data.growth[data.species[species].growthRate];
	}
	looks.traded = traded;
	return looks;
}

void BattleScreen::look(const FighterLooks &looks) {
	moveTypes = looks.moveTypes;
	maxPp = looks.maxPp;
	sendsBack = looks.sendsBack;
	female[0] = looks.female;
	growth = looks.growth;
	exp = shown.battlers[0].experience;
	traded = looks.traded;
}

BattleScreen openBattle(const BattleState &state, const sim::battle::Data &data, const BattleText &text, const Pacing &pacing) {
	BattleScreen screen;
	screen.shown = state;
	screen.look(fighterLooks(state.battlers[0], data, false));
	screen.female[1] = isFemale(state.battlers[1], data);
	for (std::size_t side = 0; side < 2; ++side) {
		screen.drainHp[side] = std::uint32_t{state.battlers[side].hp} * 256;
	}
	screen.beats.push_back(cry(state.battlers[1].species, appearingCry(state.battlers[1]), 1));
	if (state.kind == sim::battle::Kind::Wild) {
		screen.beats.push_back(line(screen, text, pacing, kBattleBank, kWildAppeared, 1, pacing.hold));
	}
	screen.beats.push_back(line(screen, text, pacing, kBattleBank, kGo, 0, pacing.hold));
	screen.beats.push_back(cry(state.battlers[0].species, kCryPlain, 0));
	screen.beats.push_back({Beat::Kind::Wait, 0, 0, 0, 0, pacing.sendOut});
	return screen;
}

namespace {

// Fast's HP at clock.now, from `hp`, the HP drawn; starts the drain's time on its first call.
std::uint32_t fastHp(std::optional<std::uint64_t> &start, std::uint32_t &from, std::uint32_t hp, const Beat &beat,
					 const DrainClock &clock) {
	if (!start) {
		start = clock.now;
		from = hp;
	}
	const std::uint64_t gone = clock.now - std::min(clock.now, *start);
	if (clock.fastNs == 0 || gone >= clock.fastNs) {
		return std::uint32_t{beat.hp} * 256;
	}
	const std::int64_t span = std::int64_t{beat.hp} * 256 - from;
	return static_cast<std::uint32_t>(from + span * static_cast<std::int64_t>(gone) / static_cast<std::int64_t>(clock.fastNs));
}

// One frame of a Drain beat on `hp` (1/256) toward beat.hp; whether it is there.
bool drainFrame(std::uint32_t &hp, std::optional<std::uint64_t> &start, std::uint32_t &from, std::uint32_t &frame,
				const Beat &beat, std::uint32_t max, const Pacing &pacing, const DrainClock &clock) {
	const std::uint32_t target = std::uint32_t{beat.hp} * 256;
	// At least 48 HP: one HP a step; fewer: one bar pixel a step, in 1/256 (battle-view.md, Playing).
	const std::uint32_t step = max >= 48 ? 256 : std::max<std::uint32_t>(1, max * 256 / 48);
	if (clock.mode == HpDrain::Fast) {
		hp = fastHp(start, from, hp, beat, clock);
	} else {
		start.reset();  // a switch to Fast starts its time from here
		if (++frame % std::max<std::uint32_t>(1, pacing.drainStep) == 0) {
			hp = hp > target ? std::max(target, hp > step ? hp - step : 0) : std::min(target, hp + step);
		}
	}
	if (hp == target) {
		start.reset();
		return true;
	}
	return false;
}

}  // namespace

void showDrain(BattleScreen &screen, const DrainClock &clock) {
	if (clock.mode == HpDrain::Fast && screen.menu == BattleMenu::None && !screen.beats.empty() &&
		screen.beats.front().kind == Beat::Kind::Drain && screen.drainStart) {
		const Beat beat = screen.beats.front();
		screen.drainHp[beat.side] = fastHp(screen.drainStart, screen.drainFrom, screen.drainHp[beat.side], beat, clock);
	}
}

std::optional<sim::wild::Choice> stepBattleScreen(BattleScreen &screen, const input::Actions &pressed, const Pacing &pacing,
												  const DrainClock &clock) {
	screen.sounds.clear();
	screen.cries.clear();
	screen.panned.clear();
	if (screen.done || screen.menu == BattleMenu::Pockets) {
		return std::nullopt;
	}
	if (screen.menu == BattleMenu::Members) {
		const std::size_t count = std::min<std::size_t>(screen.party.size(), 6);
		std::uint8_t &cursor = screen.member;
		if (input::has(pressed, Action::Up)) {
			cursor = cursor >= 2 ? cursor - 2 : cursor;
		}
		if (input::has(pressed, Action::Down) && cursor + 2u < count) {
			cursor += 2;
		}
		if (input::has(pressed, Action::Left) || input::has(pressed, Action::Right)) {
			cursor = (cursor ^ 1u) < count ? cursor ^ 1 : cursor;
		}
		if (input::has(pressed, Action::Confirm) && cursor < count && cursor != screen.fighting && screen.party[cursor].hp > 0) {
			screen.menu = BattleMenu::None;
			if (screen.asking) {
				screen.answered = cursor;
				return std::nullopt;
			}
			if (const auto slot = std::exchange(screen.passing, std::nullopt)) {
				return sim::wild::Choice{.kind = sim::wild::Choice::Kind::Move, .slot = *slot, .passTo = cursor};
			}
			return sim::wild::Choice{.kind = sim::wild::Choice::Kind::Switch, .member = cursor};
		}
		if (input::has(pressed, Action::Cancel) && !screen.mustSwitch) {
			screen.menu = screen.asking ? BattleMenu::Question : screen.passing ? BattleMenu::Moves : BattleMenu::Commands;
			screen.passing.reset();
		}
		return std::nullopt;
	}
	if (screen.menu == BattleMenu::Question) {
		if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
			screen.answerCursor ^= 1;
		}
		if (input::has(pressed, Action::Confirm) && screen.answerCursor == 0) {
			screen.menu = BattleMenu::Members;
			screen.member = screen.fighting;
		} else if (input::has(pressed, Action::Confirm)) {
			screen.menu = BattleMenu::None;
			screen.answered = std::optional<std::uint8_t>{};
		}
		return std::nullopt;
	}
	if (screen.menu != BattleMenu::None) {
		const bool any = pressed.any();
		std::uint8_t &cursor = screen.menu == BattleMenu::Commands ? screen.command : screen.move;
		if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
			cursor ^= 2;
		}
		if (input::has(pressed, Action::Left) || input::has(pressed, Action::Right)) {
			cursor ^= 1;
		}
		if (any) {
			screen.notice = false;
		}
		if (input::has(pressed, Action::Confirm)) {
			if (screen.menu == BattleMenu::Commands && screen.shown.marsh) {
				// The Great Marsh's menu chooses at once.
				screen.menu = BattleMenu::None;
				return sim::wild::Choice{.kind = kMarshChoices[screen.command & 3]};
			}
			if (screen.menu == BattleMenu::Commands) {
				if (screen.command == 0) {
					screen.menu = BattleMenu::Moves;
				} else if (screen.command == 1) {
					screen.menu = BattleMenu::Pockets;
				} else if (screen.command == 2 && screen.shown.kind == sim::battle::Kind::Wild) {
					screen.menu = BattleMenu::Members;
					screen.member = screen.fighting;
				} else if (screen.command == 3) {
					if (screen.shown.kind == sim::battle::Kind::Trainer) {
						screen.menu = BattleMenu::None;
						screen.beats.push_back({Beat::Kind::Line, kBattleBank, kNoRunning, 0, 0, pacing.hold * 2});
						return std::nullopt;
					}
					screen.menu = BattleMenu::None;
					return sim::wild::Choice{.kind = sim::wild::Choice::Kind::Run};
				} else {
					screen.notice = true;
				}
			} else {
				const Battler &self = screen.shown.battlers[0];
				if (self.moves[screen.move] != 0 && self.pp[screen.move] > 0) {
					// Baton Pass or U-turn with a member able to come in: the members open to pick it first
					// (battle-moves.md, U-turn: the game asks after the hit; the pick makes no draw).
					const auto benched = [&](std::size_t k) { return k != screen.fighting && screen.party[k].hp > 0; };
					const std::size_t count = std::min<std::size_t>(screen.party.size(), 6);
					if (screen.sendsBack[screen.move & 3] &&
						std::ranges::any_of(std::views::iota(std::size_t{0}, count), benched)) {
						screen.menu = BattleMenu::Members;
						screen.member = screen.fighting;
						screen.passing = screen.move;
						return std::nullopt;
					}
					screen.menu = BattleMenu::None;
					return sim::wild::Choice{.kind = sim::wild::Choice::Kind::Move, .slot = screen.move};
				}
			}
		} else if (input::has(pressed, Action::Cancel) && screen.menu == BattleMenu::Moves) {
			screen.menu = BattleMenu::Commands;
		}
		return std::nullopt;
	}
	// Sounds, cries and the foe's showing take no frame of their own: they happen with the beat after them.
	while (!screen.beats.empty() &&
		   (screen.beats.front().kind == Beat::Kind::Sound || screen.beats.front().kind == Beat::Kind::Foe ||
			screen.beats.front().kind == Beat::Kind::Cry)) {
		const Beat &instant = screen.beats.front();
		if (instant.kind == Beat::Kind::Sound) {
			hear(screen.sounds, screen.panned, instant);
		} else if (instant.kind == Beat::Kind::Cry) {
			screen.cries.push_back({static_cast<std::uint16_t>(instant.number), static_cast<std::uint8_t>(instant.entry),
									panOf(instant.side)});
		} else {
			screen.foeHidden = instant.number == 0;
		}
		screen.beats.pop_front();
	}
	if (screen.beats.empty()) {
		screen.line.reset();
		if (screen.mustSwitch) {
			screen.menu = BattleMenu::Members;
			screen.member = screen.fighting;
		} else if (screen.asking && !screen.answered) {
			screen.menu = BattleMenu::Question;
			screen.answerCursor = 0;
		} else if (screen.shown.over || screen.ending) {
			screen.done = true;
		} else {
			screen.menu = BattleMenu::Commands;
		}
		return std::nullopt;
	}
	Beat &beat = screen.beats.front();
	bool finished = false;
	if (beat.kind == Beat::Kind::SendIn) {
		if (screen.coming) {
			screen.shown.battlers[0] = *std::exchange(screen.coming, std::nullopt);
			screen.drainHp[0] = std::uint32_t{screen.shown.battlers[0].hp} * 256;
			screen.look(screen.comingLooks);
			screen.move = 0;
		}
		finished = true;
	} else if (beat.kind == Beat::Kind::Exp) {
		// One bar pixel of the level's 96 a step (battle-view.md, Playing).
		const std::uint8_t level = screen.shown.battlers[0].level;
		const std::uint32_t span = screen.growth && level < 100 ? (*screen.growth)[level + 1] - (*screen.growth)[level] : 0;
		if (++screen.beatFrame % std::max<std::uint32_t>(1, pacing.expStep) == 0) {
			screen.exp = std::min(beat.number, screen.exp + std::max<std::uint32_t>(1, span / 96));
		}
		finished = screen.exp >= beat.number;
	} else if (beat.kind == Beat::Kind::Level) {
		++screen.shown.battlers[0].level;
		finished = true;
	} else if (beat.kind == Beat::Kind::Drain) {
		finished = drainFrame(screen.drainHp[beat.side], screen.drainStart, screen.drainFrom, screen.beatFrame, beat,
							  screen.shown.battlers[beat.side].maxHp, pacing, clock);
		if (finished) {
			screen.shown.battlers[beat.side].hp = beat.hp;
		}
	} else {
		if (beat.kind == Beat::Kind::Line) {
			screen.line = beat;
		}
		const bool cut = beat.kind == Beat::Kind::Line && screen.beatFrame >= beat.out &&
						 (input::has(pressed, Action::Confirm) || input::has(pressed, Action::Cancel));
		finished = ++screen.beatFrame >= beat.frames || cut;
	}
	if (finished) {
		screen.beats.pop_front();
		screen.beatFrame = 0;
	}
	return std::nullopt;
}

void askSwitch(BattleScreen &screen, std::uint16_t trainer, const sim::battle::Data &data, const BattleText &text,
			   const Pacing &pacing) {
	std::array<std::vector<std::uint16_t>, 2> names;
	if (trainer < data.trainers.size() && data.trainers[trainer].trainerClass < text.trainerClasses.size()) {
		names[0] = charactersOf(text.trainerClasses[data.trainers[trainer].trainerClass]);
	}
	if (trainer < text.trainerNames.size()) {
		names[1] = charactersOf(text.trainerNames[trainer]);
	}
	const std::uint32_t out =
		lettersOf(text, kBattleBank, kSwitchQuestion,
				  {names[0].size(), names[1].size(), battlerName(screen.shown.battlers[1], text).size()}) * pacing.letter;
	screen.beats.push_back({Beat::Kind::Foe, 0, 0, 0, 0, 0, 0, 0});
	screen.beats.push_back({Beat::Kind::Line, kBattleBank, kSwitchQuestion, 1, 0, out, out});
	screen.asking = std::move(names);
	screen.answered.reset();
}

void playSwitch(BattleScreen &screen, std::uint8_t member, const FighterLooks &looks, const BattleText &text,
				const Pacing &pacing) {
	if (member >= screen.party.size()) {
		return;
	}
	if (!screen.mustSwitch) {
		screen.beats.push_back(line(screen, text, pacing, kBattleBank, kComeBack, 0, pacing.hold));
	}
	screen.coming = screen.party[member];
	screen.comingLooks = looks;
	screen.mustSwitch = false;
	screen.beats.push_back({Beat::Kind::SendIn, 0, 0, 0, 0, 0});
	screen.beats.push_back(line(text, pacing, kBattleBank, kGo, 0, pacing.hold, battlerName(*screen.coming, text).size()));
	screen.beats.push_back(cry(screen.coming->species, kCryPlain, 0));
	screen.beats.push_back({Beat::Kind::Wait, 0, 0, 0, 0, pacing.sendOut});
}

Result<MoveSounds> readMoveSounds(const fs::Tree &tree) {
	auto scripts = tree.archive(formats::move_animation::kArchive);
	if (!scripts) {
		return std::unexpected(Error{"the move animations: " + scripts.error().message});
	}
	MoveSounds out;
	for (std::size_t side = 0; side < out.size(); ++side) {
		for (std::size_t move = 0; move < scripts->size(); ++move) {
			auto script = scripts->member(move);
			auto sounds = script ? formats::move_animation::soundsOf(*script, side == 1) : std::unexpected(script.error());
			out[side].push_back(sounds ? std::move(*sounds) : std::vector<formats::move_animation::Sound>{});
		}
	}
	return out;
}

namespace {

// The move's line `used`, split where its animation's sounds come: the line until the first, then waits between them;
// the line stays shown through the waits. The animation starts as the line's letters are out.
void playUsed(std::deque<Beat> &beats, Beat used, const std::vector<formats::move_animation::Sound> &sounds,
			  std::uint16_t species, std::uint8_t side) {
	using Kind = formats::move_animation::SoundKind;
	const std::uint32_t total = used.frames, start = used.out + kAnimationLead;
	std::uint32_t now = 0, waited = 0;
	bool first = true;
	for (const formats::move_animation::Sound &s : sounds) {
		if (s.kind == Kind::CryWait) {
			waited += kCryWaitFrames;
			continue;
		}
		if (s.kind == Kind::Stop) {
			continue;
		}
		const std::uint32_t at = std::min(total, start + s.frame + waited);
		if (first) {
			used.frames = used.out = at;
			beats.push_back(used);
			first = false;
		} else if (at > now) {
			beats.push_back(wait(at - now));
		}
		now = std::max(now, at);
		beats.push_back(s.kind == Kind::Cry ? cry(species, s.mode, side)
															   : sound(s.number, static_cast<std::int8_t>(std::clamp(s.pan, -127, 127))));
	}
	if (first) {
		used.out = used.frames;  // the move's animation is not cut short
		beats.push_back(used);
	} else if (total > now) {
		beats.push_back(wait(total - now));
	}
}

// A held berry's heal (battle-view.md, Held items): with the battle scene on, its animation's sounds at these frames
// from the line before it ending; the HP bar fills from kBerryDrainAt, and kBerryAfterDrain later its line shows,
// for kBerryHold once its letters are out.
constexpr std::uint16_t kRestoredWith = 899;
constexpr std::array<std::pair<std::uint32_t, std::uint16_t>, 3> kBerrySounds{{{11, 2026}, {59, 2026}, {107, 1807}}};
constexpr std::uint32_t kBerryDrainAt = 186, kBerryAfterDrain = 6, kBerryHold = 30;

// The HP battler `b` (drawn as `shown`, at `hp` so far this turn) ends at if it eats its berry now: it holds an item
// the turn used up (or the battle ended), it got HP back from it, and it stands at half its maximum or less.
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
		Beat used = line(screen, text, pacing, kMoveUseMessages, static_cast<std::uint16_t>(3 * action.move + form), self,
						 pacing.move);
		const bool animated = sounds != nullptr && pacing.move != pacing.moveNoScene && action.move < (*sounds)[self].size();
		playUsed(screen.beats, used, animated ? (*sounds)[self][action.move] : std::vector<formats::move_animation::Sound>{},
				 screen.shown.battlers[self].species, self);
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
			screen.beats.push_back(cry(fainted.species, kCryFaint, other));
			screen.beats.push_back({Beat::Kind::Wait, 0, 0, 0, 0, pacing.faint});
			screen.beats.push_back(line(screen, text, pacing, kBattleBank,
										static_cast<std::uint16_t>(kFainted + formOf(other, screen.shown)), other, pacing.hold));
			break;
		}
	}
	eat(0);
	eat(1);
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

namespace {

void putPixel(render::Picture &out, std::int64_t x, std::int64_t y, const std::array<std::uint8_t, 4> &c) {
	if (x >= 0 && y >= 0 && x < out.extent.width && y < out.extent.height) {
		std::ranges::copy(c, out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y) * out.extent.width + static_cast<std::size_t>(x)) * 4));
	}
}

// What the picture draws text with: ink and shadow colours over what is there.
struct Pen {
	render::Picture &out;
	const formats::Font &font;
	std::array<std::uint8_t, 4> ink, shadow;

	// Returns the x after the text.
	std::int64_t write(std::span<const std::uint16_t> codes, std::int64_t x, std::int64_t y) const {
		for (const std::uint16_t code : codes) {
			if (code < 1 || code > font.glyphs.size()) {
				continue;
			}
			const std::size_t g = code - 1u;
			for (int gy = 0; gy < formats::Font::cell; ++gy) {
				for (int gx = 0; gx < formats::Font::cell; ++gx) {
					const std::uint8_t v = font.glyphs[g][static_cast<std::size_t>(gy * formats::Font::cell + gx)];
					if (v == 1 || v == 2) {
						put(x + gx, y + gy, v == 1 ? ink : shadow);
					}
				}
			}
			x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
		}
		return x;
	}
	void put(std::int64_t x, std::int64_t y, const std::array<std::uint8_t, 4> &c) const { putPixel(out, x, y, c); }
	// The cursor: a small arrow pointing right, in ink, its top left at (x, y).
	void cursor(std::int64_t x, std::int64_t y) const {
		for (std::int64_t row = 0; row < 7; ++row) {
			const std::int64_t length = row < 4 ? row + 1 : 7 - row;
			for (std::int64_t k = 0; k < length; ++k) {
				put(x + k, y + row, ink);
			}
		}
	}
};

// A window in the message box's frame and paper, `columns` x `rows` tiles at tile (left, top) of the screen: the
// field box's frame tiles, two columns at the left and three at the right, its colour 0 filled as the battle's box.
void panel(render::Picture &out, const MessageArt &art, std::uint32_t left, std::uint32_t top, std::uint32_t columns,
		   std::uint32_t rows) {
	const auto paper = rgba(art.windowColors[15]);
	for (std::uint32_t r = 0; r < rows; ++r) {
		const std::size_t band = r == 0 ? 0 : r + 1 == rows ? 12 : 6;
		for (std::uint32_t c = 0; c < columns; ++c) {
			std::optional<std::size_t> tile;
			if (c < 2) {
				tile = band + c;
			} else if (c + 3 >= columns) {
				tile = band + 3 + (c + 3 - columns);
			} else if (band != 6) {
				tile = band + 2;
			}
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					const std::uint8_t v = tile ? art.frame.pixel(*tile, x, y) : 0;
					putPixel(out, 8 * (left + c) + x, 8 * (top + r) + y,
							!tile ? paper : rgba(art.frameColors[v == 0 ? kMessageFrameFill : v]));
				}
			}
		}
	}
}

std::vector<std::uint16_t> numberCodes(std::uint32_t n) {
	std::vector<std::uint16_t> out;
	do {
		out.insert(out.begin(), static_cast<std::uint16_t>(kDigit0 + n % 10));
		n /= 10;
	} while (n != 0);
	return out;
}

std::vector<std::uint16_t> plainCodes(std::string_view text) {
	std::vector<std::uint16_t> out;
	for (const char c : text) {
		out.push_back(c >= 'A' && c <= 'Z' ? static_cast<std::uint16_t>(kCapitalA + (c - 'A')) : kSpace);
	}
	return out;
}

// The command menu: Fight, Bag, Pokémon and Run (or Cancel) in two rows, the cursor at `cursor`.
void drawCommands(render::Picture &out, const Pen &pen, const BattleText &text, std::uint8_t cursor,
				  bool cancel = false, bool marsh = false) {
	panel(out, text.box, 18, 18, 14, 6);
	for (std::uint8_t k = 0; k < 4; ++k) {
		const std::int64_t x = k % 2 == 0 ? 160 : 208, y = k < 2 ? 156 : 172;
		const std::size_t word = marsh                ? std::size_t{kMarshWords[k]}
								 : k == 3 && cancel ? kCancelWord
													: std::size_t{kCommandWords} + k;
		if (word < text.battle.size()) {
			pen.write(charactersOf(text.battle[word]), x, y);
		}
		if (k == cursor) {
			pen.cursor(x - 8, y + 4);
		}
	}
}

// The moves of `self` in two rows, and the PP and type of the one at `cursor`.
void drawMoves(render::Picture &out, const Pen &pen, const BattleText &text, const Battler &self, std::uint8_t cursor,
			   const std::array<std::uint8_t, 4> &maxPp, const std::array<std::uint8_t, 4> &types) {
	panel(out, text.box, 0, 18, 22, 6);
	panel(out, text.box, 22, 18, 10, 6);
	for (std::uint8_t k = 0; k < 4; ++k) {
		const std::int64_t x = k % 2 == 0 ? 24 : 96, y = k < 2 ? 156 : 172;
		if (self.moves[k] != 0 && self.moves[k] < text.moves.size()) {
			pen.write(charactersOf(text.moves[self.moves[k]]), x, y);
		}
		if (k == cursor) {
			pen.cursor(x - 8, y + 4);
		}
	}
	const std::uint16_t move = self.moves[cursor & 3];
	if (move != 0) {
		std::int64_t x = kPpWord < text.battle.size() ? pen.write(charactersOf(text.battle[kPpWord]), 192, 156) + 6 : 214;
		x = pen.write(numberCodes(self.pp[cursor & 3]), x, 156);
		if (kHpNumbers < text.battle.size()) {
			x = pen.write(charactersOf(text.battle[kHpNumbers]), x, 156);  // the '/' between two numbers
		}
		pen.write(numberCodes(maxPp[cursor & 3]), x, 156);
		if (types[cursor & 3] < text.types.size()) {
			pen.write(charactersOf(text.types[types[cursor & 3]]), 192, 172);
		}
	}
}

}  // namespace

namespace {

// SHIFT's two answers, Switch Pokémon over Keep battling, the cursor at `cursor`.
void drawQuestion(render::Picture &out, const Pen &pen, const BattleText &text, std::uint8_t cursor) {
	panel(out, text.box, 16, 18, 16, 6);
	for (std::uint8_t k = 0; k < 2; ++k) {
		const std::int64_t x = 144, y = 156 + 16 * k;
		const std::size_t word = std::size_t{kSwitchWords} + k;
		if (word < text.battle.size()) {
			pen.write(charactersOf(text.battle[word]), x, y);
		}
		if (k == cursor) {
			pen.cursor(x - 8, y + 4);
		}
	}
}

// Two columns of three: each member's name, and its HP over its full HP below.
void drawMembers(render::Picture &out, const Pen &pen, const BattleText &text, std::span<const Battler> members,
				 std::uint8_t cursor) {
	panel(out, text.box, 0, 12, 32, 12);
	for (std::uint8_t k = 0; k < std::min<std::size_t>(members.size(), 6); ++k) {
		const Battler &member = members[k];
		const std::int64_t x = k % 2 == 0 ? 16 : 136, y = 102 + 30 * (k / 2);
		pen.write(battlerName(member, text), x, y);
		std::int64_t right = pen.write(numberCodes(member.hp), x + 8, y + 13);
		if (kHpNumbers < text.battle.size()) {
			right = pen.write(charactersOf(text.battle[kHpNumbers]), right, y + 13);
		}
		pen.write(numberCodes(member.maxHp), right, y + 13);
		if (k == cursor) {
			pen.cursor(x - 8, y + 4);
		}
	}
}

}  // namespace

render::Picture battleScreenPicture(const BattleScreen &screen, const BattleArt &art, const assets::HpBoxArt &boxes,
									const BattleText &text) {
	BattleArt drawn{art.background, art.platforms, art.sprites, {}, text.box.frameColors[kMessageFrameFill], {}};
	if (screen.foeHidden) {
		drawn.sprites[1] = {};
	}
	for (std::size_t side = 0; side < 2; ++side) {
		const Battler &b = screen.shown.battlers[side];
		HpBoxShown shown;
		shown.name = battlerName(b, text);
		shown.female = screen.female[side];
		shown.level = b.level;
		shown.hp = hpOf(screen, side);
		shown.maxHp = b.maxHp;
		if (side == 0 && screen.growth && b.level < 100) {
			const std::uint32_t base = (*screen.growth)[b.level];
			shown.exp = screen.exp - std::min(screen.exp, base);
			shown.expToNext = (*screen.growth)[b.level + 1] - base;
		}
		drawn.hpBoxes[side] = hpBoxPicture(boxes, text.font, side, shown);
	}
	MessageBuffers buffers;
	const formats::Message *message = nullptr;
	if (screen.asking && (screen.menu == BattleMenu::Question || screen.menu == BattleMenu::Members ||
						  (screen.line && screen.line->entry == kSwitchQuestion))) {
		message = messageOf(text, kBattleBank, kSwitchQuestion);
		buffers[0] = (*screen.asking)[0];
		buffers[1] = (*screen.asking)[1];
		buffers[2] = battlerName(screen.shown.battlers[1], text);
	} else if (screen.line) {
		message = messageOf(text, screen.line->bank, screen.line->entry);
		buffers[0] = screen.line->side == kPlayerSide ? screen.playerName
					 : battlerName(screen.shown.battlers[screen.line->side & 1], text);
		buffers[1] = screen.line->item != 0 ? itemName(text, screen.line->item) : numberCodes(screen.line->number);
	} else if (screen.menu != BattleMenu::None) {
		message = messageOf(text, kBattleBank, kWhatWill);
		buffers[0] = battlerName(screen.shown.battlers[0], text);
	}
	if (message != nullptr) {
		drawn.message = messagePicture(*message, 0, text.font, text.box, buffers);
	}
	render::Picture out = battlePicture(drawn);
	const Pen pen{out, text.font, rgba(text.box.windowColors[1]), rgba(text.box.windowColors[2])};
	if (screen.menu == BattleMenu::Commands) {
		drawCommands(out, pen, text, screen.command, false, screen.shown.marsh);
	} else if (screen.menu == BattleMenu::Moves) {
		drawMoves(out, pen, text, screen.shown.battlers[0], screen.move, screen.maxPp, screen.moveTypes);
	} else if (screen.menu == BattleMenu::Members) {
		std::vector<Battler> members = screen.party;
		if (screen.fighting < members.size()) {
			members[screen.fighting] = screen.shown.battlers[0];
			members[screen.fighting].hp = hpOf(screen, 0);
		}
		drawMembers(out, pen, text, members, screen.member);
	} else if (screen.menu == BattleMenu::Question) {
		drawQuestion(out, pen, text, screen.answerCursor);
	}
	if (screen.notice) {
		panel(out, text.box, 0, 18, 32, 6);
		pen.write(plainCodes("NOT THERE YET"), 16, 156);
	}
	return out;
}

namespace {


// A move's target field when it hits both foes (battle-doubles.md, Double battles).
constexpr std::uint16_t kBothFoes = 0x04;

Beat doubleLine(const DoubleScreen &screen, const BattleText &text, const Pacing &pacing, std::uint16_t bank,
				std::uint16_t entry, std::uint8_t battler, std::uint32_t after) {
	return line(text, pacing, bank, entry, battler, after, battlerName(screen.shown.battlers[battler & 3], text).size());
}

// A double battle against a trainer: the player's form for 0 and 2, the trainer's for 1 and 3.
std::uint16_t doubleForm(std::uint8_t battler) {
	return battler % 2 == 0 ? 0 : 2;
}

void lookAt(DoubleScreen &screen, const sim::battle::Data &data) {
	for (std::size_t b = 0; b < 4; ++b) {
		screen.female[b] = isFemale(screen.shown.battlers[b], data);
	}
	for (std::size_t k = 0; k < 2; ++k) {
		screen.looks[k] = fighterLooks(screen.shown.battlers[2 * k], data, false);
	}
}

// The menu for the first standing battler of the player's from `from` on, or the end of asking. In a multi battle
// the partner's battler 2 chooses for itself (battle-doubles.md, Multi battles): only battler 0 is asked.
bool ask(DoubleScreen &screen, std::uint8_t from) {
	const std::uint8_t last = screen.shown.multi ? 0 : 2;
	for (std::uint8_t b = from; b <= last; b = static_cast<std::uint8_t>(b + 2)) {
		if (screen.shown.battlers[b].hp > 0) {
			screen.asking = b;
			screen.menu = BattleMenu::Commands;
			screen.command = 0;
			screen.move = 0;
			return true;
		}
	}
	return false;
}

}  // namespace

DoubleScreen openDouble(const BattleState &state, const sim::battle::Data &data) {
	DoubleScreen screen;
	screen.shown = state;
	for (std::size_t b = 0; b < 4; ++b) {
		screen.drainHp[b] = std::uint32_t{state.battlers[b].hp} * 256;
	}
	lookAt(screen, data);
	return screen;
}

void cryFoes(DoubleScreen &screen) {
	const auto &foes = screen.shown.battlers;
	screen.beats.push_front(cry(foes[3].species, appearingCry(foes[3]), 3));
	screen.beats.push_front(wait(kDoubleCryGap));
	screen.beats.push_front(cry(foes[1].species, appearingCry(foes[1]), 1));
}

void showDrain(DoubleScreen &screen, const DrainClock &clock) {
	if (clock.mode == HpDrain::Fast && screen.menu == BattleMenu::None && !screen.beats.empty() &&
		screen.beats.front().kind == Beat::Kind::Drain && screen.drainStart) {
		const Beat beat = screen.beats.front();
		screen.drainHp[beat.side & 3] = fastHp(screen.drainStart, screen.drainFrom, screen.drainHp[beat.side & 3], beat, clock);
	}
}

std::optional<std::array<sim::battle::Choice, 2>> stepDoubleScreen(DoubleScreen &screen, const input::Actions &pressed,
																			const sim::battle::Data &data, const Pacing &pacing,
																			const DrainClock &clock) {
	screen.sounds.clear();
	screen.cries.clear();
	screen.panned.clear();
	if (screen.done) {
		return std::nullopt;
	}
	if (screen.menu != BattleMenu::None) {
		if (pressed.any()) {
			screen.notice = false;
		}
		const Battler &self = screen.shown.battlers[screen.asking];
		const bool confirm = input::has(pressed, Action::Confirm), cancel = input::has(pressed, Action::Cancel);
		if (screen.menu == BattleMenu::Members) {
			const std::size_t count = std::min<std::size_t>(screen.party.size(), 6);
			std::uint8_t &cursor = screen.member;
			if (input::has(pressed, Action::Up) && cursor >= 2) {
				cursor = static_cast<std::uint8_t>(cursor - 2);
			}
			if (input::has(pressed, Action::Down) && cursor + 2u < count) {
				cursor = static_cast<std::uint8_t>(cursor + 2);
			}
			if ((input::has(pressed, Action::Left) || input::has(pressed, Action::Right)) && (cursor ^ 1u) < count) {
				cursor ^= 1;
			}
			if (confirm && cursor < count && screen.party[cursor].hp > 0 && std::ranges::find(screen.out, cursor) == screen.out.end()) {
				screen.sending = cursor;
				screen.menu = BattleMenu::None;
			}
			return std::nullopt;
		}
		if (screen.menu == BattleMenu::Targets) {
			if (input::has(pressed, Action::Left) || input::has(pressed, Action::Right)) {
				screen.target ^= 1;
			}
			if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
				screen.target ^= 2;
			}
			const std::uint8_t at = kDoubleTargets[screen.target & 3];
			if (confirm && at % 2 == 1 && screen.shown.battlers[at].hp > 0) {
				screen.chosen[screen.asking / 2] = {screen.move, at};
				if (screen.asking == 0 && ask(screen, 2)) {
					return std::nullopt;
				}
				screen.menu = BattleMenu::None;
				return screen.chosen;
			}
			if (cancel) {
				screen.menu = BattleMenu::Moves;
			}
			return std::nullopt;
		}
		std::uint8_t &cursor = screen.menu == BattleMenu::Commands ? screen.command : screen.move;
		if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
			cursor ^= 2;
		}
		if (input::has(pressed, Action::Left) || input::has(pressed, Action::Right)) {
			cursor ^= 1;
		}
		if (screen.menu == BattleMenu::Commands) {
			// The second battler's fourth command is Cancel in place of Run, as B: back to the first's commands.
			const bool back = screen.asking == 2 && screen.shown.battlers[0].hp > 0;
			if (confirm && screen.command == 0) {
				screen.menu = BattleMenu::Moves;
			} else if (back && (cancel || (confirm && screen.command == 3))) {
				screen.asking = 0;
				screen.command = 0;
			} else if (confirm) {
				screen.notice = true;  // Bag, Pokémon and Run are not played in a double battle (O84)
			}
			return std::nullopt;
		}
		if (confirm) {
			const std::uint16_t move = self.moves[screen.move & 3];
			if (move == 0 || self.pp[screen.move & 3] == 0 || !sim::battle::played(move, data)) {
				return std::nullopt;
			}
			if (move < data.moves.size() && data.moves[move].target == kBothFoes) {
				screen.chosen[screen.asking / 2] = {screen.move, static_cast<std::uint8_t>(screen.asking ^ 1)};
				if (screen.asking == 0 && ask(screen, 2)) {
					return std::nullopt;
				}
				screen.menu = BattleMenu::None;
				return screen.chosen;
			}
			screen.menu = BattleMenu::Targets;
			// On the left foe, or the right one when the left has fainted.
			screen.target = screen.shown.battlers[3].hp > 0 ? 0 : 1;
		} else if (cancel) {
			screen.menu = BattleMenu::Commands;
		}
		return std::nullopt;
	}
	// Sounds and cries take no frame of their own: they happen with the beat after them.
	while (!screen.beats.empty() &&
		   (screen.beats.front().kind == Beat::Kind::Sound || screen.beats.front().kind == Beat::Kind::Cry)) {
		const Beat &instant = screen.beats.front();
		if (instant.kind == Beat::Kind::Sound) {
			hear(screen.sounds, screen.panned, instant);
		} else {
			screen.cries.push_back({static_cast<std::uint16_t>(instant.number), static_cast<std::uint8_t>(instant.entry),
									panOf(instant.side)});
		}
		screen.beats.pop_front();
	}
	if (screen.beats.empty()) {
		screen.line.reset();
		if (screen.shown.over || screen.ending) {
			screen.done = true;
		} else if (screen.shown.replacing < 4) {
			if (!screen.sending) {
				screen.menu = BattleMenu::Members;
				screen.member = screen.out[screen.shown.replacing / 2u & 1u];
			}
		} else if (!ask(screen, 0)) {
			screen.done = true;
		}
		return std::nullopt;
	}
	Beat &beat = screen.beats.front();
	bool finished = false;
	if (beat.kind == Beat::Kind::SendIn) {
		if (screen.coming) {
			screen.shown = *std::exchange(screen.coming, std::nullopt);
			for (std::size_t b = 0; b < 4; ++b) {
				screen.drainHp[b] = std::uint32_t{screen.shown.battlers[b].hp} * 256;
			}
			lookAt(screen, data);
		}
		finished = true;
	} else if (beat.kind == Beat::Kind::Drain) {
		const std::uint8_t b = beat.side & 3;
		finished = drainFrame(screen.drainHp[b], screen.drainStart, screen.drainFrom, screen.beatFrame, beat,
							  screen.shown.battlers[b].maxHp, pacing, clock);
		if (finished) {
			screen.shown.battlers[b].hp = beat.hp;
		}
	} else if (beat.kind == Beat::Kind::Level) {
		++screen.shown.battlers[beat.side & 3].level;
		finished = true;
	} else {
		if (beat.kind == Beat::Kind::Line) {
			screen.line = beat;
		}
		const bool cut = beat.kind == Beat::Kind::Line && screen.beatFrame >= beat.out &&
						 (input::has(pressed, Action::Confirm) || input::has(pressed, Action::Cancel));
		finished = ++screen.beatFrame >= beat.frames || cut;
	}
	if (finished) {
		screen.beats.pop_front();
		screen.beatFrame = 0;
	}
	return std::nullopt;
}

void playDoubleTurn(DoubleScreen &screen, const sim::battle::Turn &turn, const std::optional<BattleState> &after,
					const sim::battle::Data &data, const BattleText &text, const Pacing &pacing, const MoveSounds *sounds) {
	std::array<std::uint16_t, 4> hp{};
	for (std::size_t b = 0; b < 4; ++b) {
		hp[b] = screen.shown.battlers[b].hp;
	}
	std::array<bool, 4> eaten{};
	const auto eat = [&](std::uint8_t b) {
		const Battler &x = screen.shown.battlers[b];
		const auto to = eaten[b] ? std::nullopt : berryHeal(x, after, b, hp[b], turn.berried[b]);
		if (to) {
			playBerry(screen.beats, text, pacing, b, doubleForm(b), battlerName(x, text).size(), x.item, *to);
			hp[b] = *to;
			eaten[b] = true;
		}
	};
	std::optional<std::uint8_t> lastUser;
	for (const sim::battle::Action &action : turn.actions) {
		const std::uint8_t self = action.battler & 3, other = action.target & 3;
		// A move that hits both foes is one Action a target, under one message.
		if (lastUser != self) {
			Beat used = doubleLine(screen, text, pacing, kMoveUseMessages,
								   static_cast<std::uint16_t>(3 * action.move + doubleForm(self)), self, pacing.move);
			// The animations' scripts are by the attacker's side, the player's or the foe's.
			const std::uint8_t side = self & 1;
			const bool animated = sounds != nullptr && pacing.move != pacing.moveNoScene && action.move < (*sounds)[side].size();
			playUsed(screen.beats, used, animated ? (*sounds)[side][action.move] : std::vector<formats::move_animation::Sound>{},
					 screen.shown.battlers[self].species, self);
			lastUser = self;
		}
		if (!action.hit) {
			screen.beats.push_back(doubleLine(screen, text, pacing, kBattleBank,
											  static_cast<std::uint16_t>(kMissed + doubleForm(self)), self, pacing.hold));
			eat(self);
			continue;
		}
		const formats::move::Move *move = action.move < data.moves.size() ? &data.moves[action.move] : nullptr;
		const std::uint32_t factor =
			move != nullptr && move->power > 0 ? effectiveness(move->type, screen.shown.battlers[other], data) : 100;
		if (action.damage > 0) {
			hp[other] = static_cast<std::uint16_t>(hp[other] > action.damage ? hp[other] - action.damage : 0);
			screen.beats.push_back(hitSound(factor, other));
			screen.beats.push_back({Beat::Kind::Drain, 0, 0, other, hp[other], 0});
			screen.beats.push_back({Beat::Kind::Wait, 0, 0, 0, 0, pacing.afterDrain});
			if (action.critical) {
				screen.beats.push_back(doubleLine(screen, text, pacing, kBattleBank, kCritical, other, pacing.hold));
			}
		}
		if (factor == 0) {
			screen.beats.push_back(doubleLine(screen, text, pacing, kBattleBank,
											  static_cast<std::uint16_t>(kNoEffect + doubleForm(other)), other, pacing.hold));
		} else if (factor > 100 && action.damage > 0) {
			screen.beats.push_back(doubleLine(screen, text, pacing, kBattleBank, kSuper, other, pacing.hold));
		} else if (factor < 100 && action.damage > 0) {
			screen.beats.push_back(doubleLine(screen, text, pacing, kBattleBank, kNotVery, other, pacing.hold));
		}
		eat(self);
		eat(other);
		if (action.damage > 0 && hp[other] == 0) {
			screen.beats.push_back(cry(screen.shown.battlers[other].species, kCryFaint, other));
			screen.beats.push_back({Beat::Kind::Wait, 0, 0, 0, 0, pacing.faint});
			screen.beats.push_back(doubleLine(screen, text, pacing, kBattleBank,
											  static_cast<std::uint16_t>(kFainted + doubleForm(other)), other, pacing.hold));
		}
	}
	for (std::uint8_t b = 0; b < 4; ++b) {
		eat(b);
	}
	std::array<std::uint8_t, 4> level{};
	for (std::size_t b = 0; b < 4; ++b) {
		level[b] = screen.shown.battlers[b].level;
	}
	for (const sim::battle::Turn::MemberGain &g : turn.gains) {
		const std::uint8_t b = g.battler & 3;
		if (g.gain.experience == 0) {
			continue;
		}
		Beat gained = doubleLine(screen, text, pacing, kBattleBank, kGained, b, pacing.hold);
		gained.number = g.gain.experience;
		screen.beats.push_back(gained);
		for (std::uint8_t k = 0; k < g.gain.levels; ++k) {
			screen.beats.push_back({Beat::Kind::Level, 0, 0, b, 0, 0});
			Beat grew = doubleLine(screen, text, pacing, kBattleBank, kGrew, b, pacing.hold);
			grew.number = ++level[b];
			screen.beats.push_back(grew);
		}
	}
	if (after) {
		// PP, stats and moves as the turn left them; HP and levels are drawn as the beats reach them.
		const BattleState before = screen.shown;
		screen.shown = *after;
		for (std::size_t b = 0; b < 4; ++b) {
			screen.shown.battlers[b].hp = before.battlers[b].hp;
			screen.shown.battlers[b].level = before.battlers[b].level;
		}
		lookAt(screen, data);
	} else {
		screen.ending = true;
	}
}

void playDoubleReplace(DoubleScreen &screen, const BattleState &after, const BattleText &text, const Pacing &pacing) {
	const std::uint8_t b = screen.shown.replacing & 3;
	screen.sending.reset();
	screen.coming = after;
	screen.beats.push_back({Beat::Kind::SendIn, 0, 0, b, 0, 0});
	screen.beats.push_back(line(text, pacing, kBattleBank, kGo, b, pacing.hold, battlerName(after.battlers[b], text).size()));
	screen.beats.push_back(cry(after.battlers[b].species, kCryPlain, b));
	screen.beats.push_back({Beat::Kind::Wait, 0, 0, 0, 0, pacing.sendOut});
}

render::Picture doubleScreenPicture(const DoubleScreen &screen, const DoubleArt &art, const assets::HpBoxArt &boxes,
									const BattleText &text) {
	DoubleArt drawn{art.background, art.platforms, art.sprites, {}, text.box.frameColors[kMessageFrameFill], {}};
	for (std::size_t b = 0; b < 4; ++b) {
		const Battler &battler = screen.shown.battlers[b];
		if (battler.hp == 0 && screen.drainHp[b] == 0) {
			drawn.sprites[b] = {};  // fainted: its sprite and box are gone
			continue;
		}
		HpBoxShown shown;
		shown.name = battlerName(battler, text);
		shown.female = screen.female[b];
		shown.level = battler.level;
		shown.hp = static_cast<std::uint16_t>((screen.drainHp[b] + 255) / 256);
		shown.maxHp = battler.maxHp;
		drawn.hpBoxes[b] = doubleHpBoxPicture(boxes, text.font, b, shown);
	}
	MessageBuffers buffers;
	const formats::Message *message = nullptr;
	if (screen.line) {
		message = messageOf(text, screen.line->bank, screen.line->entry);
		buffers[0] = battlerName(screen.shown.battlers[screen.line->side & 3], text);
		buffers[1] = screen.line->item != 0 ? itemName(text, screen.line->item) : numberCodes(screen.line->number);
	} else if (screen.menu != BattleMenu::None) {
		message = messageOf(text, kBattleBank, kWhatWill);
		buffers[0] = battlerName(screen.shown.battlers[screen.asking & 3], text);
	}
	if (message != nullptr) {
		drawn.message = messagePicture(*message, 0, text.font, text.box, buffers);
	}
	render::Picture out = doubleBattlePicture(drawn);
	const Pen pen{out, text.font, rgba(text.box.windowColors[1]), rgba(text.box.windowColors[2])};
	const std::size_t k = screen.asking / 2u & 1u;
	if (screen.menu == BattleMenu::Commands) {
		drawCommands(out, pen, text, screen.command, screen.asking == 2 && screen.shown.battlers[0].hp > 0,
					 screen.shown.marsh);
	} else if (screen.menu == BattleMenu::Moves) {
		drawMoves(out, pen, text, screen.shown.battlers[screen.asking & 3], screen.move, screen.looks[k].maxPp,
				  screen.looks[k].moveTypes);
	} else if (screen.menu == BattleMenu::Members) {
		std::vector<Battler> members = screen.party;
		for (std::size_t side = 0; side < 2; ++side) {
			if (screen.out[side] < members.size()) {
				members[screen.out[side]] = screen.shown.battlers[2 * side];
				members[screen.out[side]].hp = static_cast<std::uint16_t>((screen.drainHp[2 * side] + 255) / 256);
			}
		}
		drawMembers(out, pen, text, members, screen.member);
	} else if (screen.menu == BattleMenu::Targets) {
		// The grid as kDoubleTargets: each battler's name, a fainted one's and the asking battler's left out.
		panel(out, text.box, 0, 18, 32, 6);
		for (std::uint8_t at = 0; at < 4; ++at) {
			const std::uint8_t b = kDoubleTargets[at];
			const std::int64_t x = at % 2 == 0 ? 24 : 152, y = at < 2 ? 156 : 172;
			if (b != screen.asking && screen.shown.battlers[b].hp > 0) {
				pen.write(battlerName(screen.shown.battlers[b], text), x, y);
			}
			if (at == screen.target) {
				pen.cursor(x - 8, y + 4);
			}
		}
	}
	if (screen.notice) {
		panel(out, text.box, 0, 18, 32, 6);
		pen.write(plainCodes("NOT THERE YET"), 16, 156);
	}
	return out;
}

Result<BattlePlay> BattlePlay::create(const rom::Image &image, const fs::Tree &tree) {
	auto data = sim::battle::readData(image);
	auto text = data ? readBattleText(tree) : std::unexpected(data.error());
	auto boxes = text ? assets::readHpBoxArt(image, tree) : std::unexpected(text.error());
	auto tables = boxes ? assets::readPlatformTables(image) : std::unexpected(boxes.error());
	auto pockets = tables ? readPocketArt(tree) : std::unexpected(tables.error());
	auto sounds = pockets ? readMoveSounds(tree) : std::unexpected(pockets.error());
	if (!sounds) {
		return std::unexpected(Error{"the battle screen: " + sounds.error().message});
	}
	return BattlePlay(tree, std::move(*data), std::move(*text), std::move(*boxes), *tables, std::move(*pockets),
					  std::move(*sounds));
}

std::optional<sim::wild::Choice> BattlePlay::stepPockets(const Game &game, const input::Actions &pressed) {
	if (!pockets_) {
		pockets_ = openPocketScreen(pocketMemory_, game.wild().bag);
	}
	const std::optional<std::uint16_t> chosen = stepPocketScreen(*pockets_, game.wild().bag, pressed);
	sounds_.insert(sounds_.end(), pockets_->sounds.begin(), pockets_->sounds.end());
	if (chosen || pockets_->closed) {
		pocketMemory_ = pockets_->at;
		pockets_.reset();
		screen_->menu = chosen ? BattleMenu::None : BattleMenu::Commands;
	}
	if (chosen) {
		return sim::wild::Choice{.kind = sim::wild::Choice::Kind::Item, .item = *chosen};
	}
	return std::nullopt;
}

Result<void> BattlePlay::stepDouble(Game &game, const input::Actions &pressed) {
	if (!doubleScreen_) {
		const sim::battle::BattleState &state = *game.doubles();
		DoubleScreen opened = openDouble(state, data_);
		cryFoes(opened);
		auto ground = assets::battleBackground(*tree_, kBackground);
		if (!ground) {
			return std::unexpected(Error{"the battle's background: " + ground.error().message});
		}
		DoubleArt art{std::move(*ground), {}, {}, {}, 0, {}};
		for (std::uint8_t side = 0; side < 2; ++side) {
			auto platform = assets::battlePlatform(*tree_, tables_, kPlatformKind, side);
			if (!platform) {
				return std::unexpected(Error{"the battle's art: " + platform.error().message});
			}
			art.platforms[side] = std::move(*platform);
		}
		for (std::uint8_t b = 0; b < 4; ++b) {
			auto sprite = assets::pokemonSprite(*tree_, {state.battlers[b].species, b % 2 == 0,
														 opened.female[b].value_or(false), false});
			if (!sprite) {
				return std::unexpected(Error{"the battle's art: " + sprite.error().message});
			}
			art.sprites[b] = std::move(*sprite);
		}
		doubleScreen_ = std::move(opened);
		doubleArt_ = std::move(art);
		for (std::size_t b = 0; b < 4; ++b) {
			doubleSprites_[b] = {state.battlers[b].species, doubleScreen_->female[b]};
		}
	}
	sounds_.clear();
	cries_.clear();
	doubleScreen_->party = game.wild().party;
	doubleScreen_->out = game.wild().doublesMembers;
	const auto choices = stepDoubleScreen(*doubleScreen_, pressed, data_, pacing_, drain_);
	sounds_ = doubleScreen_->sounds;
	cries_ = doubleScreen_->cries;
	panned_ = doubleScreen_->panned;
	if (choices) {
		auto turn = game.chooseDouble(*choices);
		if (!turn) {
			(void)ask(*doubleScreen_, 0);
			return std::unexpected(Error{"the battle refused the choice: " + turn.error().message});
		}
		playDoubleTurn(*doubleScreen_, *turn, game.doubles(), data_, text_, pacing_, &moveSounds_);
	}
	if (const auto member = doubleScreen_->sending) {
		if (auto sent = game.replaceDouble(*member); !sent || !game.doubles()) {
			doubleScreen_->sending.reset();
			doubleScreen_->menu = BattleMenu::Members;
			return std::unexpected(Error{"the battle refused the member: " + (sent ? std::string("the battle ended") : sent.error().message)});
		}
		playDoubleReplace(*doubleScreen_, *game.doubles(), text_, pacing_);
	}
	for (std::uint8_t b = 0; b < 4; ++b) {
		const Battler &shown = doubleScreen_->shown.battlers[b];
		const std::pair<std::uint16_t, std::optional<bool>> look{shown.species, doubleScreen_->female[b]};
		if (look != doubleSprites_[b]) {
			auto sprite = assets::pokemonSprite(*tree_, {shown.species, b % 2 == 0, look.second.value_or(false), false});
			if (!sprite) {
				return std::unexpected(Error{"the sent-in Pokémon's sprite: " + sprite.error().message});
			}
			doubleArt_.sprites[b] = std::move(*sprite);
			doubleSprites_[b] = look;
		}
	}
	if (doubleScreen_->done) {
		doubleScreen_.reset();
	}
	return {};
}

Result<void> BattlePlay::step(Game &game, const input::Actions &pressed, std::uint64_t now) {
	drain_.now = now;
	if (!screen_ && !doubleScreen_) {
		// The scene as the battle begins; the options cannot change during it.
		const bool off = sim::options::fromWord(game.scripts().options).at(sim::options::Row::Scene) == sim::options::kSceneOff;
		pacing_.move = off ? Pacing{}.moveNoScene : Pacing{}.move;
	}
	if (doubleScreen_ || (!screen_ && game.doubles())) {
		return stepDouble(game, pressed);
	}
	if (!screen_) {
		if (!game.battle()) {
			return {};
		}
		const BattleState &state = *game.battle();
		BattleScreen opened = openBattle(state, data_, text_, pacing_);
		auto ground = assets::battleBackground(*tree_, kBackground);
		if (!ground) {
			return std::unexpected(Error{"the battle's background: " + ground.error().message});
		}
		BattleArt art{std::move(*ground), {}, {}, {}, 0, {}};
		for (std::uint8_t side = 0; side < 2; ++side) {
			auto platform = assets::battlePlatform(*tree_, tables_, kPlatformKind, side);
			auto sprite = platform ? assets::pokemonSprite(*tree_, {state.battlers[side].species, side == 0,
																	opened.female[side].value_or(false), false})
								   : std::unexpected(platform.error());
			if (!sprite) {
				return std::unexpected(Error{"the battle's art: " + sprite.error().message});
			}
			art.platforms[side] = std::move(*platform);
			art.sprites[side] = std::move(*sprite);
		}
		opened.traded = state.battlers[0].trainerId != game.wild().trainerId;
		screen_ = std::move(opened);
		art_ = std::move(art);
		spriteSpecies_ = state.battlers[0].species;
		spriteFemale_ = screen_->female[0];
	}
	screen_->party = game.wild().party;
	screen_->fighting = game.wild().fighting;
	screen_->playerName = playerName_;
	bag_ = game.wild().bag;
	sounds_.clear();
	// The pocket screen's frame does not step the battle screen: what it last asked for is not asked again.
	screen_->sounds.clear();
	screen_->cries.clear();
	screen_->panned.clear();
	std::optional<sim::wild::Choice> choice = screen_->menu == BattleMenu::Pockets
												  ? stepPockets(game, pressed)
												  : stepBattleScreen(*screen_, pressed, pacing_, drain_);
	sounds_.insert(sounds_.end(), screen_->sounds.begin(), screen_->sounds.end());
	cries_ = screen_->cries;
	panned_ = screen_->panned;
	if (choice) {
		const bool switching = choice->kind == sim::wild::Choice::Kind::Switch;
		const bool waited = sim::wild::waiting(game.wild());
		auto turn = game.choose(*choice);
		if (!turn && choice->kind == sim::wild::Choice::Kind::Item) {
			// An item the battle does not play: the notice, as for a command not there.
			screen_->menu = BattleMenu::Commands;
			screen_->notice = true;
			return {};
		}
		if (!turn) {
			screen_->menu = waited ? BattleMenu::Members : BattleMenu::Commands;
			return std::unexpected(Error{"the battle refused the choice: " + turn.error().message});
		}
		if (switching) {
			const Battler &member = screen_->party[choice->member];
			playSwitch(*screen_, choice->member, fighterLooks(member, data_, member.trainerId != game.wild().trainerId),
					   text_, pacing_);
		}
		playTurn(*screen_, *turn, game.battle(), game.battle() ? std::nullopt : game.wild().last, data_, text_, pacing_,
				 &moveSounds_);
		// Baton Pass or Roar brought the player's member in: its moves are the menu's (its coming in is not drawn, O164).
		if (turn->playerForcedIn && game.battle()) {
			const Battler &in = game.battle()->battlers[0];
			screen_->look(fighterLooks(in, data_, in.trainerId != game.wild().trainerId));
		}
		screen_->mustSwitch = sim::wild::waiting(game.wild());
		if (game.wild().switchOffered) {
			askSwitch(*screen_, game.wild().trainer, data_, text_, pacing_);
		}
	}
	if (const auto answer = std::exchange(screen_->answered, std::nullopt)) {
		if (auto taken = game.answer(*answer); !taken) {
			screen_->menu = BattleMenu::Question;
			return std::unexpected(Error{"the battle refused the answer: " + taken.error().message});
		}
		screen_->asking.reset();
		if (*answer) {
			const Battler &member = screen_->party[**answer];
			playSwitch(*screen_, **answer, fighterLooks(member, data_, member.trainerId != game.wild().trainerId),
					   text_, pacing_);
		}
		screen_->beats.push_back({Beat::Kind::Foe, 0, 0, 0, 0, 0, 0, 1});
	}
	const Battler &fighter = screen_->shown.battlers[0];
	if (fighter.species != spriteSpecies_ || screen_->female[0] != spriteFemale_) {
		auto sprite = assets::pokemonSprite(*tree_, {fighter.species, true, screen_->female[0].value_or(false), false});
		if (!sprite) {
			return std::unexpected(Error{"the sent-in Pokémon's sprite: " + sprite.error().message});
		}
		art_.sprites[0] = std::move(*sprite);
		spriteSpecies_ = fighter.species;
		spriteFemale_ = screen_->female[0];
	}
	if (screen_->done) {
		screen_.reset();
	}
	return {};
}

Result<render::Scene> BattlePlay::scene(render::Renderer &renderer, std::uint64_t now) {
	if (screen_ || doubleScreen_) {
		drain_.now = now;
		render::Picture picture;
		if (doubleScreen_) {
			showDrain(*doubleScreen_, drain_);
			picture = doubleScreenPicture(*doubleScreen_, doubleArt_, boxes_, text_);
		} else if (pockets_) {
			showDrain(*screen_, drain_);
			const std::optional<std::uint16_t> item = shownItem(bag_, *pockets_);
			auto icon = itemIcons_.find(item);
			if (icon == itemIcons_.end()) {
				auto read = readItemIcon(*tree_, pocketArt_, item);
				icon = itemIcons_.emplace(item, read ? std::optional<ItemIcon>(std::move(*read)) : std::nullopt).first;
			}
			picture = pocketPicture(pocketArt_, bag_, *pockets_, icon->second ? &*icon->second : nullptr);
		} else {
			showDrain(*screen_, drain_);
			picture = battleScreenPicture(*screen_, art_, boxes_, text_);
		}
		if (!texture_ || picture.rgba != drawn_.rgba) {
			auto texture = renderer.makeTexture(picture, {render::Filter::Nearest, true});
			if (!texture) {
				return std::unexpected(Error{"the battle's picture: " + texture.error().message});
			}
			if (texture_) {
				leaving_.push_back(std::move(texture_));
			}
			texture_ = std::make_shared<const render::Texture>(std::move(*texture));
			drawn_ = std::move(picture);
		}
	}
	if (!texture_) {
		return std::unexpected(Error{"the battle screen has nothing to draw: no battle is on"});
	}
	// The DS screen in clip space, y down.
	vertices_ = {{{{-1, -1, 0.5f}, {255, 255, 255, 255}, {0, 0}},
				  {{1, -1, 0.5f}, {255, 255, 255, 255}, {1, 0}},
				  {{1, 1, 0.5f}, {255, 255, 255, 255}, {1, 1}},
				  {{-1, 1, 0.5f}, {255, 255, 255, 255}, {0, 1}}}};
	batches_[0] = {0, 6, {texture_.get(), render::Blend::None}};
	render::Scene scene;
	scene.vertices = vertices_;
	scene.indices = indices_;
	scene.main.batches = batches_;
	return scene;
}

void BattlePlay::pictureEnded() {
	gone_ = std::exchange(leaving_, {});
}

void BattlePlay::forget() {
	texture_.reset();
	leaving_.clear();
	gone_.clear();
}

}  // namespace pt::apps
