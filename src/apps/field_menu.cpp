#include "apps/field_menu.h"

#include "apps/battle_screen.h"
#include "apps/menu_draw.h"
#include "script/interview.h"
#include "sim/eggs.h"
#include "assets/battle_art.h"
#include "formats/encounters.h"
#include "formats/species.h"

#include <algorithm>
#include <functional>
#include <bit>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace pt::apps {

static_assert(std::is_same_v<AutographCanvas, Game::Signature>, "299's canvas is the trainer card's signature");

namespace {

// A message's letters with each buffer command's buffer in its place, as a menu's option shows them.
std::vector<std::uint16_t> lettersWithBuffers(const formats::Message &message, const MessageBuffers &buffers) {
	constexpr std::uint16_t kBufferGroup = 0x01, kBufferEnd = 0xFFFF;
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == kBufferGroup && !t.params.empty() &&
				   t.params[0] < buffers.size()) {
			for (const std::uint16_t code : buffers[t.params[0]]) {
				if (code == kBufferEnd) {
					break;
				}
				out.push_back(code);
			}
		}
	}
	return out;
}


using rom::Error;
using rom::Result;

}  // namespace

rom::Result<FieldMenus> FieldMenus::create(const fs::Tree &tree, std::vector<std::uint16_t> playerName,
										   const sim::battle::Data *data) {
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto menu = font ? readMenuArt(tree) : std::unexpected(font.error());
	auto list = menu ? readMenuArt(tree, MenuStyle::List) : std::unexpected(menu.error());
	auto board = list ? readBoardArt(tree) : std::unexpected(list.error());
	auto text = board ? readMessageArt(tree) : std::unexpected(board.error());
	auto banks = text ? tree.archive("msgdata/pl_msg.narc") : std::unexpected(text.error());
	auto bankFile = banks ? banks->member(kYesNoBank) : std::unexpected(banks.error());
	auto bank = bankFile ? formats::readBank(*bankFile, font->glyphs.size()) : std::unexpected(bankFile.error());
	if (!bank) {
		return std::unexpected(rom::Error{"the field's menus: " + bank.error().message});
	}
	if (bank->size() <= std::max(kNoEntry, kFloorTitleEntry)) {
		return std::unexpected(rom::Error{"the field's menus: bank " + std::to_string(kYesNoBank) + " has no YES/NO words"});
	}
	auto entriesFile = banks->member(kFieldMenuBank);
	auto entries = entriesFile ? formats::readBank(*entriesFile, font->glyphs.size()) : std::unexpected(entriesFile.error());
	if (!entries || entries->size() <= static_cast<std::size_t>(FieldEntry::Retire)) {
		return std::unexpected(rom::Error{"the field menu's words, bank " + std::to_string(kFieldMenuBank) + ": " +
										  (entries ? "too few entries" : entries.error().message)});
	}
	auto pocketArt = readPocketArt(tree);
	if (!pocketArt) {
		return std::unexpected(pocketArt.error());
	}
	auto party = readPartyArt(tree);
	auto speciesFile = party ? banks->member(412) : std::unexpected(party.error());
	auto species = speciesFile ? formats::readBank(*speciesFile, font->glyphs.size()) : std::unexpected(speciesFile.error());
	if (!species) {
		return std::unexpected(rom::Error{"the party screen: " + species.error().message});
	}
	auto infoFile = banks->member(kSaveInfoBank);
	auto info = infoFile ? formats::readBank(*infoFile, font->glyphs.size()) : std::unexpected(infoFile.error());
	auto moneyFile = banks->member(kMoneyBoxBank);
	auto money = moneyFile ? formats::readBank(*moneyFile, font->glyphs.size()) : std::unexpected(moneyFile.error());
	if (!money) {
		return std::unexpected(rom::Error{"the money box: " + money.error().message});
	}
	auto placeFile = banks->member(kPlaceBank);
	auto placeNames = placeFile ? formats::readBank(*placeFile, font->glyphs.size()) : std::unexpected(placeFile.error());
	auto places = placesOfZones(tree);
	if (!info || !placeNames || !places) {
		return std::unexpected(rom::Error{"the save window: " + (!info ? info.error() : !placeNames ? placeNames.error()
																							   : places.error()).message});
	}
	FieldMenus out(tree, std::move(*font), std::move(*menu), std::move(*list), std::move(*board), std::move(*text),
				   characters((*bank)[kYesEntry]), characters((*bank)[kNoEntry]), std::move(*entries),
				   std::move(playerName), std::move(*party), std::move(*species), std::move(*pocketArt), data);
	auto movesFile = banks->member(kMoveNameBank);
	auto moves = movesFile ? formats::readBank(*movesFile, out.font_.glyphs.size()) : std::unexpected(movesFile.error());
	if (!moves) {
		return std::unexpected(rom::Error{"the moves' names, bank " + std::to_string(kMoveNameBank) + ": " + moves.error().message});
	}
	out.moveNames_ = std::move(*moves);
	out.floorTitle_ = characters((*bank)[kFloorTitleEntry]);
	auto dexArt = readDexArt(tree);
	auto dexPage = dexArt ? readDexEntryArt(tree) : std::unexpected(dexArt.error());
	auto areaArt = dexPage ? readDexAreaArt(tree, *dexPage) : std::unexpected(dexPage.error());
	auto sizeArt = areaArt ? readDexSizeArt(tree) : std::unexpected(areaArt.error());
	auto weightArt = sizeArt ? readDexWeightArt(tree) : std::unexpected(sizeArt.error());
	auto cryArt = weightArt ? readDexCryArt(tree) : std::unexpected(weightArt.error());
	auto formsArt = cryArt ? readDexFormsArt(tree) : std::unexpected(cryArt.error());
	if (!formsArt) {
		return std::unexpected(rom::Error{"the Pokédex's screen: " + formsArt.error().message});
	}
	for (std::uint16_t girl = 0; girl < out.dexTrainers_.size(); ++girl) {
		if (auto front = trainerFront(tree, girl)) {
			out.dexTrainers_[girl] = std::move(*front);
		}
	}
	auto cardArt = readCardArt(tree);
	if (!cardArt) {
		return std::unexpected(rom::Error{"the trainer card: " + cardArt.error().message});
	}
	out.cardArt_ = std::move(*cardArt);
	auto optionsArt = readOptionsArt(tree);
	if (!optionsArt) {
		return std::unexpected(rom::Error{"the options screen: " + optionsArt.error().message});
	}
	out.optionsArt_ = std::move(*optionsArt);
	auto namingArt = readNamingArt(tree);
	if (!namingArt) {
		return std::unexpected(rom::Error{"the naming screen: " + namingArt.error().message});
	}
	out.namingArt_ = std::move(*namingArt);
	auto phraseArt = readPhraseArt(tree);
	if (!phraseArt) {
		return std::unexpected(rom::Error{"the phrase screen: " + phraseArt.error().message});
	}
	out.phraseArt_ = std::move(*phraseArt);
	auto memberArt = readMemberArt(tree, out.partyArt_.font);
	if (!memberArt) {
		return std::unexpected(memberArt.error());
	}
	out.memberArt_ = std::move(*memberArt);
	out.dexArt_ = std::move(*dexArt);
	out.dexPage_ = std::move(*dexPage);
	out.dexAreaArt_ = std::move(*areaArt);
	out.dexSizeArt_ = std::move(*sizeArt);
	out.dexWeightArt_ = std::move(*weightArt);
	out.dexCryArt_ = std::move(*cryArt);
	out.dexFormsArt_ = std::move(*formsArt);
	out.saveInfoBank_ = std::move(*info);
	out.moneyBank_ = std::move(*money);
	out.placeNames_ = std::move(*placeNames);
	out.places_ = std::move(*places);
	auto mapData = readTownMapData(tree);
	auto mapArt = mapData ? readTownMapArt(tree) : std::unexpected(mapData.error());
	auto mapFile = mapArt ? banks->member(kTownMapBank) : std::unexpected(mapArt.error());
	auto mapBank = mapFile ? formats::readBank(*mapFile, out.font_.glyphs.size()) : std::unexpected(mapFile.error());
	if (!mapBank || mapBank->empty()) {
		return std::unexpected(rom::Error{"the town map: " + (mapBank ? std::string("bank 615 is empty") : mapBank.error().message)});
	}
	out.mapData_ = std::move(*mapData);
	out.mapArt_ = std::move(*mapArt);
	out.flyQuestion_ = characters((*mapBank)[0]);
	return out;
}

