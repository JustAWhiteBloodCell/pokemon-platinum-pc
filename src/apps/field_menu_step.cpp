// FieldMenus::step and its phases, and the scenes the game opens over the field.

#include "apps/field_menu.h"

#include "apps/battle_screen.h"
#include "apps/menu_draw.h"
#include "apps/naming_screen.h"
#include "script/interview.h"
#include "sim/eggs.h"
#include "assets/battle_art.h"
#include "formats/encounters.h"
#include "formats/species.h"

#include <algorithm>
#include <format>
#include <bit>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

// What locks the phrase screen's words in `game`: section 34's bits, event flag 0x964 for the moves and the species
// seen (field-menus.md, The phrase screen).
PhraseLocks phraseLocksOf(const Game &game) {
	constexpr std::uint16_t kMovesFlag = 0x964;
	constexpr std::size_t kBitsPerByte = 8;
	PhraseLocks locks{.greetings = game.phrase().greetings, .trendy = game.phrase().trendy};
	const auto moves = script::flag(game.scripts(), kMovesFlag);
	locks.moves = moves && *moves;
	const auto &seen = game.wild().dexSeen;
	locks.seen.assign(seen.size() * kBitsPerByte + 1, false);
	for (std::size_t species = 1; species < locks.seen.size(); ++species) {
		const unsigned byte = seen[(species - 1) / kBitsPerByte];
		locks.seen[species] = ((byte >> ((species - 1) % kBitsPerByte)) & 1U) != 0;
	}
	return locks;
}

}  // namespace

bool FieldMenus::step(const Game &game, const input::Actions &pressed, const input::Actions &held,
					  const input::Pointer &pointer) {
	sounds_.clear();
	pointer_ = pointer;
	openTownMapView(game);
	openBagPick(game);
	openGeonet(game);
	openContestRecord(game);
	if (townMap_) {
		return stepTownMapOpen(pressed, held);
	}
	if (geonet_) {
		return stepGeonet(pressed, held);
	}
	if (recordPicture_) {
		return stepContestRecord(pressed);
	}
	if (game.scripts().screen == script::Screen::Legend) {
		return false;  // the game runs 763's scene
	}
	takeParty(game);
	openScreens(game);
	if (scratch_.step(*tree_, game, pressed, held, pointer, sounds_) ||
		mailbox_.step(*tree_, game, font_.glyphs.size(), {pressed, pointer, letterFrames_, sounds_}) || stepScreens(game, pressed, held) ||
		stepPartyAndBag(game, pressed)) {
		return true;
	}
	takeBoxes(game);
	return stepFieldMenuOpen(game, pressed);
}

// The town map open to fly: its choice lands the flight; it covers the field until it closes.
bool FieldMenus::stepTownMapOpen(const input::Actions &pressed, const input::Actions &held) {
	if (stepTownMap(*townMap_, mapData_, held, pressed) == TownMapEnd::Chosen) {
		const auto landing = viewing_ ? std::nullopt : townMapLanding(*townMap_, mapData_, flyTowns_);
		if (landing) {
			flight_ = {flier_, *landing};
			open_.reset();
			partyCursor_.reset();
		} else {
			townMap_->ending = TownMapEnd::None;
			townMap_->closing = 0;
		}
		return true;
	}
	const bool flying = townMap_->ending == TownMapEnd::Chosen;
	if (townMapDone(*townMap_)) {
		townMap_.reset();
		townMapViewed_ = std::exchange(viewing_, false);
	}
	return !flying;
}

// 170 opens the map to look at over the field (town-map.md, In play); B closes it and then the script's screen.
void FieldMenus::openTownMapView(const Game &game) {
	if (game.scripts().screen != script::Screen::TownMapView) {
		if (viewing_) {
			townMap_.reset();  // a state loaded without 170's screen closes it
			viewing_ = false;
		}
		return;
	}
	if (townMap_ || townMapViewed_) {
		return;
	}
	auto map = openTownMap(mapData_, game.state(), game.scripts());
	if (!map) {
		townMapViewed_ = true;  // unreadable: closed at once, so the script goes on
		return;
	}
	townMap_ = *map;
	viewing_ = true;
}

