// A battle in play: the screen beside the game, its steps, its scene and its textures.

#include "apps/battle_screen.h"

#include "apps/fame_screen.h"
#include "apps/menu_draw.h"

#include <algorithm>
#include <ranges>
#include <string>
#include <span>
#include <string_view>
#include <utility>

#include "sim/battle_medicine.h"
#include "sim/machine.h"
#include "sim/options.h"

#include "apps/battle_screen_letters.h"
#include "apps/battle_screen_parts.h"
#include "apps/battle_screen_stages.h"

namespace pt::apps {

using namespace battle_parts;

namespace {

// Its look, shiny by its own trainer's id: a wild foe's is the player's, and a trainer's Pokémon is never shiny.
// `battle` is the one shown, whose kind stays when the simulation's battle has ended.
assets::SpriteChoice spriteOf(const sim::battle::BattleState &battle, std::uint8_t index, std::optional<bool> female,
							  std::uint32_t playersId) {
	const Battler &battler = battle.battlers[index];
	const bool foe = index % 2 != 0;
	const std::uint32_t trainer = !foe ? battler.trainerId : battle.kind == sim::battle::Kind::Wild ? playersId : 0;
	return {.species = battler.species,
			.back = !foe,
			.female = female.value_or(false),
			.shiny = trainer != 0 && sim::battle::isShiny(battler.personality, trainer),
			.form = battler.form,
			.personality = battler.personality};
}

}  // namespace

Result<BattlePlay> BattlePlay::create(const rom::Image &image, const fs::Tree &tree) {
	auto data = sim::battle::readData(image);
	auto text = data ? readBattleText(tree) : std::unexpected(data.error());
	auto boxes = text ? assets::readHpBoxArt(image, tree) : std::unexpected(text.error());
	auto tables = boxes ? assets::readPlatformTables(image) : std::unexpected(boxes.error());
	auto balls = tables ? readBallColors(image) : std::unexpected(tables.error());
	auto pockets = balls ? readPocketArt(tree) : std::unexpected(balls.error());
	auto sounds = pockets ? readMoveSounds(tree) : std::unexpected(pockets.error());
	auto delays = sounds ? assets::readCryDelays(tree) : std::unexpected(sounds.error());
	if (!delays) {
		return std::unexpected(Error{"the battle screen: " + delays.error().message});
	}
	BattlePlay out(tree, std::move(*data), std::move(*text), std::move(*boxes), *tables, *balls, std::move(*pockets),
				   std::move(*sounds));
	out.pacing_.cryDelays = std::move(*delays);
	readSoundFrames(out.pacing_, tree);
	auto places = readMoveTables(image);
	if (!places) {
		return std::unexpected(Error{"the battle screen: " + places.error().message});
	}
	out.pacing_.moveTables = std::make_shared<const MoveTables>(*places);
	return out;
}

namespace {

bool turnsPage(const input::Actions &keys) { return input::has(keys, Action::Confirm) || input::has(keys, Action::Cancel); }

}  // namespace

std::optional<std::uint16_t> BattlePlay::stepPocketMenu(const Game &game, const input::Actions &pressed, BattleMenu &menu) {
	if (!pockets_) {
		pockets_ = openPocketScreen(pocketMemory_, game.wild().bag);
	}
	const std::optional<std::uint16_t> chosen = stepPocketScreen(*pockets_, game.wild().bag, pressed);
	sounds_.insert(sounds_.end(), pockets_->sounds.begin(), pockets_->sounds.end());
	if (chosen || pockets_->closed) {
		pocketMemory_ = pockets_->at;
		pockets_.reset();
		menu = chosen ? BattleMenu::None : BattleMenu::Commands;
	}
	return chosen;
}

std::optional<ItemUse> BattlePlay::itemUseOf(const Game &game, std::uint16_t item, const std::vector<Battler> &party) const {
	const auto &records = game.itemRecords();
	const bool medicine = item < records.size() && sim::battle_medicine::played(records[item]);
	if (!medicine || sim::battle_medicine::forFighter(records[item])) {
		return std::nullopt;
	}
	ItemUse use{.item = item, .asksMove = sim::battle_medicine::asksMove(records[item]), .looks = {}};
	for (const Battler &member : party) {
		use.looks.push_back(fighterLooks(member, data_, member.trainerId != game.wild().trainerId));
	}
	return use;
}

std::optional<sim::wild::Choice> BattlePlay::stepPockets(const Game &game, const input::Actions &pressed) {
	const std::optional<std::uint16_t> chosen = stepPocketMenu(game, pressed, screen_->menu);
	if (!chosen) {
		return std::nullopt;
	}
	const std::uint8_t fighting = game.wild().fighting;
	screen_->itemUse = itemUseOf(game, *chosen, screen_->party);
	if (!screen_->itemUse) {
		return sim::wild::Choice{.kind = sim::wild::Choice::Kind::Item, .member = fighting, .item = *chosen};
	}
	screen_->menu = BattleMenu::Members;
	screen_->member = fighting;
	return std::nullopt;
}

std::optional<std::array<sim::battle::Choice, 2>> BattlePlay::stepDoublePockets(const Game &game, const input::Actions &pressed) {
	DoubleScreen &screen = *doubleScreen_;
	const std::optional<std::uint16_t> chosen = stepPocketMenu(game, pressed, screen.menu);
	if (!chosen) {
		return std::nullopt;
	}
	const std::uint8_t member = screen.out[screen.asking / 2u & 1u];
	screen.itemUse = itemUseOf(game, *chosen, screen.party);
	if (!screen.itemUse) {
		return choose(screen, {.use = sim::battle::Choice::Use{.item = *chosen, .member = member}});
	}
	screen.menu = BattleMenu::Members;
	screen.member = member;
	return std::nullopt;
}

Result<void> BattlePlay::loadTrainers(const std::array<std::uint16_t, 2> &trainers) {
	for (std::size_t k = 0; k < trainers.size(); ++k) {
		trainerPictures_[k] = {};
		if (trainers[k] == 0 || trainers[k] >= data_.trainers.size()) {
			continue;
		}
		auto picture = trainerFront(*tree_, data_.trainers[trainers[k]].trainerClass);
		if (!picture) {
			return std::unexpected(Error{"the battle's art: " + picture.error().message});
		}
		trainerPictures_[k] = std::move(*picture);
	}
	return {};
}

namespace {

// The way into the battle that has just begun (battle-view.md, The way in).
std::uint8_t wayOf(const Game &game, const sim::battle::Data &data) {
	const sim::battle::BattleState *single = game.battle() ? &*game.battle() : nullptr;
	const sim::battle::BattleState &state = single != nullptr ? *single : *game.doubles();
	const std::uint16_t trainer = game.wild().trainer;
	if (state.kind == sim::battle::Kind::Wild) {
		const bool legend = wildBattleMusic(state.battlers[1].species) != wildBattleMusic(0);
		return legend ? kLegendWay : wayIntoBattle(game.battlePlace().ground, state.battlers[1].level > state.battlers[0].level, false);
	}
	if (single == nullptr && game.wild().secondTrainer == 0) {
		return kDoubleWay;
	}
	if (single == nullptr || trainer >= data.trainers.size()) {
		return kTwoTrainersWay;
	}
	const auto own = ownWay(static_cast<std::uint8_t>(data.trainers[trainer].trainerClass));
	return own ? *own : wayIntoBattle(game.battlePlace().ground, state.battlers[1].level > state.battlers[0].level, true);
}

}  // namespace

bool BattlePlay::stepWayIn(const Game &game) {
	if (!waysIn_ || entered_ || resuming_ || (!game.battle() && !game.doubles())) {
		return false;
	}
	if (way_) {
		++way_->elapsed;
	} else {
		way_ = WayIn{wayOf(game, data_), 0, trainerNames(game.wild().trainer, data_, text_)[1], game.scripts().gender == 1};
	}
	if (way_->elapsed < wayInFrames(way_->way)) {
		return true;
	}
	endWayIn();
	return false;
}

void BattlePlay::endWayIn() {
	entered_ = true;
	way_.reset();
	wayLeaving_ = std::exchange(wayDrawing_, std::nullopt);
}

Result<void> BattlePlay::takeField(render::Renderer &renderer, const render::Picture &field) {
	auto art = way_ ? readWayInArt(*tree_, way_->way, {way_->name, way_->girl}, text_.font) : std::unexpected(Error{"no way into a battle"});
	auto drawing = art ? WayInDrawing::create(renderer, *art, field) : std::unexpected(art.error());
	if (!drawing) {
		return std::unexpected(drawing.error());
	}
	wayDrawing_ = std::move(*drawing);
	return {};
}

std::uint16_t BattlePlay::ballOf(const sim::wild::State &wild, const Battler &battler) {
	const auto caught = std::ranges::find(wild.caught, battler.personality, &sim::wild::Catch::personality);
	return caught != wild.caught.end() ? caught->ball : sim::battle::kPokeBall;  // one that has no record too
}

Result<void> BattlePlay::loadBall(std::uint16_t ball) {
	if (ball == openingBall_) {
		return {};
	}
	auto pictures = readBallPictures(*tree_, ball);
	if (!pictures) {
		return std::unexpected(Error{"the player's ball: " + pictures.error().message});
	}
	opening_.ball[0] = std::move(*pictures);
	openingBall_ = ball;
	return {};
}

void BattlePlay::playSwitchTo(const Game &game, std::uint8_t member) {
	screen_->shown.arrivals = game.battle() ? game.battle()->arrivals : std::array<sim::battle::Arrival, 4>{};
	const Battler &in = screen_->party[member];
	screen_->comingBall = ballOf(game.wild(), in);
	playSwitch(*screen_, member, fighterLooks(in, data_, in.trainerId != game.wild().trainerId), text_, pacing_);
}

Result<void> BattlePlay::open(const Game &game, BattleScreen &opened) {
	const sim::wild::State &wild = game.wild();
	opened.balls = {ballOf(wild, opened.shown.battlers[0]), sim::battle::kPokeBall};  // a trainer's are in Poké Balls
	auto art = readOpeningArt(*tree_, ballColors_, game.scripts().gender == 1, opened.balls);
	if (!art) {
		return std::unexpected(Error{"the battle's opening: " + art.error().message});
	}
	opening_ = std::move(*art);
	openingBall_ = opened.balls[0];
	const std::size_t foes = wild.trainer < data_.trainers.size() ? data_.trainers[wild.trainer].count : opened.shown.reserves + 1u;
	playOpening(opened, wild.party, foes, text_, pacing_);
	return {};
}

Result<void> BattlePlay::open(const Game &game, DoubleScreen &opened, bool shows) {
	for (const std::size_t b : {0u, 2u}) {
		opened.balls[b] = ballOf(game.wild(), opened.shown.battlers[b]);
	}
	auto art = readOpeningArt(*tree_, ballColors_, game.scripts().gender == 1, {opened.balls[0], sim::battle::kPokeBall});
	auto second = readBallPictures(*tree_, opened.balls[2]);
	if (!art || !second) {
		return std::unexpected(Error{"the battle's opening: " + (art ? second.error().message : art.error().message)});
	}
	opening_ = std::move(*art);
	opening_.second = std::move(*second);
	openingBall_ = opened.balls[0];
	if (shows && opened.shown.multi && opened.shown.kind == sim::battle::Kind::Trainer) {
		cryFoes(opened, pacing_);
	} else if (shows) {
		playDoubleOpening(opened, game.wild().party, text_, pacing_);
	}
	return {};
}

Result<void> BattlePlay::stepDouble(Game &game, const input::Actions &pressed, const input::Pointer &pointer, const input::Actions &held) {
	if (!doubleScreen_) {
		const sim::battle::BattleState &state = *game.doubles();
		DoubleScreen opened = openDouble(state, data_);
		const Game::BattlePlace place = game.battlePlace();
		auto ground = assets::battleBackground(*tree_, place.background, place.time);
		if (!ground) {
			return std::unexpected(Error{"the battle's background: " + ground.error().message});
		}
		DoubleArt art{std::move(*ground), {}, {}, {}, 0, {}, {}};
		for (std::uint8_t side = 0; side < 2; ++side) {
			auto platform = assets::battlePlatform(*tree_, tables_, place.ground, side, place.time);
			if (!platform) {
				return std::unexpected(Error{"the battle's art: " + platform.error().message});
			}
			art.platforms[side] = std::move(*platform);
		}
		for (std::uint8_t b = 0; b < 4; ++b) {
			art.sprites[b] = assets::spriteOrClear(*tree_, spriteOf(state, b, opened.female[b], game.wild().trainerId));
		}
		art.dolls = assets::dollSprites(*tree_);
		opened.playerName = playerName_;
		const std::array<std::uint16_t, 2> foes{game.wild().trainer, game.wild().secondTrainer};
		for (std::size_t k = 0; k < foes.size(); ++k) {
			opened.trainerNames[k] = foes[k] != 0 ? trainerNames(foes[k], data_, text_) : opened.trainerNames[k];
			opened.foeParty[k] = foes[k] < data_.trainers.size() ? data_.trainers[foes[k]].count : std::uint8_t{0};
		}
		if (const std::uint16_t partner = game.wild().partner; partner != 0) {
			opened.partnerNames = trainerNames(partner, data_, text_);
		}
		if (auto loaded = loadTrainers(foes); !loaded) {
			return loaded;
		}
		const bool resumed = std::exchange(resuming_, false);
		if (resumed) {
			if (const auto at = std::exchange(cursors_, std::nullopt); at && battle_parts::ask(opened, 0)) {
				opened.command = at->command;
				opened.move = at->move;
			}
		}
		if (auto shown = open(game, opened, !resumed); !shown) {
			return shown;
		}
		doubleScreen_ = std::move(opened);
		doubleArt_ = std::move(art);
		for (std::size_t b = 0; b < 4; ++b) {
			doubleSprites_[b] = spriteOf(state, static_cast<std::uint8_t>(b), doubleScreen_->female[b], game.wild().trainerId);
		}
	}
	sounds_.clear();
	cries_.clear();
	doubleScreen_->party = game.wild().party;
	doubleScreen_->out = game.wild().doublesMembers;
	doubleScreen_->sounds.clear();
	doubleScreen_->cries.clear();
	doubleScreen_->panned.clear();
	doubleScreen_->stopped.clear();
	auto asked = stepLearning(game, doubleScreen_->beats, doubleScreen_->learn, pressed);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	bag_ = game.wild().bag;
	doubleScreen_->bars = game.doubles() ? sim::battle::moveBars(*game.doubles(), doubleScreen_->asking, data_) : sim::battle::MoveBars{};
	const auto choices = *asked ? std::nullopt
						 : doubleScreen_->menu == BattleMenu::Pockets
							 ? stepDoublePockets(game, pressed)
							 : stepDoubleScreen(*doubleScreen_, pressed, data_, pacing_, drain_, pointer);
	timeMenuLine(tellerOf(*doubleScreen_, text_, pacing_));
	printLine(*doubleScreen_, text_, pacing_, turnsPage(held), turnsPage(pressed));
	sounds_.insert(sounds_.end(), doubleScreen_->sounds.begin(), doubleScreen_->sounds.end());
	stepPictures(doubleScreen_->asksPictures, doubleScreen_->moving, true, *tree_, data_, doubleScreen_->shown.battlers, pacing_);
	if (doubleScreen_->menu != BattleMenu::None) {
		const auto &use = doubleScreen_->chosen[0].use;
		const bool used = doubleScreen_->asking == 2 && doubleScreen_->shown.battlers[0].hp > 0 && use;
		showGiven(*doubleScreen_, used ? game.itemGives(*use) : std::nullopt);
	}
	cries_ = doubleScreen_->cries;
	panned_ = doubleScreen_->panned;
	stopped_ = doubleScreen_->stopped;
	if (choices) {
		const std::uint16_t first = game.wild().trainer, second = game.wild().secondTrainer;
		auto turn = game.chooseDouble(*choices);
		if (!turn) {
			(void)ask(*doubleScreen_, 0);
			if (std::ranges::any_of(*choices, [](const sim::battle::Choice &c) { return c.use.has_value(); })) {
				doubleScreen_->noEffect = true;  // no turn is taken, as in a single battle
				return {};
			}
			return std::unexpected(Error{"the battle refused the choice: " + turn.error().message});
		}
		const bool won = !game.doubles() && game.wild().last == sim::wild::Outcome::Won;
		playDoubleTurn(*doubleScreen_, *turn, game.doubles(), data_, text_, pacing_, &moveSounds_, won);
		if (won && first != 0 && first != sim::wild::kFacilityTrainer) {
			std::array<std::vector<std::uint16_t>, 2> entries;
			const auto say = [&](std::size_t k, std::uint16_t trainer, TrainerSays kind) {
				if (const auto entry = game.trainerLine(trainer, std::to_underlying(kind))) {
					entries[k].push_back(*entry);
				}
			};
			if (second == 0) {
				say(0, first, TrainerSays::BeatenFirst);
				say(0, first, TrainerSays::BeatenSecond);
			} else {
				say(1, second, TrainerSays::Beaten);
			}
			if (entries[0].empty()) {
				say(0, first, TrainerSays::Beaten);
			}
			playBeaten(*doubleScreen_, turn->prize, entries, text_, pacing_);
		}
	}
	if (const auto member = doubleScreen_->sending) {
		if (auto sent = game.replaceDouble(*member); !sent || !game.doubles()) {
			doubleScreen_->sending.reset();
			doubleScreen_->menu = BattleMenu::Members;
			return std::unexpected(Error{"the battle refused the member: " + (sent ? std::string("the battle ended") : sent.error().message)});
		}
		playDoubleReplace(*doubleScreen_, *game.doubles(), text_, pacing_);
	}
	if (doubleScreen_->thrown && doubleScreen_->thrown->frames == 0) {
		auto pictures = readBallPictures(*tree_, doubleScreen_->thrown->ball);
		if (!pictures) {
			return std::unexpected(Error{"the thrown ball: " + pictures.error().message});
		}
		opening_.thrown = std::move(*pictures);
	}
	for (const OwnSwitch &own : doubleScreen_->own) {
		const std::uint16_t ball = ballOf(game.wild(), doubleScreen_->shown.battlers[own.battler & 3]);
		if (own.part != OwnSwitch::Part::None && own.frames <= 1) {
			doubleScreen_->balls[own.battler & 3] = ball;
			if (auto loaded = loadBall(ball); !loaded) {
				return loaded;
			}
		}
	}
	for (std::uint8_t b = 0; b < 4; ++b) {
		const assets::SpriteChoice look = spriteOf(doubleScreen_->shown, b, doubleScreen_->female[b], game.wild().trainerId);
		if (look != doubleSprites_[b]) {
			doubleArt_.sprites[b] = assets::spriteOrClear(*tree_, look);
			doubleSprites_[b] = look;
		}
	}
	if (doubleScreen_->done) {
		entered_ = false;
		doubleScreen_.reset();
	}
	return {};
}

Result<void> BattlePlay::step(Game &game, const input::Actions &pressed, std::uint64_t now, const input::Pointer &pointer,
							  const input::Actions &held) {
	drain_.now = now;
	if (!screen_ && !doubleScreen_) {
		// The scene and the text speed as the battle begins; the options cannot change during it.
		const sim::options::Options options = sim::options::fromWord(game.scripts().options);
		const bool off = options.at(sim::options::Row::Scene) == sim::options::kSceneOff;
		pacing_.move = off ? Pacing{}.moveNoScene : Pacing{}.move;
		pacing_.letter = sim::options::letterFrames(options.at(sim::options::Row::TextSpeed));
		sounds_.clear(), cries_.clear(), panned_.clear(), stopped_.clear();
		if (stepWayIn(game)) {
			return {};
		}
	}
	if (doubleScreen_ || (!screen_ && game.doubles())) {
		return stepDouble(game, pressed, pointer, held);
	}
	if (!screen_) {
		if (!game.battle()) {
			// A state loaded among the questions after the battle's end has no screen for them: the moves are given up.
			while (game.moveWaiting()) {
				if (auto kept = game.learnMove(std::nullopt); !kept) {
					return kept;
				}
			}
			return {};
		}
		const BattleState &state = *game.battle();
		BattleScreen opened = openBattle(state, data_, text_, pacing_);
		const Game::BattlePlace place = game.battlePlace();
		auto ground = assets::battleBackground(*tree_, place.background, place.time);
		if (!ground) {
			return std::unexpected(Error{"the battle's background: " + ground.error().message});
		}
		BattleArt art{std::move(*ground), {}, {}, {}, 0, {}};
		for (std::uint8_t side = 0; side < 2; ++side) {
			auto platform = assets::battlePlatform(*tree_, tables_, place.ground, side, place.time);
			if (!platform) {
				return std::unexpected(Error{"the battle's art: " + platform.error().message});
			}
			art.platforms[side] = std::move(*platform);
			art.sprites[side] = assets::spriteOrClear(*tree_, spriteOf(state, side, opened.female[side], game.wild().trainerId));
		}
		art.dolls = assets::dollSprites(*tree_);
		const std::uint16_t foe = game.wild().trainer;
		opened.trainerNames = trainerNames(foe, data_, text_);
		if (auto loaded = loadTrainers({foe, 0}); !loaded) {
			return loaded;
		}
		opened.facility = game.wild().keptParty.has_value();
		if (auto started = open(game, opened); !started) {
			return started;
		}
		opened.traded = state.battlers[0].trainerId != game.wild().trainerId;
		if (std::exchange(resuming_, false)) {
			opened.beats.clear();
			opened.opening.reset();
			opened.mustSwitch = sim::wild::waiting(game.wild());
			opened.trainerDue = false;
			if (game.wild().switchOffered) {
				askSwitch(opened, game.wild().trainer, data_, text_, pacing_);
			}
			if (const auto at = std::exchange(cursors_, std::nullopt)) {
				opened.menu = BattleMenu::Commands;
				opened.command = at->command;
				opened.move = at->move;
				opened.trainerLines.resume(at->said);
			}
		}
		screen_ = std::move(opened);
		art_ = std::move(art);
		for (std::uint8_t side = 0; side < 2; ++side) {
			sprites_[side] = spriteOf(state, side, screen_->female[side], game.wild().trainerId);
		}
	}
	screen_->party = game.wild().party;
	screen_->fighting = game.wild().fighting;
	screen_->trainerId = game.wild().trainerId;
	screen_->playerName = playerName_;
	bag_ = game.wild().bag;
	sounds_.clear();
	// The pocket screen's frame does not step the battle screen: what it last asked for is not asked again.
	screen_->sounds.clear();
	screen_->cries.clear();
	screen_->panned.clear();
	screen_->stopped.clear();
	auto asked = stepLearning(game, screen_->beats, screen_->learn, pressed);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	screen_->bars = game.battle() ? sim::battle::moveBars(*game.battle(), 0, data_) : sim::battle::MoveBars{};
	std::optional<sim::wild::Choice> choice = *asked ? std::nullopt
											  : screen_->menu == BattleMenu::Pockets
												  ? stepPockets(game, pressed)
												  : stepBattleScreen(*screen_, pressed, pacing_, drain_, pointer);
	timeMenuLine(tellerOf(*screen_, text_, pacing_));
	printLine(*screen_, text_, pacing_, turnsPage(held), turnsPage(pressed));
	sounds_.insert(sounds_.end(), screen_->sounds.begin(), screen_->sounds.end());
	stepPictures(screen_->asksPictures, screen_->moving, false, *tree_, data_, screen_->shown.battlers, pacing_);
	cries_ = screen_->cries;
	panned_ = screen_->panned;
	stopped_ = screen_->stopped;
	if (choice) {
		const bool switching = choice->kind == sim::wild::Choice::Kind::Switch;
		const bool waited = sim::wild::waiting(game.wild());
		const std::uint8_t foeMember = game.wild().enemyMember;
		const std::uint16_t trainer = game.wild().trainer;
		auto turn = game.choose(*choice);
		if (!turn && choice->kind == sim::wild::Choice::Kind::Item) {
			// An item that would do nothing, or one the battle does not play: a notice, and no turn is taken.
			const auto &records = game.itemRecords();
			screen_->menu = BattleMenu::Commands;
			screen_->noEffect = choice->item < records.size() && sim::battle_medicine::played(records[choice->item]);
			screen_->notice = !screen_->noEffect;
			return {};
		}
		if (!turn) {
			screen_->menu = waited ? BattleMenu::Members : BattleMenu::Commands;
			return std::unexpected(Error{"the battle refused the choice: " + turn.error().message});
		}
		if (switching) {
			playSwitchTo(game, choice->member);
		}
		if (screen_->facility && choice->kind == sim::wild::Choice::Kind::Run) {
			screen_->beats.push_back({Beat::Kind::Line, kBattleBank, kForfeited, kPlayerSide, 0, pacing_.hold * 2});
			timeMenuLine(tellerOf(*screen_, text_, pacing_));
		}
		playTurn(*screen_, *turn, game.battle(), game.battle() ? std::nullopt : game.wild().last, data_, text_, pacing_,
				 &moveSounds_);
		if (game.battle()) {
			screen_->trainerLines.played(*turn, game.wild().enemyMember != foeMember);
			screen_->trainerDue = true;
		} else if (game.wild().last == sim::wild::Outcome::Won && screen_->shown.kind == sim::battle::Kind::Trainer &&
				   trainer != sim::wild::kFacilityTrainer) {
			playBeaten(*screen_, turn->prize, game.trainerLine(trainer, std::to_underlying(TrainerSays::Beaten)), text_, pacing_);
		}
		// Baton Pass or Roar brought the player's member in: its moves are the menu's (its coming in is not drawn, O164).
		if (turn->playerForcedIn && game.battle()) {
			const Battler &in = game.battle()->battlers[0];
			screen_->enteringLooks = fighterLooks(in, data_, in.trainerId != game.wild().trainerId);
		}
		showMoves(game);
		screen_->mustSwitch = sim::wild::waiting(game.wild());
		if (game.wild().switchOffered) {
			askSwitch(*screen_, game.wild().trainer, data_, text_, pacing_);
		} else {
			playNextFoe(*screen_, text_, pacing_);
		}
	}
	if (const auto answer = std::exchange(screen_->answered, std::nullopt)) {
		if (auto taken = game.answer(*answer); !taken) {
			screen_->menu = BattleMenu::Question;
			return std::unexpected(Error{"the battle refused the answer: " + taken.error().message});
		}
		screen_->asking.reset();
		if (*answer) {
			playSwitchTo(game, **answer);
		} else {
			screen_->beats.push_back({.kind = Beat::Kind::Wait, .frames = kKeepToRow});
		}
		playNextFoe(*screen_, text_, pacing_);
	}
	if (screen_->thrown && screen_->thrown->frames == 0) {
		auto pictures = readBallPictures(*tree_, screen_->thrown->ball);
		if (!pictures) {
			return std::unexpected(Error{"the thrown ball: " + pictures.error().message});
		}
		opening_.thrown = std::move(*pictures);
	}
	if (auto loaded = loadBall(screen_->balls[0]); !loaded) {
		return loaded;
	}
	sayDue(game);
	for (std::uint8_t side = 0; side < 2; ++side) {
		const Battler &shown = screen_->shown.battlers[side];
		screen_->female[side] = isFemale(shown, data_);
		const assets::SpriteChoice look = spriteOf(screen_->shown, side, screen_->female[side], game.wild().trainerId);
		if (look != sprites_[side]) {
			art_.sprites[side] = assets::spriteOrClear(*tree_, look);
			sprites_[side] = look;
		}
	}
	if (screen_->done) {
		entered_ = false;
		screen_.reset();
	}
	return {};
}

Result<bool> BattlePlay::stepLearning(Game &game, std::deque<Beat> &beats, std::optional<MoveQuestion> &learn,
									  const input::Actions &pressed) {
	const auto asks = [&] { return !beats.empty() && beats.front().kind == Beat::Kind::Learn; };
	const sim::wild::State &wild = game.wild();
	if (!learn && game.moveWaiting() && std::ranges::none_of(beats, [](const Beat &b) { return b.kind == Beat::Kind::Learn; })) {
		const auto &[member, place] = wild.learning.front();  // a state loaded among the questions
		beats.push_back({.kind = Beat::Kind::Learn, .side = member, .number = place.level});
	}
	while (!learn && asks()) {
		const std::optional<std::uint16_t> move = game.moveWaiting();
		if (!move || wild.learning.front().member != beats.front().side ||
			wild.learning.front().place.level != beats.front().number) {
			beats.pop_front();
			continue;
		}
		const auto nameOf = [&](std::uint16_t id) {
			return id < text_.moves.size() ? characters(text_.moves[id]) : std::vector<std::uint16_t>{};
		};
		const Battler &member = wild.party[wild.learning.front().member];
		learn.emplace();
		learn->name = battlerName(member, text_);
		learn->move = nameOf(*move);
		learn->hidden[kLearnMoves] = sim::machine::hidden(game.machineMoves(), *move);
		for (std::size_t k = 0; k < kLearnMoves; ++k) {
			learn->known[k] = nameOf(member.moves[k]);
			learn->hidden[k] = sim::machine::hidden(game.machineMoves(), member.moves[k]);
		}
		return true;
	}
	if (!learn) {
		return false;
	}
	const std::uint16_t entry = std::to_underlying(learn->line);
	const formats::Message *message = messageOf(text_, kBattleBank, entry);
	const std::uint16_t pages = message != nullptr ? pagesOf(*message) : std::uint16_t{0};
	const Beat time = line(text_, pacing_, kBattleBank, entry, 0, pacing_.hold, learn->name.size(), learn->move.size());
	stepLearn(*learn, pressed, pages, {time.out, time.frames});
	if (learn->answered) {
		if (auto taken = game.learnMove(*learn->answered); !taken) {
			learn.reset();
			beats.pop_front();
			return std::unexpected(Error{"the battle refused the new move: " + taken.error().message});
		}
		showMoves(game);
	}
	if (learn->done) {
		learn.reset();  // the beat stays: the level may bring another
	}
	return true;
}

void BattlePlay::showMoves(const Game &game) {
	if (screen_ && game.battle() && !screen_->coming) {
		const Battler &fighter = game.battle()->battlers[0];
		screen_->shown.battlers[0].moves = fighter.moves;
		screen_->shown.battlers[0].pp = fighter.pp;
		const FighterLooks looks = fighterLooks(fighter, data_, screen_->traded);
		screen_->moveTypes = looks.moveTypes;
		screen_->maxPp = looks.maxPp;
		screen_->sendsBack = looks.sendsBack;
	}
	if (doubleScreen_ && game.doubles()) {
		for (std::size_t k = 0; k < doubleScreen_->looks.size(); ++k) {
			const Battler &out = game.doubles()->battlers[2 * k];
			doubleScreen_->shown.battlers[2 * k].moves = out.moves;
			doubleScreen_->shown.battlers[2 * k].pp = out.pp;
			doubleScreen_->looks[k] = fighterLooks(out, data_, false);
		}
	}
}

void BattlePlay::sayDue(const Game &game) {
	const std::uint16_t trainer = game.wild().trainer;
	if (!screen_->trainerDue || !game.battle() || sim::wild::waiting(game.wild()) || game.wild().switchOffered) {
		return;
	}
	screen_->trainerDue = false;
	if (trainer == 0 || trainer == sim::wild::kFacilityTrainer) {
		return;
	}
	const auto entry = screen_->trainerLines.due(*game.battle(), [&](TrainerSays kind) {
		return game.trainerLine(trainer, std::to_underlying(kind));
	});
	if (entry) {
		sayTrainer(*screen_, *entry, false, text_, pacing_);
	}
}

Result<render::Scene> BattlePlay::scene(render::Renderer &renderer, std::uint64_t now) {
	if (way_ && wayDrawing_) {
		return wayDrawing_->scene(way_->way, way_->elapsed);
	}
	if (screen_ || doubleScreen_) {
		drain_.now = now;
		render::Picture picture;
		if (doubleScreen_) {
			showDrain(*doubleScreen_, drain_);
		} else {
			showDrain(*screen_, drain_);
		}
		if (pockets_) {
			const std::optional<std::uint16_t> item = shownItem(bag_, *pockets_);
			auto icon = itemIcons_.find(item);
			if (icon == itemIcons_.end()) {
				auto read = readItemIcon(*tree_, pocketArt_, item);
				icon = itemIcons_.emplace(item, read ? std::optional<ItemIcon>(std::move(*read)) : std::nullopt).first;
			}
			picture = pocketPicture(pocketArt_, bag_, *pockets_, icon->second ? &*icon->second : nullptr);
		} else if (doubleScreen_) {
			picture = doubleScreenPicture(*doubleScreen_, doubleArt_, boxes_, text_, trainerPictures_, &opening_);
		} else {
			picture = battleScreenPicture(*screen_, art_, boxes_, text_, trainerPictures_[0], &opening_);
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
	wayGone_ = std::exchange(wayLeaving_, std::nullopt);
}

void BattlePlay::forget() {
	wayDrawing_.reset(), wayLeaving_.reset(), wayGone_.reset();
	texture_.reset();
	leaving_.clear();
	gone_.clear();
}

namespace {

// Whether the bar drawn at `drawn` (1/256) is red: under a fifth of its pixels, of 48.
bool redBar(std::uint32_t drawn, std::uint32_t maxHp) {
	constexpr std::uint32_t kPixels = 48;
	const std::uint32_t filled = barFill(drawn / 256, maxHp, kPixels);
	return filled != 0 && filled * 5 < kPixels;
}

}  // namespace

bool lowHp(const BattleScreen &screen) {
	return !screen.won && redBar(screen.drainHp[0], screen.shown.battlers[0].maxHp);
}

bool lowHp(const DoubleScreen &screen) {
	return !screen.won && (redBar(screen.drainHp[0], screen.shown.battlers[0].maxHp) ||
							  redBar(screen.drainHp[2], screen.shown.battlers[2].maxHp));
}

bool BattlePlay::atChoice() const {
	if (doubleScreen_) {
		const std::uint8_t first = doubleScreen_->shown.battlers[0].hp > 0 ? 0 : 2;
		return doubleScreen_->menu == BattleMenu::Commands && doubleScreen_->asking == first;
	}
	return screen_ && screen_->menu == BattleMenu::Commands;
}

BattleCursors BattlePlay::cursors() const {
	if (doubleScreen_) {
		return {doubleScreen_->command, doubleScreen_->move, {}};
	}
	return screen_ ? BattleCursors{screen_->command, screen_->move, screen_->trainerLines.said()} : BattleCursors{};
}

bool BattlePlay::won() const { return doubleScreen_ ? doubleScreen_->won : screen_ && screen_->won; }

bool BattlePlay::lowHp() const {
	return doubleScreen_ ? apps::lowHp(*doubleScreen_) : screen_ && apps::lowHp(*screen_);
}

}  // namespace pt::apps
