#include "apps/play.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <map>
#include <memory>
#include <numbers>
#include <numeric>
#include <set>

#include "apps/pt_zone_draw.h"
#include "assets/zone_people.h"
#include "formats/dex.h"
#include "formats/gamescript.h"
#include "formats/sound.h"
#include "formats/species.h"
#include "rom/bytes.h"
#include "script/interview.h"
#include "script/looks.h"
#include "script/phrase_words.h"
#include "script/score.h"
#include "script/shop.h"
#include "sim/field_parts.h"
#include "sim/rng.h"
#include "sim/eggs.h"
#include "sim/ball_capsules.h"
#include "sim/mailbox.h"
#include "sim/mart.h"
#include "sim/medicine.h"
#include "sim/new_game.h"
#include "sim/options.h"
#include "sim/trade.h"
#include "apps/play_parts.h"
#include "sim/battle/play_on.h"

namespace pt::apps {

using rom::Error;
using rom::Result;
using namespace parts;

namespace {

// The Pokédex's lists (pokedex.md): each species' height for 449, 451 and 452, and the name groups for 734.
Result<formats::dex::Lists> readDexLists(const fs::Tree &tree) {
	auto archive = tree.archive("application/zukanlist/zkn_data/zukan_data.narc");
	if (!archive) {
		return std::unexpected(Error{"the Pokédex's lists: " + archive.error().message});
	}
	std::vector<rom::Bytes> members;
	for (std::size_t i = 0; i < archive->size(); ++i) {
		auto member = archive->member(i);
		if (!member) {
			return std::unexpected(Error{"the Pokédex's lists: " + member.error().message});
		}
		members.push_back(*member);
	}
	auto lists = formats::dex::readLists(members);
	if (!lists) {
		return std::unexpected(Error{"the Pokédex's lists: " + lists.error().message});
	}
	return std::move(*lists);
}

// 682's phrase from message bank 372 and the phrase words' banks (fixedPhraseWords).
Result<std::array<std::vector<std::uint16_t>, 4>> readFixedPhrase(const fs::Tree &tree, std::size_t glyphs) {
	constexpr std::uint16_t kFixedPhraseBank = 372;
	constexpr std::size_t kPhrase = 0, kSlots = 1;
	std::map<std::uint16_t, std::vector<formats::Message>> banks;
	const auto bankOf = [&](std::uint16_t n) -> const std::vector<formats::Message> * {
		if (auto kept = banks.find(n); kept != banks.end()) {
			return &kept->second;
		}
		auto file = tree.member("msgdata/pl_msg.narc", n);
		auto read = file ? formats::readBank(*file, glyphs) : std::unexpected(Error{file.error().message});
		return read ? &banks.emplace(n, std::move(*read)).first->second : nullptr;
	};
	const auto *fixed = bankOf(kFixedPhraseBank);
	if (!fixed || fixed->size() <= kSlots) {
		return std::unexpected(Error{"bank 372 is missing or short"});
	}
	const auto wordText = [&](std::uint16_t id) -> const formats::Message * {
		const auto entry = script::phraseWordEntry(id);
		const auto *bank = entry ? bankOf(entry->first) : nullptr;
		return bank && entry->second < bank->size() ? &(*bank)[entry->second] : nullptr;
	};
	auto words = fixedPhraseWords((*fixed)[kPhrase], (*fixed)[kSlots], wordText);
	if (!words) {
		return std::unexpected(Error{"bank 372's entry 0 does not fill its entry 1"});
	}
	return std::move(*words);
}

}  // namespace

rom::Result<std::unique_ptr<Game>> Game::create(const rom::Image &image, const PlayOptions &options) {
	auto source = sim::romFieldSource(image);
	if (!source) {
		return std::unexpected(source.error());
	}
	auto world = std::make_unique<sim::FieldWorld>(std::move(*source));
	std::array<std::int32_t, 2> at{};
	if (options.at) {
		at = *options.at;
	} else {
		// The first warp is a door or an edge the game itself puts the player on.
		auto warp = world->warp(options.zone, 0);
		if (!warp) {
			return std::unexpected(Error{"zone " + std::to_string(options.zone) + " has no warp to start on; give a tile (--at X,Z)"});
		}
		at = {warp->x, warp->z};
	}
	if (auto permission = world->permission(options.zone, at[0], at[1]); !permission) {
		return std::unexpected(permission.error());
	} else if (*permission == sim::FieldWorld::none) {
		return std::unexpected(Error{"tile " + std::to_string(at[0]) + "," + std::to_string(at[1]) + " is off zone " +
									 std::to_string(options.zone) + "'s grid"});
	}
	auto game = std::make_unique<Game>(Made{}, std::move(world), options.rules, options.playerName, options.rivalName);
	sim::FieldState start;
	start.zone = options.zone;
	start.previousZone = options.previousZone;
	start.returnPoint = options.returnPoint;
	start.fastGear = options.fastGear;
	start.onBridge = options.onBridge;
	start.ride = options.ride;
	start.registered = options.registered;
	start.x = at[0];
	start.z = at[1];
	start.facing = options.facing;
	auto y = sim::field_parts::arrivalHeight(*game->world_, options.zone, at[0], at[1]);
	if (!y) {
		return std::unexpected(y.error());
	}
	start.y = *y;
	start.calendarDay = sim::clock::calendarRow(startReading(options.date, options.hour, options.minute, options.second));
	if (auto entered = game->world_->enter(start, options.scripts); !entered) {
		return std::unexpected(entered.error());
	}
	auto files = sim::scriptFiles(image);
	if (!files) {
		return std::unexpected(files.error());
	}
	game->files_ = std::move(*files);
	const fs::Tree tree(image);
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto banks = tree.archive("msgdata/pl_msg.narc");
	if (!fonts || !banks) {
		return std::unexpected(Error{"the message box: " + (fonts ? banks.error() : fonts.error()).message});
	}
	auto fontFile = fonts->member(0);
	if (!fontFile) {
		return std::unexpected(Error{"the font: " + fontFile.error().message});
	}
	auto font = formats::readFont(*fontFile);
	if (!font) {
		return std::unexpected(Error{"the font: " + font.error().message});
	}
	game->glyphs_ = font->glyphs.size();
	auto trainerKind = trainerKinds(tree);
	if (!trainerKind) {
		return std::unexpected(trainerKind.error());
	}
	game->trainerKind_ = std::move(*trainerKind);
	auto doors = doorModels(image);
	if (!doors) {
		return std::unexpected(doors.error());
	}
	game->doorModels_ = std::move(*doors);
	game->world_->useDoors(game->doorModels_);
	auto offsets = tree.member("poketool/trmsg/trtblofs.narc", 0);
	auto pairs = tree.member("poketool/trmsg/trtbl.narc", 0);
	if (!offsets || !pairs) {
		return std::unexpected(Error{"the trainers' lines: " + (offsets ? pairs.error() : offsets.error()).message});
	}
	game->trainerText_ = [offsets = std::move(*offsets), pairs = std::move(*pairs)](
							 std::uint16_t trainer, std::uint16_t kind) -> std::optional<std::uint16_t> {
		auto line = formats::trainerLine(offsets, pairs, trainer, kind);
		return line ? *line : std::nullopt;
	};
	game->banks_ = [banks = std::move(*banks)](std::uint16_t n) -> Result<rom::Bytes> {
		auto m = banks.member(n);
		if (!m) {
			return std::unexpected(Error{m.error().message});
		}
		return *m;
	};
	auto sounds = soundLengths(tree);
	if (!sounds) {
		return std::unexpected(sounds.error());
	}
	game->soundOf_ = std::move(sounds->sounds);
	constexpr std::size_t speciesCount = 493;  // species.md, Ids
	auto dex = tree.member("poketool/pl_pokezukan.narc", 0);
	auto regional = dex ? formats::readRegionalDex(*dex, speciesCount) : std::unexpected(dex.error());
	if (!regional) {
		return std::unexpected(Error{"the regional Pokédex: " + regional.error().message});
	}
	game->regionalDex_ = std::move(*regional);
	auto tunes = zoneMusic(tree);
	if (!tunes) {
		return std::unexpected(tunes.error());
	}
	game->zoneMusic_ = std::move(*tunes);
	auto entrantsFile = tree.member("contest/data/contest_data.narc", script::kContestEntrantsMember);
	auto entrants = entrantsFile ? script::readContestEntrants(*entrantsFile)
								 : std::unexpected(Error{"the contest entrants: " + entrantsFile.error().message});
	if (!entrants) {
		return std::unexpected(entrants.error());
	}
	game->contestEntrants_ = std::move(*entrants);
	auto frontierData = readFrontierData(image, tree);
	if (!frontierData) {
		return std::unexpected(frontierData.error());
	}
	game->frontierData_ = std::move(*frontierData);
	auto contestRules = readContestRules(image, tree);
	if (!contestRules) {
		return std::unexpected(contestRules.error());
	}
	game->contestRules_ = std::move(*contestRules);
	auto dexLists = readDexLists(tree);
	if (!dexLists) {
		return std::unexpected(dexLists.error());
	}
	game->heights_ = std::move(dexLists->height);
	game->nameGroups_ = std::move(dexLists->initials);
	game->cryOf_ = std::move(sounds->cries);
	auto wild = sim::wild::readWorld(image);
	if (!wild) {
		return std::unexpected(Error{"wild encounters: " + wild.error().message});
	}
	game->passages_ = options.passages;
	game->passedOver_ = options.passedOver;
	if (options.playOn) {
		sim::battle::playOnIn(wild->battle, [told = std::set<std::string>{}, passed = options.passedOver](
												const std::string &rule) mutable {
			if (passed) {
				passed(rule);
			} else if (told.insert(rule).second) {
				std::fprintf(stderr, "pt_play: played on past: %s\n", rule.c_str());
			}
		});
	}
	game->wildWorld_ = std::make_unique<const sim::wild::World>(std::move(*wild));
	auto distortion = sim::distortion::readTables(image);
	if (!distortion) {
		return std::unexpected(Error{"the Distortion World: " + distortion.error().message});
	}
	game->distortion_ = std::move(*distortion);
	auto legendTargets = sim::readLegendTargets(image);
	if (!legendTargets) {
		return std::unexpected(Error{"763's scene: " + legendTargets.error().message});
	}
	game->legendTargets_ = *legendTargets;
	auto canalave = sim::map_block::readCanalave(image);
	if (!canalave) {
		return std::unexpected(Error{canalave.error().message});
	}
	game->canalave_ = std::move(*canalave);
	game->world_->useCanalaveWalls([gym = &*game->canalave_](std::int32_t height, std::int32_t x, std::int32_t z) {
		return sim::map_block::blocks(*gym, height, x, z);
	});
	auto veilstone = sim::map_block::readVeilstone(image);
	if (!veilstone) {
		return std::unexpected(Error{veilstone.error().message});
	}
	game->veilstone_ = std::move(*veilstone);
	for (const formats::item::Item &item : game->wildWorld_->items) {
		game->prices_.push_back(item.price);
	}
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return std::unexpected(Error{"the marts' lists: the ARM9 code lies outside the ROM"});
	}
	const rom::Bytes code = image.bytes().subspan(arm9.romOffset, arm9.size);
	auto goods = sim::mart::readGoods(image);
	if (!goods) {
		return std::unexpected(Error{"the shops of goods: " + goods.error().message});
	}
	game->goods_ = std::move(*goods);
	auto honey = sim::honey::readTables(image);
	if (!honey) {
		return std::unexpected(honey.error());
	}
	game->honeyTables_ = *honey;
	auto journal = script::journal::readTables(image);
	if (!journal) {
		return std::unexpected(journal.error());
	}
	game->journalTables_ = *journal;
	auto swarms = formats::readSwarmZones(image);
	if (!swarms) {
		return std::unexpected(Error{"the swarm zones: " + swarms.error().message});
	}
	game->swarmZones_ = *swarms;
	constexpr std::size_t kSpeciesIds = 493;  // species.md, Ids
	auto gardenFile = fs::Tree(image).member(formats::kGardenArchive, formats::kGardenMember);
	auto mansion = gardenFile ? formats::parseGardenSpecies(*gardenFile, kSpeciesIds) : std::unexpected(gardenFile.error());
	if (!mansion) {
		return std::unexpected(Error{"the Pokémon Mansion's garden: " + mansion.error().message});
	}
	game->gardenSpecies_ = *mansion;
	// The Frontier's banned species: 18 u16 in ARM9 (the explainer's reading, `likely`).
	constexpr rom::CodeTable kFrontierBanned{std::nullopt, 0xF05BE};
	constexpr std::size_t kFrontierBannedCount = 18;
	auto banned = rom::codeAt(image, kFrontierBanned, kFrontierBannedCount * sizeof(std::uint16_t));
	if (!banned) {
		return std::unexpected(Error{"the Frontier's banned species: " + banned.error().message});
	}
	for (std::size_t k = 0; k < kFrontierBannedCount; ++k) {
		game->frontierBanned_.push_back(rom::le16(*banned, 2 * k));  // codeAt gave all of them
	}
	auto rewardBytes = rom::codeAt(image, script::kHallRewardTable, script::kHallRewardRows * script::kHallRewardRowBytes);
	auto rewards = rewardBytes ? script::hallRewards(*rewardBytes)
							   : std::unexpected(script::Error{rewardBytes.error().message});
	if (!rewards) {
		return std::unexpected(Error{rewards.error().message});
	}
	game->hallRewards_ = std::move(*rewards);
	auto zoneBytes = formats::readZoneBytes(image);
	if (!zoneBytes) {
		return std::unexpected(Error{"the zones' header bytes: " + zoneBytes.error().message});
	}
	game->zoneBytes_ = std::move(*zoneBytes);
	for (std::uint16_t list = 0; list < formats::item::martListCount; ++list) {
		game->martLists_.push_back(script::shopItems(code, arm9.ramAddress, script::Shop{false, list}, 0));
	}
	auto points = script::scorePoints(code);
	if (!points) {
		return std::unexpected(Error{points.error().message});
	}
	game->scorePoints_ = std::move(*points);
	auto caps = script::recordCaps(code);
	if (!caps) {
		return std::unexpected(Error{caps.error().message});
	}
	game->recordCaps_ = std::move(*caps);
	auto prizes = script::prizes(code);
	if (!prizes) {
		return std::unexpected(Error{prizes.error().message});
	}
	game->prizes_ = std::move(*prizes);
	auto finds = script::accessoryFinds(code);
	if (!finds) {
		return std::unexpected(Error{finds.error().message});
	}
	game->accessoryFinds_ = std::move(*finds);
	auto ribbons = script::ribbonFields(code);
	if (!ribbons) {
		return std::unexpected(Error{ribbons.error().message});
	}
	game->ribbonFields_ = std::move(*ribbons);
	auto ribbonNames = script::ribbonNames(code);
	if (!ribbonNames) {
		return std::unexpected(Error{ribbonNames.error().message});
	}
	game->ribbonNames_ = std::move(*ribbonNames);
	auto rematchBytes = rom::codeAt(image, script::kRematchTable,
									script::kRematchRows * script::kRematchWords * sizeof(std::uint16_t));
	if (!rematchBytes) {
		return std::unexpected(rematchBytes.error());
	}
	auto rematch = script::rematchRows(*rematchBytes);
	if (!rematch) {
		return std::unexpected(Error{rematch.error().message});
	}
	game->rematchRows_ = std::move(*rematch);
	auto growth = formats::berries::readGrowthTable(tree);
	if (!growth) {
		return std::unexpected(growth.error());
	}
	game->growth_ = *growth;
	auto garden = rom::codeAt(image, formats::berries::kStartingGarden,
							  formats::berries::kStartingPatches * formats::berries::kStartingPairBytes)
					  .and_then([&](rom::Bytes b) { return formats::berries::startingGarden(b, *growth); });
	if (!garden) {
		return std::unexpected(garden.error());
	}
	game->garden_.patches = *garden;
	auto stroll = script::strollTable(code);
	if (!stroll) {
		return std::unexpected(Error{stroll.error().message});
	}
	game->strollTable_ = std::move(*stroll);
	auto blockBits = script::mapBlockBits(code);
	if (!blockBits) {
		return std::unexpected(Error{blockBits.error().message});
	}
	game->mapBlockBits_ = *blockBits;
	auto listBytes = tree.member(script::kPhraseWordListPath, 0);
	auto list = listBytes ? script::readPhraseWordList(*listBytes) : std::unexpected(script::Error{listBytes.error().message});
	if (!list) {
		return std::unexpected(Error{"585's word list: " + list.error().message});
	}
	game->phraseWordList_ = std::move(*list);
	if (auto fixed = readFixedPhrase(tree, game->glyphs_); fixed) {
		game->fixedPhrase_ = std::move(*fixed);
	} else {
		return std::unexpected(Error{"682's phrase: " + fixed.error().message});
	}
	auto tutorBytes = rom::codeAt(image, script::kTutorTable, script::kTutorRows * script::kTutorRowBytes);
	auto tutor = tutorBytes ? script::tutorMoves(*tutorBytes) : std::unexpected(script::Error{tutorBytes.error().message});
	if (!tutor) {
		return std::unexpected(Error{tutor.error().message});
	}
	game->tutorMoves_ = std::move(*tutor);
	auto bitsBytes = rom::codeAt(image, script::kTutorSpeciesTable,
								 script::kTutorSpeciesRows * std::tuple_size_v<script::TutorBits>);
	auto bits = bitsBytes ? script::tutorSpecies(*bitsBytes) : std::unexpected(script::Error{bitsBytes.error().message});
	if (!bits) {
		return std::unexpected(Error{bits.error().message});
	}
	game->tutorSpecies_ = std::move(*bits);
	auto stepBytes = rom::codeAt(image, script::kFootprintTable, script::kFootprintRows * script::kFootprintRowBytes);
	auto steps = stepBytes ? script::footprints(*stepBytes) : std::unexpected(script::Error{stepBytes.error().message});
	if (!steps) {
		return std::unexpected(Error{steps.error().message});
	}
	game->footprints_ = std::move(*steps);
	auto tv = script::tv::read(tree);
	if (!tv) {
		return std::unexpected(Error{tv.error().message});
	}
	game->tv_ = *tv;
	auto eggData = sim::day_care::readEggData(image, tree, game->wildWorld_->machineMoves,
											  game->wildWorld_->battle.species.size());
	if (!eggData) {
		return std::unexpected(eggData.error());
	}
	game->eggData_ = std::move(*eggData);
	auto looks = script::readLooks(code);
	if (!looks) {
		return std::unexpected(Error{looks.error().message});
	}
	game->looks_ = *looks;
	auto trades = formats::trade::readRecords(tree);
	if (!trades) {
		return std::unexpected(Error{"the in-game trades: " + trades.error().message});
	}
	game->trades_ = std::move(*trades);
	for (const formats::trade::Record &record : game->trades_) {
		game->tradeWanted_.push_back(record.wanted);
	}
	auto forms = sim::form::readRecords(image);
	if (!forms) {
		return std::unexpected(Error{"the forms' records: " + forms.error().message});
	}
	game->formRecords_ = std::move(*forms);
	auto evolutions = sim::evolution::readRules(image, game->wildWorld_->battle.species.size());
	if (!evolutions) {
		return std::unexpected(Error{"the evolutions: " + evolutions.error().message});
	}
	game->evolutions_ = std::move(*evolutions);
	game->evolutionScene_ = options.evolutionScene;
	for (std::uint8_t badges = 0; badges <= 8; ++badges) {
		game->badgeMarts_.push_back(script::shopItems(code, arm9.ramAddress, script::Shop{true, 0},
													  static_cast<std::uint8_t>((1u << badges) - 1)));
	}
	if (options.party.size() > 6) {
		return std::unexpected(Error{"a party of " + std::to_string(options.party.size()) + ": six at most"});
	}
	game->wild_.party = options.party;
	game->wild_.trainerId = options.trainerId;
	game->wild_.money = options.money;
	game->wild_.badges = options.badges;
	game->wild_.respawn = options.respawn;
	game->wild_.repel = options.repel;
	game->wild_.roamers = options.roamers;
	game->wild_.radar = options.radar;
	game->wild_.friendshipSteps = options.friendshipSteps;
	game->eggSteps_ = options.eggSteps;
	game->wild_.bag = options.bag;
	game->wild_.boxes = options.boxes;
	game->startSave_ = options.startSave;
	if (auto loaded = game->loadDayCare(); !loaded) {
		return std::unexpected(loaded.error());
	}
	if (options.startSave) {
		game->goodsHeld_.store = options.startSave->store;
		game->storeSecond_ = options.startSave->storeSecond;
		game->storeThird_ = options.startSave->storeThird;
		game->storeThirdPairs_ = options.startSave->storeThirdPairs;
		game->goodsHeld_.seals = options.startSave->sealCounts;
		game->goodsHeld_.capsules = options.startSave->capsules;
		game->goodsHeld_.points = std::min(options.startSave->battlePoints, sim::mart::kMostPoints);
		game->garden_ = gardenOf(options.startSave->patchRecords);
		game->poffinCase_ = options.startSave->poffinCase;
		game->phrase_ = SavedPhrase{options.startSave->phrase, options.startSave->greetingsUnlocked,
									options.startSave->trendyUnlocked};
		// A save play made before it kept a new game's phrase has none, with kind 0.
		if (game->phrase_.phrase == std::array<std::uint16_t, 4>{0, 0, kNoPhraseWord, kNoPhraseWord}) {
			game->phrase_.phrase = SavedPhrase{}.phrase;
		}
	}
	game->date_ = options.date;
	game->wild_.dexCaught = options.dexCaught;
	game->wild_.dexSeen = options.dexSeen;
	game->wild_.playTime = options.playTime;
	game->saveFile_ = options.saveFile;
	game->wild_.field.state = options.fieldSeed;
	game->twister_ = sim::Twister(options.fieldSeed);
	game->hour_ = options.hour;
	game->clockStart_ = startReading(options.date, options.hour, options.minute, options.second);
	game->clock_ = {true, game->clockStart_, sim::clock::dayCount(game->clockStart_)};
	if (options.startSave && options.startSave->clock.running) {  // a stopped clock starts as a new game's does
		const auto &c = options.startSave->clock;
		const sim::clock::Moment last{c.reading[0], c.reading[1], c.reading[2], c.reading[3],
									  c.reading[4], c.reading[5], c.reading[6]};
		game->clock_ = {c.running, last, c.days};
	}
	game->hour_ = game->clock_.last.hour;
	game->date_ = {game->clock_.last.year, game->clock_.last.month, game->clock_.last.day};
	game->infected_ = options.infected;
	if (auto followed = game->world_->followGround(start, start); !followed) {
		return std::unexpected(followed.error());
	}
	game->state_ = std::move(start);
	game->scripts_ = options.scripts;
	if (!game->scripts_.coins) {
		game->scripts_.coins = 0;  // a new game's (script-commands/600-699.md, Commands 678, 681, 680 and 640)
	}
	game->openJournal();
	// The trendy words the phrase screen offers (script-commands/600-699.md, Commands 637 and 639).
	game->scripts_.trendyWords = game->phrase_.trendy;
	// 585's wallpapers and 684's mark (script-commands/500-599.md, Command 585; 600-699.md, Command 684): the save's,
	// or a new game's none.
	game->scripts_.phraseWallpapers = options.startSave ? options.startSave->phraseWallpapers : 0;
	game->scripts_.giftPhrase = options.startSave && options.startSave->giftPhrase != 0;
	// The stone's word (script-commands/600-699.md, Commands 625 and 626): the save's, or a new game's zeros.
	game->scripts_.stoneWord = options.startSave ? options.startSave->stoneWord : script::StoneWord{};
	// 541's group records (script-commands/500-599.md, Command 541): the save's, or a new game's none in use.
	game->scripts_.groups = options.startSave ? groupsFrom(*options.startSave) : script::newGroupRecords();
	// Geonet's place (script-commands/500-599.md, Command 517): the save's, or none on a new game.
	// A save play made before it kept 165's phrases has zeros there: a new game's then.
	if (options.startSave && script::interview::saved(options.startSave->interviewPhrases)) {
		game->scripts_.interviewPhrases = options.startSave->interviewPhrases;
	} else {
		auto first = script::interview::readNewPhrases(image);
		if (!first) {
			return std::unexpected(Error{"165's phrases: " + first.error().message});
		}
		game->scripts_.interviewPhrases = *first;
	}
	// The mailbox (docs/design/mail.md): the save's, or a new game's empty one.
	game->scripts_.mailbox = options.startSave ? sim::mailbox::startBox(options.startSave->mailbox)
												   : sim::mailbox::emptyBox();
	if (options.startSave) {
		game->scripts_.letters = sim::mailbox::startLetters(options.startSave->party);
		game->scripts_.heldCapsules = sim::capsules::startHeld(options.startSave->party);
	}
	game->scripts_.geonet = options.startSave ? geonetFrom(*options.startSave) : script::GeonetRecord{};
	game->groupId_ = sim::Twister(options.trainerId).next();
	game->box_.frame = frameOf(options.scripts.options);
	if (auto loaded = game->reload(); !loaded) {
		return std::unexpected(loaded.error());
	}
	game->contestScreen_ = options.contestScreen;
	// A new game's field runs script 9600 to its end before anything else (new-game.md, Script 9600).
	if (options.newGame) {
		constexpr std::uint16_t kNewGameScript = 9600;
		if (auto ran = game->runAtOnce(game->state_, game->scripts_, kNewGameScript, "the new game's script 9600");
			!ran) {
			return std::unexpected(ran.error());
		}
	}
	// The field starts; a game not loaded from a save enters its zone first, as a warp does. A load keeps the saved
	// people and runs no entry (field-movement.md, Level scripts).
	if (auto placed = game->startPlace(!game->startSave_ || options.enterAtStart); !placed) {
		return std::unexpected(placed.error());
	}
	if (auto started = game->startField(game->state_, game->scripts_); !started) {
		return std::unexpected(started.error());
	}
	if (game->startSave_) {
		if (auto mounted = game->mountOnRoad(); !mounted) {
			return std::unexpected(mounted.error());
		}
	}
	game->putUpFloors(game->state_.zone, std::nullopt, game->wild_.field);
	return game;
}

