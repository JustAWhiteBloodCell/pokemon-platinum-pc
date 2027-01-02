// The game's own state: saved to bytes and loaded from them.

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
#include "script/looks.h"
#include "script/runner.h"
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

void put32(std::vector<std::uint8_t> &out, std::uint32_t v) {
	for (int i = 0; i < 4; ++i) {
		out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
	}
}

std::uint32_t get32(std::span<const std::uint8_t> b, std::size_t at) {
	return static_cast<std::uint32_t>(b[at]) | static_cast<std::uint32_t>(b[at + 1]) << 8 |
		   static_cast<std::uint32_t>(b[at + 2]) << 16 | static_cast<std::uint32_t>(b[at + 3]) << 24;
}

// shown, bank, index, page, pages, letters, wait, first and above it the last press's frames + 1 (0 none) and a late press, sped (0xFF none), a byte of marks: held, fresh, scroll (3
// bits), then the pass's second frame next, its key held and its key new; then the wild state's length and bytes
constexpr std::size_t kBoxBytes = 16;
constexpr std::uint8_t kHeldMark = 1, kFreshMark = 2, kScrollShift = 2, kScrollMask = 7, kSecondMark = 0x20,
					   kPassHeldMark = 0x40, kPassNewMark = 0x80;
constexpr std::uint8_t kFirstMark = 1, kLastShift = 1, kLastMask = 0x3F, kLateMark = 0x80;

// SavedPhrase at the state's end: four u16s, then two u32s; then 299's signature's mark (0 for none) and its bytes,
// zeros for none; then the egg cycle's steps.
// The tail after the goods held: the phrase, the signature, the egg steps, then section 12's three lists.
// The garden's records and a bit for each unread one, the Poffin case, then the clock: running, the reading's 7 bytes, the day count,
// the start's 7 bytes, the frames counted, and 304's word (a mark and the word).
constexpr std::size_t kUnreadBytes = formats::berries::kPatches / 8, kClockBytes = 1 + 7 + 4 + 7 + 8 + 3;
constexpr std::size_t kGardenBytes = formats::berries::kPatchRecordBytes + kUnreadBytes + formats::kPoffinCaseBytes;
// Then the Day Care: each slot's mark (0 for empty), its battler (a default one when empty) and the experience gained,
// then the waiting egg.
constexpr std::size_t kDayCareSlotBytes = 1 + sim::battle::kBattlerBytes + 4;
constexpr std::size_t kDayCareBytes = sim::day_care::kSlots * kDayCareSlotBytes + 4;
// Then the twister: its words and the next word's place.
constexpr std::size_t kTwisterBytes = 4 * sim::Twister::kWords + 4;
constexpr std::size_t kPhraseOnlyBytes = 16, kPhraseBytes = kPhraseOnlyBytes + 1 + formats::signatureBytes + 1 +
															 3 * formats::kStoreListBytes + kGardenBytes + kClockBytes +
															 kDayCareBytes + kTwisterBytes;

}  // namespace

