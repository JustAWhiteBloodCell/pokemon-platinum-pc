// 738's scratch cards in play (docs/design/field-menus.md, The scratch cards): the menus open the screen as 738 waits,
// the first card is won with the pad, the others are given up, and the script has the prizes.

#include <algorithm>
#include <string>

#include "field_menu.h"
#include "rom_fixture.h"
#include "sim/scratch_cards.h"

using namespace pt;
using test::failures;

namespace pt::field_menu_test {

void scratchCards(const rom::Image &image) {
	namespace cards = sim::scratch;
	using apps::ScratchStage;
	using input::Action;
	constexpr std::uint32_t kSeed = 0x1234;
	constexpr int kMostFrames = 6000;
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.scripts.screen = script::Screen::CardPick;
	options.scripts.cardPrizes = script::ScriptState::CardPrizes{};
	options.scripts.fieldSeed = kSeed;
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	auto items = cards::readItems(image);
	auto text = apps::readMessageArt(tree);
	auto menu = apps::readMenuArt(tree);
	PT_CHECK(game && menus && items && text && menu);
	if (!game || !menus || !items) {
		return;
	}
	PT_CHECK((*game)->step({}).has_value() && (*game)->scripts().screen);  // served
	// Three spots of the first card with one symbol, a wild counting as any.
	sim::Lcg rng{(*game)->wild().field.state};
	const cards::Card first = cards::make(*items, rng);
	std::array<std::uint8_t, cards::kPicks> spots{};
	cards::Prize prize;
	for (std::uint8_t symbol = 0; symbol < cards::kSymbols && prize.count == 0; ++symbol) {
		std::size_t found = 0;
		for (std::uint8_t spot = 0; spot < cards::kSpots && found < cards::kPicks; ++spot) {
			if (first.spots[spot] == symbol || first.spots[spot] == cards::kWild) {
				spots[found++] = spot;
			}
		}
		prize = found == cards::kPicks ? cards::won(first, spots) : prize;
	}
	PT_CHECK(prize.count > 0);
	(void)cards::make(*items, rng);
	(void)cards::make(*items, rng);

	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(render::Error{"no device"});
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	std::vector<std::string> errors;
	std::size_t sounds = 0;
	std::optional<ScratchStage> drawn;  // each stage is drawn once
	for (int frame = 0; frame < kMostFrames && (*game)->scripts().screen; ++frame) {
		input::Actions pressed, held;
		const auto &screen = menus->scratch().screen();
		const bool fresh = frame % 2 == 1;  // a press is let go of on the next frame
		if (screen && screen->stage() == ScratchStage::Scratching && screen->number() == 0) {
			const std::uint8_t to = spots.at(std::min(screen->film().count(), cards::kPicks - 1)), at = screen->spotCursor();
			if (at == to) {
				held = press(Action::Confirm);
			} else if (fresh) {
				const int column = to % 3 - at % 3;
				pressed = press(column < 0 ? Action::Left : column > 0 ? Action::Right : to < at ? Action::Up : Action::Down);
			}
		} else if (screen && fresh) {
			pressed = press(screen->stage() == ScratchStage::Scratching ? Action::Cancel : Action::Confirm);
		}
		PT_CHECK(apps::stepMenusInPlay(*menus, **game, pressed, held, errors));
		sounds += menus->sounds().size();
		if (screen && drawn != screen->stage()) {
			drawn = screen->stage();
			auto shown = menus->overlays(*renderer, (*game)->scripts(), {});
			PT_CHECK(shown && shown->size() == 1 && (*shown)[0].at == (std::array<float, 2>{0, 0}) &&
					 (*shown)[0].size == (std::array<float, 2>{apps::kScreenWidth, apps::kScreenHeight}));
			if (text && menu && *drawn == ScratchStage::Picking) {
				// The picture's side goes on from the upper screen's edge.
				const render::Picture whole = menus->scratch().picture(*text, *menu);
				PT_CHECK(at(whole, 0, 0) == at(whole, apps::kScreenWidth / 2, 0));
			}
		}
	}
	menus->forget();
	const auto &scripts = (*game)->scripts();
	PT_CHECK(!scripts.screen && !menus->scratch().screen() && errors.empty() && sounds > 0);
	PT_CHECK(scripts.cardPrizes && scripts.cardPrizes->items[0] == prize.item && scripts.cardPrizes->counts[0] == prize.count &&
			 scripts.cardPrizes->counts[1] == 0 && scripts.cardPrizes->counts[2] == 0);
	PT_CHECK((*game)->wild().field.state == rng.state);
	std::printf("field_menu_test: 738's first card wins %u of item %u\n", prize.count, prize.item);
}

}  // namespace pt::field_menu_test
