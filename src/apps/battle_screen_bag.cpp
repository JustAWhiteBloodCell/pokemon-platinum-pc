// A double battle's screen (docs/design/battle-view.md, Double battles): whose choice is asked, and whom an item from the
// bag is for.
#include "apps/battle_screen.h"
#include "apps/battle_screen_parts.h"

namespace pt::apps {

using battle_parts::choose;
using input::Action;

bool battle_parts::ask(DoubleScreen &screen, std::uint8_t from) {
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

std::optional<std::array<sim::battle::Choice, 2>> battle_parts::choose(DoubleScreen &screen, const sim::battle::Choice &made) {
	screen.chosen[screen.asking / 2u & 1u] = made;
	if (screen.asking == 0 && ask(screen, 2)) {
		return std::nullopt;
	}
	screen.menu = BattleMenu::None;
	return screen.chosen;
}

namespace {

std::optional<std::array<sim::battle::Choice, 2>> usedOn(DoubleScreen &screen, std::uint8_t slot) {
	const std::uint16_t item = std::exchange(screen.itemUse, std::nullopt)->item;
	return choose(screen, {.use = sim::battle::Choice::Use{.item = item, .member = screen.member, .moveSlot = slot}});
}

}  // namespace

std::optional<std::array<sim::battle::Choice, 2>> stepDoubleItem(DoubleScreen &screen, const input::Actions &pressed) {
	const bool confirm = input::has(pressed, Action::Confirm), cancel = input::has(pressed, Action::Cancel);
	if (screen.menu == BattleMenu::Members) {
		if (confirm && screen.member < screen.party.size()) {
			if (!screen.itemUse->asksMove) {
				return usedOn(screen, 0);
			}
			screen.menu = BattleMenu::Moves;
			screen.move = 0;
		} else if (cancel) {
			screen.menu = BattleMenu::Pockets;
			screen.itemUse.reset();
		}
		return std::nullopt;
	}
	if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
		screen.move ^= 2;
	}
	if (input::has(pressed, Action::Left) || input::has(pressed, Action::Right)) {
		screen.move ^= 1;
	}
	if (confirm && screen.party[screen.member].moves[screen.move & 3] != 0) {
		return usedOn(screen, screen.move);
	}
	if (cancel) {
		screen.menu = BattleMenu::Members;
	}
	return std::nullopt;
}

void showGiven(DoubleScreen &screen, const std::optional<sim::wild::Given> &given) {
	for (const std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		const std::uint32_t more = given && given->battler == b ? given->hp : std::uint32_t{0};
		screen.drainHp[b] = (screen.shown.battlers[b].hp + more) * 256;
	}
}

}  // namespace pt::apps
