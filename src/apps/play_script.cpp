// What the scripts read from the game each frame, and the zone's level scripts.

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
#include "script/sizes.h"
#include "script/looks.h"
#include "script/score.h"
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

// The player's tile as command 105 reads it; none off the 16-bit range.
std::optional<std::array<std::uint16_t, 2>> tileOf(const sim::FieldState &state) {
	if (state.x < 0 || state.z < 0 || state.x > 0xFFFF || state.z > 0xFFFF) {
		return std::nullopt;
	}
	return std::array{static_cast<std::uint16_t>(state.x), static_cast<std::uint16_t>(state.z)};
}

// A warping use's fades (apps::useFade); none for a use that does not warp.
std::optional<UseFadeFrames> fadeFramesOf(sim::PartyUse use) {
	switch (use) {
	case sim::PartyUse::EscapeRope: return kRopeFadeFrames;
	case sim::PartyUse::Dig: return kDigFadeFrames;
	case sim::PartyUse::Teleport: return kTeleportFadeFrames;
	case sim::PartyUse::Fly: return kFlyFadeFrames;
	case sim::PartyUse::Defog:
	case sim::PartyUse::Flash: case sim::PartyUse::Chatter:
	case sim::PartyUse::SweetScent: break;
	}
	return std::nullopt;
}

}  // namespace

UseFade useFade(const sim::FieldState &state, std::optional<std::uint64_t> ropeEndedOn) {
	// The level after `frames` frames of a fade of `steps` steps from black or white's other side.
	const auto level = [](std::uint64_t frames, std::uint32_t steps = kUseFadeSteps) {
		const std::uint64_t done = std::min<std::uint64_t>(frames / kUseFadeStepFrames, steps);
		return static_cast<std::uint8_t>(kFadeLevels * done / steps);
	};
	// Fading in from `from` in `steps` steps and back out from `back` (none: not yet).
	const auto fade = [&](std::uint16_t e, std::uint16_t from, std::optional<std::uint16_t> back,
						  std::uint32_t steps = kUseFadeSteps) {
		if (e < from) {
			return std::uint8_t{0};
		}
		if (!back || e < *back) {
			return level(e - from, steps);
		}
		return static_cast<std::uint8_t>(kFadeLevels - level(e - *back));
	};
	if (state.partyUse) {
		const std::optional<UseFadeFrames> at = fadeFramesOf(state.partyUse->use);
		if (!at) {
			return {};
		}
		const std::uint16_t e = state.partyUse->elapsed;
		const std::uint8_t out = fade(e, at->out, at->outBack, at->outSteps);
		const std::uint8_t warp = fade(e, at->warp, at->warpBack);
		return at->warpWhite ? UseFade{out, warp} : UseFade{std::max(out, warp), 0};
	}
	if (!ropeEndedOn || state.frames < *ropeEndedOn) {
		return {};
	}
	// The rope's white goes back from the frame it ended on.
	const std::uint64_t since = state.frames - *ropeEndedOn;
	return {0, static_cast<std::uint8_t>(kFadeLevels - level(std::min<std::uint64_t>(since + 1, kFadeLevels)))};
}

void giveFrontier(script::Input &input, const formats::Save *save) {
	const formats::Save none;
	const formats::Save &s = save ? *save : none;
	input.towerBest = s.frontier[0];
	input.frontierMarks = s.frontierMarks;
	input.frontierByte = s.frontierByte;
	input.towerPoints = s.towerPoints;
	input.frontierRecords = s.frontier;
	input.castleBits = s.castleBits;
	input.arcadeBits = s.arcadeBits;
	input.towerRoom = s.towerRoom;
	input.towerStored = s.towerStored;
	input.linkKind = s.linkKind;
}

void giveUsedRecords(script::Input &input, const formats::Save *save) {
	input.usedRecords = save ? save->usedRecords : 0;
	input.usedPhotos = save ? save->usedPhotos : 0;
}

void giveMails(script::Input &input, const formats::Save *save) {
	input.mails = save ? static_cast<std::uint16_t>(std::ranges::count_if(save->mailbox, formats::holdsMail)) : 0;
}

void giveFameEntries(script::Input &input, const formats::Save *save) {
	constexpr std::uint32_t kLow16 = 0xFFFF;
	if (!save)
		input.fameEntries = 0;
	else if (save->fameEntries)
		input.fameEntries = static_cast<std::uint16_t>(*save->fameEntries & kLow16);
	else
		input.fameEntries = std::nullopt;
}