// The screens the scripts open over the field, and those a loaded state closes.
void FieldMenus::openScreens(const Game &game) {
	const auto &party = game.wild().party;
	const std::optional<script::Naming> &asked = game.scripts().naming;
	++namingFrames_;
	if (namingClosing_ && ++closingFrames_ >= kNamingClosing) {
		namingClosing_.reset();
	}
	if (game.scripts().screen != script::Screen::GameClear) {
		fame_.reset();  // a state loaded without 176's screen closes it
		fameEnded_ = false;
		clearSave_.reset();
		credits_.reset();
		creditsEnded_ = false;
	} else if (!fame_ && !fameEnded_) {
		if (auto opened = openFame(game); !opened) {
			fameError_ = opened.error();
			fameEnded_ = true;
		}
	}
	if (game.scripts().screen != script::Screen::Hatch) {
		hatch_.reset();  // a state loaded without 428's screen closes it
		hatchNaming_ = false;
	} else if (!hatch_ && !hatchNaming_ && !hatchEnded_) {
		if (auto opened = openHatch(game); !opened) {
			hatchError_ = opened.error();
		}
	}
	openContest(game);
	if (game.scripts().screen != script::Screen::MoveLearn) {
		learn_.reset();  // a state loaded without 548's screen closes it
	} else if (!learn_ && !learnEnded_) {
		if (auto opened = openMoveLearn(game); !opened) {
			learnError_ = opened.error();
			learnEnded_ = std::optional<MoveLearnt>{};  // the move is given up
		}
	}
	if (game.scripts().screen != script::Screen::Boxes) {
		boxes_.reset();  // a state loaded without 171's screen closes it
	} else if (!boxes_ && !boxesEnded_) {
		if (auto opened = openBoxes(game); !opened) {
			boxError_ = opened.error();
			boxesEnded_ = true;
		}
	}
	if (game.scripts().screen == script::Screen::GroupName) {
		openGroupName(game);
	} else if ((!asked || asked->closed) && !hatchNaming_) {
		naming_.reset();  // a state loaded without 187's screen closes it
		namingGroup_ = false;
	} else if (!naming_ && !named_ && asked->stoneWord) {
		// 625 opens it for the stone's word (script-commands/600-699.md, Command 625), with no starting word.
		naming_ = NamingScreen{.length = script::kStoneWordLength, .emptyKeeps = true};
		namingFrames_ = 0;
		namingStone_ = true;
		namingBuffers_ = {};
	} else if (!naming_ && !named_ && asked->slot < party.size()) {
		// 187 opens the naming screen over the field, the script waiting for its name (script-commands/100-199.md,
		// Command 187).
		naming_ = NamingScreen{.length = script::kNicknameLength, .emptyKeeps = true};
		namingFrames_ = 0;
		namingStone_ = false;
		const std::uint16_t species = party[asked->slot].species;
		namingSpecies_ = species;
		namingFemale_ = asked->slot < members_.size() && members_[asked->slot] ? members_[asked->slot]->female
																			  : std::nullopt;
		namingBuffers_ = {};
		namingBuffers_[0] = species < species_.size() ? characters(species_[species]) : std::vector<std::uint16_t>{};
	}
	const std::optional<script::Screen> &open = game.scripts().screen;
	const bool interviewed = script::interview::wantsPhrase(game.scripts());
	const std::optional<PhraseKind> kind = open == script::Screen::Phrase || interviewed
												   ? std::optional(PhraseKind::Sentence)
										   : open == script::Screen::PhraseWords ? std::optional(PhraseKind::TwoWords)
										   : open == script::Screen::PhraseWord	 ? std::optional(PhraseKind::OneWord)
																				 : std::nullopt;
	if (!kind) {
		phrase_.reset();  // a state loaded without 782's, 579's or 580's screen closes it
	} else if (!phrase_ && !phraseEnded_) {
		// 782, 579 and 580 open the phrase screen over the field, the script waiting for it (field-menus.md, The phrase
		// screen); 579's and 580's slots start empty, as the commands empty their variables.
		// 165's interview opens it for its topic's phrase (script-commands/100-199.md, Command 165).
		const std::array<std::uint16_t, 4> phrase =
			interviewed ? (*game.scripts().interviewPhrases)[game.scripts().interview->topic] : game.phrase().phrase;
		const std::uint16_t sentenceKind = phrase[kPhraseKindAt] < kPhraseSentenceKinds ? phrase[kPhraseKindAt] : kPhraseKind;
		const PhraseLocks locks = phraseLocksOf(game);
		phraseChoices_ = phraseChoices(phraseArt_, phrase[kPhraseSentenceAt], locks, sentenceKind);
		phraseChoices_.slots = kindSlots(*kind, phraseChoices_.slots);
		phrase_ = openPhrase(*kind, sentenceKind, phrase, phraseChoices_, locks);
	}
	if (game.scripts().screen != script::Screen::Autograph) {
		autograph_.reset();  // a state loaded without 299's screen closes it
	} else if (!autograph_ && !autographEnded_) {
		// 299 opens the autograph screen over the field, the script waiting for YES (field-menus.md, The autograph
		// screen); its questions print at the options' text speed.
		const std::uint8_t style = sim::options::fromWord(game.scripts().options).at(sim::options::Row::Frame);
		auto art = readAutographArt(*tree_, style);
		if (art) {
			autographArt_ = std::move(*art);
			autograph_ = AutographScreen{};
			autograph_->letterFrames = letterFrames_;
			autograph_->letters = autographLetters(*autographArt_);
		} else {
			autographError_ = art.error();
		}
	}
	openTeam(game);
	if (game.scripts().partyScreen && !partyCursor_ && !partyPick_) {
		// 677 opens the party screen over the field, the script waiting for its pick (field-menus.md, Picking a member);
		// 656's starts on its slot.
		const auto &pick = game.scripts().contestPick;
		const std::size_t members = game.wild().party.size();
		partyCursor_ = pick && pick->dayCare && pick->cursor < members ? pick->cursor : 0;
		partyFrames_ = 0;
		picking_ = true;
	}
}