rom::Result<const std::vector<formats::Message> *> FieldMenus::menuBank(std::uint16_t number) {
	auto bank = menuBanks_.find(number);
	if (bank == menuBanks_.end()) {
		auto banks = tree_->archive("msgdata/pl_msg.narc");
		auto file = banks ? banks->member(number) : std::unexpected(banks.error());
		auto read = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
		if (!read) {
			return std::unexpected(rom::Error{"the menu's bank " + std::to_string(number) + ": " + read.error().message});
		}
		bank = menuBanks_.emplace(number, std::move(*read)).first;
	}
	return &bank->second;
}

rom::Result<render::Picture> FieldMenus::tutorCostsOf(const std::array<std::uint8_t, kTutorShards> &costs) {
	auto bank = menuBank(kYesNoBank);
	return bank ? tutorCostsPicture(menu_, font_, **bank, costs) : std::unexpected(bank.error());
}

rom::Result<render::Picture> FieldMenus::scriptMenuOf(const script::Menu &menu, const MessageBuffers &buffers) {
	std::vector<std::vector<std::uint16_t>> texts;
	for (const script::MenuOption &option : menu.options) {
		// 742's rows are its moves and 734's its species, named from their names' bank; the last row (the quit) is the
		// menu's bank's.
		const std::uint16_t number = option.value == script::kMenuCancelled ? menu.bank
									 : menu.moveNames						? script::moveNameBank
									 : menu.speciesNames					? script::speciesNameBank
																			: menu.bank;
		auto bank = menuBank(number);
		if (!bank) {
			return std::unexpected(bank.error());
		}
		if (option.entry >= (*bank)->size()) {
			return std::unexpected(rom::Error{"the menu's option " + std::to_string(option.entry) + " is past bank " +
											  std::to_string(number)});
		}
		texts.push_back(lettersWithBuffers((**bank)[option.entry], buffers));
	}
	// 165's menu is wider than its text asks for.
	const std::uint32_t wide = menu.moveNames || menu.speciesNames			 ? std::uint32_t{kTutorListColumns}
							   : menu.bank == script::interview::kBank ? script::interview::kMenuColumns
																			 : 0;
	return scriptMenuPicture(menu_, font_, texts,
							 {menu.columns, menu.cursor, menu.list, listTop_, wide});
}