std::uint8_t savedStars(const sim::wild::DexBits &caught, const sim::wild::DexBits &seen, std::span<const std::uint16_t> starValues,
						std::uint32_t starWord) {
	// The species the Pokédex count skips, the count that passes, the even indexes tested and their bar, and the word's
	// bits and bar (the explainer's card-stars.txt, `likely`; script-commands/700-799.md, Command 702).
	constexpr std::array<std::uint16_t, 11> kSkipped{151, 249, 250, 251, 385, 386, 489, 490, 491, 492, 493};
	constexpr std::uint16_t kSpecies = 493, kDexBar = 482, kValueBar = 100, kValuesTested = 10;
	constexpr std::uint32_t kWordBits = 0xFFFFF, kWordBar = 50;
	std::uint16_t dex = 0;
	for (std::uint16_t n = 1; n <= kSpecies; ++n) {
		const std::size_t bit = n - 1u;
		const bool both = (caught[bit / 8] & seen[bit / 8]) >> bit % 8 & 1;
		dex = static_cast<std::uint16_t>(dex + (both && !std::ranges::contains(kSkipped, n)));
	}
	bool values = false;
	for (std::size_t i = 0; i < starValues.size() && i < kValuesTested; i += 2) {
		values = values || starValues[i] >= kValueBar;
	}
	return static_cast<std::uint8_t>((dex >= kDexBar) + values + ((starWord & kWordBits) >= kWordBar));
}

std::uint16_t travellingPartner(const script::ScriptState &scripts) {
	constexpr std::uint16_t kPartnerVariable = 0x403F;
	const bool companion = script::flag(scripts, script::kCompanionFlag).value_or(false);
	return companion ? script::variable(scripts, kPartnerVariable).value_or(0) : 0;
}

// 574's waiting gift (script-commands/500-599.md, Command 574): a new game's none, and from a save its first slot. An
// item gift (type 3) can be received when the bag has room for its item, and its lines are bank 379's entries 9 and 5;
// the other types' are not known, and 574 then fails as with no gift given (O154), as it does when the bag cannot say.
std::optional<script::MysteryGift> mysteryGiftOf(const formats::Save *save, const sim::bag::Bag &bag,
															   std::span<const std::uint8_t> pockets) {
	constexpr std::uint16_t kItemGift = 3, kLinesBank = 379, kReceivedEntry = 9, kFailedEntry = 5;
	if (!save || save->giftType == 0) {
		return script::MysteryGift{};
	}
	if (save->giftType != kItemGift) {
		return std::nullopt;
	}
	auto fits = sim::bag::room(bag, pockets, save->giftItem, 1);
	if (!fits) {
		return std::nullopt;
	}
	return script::MysteryGift{kItemGift, *fits, kLinesBank, kReceivedEntry, kLinesBank, kFailedEntry};
}

void giveBoxMembers(script::Input &input, const formats::Save *save, const sim::boxes::Boxes &boxes) {
	std::vector<std::optional<script::BoxMember>> members(script::kBoxSlots);
	for (std::size_t i = 0; i < boxes.slots.size() && i < members.size(); ++i) {
		const sim::boxes::Slot &slot = boxes.slots[i];
		if (const auto *saved = std::get_if<sim::boxes::Saved>(&slot);
			saved && save && saved->slot < save->boxes.size() && save->boxes[saved->slot]) {
			const formats::PartyMember &m = *save->boxes[saved->slot];
			members[i] = script::BoxMember{static_cast<std::uint16_t>(m.trainerId()), m.egg(), m.nickname(), m.species(),
											m.form()};
		} else if (const auto *b = std::get_if<sim::battle::Battler>(&slot)) {
			members[i] = script::BoxMember{static_cast<std::uint16_t>(b->trainerId), b->egg, b->nickname, b->species,
											b->form};
		}
	}
	input.boxMembers = std::move(members);
}

namespace {

// A message's characters and layout codes, or none where it holds a command.
std::optional<std::vector<std::uint16_t>> plainCodes(std::span<const formats::Token> tokens) {
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : tokens) {
		if (t.kind == formats::Token::Kind::Command) {
			return std::nullopt;
		}
		out.push_back(t.code);
	}
	return out;
}

}  // namespace

std::optional<std::array<std::vector<std::uint16_t>, 4>> fixedPhraseWords(
	const formats::Message &phrase, const formats::Message &slots,
	const std::function<const formats::Message *(std::uint16_t)> &wordText) {
	constexpr std::uint16_t kSlotCommand = 0x11C;  // a word slot, its first parameter the slot (text.md)
	constexpr std::size_t kSlots = 4;
	const auto whole = plainCodes(phrase.tokens);
	if (!whole) {
		return std::nullopt;
	}
	// The characters after each slot, up to the next.
	std::array<std::vector<std::uint16_t>, kSlots> after{};
	std::size_t slot = 0;
	for (std::size_t i = 0; i < slots.tokens.size(); ++i) {
		const formats::Token &t = slots.tokens[i];
		if (t.kind == formats::Token::Kind::Command) {
			if (t.code != kSlotCommand || t.params.empty() || t.params[0] != slot || slot >= kSlots) {
				return std::nullopt;
			}
			++slot;
		} else if (slot == 0) {
			return std::nullopt;  // characters before the first slot: not this phrase's shape
		} else {
			after[slot - 1].push_back(t.code);
		}
	}
	if (slot != kSlots) {
		return std::nullopt;
	}
	// Each slot's text: up to where its following characters start (the last: up to the end, which they must be).
	std::array<std::vector<std::uint16_t>, kSlots> pieces{};
	auto rest = std::span<const std::uint16_t>(*whole);
	for (std::size_t s = 0; s < kSlots; ++s) {
		const bool last = s + 1 == kSlots;
		const auto found = last ? std::ranges::subrange(rest.last(std::min(rest.size(), after[s].size())))
								: std::ranges::search(rest, after[s]);
		if ((last && !std::ranges::equal(found, after[s])) || (!last && found.empty() && !after[s].empty())) {
			return std::nullopt;
		}
		pieces[s].assign(rest.begin(), found.begin());
		rest = rest.subspan(static_cast<std::size_t>(found.end() - rest.begin()));
	}
	std::array<std::vector<std::uint16_t>, kSlots> out{};
	for (std::uint16_t id = 0; const formats::Message *text = wordText(id); ++id) {
		const auto codes = plainCodes(text->tokens);
		for (std::size_t s = 0; codes && s < kSlots; ++s) {
			if (*codes == pieces[s]) {
				out[s].push_back(id);
			}
		}
		if (id == std::numeric_limits<std::uint16_t>::max()) {
			break;
		}
	}
	return out;
}