// A full screen that is open takes the frame: the Pokédex, the naming screen, the game clear's and 428's scenes, the
// autograph, phrase, options and trainer card screens.
bool FieldMenus::stepScreens(const Game &game, const input::Actions &pressed, const input::Actions &held) {
	if (dex_) {
		stepDexScreen(*dex_, pointedDex(*dex_, pressed, pointer_));
		if (dex_->entry && !dexEntry_) {
			auto entry = dexEntryOf(*dex_);
			if (entry) {
				dexEntry_ = std::move(*entry);
			} else {
				dexError_ = entry.error();
				dex_->entry = false;
			}
		} else if (!dex_->entry) {
			dexEntry_.reset();
		}
		// Each page over the entry is made as it opens and dropped as it closes; a page that fails stays closed.
		const auto follow = [&](bool &open, auto &kept, auto make) {
			if (open && !kept && dexEntry_) {
				auto made = make();
				kept = made ? std::optional(std::move(*made)) : std::nullopt;
				dexError_ = made ? dexError_ : std::optional(made.error());
				open = made.has_value();
			} else if (!open) {
				kept.reset();
			}
		};
		follow(dex_->area, dexArea_, [&]() -> rom::Result<DexArea> {
			auto time = dexAreaTime(game.hour());
			return time ? apps::dexArea(dexAreaArt_, dexEntry_->species, *time, dex_->national) : std::unexpected(time.error());
		});
		if (dexArea_) {
			blinkDexArea(*dexArea_, dex_->areaFrames);
		}
		// The size page's height and weight checks: the entry's height and weight, and the player's name and gender.
		const bool girl = game.scripts().gender == 1;
		follow(dex_->size, dexSize_, [&] {
			return apps::dexSize(dexArt_.lists, dexEntry_->species, dexEntry_->height, playerName_, girl);
		});
		follow(dex_->weight, dexWeight_, [&] {
			return apps::dexWeight(dexArt_.lists, dexEntry_->species, dexEntry_->weight, playerName_, girl);
		});
		follow(dex_->forms, dexForms_, [&] { return dexFormsOf(dexEntry_->species); });
		if (dex_->closed) {
			dex_.reset();
			fieldBack_ = true;
		}
		return true;
	}
	if (naming_) {
		if (namingFrames_ >= kNamingKeysFrom) {
			stepNaming(*naming_, pressed, namingArt_.keys);
		}
		if (naming_->done) {
			namingClosing_ = *naming_;
			closingFrames_ = 0;
			(hatchNaming_ ? hatchEnded_ : namingGroup_ ? groupNamed_ : named_) = std::move(naming_->name);
			hatchNaming_ = namingGroup_ = false;
			naming_.reset();
		}
		return true;
	}
	if (namingClosing_) {
		return true;  // the screen fading out still covers the field
	}
	if (fame_) {
		fame_->step(pressed);
		if (fame_->ended()) {
			fame_.reset();
			fameEnded_ = true;
			// The save's screen follows, then the credits (field-menus.md, The game clear's save).
			if (auto opened = openClearSave(game); !opened) {
				fameError_ = opened.error();
			}
		}
		return true;
	}
	if (clearSave_) {
		clearSave_->step();
		if (const auto sound = clearSave_->sound()) {
			sounds_.push_back(*sound);
		}
		if (clearSave_->ended()) {
			clearSave_.reset();
			auto art = creditsArt_ ? Result<void>{} : openCredits(game);
			if (art) {
				credits_.emplace(!game.scripts().firstClear);
			} else {
				fameError_ = art.error();
			}
		}
		return true;
	}
	if (credits_) {
		credits_->step(pressed);
		if (credits_->ended()) {
			credits_.reset();
			creditsEnded_ = true;
		}
		return true;
	}
	if (fameEnded_) {
		return true;  // the black screen after the scene takes the keys
	}
	if (stepContest(pressed)) {
		return true;
	}
	if (boxes_) {
		boxes_->step(boxes_->pointed(pressed, boxSpotAt(*boxes_, pointer_), pointer_));
		if (boxes_->ended()) {
			boxesEnded_ = true;
			boxes_.reset();
		}
		return true;
	}
	if (learn_) {
		learn_->step(pressed, held);
		sounds_.insert(sounds_.end(), learn_->sounds().begin(), learn_->sounds().end());
		if (learn_->forgetAsked()) {
			// The summary screen's pick of a move to forget is not drawn yet (O212): it answers as if closed with B.
			learn_->forget(std::nullopt);
		}
		if (learn_->ended()) {
			learnEnded_ = learn_->learnt() ? std::optional(MoveLearnt{*learn_->learnt(), *learn_->moveShown()})
										   : std::nullopt;
			learn_.reset();
		}
		return true;
	}
	hatchCry_.reset();
	if (hatch_) {
		hatch_->step(pressed, held);
		sounds_.insert(sounds_.end(), hatch_->sounds().begin(), hatch_->sounds().end());
		if (hatch_->cried()) {
			hatchCry_ = hatchSpecies_;
		}
		if (hatch_->ended()) {
			if (hatch_->answer() == true) {
				// YES: 187's naming screen for the hatched Pokémon (field-menus.md, The hatch scene).
				naming_ = NamingScreen{.length = script::kNicknameLength, .emptyKeeps = true};
				namingFrames_ = 0;
				namingStone_ = false;
				namingSpecies_ = hatchSpecies_;
				namingFemale_.reset();
				namingBuffers_ = {};
				namingBuffers_[0] = hatch_->buffers()[0];
				hatchNaming_ = true;
			} else {
				hatchEnded_ = std::vector<std::uint16_t>{};
			}
			hatch_.reset();
		}
		return true;
	}
	if (autograph_) {
		stepAutographPen(*autograph_, pressed, held);
		sounds_.insert(sounds_.end(), autograph_->sounds.begin(), autograph_->sounds.end());
		if (autograph_->stage == AutographStage::Closed) {
			autographEnded_ = autograph_->canvas;
			autograph_.reset();
		}
		return true;
	}
	if (phrase_) {
		stepPhrase(*phrase_, pointedPhrase(*phrase_, phraseChoices_, pressed, pointer_), phraseChoices_);
		sounds_.insert(sounds_.end(), phrase_->sounds.begin(), phrase_->sounds.end());
		if (phrase_->end != PhraseEnd::Open) {
			phraseEnded_ = phrase_->end == PhraseEnd::Confirmed ? std::optional{phraseOf(phraseChoices_, phrase_->view)} : std::nullopt;
			phrase_.reset();
		}
		return true;
	}
	if (options_) {
		stepOptionsScreen(*options_, pressed);
		controlsAsked_ = controlsAsked_ || std::exchange(options_->controlsAsked, false);
		sounds_.insert(sounds_.end(), options_->sounds.begin(), options_->sounds.end());
		if (options_->kept) {
			if (*options_->kept) {
				optionsChosen_ = optionsWordAfter(*options_, game.scripts().options);
			}
			options_.reset();
			fieldBack_ = true;
		}
		return true;
	}
	if (card_) {
		const bool turning = card_->flip != 0, lidStill = card_->lidMoving == 0;
		card_->card.hours = game.wild().playTime.hours;
		card_->card.minutes = game.wild().playTime.minutes;
		stepCardScreen(*card_, pointedCard(*card_, pressed, pointer_));
		if (card_->flip != 0 && !turning) {
			sounds_.push_back(kCardTurnSound);
		}
		if (card_->lidMoving != 0 && lidStill) {
			sounds_.push_back(kCardLidSound);
		}
		if (card_->closed) {
			sounds_.push_back(kCardCloseSound);
			card_.reset();
			fieldBack_ = true;
		}
		return true;
	}
	return false;
}

