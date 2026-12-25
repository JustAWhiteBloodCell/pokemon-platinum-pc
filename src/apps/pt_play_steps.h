#pragma once

// One step of play: the field, or the screen beside it that has the frame. It has no window, clock or drawing, so that a
// replay runs the very step the window runs (docs/design/time-machine.md).

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "apps/battle_screen.h"
#include "apps/evolution_play.h"
#include "apps/field_menu.h"
#include "apps/play.h"
#include "apps/pointing_script.h"
#include "apps/poketch_view.h"
#include "apps/pt_play_hear.h"
#include "apps/pt_play_notice.h"
#include "apps/records_screen.h"
#include "apps/records_screen_frontier.h"
#include "apps/records_screen_tower.h"
#include "apps/shop_screen.h"
#include "apps/starter_screen.h"
#include "apps/time_machine.h"
#include "apps/trade_screen_play.h"
#include "cache/store.h"

namespace pt::play {

class PlaySteps {
public:
	// What a step asks of whoever runs it.
	struct Outside {
		std::function<void(const std::string &error, WentOn how)> tell;
		// The save script's file, written at once.
		std::function<rom::Result<void>(std::span<const std::uint8_t> bytes)> write;
		// The game's state was put back, or its battle left, after an error.
		std::function<void()> replaced;
		bool stopOnError = false;
		bool touring = false;  // the field's input is the tour's
	};
	// `image`, `tree` and `cache` must outlive it. `playerName`: character codes without their end.
	[[nodiscard]] static rom::Result<PlaySteps> create(const rom::Image &image, const fs::Tree &tree, cache::Store *cache,
													   std::vector<std::uint16_t> playerName, Outside outside);

	// Which screen had the step; an error only with stopOnError, when the field's rules failed.
	// The letters typed go to the naming screen first.
	[[nodiscard]] rom::Result<Stepped> step(apps::Game &game, const apps::StepInput &in, const apps::StarterText &starterText);
	// After the step `did`: whether the game's state and memory() bring play back from here.
	[[nodiscard]] bool whole(const apps::Game &game, const Stepped &did) const;

	// The field stepped and was drawn: its state is kept, once a second at most, when the player stands free.
	void keepGood(const apps::Game &game);
	// Back to the last state kept, for an error play cannot step past.
	void goBack(apps::Game &game, const std::string &error);
	void leaveBattle(apps::Game &game, const std::string &error);
	// The game was given another state: its battle, if it is in one, opens at the player's choice.
	void resume(const apps::Game &game);
	// The same for a state that replaced play's own, which the time machine records.
	void replaced(const apps::Game &game);
	// What the screens keep outside the game's state, for a moment (apps::PlayMemory); and it back, after resume.
	[[nodiscard]] std::vector<std::uint8_t> memory(const apps::Game &game) const;
	[[nodiscard]] rom::Result<void> remember(const apps::Game &game, std::span<const std::uint8_t> memory);

	// The field had the last step: no screen covers it, so the Pokétch may step.
	[[nodiscard]] bool fieldHadStep() const { return fieldHadStep_; }
	// The battle's clock in nanoseconds, for its fast HP drain: it goes with the steps, so that the same steps end a
	// drain alike.
	[[nodiscard]] std::uint64_t battleClock() const { return battleClock_; }
	[[nodiscard]] HeardScreens heard() const {
		return {*battle, menus, shop, records, tower, frontierRecord, evolution, trade, starter};
	}

	std::unique_ptr<apps::BattlePlay> battle;  // in a place of its own: the menus read its data
	apps::FieldMenus menus;
	apps::ShopPlay shop;
	apps::RecordsPlay records;
	apps::FrontierRecordPlay frontierRecord;
	apps::TowerRecordPlay tower;
	apps::EvolutionPlay evolution;
	apps::TradePlay trade;
	apps::PoketchView poketch;
	std::optional<apps::StarterScreen> starter;  // from 180 until the pick

private:
	PlaySteps(std::unique_ptr<apps::BattlePlay> b, apps::FieldMenus m, apps::ShopPlay s, apps::RecordsPlay r,
			  apps::FrontierRecordPlay f, apps::TowerRecordPlay t, apps::EvolutionPlay e, apps::TradePlay d,
			  apps::PoketchView p, Outside outside)
		: battle(std::move(b)), menus(std::move(m)), shop(std::move(s)), records(std::move(r)), frontierRecord(std::move(f)),
		  tower(std::move(t)), evolution(std::move(e)), trade(std::move(d)), poketch(std::move(p)),
		  outside_(std::move(outside)) {}
	// A choice the battle refuses leaves the menu up, and the battle as it was. The battle is left only when it takes
	// no other choice either.
	void refusedChoice(apps::Game &game, const std::string &error);
	void stepBattle(apps::Game &game, const input::Actions &pressed, const input::Pointer &pointer);
	[[nodiscard]] rom::Result<void> stepField(apps::Game &game, const apps::StepInput &in, const input::Pointer &pointer,
											  bool panelFocused);
	void writeSave(apps::Game &game);

	Outside outside_;
	apps::Tour tour_;
	apps::ScriptPointer scriptPointer_;
	std::vector<std::string> menuErrors_;
	bool fieldHadStep_ = true;
	std::uint64_t battleClock_ = 0, steps_ = 0;
	std::vector<std::uint8_t> lastGood_;
	std::uint64_t lastGoodStep_ = 0;
};

}  // namespace pt::play