bool FieldMenus::boardShown(const script::ScriptState &scripts, const MessageBox &box) {
	return scripts.board.has_value() && box.shown.has_value();
}

rom::Result<render::Picture> FieldMenus::boardOf(const script::Board &board, const MessageBox &box) {
	const script::Message &m = *box.shown;
	auto banks = tree_->archive("msgdata/pl_msg.narc");
	auto file = banks ? banks->member(m.bank) : std::unexpected(banks.error());
	auto bank = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
	if (!bank || m.index >= bank->size()) {
		return std::unexpected(rom::Error{"the board's message " + std::to_string(m.index) + " of bank " +
										  std::to_string(m.bank) + ": " + (bank ? "past the bank" : bank.error().message)});
	}
	const render::Picture text = messagePicture((*bank)[m.index], box.page, font_, text_, box.buffers);
	std::optional<formats::g2d::Tiles> picture;
	if (board.style < 2) {
		auto tiles = readBoardPicture(*tree_, board.style, board.picture);
		if (!tiles) {
			return std::unexpected(tiles.error());
		}
		picture = std::move(*tiles);
	}
	return boardPicture(board_, picture ? &*picture : nullptr, board.style, text, text_);
}

rom::Result<formats::SpeciesRecord> FieldMenus::speciesOf(std::uint16_t species) const {
	if (data_ != nullptr && species < data_->species.size()) {
		return data_->species[species];
	}
	auto personal = tree_->archive("poketool/personal/pl_personal.narc");
	auto items = personal ? tree_->archive("itemtool/itemdata/pl_item_data.narc") : std::unexpected(personal.error());
	auto bytes = items ? personal->member(species) : std::unexpected(items.error());
	return bytes ? formats::readSpecies(*bytes, items->size()) : std::unexpected(bytes.error());
}