namespace {
// The save's word for how the player rides; one the game never writes is on foot, as its look is there.
sim::Ride rideOf(std::uint16_t word) {
	return word <= static_cast<std::uint16_t>(sim::Ride::Surf) ? static_cast<sim::Ride>(word) : sim::Ride::Walk;
}
}  // namespace

rom::Result<void> startFromSave(const formats::Save &save, PlayOptions &options) {
	if (save.zone > 0xFFFF) {
		return std::unexpected(Error{"the save's zone " + std::to_string(save.zone) + " is past 16 bits"});
	}
	if (save.facing > 3) {
		return std::unexpected(Error{"the save's facing " + std::to_string(save.facing) + " is none of the four"});
	}
	static_assert(formats::savedVariableCount == script::savedCount && formats::savedFlagBytes == script::savedFlagCount / 8);
	options.zone = static_cast<std::uint16_t>(save.zone);
	// Zone ids are 16 bits wide in the game's records; the high half is dropped as 512 drops it.
	options.previousZone = static_cast<std::uint16_t>(save.previousZone);
	options.returnPoint = save.returnPoint;
	options.fastGear = save.bikeGear != 0;
	options.onBridge = save.onBridge;
	options.ride = rideOf(save.ride);
	options.registered = static_cast<std::uint16_t>(save.registeredItem);
	options.at = std::array<std::int32_t, 2>{save.x, save.y};
	options.facing = static_cast<sim::Facing>(save.facing);
	options.playerName = save.name;
	options.rivalName = save.rivalName;
	options.scripts = {};
	if (save.musicOverride == script::kBikeMusic) {
		options.scripts.music = save.musicOverride;
	} else if (save.musicOverride == script::kCyclingRoadMusic) {
		options.scripts.heldMusic = save.musicOverride;
	}
	options.scripts.saved = save.variables;
	options.scripts.flags = save.flags;
	options.scripts.gender = save.gender;
	options.scripts.look = save.look;
	options.scripts.options = save.options;
	options.scripts.specialSlot = save.specialSlot;
	options.scripts.coins = save.coins;
	options.scripts.swarmsStarted = save.swarmsStarted != 0;
	options.scripts.gardenPicks = save.gardenPicks;
	options.scripts.honey = save.honey;
	options.scripts.chatter = save.chatter;
	auto watch = script::watch::readSection(save.watch);
	if (!watch) {
		return std::unexpected(rom::Error{"the save's Pokétch section has bytes the game never writes"});
	}
	options.scripts.watch = *watch;
	options.party.clear();
	options.trainerId = save.trainerId;
	options.money = save.money;
	options.badges = save.badges;
	options.infected = std::ranges::any_of(save.party, [](const formats::PartyMember &m) { return m.section(3)[0x1A] != 0; });
	options.respawn = save.respawn;
	options.repel = save.repel;
	auto roamers = roamersOf(save);
	if (!roamers) {
		return std::unexpected(roamers.error());
	}
	options.roamers = *roamers;
	options.radar = radarOf(save);
	options.friendshipSteps = save.friendshipSteps;
	options.eggSteps = save.eggSteps;
	options.bag = save.pockets;
	options.startSave = save;
	options.dexCaught = save.dexCaught;
	options.dexSeen = save.dexSeen;
	options.scripts.dexGiven = save.dexGiven != 0;
	options.scripts.runningShoes = save.runningShoes != 0;
	options.scripts.poisonSteps = std::min(save.poisonSteps, script::kPoisonStepsTop);
	options.scripts.dexGenders = save.dexGenders != 0;
	options.scripts.dexLanguages = save.dexLanguages != 0;
	options.scripts.section7Mark = save.dexNational;
	options.scripts.profileMark = save.profileMark;
	options.scripts.clearMark = save.clearMark;
	options.scripts.frontierChallenge = save.frontierChallenge;
	// A new game has no records section yet: every record is 0 (trainer-card.md, Records).
	if (std::ranges::any_of(save.records, [](std::uint8_t b) { return b != 0; })) {
		auto records = formats::readRecords(save.records);
		if (!records) {
			return std::unexpected(Error{records.error().message});
		}
		std::ranges::copy(*records, options.scripts.records.begin());
		options.scripts.score = std::min((*records)[script::kScoreRecord], script::kScoreMax);
	}
	for (std::size_t id = 0; id < save.accessories.size(); ++id) {
		options.scripts.accessories[id] = std::min(save.accessories[id], script::accessoryCap(id));
	}
	options.scripts.backdrops = save.backdrops;
	options.playTime = {.hours = save.playHours, .minutes = save.playMinutes, .seconds = save.playSeconds};
	options.boxes.current = static_cast<std::uint8_t>(save.currentBox);
	for (std::size_t i = 0; i < save.boxes.size() && i < options.boxes.slots.size(); ++i) {
		if (save.boxes[i]) {
			options.boxes.slots[i] = sim::boxes::Saved{static_cast<std::uint16_t>(i)};
		}
	}
	for (const formats::PartyMember &m : save.party) {
		auto b = savedBattler(m);
		if (!b) {
			return std::unexpected(b.error());
		}
		options.party.push_back(*b);
	}
	// With flag 0x966 set (176 sets it after the game clear, as the Battle Tower's 477 does), a load clears it and
	// starts at the return point, entering the zone as a warp does (script-commands/100-199.md, Command 176).
	constexpr std::uint16_t kContinueAtReturnFlag = 0x966;
	auto atReturn = script::flag(options.scripts, kContinueAtReturnFlag);
	if (!atReturn) {
		return std::unexpected(Error{atReturn.error().message});
	}
	if (*atReturn) {
		const formats::LocationRecord &back = save.returnPoint;
		if (back.zone > 0xFFFF || back.facing > 3) {
			return std::unexpected(Error{"the save's return point has a zone past 16 bits or a facing none of the four"});
		}
		if (auto cleared = script::setFlag(options.scripts, kContinueAtReturnFlag, false); !cleared) {
			return std::unexpected(Error{cleared.error().message});
		}
		options.zone = static_cast<std::uint16_t>(back.zone);
		options.at = std::array<std::int32_t, 2>{static_cast<std::int32_t>(back.x), static_cast<std::int32_t>(back.z)};
		options.facing = static_cast<sim::Facing>(back.facing);
		options.enterAtStart = true;
	}
	return {};
}