// The windows the scripts keep up while the field runs: the money box, the floor box and the save's window.
void FieldMenus::takeBoxes(const Game &game) {
	// 114 and 116 read the money; the box shows it until 116 asks again.
	if (const auto &box = game.scripts().moneyBox; !box) {
		moneyShown_.reset();
	} else if (!moneyShown_ || moneyShown_->first != *box) {
		moneyShown_ = {*box, game.wild().money};
	}
	// 285's box shows buffer 0 as it was when the box opened.
	if (const auto &box = game.scripts().floorBox; !box) {
		floorShown_.reset();
	} else if (!floorShown_ || floorShown_->first != *box) {
		auto buffers = game.buffers();
		std::vector<std::uint16_t> floor = buffers ? (*buffers)[0] : std::vector<std::uint16_t>{};
		constexpr std::uint16_t kBufferEnd = 0xFFFF;  // a buffer's text ends at this code
		floor.erase(std::ranges::find(floor, kBufferEnd), floor.end());
		floorShown_ = {*box, std::move(floor)};
	}
	if (game.scripts().saveInfo) {
		saveShown_ = saveInfoOf(game);
	} else {
		saveShown_.reset();
	}
}

// X opens the field menu when the field is still, and so does the end of a script that ran 60 (script-commands/
// 000-099.md, Command 60); while open, its choice opens what it names.
bool FieldMenus::stepFieldMenuOpen(const Game &game, const input::Actions &pressed) {
	if (!open_) {
		const bool still = game.idle() && !game.box().shown;
		const bool asked = game.scripts().menuAfter;
		if (!still || !(asked || input::has(pressed, input::Action::Menu))) {
			return false;
		}
		menuAfter_ = asked;
		sounds_.push_back(kOpenSound);
		FieldMenu opened{fieldEntries(!game.wild().party.empty(), game.scripts().dexGiven)};
		opened.girl = game.scripts().gender == 1;
		const auto at = std::ranges::find(opened.entries, last_);
		opened.cursor = at == opened.entries.end() ? 0 : static_cast<std::uint8_t>(at - opened.entries.begin());
		open_ = std::move(opened);
		return true;
	}
	const std::uint8_t before = open_->cursor;
	const bool exit = input::has(pressed, input::Action::Confirm) && open_->cursor < open_->entries.size() &&
					  open_->entries[open_->cursor] == FieldEntry::Exit;
	auto chosen = stepFieldMenu(*open_, pressed);
	if (chosen || exit) {
		sounds_.push_back(kChoiceSound);
	} else if (open_->cursor != before) {
		sounds_.push_back(kCursorSound);
	}
	if (open_->cursor != before) {
		open_->lastCursor = before;
		open_->lastMoved = open_->moved;
		open_->lastFrames = open_->chosenFrames + 1;
		open_->chosenFrames = 0;
		open_->moved = true;
	} else {
		++open_->chosenFrames;
	}
	if (chosen) {
		last_ = *chosen;
		if (*chosen == FieldEntry::Pokemon) {
			partyCursor_ = 0;
			partyFrames_ = 0;
		} else if (*chosen == FieldEntry::Bag) {
			pockets_ = openPocketScreen(pocketMemory_, bag_);
		} else if (*chosen == FieldEntry::Pokedex) {
			auto opened = openDexScreen(dexArt_, game.wild().dexSeen, game.wild().dexCaught, game.scripts().section7Mark == 1);
			if (opened) {
				dex_ = std::move(*opened);
				dex_->formsGiven = game.scripts().dexGenders;
			} else {
				dexError_ = opened.error();
			}
		} else if (*chosen == FieldEntry::Player) {
			auto card = sim::card::build(game.liveSave(), dexArt_.regional);
			if (card) {
				card_ = openCardScreen(*card);
				sounds_.push_back(kCardOpenSound);
			} else {
				cardError_ = card.error();
			}
		} else if (*chosen == FieldEntry::Options) {
			options_ = openOptionsScreen(game.scripts().options);
			options_->hint = controlsHint_;
		} else if (*chosen == FieldEntry::Save) {
			saveChosen_ = true;
			open_->closed = true;
		} else {
			open_->notice = true;
		}
	}
	if (open_->closed) {
		open_.reset();
	}
	return true;
}

