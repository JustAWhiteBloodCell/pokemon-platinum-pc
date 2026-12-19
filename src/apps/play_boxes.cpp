#include <format>

#include "apps/play.h"
#include "apps/play_types.h"
#include "sim/day_care.h"
#include "sim/form.h"

// The PC's boxes in play (docs/design/boxes.md, Play): what the box screen shows, and the deposits, withdrawals and
// releases it asks for, by sim::boxes' rules on the party and the boxes of the saved state.
namespace pt::apps {

using rom::Error;

namespace {

constexpr std::uint16_t kShaymin = 492;
constexpr std::uint32_t kNatures = 25;

// What a Pokémon shows on 171's screen, compare's values among it.
Shown shownOf(const sim::battle::Battler &b) {
	Compared c{b.level, static_cast<std::uint8_t>(b.personality % kNatures),
			   {b.maxHp, b.attack, b.defence, b.spAttack, b.spDefence, b.speed}, b.moves};
	return Shown{b.species, b.form, b.egg, b.item, c};
}
constexpr std::size_t kPpUpsAt = 0x0C;  // section B: two bits a move (saves.md, Party entry)
constexpr unsigned kPpUpBits = 2, kPpUpMask = 3, kPpUpFifths = 5;

}  // namespace

sim::boxes::Data Game::boxData() const {
	sim::boxes::Data d;
	d.mail = [this](std::uint16_t item) {
		const auto pockets = itemPockets();
		return item != 0 && item < pockets.size() && pockets[item] == static_cast<std::uint8_t>(formats::Pocket::mail);
	};
	d.box = [this](const sim::battle::Battler &b) -> rom::Result<sim::battle::Battler> {
		sim::battle::Battler out = b;
		// Each move's PP at its most: the move's, a fifth more for each PP Up in the saved entry (none for a catch).
		const formats::PartyMember *saved = savedEntry(b);
		const std::uint8_t ups = saved ? saved->section(1)[kPpUpsAt] : 0;
		const auto &moves = wildWorld_->battle.moves;
		for (std::size_t i = 0; i < out.moves.size(); ++i) {
			if (out.moves[i] == 0 || out.moves[i] >= moves.size()) {
				continue;
			}
			const unsigned base = moves[out.moves[i]].pp, up = ups >> (kPpUpBits * i) & kPpUpMask;
			out.pp[i] = static_cast<std::uint8_t>(base + base * up / kPpUpFifths);
		}
		if (out.species == kShaymin && out.form != 0) {
			const formats::SpeciesRecord *record = sim::form::recordOf(kShaymin, 0, wildWorld_->battle.species, formRecords_);
			if (record == nullptr) {
				return std::unexpected(Error{"Shaymin has no form 0 record"});
			}
			sim::form::setForm(out, 0, *record);
		}
		out.hp = out.maxHp;
		out.status = 0;
		return out;
	};
	// Giratina's form by its item (808's rule ByItem: Origin with the Griseous Orb).
	d.formed = [this](sim::battle::Battler &b) -> rom::Result<void> {
		std::span<sim::battle::Battler> one(&b, 1);
		if (!sim::form::setGiratinaForms(one, script::GiratinaForms::ByItem, wildWorld_->battle.species, formRecords_)) {
			return std::unexpected(Error{"Giratina has no form record"});
		}
		return {};
	};
	d.open = [this](sim::boxes::Saved s) -> rom::Result<sim::battle::Battler> {
		if (!startSave_ || s.slot >= startSave_->boxes.size() || !startSave_->boxes[s.slot]) {
			return std::unexpected(Error{std::format("the save's box slot {} is empty", s.slot)});
		}
		auto b = savedBattler(*startSave_->boxes[s.slot]);
		if (!b) {
			return std::unexpected(b.error());
		}
		// A box entry keeps no level or stats: the level from the experience, the stats from it, HP full.
		const sim::battle::Data &data = wildWorld_->battle;
		const formats::SpeciesRecord *record = sim::form::recordOf(b->species, b->form, data.species, formRecords_);
		const auto level = sim::day_care::levelWithGain(sim::day_care::Slot{*b, 0}, data);
		if (record == nullptr || !level) {
			return std::unexpected(Error{std::format("the save's box slot {}: no species {}", s.slot, b->species)});
		}
		b->level = *level;
		sim::battle::setStats(*b, *record);
		b->hp = b->maxHp;
		b->status = 0;
		return *b;
	};
	return d;
}

BoxesShown Game::boxesShown() const {
	BoxesShown out;
	out.box = wild_.boxes.current;
	const sim::boxes::Data data = boxData();
	for (std::size_t i = 0; i < out.slots.size(); ++i) {
		const sim::boxes::Slot &slot = wild_.boxes.slots[i];
		if (const auto *b = std::get_if<sim::battle::Battler>(&slot)) {
			out.slots[i] = shownOf(*b);
		} else if (const auto *saved = std::get_if<sim::boxes::Saved>(&slot);
				   saved && startSave_ && saved->slot < startSave_->boxes.size() && startSave_->boxes[saved->slot]) {
			// Opened for compare's values; an entry that does not open shows its species with none.
			const formats::PartyMember &m = *startSave_->boxes[saved->slot];
			const auto opened = data.open(*saved);
			out.slots[i] = opened ? shownOf(*opened) : Shown{m.species(), m.form(), m.egg(), m.item()};
		}
	}
	for (const sim::battle::Battler &b : wild_.party) {
		out.party.push_back(shownOf(b));
	}
	out.hand = boxHand_;
	return out;
}

rom::Result<std::optional<sim::boxes::Refusal>> Game::boxAsk(const BoxRequest &r) {
	if (scripts_.screen != script::Screen::Boxes) {
		return std::unexpected(Error{"no box screen is open"});
	}
	sim::boxes::Data data = boxData();
	// One of an item into the Bag, false when its pocket takes no more.
	data.stow = [this](std::uint16_t item) -> rom::Result<bool> {
		auto room = sim::bag::room(wild_.bag, itemPockets(), item, 1);
		if (!room || !*room) {
			return room;
		}
		if (auto added = sim::bag::add(wild_.bag, itemPockets(), item, 1); !added) {
			return std::unexpected(added.error());
		}
		return true;
	};
	switch (r.ask) {
	case BoxAsk::Deposit:
		return sim::boxes::deposit(wild_.party, wild_.boxes, r.index, r.box, data);
	case BoxAsk::Withdraw:
		return sim::boxes::withdraw(wild_.party, wild_.boxes, r.index, data);
	case BoxAsk::Release:
		return sim::boxes::release(wild_.party, wild_.boxes,
								   r.fromParty ? sim::boxes::Place{sim::boxes::Member{r.index}} : sim::boxes::Place{r.index},
								   data);
	case BoxAsk::Place: {
		using sim::boxes::Place, sim::boxes::Member;
		const Place from = r.fromParty ? Place{Member{r.index}} : Place{r.index};
		const Place to = r.toParty ? Place{Member{r.to}} : Place{r.to};
		return sim::boxes::place(wild_.party, wild_.boxes, from, to, data);
	}
	case BoxAsk::Item: {
		using sim::boxes::Place, sim::boxes::Member;
		const Place at = r.fromParty ? Place{Member{r.index}} : Place{r.index};
		return sim::boxes::moveItem(wild_.party, wild_.boxes, at, r.item, boxHand_, data);
	}
	case BoxAsk::StowHand:
		return sim::boxes::stowHand(boxHand_, data);
	case BoxAsk::Show:
		return sim::boxes::show(wild_.boxes, r.box).transform([] { return std::optional<sim::boxes::Refusal>{}; });
	}
	return std::unexpected(Error{"an unknown box request"});
}

rom::Result<void> Game::closeBoxes() {
	if (scripts_.screen != script::Screen::Boxes) {
		return std::unexpected(Error{"no box screen is open"});
	}
	if (boxHand_ != 0) {
		return std::unexpected(Error{"the box screen closes with an item in hand"});
	}
	scripts_.screen.reset();
	return {};
}

}  // namespace pt::apps