std::vector<std::uint8_t> Game::save() const {
	// The field's bytes after their length, the scripts' after theirs, then the message box.
	const std::vector<std::uint8_t> field = sim::save(state_), scripts = script::save(scripts_);
	std::vector<std::uint8_t> out;
	put32(out, static_cast<std::uint32_t>(field.size()));
	out.insert(out.end(), field.begin(), field.end());
	put32(out, static_cast<std::uint32_t>(scripts.size()));
	out.insert(out.end(), scripts.begin(), scripts.end());
	const script::Message m = box_.shown.value_or(script::Message{});
	out.push_back(box_.shown ? 1 : 0);
	for (const std::uint16_t v : {m.bank, m.index, box_.page, box_.pages, box_.letters}) {
		out.push_back(static_cast<std::uint8_t>(v));
		out.push_back(static_cast<std::uint8_t>(v >> 8));
	}
	out.push_back(box_.wait);
	out.push_back(static_cast<std::uint8_t>((box_.first ? kFirstMark : 0) | (box_.last ? *box_.last + 1 : 0) << kLastShift |
											(box_.late ? kLateMark : 0)));
	out.push_back(box_.sped.value_or(0xFF));
	out.push_back(static_cast<std::uint8_t>((box_.held ? kHeldMark : 0) | (box_.fresh ? kFreshMark : 0) |
											box_.scroll << kScrollShift | (passSecond_ ? kSecondMark : 0) |
											(passHeld_ ? kPassHeldMark : 0) | (passNew_ ? kPassNewMark : 0)));
	out.push_back(box_.arrow);
	const std::vector<std::uint8_t> wild = sim::wild::save(wild_), held = sim::mart::saveHoldings(goodsHeld_);
	put32(out, static_cast<std::uint32_t>(wild.size()));
	out.insert(out.end(), wild.begin(), wild.end());
	put32(out, static_cast<std::uint32_t>(held.size()));
	out.insert(out.end(), held.begin(), held.end());
	for (const std::uint16_t w : phrase_.phrase) {
		out.push_back(static_cast<std::uint8_t>(w));
		out.push_back(static_cast<std::uint8_t>(w >> 8));
	}
	put32(out, phrase_.greetings);
	put32(out, phrase_.trendy);
	out.push_back(signature_ ? 1 : 0);
	const Signature none{};
	const Signature &signature = signature_ ? *signature_ : none;
	out.insert(out.end(), signature.begin(), signature.end());
	out.push_back(eggSteps_);
	for (const auto *list : {&storeSecond_, &storeThird_, &storeThirdPairs_}) {
		out.insert(out.end(), list->begin(), list->end());
	}
	const auto records = gardenRecords(garden_, startSave_ ? std::span<const std::uint8_t>(startSave_->patchRecords)
														   : std::span<const std::uint8_t>{});
	out.insert(out.end(), records.begin(), records.end());
	for (std::size_t i = 0; i < kUnreadBytes; ++i) {
		std::uint8_t bits = 0;
		for (std::size_t k = 0; k < 8; ++k) {
			bits = static_cast<std::uint8_t>(bits | (garden_.unread[8 * i + k] ? 1u << k : 0u));
		}
		out.push_back(bits);
	}
	out.insert(out.end(), poffinCase_.begin(), poffinCase_.end());
	const sim::clock::Moment &last = clock_.last;
	out.push_back(clock_.running ? 1 : 0);
	out.insert(out.end(), {last.year, last.month, last.day, last.weekday, last.hour, last.minute, last.second});
	put32(out, clock_.days);
	const sim::clock::Moment &a = clockStart_;
	out.insert(out.end(), {a.year, a.month, a.day, a.weekday, a.hour, a.minute, a.second});
	put32(out, static_cast<std::uint32_t>(clockFrames_));
	put32(out, static_cast<std::uint32_t>(clockFrames_ >> 32));
	out.push_back(giftWord_ ? 1 : 0);
	out.push_back(static_cast<std::uint8_t>(giftWord_.value_or(0)));
	out.push_back(static_cast<std::uint8_t>(giftWord_.value_or(0) >> 8));
	for (const auto &slot : dayCare_.slots) {
		out.push_back(slot ? 1 : 0);
		sim::battle::saveBattler(out, slot ? slot->pokemon : sim::battle::Battler{});
		put32(out, slot ? slot->gained : 0);
	}
	put32(out, dayCare_.egg);
	for (const std::uint32_t w : twister_.words()) {
		put32(out, w);
	}
	put32(out, static_cast<std::uint32_t>(twister_.at()));
	return out;
}

rom::Result<sim::FieldState> Game::fieldOf(std::span<const std::uint8_t> bytes) {
	if (bytes.size() < 4 || get32(bytes, 0) > bytes.size() - 4) {
		return std::unexpected(Error{"a game's state: cut off in its field"});
	}
	return sim::load(bytes.subspan(4, get32(bytes, 0)));
}

