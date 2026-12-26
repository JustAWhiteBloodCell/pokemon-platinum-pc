#include <algorithm>
#include <format>

#include "apps/play.h"
#include "sim/mailbox.h"
#include "apps/play_parts.h"
#include "script/map_block_bytes.h"
#include "formats/text.h"

namespace pt::apps {
namespace {

// Section A's friendship byte (saves.md, Party entry).
constexpr std::size_t kFriendshipAt = 0x0C;

rom::Result<std::vector<std::uint8_t>> fail(std::string message) {
	return std::unexpected(rom::Error{std::move(message)});
}

void put16(std::uint8_t *at, std::uint16_t v) {
	at[0] = static_cast<std::uint8_t>(v);
	at[1] = static_cast<std::uint8_t>(v >> 8);
}

// The battler's values that play changes, into its saved entry (saves.md, Party entry).
void update(formats::PartyMember &m, const sim::battle::Battler &b) {
	m.section(0)[kFriendshipAt] = b.friendship;
	m.battle[4] = b.level;
	put16(&m.battle[6], b.hp);
	put16(&m.battle[8], b.maxHp);
	const std::array<std::uint16_t, 5> stats{b.attack, b.defence, b.speed, b.spAttack, b.spDefence};
	for (std::size_t i = 0; i < stats.size(); ++i) {
		put16(&m.battle[0x0A + 2 * i], stats[i]);
	}
	auto &a = m.section(0);
	put16(&a[2], b.item);
	// The ability (A + 0x0D) and the form (B + 0x18 bits 3-7), which a form change rewrites (saves.md, Forms).
	constexpr std::size_t kAbilityAt = 0x0D, kFormAt = 0x18;
	constexpr unsigned kFormShift = 3;
	constexpr std::uint8_t kBelowForm = 0x07;
	a[kAbilityAt] = b.ability;
	auto &flags = m.section(1)[kFormAt];
	flags = static_cast<std::uint8_t>((flags & kBelowForm) | b.form << kFormShift);
	put16(&a[8], static_cast<std::uint16_t>(b.experience));
	put16(&a[10], static_cast<std::uint16_t>(b.experience >> 16));
	std::ranges::copy(b.effort, a.begin() + 0x10);
	constexpr std::size_t kPpAt = 8, kPpUpsAt = 0x0C;
	auto &moves = m.section(1);
	for (std::size_t i = 0; i < 4; ++i) {
		put16(&moves[2 * i], b.moves[i]);
		moves[kPpAt + i] = b.pp[i];
		moves[kPpUpsAt + i] = b.ppUps[i];
	}
}

// The battle values after the stats, as the game leaves them in a caught Pokémon's entry: an empty mail and seal
// places (saves.md, A caught Pokémon's entry).
constexpr std::size_t kTailAt = 0x14;
constexpr std::array<std::uint8_t, 0x50> caughtTail{
	0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x0c, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0xff, 0xff, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x9c, 0x01, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
constexpr std::uint8_t englishLanguage = 2, platinumOrigin = 12;
// An egg's entry (saves.md, An egg's entry): its name is this entry of the species' names, the IV word's bit 30 is
// set, and the copy of its place for Diamond and Pearl is the place itself through kLastSharedPlace and kFarAwayPlace
// past it.
constexpr std::uint16_t kEggName = 494, kLastSharedPlace = 2010, kFarAwayPlace = 3002;
constexpr std::uint8_t kEggBit = 0x40;  // in B +0x13
constexpr std::uint8_t kNicknamed = 0x80;  // in B +0x13: bit 31 of the IV word, a name other than the species'
// A Pokémon's gender by its species' ratio and its personality's low byte (saves.md, A caught Pokémon's entry):
// 0 male, 1 female, 2 none.
constexpr std::uint8_t kFemale = 1, kGenderless = 2;
constexpr std::uint8_t kAllMale = 0, kAllFemale = 254, kNoGender = 255;
std::uint8_t genderOf(const formats::SpeciesRecord &record, std::uint32_t personality) {
	if (record.genderRatio == kNoGender) {
		return kGenderless;
	}
	const bool female = record.genderRatio == kAllFemale ||
						(record.genderRatio != kAllMale && (personality & 0xFF) < record.genderRatio);
	return female ? kFemale : 0;
}
using script::kNameEnd;
constexpr std::size_t kNameSlots = script::kPokemonNameSlots;

}  // namespace

rom::Result<std::array<std::uint16_t, 11>> Game::speciesName(const sim::battle::Battler &b) const {
	auto bank = banks_(speciesNameBank);
	auto names = bank ? formats::readBank(*bank, glyphs_) : std::unexpected(rom::Error{bank.error().message});
	if (!names || b.species >= names->size() || kEggName >= names->size()) {
		return std::unexpected(rom::Error{"its name is not in message bank " + std::to_string(speciesNameBank)});
	}
	// The name as the game writes it: the species' with 0xFFFF after it and 0 to the end; an egg's name, with its
	// 0xFFFF, is then written over the start.
	std::array<std::uint16_t, kNameSlots> name{};
	const auto write = [&](std::uint16_t entry) -> rom::Result<void> {
		std::size_t i = 0;
		for (const formats::Token &t : (*names)[entry].tokens) {
			if (t.kind != formats::Token::Kind::Character) {
				return std::unexpected(rom::Error{"its name holds more than characters"});
			}
			if (i + 1 >= name.size()) {
				return std::unexpected(rom::Error{"its name is longer than 10 characters"});
			}
			name[i++] = t.code;
		}
		name[i] = kNameEnd;
		return {};
	};
	if (auto w = write(b.species); !w) {
		return std::unexpected(w.error());
	}
	if (b.egg) {
		if (auto w = write(kEggName); !w) {
			return std::unexpected(w.error());
		}
	}
	return name;
}

std::optional<script::MemberNote> Game::memberNote(std::uint16_t slot) const {
	if (slot >= wild_.party.size()) {
		return std::nullopt;
	}
	const sim::battle::Battler &b = wild_.party[slot];
	const auto &species = wildWorld_->battle.species;
	if (b.species == 0 || b.species >= species.size()) {
		return std::nullopt;
	}
	script::MemberNote note{b.species, genderOf(species[b.species], b.personality), englishLanguage, platinumOrigin, b.nickname};
	if (std::ranges::all_of(b.nickname, [](std::uint16_t c) { return c == 0; })) {
		auto shown = speciesName(b);
		if (!shown) {
			return std::nullopt;
		}
		note.name = *shown;
	}
	return note;
}

// The Day Care's slots as entries: each Pokémon's saved entry (from the save's Day Care or party) with play's values,
// or a catch's or a trade's, without battle values; the mail kept from the same Pokémon's saved slot, else none
// (O213); the experience gained and the waiting egg.
rom::Result<void> Game::dayCareEntries(formats::Save &s) const {
	for (std::size_t n = 0; n < sim::day_care::kSlots; ++n) {
		formats::DayCareSlot out;
		if (const auto &slot = dayCare_.slots[n]) {
			const sim::battle::Battler &b = slot->pokemon;
			formats::PartyMember m;
			if (const formats::PartyMember *saved = savedEntry(b)) {
				m = *saved;
				update(m, b);
			} else {
				const auto traded = std::ranges::find(wild_.traded, b.personality, &sim::trade::Traded::personality);
				const auto caught = std::ranges::find(wild_.caught, b.personality, &sim::wild::Catch::personality);
				auto made = caught != wild_.caught.end() ? caughtEntry(b, *caught)
							: traded != wild_.traded.end()
								? tradedEntry(b, *traded)
								: std::unexpected(rom::Error{std::format("the Day Care's species {} is in neither the save, "
																	"the catches nor the trades", b.species)});
				if (!made) {
					return std::unexpected(made.error());
				}
				m = *made;
			}
			if (auto evolved = evolvedEntry(m, b); !evolved) {
				return evolved;
			}
			m.battle = {};
			out.pokemon = m;
			out.gained = slot->gained;
			for (const formats::DayCareSlot &was : startSave_->dayCare) {
				if (was.pokemon && was.pokemon->personality == b.personality) {
					out.mail = was.mail;
				}
			}
		}
		s.dayCare[n] = out;
	}
	s.eggWaiting = dayCare_.egg;
	return {};
}

rom::Result<formats::PartyMember> Game::caughtEntry(const sim::battle::Battler &b, const sim::wild::Catch &k) const {
	const auto refuse = [&](std::string why) {
		return std::unexpected(rom::Error{std::format("species {} caught in play: {}", b.species, why)});
	};
	if (!k.terrain) {
		return refuse("its zone's background is past the terrain table (saves.md, A caught Pokémon's entry)");
	}
	const auto &species = wildWorld_->battle.species;
	if (b.species == 0 || b.species >= species.size()) {
		return refuse("no species record");
	}
	if (b.egg && !k.eggPlace) {
		return refuse("an egg without its place");
	}
	const formats::SpeciesRecord &record = species[b.species];
	auto shown = speciesName(b);
	if (!shown) {
		return refuse(shown.error().message);
	}
	const std::array<std::uint16_t, kNameSlots> name = *shown;

	formats::PartyMember m;
	m.personality = b.personality;
	auto &a = m.section(0);
	put16(&a[0], b.species);
	put16(&a[4], static_cast<std::uint16_t>(b.trainerId));
	put16(&a[6], static_cast<std::uint16_t>(b.trainerId >> 16));
	a[0x0D] = b.ability;
	a[0x0F] = englishLanguage;
	auto &moves = m.section(1);
	for (std::size_t i = 0; i < 4; ++i) {
		const std::uint32_t iv = (b.ivs & 0x3FFFFFFFu) >> 8 * i;
		moves[0x10 + i] = static_cast<std::uint8_t>(iv);
	}
	constexpr std::uint8_t kFemaleBit = 2, kGenderlessBit = 4;
	const std::uint8_t gender = genderOf(record, b.personality);
	moves[0x18] = gender == kFemale ? kFemaleBit : gender == kGenderless ? kGenderlessBit : 0;
	put16(&moves[0x1E], k.place);
	if (k.eggPlace) {
		moves[0x13] = static_cast<std::uint8_t>(moves[0x13] | (b.egg ? kEggBit : 0));
		put16(&moves[0x1C], *k.eggPlace);
	}
	auto &c = m.section(2);
	for (std::size_t i = 0; i < name.size(); ++i) {
		put16(&c[2 * i], name[i]);
	}
	c[0x17] = platinumOrigin;
	auto &d = m.section(3);
	for (std::size_t i = 0; i < startSave_->name.size(); ++i) {
		put16(&d[2 * i], startSave_->name[i]);
	}
	// An egg's date is when it came (D +0x10); a Pokémon's when it was met (D +0x13), a hatched one's both.
	constexpr std::size_t kEggDateAt = 0x10, kMetDateAt = 0x13;
	for (const std::size_t dated : {kEggDateAt, kMetDateAt}) {
		const bool given = dated == kEggDateAt ? k.eggPlace.has_value() : !b.egg;
		if (given) {
			std::ranges::copy(date_, d.begin() + dated);
		}
	}
	if (k.eggPlace) {
		put16(&d[0x16], *k.eggPlace <= kLastSharedPlace ? *k.eggPlace : kFarAwayPlace);
	}
	put16(&d[0x18], k.place);
	d[0x1B] = static_cast<std::uint8_t>(k.ball);
	d[0x1C] = static_cast<std::uint8_t>((k.level & 0x7F) | (startSave_->gender != 0 ? 0x80 : 0));
	d[0x1D] = *k.terrain;
	std::ranges::copy(caughtTail, m.battle.begin() + kTailAt);
	update(m, b);
	return m;
}

rom::Result<void> Game::hatchedEntry(formats::PartyMember &m, const sim::battle::Battler &b,
									const sim::wild::Catch &k) const {
	constexpr std::size_t kIvTopAt = 0x13, kMetPlaceAt = 0x1E;
	constexpr std::size_t kMetDateAt = 0x13, kMetPlaceDpAt = 0x18, kBallAt = 0x1B, kLevelAt = 0x1C;
	constexpr std::uint8_t kOtFemale = 0x80;
	auto shown = speciesName(b);
	if (!shown) {
		return std::unexpected(shown.error());
	}
	auto &moves = m.section(1);
	moves[kIvTopAt] = static_cast<std::uint8_t>(moves[kIvTopAt] & ~(kEggBit | kNicknamed));
	put16(&moves[kMetPlaceAt], k.place);
	auto &c = m.section(2);
	for (std::size_t i = 0; i < shown->size(); ++i) {
		put16(&c[2 * i], (*shown)[i]);
	}
	auto &d = m.section(3);
	std::ranges::copy(date_, d.begin() + kMetDateAt);
	put16(&d[kMetPlaceDpAt], k.place);
	d[kBallAt] = static_cast<std::uint8_t>(k.ball);
	d[kLevelAt] = static_cast<std::uint8_t>((d[kLevelAt] & kOtFemale) | (k.level & ~kOtFemale));
	return {};
}

rom::Result<formats::PartyMember> Game::tradedEntry(const sim::battle::Battler &b, const sim::trade::Traded &t) const {
	// As a catch in a Poké Ball on terrain 0 at the level it came at; then what the trade sets (trade.md, The swap).
	constexpr std::uint16_t kPokeBall = 4;
	constexpr std::uint8_t kTerrain = 0;
	auto m = caughtEntry(b, sim::wild::Catch{b.personality, kPokeBall, 0, kTerrain, t.level});
	if (!m) {
		return std::unexpected(m.error());
	}
	auto &a = m->section(0);
	put16(&a[2], b.item);
	a[0x0F] = t.language;
	std::ranges::copy(t.contest, a.begin() + 0x16);
	auto &moves = m->section(1);
	moves[0x13] = static_cast<std::uint8_t>(moves[0x13] | kNicknamed);
	put16(&moves[0x1E], sim::trade::kMetPlace);
	auto &c = m->section(2);
	for (std::size_t i = 0; i < b.nickname.size(); ++i) {
		put16(&c[2 * i], b.nickname[i]);
	}
	auto &d = m->section(3);
	for (std::size_t i = 0; i < t.trainerName.size(); ++i) {
		put16(&d[2 * i], t.trainerName[i]);
	}
	put16(&d[0x18], sim::trade::kMetPlace);
	constexpr std::uint8_t kLevelBits = 0x7F, kFemaleTrainer = 0x80;
	d[0x1C] = static_cast<std::uint8_t>((t.level & kLevelBits) | (t.trainerGender != 0 ? kFemaleTrainer : 0));
	return m;
}

namespace {
static_assert(formats::kFrontierRecords == script::kFrontierRecordIds);
static_assert(formats::kFrontierChallengeBytes == script::kChallengeBytes);

// What 709, 721, 725, 732 and the Factory's save wrote (ScriptState::frontierClears) put in a save
// (script-commands/700-799.md, Commands 709 and 721, Commands 725 and 732; frontier-factory.md, The save).
void clearFrontier(formats::Save &s, const script::FrontierClears &clears) {
	for (std::size_t id = 0; id < s.frontier.size(); ++id) {
		if ((clears.records[id / 8] >> id % 8 & 1) != 0) {
			s.frontier[id] = 0;
		} else if ((clears.ones[id / 8] >> id % 8 & 1) != 0) {
			s.frontier[id] = 1;
		}
		s.frontier[id] = clears.values[id].value_or(s.frontier[id]);
	}
	s.factoryBits = static_cast<std::uint8_t>((s.factoryBits & ~clears.factory) | clears.factorySet);
	s.hallBits = static_cast<std::uint8_t>(s.hallBits & ~clears.hall);
	s.castleBits = static_cast<std::uint8_t>((s.castleBits & ~clears.castle) | clears.castleSet);
	s.castleVisited = clears.castleVisited != 0 ? 1 : s.castleVisited;
	s.arcadeBits = static_cast<std::uint8_t>((s.arcadeBits & ~clears.arcade) | clears.arcadeSet);
}
}

std::array<std::uint16_t, formats::kFrontierRecords> Game::frontier() const {
	formats::Save s = startSave_ ? *startSave_ : formats::Save{};
	clearFrontier(s, scripts_.frontierClears);
	return s.frontier;
}

formats::Save Game::liveSave() const {
	formats::Save s = startSave_ ? *startSave_ : formats::Save{};
	s.name = playerName_;
	s.trainerId = wild_.trainerId;
	s.gender = scripts_.gender;
	s.look = scripts_.look;
	std::ranges::copy(scripts_.flags, s.flags.begin());
	s.money = wild_.money;
	s.badges = wild_.badges;
	s.store = goodsHeld_.store;
	s.storeSecond = storeSecond_;
	s.storeThird = storeThird_;
	s.storeThirdPairs = storeThirdPairs_;
	s.sealCounts = goodsHeld_.seals;
	s.capsules = goodsHeld_.capsules;
	s.battlePoints = goodsHeld_.points;
	s.clock = {clock_.running, {clock_.last.year, clock_.last.month, clock_.last.day, clock_.last.weekday,
				clock_.last.hour, clock_.last.minute, clock_.last.second}, clock_.days};
	s.poffinCase = poffinCase_;
	s.giftWord = giftWord_;
	s.poffins = formats::poffinsIn(poffinCase_);
	s.patchRecords = gardenRecords(garden_, startSave_ ? std::span<const std::uint8_t>(startSave_->patchRecords)
												  : std::span<const std::uint8_t>{});
	s.phrase = phrase_.phrase;
	s.interviewPhrases = scripts_.interviewPhrases.value_or(s.interviewPhrases);
	s.mailbox = scripts_.mailbox.value_or(s.mailbox);
	s.greetingsUnlocked = phrase_.greetings;
	s.trendyUnlocked = phrase_.trendy;
	s.phraseWallpapers = scripts_.phraseWallpapers.value_or(s.phraseWallpapers);
	s.giftPhrase = scripts_.giftPhrase ? 1 : s.giftPhrase;
	s.stoneWord = scripts_.stoneWord.value_or(s.stoneWord);
	script::watch::writeSection(scripts_.watch, s.watch);
	if (scripts_.groups) {
		putGroups(s, *scripts_.groups);
	}
	if (scripts_.geonet) {
		putGeonet(s, *scripts_.geonet);
	}
	if (signature_) {
		std::ranges::copy(*signature_, s.cardCase.begin() + formats::signatureAt);
	}
	clearFrontier(s, scripts_.frontierClears);
	s.dexCaught = wild_.dexCaught;
	s.dexSeen = wild_.dexSeen;
	s.coins = scripts_.coins.value_or(s.coins);  // 680's (script-commands/600-699.md, Commands 678, 681, 680 and 640)
	if (const auto block = script::mapBlockBytes(scripts_, state_.zone)) {
		s.specialSlot = *block;
	}
	s.journal.front() = scripts_.journal;
	s.dexGiven = scripts_.dexGiven ? 1 : 0;
	s.runningShoes = scripts_.runningShoes ? 1 : 0;
	s.poisonSteps = scripts_.poisonSteps;
	s.dexGenders = scripts_.dexGenders ? 1 : 0;
	s.dexLanguages = scripts_.dexLanguages ? 1 : 0;
	s.dexNational = scripts_.section7Mark;
	s.options = scripts_.options;
	s.playHours = wild_.playTime.hours;
	s.playMinutes = wild_.playTime.minutes;
	s.playSeconds = wild_.playTime.seconds;
	return s;
}

rom::Result<std::vector<std::uint8_t>> Game::saveBytes() const {
	if (!startSave_ || saveFile_.empty()) {
		return fail("saving needs the battery save play started from (--save): a new game has none");
	}
	if (wild_.battle) {
		return fail("a battle is on: it cannot be saved");
	}
	if (wild_.evolving) {
		return fail("a Pokémon is evolving: it cannot be saved");
	}
	formats::Save s = *startSave_;
	s.zone = state_.zone;
	s.previousZone = state_.previousZone;
	if (state_.zone < zoneBytes_.size()) {
		s.zoneByte = zoneBytes_[state_.zone];  // as the game's map entry writes it (saves.md, Block 0, 0x12EA)
	}
	s.returnPoint = state_.returnPoint;
	s.bikeGear = state_.fastGear ? 1 : 0;
	s.onBridge = state_.onBridge;
	s.ride = static_cast<std::uint16_t>(state_.ride);
	// The game keeps the Bicycle's music and 703's in one word; 80's and the rest are not in it.
	s.musicOverride = scripts_.heldMusic != 0 ? scripts_.heldMusic
					  : scripts_.music == script::kBikeMusic ? script::kBikeMusic : std::uint16_t{0};
	s.registeredItem = state_.registered;
	if (state_.x < 0 || state_.z < 0 || state_.x > 0xFFFF || state_.z > 0xFFFF) {
		return fail(std::format("the player's tile ({}, {}) cannot be saved", state_.x, state_.z));
	}
	s.x = static_cast<std::uint16_t>(state_.x);
	s.y = static_cast<std::uint16_t>(state_.z);
	s.height = state_.y;
	s.facing = static_cast<std::uint32_t>(state_.facing);
	std::ranges::copy(scripts_.saved, s.variables.begin());
	std::ranges::copy(scripts_.flags, s.flags.begin());
	s.money = wild_.money;
	s.badges = wild_.badges;
	s.store = goodsHeld_.store;
	s.storeSecond = storeSecond_;
	s.storeThird = storeThird_;
	s.storeThirdPairs = storeThirdPairs_;
	s.sealCounts = goodsHeld_.seals;
	s.capsules = goodsHeld_.capsules;
	s.battlePoints = goodsHeld_.points;
	s.clock = {clock_.running, {clock_.last.year, clock_.last.month, clock_.last.day, clock_.last.weekday,
				clock_.last.hour, clock_.last.minute, clock_.last.second}, clock_.days};
	s.poffinCase = poffinCase_;
	s.giftWord = giftWord_;
	s.poffins = formats::poffinsIn(poffinCase_);
	s.patchRecords = gardenRecords(garden_, startSave_ ? std::span<const std::uint8_t>(startSave_->patchRecords)
												  : std::span<const std::uint8_t>{});
	s.phrase = phrase_.phrase;
	s.interviewPhrases = scripts_.interviewPhrases.value_or(s.interviewPhrases);
	s.mailbox = scripts_.mailbox.value_or(s.mailbox);
	s.greetingsUnlocked = phrase_.greetings;
	s.trendyUnlocked = phrase_.trendy;
	s.phraseWallpapers = scripts_.phraseWallpapers.value_or(s.phraseWallpapers);
	s.giftPhrase = scripts_.giftPhrase ? 1 : s.giftPhrase;
	s.stoneWord = scripts_.stoneWord.value_or(s.stoneWord);
	script::watch::writeSection(scripts_.watch, s.watch);
	if (scripts_.groups) {
		putGroups(s, *scripts_.groups);
	}
	if (scripts_.geonet) {
		putGeonet(s, *scripts_.geonet);
	}
	if (signature_) {
		std::ranges::copy(*signature_, s.cardCase.begin() + formats::signatureAt);
	}
	clearFrontier(s, scripts_.frontierClears);
	s.respawn = wild_.respawn;
	s.repel = wild_.repel;
	parts::putRoamers(s, wild_.roamers);
	parts::putRadar(s, wild_.radar);
	s.friendshipSteps = wild_.friendshipSteps;
	s.eggSteps = eggSteps_;
	s.swarmsStarted = scripts_.swarmsStarted ? 1 : 0;
	if (scripts_.dayNumber) {  // a day has passed in play (docs/design/berries.md, A new day)
		s.dayWord = s.swarmWord = *scripts_.dayNumber;
	}
	s.gardenPicks = scripts_.gardenPicks;
	s.honey = scripts_.honey;
	s.pockets = wild_.bag;
	s.currentBox = wild_.boxes.current;
	s.dexCaught = wild_.dexCaught;
	s.dexSeen = wild_.dexSeen;
	s.coins = scripts_.coins.value_or(s.coins);  // 680's (script-commands/600-699.md, Commands 678, 681, 680 and 640)
	if (const auto block = script::mapBlockBytes(scripts_, state_.zone)) {
		s.specialSlot = *block;
	}
	s.journal.front() = scripts_.journal;
	s.dexGiven = scripts_.dexGiven ? 1 : 0;
	s.runningShoes = scripts_.runningShoes ? 1 : 0;
	s.poisonSteps = scripts_.poisonSteps;
	s.dexGenders = scripts_.dexGenders ? 1 : 0;
	s.dexLanguages = scripts_.dexLanguages ? 1 : 0;
	s.dexNational = scripts_.section7Mark;
	s.profileMark = scripts_.profileMark;
	s.clearMark = scripts_.clearMark;
	s.frontierChallenge = scripts_.frontierChallenge;
	if (scripts_.towerPoints) {
		constexpr std::size_t kPastPoints = 2;  // the battle points at + 0 are s.battlePoints
		std::copy(scripts_.towerPoints->begin() + kPastPoints, scripts_.towerPoints->end(),
				  s.towerPoints.begin() + kPastPoints);
	}
	std::array<std::uint32_t, formats::recordCount> records = scripts_.records;
	records[script::kScoreRecord] = scripts_.score;
	auto sealed = formats::writeRecords(startSave_->records, records);
	if (!sealed) {
		return std::unexpected(sealed.error());
	}
	s.records = *sealed;
	s.accessories = scripts_.accessories;
	s.backdrops = scripts_.backdrops;
	s.options = scripts_.options;
	s.playHours = wild_.playTime.hours;
	s.playMinutes = wild_.playTime.minutes;
	s.playSeconds = wild_.playTime.seconds;
	const auto caughtOf = [&](std::uint32_t personality) -> const sim::wild::Catch * {
		const auto it = std::ranges::find(wild_.caught, personality, &sim::wild::Catch::personality);
		return it == wild_.caught.end() ? nullptr : &*it;
	};
	// Each battler is the saved entry with the same personality, trainer id and first species, taken once, but by a
	// copy an evolution left (evolution.md, The copy).
	std::vector<bool> used(startSave_->party.size());
	s.party.clear();
	for (const sim::battle::Battler &b : wild_.party) {
		const std::uint16_t first = sim::evolution::firstSpecies(wild_.evolved, b);
		const bool copy = sim::evolution::isCopy(wild_.evolved, b);
		std::optional<std::size_t> found;
		for (std::size_t i = 0; i < used.size() && !found; ++i) {
			const formats::PartyMember &m = startSave_->party[i];
			if ((copy || !used[i]) && m.personality == b.personality && m.trainerId() == b.trainerId && m.species() == first) {
				found = i;
			}
		}
		if (found) {
			used[*found] = used[*found] || !copy;
			formats::PartyMember m = startSave_->party[*found];
			update(m, b);
			// A nickname given in play (187) goes in with the bit, which is clear when it is the species' name
			// (script-commands/100-199.md, Command 187).
			if (std::ranges::any_of(b.nickname, [](std::uint16_t c) { return c != 0; }) && b.nickname != m.nickname()) {
				auto shown = speciesName(b);
				if (!shown) {
					return std::unexpected(shown.error());
				}
				auto &c = m.section(2);
				for (std::size_t i = 0; i < b.nickname.size(); ++i) {
					put16(&c[2 * i], b.nickname[i]);
				}
				auto &ivs = m.section(1)[0x13];
				ivs = static_cast<std::uint8_t>(b.nickname == *shown ? ivs & ~kNicknamed : ivs | kNicknamed);
			}
			if (const sim::wild::Catch *k = caughtOf(b.personality); k && !b.egg && (m.section(1)[0x13] & kEggBit) != 0) {
				if (auto hatched = hatchedEntry(m, b, *k); !hatched) {
					return std::unexpected(hatched.error());
				}
			}
			if (auto evolved = evolvedEntry(m, b); !evolved) {
				return std::unexpected(evolved.error());
			}
			s.party.push_back(m);
			continue;
		}
		if (const formats::PartyMember *left = savedEntry(b); left && left->battle == formats::PartyMember{}.battle) {
			// Taken back from the save's Day Care: its box entry, with the battle values a caught one starts with.
			formats::PartyMember m = *left;
			std::ranges::copy(caughtTail, m.battle.begin() + kTailAt);
			update(m, b);
			if (auto evolved = evolvedEntry(m, b); !evolved) {
				return std::unexpected(evolved.error());
			}
			s.party.push_back(m);
			continue;
		}
		const auto traded = std::ranges::find(wild_.traded, b.personality, &sim::trade::Traded::personality);
		const sim::wild::Catch *k = caughtOf(b.personality);
		if (!k && traded == wild_.traded.end()) {
			return fail(std::format("species {} is in neither the save, the catches nor the trades", b.species));
		}
		auto m = k ? caughtEntry(b, *k) : tradedEntry(b, *traded);
		if (!m) {
			return std::unexpected(m.error());
		}
		if (auto evolved = evolvedEntry(*m, b); !evolved) {
			return std::unexpected(evolved.error());
		}
		s.party.push_back(*m);
	}
	// The letters given and taken in play (docs/design/mail.md).
	for (std::size_t i = 0; i < s.party.size(); ++i) {
		for (const formats::HeldMail &letter : scripts_.letters) {
			if (letter.personality == s.party[i].personality) {
				std::ranges::copy(sim::mailbox::heldRecord(letter, s.party[i].item()),
								  s.party[i].battle.begin() + formats::kHeldMailAt);
			}
		}
	}
	// Their Ball Capsules (docs/design/ball-capsules.md).
	for (formats::PartyMember &m : s.party) {
		for (const formats::HeldCapsule &held : scripts_.heldCapsules) {
			if (held.personality == m.personality) {
				m.battle[formats::kHeldCapsuleAt] = held.number;
				std::ranges::copy(held.design, m.battle.begin() + formats::kHeldDesignAt);
			}
		}
	}
	// The ribbons 561 gave (script-commands/500-599.md, Commands 560, 561 and 563).
	for (std::size_t i = 0; i < s.party.size(); ++i) {
		formats::PartyMember &m = s.party[i];
		if (sim::evolution::isCopy(wild_.evolved, wild_.party[i])) {
			continue;  // it has none of the evolved one's (evolution.md, The copy)
		}
		for (const script::RibbonKept &k : scripts_.ribbonsKept) {
			if (const auto bit = script::ribbonBit(k.field); bit && k.personality == m.personality) {
				const auto [section, at] = kRibbonWords[bit->run];
				m.section(section)[at + bit->bit / 8] = static_cast<std::uint8_t>(m.section(section)[at + bit->bit / 8] |
																				   1u << bit->bit % 8);
			}
		}
	}
	if (auto left = dayCareEntries(s); !left) {
		return std::unexpected(left.error());
	}
	// The boxes (docs/design/boxes.md): a save's entry as it was; a Pokémon put there in play from its saved entry, its
	// catch or its trade, without the battle values.
	for (std::size_t i = 0; i < s.boxes.size() && i < wild_.boxes.slots.size(); ++i) {
		const sim::boxes::Slot &slot = wild_.boxes.slots[i];
		s.boxes[i].reset();
		if (const auto *saved = std::get_if<sim::boxes::Saved>(&slot)) {
			if (saved->slot >= startSave_->boxes.size() || !startSave_->boxes[saved->slot]) {
				return fail(std::format("box slot {} holds the save's empty slot {}", i, saved->slot));
			}
			s.boxes[i] = startSave_->boxes[saved->slot];
			continue;
		}
		const auto *b = std::get_if<sim::battle::Battler>(&slot);
		if (!b) {
			continue;
		}
		const sim::wild::Catch *k = caughtOf(b->personality);
		const auto traded = std::ranges::find(wild_.traded, b->personality, &sim::trade::Traded::personality);
		const formats::PartyMember *was = savedEntry(*b);
		if (!was && !k && traded == wild_.traded.end()) {
			return fail(std::format("species {} in box slot {} is in neither the save, the catches nor the trades",
									b->species, i));
		}
		auto m = was ? rom::Result<formats::PartyMember>(*was) : k ? caughtEntry(*b, *k) : tradedEntry(*b, *traded);
		if (!m) {
			return std::unexpected(m.error());
		}
		update(*m, *b);
		if (auto evolved = evolvedEntry(*m, *b); !evolved) {
			return std::unexpected(evolved.error());
		}
		m->battle = {};
		s.boxes[i] = *m;
	}
	// The game clear's save (script-commands/100-199.md, Command 176) keeps a first clear's time, and adds the party to
	// the Hall of Fame.
	if (scripts_.screen == script::Screen::GameClear && scripts_.firstClear) {
		s.fameEntered = sim::clock::seconds(now());
	}
	// Chatot's cry as the scripts have it (92), section 22.
	if (scripts_.chatter.size() == s.chatotCry.samples.size()) {
		s.chatotCry.recorded = true;
		std::ranges::copy(scripts_.chatter, s.chatotCry.samples.begin());
	}
	auto out = formats::writeSave(saveFile_, s);
	if (out && scripts_.screen == script::Screen::GameClear) {
		const formats::FameDate today{date_[0], date_[1], date_[2]};  // the year from 2000
		if (auto added = formats::addFameEntry(*out, s.party, today, scripts_.firstClear); !added) {
			return std::unexpected(added.error());
		}
	}
	return out;
}

rom::Result<std::vector<formats::FameEntry>> Game::fameRecords() const {
	return saveFile_.empty() ? std::vector<formats::FameEntry>{} : formats::readFameRecords(saveFile_);
}

rom::Result<void> Game::closeHall() {
	if (scripts_.screen != script::Screen::HallOfFame) {
		return std::unexpected(rom::Error{"the Hall of Fame's records are not open"});
	}
	scripts_.screen.reset();
	return {};
}

}  // namespace pt::apps
