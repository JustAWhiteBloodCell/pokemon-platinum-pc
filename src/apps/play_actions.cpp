// The player's actions from the menus: items, the party, shops and the screens' answers.

#include "apps/play.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <format>
#include <map>
#include <memory>
#include <numbers>
#include <numeric>
#include <set>

#include "apps/pt_zone_draw.h"
#include "assets/zone_people.h"
#include "formats/gamescript.h"
#include "formats/sound.h"
#include "formats/species.h"
#include "rom/bytes.h"
#include "script/interview.h"
#include "script/looks.h"
#include "script/score.h"
#include "sim/mailbox.h"
#include "sim/machine.h"
#include "script/shop.h"
#include "sim/eggs.h"
#include "sim/mart.h"
#include "sim/medicine.h"
#include "sim/new_game.h"
#include "sim/options.h"
#include "sim/trade.h"
#include "apps/play_parts.h"

namespace pt::apps {

using rom::Error;
using rom::Result;
using namespace parts;

namespace {

// Y, the registered item (re/field-movement.md, The bicycle): the Bicycle; flag 0x979 and zone 0x1ED, where Y does
// nothing; and the messages of bank 7 (nothing registered, getting off refused, someone with the player) and bank 213
// (the professor's "not now").
constexpr std::uint16_t kNothing = 0, kBicycle = 450, kItemOffFlag = 0x979, kNoItemZone = 0x1ED;

constexpr std::uint16_t kFieldItemBank = 7, kRegisterEntry = 99, kCantGetOffEntry = 56, kCompanionEntry = 111;

constexpr std::uint16_t kNotNowBank = 213, kNotNowEntry = 36;

}  // namespace

rom::Result<void> Game::trade(sim::wild::State &wild, script::ScriptState &scripts) const {
	const script::TradeDemo &asked = *scripts.tradeDemo;
	const std::string which = "trade " + std::to_string(asked.trade);
	if (asked.trade >= trades_.size() || asked.slot >= wild.party.size()) {
		return std::unexpected(Error{which + ": no record or no party member " + std::to_string(asked.slot)});
	}
	// The nickname is entry n of the trades' bank and the trainer's name entry n + 4 (trade.md, The records).
	auto bytes = banks_(formats::trade::kNameBank);
	auto bank = bytes ? formats::readBank(*bytes, glyphs_) : std::unexpected(Error{bytes.error().message});
	const std::size_t trainerEntry = asked.trade + formats::trade::kTrainerNameOffset;
	if (!bank || trainerEntry >= bank->size()) {
		return std::unexpected(Error{which + "'s names: " + (bank ? "past the bank" : bank.error().message)});
	}
	const auto letters = [](const formats::Message &m) {
		std::vector<std::uint16_t> codes;
		for (const formats::Token &t : m.tokens) {
			if (t.kind == formats::Token::Kind::Character) {
				codes.push_back(t.code);
			}
		}
		return codes;
	};
	std::vector<std::uint16_t> nickname = letters((*bank)[asked.trade]), trainerName = letters((*bank)[trainerEntry]);
	const formats::trade::Record &record = trades_[asked.trade];
	const std::uint16_t given = wild.party[asked.slot].species;
	auto traded = sim::trade::swap(wild, asked.slot, record, nickname, trainerName, wildWorld_->battle);
	if (!traded) {
		return std::unexpected(Error{which + ": " + traded.error().message});
	}
	wild.traded.push_back(*traded);
	if (auto made = script::tradeMade(scripts, given, record.species, std::move(nickname), std::move(trainerName));
		!made) {
		return std::unexpected(Error{which + ": " + made.error().message});
	}
	return {};
}

rom::Result<void> Game::choosePartyMember(std::optional<std::uint8_t> slot, bool summary) {
	if (slot && *slot >= wild_.party.size()) {
		return std::unexpected(Error{"the party pick: no member " + std::to_string(*slot)});
	}
	if (auto chosen = script::choosePartyMember(scripts_, slot, summary); !chosen) {
		return std::unexpected(Error{"the party pick: " + chosen.error().message});
	}
	return {};
}

rom::Result<void> Game::closePhrase(std::optional<std::array<std::uint16_t, 4>> phrase) {
	if (script::interview::wantsPhrase(scripts_)) {
		if (auto taken = script::interview::answer(scripts_, phrase); !taken) {
			return std::unexpected(Error{taken.error().message});
		}
		return {};
	}
	if (scripts_.screen == script::Screen::PhraseWords || scripts_.screen == script::Screen::PhraseWord) {
		// 580's two words or 579's one (script-commands/500-599.md): the script writes them and 1.
		const auto words = phrase.transform([](const auto &p) { return std::array{p[kPhraseWordsAt], p[kPhraseWordsAt + 1]}; });
		auto chosen = scripts_.screen == script::Screen::PhraseWords
							  ? script::phraseWordsChosen(scripts_, words)
							  : script::phraseWordChosen(scripts_, words.transform([](const auto &w) { return w[0]; }));
		if (!chosen) {
			return std::unexpected(Error{"the phrase words: " + chosen.error().message});
		}
		return {};
	}
	if (scripts_.screen != script::Screen::Phrase) {
		return std::unexpected(Error{"no phrase screen is open"});
	}
	if (phrase) {
		if (auto set = script::setVariable(scripts_, scripts_.screenVariable, 1); !set) {
			return std::unexpected(Error{"782's variable: " + set.error().message});
		}
		phrase_.phrase = *phrase;
	}
	scripts_.screen.reset();
	return {};
}

rom::Result<void> Game::countRecord(script::ScriptState &scripts, std::size_t record) const {
	if (recordCaps_.size() != formats::recordCount || record >= recordCaps_.size()) {
		return std::unexpected(Error{std::format("game record {} needs the records' caps from the ARM9 code", record)});
	}
	std::uint32_t &value = scripts.records[record];
	value = std::uint64_t{value} + 1 < recordCaps_[record] ? value + 1 : recordCaps_[record];
	return {};
}

rom::Result<void> Game::addScore(script::ScriptState &scripts, std::size_t event) const {
	if (event >= scorePoints_.size()) {
		return std::unexpected(Error{std::format("score event {} needs the score's points from the ARM9 code", event)});
	}
	scripts.score = std::min(scripts.score + std::uint32_t{scorePoints_[event]}, script::kScoreMax);
	return {};
}

rom::Result<void> Game::hatch(sim::wild::State &wild, script::ScriptState &scripts, std::uint16_t zone) const {
	// The score event for a species not caught before (the explainer's reading, `likely`).
	constexpr std::size_t kNewSpeciesScore = 0x16;
	const auto slot = sim::eggs::ready(wild.party);
	if (!slot) {
		return std::unexpected(Error{"428's hatch: no egg in the party is ready"});
	}
	if (zone >= wildWorld_->zonePlaces.size()) {
		return std::unexpected(Error{std::format("428's hatch: zone {} has no place", zone)});
	}
	sim::battle::Battler &b = wild.party[*slot];
	const std::size_t bit = b.species - 1u;
	if (b.species == 0 || bit / 8 >= wild.dexCaught.size()) {
		return std::unexpected(Error{std::format("428's hatch: species {} is outside the Pokédex", b.species)});
	}
	if ((wild.dexCaught[bit / 8] >> bit % 8 & 1) == 0) {
		if (auto added = addScore(scripts, kNewSpeciesScore); !added) {
			return added;
		}
	}
	sim::eggs::hatch(b, wild.dexCaught, wild.dexSeen);
	b.ball = sim::battle::kPokeBall;
	const std::uint8_t place = wildWorld_->zonePlaces[zone];
	auto k = std::ranges::find(wild.caught, b.personality, &sim::wild::Catch::personality);
	if (k == wild.caught.end()) {
		constexpr std::uint8_t kEggTerrain = 0;
		wild.caught.push_back({b.personality, sim::battle::kPokeBall, place, kEggTerrain, 0});
	} else {
		k->place = place;
		k->ball = sim::battle::kPokeBall;
		k->level = 0;
	}
	return {};
}

rom::Result<void> Game::closeAutograph(const Signature &canvas) {
	// The game record YES counts (script-commands/200-299.md, Command 299; `likely` by the explainer's reading).
	constexpr std::size_t kAutographRecord = 0x72;
	if (scripts_.screen != script::Screen::Autograph) {
		return std::unexpected(Error{"no autograph screen is open"});
	}
	if (auto counted = countRecord(scripts_, kAutographRecord); !counted) {
		return counted;
	}
	signature_ = canvas;
	scripts_.screen.reset();
	return {};
}

rom::Result<void> Game::closeHatch(std::vector<std::uint16_t> nickname) {
	// The game record a nickname counts (field-menus.md, The hatch scene; `likely` by the explainer's reading).
	constexpr std::size_t kNicknameRecord = 0x31;
	if (scripts_.screen != script::Screen::Hatch) {
		return std::unexpected(Error{"no hatch scene is open"});
	}
	const auto slot = sim::eggs::ready(wild_.party);
	if (!slot) {
		return std::unexpected(Error{"428's hatch: no egg in the party is ready"});
	}
	if (nickname.size() > script::kNicknameLength) {
		return std::unexpected(Error{std::format("a nickname of {} letters", nickname.size())});
	}
	if (auto hatched = hatch(wild_, scripts_, state_.zone); !hatched) {
		return hatched;
	}
	if (std::ranges::any_of(nickname, [](std::uint16_t c) { return c != formats::text::space; })) {
		std::array<std::uint16_t, script::kPokemonNameSlots> kept{};
		std::ranges::copy(nickname, kept.begin());
		kept[nickname.size()] = script::kNameEnd;
		wild_.party[*slot].nickname = kept;
		if (auto counted = countRecord(scripts_, kNicknameRecord); !counted) {
			return counted;
		}
	}
	scripts_.screen.reset();
	return {};
}

std::vector<std::uint16_t> Game::relearnable(const sim::battle::Battler &b) const {
	const sim::battle::Data &data = wildWorld_->battle;
	std::vector<std::uint16_t> moves;
	if (b.species >= data.learnsets.size()) {
		return moves;
	}
	for (const formats::LearnedMove &m : data.learnsets[b.species]) {
		if (m.level <= b.level && std::ranges::find(b.moves, m.move) == b.moves.end() &&
			std::ranges::find(moves, m.move) == moves.end()) {
			moves.push_back(m.move);
		}
	}
	return moves;
}

rom::Result<void> Game::closeMoveLearn(std::optional<MoveLearnt> learnt) {
	if (scripts_.screen != script::Screen::MoveLearn) {
		return std::unexpected(Error{"no move-learning screen is open"});
	}
	if (learnt) {
		const auto [member, asked] = scripts_.screenWords;
		const auto [slot, move] = *learnt;
		const auto &moves = wildWorld_->battle.moves;
		if (member >= wild_.party.size() || slot >= wild_.party[member].moves.size() || move >= moves.size()) {
			return std::unexpected(Error{std::format("548: move {} into slot {} of member {}", move, slot, member)});
		}
		sim::battle::Battler &b = wild_.party[member];
		// 548 names its one move; 545's comes from the member's list (script-commands/500-599.md, Command 545).
		const bool listed = asked == script::kRelearnMoves
								? std::ranges::contains(relearnable(b), move)
								: move == asked;
		if (!listed) {
			return std::unexpected(Error{std::format("548: move {} was not offered to member {}", move, member)});
		}
		sim::battle::setMove(b, slot, move, moves[move].pp);
		scripts_.screenWords[1] = script::kMoveLearnt;
	}
	scripts_.screen.reset();
	return {};
}

rom::Result<void> Game::nameMember(std::vector<std::uint16_t> name) {
	const std::optional<script::Naming> &asked = scripts_.naming;
	if (asked && !asked->closed && asked->stoneWord) {
		return nameStoneWord(std::move(name));
	}
	if (!asked || asked->closed || asked->slot >= wild_.party.size()) {
		return std::unexpected(Error{"no naming screen is open for a party member"});
	}
	if (name.size() > script::kNicknameLength) {
		return std::unexpected(Error{std::format("a nickname of {} letters", name.size())});
	}
	const bool written = std::ranges::any_of(name, [](std::uint16_t c) { return c != formats::text::space; });
	if (written) {
		// As a species' name is kept: the end mark after the letters, then 0 (the game leaves the screen's buffer there).
		std::array<std::uint16_t, script::kPokemonNameSlots> nickname{};
		std::ranges::copy(name, nickname.begin());
		nickname[name.size()] = script::kNameEnd;
		wild_.party[asked->slot].nickname = nickname;
	}
	if (auto chosen = script::nameChosen(scripts_, written); !chosen) {
		return std::unexpected(Error{"the naming screen: " + chosen.error().message});
	}
	return {};
}

// 625's word (script-commands/600-699.md, Command 625): one with a letter that is not a space goes into the stone's
// word, its end mark after it and the rest kept; another leaves the word as it was.
rom::Result<void> Game::nameStoneWord(std::vector<std::uint16_t> word) {
	if (word.size() > script::kStoneWordLength) {
		return std::unexpected(Error{std::format("a stone word of {} letters", word.size())});
	}
	const bool written = std::ranges::any_of(word, [](std::uint16_t c) { return c != formats::text::space; });
	if (written && scripts_.stoneWord) {
		std::ranges::copy(word, scripts_.stoneWord->begin());
		(*scripts_.stoneWord)[word.size()] = script::kNameEnd;
	}
	if (auto chosen = script::nameChosen(scripts_, written); !chosen) {
		return std::unexpected(Error{"the naming screen: " + chosen.error().message});
	}
	return {};
}

rom::Result<void> Game::chooseStarter(std::uint8_t cursor) {
	if (auto chosen = script::chooseStarter(scripts_, cursor); !chosen) {
		return std::unexpected(Error{"the starter: " + chosen.error().message});
	}
	return {};
}

rom::Result<GoodsStock> Game::goodsStock() const {
	if (!scripts_.goodsShop) {
		return std::unexpected(Error{"no shop of goods is open"});
	}
	return goodsStockOf(goods_, static_cast<sim::mart::GoodsKind>(scripts_.goodsShop->kind), scripts_.goodsShop->list);
}

rom::Result<GoodsStock> goodsStockOf(const sim::mart::GoodsData &data, sim::mart::GoodsKind kind, std::size_t which) {
	auto list = sim::mart::goodsList(data, kind, which);
	if (!list) {
		return std::unexpected(list.error());
	}
	GoodsStock out{kind, {list->begin(), list->end()}, {}};
	for (const std::uint16_t number : *list) {
		auto price = sim::mart::goodsPrice(data, kind, number);
		GoodsRow row{price.value_or(0), number, number};
		if (kind == sim::mart::GoodsKind::Goods) {
			row.description = static_cast<std::uint16_t>(number + sim::mart::kGoodsKinds);
		} else if (kind == sim::mart::GoodsKind::Seals) {
			row.name = data.seals[number].name;
			row.description = data.seals[number].description;
		}
		out.rows.push_back(row);
	}
	return out;
}

std::uint32_t Game::goodsFunds() const {
	const bool points = scripts_.goodsShop && scripts_.goodsShop->kind == script::kBattlePointsKind;
	return points ? goodsHeld_.points : wild_.money;
}

rom::Result<sim::mart::GoodsRefusal> Game::buyGoods(std::uint16_t number, std::uint16_t count) {
	if (!scripts_.goodsShop) {
		return std::unexpected(Error{"no shop of goods is open"});
	}
	return sim::mart::buyGoods(goods_, goodsHeld_, wild_.money, wild_.bag, wildWorld_->itemPockets,
							   static_cast<sim::mart::GoodsKind>(scripts_.goodsShop->kind), number, count);
}

rom::Result<std::vector<std::uint16_t>> Game::shopStock() const {
	if (!scripts_.shop) {
		return std::unexpected(Error{"no mart is open"});
	}
	const script::Shop &shop = *scripts_.shop;
	const auto &lists = shop.byBadges ? badgeMarts_ : martLists_;
	const std::size_t at = shop.byBadges ? static_cast<std::size_t>(std::popcount(wild_.badges)) : shop.list;
	if (at >= lists.size()) {
		return std::unexpected(Error{"328: list " + std::to_string(shop.list) + " is past the ROM's " +
									 std::to_string(lists.size())});
	}
	if (!lists[at]) {
		return std::unexpected(Error{lists[at].error().message});
	}
	return *lists[at];
}

std::span<const std::uint8_t> Game::itemPockets() const { return wildWorld_->itemPockets; }

rom::Result<void> Game::startScript(std::uint16_t number, std::optional<std::uint16_t> reply) {
	if (!scripts_.contexts.empty() || wild_.battle || wild_.doubles) {
		return std::unexpected(Error{"script " + std::to_string(number) + ": another script or a battle is on"});
	}
	if (auto started = world_->startScript(state_, scripts_, files_, number); !started) {
		return std::unexpected(Error{started.error().message});
	}
	scripts_.reply = reply;
	return {};
}

rom::Result<sim::BikeCheck> Game::checkBike() const { return world_->bikeCheck(state_, scripts_); }

rom::Result<void> Game::mountOnRoad() {
	const auto kept = script::flag(scripts_, sim::kKeepBikeFlag);
	if (!kept) {
		return std::unexpected(Error{kept.error().message});
	}
	if (state_.ride != sim::Ride::Walk || (!*kept && !scripts_.slopeRide)) {
		return {};
	}
	script::ScriptState free = scripts_;
	free.slopeRide = false;
	if (auto cleared = script::setFlag(free, sim::kKeepBikeFlag, false); !cleared) {
		return std::unexpected(Error{cleared.error().message});
	}
	auto check = world_->bikeCheck(state_, free);
	if (!check) {
		return std::unexpected(check.error());
	}
	if (*check == sim::BikeCheck::Allowed) {
		state_.ride = sim::Ride::Bike;
		if (scripts_.heldMusic == 0) {
			scripts_.music = script::kBikeMusic;
		}
	}
	return {};
}

rom::Result<void> Game::useBike() {
	sim::FieldState state = state_;
	script::ScriptState scripts = scripts_;
	if (auto used = world_->useBike(state, scripts); !used) {
		return std::unexpected(used.error());
	}
	if (state.ride == sim::Ride::Bike && state_.ride != sim::Ride::Bike) {
		sim::radar::clear(wild_.radar);
	}
	state_ = std::move(state);
	scripts_ = std::move(scripts);
	return {};
}

std::optional<script::Message> Game::bikeRefusal(sim::BikeCheck check) {
	switch (check) {
	case sim::BikeCheck::Allowed:
		return std::nullopt;
	case sim::BikeCheck::CantGetOff:
		return script::Message{kFieldItemBank, kCantGetOffEntry};
	case sim::BikeCheck::Companion:
		return script::Message{kFieldItemBank, kCompanionEntry};
	case sim::BikeCheck::NotHere:
		break;
	}
	return script::Message{kNotNowBank, kNotNowEntry};
}

rom::Result<void> Game::throwAway(std::uint16_t item, std::uint16_t count) {
	if (auto taken = sim::bag::take(wild_.bag, itemPockets(), item, count); !taken) {
		return std::unexpected(Error{"the bag's TRASH: " + taken.error().message});
	}
	return {};
}

rom::Result<void> Game::giveItem(std::uint8_t member, std::uint16_t item) {
	if (member >= wild_.party.size()) {
		return std::unexpected(Error{"GIVE: no party member " + std::to_string(member)});
	}
	sim::bag::Bag bag = wild_.bag;
	if (auto taken = sim::bag::take(bag, itemPockets(), item, 1); !taken) {
		return std::unexpected(Error{"GIVE: " + taken.error().message});
	}
	const std::uint16_t old = wild_.party[member].item;
	if (old != 0) {
		if (auto added = sim::bag::add(bag, itemPockets(), old, 1); !added) {
			return std::unexpected(Error{"GIVE: " + added.error().message});
		}
	}
	wild_.bag = std::move(bag);
	wild_.party[member].item = item;
	sim::mailbox::letterGone(scripts_.letters, wild_.party, member);
	return {};
}

std::array<std::uint8_t, sim::medicine::kMoves> Game::basePp(std::uint8_t member) const {
	std::array<std::uint8_t, sim::medicine::kMoves> out{};
	const auto &moves = wildWorld_->battle.moves;
	for (std::size_t slot = 0; member < wild_.party.size() && slot < out.size(); ++slot) {
		const std::uint16_t move = wild_.party[member].moves[slot];
		out[slot] = move != 0 && move < moves.size() ? moves[move].pp : std::uint8_t{0};
	}
	return out;
}

rom::Result<void> Game::takeItem(std::uint8_t member) {
	if (member >= wild_.party.size() || wild_.party[member].item == 0) {
		return std::unexpected(Error{std::format("TAKE: party member {} holds nothing", member)});
	}
	if (auto added = sim::bag::add(wild_.bag, itemPockets(), wild_.party[member].item, 1); !added) {
		return std::unexpected(Error{"TAKE: " + added.error().message});
	}
	wild_.party[member].item = 0;
	sim::mailbox::letterGone(scripts_.letters, wild_.party, member);
	return {};
}

rom::Result<void> Game::swapMembers(std::uint8_t one, std::uint8_t other) {
	if (one >= wild_.party.size() || other >= wild_.party.size()) {
		return std::unexpected(Error{std::format("SWITCH: members {} and {} of {}", one, other, wild_.party.size())});
	}
	if (wild_.battle || wild_.doubles || wild_.evolving || !wild_.learning.empty() || wild_.levelled != 0) {
		return std::unexpected(Error{"SWITCH: a battle, or what follows it, is on"});
	}
	std::swap(wild_.party[one], wild_.party[other]);
	return {};
}

rom::Result<void> Game::useMedicine(std::uint8_t member, std::uint16_t item, std::uint8_t slot) {
	if (member >= wild_.party.size() || item >= wildWorld_->items.size()) {
		return std::unexpected(Error{"USE: no party member " + std::to_string(member) + " or item " + std::to_string(item)});
	}
	const std::optional<sim::medicine::Effect> effect = sim::medicine::effect(
		wild_.party[member], wildWorld_->items[item], {basePp(member), slot});
	if (!effect) {
		return std::unexpected(Error{"USE: item " + std::to_string(item) + " would have no effect"});
	}
	sim::battle::Battler &b = wild_.party[member];
	const auto *record = sim::form::recordOf(b.species, b.form, wildWorld_->battle.species, formRecords_);
	if (b.effort != effect->effort && record == nullptr) {
		return std::unexpected(Error{std::format("USE: no record of species {} form {}", b.species, b.form)});
	}
	sim::bag::Bag bag = wild_.bag;
	if (auto taken = sim::bag::take(bag, itemPockets(), item, 1); !taken) {
		return std::unexpected(Error{"USE: " + taken.error().message});
	}
	if (!sim::medicine::wholeParty(wildWorld_->items[item])) {
		wild_.bag = std::move(bag);
	}
	b.pp = effect->pp;
	b.ppUps = effect->ppUps;
	b.hp = effect->hp;
	b.status = effect->status;
	befriend(b, effect->friendship);
	if (b.effort != effect->effort) {
		b.effort = effect->effort;
		sim::form::setForm(b, b.form, *record);  // the stats again, the HP up with its maximum
	}
	return {};
}

void Game::befriend(sim::battle::Battler &b, int step) const {
	if (step <= 0) {
		b.friendship = static_cast<std::uint8_t>(b.friendship + step);
		return;
	}
	const auto saved = startSave_ ? std::span<const formats::PartyMember>(startSave_->party)
								  : std::span<const formats::PartyMember>{};
	const std::uint8_t place = state_.zone < wildWorld_->zonePlaces.size() ? wildWorld_->zonePlaces[state_.zone] : 0;
	b.friendship = friendshipAfter(b, static_cast<std::uint8_t>(step), memberOrigin(b, wild_.caught, saved), place,
								   wildWorld_->battle.holds);
}

std::optional<sim::machine::Fit> Game::machineFit(std::uint8_t member, std::uint16_t item) const {
	const std::optional<std::size_t> at = sim::machine::index(item);
	const auto &species = wildWorld_->battle.species;
	if (!at || member >= wild_.party.size() || wild_.party[member].species >= species.size()) {
		return std::nullopt;
	}
	const sim::battle::Battler &b = wild_.party[member];
	return sim::machine::fit(b, species[b.species], *at, wildWorld_->machineMoves[*at]);
}

rom::Result<void> Game::teachMachine(std::uint8_t member, std::uint16_t item, std::uint8_t slot) {
	namespace machine = sim::machine;
	const std::optional<std::size_t> at = machine::index(item);
	if (member >= wild_.party.size() || !at) {
		return std::unexpected(Error{std::format("USE: no party member {} or machine {}", member, item)});
	}
	sim::battle::Battler &b = wild_.party[member];
	const std::uint16_t move = wildWorld_->machineMoves[*at];
	const auto &moves = wildWorld_->battle.moves;
	if (machineFit(member, item) != machine::Fit::Able || move >= moves.size()) {
		return std::unexpected(Error{std::format("USE: member {} cannot learn move {}", member, move)});
	}
	const std::optional<std::uint8_t> free = machine::freeSlot(b);
	const bool replaces = !free && slot < b.moves.size() && !machine::hidden(wildWorld_->machineMoves, b.moves[slot]);
	if (free != slot && !replaces) {
		return std::unexpected(Error{std::format("USE: member {} cannot learn move {} into slot {}", member, move, slot)});
	}
	if (!machine::hidden(wildWorld_->machineMoves, move)) {
		sim::bag::Bag bag = wild_.bag;
		if (auto taken = sim::bag::take(bag, itemPockets(), item, 1); !taken) {
			return std::unexpected(Error{"USE: " + taken.error().message});
		}
		wild_.bag = std::move(bag);
	}
	machine::teach(b, slot, move, moves[move].pp);
	befriend(b, sim::battle::befriended(b.friendship, machine::kTaughtFriendship) - b.friendship);
	return {};
}

rom::Result<void> Game::useRepel(std::uint16_t item) {
	if (!std::ranges::contains(kRepels, item) || item >= wildWorld_->items.size() || wild_.repel != 0) {
		return std::unexpected(Error{"USE: item " + std::to_string(item) + " is not a repel, or a repel still works"});
	}
	const auto held = sim::bag::count(wild_.bag, itemPockets(), item);
	if (!held || *held == 0) {
		return std::unexpected(Error{"USE: the bag has no item " + std::to_string(item)});
	}
	wild_.repel = wildWorld_->items[item].holdParameter;
	return {};
}

rom::Result<void> Game::useRope() {
	sim::bag::Bag bag = wild_.bag;
	if (auto taken = sim::bag::take(bag, itemPockets(), kEscapeRope, 1); !taken) {
		return std::unexpected(Error{"USE: " + taken.error().message});
	}
	if (auto used = use(sim::PartyUse::EscapeRope, 0); !used) {
		return used;
	}
	wild_.bag = std::move(bag);
	return {};
}

std::optional<script::Message> Game::ropeRefusal(sim::UseCheck check) {
	switch (check) {
	case sim::UseCheck::Allowed: return std::nullopt;
	case sim::UseCheck::Companion: return script::Message{kFieldItemBank, kCompanionEntry};
	case sim::UseCheck::NotHere:
	case sim::UseCheck::NoBadge: break;
	}
	return script::Message{kNotNowBank, kNotNowEntry};
}

bool Game::idle() const {
	return !wild_.battle && !wild_.doubles && scripts_.contexts.empty() && state_.motion == sim::Motion::Stand &&
		   state_.mud == 0 && state_.scripted.empty() && !sim::passing(state_) && !wild_.cast &&
		   wild_.radar.shaking == 0;
}

rom::Result<void> Game::pressItem() {
	const bool still = idle() && !scripts_.message;
	auto ignored = script::flag(scripts_, kItemOffFlag);
	if (!ignored) {
		return std::unexpected(Error{ignored.error().message});
	}
	if (!still || *ignored || state_.zone == kNoItemZone) {
		return {};
	}
	std::optional<script::Message> refused;
	if (state_.registered == kNothing) {
		refused = script::Message{kFieldItemBank, kRegisterEntry};
	} else if (state_.registered == kBicycle) {
		auto check = checkBike();
		if (!check) {
			return std::unexpected(check.error());
		}
		refused = bikeRefusal(*check);
		if (!refused) {
			return useBike();
		}
	} else if (const auto rod = sim::fishing::rodOf(state_.registered)) {
		auto check = checkRod();
		if (!check) {
			return std::unexpected(check.error());
		}
		refused = rodRefusal(*check);
		if (!refused) {
			return useRod(*rod);
		}
	} else if (state_.registered == sim::wild::kPokeRadar) {
		auto check = checkRadar();
		if (!check) {
			return std::unexpected(check.error());
		}
		refused = rodRefusal(*check);
		if (!refused) {
			return useRadar();
		}
	} else {
		return {};
	}
	return note(*refused);
}

rom::Result<void> Game::note(const script::Message &message) {
	scripts_.message = message;
	scripts_.windowOpen = true;
	scripts_.fieldNote = true;
	scripts_.buffers[0] = script::Text::PlayerName;  // the professor's line names the player
	auto shown = boxFor(scripts_, box_);
	if (!shown) {
		scripts_.message.reset();
		scripts_.windowOpen = scripts_.fieldNote = false;
		return std::unexpected(shown.error());
	}
	box_ = std::move(*shown);
	return {};
}

rom::Result<sim::UseCheck> Game::checkUse(sim::PartyUse use) const {
	return world_->check(state_, scripts_, partyOf(wild_), use);
}

rom::Result<std::vector<sim::Location>> Game::flyTowns() const { return world_->flyTowns(scripts_); }

rom::Result<void> Game::use(sim::PartyUse use, std::uint8_t slot, std::optional<sim::Location> to) {
	if (use == sim::PartyUse::Teleport) {
		auto respawn = sim::wild::respawnOf(wild_, *wildWorld_);
		if (!respawn) {
			return std::unexpected(respawn.error());
		}
		to = sim::Location{respawn->outsideZone, respawn->outsideX, respawn->outsideZ, sim::Facing::Down};
	}
	sim::FieldState state = state_;
	script::ScriptState scripts = scripts_;
	if (auto used = world_->use(state, scripts, files_, partyOf(wild_), use, slot, to); !used) {
		return std::unexpected(used.error());
	}
	journalMove(use, to ? to->zone : state_.zone, scripts);
	state_ = std::move(state);
	scripts_ = std::move(scripts);
	return {};
}

void Game::saveFinished(std::optional<std::vector<std::uint8_t>> written) {
	scripts_.saveAsked = false;
	scripts_.saveWritten = written.has_value();
	if (written) {
		saveFile_ = std::move(*written);
	}
}

}  // namespace pt::apps