script::GroupRecords groupsFrom(const formats::Save &save) {
	static_assert(formats::groupRecords == script::kGroupRecords && formats::groupNameLength == script::kGroupNameLength);
	script::GroupRecords out{};
	for (std::size_t r = 0; r < out.size(); ++r) {
		const formats::GroupRecord &g = save.groups[r];
		out[r] = script::GroupRecord{g.group, g.leader, g.gender, g.version, g.id, g.word};
	}
	return out;
}

void putGroups(formats::Save &save, const script::GroupRecords &groups) {
	for (std::size_t r = 0; r < groups.size(); ++r) {
		const script::GroupRecord &g = groups[r];
		save.groups[r] = formats::GroupRecord{g.group, g.leader, g.gender, g.version, g.id, g.word};
	}
}

script::GeonetRecord geonetFrom(const formats::Save &save) {
	static_assert(formats::geonetBytes - formats::geonetMarksAt == script::kGeonetMarkBytes);
	script::GeonetRecord out;
	out.country = save.geonet[formats::geonetCountryAt];
	out.region = save.geonet[formats::geonetRegionAt];
	std::copy_n(save.geonet.begin() + formats::geonetMarksAt, script::kGeonetMarkBytes, out.marks.begin());
	return out;
}

void putGeonet(formats::Save &save, const script::GeonetRecord &geonet) {
	save.geonet[formats::geonetCountryAt] = geonet.country;
	save.geonet[formats::geonetRegionAt] = geonet.region;
	std::ranges::copy(geonet.marks, save.geonet.begin() + formats::geonetMarksAt);
}

