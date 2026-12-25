// The field menus' party and bag: what they show of the game, and using, giving and throwing items.

#include "apps/field_menu.h"

#include "apps/battle_screen.h"
#include "apps/menu_draw.h"
#include "apps/party_screen.h"
#include "apps/pointing.h"
#include "sim/battle/party.h"
#include "sim/eggs.h"
#include "assets/battle_art.h"
#include "formats/encounters.h"
#include "formats/species.h"

#include <algorithm>
#include <bit>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace pt::apps {

namespace {

// The bag's and the party screen's YES/NO window, at tile (23, 13) (pocket_screen_menu.h): its row under the mouse.
std::optional<std::size_t> yesNoRow(const input::Pointer &pointer) {
	return pointing::rowAt(pointer, (kTrashYesNoColumn - 1) * kTilePixels, (kTrashYesNoRow - 1) * kTilePixels,
						   (kTrashYesNoWidth + 2) * kTilePixels, 2);
}


// The repels' messages in bank 7 (field-menus.md, Repel): used, and refused while one works.
constexpr std::uint16_t kFieldItemBank = 7, kRepelUsedEntry = 61, kRepelWorksEntry = 62;
// The professor's "not now" (bank 213 entry 36), as play's field items give it.
constexpr std::uint16_t kNotNowBank = 213, kNotNowEntry = 36;

using rom::Error;
using rom::Result;

}  // namespace

void FieldMenus::answerUse(sim::UseCheck check) {
	if (check != sim::UseCheck::Allowed) {
		return;
	}
	memberMenu_.reset();
	partyCursor_.reset();
	open_.reset();
}

void FieldMenus::openItemMenu(const Game &game, std::uint16_t item) {
	if (!itemMenuArt_) {
		// Art the ROM refuses leaves the bag without its menu, as an item with no record does.
		auto art = readItemMenuArt(*tree_, pocketArt_.colors, pocketArt_.font.glyphs.size());
		if (!art) {
			return;
		}
		itemMenuArt_ = std::move(*art);
	}
	const std::vector<formats::item::Item> &records = itemMenuArt_->records;
	if (item >= records.size()) {
		return;
	}
	const bool riding = game.state().ride == sim::Ride::Bike;
	itemMenu_ = ItemMenu{item,
						 itemChoices(records[item], static_cast<formats::Pocket>(pockets_->at.pocket), item,
									 game.registered(), riding),
						 0, {}};
}

void FieldMenus::stepItemMenuInBag(const input::Actions &pressed) {
	const std::optional<ItemChoice> chosen = stepItemMenu(*itemMenu_, pointedItemMenu(*itemMenu_, pressed, pointer_));
	sounds_.insert(sounds_.end(), itemMenu_->sounds.begin(), itemMenu_->sounds.end());
	if (!chosen) {
		return;
	}
	const std::uint16_t item = itemMenu_->item;
	const ItemMenu chosenMenu = *itemMenu_;
	itemMenu_.reset();
	const bool medicine = item < itemMenuArt_->records.size() && (sim::medicine::played(itemMenuArt_->records[item]) ||
																  sim::medicine::evolves(itemMenuArt_->records[item]) ||
																  sim::medicine::raisesLevel(itemMenuArt_->records[item]));
	if (*chosen == ItemChoice::Use && medicine) {
		openMedicine(item);
	} else if (*chosen == ItemChoice::Use && sim::machine::index(item)) {
		startTeach(item, machines_[*sim::machine::index(item)]);
	} else if (*chosen == ItemChoice::Use || *chosen == ItemChoice::Walk) {
		itemUse_ = item;
		usedItem_ = item;
	} else if (*chosen == ItemChoice::Register || *chosen == ItemChoice::Deselect) {
		register_ = *chosen == ItemChoice::Register ? item : std::uint16_t{0};
	} else if (*chosen == ItemChoice::Give) {
		openGive(item);
	} else if (*chosen == ItemChoice::Trash) {
		const auto &slots = bag_[pockets_->at.pocket];
		const auto slot = std::find_if(slots.begin(), slots.end(), [&](const formats::ItemSlot &s) { return s.item == item; });
		if (slot != slots.end()) {
			trash_ = openTrash(*itemMenuArt_, item, slot->count, letterFrames_);
			if (trash_->stage == TrashStage::Opening) {
				itemMenu_ = chosenMenu;  // shown until the counter
			}
		}
	}
	// CHECK TAG, CHECK and OPEN go back to the list: not done (pocket-screen.md, The item menu).
}

