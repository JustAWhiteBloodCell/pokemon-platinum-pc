// What play writes in the journal's newest page (docs/re/saves.md, The journal), beside command 461.

#include <algorithm>
#include <array>
#include <utility>

#include "apps/play.h"
#include "sim/battle/data.h"
#include "script/journal.h"
#include "sim/mart.h"

namespace pt::apps {

using rom::Error;
using script::journal::Kind;

namespace {

bool given(const script::ScriptState &scripts) {
	const auto flag = script::flag(scripts, script::kJournalFlag);
	return flag && *flag;
}

void add(script::ScriptState &scripts, Kind kind, std::uint16_t value = 0, std::uint16_t second = 0) {
	script::journal::write(scripts.journal, {.kind = std::to_underlying(kind), .second = second, .value = value});
}

}  // namespace

void Game::openJournal() {
	if (!startSave_) {
		return;
	}
	if (given(scripts_)) {
		const sim::clock::Moment &now = clock_.last;
		script::journal::open(startSave_->journal, {now.year, now.month, now.weekday, now.day}, state_.zone);
	}
	scripts_.journal = startSave_->journal.front();
	scripts_.mapWins = 0;
}

void Game::journalGiven(const sim::FieldState &state, script::ScriptState &scripts) const {
	// 460 gives the journal: its empty first page gets the day.
	if (!given(scripts) || given(scripts_)) {
		return;
	}
	formats::Journal pages{};
	pages.front() = scripts.journal;
	const sim::clock::Moment &now = clock_.last;
	script::journal::open(pages, {now.year, now.month, now.weekday, now.day}, state.zone);
	scripts.journal = pages.front();
}

rom::Result<void> Game::journalZone(std::uint16_t left, std::uint16_t zone, bool walked, script::ScriptState &scripts) const {
	scripts.mapWins = 0;
	if (!given(scripts)) {
		return {};
	}
	auto fresh = world_->newTown(zone, scripts);
	if (!fresh) {
		return std::unexpected(fresh.error());
	}
	if (*fresh) {
		add(scripts, Kind::NewTown, zone);
		return {};
	}
	if (walked || left == zone) {
		return {};
	}
	auto from = world_->zoneFlags(left), to = world_->zoneFlags(zone);
	if (!from || !to) {
		return std::unexpected(!from ? from.error() : to.error());
	}
	if (const auto deed = script::journal::moved(journalTables_, {left, *from, wildWorld_->placeOf(left)}, {zone, *to, 0},
											  wild_.badges)) {
		script::journal::write(scripts.journal, *deed);
	}
	return {};
}

void Game::journalMove(sim::PartyUse use, std::uint16_t to, script::ScriptState &scripts) const {
	if (!given(scripts)) {
		return;
	}
	switch (use) {
	case sim::PartyUse::Fly: add(scripts, Kind::Fly, to); break;
	case sim::PartyUse::Teleport: add(scripts, Kind::Teleport, state_.zone); break;
	case sim::PartyUse::Dig: add(scripts, Kind::Dig, state_.zone); break;
	case sim::PartyUse::SweetScent: add(scripts, Kind::SweetScent, state_.zone); break;
	// Defog's script writes its own line with 461; Flash, Chatter and the Escape Rope have none.
	case sim::PartyUse::Defog:
	case sim::PartyUse::Flash:
	case sim::PartyUse::Chatter:
	case sim::PartyUse::EscapeRope: break;
	}
}

void Game::journalBattle(const sim::wild::State &after, script::ScriptState &scripts) const {
	using enum sim::wild::Outcome;
	const auto &was = wild_.battle ? wild_.battle : wild_.doubles;
	if (!was || was->marsh) {
		return;
	}
	const bool won = after.last == Won, caught = after.last == Caught;
	if (wild_.trainer != 0) {
		if (won && given(scripts)) {
			if (const auto deed = script::journal::beaten(journalTables_, wild_.trainer)) {
				script::journal::write(scripts.journal, *deed);
			} else {
				script::journal::beat(scripts.journal, wild_.trainer, state_.zone);
			}
		}
		return;
	}
	if (!won && !caught) {
		return;
	}
	constexpr std::uint8_t kWinsTold = 5;  // the fifth on the same map, and each after it
	if (won) {
		scripts.mapWins = static_cast<std::uint8_t>(std::min<int>(scripts.mapWins + 1, kWinsTold));
	}
	if (!given(scripts) || (won && scripts.mapWins < kWinsTold)) {
		return;
	}
	const sim::battle::Battler &foe = was->battlers[1];
	script::journal::met(scripts.journal, {.species = foe.species,
										.gender = sim::battle::genderOf(foe, wildWorld_->battle),
										.time = script::kDayPeriods.at(hour_),
										.minutes = after.playTime.minutes,
										.caught = caught});
}

void Game::closeShop() {
	constexpr std::array<std::uint16_t, 2> kUntoldZones{81, 446};
	constexpr std::uint8_t kUntoldPlace = 0x65;
	const std::uint8_t place = wildWorld_->placeOf(state_.zone);
	const auto deed = script::journal::shopped(scripts_.martBought, scripts_.martSold);
	if (given(scripts_) && scripts_.shop && deed && place != kUntoldPlace &&
		!std::ranges::contains(kUntoldZones, state_.zone)) {
		script::journal::write(scripts_.journal, *deed);
	}
	scripts_.martBought = scripts_.martSold = 0;
	scripts_.shop.reset();
	dropBox();
}

void Game::closeGoodsShop() {
	scripts_.goodsShop.reset();
	dropBox();
}

bool Game::dropPicture(script::ScriptState &scripts) {
	// A board that is up, or on its way, and a Battle Frontier scene keep their text by themselves. A closed board stays
	// built after its script, and holds nothing.
	const bool boardShows = scripts.board && (scripts.board->up || scripts.board->request != script::boardRequest::kNone);
	if (scripts.windowOpen || boardShows || scripts.frontier || !scripts.message) {
		return false;
	}
	scripts.message.reset();
	return true;
}

void Game::dropBox() {
	if (dropPicture(scripts_)) {
		const auto frame = box_.frame;
		box_ = {};
		box_.frame = frame;
	}
}

rom::Result<bool> Game::buy(std::uint16_t item, std::uint16_t count) {
	if (!scripts_.shop) {
		return std::unexpected(Error{"no mart is open"});
	}
	auto premier = sim::mart::buy(wild_.bag, wild_.money, prices_, wildWorld_->itemPockets, item, count);
	if (premier) {
		scripts_.martBought = script::journal::traded(scripts_.martBought, count);
	}
	return premier;
}

rom::Result<std::uint32_t> Game::sell(std::uint16_t item, std::uint16_t count) {
	if (!scripts_.shop) {
		return std::unexpected(Error{"no mart is open"});
	}
	auto received = sim::mart::sell(wild_.bag, wild_.money, prices_, wildWorld_->itemPockets, item, count);
	if (received) {
		scripts_.martSold = script::journal::traded(scripts_.martSold, count);
	}
	return received;
}

}  // namespace pt::apps
