#include "apps/pt_play_steps.h"

#include <cstdio>
#include <utility>

#include "apps/naming_screen.h"
#include "apps/time_machine_memory.h"
#include "input/field_input.h"

namespace pt::play {

using input::Action;
using rom::Result;

namespace {

constexpr std::uint64_t kStepNs = 1'000'000'000 / apps::kPlayStepsPerSecond;
constexpr std::uint64_t kLastGoodSteps = 60;

}  // namespace

Result<PlaySteps> PlaySteps::create(const rom::Image &image, const fs::Tree &tree, cache::Store *cache,
									std::vector<std::uint16_t> playerName, Outside outside) {
	auto made = apps::BattlePlay::create(image, tree);
	if (!made) {
		return std::unexpected(made.error());
	}
	auto battle = std::make_unique<apps::BattlePlay>(std::move(*made));
	battle->setPlayerName(playerName);
	battle->playWaysIn();
	auto menus = apps::FieldMenus::create(tree, std::move(playerName), &battle->data());
	if (!menus) {
		return std::unexpected(menus.error());
	}
	auto shop = apps::ShopPlay::create(tree);
	if (!shop) {
		return std::unexpected(shop.error());
	}
	auto records = apps::RecordsPlay::create(tree);
	if (!records) {
		return std::unexpected(records.error());
	}
	auto frontierRecord = apps::FrontierRecordPlay::create(tree);
	if (!frontierRecord) {
		return std::unexpected(frontierRecord.error());
	}
	auto tower = apps::TowerRecordPlay::create(tree);
	if (!tower) {
		return std::unexpected(tower.error());
	}
	auto evolution = apps::EvolutionPlay::create(tree);
	if (!evolution) {
		return std::unexpected(evolution.error());
	}
	auto trade = apps::TradePlay::create(tree, cache);
	if (!trade) {
		return std::unexpected(trade.error());
	}
	auto poketch = apps::PoketchView::create(tree);
	if (!poketch) {
		return std::unexpected(poketch.error());
	}
	return PlaySteps(std::move(battle), std::move(*menus), std::move(*shop), std::move(*records), std::move(*frontierRecord),
					 std::move(*tower), std::move(*evolution), std::move(*trade), std::move(*poketch), std::move(outside));
}

void PlaySteps::goBack(apps::Game &game, const std::string &error) {
	outside_.tell(error, WentOn::Back);
	battle->close();
	if (lastGood_.empty()) {
		return;
	}
	if (auto loaded = game.load(lastGood_); !loaded) {
		std::fprintf(stderr, "pt_play: the last good state: %s\n", loaded.error().message.c_str());
		return;
	}
	outside_.replaced();
}

void PlaySteps::leaveBattle(apps::Game &game, const std::string &error) {
	if (auto left = game.leaveBattle(); !left) {
		goBack(game, error + "; " + left.error().message);
		return;
	}
	battle->close();
	outside_.tell(error, WentOn::LeftBattle);
	outside_.replaced();
}

void PlaySteps::resume(const apps::Game &game) {
	battle->close();
	if (game.battle() || game.doubles()) {
		battle->resume();
	}
}

void PlaySteps::replaced(const apps::Game &game) {
	resume(game);
	outside_.replaced();
}

std::vector<std::uint8_t> PlaySteps::memory(const apps::Game &game) const {
	const auto [entry, bag] = menus.memory();
	apps::PlayMemory out{entry, bag, shop.pocketMemory(), battle->pocketMemory(), std::nullopt, poketch.memory()};
	if (battle->active(game) && battle->atChoice()) {
		out.battle = battle->cursors();
	}
	return out.save();
}

Result<void> PlaySteps::remember(const apps::Game &game, std::span<const std::uint8_t> memory) {
	auto read = apps::PlayMemory::load(memory);
	if (!read) {
		return std::unexpected(read.error());
	}
	menus.remember(read->entry, read->bag);
	shop.setPocketMemory(read->shop);
	battle->setPocketMemory(read->battleBag);
	poketch.remember(read->panel, game.scripts().watch.shown);
	if (read->battle && (game.battle() || game.doubles())) {
		battle->resume(*read->battle);
	}
	return {};
}

void PlaySteps::refusedChoice(apps::Game &game, const std::string &error) {
	if (outside_.stopOnError || !game.battleStuck()) {
		outside_.tell(error, WentOn::Here);
	} else {
		leaveBattle(game, error);
	}
}

void PlaySteps::keepGood(const apps::Game &game) {
	const std::uint64_t at = steps_ - 1;  // the step just run
	if (at >= lastGoodStep_ + kLastGoodSteps && !battle->active(game) && game.scripts().contexts.empty() &&
		game.state().motion == sim::Motion::Stand && !sim::passing(game.state())) {
		lastGood_ = game.save();
		lastGoodStep_ = at;
	}
}

bool PlaySteps::whole(const apps::Game &game, const Stepped &did) const {
	return battle->active(game) ? battle->atChoice() : did.field && !did.trade && !evolution.screen() && poketch.resting() && scriptPointer_.idle();
}

// The battle has the frame: the field waits (pc.md R2, R3).
void PlaySteps::stepBattle(apps::Game &game, const input::Actions &pressed, const input::Pointer &pointer) {
	auto stepped = battle->step(game, pressed, battleClock_, pointer);
	if (stepped) {
		return;
	}
	// A screen that cannot open would fail at every frame.
	if (battle->drawable()) {
		refusedChoice(game, stepped.error().message);
	} else if (outside_.stopOnError) {
		outside_.tell(stepped.error().message, WentOn::Here);
	} else {
		leaveBattle(game, stepped.error().message);
	}
}

Result<void> PlaySteps::stepField(apps::Game &game, const apps::StepInput &in, const input::Pointer &pointer,
								  bool panelFocused) {
	// Y uses the registered item before the field's step.
	if (!outside_.touring && !panelFocused && input::has(in.pressed, Action::Item)) {
		if (auto used = game.pressItem(); !used) {
			std::fprintf(stderr, "pt_play: Y: %s\n", used.error().message.c_str());
		}
	}
	bool confirm = in.confirm && !panelFocused;
	sim::FieldInput told = outside_.touring ? tour_.next(game.state())
						   : panelFocused	? sim::FieldInput{}
											: input::fieldInput(in.held);
	if (!outside_.touring && !panelFocused) {
		// The mouse on the script's prompts, as the keys they take (controls.md, Text and choices).
		scriptPointer_.point(game.scripts(), menus.scriptMenuPlace(), pointer);
		scriptPointer_.step(game.scripts(), told, confirm);
	}
	auto done = game.step(told, confirm, !panelFocused && input::has(in.held, Action::Confirm));
	if (done || outside_.stopOnError) {
		return done;
	}
	if (game.stepPast(told)) {
		outside_.tell(done.error().message, WentOn::Here);
	} else {
		goBack(game, done.error().message);
	}
	return {};
}

// The save script's 301: the file is written at once, where the game holds its loop for the write.
void PlaySteps::writeSave(apps::Game &game) {
	auto bytes = game.saveBytes();
	auto written = bytes ? outside_.write(*bytes) : std::unexpected(bytes.error());
	if (!written) {
		std::fprintf(stderr, "pt_play: the game was not saved: %s\n", written.error().message.c_str());
	}
	game.saveFinished(written ? std::optional(std::move(*bytes)) : std::nullopt);
}

Result<Stepped> PlaySteps::step(apps::Game &game, const apps::StepInput &in, const apps::StarterText &starterText) {
	for (const char c : in.typed) {
		if (const auto code = apps::typedCode(static_cast<unsigned char>(c))) {
			menus.type(*code);
		}
	}
	battle->setDrain(in.drainMs == 0 ? apps::HpDrain::Game : apps::HpDrain::Fast, std::uint64_t{in.drainMs} * 1'000'000);
	battleClock_ += kStepNs / in.speed;
	game.countFrame();
	// The Pokétch's panel steps with the field, and has the presses while it has focus: the field then stands
	// (docs/design/poketch.md, The panel). Not while a screen over the field had the last step.
	const bool panelFocused = !in.stoodStill && !starter && !battle->active(game) &&
							  poketch.step(game, in.pressed, in.pointer);
	const input::Actions pressed = panelFocused ? input::Actions{} : in.pressed;
	Stepped did;
	// Opened by 180; a state loaded without it closes it.
	if (starter.has_value() != game.scripts().starterScreen) {
		starter = game.scripts().starterScreen ? std::optional<apps::StarterScreen>(apps::StarterScreen{}) : std::nullopt;
	}
	if (starter) {
		// The starter screen has the frame: the field and its scripts wait (starter-screen.md, In play).
		apps::stepStarter(*starter, pressed, starterText);
		if (starter->stage == apps::StarterStage::Done) {
			if (auto chosen = game.chooseStarter(starter->cursor); !chosen) {
				std::fprintf(stderr, "pt_play: %s\n", chosen.error().message.c_str());
			}
			starter.reset();
		}
	} else if (battle->active(game)) {
		did.battle = true;
		stepBattle(game, pressed, in.pointer);
	} else if (auto evolved = evolution.step(game, pressed, in.held); !evolved || *evolved) {
		// A member evolves after the battle: the field waits (evolution.md, In play).
		if (!evolved) {
			outside_.tell(evolved.error().message, WentOn::Here);
		}
		did.evolution = true;
	} else if (auto shopped = shop.step(game, pressed); !shopped || *shopped) {
		// The mart has the frame: the field waits.
		if (!shopped) {
			std::fprintf(stderr, "pt_play: %s\n", shopped.error().message.c_str());
		}
		did.shop = true;
	} else if (frontierRecord.step(game, pressed)) {
		// The Battle Frontier's record has the frame: the field and 712's script wait.
		did.frontier = true;
	} else if (tower.step(game, pressed)) {
		// The Battle Tower's record has the frame: the field and 473's script wait.
		did.tower = true;
	} else if (records.step(game, pressed)) {
		// The records screen has the frame: the field and 437's script wait.
		did.records = true;
	} else if (apps::stepMenusInPlay(menus, game, pressed, in.held, menuErrors_, in.pointer)) {
		// The field menu has the frame: the field waits.
		did.menu = true;
		for (const std::string &e : std::exchange(menuErrors_, {})) {
			std::fprintf(stderr, "pt_play: %s\n", e.c_str());
		}
	} else {
		const input::Pointer pointer = poketch.under(in.pointer, game) ? input::Pointer{} : in.pointer;
		if (auto stepped = stepField(game, in, pointer, panelFocused); !stepped) {
			return std::unexpected(stepped.error());
		}
		did.field = true;
		if (game.scripts().saveAsked) {
			writeSave(game);
		}
	}
	fieldHadStep_ = did.field;
	// 553's demo follows the request the step left (trade.md, In play).
	auto traded = trade.step(game);
	if (!traded) {
		std::fprintf(stderr, "pt_play: %s\n", traded.error().message.c_str());
	}
	did.trade = traded && *traded;
	++steps_;
	return did;
}

}  // namespace pt::play