void FieldMenus::openGive(std::uint16_t item) {
	if (!giveArt_) {
		auto art = readGiveArt(*tree_, pocketArt_.font.glyphs.size());
		if (!art) {
			return;  // the bag stays, as for a choice not done
		}
		giveArt_ = std::move(*art);
	}
	const bool mail = item < itemMenuArt_->records.size() &&
					  itemMenuArt_->records[item].pocket() == static_cast<std::uint8_t>(formats::Pocket::mail);
	if (mail) {
		return;  // giving Mail opens the mail writer: not done
	}
	give_ = Give{};
	give_->item = item;
	partyCursor_ = 0;
	partyFrames_ = 0;
}

void FieldMenus::openMedicine(std::uint16_t item) {
	if (!medicineArt_) {
		auto art = readMedicineArt(*tree_, pocketArt_.font.glyphs.size());
		if (!art) {
			return;  // the bag stays, as for a choice not done
		}
		medicineArt_ = std::move(*art);
	}
	medicine_ = Medicine{};
	medicine_->item = item;
	partyCursor_ = 0;
	partyFrames_ = 0;
}

void FieldMenus::startTeach(std::uint16_t item, std::uint16_t move) {
	if (!machineArt_) {
		auto art = readMachineArt(*tree_, pocketArt_.font.glyphs.size());
		if (!art) {
			return;  // the bag stays, as for a choice not done
		}
		machineArt_ = std::move(*art);
	}
	const auto name = move < moveNames_.size() ? characters(moveNames_[move]) : std::vector<std::uint16_t>{};
	teach_ = openTeach(*machineArt_, item, move, sim::machine::hidden(machines_, move), name, letterFrames_);
}

// Member `member`, `b`, as the machines' screens need it.
TeachPick FieldMenus::teachPick(const sim::battle::Battler &b, std::uint8_t member) const {
	TeachPick picked;
	picked.member = member;
	picked.free = sim::machine::freeSlot(b);
	picked.egg = b.egg;
	if (member < teachFits_.size() && teachFits_[member]) {
		picked.fit = *teachFits_[member];
	}
	if (member < members_.size() && members_[member]) {
		picked.name = members_[member]->name;
	}
	for (std::size_t n = 0; n < picked.knownNames.size(); ++n) {
		const std::uint16_t move = b.moves[n];
		picked.knownNames[n] = move < moveNames_.size() ? characters(moveNames_[move]) : std::vector<std::uint16_t>{};
		picked.knownHidden[n] = sim::machine::hidden(machines_, move);
	}
	return picked;
}

// The bag's questions, then the party screen's pick and the answer (field-menus.md, TMs and HMs).
void FieldMenus::stepTeachInMenus(const std::vector<sim::battle::Battler> &party, const input::Actions &pressed) {
	std::optional<TeachEnd> end;
	if (teach_->stage == TeachStage::Choosing) {
		++partyFrames_;
		const auto [back, pick] = stepPartyCursor(party.size(), pressed);
		const std::uint8_t member = *partyCursor_;
		if (back) {
			end = TeachEnd::Back;
		} else if (pick && member < party.size()) {
			end = pickForTeach(*teach_, *machineArt_, teachPick(party[member], member), letterFrames_);
		}
	} else {
		if (teach_->stage > TeachStage::Choosing) {
			++partyFrames_;
		}
		// The mouse: YES/NO while it is open, the moves' list at the top right while picking, else a click goes on.
		const int listWidth = rightWindowWidth(kContestMenuColumns);
		const input::Actions keys =
			teach_->stage == TeachStage::Asking || teach_->asking
				? pointing::pickRow(teach_->cursor, yesNoRow(pointer_), pressed, pointer_)
			: teach_->stage == TeachStage::Picking
				? pointing::pickRow(teach_->row,
									pointing::rowAt(pointer_, pointing::kWidth - listWidth, 0, listWidth, kForgetRows),
									pressed, pointer_)
				: pointing::goesOn(pressed, pointer_);
		end = stepTeach(*teach_, *machineArt_, keys, letterFrames_);
	}
	sounds_.insert(sounds_.end(), teach_->sounds.begin(), teach_->sounds.end());
	teach_->sounds.clear();
	if (end == TeachEnd::Choose) {
		partyCursor_ = 0;
		partyFrames_ = 0;
	} else if (end == TeachEnd::Taught && medicine_) {
		medicine_->level->slot = teach_->slot;
	} else if (end == TeachEnd::Back && medicine_) {
		// The answer to a level's fifth move: play writes it, and answerLevel goes on.
		medicineUsed_ = MedicineUsed{.kind = MedicineUsed::Kind::LevelMove, .member = medicine_->member,
									 .place = *medicine_->level->waits, .answer = medicine_->level->slot};
		teach_.reset();
	} else if (end == TeachEnd::Taught) {
		taught_ = Taught{teach_->member, teach_->slot, teach_->item};
	} else if (end == TeachEnd::Back) {
		teach_.reset();
		partyCursor_.reset();
	}
}