script::Input Game::scriptInput(const sim::FieldState &state, const script::ScriptState &scripts, bool out, bool press,
							   std::uint16_t pad) const {
	const auto fighters = static_cast<std::uint8_t>(std::count_if(
		wild_.party.begin(), wild_.party.end(), [](const sim::battle::Battler &b) { return sim::battle::able(b); }));
	const std::uint16_t partner = travellingPartner(scripts);
	script::Input told{out, press, state.motion == sim::Motion::Stand,
					   [&state](std::uint16_t id) { return sim::movementOf(state, id); },
					   trainerKind_, fighters, partner, trainerText_, pad, tileOf(state)};
	told.badges = wild_.badges;
	told.hatched = static_cast<std::uint8_t>(
		std::ranges::count(wild_.party, false, &sim::battle::Battler::egg));
	told.partySpecies.emplace();
	told.partyMoves.emplace();
	told.partyForms.emplace();
	told.partyGenders.emplace();
	told.partyRelearns.emplace();
	told.partyTypes.emplace();
	told.partySizeKeys.emplace();
	told.partyTutorBits.emplace();
	told.partyTrainerIds.emplace();
	for (const sim::battle::Battler &b : wild_.party) {
		told.partySpecies->push_back(b.egg ? 0 : b.species);
		told.partyTrainerIds->push_back(static_cast<std::uint16_t>(b.trainerId));
		told.partyMoves->push_back(b.moves);
		told.partyForms->push_back(b.form);
		told.partyGenders->push_back(sim::battle::genderOf(b, wildWorld_->battle));
		told.partyRelearns->push_back(relearnable(b).empty() ? 0 : 1);
		constexpr std::uint16_t kArceus = 493;  // Multitype takes its plate's type (script-commands/500-599.md, Command 584)
		const bool plated = b.species == kArceus && b.ability == sim::battle::raw(sim::battle::Ability::Multitype) && b.item != 0;
		told.partySizeKeys->push_back(script::sizeKey(b.personality, b.ivs));
		const std::optional<std::size_t> row = b.egg ? std::nullopt : script::tutorRowOf(b.species, b.form);
		told.partyTutorBits->push_back(row && *row < tutorSpecies_.size() ? tutorSpecies_[*row] : script::TutorBits{});
		told.partyTypes->push_back(plated ? std::array{script::kTypesNotRead, script::kTypesNotRead} : b.types);
	}
	told.trainerId = static_cast<std::uint16_t>(wild_.trainerId);  // 585's (save section 1 + 0x14)
	told.phraseWordList = phraseWordList_;
	told.fixedPhrase = fixedPhrase_;
	told.playerName = playerName_;
	told.groupId = groupId_;
	std::uint16_t seen = 0;
	for (std::size_t s = 1; s < regionalDex_.size(); ++s) {
		seen = static_cast<std::uint16_t>(seen + (regionalDex_[s] != 0 && (wild_.dexSeen[(s - 1) / 8] >> (s - 1) % 8 & 1)));
	}
	told.regionalSeen = seen;
	// 288 counts the seen bits of species 1-493 (script-commands/300-399.md, Command 288).
	constexpr std::size_t kLastSpecies = 493;
	std::uint16_t seenAll = 0;
	for (std::size_t s = 1; s <= kLastSpecies; ++s) {
		seenAll = static_cast<std::uint16_t>(seenAll + (wild_.dexSeen[(s - 1) / 8] >> (s - 1) % 8 & 1));
	}
	told.seen = seenAll;
	// 289 and 291 count the species with both bits set; 291 leaves kUnratedSpecies out (script-commands/200-299.md,
	// Commands 289 and 291).
	constexpr std::array<std::uint16_t, 11> kUnratedSpecies{151, 249, 250, 251, 385, 386, 489, 490, 491, 492, 493};
	std::uint16_t caught = 0, rated = 0;
	for (std::uint16_t s = 1; s <= kLastSpecies; ++s) {
		const std::size_t at = (s - 1u) / 8, bit = (s - 1u) % 8;
		if ((wild_.dexCaught[at] >> bit & 1) != 0 && (wild_.dexSeen[at] >> bit & 1) != 0) {
			++caught;
			rated = static_cast<std::uint16_t>(rated + (std::ranges::find(kUnratedSpecies, s) == kUnratedSpecies.end()));
		}
	}
	told.caught = caught;
	told.ratedCaught = rated;
	told.zone = state.zone;
	giveFrontier(told, startSave_ ? &*startSave_ : nullptr);
	if (auto copies = facilityParty(wild_.party, wildWorld_->battle))  // else 151 refuses: no party given
		told.facilityParty = std::move(*copies);
	static_assert(script::kSealKinds == sim::mart::kSealKinds);
	// The seal case for 148: the shops' holdings, as the save gave them and the shops changed them.
	told.sealCase.emplace();
	for (std::uint16_t seal = 1; seal <= script::kSealKinds; ++seal) {
		told.sealCase->stored[seal - 1u] = goodsHeld_.seals[seal - 1u];
		told.sealCase->held[seal - 1u] = static_cast<std::uint16_t>(sim::mart::sealsHeld(goodsHeld_, seal));
	}
	// 791's height: the player's record keeps twice the tiles (+ 0x68; script-commands/800-899.md, Command 824), and a
	// tile is 1 << 16 of the 20.12 height.
	constexpr int kHalfTileShift = 15;
	told.playerGridHeight = state.y >> kHalfTileShift;
	told.previousZone = state.previousZone;
	told.onBicycle = state.ride == sim::Ride::Bike;
	told.money = wild_.money;
	told.filledBoxSlots = filledBoxSlots(wild_);
	told.partyConditions = partyConditions(wild_);
	told.returnZone = static_cast<std::uint16_t>(state.returnPoint.zone);  // 16 bits, as 284 reads it
	told.returnPoint = returnWarp(state.returnPoint);
	told.facing = static_cast<std::uint8_t>(state.facing);
	// 524's word: the talked-to person's event word 6 (script-commands/500-599.md, Command 524).
	if (state.talking) {
		if (const auto e = world_->talkEvent(state.zone, *state.talking)) {
			told.talkerKind = e->kind;
		}
		// 155's movement code: the talked-to person's, as the field keeps it (script-commands/100-199.md, Command 155).
		const auto talker = std::ranges::find(state.people, *state.talking, &sim::Person::index);
		if (talker != state.people.end()) {
			told.talkerMovement = talker->movement;
		}
	}
	told.fieldSeed = wild_.field.state;
	told.frontierScene = [this](std::uint8_t k) -> std::optional<formats::frontier::Scene> {
		return k < frontierData_.scenes.size() ? std::optional(frontierData_.scenes[k]) : std::nullopt;
	};
	told.towerPartnerLooks = frontierData_.partnerLooks;
	told.towerSets = script::Input::FacilitySets{frontierData_.towerTrainers, frontierData_.towerSets};
	told.classLooks = frontierData_.classLooks;
	told.factoryPoints = frontierData_.factoryPoints;
	told.speciesTypes = frontierData_.speciesTypes;
	told.sceneAnimation = [this](std::uint16_t set, std::uint16_t sequence) {
		return frontierData_.animations.of(set, sequence);
	};
	told.weather = state.weather;  // 789's
	told.hour = hour_;
	// The zone's music by the hour, night from 20:00 to 3:59 (script-commands/700-799.md, The Villa), or 80's.
	constexpr std::uint8_t kNightFrom = 20, kNightUntil = 4;
	const bool night = hour_ >= kNightFrom || hour_ < kNightUntil;
	if (scripts.music) {
		told.fieldMusic = *scripts.music;
	} else if (state.zone < zoneMusic_.size()) {
		told.fieldMusic = zoneMusic_[state.zone][night ? 1 : 0];
	}
	// 566's place: the zone header's +0x12 low byte (script-commands/500-599.md, Command 566).
	if (state.zone < wildWorld_->zonePlaces.size()) {
		told.place = wildWorld_->zonePlaces[state.zone];
	}
	// The date with its weekday, 0 Sunday: 1 January 2000 was a Saturday (script-commands/500-599.md, Command 564).
	constexpr std::uint32_t kWeekdayOfDayZero = 6, kWeekdays = 7;
	if (const auto days = sim::new_game::dayCount({date_[0], date_[1], date_[2]})) {
		told.date = std::array<std::uint8_t, 4>{static_cast<std::uint8_t>((kWeekdayOfDayZero + *days) % kWeekdays),
												date_[2], date_[1], date_[0]};
		told.clockSeconds = sim::clock::seconds(clock_.last);  // 803's: the last reading the field ticked on
	}
	// 642's: the save's birth date, or a new game's (sim::new_game::Firmware).
	told.birthday = startSave_ ? startSave_->birthday
							   : std::array<std::uint8_t, 2>{sim::new_game::Firmware{}.birthMonth,
															 sim::new_game::Firmware{}.birthDay};
	std::uint8_t fit = 0;
	for (std::size_t i = 0; i < wild_.party.size() && i < 6; ++i) {
		if (sim::battle::able(wild_.party[i])) {
			fit = static_cast<std::uint8_t>(fit | 1u << i);
		}
	}
	told.fitSlots = fit;
	constexpr std::uint32_t kLowHalf = 0xFFFF;
	std::uint8_t players = 0;
	for (std::size_t i = 0; i < wild_.party.size() && i < 6; ++i) {
		if ((wild_.party[i].trainerId & kLowHalf) == (wild_.trainerId & kLowHalf)) {
			players = static_cast<std::uint8_t>(players | 1u << i);
		}
	}
	told.playersSlots = players;
	told.infected = infected_;
	// 300's status (game-scripts.md, The SAVE script): a save exists, or none does.
	told.saveStatus = static_cast<std::uint8_t>(saveFile_.empty() ? 1 : 3);
	told.flagOf = [&](std::uint16_t id) { return sim::flagOf(state, id); };
	told.soundOf = soundOf_;
	told.originOf = [this](std::uint16_t zone) -> std::optional<script::Origin> {
		const sim::distortion::Zone *z = distortionZone(zone);
		if (z == nullptr) {
			return std::nullopt;
		}
		return script::Origin{static_cast<std::uint16_t>(z->origin.x), static_cast<std::uint16_t>(z->origin.z)};
	};
	told.doorAt = [&](std::uint16_t x, std::uint16_t z) -> std::optional<std::uint16_t> {
		auto door = world_->doorAt(state.zone, x, z, doorModels_);
		return door ? *door : std::nullopt;  // a grid that cannot be read has no door; moving on it fails first
	};
	told.pcProp = [&]() -> std::optional<script::PropAt> {
		auto pc = world_->propNear(state.zone, state.x, state.z, script::kPcModels);
		return pc ? *pc : std::nullopt;  // a grid that cannot be read has no PC
	};
	// 368's switch under the player (script-commands/300-399.md, Command 368); a grid that cannot be read has none.
	auto waterSwitch = world_->propOn(state.zone, state.x, state.z, script::kWaterSwitches);
	told.waterSwitch = waterSwitch && *waterSwitch ? **waterSwitch : std::uint16_t{0};
	told.cryOf = cryOf_;
	told.scorePoints = scorePoints_;
	told.eggReady = sim::eggs::ready(wild_.party).has_value();
	told.recordCaps = recordCaps_;
	told.prizes = prizes_;
	told.accessoryFinds = accessoryFinds_;
	told.gardenSpecies = gardenSpecies_;
	told.regionalNumbers = regionalDex_;
	told.speciesHeights = heights_;
	told.contestEntrants = contestEntrants_;
	told.ribbonFields = ribbonFields_;
	told.rematchRows = rematchRows_;
	told.mapBlockBits = mapBlockBits_;
	told.strollTable = strollTable_;
	told.dexSeen = wild_.dexSeen;
	told.tutorMoves = tutorMoves_;
	told.footprints = footprints_;
	told.partyRibbons = partyRibbonWords(wild_.party, startSave_ ? std::span<const formats::PartyMember>(startSave_->party)
																   : std::span<const formats::PartyMember>{},
										 scripts.ribbonsKept);
	std::vector<std::uint16_t> effort;
	for (const sim::battle::Battler &b : wild_.party) {
		effort.push_back(static_cast<std::uint16_t>(std::accumulate(b.effort.begin(), b.effort.end(), 0)));
	}
	told.partyEffort = std::move(effort);
	told.memberNote = [this](std::uint16_t slot) { return memberNote(slot); };
	told.tradeWanted = tradeWanted_;
	std::vector<std::uint8_t> friendship;
	for (const sim::battle::Battler &b : wild_.party) {
		friendship.push_back(b.friendship);
	}
	told.partyFriendship = std::move(friendship);
	std::vector<std::uint8_t> levels;
	for (const sim::battle::Battler &b : wild_.party) {
		levels.push_back(b.egg ? 0 : b.level);
	}
	told.partyLevels = std::move(levels);
	constexpr std::uint32_t kNatures = 25;
	std::vector<std::uint8_t> natures;
	std::vector<std::uint16_t> held;
	for (const sim::battle::Battler &b : wild_.party) {
		natures.push_back(b.egg ? 0 : static_cast<std::uint8_t>(b.personality % kNatures));
		held.push_back(b.species);
	}
	told.partyNatures = std::move(natures);
	told.partyHeldSpecies = std::move(held);
	std::vector<std::uint16_t> items;
	for (const sim::battle::Battler &b : wild_.party) {
		items.push_back(b.item);
	}
	told.partyHeldItems = std::move(items);  // 797's and 798's
	// Section 12's store as held (goods bought go in it), and its count as saved or a new game's 0.
	told.battlePoints = goodsHeld_.points;  // 663-666's
	told.storeFree = static_cast<std::uint8_t>(std::ranges::count(goodsHeld_.store, std::uint8_t{0}));
	told.friendCount = startSave_ ? startSave_->friends : 0;  // read only: a new game has none
	told.storeListsFree = std::array<std::uint8_t, 2>{
		static_cast<std::uint8_t>(std::ranges::count(storeSecond_, std::uint8_t{0})),
		static_cast<std::uint8_t>(std::ranges::count(storeThird_, std::uint8_t{0}))};
	told.section12Count = startSave_ ? startSave_->starWord : 0;
	told.savedStars = savedStars(wild_.dexCaught, wild_.dexSeen,
								 startSave_ ? std::span<const std::uint16_t>(startSave_->starValues)
											: std::span<const std::uint16_t>{},
								 startSave_ ? startSave_->starWord : 0);
	// 727's bit as saved, or a new game's 0; 726 played sets it (serveAtOnce), but it is not written (O133).
	told.extraSaveMade = startSave_ && startSave_->extraSaveMade;
	// 805's count of extra block 1 as saved; a new game's, and 726's new block, have none.
	told.hallSpecies = startSave_ ? startSave_->hallSpecies : std::uint16_t{0};
	// 596's answer from section 32 as saved (script-commands/500-599.md, Command 596); a new game's is empty.
	told.transferFull = startSave_ && startSave_->transferFull;
	giveDayCare(told);  // 447's egg and the Day Care's slots
	giveUsedRecords(told, startSave_ ? &*startSave_ : nullptr);
	giveFameEntries(told, startSave_ ? &*startSave_ : nullptr);
	giveMails(told, startSave_ ? &*startSave_ : nullptr);
	giveBoxMembers(told, startSave_ ? &*startSave_ : nullptr, wild_.boxes);
	const auto saved = startSave_ ? std::span<const formats::PartyMember>(startSave_->party)
								  : std::span<const formats::PartyMember>{};
	told.partyEventSlots = partyEventSlots(wild_.party, saved);
	told.partyBadSlots = partyBadSlots(wild_.party, saved);
	told.ribbonCount = partyRibbonCount(wild_.party, saved);
	// 644's count: the started save's list before its first 0xFF, or a new game's 0; Unown caught in play are not added
	// (O139).
	told.unownSeen = startSave_ ? static_cast<std::uint8_t>(std::ranges::find(startSave_->unownSeen,
																			   formats::noUnownForm) -
															startSave_->unownSeen.begin())
								: std::uint8_t{0};
	// 573 of kind 3 finds the ship beside the player (script-commands/500-599.md, Command 573); kind 2's boat is never
	// found (O137). A grid that cannot be read has no ship.
	const std::array shipXs{state.x + script::kShipAreaX[0], state.x + script::kShipAreaX[1]};
	const std::array shipZs{state.z + script::kShipAreaZ[0], state.z + script::kShipAreaZ[1]};
	const auto ship = world_->propIn(state.zone, shipXs, shipZs, script::kShipModels);
	told.sailProps = ship && *ship ? std::uint8_t{1u << script::kSailShip} : std::uint8_t{0};
	if (scripts.gender < script::kLookGenders) {
		told.looks = looks_.looks[scripts.gender];
		told.offeredLooks = script::offeredLooks(looks_, wild_.trainerId, scripts.gender);
	}
	giveBag(told, wild_.bag, wildWorld_->itemPockets);
	if (const auto patch = talkedPatch(state)) {
		told.berryTree = treeOf(garden_, *patch);
	}
	told.memberGenes = [this](std::uint16_t slot) -> std::optional<script::MemberGenes> {
		constexpr std::uint32_t kIvBits = 0x3FFFFFFF;  // the IV word's six values; bits 30 and 31 are the egg and name marks
		if (slot >= wild_.party.size()) {
			return std::nullopt;
		}
		return script::MemberGenes{wild_.party[slot].species, wild_.party[slot].ivs & kIvBits};
	};
	told.poffinsHeld = formats::poffinsIn(poffinCase_);
	// Today's swarm: the save's word picks a zone, and its record's first swarm species (script-commands/200-299.md,
	// Command 227). None with no save, as the word is the save's.
	if (startSave_) {
		const std::uint16_t zone = swarmZones_[startSave_->swarmWord % swarmZones_.size()];
		const std::uint16_t record = wildWorld_->zoneRecords[zone];
		if (record < wildWorld_->records.size() && wildWorld_->records[record]) {
			told.swarm = std::array<std::uint16_t, 2>{zone, wildWorld_->records[record]->swarm[0]};
		}
	}
	told.mysteryGift = mysteryGiftOf(startSave_ ? &*startSave_ : nullptr, wild_.bag, wildWorld_->itemPockets);
	return told;
}

