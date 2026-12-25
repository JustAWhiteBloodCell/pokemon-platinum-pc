// Evolution after a battle and by an item, in play (docs/re/evolution.md; docs/design/evolution.md): what play knows that the rule
// needs, and what an evolved Pokémon's saved entry holds.

#include "apps/play.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <span>
#include <utility>

#include "sim/battle/party.h"
#include "sim/evolution.h"
#include "sim/medicine.h"

namespace pt::apps {

using rom::Error;
using rom::Result;

namespace {

// The entry's sections and what each holds at these offsets (saves.md, Party entry).
constexpr std::size_t kGrowth = 0, kMoves = 1, kName = 2, kOrigin = 3;
constexpr std::size_t kSpeciesAt = 0x00, kItemAt = 0x02, kMarkingsAt = 0x0E, kBeautyAt = 0x17;  // kGrowth's
constexpr std::size_t kIvTopAt = 0x13, kGenderAt = 0x18;                                        // kMoves'
constexpr std::size_t kBallAt = 0x1B;                                                           // kOrigin's
constexpr std::size_t kRibbonBytes = 4;
constexpr std::uint8_t kNicknamedBit = 0x80, kGenderBits = 0x06, kFemaleBit = 0x02, kGenderlessBit = 0x04;
constexpr std::size_t kTradedBeauty = 1;  // sim::trade::Traded::contest's second

void put16(formats::PartyMember &m, std::size_t section, std::size_t at, std::uint16_t v) {
	m.section(section)[at] = static_cast<std::uint8_t>(v);
	m.section(section)[at + 1] = static_cast<std::uint8_t>(v >> 8);
}

bool nameless(const sim::battle::Battler &b) {
	return std::ranges::all_of(b.nickname, [](std::uint16_t code) { return code == 0; });
}

}  // namespace

void Game::beginEvolution(sim::wild::State &wild) const {
	if (sim::wild::moveWaiting(wild, wildWorld_->battle)) {
		return;  // the last answer begins it (learnMove)
	}
	std::vector<std::uint8_t> beauties;
	for (const sim::battle::Battler &b : wild.party) {
		const auto traded = std::ranges::find(wild.traded, b.personality, &sim::trade::Traded::personality);
		const formats::PartyMember *saved = savedEntry(b);
		beauties.push_back(traded != wild.traded.end() ? traded->contest[kTradedBeauty]
						   : saved != nullptr          ? saved->section(kGrowth)[kBeautyAt]
													   : std::uint8_t{0});
	}
	sim::evolution::begin(wild, evolutions_, wildWorld_->battle, beauties,
						  {static_cast<std::uint16_t>(state_.zone), hour_});
}

void Game::stopEvolution() {
	sim::evolution::stop(wild_);
	beginEvolution(wild_);
}

Result<void> Game::evolve() {
	if (!wild_.evolving || wild_.evolving->member >= wild_.party.size()) {
		return std::unexpected(Error{"no member of the party is evolving"});
	}
	const sim::battle::Battler &b = wild_.party[wild_.evolving->member];
	auto shown = speciesName(b);
	if (!shown) {
		return std::unexpected(shown.error());
	}
	// The entry's name is the species' own until the player gives another (script-commands/100-199.md, Command 187).
	const auto end = std::ranges::find(*shown, script::kNameEnd);
	const bool named = !nameless(b) && b.nickname[0] != script::kNameEnd && !std::ranges::equal(std::ranges::subrange(shown->begin(), end),
														  std::ranges::subrange(b.nickname.begin(),
																				std::ranges::find(b.nickname, script::kNameEnd)));
	return sim::evolution::change(wild_, wildWorld_->battle, formRecords_, named);
}

Result<std::optional<sim::evolution::Offer>> Game::evolutionMove() {
	return sim::evolution::offer(wild_, wildWorld_->battle);
}

Result<void> Game::answerEvolutionMove(std::optional<std::uint8_t> slot) {
	return sim::evolution::answer(wild_, wildWorld_->battle, slot);
}

Result<void> Game::endEvolution() {
	if (auto ended = sim::evolution::finish(wild_, evolutions_, *wildWorld_, formRecords_); !ended) {
		return ended;
	}
	beginEvolution(wild_);
	return {};
}

Result<void> Game::evolveAtOnce() {
	while (wild_.evolving) {
		const auto made = [&]() -> Result<void> {
			if (auto changed = evolve(); !changed) {
				return changed;
			}
			for (auto next = evolutionMove();; next = evolutionMove()) {
				if (!next) {
					return std::unexpected(next.error());
				}
				if (!*next) {
					return endEvolution();
				}
				if (!(*next)->learnt) {
					if (auto kept = answerEvolutionMove(std::nullopt); !kept) {
						return kept;
					}
				}
			}
		}();
		if (!made) {
			stopEvolution();  // the field would wait for ever
			return made;
		}
	}
	return {};
}

bool Game::evolvesWith(std::uint8_t member, std::uint16_t item) const {
	return sim::evolution::dueWithItem(evolutions_, wildWorld_->battle, wild_.party, member, item).has_value();
}

Result<void> Game::useEvolutionItem(std::uint8_t member, std::uint16_t item) {
	if (wild_.evolving || !evolvesWith(member, item)) {
		return std::unexpected(Error{std::format("USE: party member {} does not evolve with item {}", member, item)});
	}
	sim::bag::Bag bag = wild_.bag;
	if (auto taken = sim::bag::take(bag, itemPockets(), item, 1); !taken) {
		return std::unexpected(Error{"USE: " + taken.error().message});
	}
	wild_.bag = std::move(bag);
	sim::evolution::beginWithItem(wild_, evolutions_, wildWorld_->battle, member, item);
	return evolutionScene_ ? Result<void>{} : evolveAtOnce();
}

Result<LevelMoves> Game::useLevelItem(std::uint8_t member, std::uint16_t item) {
	if (wild_.evolving || member >= wild_.party.size() || wild_.party[member].egg || item >= wildWorld_->items.size() ||
		!sim::medicine::raisesLevel(wildWorld_->items[item])) {
		return std::unexpected(Error{std::format("USE: item {} gives party member {} no level", item, member)});
	}
	sim::battle::Battler b = wild_.party[member];
	sim::bag::Bag bag = wild_.bag;
	const int friendship = sim::medicine::friendshipStep(b, wildWorld_->items[item]);
	auto gained = sim::battle::levelUp(b, wildWorld_->battle);
	if (!gained) {
		return std::unexpected(Error{"USE: " + gained.error().message});
	}
	if (auto taken = sim::bag::take(bag, itemPockets(), item, 1); !taken) {
		return std::unexpected(Error{"USE: " + taken.error().message});
	}
	befriend(b, friendship);
	wild_.bag = std::move(bag);
	wild_.party[member] = std::move(b);
	wild_.levelled = static_cast<std::uint8_t>(wild_.levelled | 1u << member);
	return levelMoves(member, gained->learnt, gained->waits);
}

Result<LevelMoves> Game::answerLevelMove(std::uint8_t member, sim::battle::LearnPlace place,
										 std::optional<std::uint8_t> slot) {
	if (member >= wild_.party.size()) {
		return std::unexpected(Error{std::format("USE: no party member {}", member)});
	}
	std::vector<sim::battle::Learnt> learnt;
	auto waits = sim::battle::answerMove(wild_.party[member], place, slot, wildWorld_->battle, learnt);
	if (!waits) {
		return std::unexpected(Error{"USE: " + waits.error().message});
	}
	return levelMoves(member, learnt, *waits);
}

LevelMoves Game::levelMoves(std::uint8_t member, std::span<const sim::battle::Learnt> learnt,
							std::optional<sim::battle::LearnPlace> waits) const {
	LevelMoves out;
	std::ranges::transform(learnt, std::back_inserter(out.learnt), &sim::battle::Learnt::move);
	if (waits) {
		out.waits = waits;
		out.move = wildWorld_->battle.learnsets[wild_.party[member].species][waits->entry].move;
	}
	return out;
}

Result<void> Game::endLevelItem() {
	beginEvolution(wild_);
	return evolutionScene_ ? Result<void>{} : evolveAtOnce();
}

Result<void> Game::evolvedEntry(formats::PartyMember &m, const sim::battle::Battler &b) const {
	if (sim::evolution::firstSpecies(wild_.evolved, b) == b.species) {
		return {};
	}
	put16(m, kGrowth, kSpeciesAt, b.species);
	std::uint8_t &gender = m.section(kMoves)[kGenderAt];
	const std::uint8_t is = sim::battle::genderOf(b, wildWorld_->battle);
	gender = static_cast<std::uint8_t>((gender & ~kGenderBits) | (is == formats::kFemale       ? kFemaleBit
																  : is == formats::kGenderless ? kGenderlessBit
																							   : 0));
	if (nameless(b)) {
		auto shown = speciesName(b);
		if (!shown) {
			return std::unexpected(shown.error());
		}
		for (std::size_t i = 0; i < shown->size(); ++i) {
			put16(m, kName, 2 * i, (*shown)[i]);
		}
		std::uint8_t &top = m.section(kMoves)[kIvTopAt];
		top = static_cast<std::uint8_t>(top & ~kNicknamedBit);
	}
	if (sim::evolution::isCopy(wild_.evolved, b)) {
		put16(m, kGrowth, kItemAt, b.item);
		m.section(kGrowth)[kMarkingsAt] = 0;
		m.section(kOrigin)[kBallAt] = b.ball;
		for (const auto &[section, at] : kRibbonWords) {
			std::ranges::fill(std::span(m.section(section)).subspan(at, kRibbonBytes), std::uint8_t{0});
		}
	}
	return {};
}

}  // namespace pt::apps