// The item's effect on `member` starts, or its refusal.
void FieldMenus::giveMedicine(const sim::battle::Battler &before, std::uint8_t member) {
	const formats::item::Item &record = itemMenuArt_->records[medicine_->item];
	const sim::medicine::MovePp moves{member < fullPps_.size() ? fullPps_[member] : decltype(sim::medicine::MovePp::full){},
									  medicine_->row};
	const bool shown = member < members_.size() && members_[member];
	pickForMedicine(*medicine_, *medicineArt_, record, member, before, sim::medicine::effect(before, record, moves),
					shown ? members_[member]->name : std::vector<std::uint16_t>{}, letterFrames_);
}

// Sacred Ash: each fainted member in order, none picked; A or B on an answer goes on to the next, and after the last
// one Ash leaves the bag. With none fainted it has no effect.
std::optional<MedicineEnd> FieldMenus::stepAsh(const std::vector<sim::battle::Battler> &party,
											   const input::Actions &pressed) {
	const auto fainted = [&] {
		std::uint8_t at = medicine_->next;
		while (at < party.size() && (party[at].hp > 0 || party[at].egg)) {
			++at;
		}
		return at;
	};
	if (medicine_->stage == MedicineStage::Choosing) {
		const std::uint8_t first = fainted();
		const std::uint8_t member = first < party.size() ? first : std::uint8_t{0};
		partyCursor_ = member;
		medicine_->next = static_cast<std::uint8_t>(member + 1);
		giveMedicine(party[member], member);
		return std::nullopt;
	}
	const bool revived = medicine_->stage == MedicineStage::Answer;
	const auto end = stepMedicine(*medicine_, *medicineArt_, pressed, letterFrames_);
	if (end != MedicineEnd::Back || !revived) {
		return end;
	}
	const std::uint8_t member = fainted();
	if (member < party.size()) {
		partyCursor_ = member;
		medicine_->next = static_cast<std::uint8_t>(member + 1);
		giveMedicine(party[member], member);
		medicine_->frames = kAshFrames;
	} else {
		usedUp_ = medicine_->item;
	}
	medicine_->sounds.push_back(kPocketChoiceSound);
	return member < party.size() ? std::nullopt : end;
}