rom::Result<void> FieldMenus::openHatch(const Game &game) {
	const auto slot = sim::eggs::ready(game.wild().party);
	if (!slot) {
		return std::unexpected(rom::Error{"428's scene: no egg in the party is ready"});
	}
	if (!hatchArt_) {
		auto art = readHatchArt(tree_->image(), *tree_);
		if (!art) {
			return std::unexpected(rom::Error{"428's scene: " + art.error().message});
		}
		hatchArt_ = std::move(*art);
	}
	hatchSpecies_ = game.wild().party[*slot].species;
	auto banks = tree_->archive("msgdata/pl_msg.narc");
	auto file = banks ? banks->member(kHatchBank) : std::unexpected(banks.error());
	auto bank = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
	if (!bank || bank->size() < kHatchEntries.size()) {
		const std::string why = bank ? std::string("too short") : bank.error().message;
		return std::unexpected(rom::Error{"428's scene, bank 357: " + why});
	}
	std::array<formats::Message, kHatchEntries.size()> entries;
	for (std::size_t i = 0; i < entries.size(); ++i) {
		entries[i] = (*bank)[kHatchEntries[i]];
	}
	auto sprite = assets::pokemonSprite(*tree_, {hatchSpecies_});
	hatchSprite_ = sprite ? std::optional(std::move(*sprite)) : std::nullopt;
	std::vector<std::uint16_t> name =
		hatchSpecies_ < species_.size() ? characters(species_[hatchSpecies_]) : std::vector<std::uint16_t>{};
	hatch_.emplace(std::move(entries), std::move(name), letterFrames_);
	return {};
}

