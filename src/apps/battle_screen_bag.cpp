// A double battle's screen (docs/design/battle-view.md, Double battles): whose choice is asked, its members, and whom an
// item from the bag is for.
#include "apps/battle_screen.h"
#include "apps/battle_screen_parts.h"

#include <algorithm>
#include <ranges>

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

namespace {

// Whether the member at `place` can come in for the asked battler: able, not out, and not the first battler's pick.
bool canCome(const DoubleScreen &screen, std::uint8_t place) {
	const sim::battle::Choice &first = screen.chosen[0];
	const bool taken = screen.asking == 2 && screen.shown.battlers[0].hp > 0 && (first.switchTo == place || first.passTo == place);
	return !taken && place < std::min<std::size_t>(screen.party.size(), 6) && screen.party[place].hp > 0 && !screen.party[place].egg &&
		   !std::ranges::contains(screen.out, place);
}

// Whether `made` is a move that sends its user out, with a member to ask for.
bool asksWho(const DoubleScreen &screen, const sim::battle::Choice &made) {
	const bool moves = !made.switchTo && !made.run && !made.use && !made.passTo && !screen.bars.none;
	return moves && made.slot < 4 && screen.looks[screen.asking / 2u & 1u].sendsBack[made.slot] &&
		   std::ranges::any_of(std::views::iota(std::uint8_t{0}, std::uint8_t{6}), [&](std::uint8_t k) { return canCome(screen, k); });
}

}  // namespace

std::optional<std::array<sim::battle::Choice, 2>> battle_parts::choose(DoubleScreen &screen, const sim::battle::Choice &made) {
	if (asksWho(screen, made)) {
		screen.passing = made;
		screen.menu = BattleMenu::Members;
		screen.member = screen.out[screen.asking / 2u & 1u];
		return std::nullopt;
	}
	screen.chosen[screen.asking / 2u & 1u] = made;
	if (screen.asking == 0 && ask(screen, 2)) {
		return std::nullopt;
	}
	screen.menu = BattleMenu::None;
	return screen.chosen;
}

std::optional<Beat> battle_parts::barredFromRunning(const BattleState &state, const sim::battle::MoveBars &bars, const Pacing &pacing) {
	const auto barred = sim::battle::runBarred(state);
	if (!barred || bars.frees == sim::battle::HoldEffect::SmokeBall) {
		return std::nullopt;
	}
	Beat said{.kind = Beat::Kind::Line, .bank = kBattleBank, .entry = kCantEscape, .frames = pacing.hold * 2};
	if (barred->by) {
		said.entry = kPreventsEscape;
		said.side = *barred->by;
		said.ability = state.battlers[*barred->by].ability;
	}
	return said;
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

// The members, for a switch by choice, a fallen battler's place or an item; what is chosen, once each battler's is.
std::optional<std::array<sim::battle::Choice, 2>> stepDoubleMembers(DoubleScreen &screen, const input::Actions &pressed) {
	if (screen.stays) {  // the line, until any press
		screen.stays = !pressed.any();
		return std::nullopt;
	}
	const bool confirm = input::has(pressed, Action::Confirm), cancel = input::has(pressed, Action::Cancel);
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
	if (screen.itemUse) {
		return stepDoubleItem(screen, pressed);
	}
	const bool able = cursor < count && screen.party[cursor].hp > 0 && !screen.party[cursor].egg &&
					  std::ranges::find(screen.out, cursor) == screen.out.end();
	if (screen.passing) {
		if (confirm && canCome(screen, cursor)) {
			sim::battle::Choice made = *std::exchange(screen.passing, std::nullopt);
			made.passTo = cursor;
			return choose(screen, made);
		}
		if (cancel) {
			screen.passing.reset();
			screen.menu = BattleMenu::Moves;
		}
		return std::nullopt;
	}
	if (!screen.switching) {
		if (confirm && able) {
			screen.sending = cursor;
			screen.menu = BattleMenu::None;
		}
		return std::nullopt;
	}
	if (confirm && canCome(screen, cursor)) {
		if (screen.bars.frees != sim::battle::HoldEffect::ShedShell && sim::battle::mustStay(screen.shown, screen.asking)) {
			screen.stays = true;
			return std::nullopt;
		}
		screen.switching = false;
		return choose(screen, {.switchTo = cursor});
	}
	if (cancel) {
		screen.switching = false;
		screen.menu = BattleMenu::Commands;
	}
	return std::nullopt;
}

}  // namespace pt::apps