rom::Result<void> Game::giratinaForms(std::vector<sim::battle::Battler> &party, script::GiratinaForms rule) const {
	if (!sim::form::setGiratinaForms(party, rule, wildWorld_->battle.species, formRecords_)) {
		return std::unexpected(Error{"Giratina's forms: a form's record is missing"});
	}
	return {};
}

rom::Result<void> Game::runLevel(const sim::FieldState &state, script::ScriptState &scripts,
								 sim::LevelKind kind) const {
	auto number = world_->levelScript(state.zone, kind, scripts);
	if (!number) {
		return std::unexpected(number.error());
	}
	if (!*number) {
		return {};
	}
	return runAtOnce(state, scripts, **number,
					 std::format("zone {}'s level script {} (type {})", state.zone, **number, static_cast<int>(kind)));
}

rom::Result<void> Game::runAtOnce(const sim::FieldState &state, script::ScriptState &scripts, std::uint16_t number,
								  std::string_view what) const {
	std::size_t index = 0;
	// A script that fails is dropped and its error kept, as step does; the field goes on all the same.
	const auto failed = [&](const std::string &why) -> rom::Result<void> {
		scriptError_ = std::format("{}: {}", what, why);
		scripts.contexts.erase(scripts.contexts.begin() + static_cast<std::ptrdiff_t>(index));
		return {};
	};
	const std::uint16_t running = scripts.number;
	if (auto started = world_->startScript(state, scripts, files_, number); !started) {
		return std::unexpected(started.error());
	}
	scripts.number = running;
	index = scripts.contexts.size() - 1;
	auto bytes = files_(scripts.contexts[index].file);
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	const script::Input told = scriptInput(state, scripts, true, false, 0);
	// The game calls the script's step until it ends, so a wait of frames is a call each; a wait on anything else
	// (a message, movement, a key) would never end there.
	auto flow = script::run(scripts, commands_, files_, told, index, *bytes);
	for (std::size_t calls = 0; flow && *flow == script::Flow::Yield && calls < script::kCommandsPerFrame; ++calls) {
		script::Context &c = scripts.contexts[index];
		if (c.until != script::Until::Frames) {
			return failed(std::format("it waits at {:#x} on more than frames", c.position));
		}
		c.wait = 0;
		flow = script::run(scripts, commands_, files_, told, index, *bytes);
	}
	if (!flow) {
		return failed(flow.error().message);
	}
	if (*flow != script::Flow::End) {
		return failed("it never ends");
	}
	scripts.contexts.erase(scripts.contexts.begin() + static_cast<std::ptrdiff_t>(index));
	return {};
}