// 548's screen (field-menus.md, The move-learning screen): the member and the move from the script's screen words,
// bank 645's messages, the member's moves and the player's name and text speed.
rom::Result<void> FieldMenus::openMoveLearn(const Game &game) {
	const auto [slot, move] = game.scripts().screenWords;
	const sim::wild::State &wild = game.wild();
	const bool relearn = move == script::kRelearnMoves;
	const std::vector<std::uint16_t> moves =
		relearn && slot < wild.party.size() ? game.relearnable(wild.party[slot])
											: std::vector<std::uint16_t>{move};
	if (slot >= wild.party.size() || moves.empty() ||
		std::ranges::any_of(moves, [&](std::uint16_t m) { return m >= game.moveData().size(); })) {
		return std::unexpected(rom::Error{std::format("548's screen: move {:#x} for member {}", move, slot)});
	}
	if (!learnArt_) {
		auto art = readMoveLearnArt(tree_->image(), *tree_, font_.glyphs.size());
		if (!art) {
			return std::unexpected(rom::Error{"548's screen: " + art.error().message});
		}
		learnArt_ = std::move(*art);
	}
	const MoveLearnArt &art = *learnArt_;
	const auto name = [&](std::uint16_t m) {
		return m < art.names.size() ? characters(art.names[m]) : std::vector<std::uint16_t>{};
	};
	const sim::battle::Battler &b = wild.party[slot];
	MoveLearnSetup setup;
	setup.moves = moves;
	// 545's screen prints the second set of the bank's messages (script-commands/500-599.md, Command 548).
	const std::size_t first = relearn ? kMoveLearnMessages : 0;
	for (std::size_t i = 0; i < setup.messages.size() && first + i < art.labels.size(); ++i) {
		setup.messages[i] = art.labels[first + i];
	}
	for (std::size_t i = 0; i < setup.known.size() && i < b.moves.size(); ++i) {
		setup.known[i] = b.moves[i];
		setup.knownNames[i] = b.moves[i] != 0 ? name(b.moves[i]) : std::vector<std::uint16_t>{};
	}
	setup.nickname = b.species < species_.size() ? characters(species_[b.species]) : std::vector<std::uint16_t>{};
	if (b.nickname[0] != 0) {
		setup.nickname.clear();
		for (const std::uint16_t code : b.nickname) {
			if (code == script::kNameEnd) {
				break;
			}
			setup.nickname.push_back(code);
		}
	}
	for (const std::uint16_t code : game.playerName()) {
		if (code == script::kNameEnd) {
			break;
		}
		setup.player.push_back(code);
	}
	for (const std::uint16_t m : moves) {
		setup.moveNames.push_back(name(m));
	}
	setup.letterFrames = letterFrames_;
	learnMoves_ = game.moveData();
	learn_.emplace(std::move(setup));
	return {};
}

