// What the battle says of a bag item used on a battler that is out.

#include "apps/battle_screen_aids.h"

#include "apps/battle_screen_parts.h"

#include <algorithm>
#include <array>
#include <optional>

namespace pt::apps::battle_parts {

namespace {

using Aid = sim::battle::Turn::Aid;

// Bank 368. The player's own lines have one form, a trainer's three.
constexpr std::uint16_t kUsed = 1206, kGotOver = 1229, kHealthy = 1250, kHpBack = 1214, kStatRose = 1203, kFog = 1204, kPumped = 1205;
constexpr std::uint16_t kSnappedOut = 1212, kOutOfLove = 1213, kItemRaised = 756, kItemCalmed = 890;

// The player's: from the letters of kUsed being out, a sound, the effect's own, and the line or the HP bar.
constexpr std::uint16_t kItemSound = 1807, kHealSound = 1956, kRiseSound = 2059, kFogSound = 1985, kPumpSound = 1965;
constexpr std::uint32_t kLettersToSound = 73, kHealAt = 85, kHealToLine = 90, kRiseAt = 74, kRiseToLine = 80, kPumpAt = 82, kPumpToLine = 106;
constexpr std::uint32_t kFogApart = 10, kFogToLine = 156, kFogSounds = 3;
constexpr std::uint32_t kStays = 90;  // the last line, from its letters being out
// A trainer's: the sound as its line begins, and from the letters being out to the effect.
constexpr std::uint16_t kTrainerSound = 1516;
constexpr std::uint32_t kLettersToEffect = 41, kEffectToNext = 12;

// A status an item ends: the player's line, and the first of a trainer's.
struct Ended {
	std::uint32_t bits;
	std::uint16_t mine, theirs;
};
constexpr std::array kEnded{
	Ended{sim::battle::kSleepBits, 1210, 887},   Ended{sim::battle::kPoisoned | sim::battle::kBadlyPoisoned, 1207, 878},
	Ended{sim::battle::kBurned, 1209, 881},      Ended{sim::battle::kFreezeBit, 1211, 884},
	Ended{sim::battle::kParalysed, 1208, 875},
};

const Ended *endedBy(const Aid &aid) {
	const auto *row = std::ranges::find_if(kEnded, [&](const Ended &e) { return (aid.cured & e.bits) != 0; });
	return row != kEnded.end() ? row : nullptr;
}

void drainTo(const StageTeller &teller, const Aid &aid, std::span<std::uint16_t> hp) {
	if (hp[aid.battler] != aid.hp) {
		hp[aid.battler] = aid.hp;
		teller.beats.push_back({.kind = Beat::Kind::Drain, .side = aid.battler, .hp = aid.hp});
	}
}

// A sound and what follows it, left out with the battle scene off.
void heard(const StageTeller &teller, std::uint32_t before, std::uint16_t number, std::uint8_t b) {
	if (teller.scene()) {
		teller.beats.push_back(wait(before));
		teller.beats.push_back(sound(number, panOf(b)));
	}
}

void pause(const StageTeller &teller, std::uint32_t frames) {
	if (teller.scene()) {
		teller.beats.push_back(wait(frames));
	}
}

// A line that stays `frames` once its letters are out, whatever is usual.
void sayFor(const StageTeller &teller, const Beat &said, std::uint32_t frames) {
	const std::size_t before = teller.beats.size();
	say(teller, said);
	if (teller.beats.size() > before) {
		teller.beats.back().frames = teller.beats.back().out + frames;
	}
}

// The player's line of what the item did beside HP, none for one that did nothing to be told.
std::optional<Beat> playersLine(const Aid &aid) {
	const auto of = [&](std::uint16_t entry) { return Beat{.entry = entry, .side = aid.battler}; };
	const Ended *ended = endedBy(aid);
	if (ended == nullptr && !aid.calmed && !aid.unloved) {
		return std::nullopt;
	}
	if (aid.broad) {
		return of(aid.heals ? kHealthy : kGotOver);
	}
	return of(ended != nullptr ? ended->mine : aid.calmed ? kSnappedOut : kOutOfLove);
}

void tellPlayers(const StageTeller &teller, const Aid &aid, std::span<std::uint16_t> hp) {
	const std::uint8_t b = aid.battler;
	const std::uint16_t given = aid.hp > hp[b] ? static_cast<std::uint16_t>(aid.hp - hp[b]) : std::uint16_t{0};
	sayFor(teller, {.entry = kUsed, .side = b, .item = aid.item, .moveFirst = true}, 0);
	if (aid.guards) {
		for (std::uint32_t k = 0; k < kFogSounds; ++k) {
			heard(teller, k == 0 ? kLettersToSound : kFogApart, kFogSound, b);
		}
		pause(teller, kFogToLine);
		sayFor(teller, {.entry = kFog, .side = b}, kStays);
		return;
	}
	heard(teller, kLettersToSound, kItemSound, b);
	if (aid.raised != 0) {
		heard(teller, kRiseAt, kRiseSound, b);
		pause(teller, kRiseToLine);
		sayFor(teller, {.entry = kStatRose, .side = b, .stat = aid.raised}, kStays);
	} else if (aid.focuses) {
		heard(teller, kPumpAt, kPumpSound, b);
		pause(teller, kPumpToLine);
		sayFor(teller, {.entry = kPumped, .side = b}, kStays);
	} else {
		heard(teller, kHealAt, kHealSound, b);
		pause(teller, kHealToLine);
		drainTo(teller, aid, hp);
		if (given != 0) {
			sayFor(teller, {.entry = kHpBack, .side = b, .number = given}, kStays);
		} else if (const auto line = playersLine(aid)) {
			sayFor(teller, *line, kStays);
		}
	}
}

void tellTrainers(const StageTeller &teller, const Aid &aid, std::span<std::uint16_t> hp) {
	const std::uint8_t b = aid.battler;
	const auto names = teller.trainer(b);
	if (!names[1].empty()) {  // a Frontier's trainer has no name in the bank
		teller.beats.push_back(sound(kTrainerSound));
		Beat used{.bank = kBattleBank, .entry = kTrainerUsed, .side = kFoeTrainer, .number = b, .item = aid.item};
		used.out = teller.pacing.letter * lettersOf(teller.text, kBattleBank, kTrainerUsed,
													{names[0].size(), names[1].size(), itemName(teller.text, aid.item).size(), 0});
		used.frames = used.out + kLettersToEffect;
		teller.beats.push_back(used);
	}
	const auto formed = [&](std::uint16_t first) { return static_cast<std::uint16_t>(first + teller.form(b)); };
	const Ended *ended = endedBy(aid);
	if (hp[b] != aid.hp) {
		drainTo(teller, aid, hp);
		teller.beats.push_back(wait(kEffectToNext));
	} else if (aid.raised != 0) {
		say(teller, {.entry = formed(kItemRaised), .side = b, .item = aid.item, .stat = aid.raised});
	} else if (ended != nullptr) {
		say(teller, {.entry = formed(ended->theirs), .side = b, .item = aid.item});
	} else if (aid.calmed) {
		say(teller, {.entry = formed(kItemCalmed), .side = b, .item = aid.item});
	}
}

}  // namespace

void tellAid(const StageTeller &teller, const Aid &aid, std::span<std::uint16_t> hp) {
	if (aid.battler >= hp.size() || aid.item == 0) {
		return;
	}
	(aid.battler % 2 == 0 ? tellPlayers : tellTrainers)(teller, aid, hp);
}

void tellAids(const StageTeller &teller, const sim::battle::Turn &turn, bool players, std::span<std::uint16_t> hp) {
	for (const Aid &aid : turn.aids) {
		if ((aid.battler % 2 == 0) == players) {
			tellAid(teller, aid, hp);
		}
	}
}

}  // namespace pt::apps::battle_parts