rom::Result<DexEntry> FieldMenus::dexEntryOf(const DexScreen &screen) const {
	const sim::dex::Entry &shown = screen.listing.entries.at(screen.listing.rows.at(screen.cursor).value());
	auto record = speciesOf(shown.species);
	if (!record) {
		return std::unexpected(rom::Error{"the Pokédex's entry page: " + record.error().message});
	}
	const std::array<std::uint8_t, 2> types = record->types;
	// Play keeps no whole Pokédex record, so the text is the game's own language's and Giratina's first form (O78).
	auto banks = sim::dex::entryText(formats::dex::Record(), 2);
	if (!banks) {
		return std::unexpected(banks.error());
	}
	return readDexEntry(*tree_, dexArt_, shown.species, dexRowNumber(dexArt_, screen, screen.cursor), shown.caught,
						screen.national, types, *banks);
}

rom::Result<DexForms> FieldMenus::dexFormsOf(std::uint16_t species) const {
	auto record = speciesOf(species);
	if (!record) {
		return std::unexpected(rom::Error{"the Pokédex's forms page: " + record.error().message});
	}
	// Play keeps no whole Pokédex record (O78): no form species' forms, and the genders as if male.
	return apps::dexForms(formats::dex::Record(), species, record->genderRatio);
}

const assets::PokemonSprite *FieldMenus::dexBack(std::uint16_t species) {
	if (species == 0) {
		return nullptr;
	}
	auto [at, added] = dexBacks_.try_emplace(species);
	if (added) {
		auto sprite = assets::pokemonSprite(*tree_, {species, true});
		if (sprite) {
			at->second = std::move(*sprite);
		}
	}
	return at->second ? &*at->second : nullptr;
}

const formats::Image *FieldMenus::dexSprite(std::uint16_t species) {
	if (species == 0) {
		return nullptr;
	}
	auto [at, added] = dexSprites_.try_emplace(species);
	if (added) {
		// A species the sprite reader refuses shows no picture rather than failing the screen.
		auto sprite = assets::pokemonSprite(*tree_, {species});
		if (sprite) {
			at->second = std::move(sprite->picture);
		}
	}
	return at->second ? &*at->second : nullptr;
}

void FieldMenus::type(std::uint16_t code) {
	if (naming_ && namingFrames_ >= kNamingKeysFrom) {
		typeNaming(*naming_, code);
	}
}

const PartyIcon *FieldMenus::iconOf(std::uint16_t species) {
	auto icon = icons_.find(species);
	if (icon == icons_.end()) {
		// Eggs' and forms' icons are not read (O49): those members show none.
		auto read = readPartyIcon(*tree_, partyArt_, species);
		icon = icons_.emplace(species, read ? std::optional<PartyIcon>(std::move(*read)) : std::nullopt).first;
	}
	return icon->second ? &*icon->second : nullptr;
}

// 541's mode 4 (field-menus.md, The group name): the naming screen starts with record 0's group name; nothing typed
// closes it.
void FieldMenus::openGroupName(const Game &game) {
	if (naming_ || groupNamed_) {
		return;
	}
	naming_ = NamingScreen{.length = kGroupNameLetters, .emptyKeeps = true};
	if (const auto &groups = game.scripts().groups) {
		const auto &group = (*groups)[0].group;
		naming_->name.assign(group.begin(), std::ranges::find(group, script::kGroupNameEnd));
		naming_->name.resize(std::min(naming_->name.size(), kGroupNameLetters));
	}
	namingFrames_ = 0;
	namingStone_ = false;
	namingGroup_ = true;
}