// 171's screen (docs/design/boxes.md, Play): its mode from the script's screen word 0, banks 18 and 19, and the party
// and boxes. Play closes the modes past compare before they get here (serveAtOnce).
rom::Result<void> FieldMenus::openBoxes(const Game &game) {
	const std::uint16_t mode = game.scripts().screenWords[0];
	if (mode > static_cast<std::uint16_t>(BoxMode::Compare)) {
		return std::unexpected(rom::Error{std::format("171's screen: mode {} is not made", mode)});
	}
	if (boxLabels_.empty()) {
		const auto read = [&](std::uint16_t n, std::size_t needed) -> rom::Result<std::vector<formats::Message>> {
			auto file = tree_->member(kBankArchive, n);
			auto out = file ? formats::readBank(*file, font_.glyphs.size())
							: std::unexpected(rom::Error{file.error().message});
			if (out && out->size() < needed) {
				return std::unexpected(rom::Error{std::format("171's screen: bank {} is short", n)});
			}
			return out;
		};
		auto labels = read(kBoxLabelBank, kBoxLabels);
		auto messages = labels ? read(kBoxMessageBank, kBoxMessages) : std::unexpected(labels.error());
		auto natures = messages ? read(kNatureBank, kNatureNames) : std::unexpected(messages.error());
		if (!natures) {
			return std::unexpected(natures.error());
		}
		boxLabels_ = std::move(*labels);
		boxMessages_ = std::move(*messages);
		boxNatures_ = std::move(*natures);
	}
	boxes_.emplace(static_cast<BoxMode>(mode), game.boxesShown());
	return {};
}

rom::Result<void> FieldMenus::openCredits(const Game &game) {
	auto art = readCreditsArt(*tree_, game.scripts().gender == 1, font_.glyphs.size());
	if (!art) {
		return std::unexpected(rom::Error{"176's credits: " + art.error().message});
	}
	creditsArt_ = std::move(*art);
	creditsLayers_ = {};
	return {};
}

// The save's screen after the Hall of Fame (field-menus.md, The game clear's save): bank 213's lines in the player's
// frame style, the result line by whether play wrote the save as the game clear opened.
rom::Result<void> FieldMenus::openClearSave(const Game &game) {
	const sim::options::Options options = sim::options::fromWord(game.scripts().options);
	auto bank = menuBank(kClearSaveBank);
	std::vector<std::uint16_t> name;
	for (const std::uint16_t code : game.playerName()) {
		if (code == script::kNameEnd) {
			break;
		}
		name.push_back(code);
	}
	auto art = bank ? readClearSaveArt(*tree_, **bank, options.at(sim::options::Row::Frame), game.scripts().saveWritten,
									   name)
					: std::unexpected(bank.error());
	if (!art) {
		return std::unexpected(art.error());
	}
	clearSaveArt_ = std::move(*art);
	clearSave_.emplace(lineBreaksOf(clearSaveArt_->saving, 0, clearSaveArt_->buffers),
					   lineBreaksOf(clearSaveArt_->result, 0, clearSaveArt_->buffers),
					   sim::options::letterFrames(options.at(sim::options::Row::TextSpeed)));
	return {};
}