void FieldMenus::stepMedicineInParty(const std::vector<sim::battle::Battler> &party, const input::Actions &pressed) {
	++partyFrames_;
	std::optional<MedicineEnd> end;
	const formats::item::Item &record = itemMenuArt_->records[medicine_->item];
	if (sim::medicine::wholeParty(record)) {
		if (!party.empty()) {
			end = stepAsh(party, pointing::goesOn(pressed, pointer_));
		}
	} else if (medicine_->stage == MedicineStage::Choosing) {
		const auto [back, pick] = stepPartyCursor(party.size(), pressed);
		const std::uint8_t member = *partyCursor_;
		if (back) {
			end = MedicineEnd::Back;
		} else if (pick && sim::medicine::picksMove(record) && !party[member].egg) {
			std::array<std::vector<std::uint16_t>, sim::medicine::kMoves> names;
			for (std::size_t slot = 0; slot < names.size(); ++slot) {
				const std::uint16_t move = party[member].moves[slot];
				names[slot] = move != 0 && move < moveNames_.size() ? characters(moveNames_[move]) : std::vector<std::uint16_t>{};
			}
			askMove(*medicine_, *medicineArt_, member,
					member < members_.size() && members_[member] ? members_[member]->name : std::vector<std::uint16_t>{},
					std::move(names), letterFrames_);
		} else if (pick && member < members_.size() && members_[member] && members_[member]->able.value_or(false)) {
			// The item is used at once; the scene has the frame, and the bag comes after it.
			medicineUsed_ = MedicineUsed{.kind = MedicineUsed::Kind::Evolution, .member = member, .item = medicine_->item};
			medicine_->sounds = {kPocketChoiceSound};
			end = MedicineEnd::Back;
		} else if (pick && sim::medicine::raisesLevel(record) && !party[member].egg &&
				   party[member].level < sim::battle::kTopLevel) {
			// Play gives the level, and answerLevel goes on.
			medicine_->member = member;
			medicine_->level = MedicineLevel{.before = levelStatsOf(party[member])};
			medicine_->stage = MedicineStage::Asking;
			medicineUsed_ = MedicineUsed{.kind = MedicineUsed::Kind::Level, .member = member, .item = medicine_->item};
			medicine_->sounds = {kPocketChoiceSound};
		} else if (pick) {
			giveMedicine(party[member], member);
		}
	} else if (medicine_->stage == MedicineStage::Picking) {
		const int width = rightWindowWidth(kContestMenuColumns);
		const auto known = static_cast<std::size_t>(std::ranges::count_if(
			medicine_->moves, [](const std::vector<std::uint16_t> &name) { return !name.empty(); }));
		const auto row = pointing::rowAt(pointer_, pointing::kWidth - width, 0, width, known);
		const auto picked =
			stepMedicine(*medicine_, *medicineArt_, pointing::pickRow(medicine_->row, row, pressed, pointer_), letterFrames_);
		if (picked && *picked == MedicineEnd::Picked) {
			giveMedicine(party[medicine_->member], medicine_->member);
		} else {
			end = picked;
		}
	} else {
		end = stepMedicine(*medicine_, *medicineArt_, pointing::goesOn(pressed, pointer_), letterFrames_);
	}
	sounds_.insert(sounds_.end(), medicine_->sounds.begin(), medicine_->sounds.end());
	medicine_->sounds.clear();
	if (!end) {
		return;
	}
	if (*end == MedicineEnd::Used) {
		medicineUsed_ = MedicineUsed{.member = medicine_->member, .item = medicine_->item, .slot = medicine_->row};
	} else if (*end == MedicineEnd::Asks || *end == MedicineEnd::LevelDone) {
		levelGoesOn(end, party[medicine_->member]);
	} else if (*end == MedicineEnd::Back) {
		medicine_.reset();
		partyCursor_.reset();
	}
}

void FieldMenus::answerLevel(const sim::battle::Battler &after, const rom::Result<LevelMoves> &moves) {
	if (!medicine_ || !medicine_->level) {
		return;
	}
	if (!moves) {
		medicine_.reset();  // back to the bag
		partyCursor_.reset();
		return;
	}
	MedicineLevel level = *medicine_->level;
	const bool first = level.level == 0;
	level.level = after.level;
	level.after = levelStatsOf(after);
	level.learnt.clear();
	for (const std::uint16_t move : moves->learnt) {
		level.learnt.push_back(move < moveNames_.size() ? characters(moveNames_[move]) : std::vector<std::uint16_t>{});
	}
	level.waits = moves->waits;
	level.asked = moves->move;
	level.slot.reset();
	if (first) {
		const std::uint8_t member = medicine_->member;
		const bool shown = member < members_.size() && members_[member];
		startLevel(*medicine_, *medicineArt_, member, shown ? members_[member]->name : std::vector<std::uint16_t>{},
				   std::move(level), letterFrames_);
		return;
	}
	medicine_->level = std::move(level);
	levelGoesOn(nextLevelMove(*medicine_, *medicineArt_, letterFrames_), after);
}

