// pt_menu's --stage scene: 257's contest screen (docs/design/contest.md, The screens) for a level-10 Turtwig (Tackle,
// Growl) in a Normal cool contest of mode 2 against the entrants' rows 0, 2 and 5, as it is FRAME frames after it
// opens, the keys pressed on their frames.

#include <cstdio>
#include <map>
#include <string>

#include "apps/contest_view.h"
#include "apps/field_menu.h"
#include "apps/menu_draw.h"
#include "apps/pt_menu_scenes.h"

namespace pt::menu_tool {

namespace {

int failed(const std::string &message) {
	std::fprintf(stderr, "pt_menu: %s\n", message.c_str());
	return 1;
}

}  // namespace

int stageScene(const rom::Image &image, const fs::Tree &tree, const formats::Font &font, std::uint32_t frame,
			   const std::string &keys, const std::string &picture) {
	constexpr std::uint16_t kTurtwig = 387, kTackle = 33, kGrowl = 45, kFieldWord = 0x1234;
	constexpr std::uint8_t kMode = 2;
	constexpr std::uint16_t kContestHall = 117;
	apps::PlayOptions options;
	options.zone = kContestHall;
	options.contestScreen = true;
	sim::battle::Battler lead{.species = kTurtwig, .level = 10, .hp = 30, .maxHp = 30};
	lead.moves = {kTackle, kGrowl, 0, 0};
	options.party = {lead};
	options.scripts.fieldSeed = kFieldWord;
	options.scripts.screen = script::Screen::ContestStage;
	script::ScriptState::Contest contest;
	contest.mode = kMode;
	contest.entrants = {0, 2, 5};
	options.scripts.contest = contest;
	auto game = apps::Game::create(image, options);
	auto stage = game ? (*game)->contestStage() : std::unexpected(game.error());
	auto menu = apps::readMenuArt(tree);
	auto banks = tree.archive(apps::kBankArchive);
	auto namesFile = banks ? banks->member(apps::kMoveNameBank) : std::unexpected(banks.error());
	auto names = namesFile ? formats::readBank(*namesFile, font.glyphs.size()) : std::unexpected(namesFile.error());
	if (!stage || !menu || !names) {
		return failed((!stage ? stage.error() : !menu ? menu.error() : names.error()).message);
	}
	const std::map<std::string, input::Action> named{{"up", input::Action::Up},       {"down", input::Action::Down},
													 {"left", input::Action::Left},   {"right", input::Action::Right},
													 {"a", input::Action::Confirm}, {"b", input::Action::Cancel}};
	std::map<std::uint32_t, input::Action> pressedAt;
	for (std::size_t at = 0; at < keys.size();) {
		const std::size_t comma = std::min(keys.find(',', at), keys.size());
		const std::string item = keys.substr(at, comma - at);
		const std::size_t colon = item.find(':');
		const auto key = colon == std::string::npos ? named.end() : named.find(item.substr(colon + 1));
		if (key == named.end()) {
			return failed("--stage keys are FRAME:KEY, KEY up, down, left, right, a or b: " + item);
		}
		pressedAt[static_cast<std::uint32_t>(std::stoul(item.substr(0, colon)))] = key->second;
		at = comma + 1;
	}
	apps::ContestScreen screen(std::move(*stage));
	for (std::uint32_t f = 1; f <= frame; ++f) {
		input::Actions pressed{};
		if (const auto k = pressedAt.find(f); k != pressedAt.end()) {
			pressed.set(static_cast<std::size_t>(k->second));
		}
		if (auto stepped = screen.step(pressed); !stepped) {
			return failed(stepped.error().message);
		}
	}
	apps::ContestLook look{.font = &font, .menu = &*menu, .moveNames = {}};
	for (const formats::Message &name : *names) {
		look.moveNames.push_back(apps::characters(name));
	}
	return writePicture(apps::contestPicture(look, screen), picture);
}

}  // namespace pt::menu_tool