rom::Result<void> FieldMenus::openFame(const Game &game) {
	if (!fameArt_) {
		auto art = readFameArt(*tree_);
		if (!art) {
			return std::unexpected(rom::Error{"176's Hall of Fame: " + art.error().message});
		}
		fameArt_ = std::move(*art);
	}
	auto banks = tree_->archive("msgdata/pl_msg.narc");
	auto file = banks ? banks->member(kFameBank) : std::unexpected(banks.error());
	auto bank = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
	if (!bank || bank->size() < kFameEntries) {
		const std::string why = bank ? std::string("too short") : bank.error().message;
		return std::unexpected(rom::Error{"176's Hall of Fame, bank 351: " + why});
	}
	std::array<formats::Message, kFameEntries> entries;
	std::copy_n(bank->begin(), entries.size(), entries.begin());
	// The player's picture: trainer class 0, or 1 for a girl (field-menus.md, The Hall of Fame).
	const std::uint8_t girl = game.scripts().gender;
	auto trainer = trainerFront(*tree_, girl);
	fameTrainer_ = trainer ? std::optional(std::move(*trainer)) : std::nullopt;
	std::vector<std::uint16_t> name;
	for (const std::uint16_t code : game.playerName()) {
		if (code == script::kNameEnd) {
			break;
		}
		name.push_back(code);
	}
	// The party's members that are not eggs, each with what the engine knows of where it was met (O183): another
	// trainer's (entry 7), or a catch's place (entry 5); no line for an egg's hatching.
	constexpr std::uint8_t kMetAt = 5, kTraded = 7, kNeither = 2;
	const sim::wild::State &wild = game.wild();
	std::vector<FameMember> members;
	fameSprites_.clear();
	for (std::size_t n = 0; n < wild.party.size(); ++n) {
		const sim::battle::Battler &b = wild.party[n];
		if (b.egg) {
			continue;
		}
		FameMember m;
		m.species = b.species;
		m.level = b.level;
		m.speciesName = b.species < species_.size() ? characters(species_[b.species]) : std::vector<std::uint16_t>{};
		m.nickname = m.speciesName;
		if (b.nickname[0] != 0) {
			m.nickname.clear();
			for (const std::uint16_t code : b.nickname) {
				if (code == script::kNameEnd) {
					break;
				}
				m.nickname.push_back(code);
			}
		}
		const std::optional<bool> female = n < members_.size() && members_[n] ? members_[n]->female : std::nullopt;
		m.gender = female ? static_cast<std::uint8_t>(*female) : kNeither;
		const auto caught = std::ranges::find(wild.caught, b.personality, &sim::wild::Catch::personality);
		if (b.trainerId != wild.trainerId) {
			m.origin = kTraded;
		} else if (caught != wild.caught.end() && !caught->eggPlace && caught->place < placeNames_.size()) {
			m.origin = kMetAt;
			m.place = characters(placeNames_[caught->place]);
		}
		members.push_back(std::move(m));
		auto sprite = assets::pokemonSprite(*tree_, {.species = b.species, .female = female.value_or(false),
													.shiny = sim::battle::isShiny(b.personality, b.trainerId), .form = b.form,
													.personality = b.personality});
		fameSprites_.push_back(sprite ? std::optional(std::move(*sprite)) : std::nullopt);
	}
	constexpr std::uint32_t kShownId = 0xFFFF;  // the line shows the id's low half
	const sim::wild::PlayTime &time = wild.playTime;
	FameTrainer player{name, static_cast<std::uint16_t>(wild.trainerId & kShownId), time.hours, time.minutes};
	fame_.emplace(std::move(entries), std::move(members), std::move(name), std::move(player));
	return {};
}

}  // namespace pt::apps

namespace pt::apps {

void FieldMenus::setControlsHint(std::string_view hint) {
	controlsHint_.clear();
	for (const char c : hint) {
		if (const auto code = typedCode(static_cast<unsigned char>(c))) {
			controlsHint_.push_back(*code);
		}
	}
	if (options_) {
		options_->hint = controlsHint_;
	}
}

bool FieldMenus::takeControlsAsked() { return std::exchange(controlsAsked_, false); }

}  // namespace pt::apps