render::Picture FieldMenus::namingShown(const NamingScreen &screen, NamingFadeOut levels) {
	if (namingStone_) {
		return stoneWordPicture(namingArt_, screen, levels);
	}
	if (namingGroup_) {
		const auto prompt = messageOf({kNamingBank, kGroupPrompt}), word = messageOf({kNamingBank, kGroupWord});
		return groupNamePicture(namingArt_, screen, prompt.value_or(formats::Message{}), word.value_or(formats::Message{}),
								levels);
	}
	return namedMemberPicture(namingArt_, partyArt_, screen, namingBuffers_, iconOf(namingSpecies_), namingFemale_,
							  levels);
}

void FieldMenus::pictureEnded() {
	gone_ = std::exchange(leaving_, {});
}

void FieldMenus::forget() {
	yesNo_.reset();
	mapTexture_.reset();
	irisTexture_.reset();
	coverTexture_.reset();
	irisDrawn_.reset();
	coverDrawn_.reset();
	mapDrawn_.reset();
	memberTexture_.reset();
	memberDrawn_.reset();
	boardTexture_.reset();
	fadeTexture_.reset();
	fadeDrawn_.reset();
	whiteTexture_.reset();
	whiteDrawn_.reset();
	blackTexture_.reset();
	blackDrawn_.reset();
	warpTexture_.reset();
	warpDrawn_.reset();
	menuTexture_.reset();
	noticeTexture_.reset();
	saveInfoTexture_.reset();
	saveInfoDrawn_.reset();
	moneyTexture_.reset();
	moneyDrawn_.reset();
	partyTexture_.reset();
	partyDrawn_.reset();
	pocketTexture_.reset();
	pocketsDrawn_.reset();
	dexTexture_.reset();
	dexDrawn_.reset();
	cardTexture_.reset();
	optionsTexture_.reset();
	namingTexture_.reset();
	namingDrawn_.reset();
	cardDrawn_.reset();
	menuDrawn_.reset();
	yesNoDrawn_.reset();
	scriptMenu_.reset();
	scriptMenuDrawn_.reset();
	boardDrawn_.reset();
	for (auto *texture : {&autographTexture_, &boxTexture_, &contestTexture_, &fameTexture_, &floorTexture_,
						  &geonetTexture_, &hall_.texture, &capsules_.texture, &hatchTexture_, &learnTexture_, &legendTexture_, &mail_.texture, &mail_.black, &phraseTexture_, &recordTexture_, &scratchTexture_,
						  &tutorCosts_}) {
		texture->reset();
	}
	leaving_.clear();
	gone_.clear();
	overlays_.clear();
}

namespace {

// What the party screen's item mode asks of play; a level's answers may ask for more at once.
void useMedicineInPlay(FieldMenus &menus, Game &game, const std::function<void(const rom::Result<void> &)> &failed) {
	using Kind = MedicineUsed::Kind;
	const auto level = [&](std::uint8_t member, const rom::Result<LevelMoves> &moves) {
		failed(moves.transform([](const LevelMoves &) {}));
		menus.answerLevel(game.wild().party.at(member), moves);
	};
	while (const auto used = menus.takeMedicine()) {
		switch (used->kind) {
		case Kind::Effect: failed(game.useMedicine(used->member, used->item, used->slot)); break;
		case Kind::Evolution: failed(game.useEvolutionItem(used->member, used->item)); break;
		case Kind::Level: level(used->member, game.useLevelItem(used->member, used->item)); break;
		case Kind::LevelMove: level(used->member, game.answerLevelMove(used->member, used->place, used->answer)); break;
		case Kind::LevelEnd: failed(game.endLevelItem()); break;
		}
	}
}

}  // namespace