// After the moves told: the question about a fifth one, by the machines' screens, or the level's end and the bag.
void FieldMenus::levelGoesOn(std::optional<MedicineEnd> end, const sim::battle::Battler &b) {
	const std::uint8_t member = medicine_->member;
	if (end == MedicineEnd::Asks) {
		startTeach(medicine_->item, medicine_->level->asked);
		if (teach_) {
			TeachPick pick = teachPick(b, member);
			pick.fit = sim::machine::Fit::Able;
			(void)pickForTeach(*teach_, *machineArt_, std::move(pick), letterFrames_);
			teach_->sounds.clear();  // the press before it has played its own
			return;
		}
		// Without the machines' art nothing asks: the move is given up.
		medicineUsed_ = MedicineUsed{.kind = MedicineUsed::Kind::LevelMove, .member = member, .place = *medicine_->level->waits};
	} else if (end == MedicineEnd::LevelDone) {
		medicineUsed_ = MedicineUsed{.kind = MedicineUsed::Kind::LevelEnd, .member = member};
		medicine_.reset();
		partyCursor_.reset();
	}
}

std::pair<bool, bool> FieldMenus::stepPartyCursor(std::size_t members, const input::Actions &given) {
	using input::Action;
	const auto stops = static_cast<std::uint8_t>(std::min<std::size_t>(members, 6) + 1);
	std::uint8_t &cursor = *partyCursor_;
	const std::uint8_t before = cursor;
	const input::Actions pressed = pointedParty(cursor, members, given, pointer_);
	if (input::has(pressed, Action::Up) || input::has(pressed, Action::Left)) {
		cursor = static_cast<std::uint8_t>((cursor + stops - 1) % stops);
	}
	if (input::has(pressed, Action::Down) || input::has(pressed, Action::Right)) {
		cursor = static_cast<std::uint8_t>((cursor + 1) % stops);
	}
	const bool back = input::has(pressed, Action::Cancel) || (input::has(pressed, Action::Confirm) && cursor + 1 == stops);
	if (cursor != before || back) {
		sounds_.push_back(kChoiceSound);
	}
	return {back, input::has(pressed, Action::Confirm) && cursor < members};
}

void FieldMenus::stepGiveInParty(const std::vector<sim::battle::Battler> &party, const input::Actions &pressed) {
	++partyFrames_;
	std::optional<GiveEnd> end;
	if (give_->stage == GiveStage::Choosing) {
		const auto [back, pick] = stepPartyCursor(party.size(), pressed);
		const std::uint8_t member = *partyCursor_;
		const bool shown = member < members_.size() && members_[member];
		if (back) {
			end = GiveEnd::Back;
		} else if (pick && party[member].egg) {
			sounds_.push_back(kBuzzerSound);
		} else if (pick) {
			end = pickForGive(*give_, *giveArt_, *itemMenuArt_, member, party[member].item,
							  shown && members_[member]->held == HeldMark::Mail,
							  shown ? members_[member]->name : std::vector<std::uint16_t>{}, letterFrames_);
		}
	} else {
		const input::Actions keys = give_->stage == GiveStage::Switching
										? pointing::pickRow(give_->cursor, yesNoRow(pointer_), pressed, pointer_)
										: pointing::goesOn(pressed, pointer_);
		end = stepGive(*give_, *giveArt_, *itemMenuArt_, keys, letterFrames_);
	}
	sounds_.insert(sounds_.end(), give_->sounds.begin(), give_->sounds.end());
	give_->sounds.clear();
	if (end == GiveEnd::Given) {
		given_ = {give_->member, give_->item};
	} else if (end == GiveEnd::Back) {
		give_.reset();
		partyCursor_.reset();
	}
}

void FieldMenus::stepTrashInBag(const input::Actions &pressed) {
	const std::optional<TrashEnd> end =
		stepTrash(*trash_, *itemMenuArt_, pointedTrash(*trash_, pressed, pointer_), letterFrames_);
	sounds_.insert(sounds_.end(), trash_->sounds.begin(), trash_->sounds.end());
	if (trash_->stage != TrashStage::Opening) {
		itemMenu_.reset();
	}
	if (end == TrashEnd::Throw) {
		thrown_ = {trash_->item, trash_->count};
	} else if (end == TrashEnd::Back) {
		trash_.reset();
	}
}

std::optional<formats::Message> FieldMenus::messageOf(std::pair<std::uint16_t, std::uint16_t> at) const {
	auto file = tree_->member("msgdata/pl_msg.narc", at.first);
	auto bank = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(rom::Error{});
	if (!bank || at.second >= bank->size()) {
		return std::nullopt;
	}
	return (*bank)[at.second];
}