rom::Result<void> Game::enterZone(sim::FieldState &state, script::ScriptState &scripts) const {
	// A zone entry drops 703's held music, and a warp's rebuilt avatar 201's slope ride (script-commands/700-799.md,
	// Command 703; 200-299.md, Command 201); every map load clears flags 0-63 and variables 0x4000-0x401F (map-load.md).
	scripts.heldMusic = 0;
	scripts.slopeRide = false;
	sim::clearMapLoadFlags(scripts);
	scripts.refused = {};
	if (auto ran = runLevel(state, scripts, sim::LevelKind::Entry); !ran) {
		return ran;
	}
	std::vector<sim::Person> carried;
	std::ranges::copy_if(state.people, std::back_inserter(carried), [](const sim::Person &p) { return p.kept; });
	return world_->enter(state, scripts, carried);
}

rom::Result<void> Game::startField(sim::FieldState &state, script::ScriptState &scripts) const {
	// Between the two, the Distortion World's setup (distortion-world.md, Listed people at a field start).
	auto ran = runLevel(state, scripts, sim::LevelKind::Start);
	auto placed = ran ? world_->placeListed(state, scripts) : ran;
	return placed ? runLevel(state, scripts, sim::LevelKind::Built) : placed;
}

rom::Result<void> Game::fieldStarted() {
	script::ScriptState scripts = scripts_;
	if (auto ran = startField(state_, scripts); !ran) {
		return ran;
	}
	scripts_ = std::move(scripts);
	return {};
}

