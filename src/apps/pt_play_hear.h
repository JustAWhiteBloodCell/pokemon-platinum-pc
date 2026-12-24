#pragma once

// What a step of play in the window is heard as (docs/design/play-audio.md).

#include <optional>

#include "apps/battle_screen.h"
#include "apps/evolution_play.h"
#include "apps/field_menu.h"
#include "apps/game_audio.h"
#include "apps/play.h"
#include "apps/records_screen.h"
#include "apps/records_screen_frontier.h"
#include "apps/records_screen_tower.h"
#include "apps/shop_screen.h"
#include "apps/starter_screen.h"
#include "apps/trade_screen_play.h"

namespace pt::play {

// The screens beside the game, whose sounds a step may carry.
struct HeardScreens {
	const apps::BattlePlay &battle;
	const apps::FieldMenus &menus;
	const apps::ShopPlay &shop;
	const apps::RecordsPlay &records;
	const apps::TowerRecordPlay &tower;
	const apps::FrontierRecordPlay &frontierRecord;
	const apps::EvolutionPlay &evolution;
	const apps::TradePlay &trade;
	const std::optional<apps::StarterScreen> &starter;
};
// Which of them had the step; `trade` is shown over the field's.
struct Stepped {
	bool field = false, menu = false, battle = false, shop = false, records = false, tower = false, frontier = false,
		 evolution = false, trade = false;
};
[[nodiscard]] apps::AudioCue cueOf(apps::AudioCues &cues, const apps::Game &game, const HeardScreens &s, const Stepped &did);

}  // namespace pt::play