void FieldMenus::answerItemUse(bool allowed, std::optional<std::pair<std::uint16_t, std::uint16_t>> refusal,
							   bool quiet) {
	if (!pockets_ || !usedItem_) {
		return;
	}
	if (!allowed) {
		if (auto message = refusal ? messageOf(*refusal) : std::nullopt) {
			bagMessage_ = BagMessage{std::move(*message), {}, quiet, std::nullopt};
		}
		usedItem_.reset();
		return;
	}
	usedItem_.reset();
	pocketMemory_ = pockets_->at;
	pockets_.reset();
	open_.reset();
}

void FieldMenus::answerRepel(bool used) {
	if (!pockets_ || !usedItem_) {
		return;
	}
	const std::uint16_t item = *std::exchange(usedItem_, std::nullopt);
	if (auto message = messageOf({kFieldItemBank, used ? kRepelUsedEntry : kRepelWorksEntry})) {
		std::vector<std::uint16_t> name;
		if (item < pocketArt_.names.size()) {
			name = characters(pocketArt_.names[item]);
		}
		bagMessage_ = BagMessage{std::move(*message), std::move(name), true, used ? std::optional(item) : std::nullopt};
	}
	if (used) {
		sounds_.push_back(kRepelSound);
	}
}

// 376 opens the bag on its Items pocket (MulchBag) or its Berries pocket (BerryBag) alone; B or CLOSE BAG closes it
// with 0 (pocket-screen.md, Picking for a script).
void FieldMenus::openBagPick(const Game &game) {
	using script::Screen;
	const auto screen = game.scripts().screen;
	const bool asked = screen == Screen::MulchBag || screen == Screen::BerryBag;
	if (!asked) {
		if (bagPick_) {
			pockets_.reset();  // a state loaded without 376's screen closes it
			bagPick_.reset();
		}
		return;
	}
	if (bagPick_ || bagPicked_ || pockets_) {
		return;
	}
	PocketScreen opened = openPocketScreen(pocketMemory_, bag_);
	opened.at.pocket = static_cast<std::uint8_t>(screen == Screen::MulchBag ? formats::Pocket::items : formats::Pocket::berries);
	opened.onePocket = true;
	pockets_ = std::move(opened);
	bagPick_ = screen;
}

// A mulch (items 95-98) is taken from the Items pocket, any berry from the Berries pocket; another item shows the
// field's "not now" message and the bag stays open.
void FieldMenus::pickInBag(std::uint16_t item) {
	constexpr std::uint16_t kFirstMulch = 95, kLastMulch = 98;
	if (bagPick_ == script::Screen::MulchBag && (item < kFirstMulch || item > kLastMulch)) {
		if (auto message = messageOf({kNotNowBank, kNotNowEntry})) {
			bagMessage_ = BagMessage{std::move(*message), {}, false, std::nullopt};
		}
		return;
	}
	bagPicked_ = item;
	pockets_->closed = true;
}

rom::Result<void> FieldMenus::flyFrom(const Game &game, std::uint8_t slot) {
	auto map = openTownMap(mapData_, game.state(), game.scripts());
	auto towns = map ? game.flyTowns() : std::unexpected(map.error());
	if (!towns) {
		return std::unexpected(towns.error());
	}
	memberMenu_.reset();
	townMap_ = *map;
	flier_ = slot;
	flyTowns_ = std::move(*towns);
	return {};
}