rom::Result<void> Game::reload() {
	auto field = sim::Field::load(rules_, *world_);
	if (!field) {
		return std::unexpected(field.error());
	}
	field_ = std::move(*field);
	return {};
}

std::uint16_t padHeld(const sim::FieldInput &input) {
	std::uint16_t keys = 0;
	if (input.dx > 0) {
		keys |= script::pad::right;
	} else if (input.dx < 0) {
		keys |= script::pad::left;
	}
	if (input.dz > 0) {
		keys |= script::pad::down;
	} else if (input.dz < 0) {
		keys |= script::pad::up;
	}
	if (input.run) {
		keys |= script::pad::b;
	}
	return keys;
}

std::uint16_t padPressed(const sim::FieldInput &now, const sim::FieldInput &before, bool confirm) {
	return static_cast<std::uint16_t>((padHeld(now) & ~padHeld(before)) | (confirm ? script::pad::a : 0));
}

std::size_t characterFrame(const sim::FieldState &state, std::size_t frames) {
	std::size_t group = 0;
	switch (state.facing) {
	case sim::Facing::Up: group = 0; break;
	case sim::Facing::Down: group = 1; break;
	case sim::Facing::Left: group = 2; break;
	case sim::Facing::Right: group = 3; break;
	}
	if (frames < 4) {
		return 0;
	}
	if (frames < 16) {
		return group;
	}
	// The field's animation counter picks the picture: its frame / 4 within the facing's group, of the run's groups
	// from 16 (play.md, "Which frame, when"). Standing between two held run steps shows the walk's standing picture.
	const bool standing = state.motion == sim::Motion::Stand;
	const bool running = state.cycle >= 16 && !standing && frames >= 32;
	const std::size_t frame = standing ? (state.cycle % 16u) / 8u * 8u : state.cycle % 16u;
	return (running ? 16 : 0) + group * 4 + frame / 4;
}

sim::FieldInput Tour::next(const sim::FieldState &state) {
	static constexpr std::array<std::array<std::int8_t, 2>, 4> kWays{{{0, -1}, {1, 0}, {0, 1}, {-1, 0}}};
	if ((state.motion == sim::Motion::Bump && state.frame == 0) || ++held_ >= 256) {
		seed_ = seed_ * 1103515245u + 12345u;  // a fixed sequence of turns, not the game's randomness
		way_ = (way_ + 1 + (seed_ >> 16) % 3) % 4;
		held_ = 0;
	}
	const auto &way = kWays[way_];
	return {way[0], way[1], true};
}

}  // namespace pt::apps