rom::Result<void> applyItems(sim::bag::Bag &bag, std::span<const std::uint8_t> pockets,
							 std::span<const script::ItemChange> changes) {
	for (const script::ItemChange &c : changes) {
		auto done = c.take ? sim::bag::take(bag, pockets, c.item, c.n) : sim::bag::add(bag, pockets, c.item, c.n);
		if (!done) {
			return done;
		}
	}
	return {};
}

void giveBag(script::Input &input, const sim::bag::Bag &bag, std::span<const std::uint8_t> pockets) {
	input.itemCount = [&bag, pockets](std::uint16_t item, std::span<const script::ItemChange> pending)
		-> rom::Result<std::optional<std::uint16_t>> {
		sim::bag::Bag now = bag;
		if (auto applied = applyItems(now, pockets, pending); !applied) {
			return std::unexpected(applied.error());
		}
		auto held = sim::bag::count(now, pockets, item);
		if (!held) {
			return std::unexpected(held.error());
		}
		return *held != 0 ? std::optional<std::uint16_t>{*held} : std::nullopt;
	};
	// Items past the table read as item 0, as the game reads them (script-commands/100-199.md, Commands 127 and 128).
	input.itemPocket = [pockets](std::uint16_t item) -> rom::Result<std::uint8_t> {
		if (pockets.empty()) {
			return std::unexpected(Error{"there is no item table"});
		}
		return pockets[item < pockets.size() ? item : 0];
	};
	input.pocketHolds = [&bag, pockets](std::uint8_t pocket,
										std::span<const script::ItemChange> pending) -> rom::Result<bool> {
		sim::bag::Bag now = bag;
		if (auto applied = applyItems(now, pockets, pending); !applied) {
			return std::unexpected(applied.error());
		}
		if (pocket >= now.size()) {
			return std::unexpected(Error{std::format("the bag has no pocket {}", pocket)});
		}
		return !now[pocket].empty();
	};
	input.itemRoom = [&bag, pockets](std::uint16_t item, std::uint16_t n,
									 std::span<const script::ItemChange> pending) -> rom::Result<bool> {
		sim::bag::Bag now = bag;
		if (auto applied = applyItems(now, pockets, pending); !applied) {
			return std::unexpected(applied.error());
		}
		return sim::bag::room(now, pockets, item, n);
	};
}