// What the menus show of the party and the bag, and the options' text speed, as the game has them now.
void FieldMenus::takeParty(const Game &game) {
	members_.assign(6, std::nullopt);
	const auto &party = game.wild().party;
	for (std::size_t n = 0; n < std::min<std::size_t>(party.size(), 6); ++n) {
		const sim::battle::Battler &b = party[n];
		std::vector<std::uint16_t> name;
		for (const std::uint16_t code : b.nickname) {
			if (code == 0xFFFF || code == 0) {
				break;
			}
			name.push_back(code);
		}
		if (name.empty() && b.species < species_.size()) {
			name = characters(species_[b.species]);
		}
		const std::span<const std::uint8_t> pockets = game.itemPockets();
		const bool mail = b.item < pockets.size() && pockets[b.item] == static_cast<std::uint8_t>(formats::Pocket::mail);
		members_[n] = PartyMemberShown{std::move(name), data_ != nullptr ? isFemale(b, *data_) : std::nullopt, b.level, b.hp,
									   b.maxHp, b.species,
									   b.item == 0 ? HeldMark::None : mail ? HeldMark::Mail : HeldMark::Item};
	}
	if (const auto &contest = game.scripts().contestPick; contest && !contest->dayCare && picking_) {
		// 404's terms (field-menus.md, The contest's pick): the ribbons are section C's word (kRibbonWords' third).
		const formats::Save *saved = game.startSave();
		std::span<const formats::PartyMember> savedParty;
		if (saved != nullptr) {
			savedParty = saved->party;
		}
		const auto ribbons = partyRibbonWords(party, savedParty, game.scripts().ribbonsKept);
		constexpr std::size_t kContestWord = 2;
		for (std::size_t n = 0; n < std::min<std::size_t>(party.size(), 6); ++n) {
			const script::ContestEntrant entrant{sim::battle::able(party[n]), party[n].moves, ribbons[n][kContestWord]};
			members_[n]->able = script::mayEnter(*contest, entrant);
		}
	}
	bag_ = game.wild().bag;
	fullPps_.clear();
	for (std::size_t n = 0; n < party.size(); ++n) {
		fullPps_.push_back(game.fullPp(static_cast<std::uint8_t>(n)));
	}
	machines_ = game.machineMoves();
	teachFits_.assign(members_.size(), std::nullopt);
	for (std::size_t n = 0; teach_ && n < std::min(party.size(), teachFits_.size()); ++n) {
		teachFits_[n] = game.machineFit(static_cast<std::uint8_t>(n), teach_->item);
	}
	for (std::size_t n = 0; medicine_ && itemMenuArt_ && n < std::min(party.size(), members_.size()); ++n) {
		if (members_[n] && medicine_->item < itemMenuArt_->records.size() &&
			sim::medicine::evolves(itemMenuArt_->records[medicine_->item])) {
			members_[n]->able = game.evolvesWith(static_cast<std::uint8_t>(n), medicine_->item);
		}
	}
	letterFrames_ = sim::options::letterFrames(sim::options::fromWord(game.scripts().options).at(sim::options::Row::TextSpeed));
	for (std::size_t n = 0; team_ && n < std::min<std::size_t>(party.size(), members_.size()); ++n) {
		if (members_[n]) {
			members_[n]->able = teamPickable(party[n], team_->ask, game.frontierBanned());
		}
	}
	if (picking_ && !game.scripts().partyScreen) {
		// A state loaded without 677's screen closes it.
		partyCursor_.reset();
		picking_ = false;
		contestMenu_.reset();
	}
}

