#include "apps/battle_screen.h"

#include "apps/menu_draw.h"
#include "apps/party_medicine.h"

#include <algorithm>
#include <ranges>
#include <string>
#include <span>
#include <string_view>
#include <utility>

#include "sim/options.h"

#include "apps/battle_screen_parts.h"
#include "apps/battle_screen_arrivals.h"
#include "apps/battle_screen_stages.h"

namespace pt::apps {

using namespace battle_parts;

Result<BattleText> readBattleText(const fs::Tree &tree) {
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto box = readMessageArt(tree);
	auto banks = tree.archive("msgdata/pl_msg.narc");
	if (!font || !box || !banks) {
		return std::unexpected(!font ? font.error() : !box ? box.error() : banks.error());
	}
	BattleText out{std::move(*font), std::move(*box), {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}};
	const std::array<std::pair<std::uint16_t, std::vector<formats::Message> *>, 14> wanted{{
		{kBattleBank, &out.battle}, {kMoveUseMessages, &out.moveUse}, {kSpeciesNames, &out.species},
		{kMoveNames, &out.moves}, {kMoveNamesInLines, &out.movesInLines}, {kTypeNames, &out.types}, {kItemNameBank, &out.items}, {kAbilityNames, &out.abilities},
		{kTrainerNames, &out.trainerNames}, {kTrainerClasses, &out.trainerClasses}, {kTrainerLines, &out.trainerLines},
		{kMemberMessages, &out.members}, {kAilmentNames, &out.ailments}, {kFlavourNames, &out.flavours}}};
	for (const auto &[n, into] : wanted) {
		auto file = banks->member(n);
		auto bank = file ? formats::readBank(*file, out.font.glyphs.size()) : std::unexpected(file.error());
		if (!bank) {
			return std::unexpected(Error{"message bank " + std::to_string(n) + ": " + bank.error().message});
		}
		*into = std::move(*bank);
	}
	auto window = readMenuArt(tree);
	// The level's window's names, by row (battle-view.md, A level).
	constexpr std::uint16_t kStatNames = 551;
	constexpr std::array<std::size_t, kLevelStats> kStatEntries{8, 1, 2, 4, 5, 3};
	auto stats = banks->member(kStatNames);
	auto names = stats ? formats::readBank(*stats, out.font.glyphs.size()) : std::unexpected(stats.error());
	if (!window || !names) {
		return std::unexpected(!window ? window.error() : names.error());
	}
	if (names->size() <= std::ranges::max(kStatEntries)) {
		return std::unexpected(Error{"message bank " + std::to_string(kStatNames) + " names too few stats"});
	}
	out.window = std::move(*window);
	for (const std::size_t entry : kStatEntries) {
		out.stats.push_back(characters((*names)[entry]));
	}
	for (const formats::Message &name : *names) {
		out.stages.push_back(characters(name));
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
	return battler.species < text.species.size() ? characters(text.species[battler.species]) : std::vector<std::uint16_t>{};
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
			looks.maxPp[k] = sim::battle::mostPp(data.moves[move].pp, battler.ppUps[k]);
			const auto effect = static_cast<sim::battle::Effect>(data.moves[move].effect);
			using sim::battle::Effect;
			looks.sendsBack[k] = effect == Effect::BatonPass || effect == Effect::UTurn || effect == Effect::HealingWish;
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

std::uint32_t cryWait(const Pacing &pacing, std::uint16_t species, std::uint8_t side) {
	if (species >= pacing.cryDelays.size()) {
		return 0;
	}
	const assets::CryDelay &delay = pacing.cryDelays[species];
	const std::uint32_t steps = side % 2 == 1 ? delay.front : delay.back;
	return steps == 0 ? 0 : steps * 2 - 1;
}

std::uint32_t entranceWait(const Pacing &pacing, std::uint16_t species, std::uint8_t side) {
	constexpr std::uint32_t kUsual = 59, kOwnLeast = 95, kOwnOver = 44;  // the player's side's, to the menu
	const bool known = species < pacing.cryDelays.size();
	if (side % 2 == 1) {
		return known ? pacing.cryDelays[species].moves : kUsual;
	}
	return known ? std::max(kOwnLeast, pacing.cryDelays[species].backMoves + kOwnOver) : kOwnLeast;
}

BattleScreen openBattle(const BattleState &state, const sim::battle::Data &data, const BattleText &text, const Pacing &pacing) {
	BattleScreen screen;
	screen.shown = state;
	screen.look(fighterLooks(state.battlers[0], data, false));
	screen.female[1] = isFemale(state.battlers[1], data);
	for (std::size_t side = 0; side < 2; ++side) {
		screen.drainHp[side] = std::uint32_t{state.battlers[side].hp} * 256;
	}
	screen.beats.push_back(cry(cryOf(state.battlers[1]), appearingCry(state.battlers[1]), 1));
	if (state.kind == sim::battle::Kind::Wild) {
		screen.beats.push_back(line(screen, text, pacing, kBattleBank, kWildAppeared, 1, pacing.hold));
	}
	screen.beats.push_back(line(screen, text, pacing, kBattleBank, kGo, 0, pacing.hold));
	screen.beats.push_back(cry(cryOf(state.battlers[0]), kCryPlain, 0));
	screen.beats.push_back({Beat::Kind::Wait, 0, 0, 0, 0, pacing.sendOut});
	return screen;
}

void playOpening(BattleScreen &screen, const std::vector<Battler> &party, std::size_t foes, const BattleText &text,
				 const Pacing &pacing) {
	const bool trainer = screen.shown.kind == sim::battle::Kind::Trainer;
	const std::uint32_t toMenu = kThrowToStands + entranceWait(pacing, screen.shown.battlers[0].species, 0);
	const std::uint32_t entrance = entranceWait(pacing, screen.shown.battlers[1].species, 1);
	BattleOpening opening;
	opening.trainer = trainer;
	opening.rows[0] = rowOf(party);
	opening.rows[1].fill(RowBall::Empty);
	std::fill_n(opening.rows[1].begin(), std::min(foes, kRowBalls), RowBall::Well);
	opening.start(OpeningPart::Slide);
	screen.opening = opening;
	Beat go = line(screen, text, pacing, kBattleBank, kGo, 0, 0);
	if (!trainer) {
		screen.beats = {wait(kStandsAt + entrance), line(screen, text, pacing, kBattleBank, kWildAppeared, 1, pacing.hold)};
		go.frames = go.out + kGoToThrow;
		go.out = go.frames;  // the throw waits for the whole line
		screen.beats.insert(screen.beats.end(), {go, part(OpeningPart::PlayerThrow), wait(toMenu)});
		tellOpeners(tellerOf(screen, text, pacing), screen.shown);
		return;
	}
	screen.beats = {wait(kRowsAt), part(OpeningPart::Rows), wait(kRowsToLine)};
	const auto &names = screen.trainerNames;
	const auto says = [&](std::uint16_t entry, std::uint32_t frames) {
		Beat said = line(text, pacing, kBattleBank, entry, kFoeTrainer, pacing.hold, names[0].size(), names[1].size());
		if (frames != 0) {
			const std::size_t foe = battlerName(screen.shown.battlers[1], text).size();
			const std::uint32_t letters = lettersOf(text, kBattleBank, entry, {names[0].size(), names[1].size(), foe, 0}) + 1;
			said.frames = said.out = std::max(frames, letters * pacing.letter + kSentOutStays);
			said.least = frames;
		}
		return said;
	};
	const bool named = !names[1].empty();  // a Frontier's trainer has no name in the bank
	screen.beats.push_back(named ? says(kChallenged, 0) : wait(kUnnamedStands));
	screen.beats.insert(screen.beats.end(), {part(OpeningPart::FoeRowGone), part(OpeningPart::FoeThrow)});
	screen.beats.push_back(named ? says(kSentOut, kFoeSendsOut + entrance) : wait(kFoeSendsOut + entrance));
	go.frames = go.out = go.least = toMenu;
	screen.beats.insert(screen.beats.end(), {part(OpeningPart::PlayerRowGone), part(OpeningPart::PlayerThrow), go});
	tellOpeners(tellerOf(screen, text, pacing), screen.shown);
}

namespace battle_parts {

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

}  // namespace battle_parts

void showDrain(BattleScreen &screen, const DrainClock &clock) {
	if (clock.mode == HpDrain::Fast && screen.menu == BattleMenu::None && !screen.beats.empty() &&
		screen.beats.front().kind == Beat::Kind::Drain && screen.drainStart) {
		const Beat beat = screen.beats.front();
		screen.drainHp[beat.side] = fastHp(screen.drainStart, screen.drainFrom, screen.drainHp[beat.side], beat, clock);
	}
}

namespace {

sim::wild::Choice usedOn(BattleScreen &screen, std::uint8_t slot) {
	screen.menu = BattleMenu::None;
	return {.kind = sim::wild::Choice::Kind::Item, .slot = slot, .member = screen.member,
			.item = std::exchange(screen.itemUse, std::nullopt)->item};
}

// The move under the cursor is chosen. Baton Pass, U-turn or Healing Wish with a member able to come in: the members open to pick it first
// (battle-moves.md, U-turn: the game asks after the hit; the pick makes no draw).
std::optional<sim::wild::Choice> moveTaken(BattleScreen &screen) {
	const auto benched = [&](std::size_t k) { return k != screen.fighting && screen.party[k].hp > 0; };
	const std::size_t count = std::min<std::size_t>(screen.party.size(), 6);
	if (!screen.bars.none && screen.sendsBack[screen.move & 3] && std::ranges::any_of(std::views::iota(std::size_t{0}, count), benched)) {
		screen.menu = BattleMenu::Members;
		screen.member = screen.fighting;
		screen.passing = screen.move;
		return std::nullopt;
	}
	screen.menu = BattleMenu::None;
	return sim::wild::Choice{.kind = sim::wild::Choice::Kind::Move, .slot = screen.move};
}

// The members open for an item: any of them can be picked, the fighter and a fallen one too.
std::optional<sim::wild::Choice> stepItemMember(BattleScreen &screen, const input::Actions &pressed, std::size_t count) {
	if (input::has(pressed, Action::Confirm) && screen.member < count) {
		if (!screen.itemUse->asksMove) {
			return usedOn(screen, 0);
		}
		screen.menu = BattleMenu::Moves;
		screen.move = 0;
	} else if (input::has(pressed, Action::Cancel)) {
		screen.menu = BattleMenu::Pockets;
		screen.itemUse.reset();
	}
	return std::nullopt;
}

// The member's moves open for the one an item gives PP.
std::optional<sim::wild::Choice> stepItemMove(BattleScreen &screen, input::Actions pressed, const input::Pointer &pointer) {
	pressed = pointAt(kMoveGrid, screen.move, pressed, pointer);
	if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
		screen.move ^= 2;
	}
	if (input::has(pressed, Action::Left) || input::has(pressed, Action::Right)) {
		screen.move ^= 1;
	}
	if (input::has(pressed, Action::Confirm) && screen.party[screen.member].moves[screen.move & 3] != 0) {
		return usedOn(screen, screen.move);
	}
	if (input::has(pressed, Action::Cancel)) {
		screen.menu = BattleMenu::Members;
	}
	return std::nullopt;
}

}  // namespace

std::optional<sim::wild::Choice> stepBattleScreen(BattleScreen &screen, input::Actions pressed, const Pacing &pacing,
												  const DrainClock &clock, const input::Pointer &pointer) {
	screen.sounds.clear();
	screen.cries.clear();
	screen.panned.clear();
	screen.stopped.clear();
	if (screen.done || screen.menu == BattleMenu::Pockets) {
		return std::nullopt;
	}
	if (screen.menu == BattleMenu::Members) {
		if (screen.stays) {  // the line, until any press
			screen.stays = !pressed.any();
			return std::nullopt;
		}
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
		if (screen.itemUse) {
			return stepItemMember(screen, pressed, count);
		}
		if (input::has(pressed, Action::Confirm) && cursor < count && cursor != screen.fighting && screen.party[cursor].hp > 0) {
			if (!screen.asking && !screen.passing && !screen.mustSwitch && screen.bars.frees != sim::battle::HoldEffect::ShedShell && sim::battle::mustStay(screen.shown, 0)) {
				screen.stays = true;
				return std::nullopt;
			}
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
	if (screen.menu == BattleMenu::Forfeit) {
		if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
			screen.answerCursor ^= 1;
		}
		const bool no = input::has(pressed, Action::Cancel) || screen.answerCursor != 0;
		if (input::has(pressed, Action::Cancel) || input::has(pressed, Action::Confirm)) {
			screen.menu = no ? BattleMenu::Commands : BattleMenu::None;
			return no ? std::nullopt : std::optional(sim::wild::Choice{.kind = sim::wild::Choice::Kind::Run});
		}
		return std::nullopt;
	}
	if (screen.menu == BattleMenu::Moves && screen.itemUse) {
		return stepItemMove(screen, pressed, pointer);
	}
	if (screen.menu != BattleMenu::None) {
		// A move key picks the move as Fight then the move would; the mouse moves the cursor and clicks
		// (controls.md, The PC interface). The Great Marsh's menu has no moves.
		const Battler &fighter = screen.shown.battlers[0];
		const std::optional<std::uint8_t> slot = screen.shown.marsh ? std::nullopt : moveKey(pressed);
		if (slot && (screen.bars.held || screen.bars.none)) {
			screen.menu = BattleMenu::Commands;  // any move key is Fight
			screen.command = 0;
			pressed = confirmOnly();
		} else if (slot && fighter.moves[*slot] != 0 && (fighter.pp[*slot] > 0 || screen.bars.of[*slot])) {
			screen.menu = BattleMenu::Moves;
			screen.move = *slot;
			pressed = confirmOnly();
		} else if (screen.menu == BattleMenu::Commands) {
			pressed = pointAt(kCommandGrid, screen.command, pressed, pointer);
		} else {
			pressed = pointAt(kMoveGrid, screen.move, pressed, pointer);
		}
		const bool any = pressed.any();
		std::uint8_t &cursor = screen.menu == BattleMenu::Commands ? screen.command : screen.move;
		if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
			cursor ^= 2;
		}
		if (input::has(pressed, Action::Left) || input::has(pressed, Action::Right)) {
			cursor ^= 1;
		}
		if (any) {
			screen.notice = screen.noEffect = false;
		}
		if (input::has(pressed, Action::Confirm)) {
			if (screen.menu == BattleMenu::Commands && screen.shown.marsh) {
				// The Great Marsh's menu chooses at once.
				screen.menu = BattleMenu::None;
				return sim::wild::Choice{.kind = kMarshChoices[screen.command & 3]};
			}
			if (screen.menu == BattleMenu::Commands) {
				if (screen.command == 0) {
					if (const auto atOnce = playedAtOnce(screen, pacing)) {
						screen.move = *atOnce;
						return moveTaken(screen);
					}
					screen.menu = BattleMenu::Moves;
				} else if (screen.command == 1 && screen.facility) {
					screen.menu = BattleMenu::None;
					screen.beats.push_back({Beat::Kind::Line, kBattleBank, kNoItems, 0, 0, pacing.hold * 2});
				} else if (screen.command == 1) {
					screen.menu = BattleMenu::Pockets;
				} else if (screen.command == 2) {
					screen.menu = BattleMenu::Members;
					screen.member = screen.fighting;
				} else if (screen.command == 3 && screen.facility) {
					screen.menu = BattleMenu::Forfeit;
					screen.answerCursor = 0;
				} else if (screen.command == 3) {
					if (screen.shown.kind == sim::battle::Kind::Trainer) {
						screen.menu = BattleMenu::None;
						screen.beats.push_back({Beat::Kind::Line, kBattleBank, kNoRunning, 0, 0, pacing.hold * 2});
						return std::nullopt;
					}
					screen.menu = BattleMenu::None;
					if (const auto barred = barredFromRunning(screen.shown, screen.bars, pacing)) {
						screen.beats.push_back(*barred);
						return std::nullopt;
					}
					return sim::wild::Choice{.kind = sim::wild::Choice::Kind::Run};
				} else {
					screen.notice = true;
				}
			} else {
				const Battler &self = screen.shown.battlers[0];
				if (refused(screen, self, screen.move, pacing)) {
					return std::nullopt;
				}
				if (self.moves[screen.move] != 0 && self.pp[screen.move] > 0) {
					return moveTaken(screen);
				}
			}
		} else if (input::has(pressed, Action::Cancel) && screen.menu == BattleMenu::Moves) {
			screen.menu = BattleMenu::Commands;
		}
		return std::nullopt;
	}
	stepLateCries(screen);
	for (const BattleOpening::Heard &heardNow : {screen.opening ? screen.opening->step() : BattleOpening::Heard{},
												 screen.nextFoe ? screen.nextFoe->step() : BattleOpening::Heard{}, screen.own.step()}) {
		for (const PannedSound &sound : heardNow.sounds) {
			hear(screen.sounds, screen.panned, battle_parts::sound(sound.sequence, sound.pan));
		}
		for (const std::uint8_t side : heardNow.cries) {
			appears(screen, screen.shown.battlers[side], side, pacing);
		}
	}
	if (screen.thrown) {
		++screen.thrown->frames;
	}
	// Sounds, cries, the foe's showing and who comes in take no frame of their own: they happen with the beat after them.
	while (!screen.beats.empty()) {
		const Beat &instant = screen.beats.front();
		if (instant.kind == Beat::Kind::Foe) {
			screen.foeHidden = instant.number == 0;
		} else if (instant.kind == Beat::Kind::Enter) {
			battle_parts::enter(screen, instant);
		} else if (instant.kind == Beat::Kind::Opening) {
			if (screen.opening) {
				screen.opening->start(static_cast<OpeningPart>(instant.number));
			}
		} else if (instant.kind == Beat::Kind::NextFoe) {
			if (screen.nextFoe) {
				screen.nextFoe->empty = true;
				screen.nextFoe->frames = instant.number != 0 ? std::optional(0u) : std::nullopt;
			}
		} else if (instant.kind == Beat::Kind::OwnSwitch) {
			screen.own.start(static_cast<OwnSwitch::Part>(instant.number));
		} else if (instant.kind == Beat::Kind::Throw) {
			screen.thrown = BallThrow{static_cast<std::uint16_t>(instant.number), instant.side, instant.entry != 0, 0};
		} else if (!heard(screen, instant)) {
			break;
		}
		screen.beats.pop_front();
	}
	if (screen.beats.empty()) {
		screen.line.reset();
		screen.opening.reset();
		if (!screen.asking) {
			screen.nextFoe.reset();  // it is out, and else its place waits for the answer
		}
		if (screen.thrown && !screen.thrown->caught) {
			screen.thrown.reset();
		}
		if (screen.mustSwitch) {
			screen.menu = BattleMenu::Members;
			screen.member = screen.fighting;
		} else if (screen.asking && !screen.answered) {
			screen.menu = BattleMenu::Question;
			screen.answerCursor = 0;
		} else if (screen.shown.over || screen.ending) {
			screen.done = true;
		} else if (!reopened(screen)) {
			screen.menu = BattleMenu::Commands;
		}
		return std::nullopt;
	}
	Beat &beat = screen.beats.front();
	if (beat.kind == Beat::Kind::Learn) {
		return std::nullopt;
	}
	bool finished = false;
	if (beat.kind == Beat::Kind::SendIn) {
		if (screen.coming) {
			screen.shown.battlers[0] = *std::exchange(screen.coming, std::nullopt);
			screen.drainHp[0] = std::uint32_t{screen.shown.battlers[0].hp} * 256;
			screen.look(screen.comingLooks);
			screen.balls[0] = screen.comingBall != 0 ? screen.comingBall : screen.balls[0];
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
	} else if (beat.kind == Beat::Kind::Trainer) {
		finished = slideTrainer(screen, beat, pacing);
	} else if (beat.kind == Beat::Kind::Level) {
		sim::battle::Battler &fighter = screen.shown.battlers[0];
		++fighter.level;
		if (beat.number != 0) {
			fighter.hp = beat.hp;
			fighter.maxHp = static_cast<std::uint16_t>(beat.number);
			screen.drainHp[0] = std::uint32_t{fighter.hp} * 256;
		}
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
			screen.letterFrames = static_cast<std::uint8_t>(pacing.letter);
		}
		const bool cut = (beat.kind == Beat::Kind::Line || beat.kind == Beat::Kind::Stats) && screen.beatFrame >= beat.out &&
						 (input::has(pressed, Action::Confirm) || input::has(pressed, Action::Cancel));
		finished = ++screen.beatFrame >= beat.frames || cut;
	}
	if (finished) {
		screen.beats.pop_front();
		screen.beatFrame = 0;
	}
	return std::nullopt;
}

// Enter: the side's newcomer takes its place, with its own HP.
void battle_parts::enter(BattleScreen &screen, const Beat &beat) {
	const std::size_t side = beat.side % screen.entering.size();
	if (beat.number >= screen.entering[side].size()) {
		return;
	}
	const Battler &in = screen.entering[side][beat.number];
	screen.shown.battlers[side] = in;
	screen.dolls[beat.side % screen.dolls.size()] = Doll::None;
	screen.away[beat.side % screen.away.size()] = false;  // whoever a Roar drove off is out of sight
	screen.drainHp[side] = std::uint32_t{in.hp} * 256;
	if (side == 0 && screen.enteringLooks) {
		screen.look(*std::exchange(screen.enteringLooks, std::nullopt));
		screen.move = 0;
	}
}

void playNextFoe(BattleScreen &screen, const BattleText &text, const Pacing &pacing) {
	if (!screen.nextFoe) {
		return;
	}
	Battler &foe = screen.entering[1].empty() ? screen.shown.battlers[1] : screen.entering[1].back();
	const auto came = static_cast<std::uint16_t>(foe.hp + lostToHazards(screen.shown, 1, foe));
	foe.hp = came;  // drawn so until the rocks' line
	const auto &names = screen.trainerNames;
	const std::uint32_t toMenu = kNextLettersToOpen + kNextOpenToMenu + entranceWait(pacing, foe.species, 1);
	screen.beats.push_back({.kind = Beat::Kind::NextFoe, .number = 1});
	screen.beats.push_back(wait(kNextRowToLine));
	if (names[1].empty()) {  // a Frontier's trainer has no name in the bank
		screen.beats.push_back(wait(toMenu));
		tellComing(tellerOf(screen, text, pacing), 1, std::array<std::uint8_t, 1>{0}, screen.shown, came);
		return;
	}
	Beat said{.bank = kBattleBank, .entry = kSentOut, .side = kFoeTrainer};
	screen.nextFoe->letters = pacing.letter * lettersOf(text, kBattleBank, kSentOut,
														{names[0].size(), names[1].size(), battlerName(foe, text).size(), 0});
	said.frames = said.out = screen.nextFoe->letters + toMenu;
	screen.beats.push_back(said);
	tellComing(tellerOf(screen, text, pacing), 1, std::array<std::uint8_t, 1>{0}, screen.shown, came);
}

void askSwitch(BattleScreen &screen, std::uint16_t trainer, const sim::battle::Data &data, const BattleText &text,
			   const Pacing &pacing) {
	std::array<std::vector<std::uint16_t>, 2> names = trainerNames(trainer, data, text);
	const Battler &foe = screen.entering[1].empty() ? screen.shown.battlers[1] : screen.entering[1].back();
	const std::uint32_t out =
		lettersOf(text, kBattleBank, kSwitchQuestion,
				  {names[0].size(), names[1].size(), battlerName(foe, text).size(), 0}) * pacing.letter;
	if (!screen.nextFoe) {  // a battle gone back to
		screen.nextFoe = NextFoe{.row = nextRow(screen.shown)};
		screen.beats.push_back({.kind = Beat::Kind::NextFoe});
	}
	screen.beats.push_back({Beat::Kind::Line, kBattleBank, kSwitchQuestion, 1, 0, out, out});
	screen.asking = std::move(names);
	screen.answered.reset();
}

namespace {

Beat ownPart(OwnSwitch::Part which) {
	return {.kind = Beat::Kind::OwnSwitch, .number = std::to_underlying(which)};
}

}  // namespace

void playSwitch(BattleScreen &screen, std::uint8_t member, const FighterLooks &looks, const BattleText &text,
				const Pacing &pacing) {
	if (member >= screen.party.size()) {
		return;
	}
	if (!screen.mustSwitch) {
		Beat back = line(screen, text, pacing, kBattleBank, callingLine(screen.shown), 0, 0);
		screen.own.backLetters = back.out;
		back.frames = back.out = back.out + kBackToOutLine;
		screen.beats.push_back(ownPart(OwnSwitch::Part::GoesBack));
		screen.beats.push_back(back);
	}
	screen.coming = screen.party[member];
	screen.comingLooks = looks;
	screen.mustSwitch = false;
	Beat go = line(text, pacing, kBattleBank, sendingLine(screen.shown.battlers[1]), 0, 0, battlerName(*screen.coming, text).size());
	screen.own.outLetters = go.out;
	go.frames = go.out = go.out + kOutLettersToStands + entranceWait(pacing, screen.coming->species, 0);
	// The clock starts with SendIn, whose frame the line's lacks.
	screen.beats.push_back(ownPart(OwnSwitch::Part::ComesOut));
	screen.beats.push_back({Beat::Kind::SendIn, 0, 0, 0, 0, 0});
	screen.beats.push_back(go);
	screen.beats.push_back(ownPart(OwnSwitch::Part::None));
	tellComing(tellerOf(screen, text, pacing), 0, std::array<std::uint8_t, 1>{1}, screen.shown, screen.coming->hp);
}

Result<MoveSounds> readMoveSounds(const fs::Tree &tree) {
	auto scripts = tree.archive(formats::move_animation::kArchive);
	if (!scripts) {
		return std::unexpected(Error{"the move animations: " + scripts.error().message});
	}
	auto effects = tree.archive(formats::particles::kMoveArchive);
	if (!effects) {
		return std::unexpected(Error{"the moves' effects: " + effects.error().message});
	}
	// How long a move drawn whole holds its sounds back, by form; any other's as measured, or not at all (O267).
	using Waits = std::vector<formats::move_animation::PictureWait>;
	using formats::move_animation::Form;
	MoveSounds out;
	for (std::size_t move = 0; move < scripts->size(); ++move) {
		auto script = scripts->member(move);
		const auto measured = formats::move_animation::pictureWaitsOf(move);
		for (const Form form : {Form::First, Form::Second}) {
			std::optional<battle_parts::WholeScript> ours;
			Waits waits;
			for (const bool foe : {false, true}) {
				auto whole = script ? battle_parts::readWhole(*script, form, foe, *effects) : std::nullopt;
				if (!whole) {
					waits.assign(measured.begin(), measured.end());
				} else if (!ours || ours->script != whole->script) {  // most play the same for both sides
					waits = MovePictures::waitsOf(whole->script, whole->files);
				}
				auto sounds = script ? formats::move_animation::soundsOf(*script, foe, form, waits) : std::unexpected(script.error());
				const auto steps = script && !whole ? formats::move_animation::stepsOf(*script, form, foe) : std::unexpected(Error{});
				const std::uint32_t lead = whole ? MovePictures::leadOf(whole->script) : steps ? MovePictures::leadOf(*steps) : MovePictures::kLead;
				if (sounds) {
					for (formats::move_animation::Sound &s : *sounds) {
						s.early = static_cast<std::int32_t>(MovePictures::kLead) - static_cast<std::int32_t>(lead);
					}
				}
				out[(form == Form::Second ? kSecondForm : 0) + (foe ? 1 : 0)].push_back(
					sounds ? std::move(*sounds) : std::vector<formats::move_animation::Sound>{});
				ours = std::move(whole);
			}
		}
	}
	return out;
}

}  // namespace pt::apps