bool stepMenusInPlay(FieldMenus &menus, Game &game, const input::Actions &pressed, const input::Actions &held,
					 std::vector<std::string> &errors, const input::Pointer &pointer) {
	if (!menus.step(game, pressed, held, pointer)) {
		return false;
	}
	const auto failed = [&](const rom::Result<void> &r) {
		if (!r) {
			errors.push_back(r.error().message);
		}
	};
	if (const auto word = menus.takeOptions()) {
		game.setOptions(*word);
	}
	if (menus.takeMenuAfter()) {
		game.dropMenuAfter();
	}
	if (menus.takeFieldBack()) {
		failed(game.fieldStarted());  // the zone's level scripts of a field start (field-movement.md, Level scripts)
	}
	if (menus.takeSave()) {
		failed(game.startScript(kSaveScript, 0));
	}
	if (const auto picked = menus.takeUse()) {
		// The party menu's check, then the use on the frame of the A (field-movement.md, From the party menu).
		auto check = game.checkUse(picked->first);
		if (!check) {
			errors.push_back(check.error().message);
		} else if (*check == sim::UseCheck::Allowed && picked->first == sim::PartyUse::Fly) {
			failed(menus.flyFrom(game, picked->second));
		} else {
			menus.answerUse(*check);
			if (*check == sim::UseCheck::Allowed) {
				failed(game.use(picked->first, picked->second));
			}
		}
	}
	if (const auto written = menus.letters().takeWritten()) {
		failed(game.writeMail(*written));
	}
	if (const MemberAsks asks = menus.takeMemberAsks(); asks.taken) {
		failed(game.takeItem(*asks.taken));
	} else if (asks.mailed) {
		failed(game.sendMail(*asks.mailed));
	} else if (asks.switched) {
		failed(game.swapMembers(asks.switched->first, asks.switched->second));
	}
	if (auto team = menus.takeTeamPick()) {
		failed(game.chooseTeam(std::move(*team)));
	}
	if (const auto pick = menus.takePartyPick()) {
		failed(game.choosePartyMember(*pick, menus.takePartySummary()));
	}
	if (auto name = menus.takeName()) {
		failed(game.nameMember(std::move(*name)));
	}
	if (auto group = menus.takeGroupName()) {
		failed(game.nameGroup(std::move(*group)));
	}
	if (const auto phrase = menus.takePhrase()) {
		failed(game.closePhrase(*phrase));
	}
	if (const auto canvas = menus.takeAutograph()) {
		failed(game.closeAutograph(*canvas));
	}
	if (auto nickname = menus.takeHatch()) {
		failed(game.closeHatch(std::move(*nickname)));
	}
	if (const auto played = menus.takeContest()) {
		failed(game.closeContestStage(played->play));
	}
	if (const auto learnt = menus.takeMoveLearn()) {
		failed(game.closeMoveLearn(*learnt));  // the move and slot written, or none
	}
	if (const auto asked = menus.takeBoxRequest()) {
		const auto refused = game.boxAsk(*asked);
		failed(refused.transform([](const auto &) {}));
		menus.answerBoxes(refused.value_or(std::nullopt), game.boxesShown());
	}
	if (menus.takeBoxesEnded()) {
		failed(game.closeBoxes());
	}
	if (menus.takeContestRecordClosed()) {
		failed(game.closeContestRecord());
	}
	if (auto geonet = menus.takeGeonetEnded()) {
		failed(game.closeGeonet(*geonet));
	}
	if (const auto cards = menus.scratch().takeEnded()) {
		failed(cards->transform([](const auto &) {}));
		failed(game.closeScratchCards(cards->value_or(ScratchEnd{{}, game.wild().field.state})));
	}
	if (const auto error = menus.mailbox().takeError()) {
		errors.push_back(error->message);
	}
	if (const auto asked = menus.mailbox().takeAsk()) {
		if (const auto *erase = std::get_if<EraseMail>(&*asked)) {
			const auto kept = game.eraseMail(erase->record, erase->papers);
			failed(kept.transform([](bool) {}));
			menus.mailbox().answerErase(kept.value_or(false));
		} else if (const auto *give = std::get_if<GiveMail>(&*asked)) {
			failed(game.giveMail(give->record, give->member));
		} else {
			failed(game.closeMailbox());
		}
	}
	if (const auto error = menus.hall().takeError()) {
		errors.push_back(error->message);
	}
	if (menus.hall().ended) {
		failed(game.closeHall());
	}
	if (const auto error = menus.capsules().takeError()) {
		errors.push_back(error->message);
	}
	for (const CapsuleAsk &ask : menus.capsules().screen.takeAsks()) {
		failed(game.capsules(ask));
	}
	if (menus.capsules().ended) {
		failed(game.capsules({CloseCapsules{}}));
	}
	if (menus.takeTownMapViewed()) {
		failed(game.closeTownMapView());
	}
	if (const auto picked = menus.takeBagPick()) {
		failed(game.closeBagPick(*picked));
	}
	if (const auto flight = menus.takeFly()) {
		failed(game.use(sim::PartyUse::Fly, flight->first, flight->second));
	}
	const auto item = menus.takeItemUse();
	if (item && std::ranges::contains(Game::kRepels, *item)) {
		const bool works = game.repelWorks();
		menus.answerRepel(!works);
		if (!works) {
			failed(game.useRepel(*item));
		}
	} else if (item && *item == Game::kEscapeRope) {
		// Its check as Dig's; allowed closes the bag and the field warps, else the refusal shows in the bag.
		auto check = game.checkUse(sim::PartyUse::EscapeRope);
		if (!check) {
			errors.push_back(check.error().message);
		} else {
			const std::optional<script::Message> refusal = Game::ropeRefusal(*check);
			menus.answerItemUse(!refusal, refusal ? std::optional(std::pair{refusal->bank, refusal->index}) : std::nullopt,
								true);
			if (!refusal) {
				failed(game.useRope());
			}
		}
	} else if (const auto rod = item ? sim::fishing::rodOf(*item) : std::nullopt) {
		auto check = game.checkRod();
		if (!check) {
			errors.push_back(check.error().message);
		} else {
			const std::optional<script::Message> refusal = Game::rodRefusal(*check);
			menus.answerItemUse(!refusal, refusal ? std::optional(std::pair{refusal->bank, refusal->index}) : std::nullopt);
			if (!refusal) {
				failed(game.useRod(*rod));
			}
		}
	} else if (item && *item == sim::wild::kPokeRadar) {
		auto check = game.checkRadar();
		if (!check) {
			errors.push_back(check.error().message);
		} else {
			const std::optional<script::Message> refusal = Game::rodRefusal(*check);
			menus.answerItemUse(!refusal, refusal ? std::optional(std::pair{refusal->bank, refusal->index}) : std::nullopt);
			if (!refusal) {
				failed(game.useRadar());
			}
		}
	} else if (item && *item != kBicycle) {
		menus.answerItemUse(false);  // other items' uses are not done (pocket-screen.md, The item menu)
	} else if (item) {
		// The bag's USE on the Bicycle: its check, then its use or the refusal shown in the bag.
		auto check = game.checkBike();
		if (!check) {
			errors.push_back(check.error().message);
		} else {
			const std::optional<script::Message> refusal = Game::bikeRefusal(*check);
			menus.answerItemUse(*check == sim::BikeCheck::Allowed,
								refusal ? std::optional(std::pair{refusal->bank, refusal->index}) : std::nullopt);
			if (*check == sim::BikeCheck::Allowed) {
				failed(game.useBike());
			}
		}
	}
	if (const auto given = menus.takeGive()) {
		failed(game.giveItem(given->first, given->second));
	}
	useMedicineInPlay(menus, game, failed);
	if (const auto taught = menus.takeTaught()) {
		failed(game.teachMachine(taught->member, taught->item, taught->slot));
	}
	if (const auto used = menus.takeUsedUp()) {
		failed(game.throwAway(*used, 1));
	}
	if (const auto thrown = menus.takeTrash()) {
		failed(game.throwAway(thrown->first, thrown->second));
	}
	if (const auto registered = menus.takeRegister()) {
		game.setRegistered(*registered);
	}
	return true;
}


}  // namespace pt::apps