// The bag and its messages and windows, then the party's menus, take the frame while open.
bool FieldMenus::stepPartyAndBag(const Game &game, const input::Actions &pressed) {
	const auto &party = game.wild().party;
	if (stepTeam(game, pressed)) {
		return true;
	}
	if (pockets_ && bagMessage_) {
		if (input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Cancel) ||
			(pointer_.clicked && pointer_.at)) {
			if (!bagMessage_->quiet) {
				sounds_.push_back(kPocketChoiceSound);
			}
			usedUp_ = bagMessage_->used;
			bagMessage_.reset();
		}
		return true;
	}
	if (pockets_ && teach_) {
		stepTeachInMenus(party, pressed);
		return true;
	}
	if (pockets_ && give_) {
		stepGiveInParty(party, pressed);
		return true;
	}
	if (pockets_ && medicine_) {
		stepMedicineInParty(party, pressed);
		return true;
	}
	if (pockets_ && trash_) {
		stepTrashInBag(pressed);
		return true;
	}
	if (pockets_ && itemMenu_) {
		stepItemMenuInBag(pressed);
		return true;
	}
	if (pockets_) {
		const input::Actions keys = pointedPocket(*pockets_, bag_, pressed, pointer_);
		sounds_.insert(sounds_.end(), pockets_->sounds.begin(), pockets_->sounds.end());  // the mouse's walk
		const std::optional<std::uint16_t> item = stepPocketScreen(*pockets_, bag_, keys);
		sounds_.insert(sounds_.end(), pockets_->sounds.begin(), pockets_->sounds.end());
		if (item && bagPick_) {
			pickInBag(*item);
		} else if (item) {
			openItemMenu(game, *item);
		}
		if (pockets_ && pockets_->closed) {
			pocketMemory_ = pockets_->at;
			pockets_.reset();
			fieldBack_ = !bagPick_;
			bagPicked_ = bagPick_ ? std::optional(bagPicked_.value_or(0)) : std::nullopt;
			bagPick_.reset();
		}
		return true;
	}
	if (memberMenu_) {
		using input::Action;
		MemberMenu &m = *memberMenu_;
		++partyFrames_;
		const auto rows = static_cast<std::uint8_t>(m.uses.size() + 1);
		const std::uint8_t before = m.cursor;
		// The mouse: the menu's window at the picture's bottom right, a row 16 high from 8 under its top.
		const int top = pointing::kHeight - static_cast<int>(2 * rows + 2) * 8 + 8;
		const int left = pointing::kWidth - static_cast<int>(kMemberMenuColumns + 2) * 8;
		input::Actions keys = pressed;
		for (std::uint8_t k = 0; k < rows; ++k) {
			if (pointing::clickedIn({left, top + 16 * k, pointing::kWidth - left, 16}, pointer_)) {
				m.cursor = k;
				keys = pointing::with(keys, Action::Confirm);
			}
		}
		if (input::has(keys, Action::Up)) {
			m.cursor = static_cast<std::uint8_t>((m.cursor + rows - 1) % rows);
		}
		if (input::has(keys, Action::Down)) {
			m.cursor = static_cast<std::uint8_t>((m.cursor + 1) % rows);
		}
		const bool confirm = input::has(keys, Action::Confirm);
		if (m.cursor != before || input::has(keys, Action::Cancel) || confirm) {
			sounds_.push_back(kChoiceSound);
		}
		if (input::has(keys, Action::Cancel) || (confirm && m.cursor + 1 == rows)) {
			memberMenu_.reset();
		} else if (confirm) {
			picked_ = {m.uses[m.cursor].first, m.member};
		}
		return true;
	}
	if (contestMenu_) {
		++partyFrames_;
		bool moved = false;
		// The mouse: the menu's window at the picture's bottom right.
		const std::size_t rows = contestItems(contestMenu_->able).size();
		const int width = rightWindowWidth(kContestMenuColumns), height = static_cast<int>(2 * rows + 2) * kTilePixels;
		const std::uint8_t before = contestMenu_->cursor;
		const input::Actions keys = pointing::pickRow(
			contestMenu_->cursor,
			pointing::rowAt(pointer_, pointing::kWidth - width, pointing::kHeight - height, width, rows), pressed, pointer_);
		const std::optional<ContestItem> item = stepContestMenu(*contestMenu_, keys, moved);
		moved = moved || contestMenu_->cursor != before;
		if (moved || item) {
			sounds_.push_back(kChoiceSound);
		}
		if (item == ContestItem::Cancel) {
			contestMenu_.reset();  // back to the members, the cursor kept
		} else if (item) {
			// ENTER and SUMMARY both close the screen with the member; 405 tells them apart.
			partyPick_ = contestMenu_->member;
			partySummary_ = item == ContestItem::Summary;
			contestMenu_.reset();
			partyCursor_.reset();
			picking_ = false;
		}
		return true;
	}
	if (partyCursor_) {
		++partyFrames_;
		const auto [back, pick] = stepPartyCursor(party.size(), pressed);
		const std::uint8_t cursor = *partyCursor_;
		const auto &asked = game.scripts().contestPick;
		if (picking_ && pick && cursor < members_.size() && members_[cursor] && members_[cursor]->able) {
			contestMenu_ = ContestMenu{cursor, *members_[cursor]->able, 0};
			sounds_.push_back(kChoiceSound);
		} else if (picking_ && pick && asked && asked->dayCare && cursor < party.size()) {
			contestMenu_ = ContestMenu{cursor, !party[cursor].egg, 0, true};  // no refusal first (O214)
			sounds_.push_back(kChoiceSound);
		} else if (picking_ && (back || pick)) {
			partyPick_ = pick ? std::optional<std::uint8_t>(cursor) : std::nullopt;
			partyCursor_.reset();
			picking_ = false;
		} else if (back) {
			partyCursor_.reset();
			fieldBack_ = true;
		} else if (pick) {
			memberMenu_ = memberMenuOf(cursor, party[cursor]);
			sounds_.push_back(kChoiceSound);
		}
		return true;
	}
	return false;
}

}  // namespace pt::apps