rom::Result<void> Game::load(std::span<const std::uint8_t> bytes) {
	const auto fail = [](const std::string &why) { return std::unexpected(Error{"a game's state: " + why}); };
	if (bytes.size() < 4) {
		return fail("cut off before its field's length");
	}
	const std::uint32_t fieldLength = get32(bytes, 0);
	if (fieldLength > bytes.size() - 4 || bytes.size() - 4 - fieldLength < 4) {
		return fail("its field's length passes the end");
	}
	const std::size_t scriptsAt = 8 + std::size_t{fieldLength};
	const std::uint32_t scriptsLength = get32(bytes, scriptsAt - 4);
	if (scriptsLength > bytes.size() - scriptsAt || bytes.size() - scriptsAt - scriptsLength < kBoxBytes + 4) {
		return fail("its scripts' length does not leave the message box");
	}
	const std::size_t wildAt = scriptsAt + scriptsLength + kBoxBytes + 4;
	const std::uint32_t wildLength = get32(bytes, wildAt - 4);
	if (wildLength > bytes.size() - wildAt || bytes.size() - wildAt - wildLength < 4) {
		return fail("its wild state's length does not leave the goods held");
	}
	const std::size_t heldAt = wildAt + wildLength + 4;
	if (bytes.size() - heldAt < kPhraseBytes || get32(bytes, heldAt - 4) != bytes.size() - heldAt - kPhraseBytes) {
		return fail("its goods held's length does not reach the phrase at the end");
	}
	const std::size_t phraseAt = bytes.size() - kPhraseBytes;
	SavedPhrase phrase;
	for (std::size_t i = 0; i < phrase.phrase.size(); ++i) {
		phrase.phrase[i] = static_cast<std::uint16_t>(bytes[phraseAt + 2 * i] | bytes[phraseAt + 2 * i + 1] << 8);
	}
	phrase.greetings = get32(bytes, phraseAt + 2 * phrase.phrase.size());
	phrase.trendy = get32(bytes, phraseAt + 2 * phrase.phrase.size() + 4);
	const std::size_t signatureAt = phraseAt + kPhraseOnlyBytes;
	if (bytes[signatureAt] > 1) {
		return fail("the signature's mark is neither 0 nor 1");
	}
	std::optional<Signature> signature;
	if (bytes[signatureAt] == 1) {
		signature.emplace();
		std::ranges::copy(bytes.subspan(signatureAt + 1, formats::signatureBytes), signature->begin());
	}
	const std::uint8_t eggSteps = bytes[signatureAt + 1 + formats::signatureBytes];
	const std::size_t listsAt = signatureAt + 1 + formats::signatureBytes + 1;
	if (eggSteps >= sim::eggs::kCycleSteps) {
		return fail("the egg cycle's steps are past its length");
	}
	auto wild = sim::wild::load(bytes.subspan(wildAt, wildLength));
	if (!wild) {
		return fail(wild.error().message);
	}
	auto held = sim::mart::loadHoldings(bytes.subspan(heldAt, phraseAt - heldAt));
	if (!held) {
		return fail(held.error().message);
	}
	auto field = sim::load(bytes.subspan(4, fieldLength));
	if (!field) {
		return fail(field.error().message);
	}
	auto scripts = script::load(bytes.subspan(scriptsAt, scriptsLength));
	if (!scripts) {
		return fail(scripts.error().message);
	}
	if (scripts->legend && !sim::legendValid(*scripts->legend)) {
		return fail("763's scene is in no state it can be in");
	}
	const auto b = bytes.subspan(scriptsAt + scriptsLength);
	const auto u16 = [&](std::size_t at) { return static_cast<std::uint16_t>(b[at] | b[at + 1] << 8); };
	MessageBox box;
	if (b[0] > 1) {
		return fail("the message box's mark is neither 0 nor 1");
	}
	if (b[0] == 1) {
		box.shown = script::Message{u16(1), u16(3)};
	}
	box.page = u16(5);
	box.pages = u16(7);
	box.letters = u16(9);
	box.wait = b[11];
	box.first = (b[12] & kFirstMark) != 0;
	box.late = (b[12] & kLateMark) != 0;
	if (const int last = b[12] >> kLastShift & kLastMask; last > 0) {
		box.last = static_cast<std::uint8_t>(last - 1);
	}
	if (b[13] != 0xFF) {
		box.sped = b[13];
	}
	box.held = (b[14] & kHeldMark) != 0;
	box.fresh = (b[14] & kFreshMark) != 0;
	box.scroll = static_cast<std::uint8_t>(b[14] >> kScrollShift & kScrollMask);
	const std::uint8_t marks = b[14];
	box.arrow = b[15];
	if (box.last.value_or(0) > kLastPressUnsped || (box.sped && *box.sped > kSpedAfter)) {
		return fail("the message box's printing marks are out of range");
	}
	if (box.shown) {
		auto buffers = buffersOf(*scripts);
		if (!buffers) {
			return fail(buffers.error().message);
		}
		box.buffers = std::move(*buffers);
	}
	if (box.pages == 0 || box.page >= box.pages || box.shown != scripts->message) {
		return fail("the message box's page is outside its message, or another message than the scripts'");
	}
	auto page = pageOf(box);
	if (!page) {
		return fail(page.error().message);
	}
	box.breaks = std::move(page->breaks);
	box.waits = page->waits;
	if (box.scroll > (page->scrolls && box.letters == 0 ? kScrollFrames : 0)) {
		return fail("the message box scrolls to a page that does not come in so");
	}
	if (box.arrow > kArrowRound || (box.arrow > 0 && !(box.shown && box.printed()))) {
		return fail("the message box's arrow is past its round, or beside a page that has not printed");
	}
	if (box.letters > box.breaks.size()) {
		return fail("the message box has printed more letters than its page holds");
	}
	if (wild->party.size() > 6) {
		return fail("its party has more than six");
	}
	goodsHeld_ = std::move(*held);
	passSecond_ = (marks & kSecondMark) != 0;
	passHeld_ = (marks & kPassHeldMark) != 0;
	passNew_ = (marks & kPassNewMark) != 0;
	phrase_ = phrase;
	signature_ = signature;
	eggSteps_ = eggSteps;
	std::size_t at = listsAt;
	for (auto *list : {&storeSecond_, &storeThird_, &storeThirdPairs_}) {
		std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(at), list->size(), list->begin());
		at += list->size();
	}
	Garden garden = gardenOf(bytes.subspan(at, formats::berries::kPatchRecordBytes));
	at += formats::berries::kPatchRecordBytes;
	for (std::size_t n = 0; n < formats::berries::kPatches; ++n) {
		if (bytes[at + n / 8] >> n % 8 & 1) {
			garden.unread[n] = true;
			garden.patches[n] = {};
		}
	}
	at += kUnreadBytes;
	PoffinCase poffinCase{};
	std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(at), poffinCase.size(), poffinCase.begin());
	at += poffinCase.size();
	const sim::clock::Moment last{bytes[at + 1], bytes[at + 2], bytes[at + 3], bytes[at + 4],
								  bytes[at + 5], bytes[at + 6], bytes[at + 7]};
	garden_ = garden;
	poffinCase_ = poffinCase;
	clock_ = {bytes[at] != 0, last, get32(bytes, at + 8)};
	clockStart_ = {bytes[at + 12], bytes[at + 13], bytes[at + 14], bytes[at + 15],
				   bytes[at + 16], bytes[at + 17], bytes[at + 18]};
	clockFrames_ = std::uint64_t{get32(bytes, at + 23)} << 32 | get32(bytes, at + 19);
	if (bytes[at + 27] > 1) {
		return fail("304's word's mark is neither 0 nor 1");
	}
	giftWord_ = std::nullopt;
	if (bytes[at + 27] == 1) {
		giftWord_ = static_cast<std::uint16_t>(bytes[at + 28] | bytes[at + 29] << 8);
	}
	sim::day_care::DayCare care;
	std::size_t careAt = at + kClockBytes;
	for (auto &slot : care.slots) {
		const std::uint8_t mark = bytes[careAt];
		std::size_t battlerAt = careAt + 1;
		auto battler = sim::battle::loadBattler(bytes, battlerAt);
		if (mark > 1 || !battler) {
			return fail("a Day Care slot's mark is neither 0 nor 1, or its Pokémon is damaged");
		}
		if (mark == 1) {
			slot = sim::day_care::Slot{*battler, get32(bytes, careAt + 1 + sim::battle::kBattlerBytes)};
		}
		careAt += kDayCareSlotBytes;
	}
	care.egg = get32(bytes, careAt);
	std::array<std::uint32_t, sim::Twister::kWords> words{};
	for (std::size_t i = 0; i < words.size(); ++i) {
		words[i] = get32(bytes, careAt + 4 + 4 * i);
	}
	const std::uint32_t wordAt = get32(bytes, careAt + 4 + 4 * words.size());
	if (wordAt > sim::Twister::kWords) {
		return fail("the twister's place is past its words");
	}
	dayCare_ = care;
	twister_ = sim::Twister(words, wordAt);
	date_ = {last.year, last.month, last.day};
	hour_ = last.hour;
	state_ = std::move(*field);
	scripts_ = std::move(*scripts);
	box_ = box;
	box_.frame = frameOf(scripts_.options);
	wild_ = std::move(*wild);
	// Kept beside the state, and of the play it replaces.
	heard_ = {};
	ropeEnded_.reset();
	poisonHurt_.reset();
	scriptError_.clear();
	return {};
}