rom::Result<void> Game::chooseTeam(std::optional<std::vector<std::uint8_t>> slots) {
	if (slots && std::ranges::any_of(*slots, [&](std::uint8_t slot) { return slot >= wild_.party.size(); })) {
		return std::unexpected(Error{"the team pick: a slot past the party"});
	}
	if (auto chosen = script::teamPicked(scripts_, std::move(slots)); !chosen) {
		return std::unexpected(Error{"the team pick: " + chosen.error().message});
	}
	return {};
}

rom::Result<void> Game::closeGeonet(std::optional<std::pair<std::uint8_t, std::uint8_t>> registered) {
	if (auto closed = script::geonetClosed(scripts_, registered); !closed) {
		return std::unexpected(Error{"Geonet: " + closed.error().message});
	}
	return {};
}

rom::Result<void> Game::nameGroup(const std::vector<std::uint16_t> &name) {
	if (name.size() >= script::kGroupNameLength) {
		return std::unexpected(Error{std::format("a group name of {} letters", name.size())});
	}
	std::optional<script::GroupText> text;
	if (std::ranges::any_of(name, [](std::uint16_t c) { return c != formats::text::space; })) {
		text = script::GroupText{};  // the letters, the end mark, then 0
		std::ranges::copy(name, text->begin());
		(*text)[name.size()] = script::kGroupNameEnd;
		if (scripts_.groups && (*scripts_.groups)[0].group == *text) {
			text.reset();  // the starting name kept is not taken
		}
	}
	if (auto named = script::groupNamed(scripts_, text); !named) {
		return std::unexpected(Error{"the group's name: " + named.error().message});
	}
	return {};
}

rom::Result<void> Game::closeBagPick(std::uint16_t item) {
	if (scripts_.screen != script::Screen::MulchBag && scripts_.screen != script::Screen::BerryBag) {
		return std::unexpected(Error{"no bag for a mulch or a berry is open"});
	}
	scripts_.screenWords[0] = item;
	scripts_.screen.reset();
	return {};
}

rom::Result<void> Game::closeContestRecord() {
	if (scripts_.screen != script::Screen::ContestRecord) {
		return std::unexpected(Error{"no contest record is open"});
	}
	scripts_.screen.reset();
	return {};
}

rom::Result<void> Game::closeTownMapView() {
	if (scripts_.screen != script::Screen::TownMapView) {
		return std::unexpected(Error{"no Town Map to look at is open"});
	}
	scripts_.screen.reset();
	return {};
}

}  // namespace pt::apps