std::optional<std::uint16_t> Game::swarmZone(const script::ScriptState &scripts) const {
	if (!scripts.dayNumber && !startSave_) {
		return std::nullopt;
	}
	const std::uint32_t today = scripts.dayNumber ? *scripts.dayNumber : startSave_->swarmWord;
	return swarmZones_[today % swarmZones_.size()];
}

sim::wild::When Game::when(const sim::FieldState &field, const script::ScriptState &scripts) const {
	return {.hour = hour_,
			.month = clock_.last.month,
			.day = clock_.last.day,
			.bike = field.ride == sim::Ride::Bike,
			.swarm = scripts.swarmsStarted && swarmZone(scripts) == field.zone,
			.partner = script::travellingPartner(scripts)};
}

rom::Result<void> Game::endScent(const sim::FieldState &next, script::ScriptState &scripts, sim::wild::State &wild) {
	// Sweet Scent's wait ended: a battle on an encounter tile, otherwise its script (field-movement.md, From the party
	// menu).
	if (next.scented) {
		auto permission = world_->permission(next.zone, next.x, next.z);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		const auto behaviour =
			static_cast<std::uint8_t>(*permission == sim::FieldWorld::none ? 0 : *permission & 0xFF);
		auto met = sim::wild::scent(wild, *wildWorld_, next.zone, behaviour, when(next, scripts));
		if (!met) {
			return std::unexpected(met.error());
		}
		if (!*met) {
			if (auto started = script::start(scripts, files_, formats::resolveScript(sim::scentNothingScript, 0, 0));
				!started) {
				return std::unexpected(Error{"Sweet Scent's script: " + started.error().message});
			}
			scripts.number = sim::scentNothingScript;
		}
	}
	return {};
}

}  // namespace pt::apps
