// A held key and the letters of the battle's lines (docs/design/battle-view.md, Letters).

#include <vector>

#include "apps/battle_screen_letters.h"
#include "battle_screen.h"
#include "rom_fixture.h"

namespace pt::battle_screen_test {

namespace {

constexpr std::uint16_t kEntry = 40, kNextEntry = 41;
constexpr std::uint32_t kLetters = 20, kStays = 30, kPress = 9, kNever = 100000;

apps::BattleText lines() {
	apps::BattleText t = text();
	const formats::Token letter{.kind = formats::Token::Kind::Character, .code = 1, .params = {}};
	for (const std::uint16_t entry : {kEntry, kNextEntry}) {
		t.battle[entry].tokens.assign(kLetters, letter);
	}
	return t;
}

Beat said(std::uint16_t entry, const apps::Pacing &pacing) {
	const std::uint32_t out = kLetters * pacing.letter;
	return {.bank = 368, .entry = entry, .side = 1, .frames = out + kStays, .out = out};
}

struct Played {
	std::uint32_t frames = 0, printed = 0;  // until the beats end, and until the first line's letters are out
};

// Confirm pressed at frame `press` and held until `release`.
Played play(apps::BattleScreen &s, const apps::BattleText &words, const apps::Pacing &pacing, std::uint32_t press, std::uint32_t release = kNever) {
	Played out;
	while (!s.beats.empty() && out.frames < 1000) {
		++out.frames;
		const bool fresh = out.frames == press;
		(void)apps::stepBattleScreen(s, fresh ? battle_screen_test::press({Action::Confirm}) : input::Actions{}, pacing);
		apps::battle_parts::printLine(s, words, pacing, out.frames >= press && out.frames < release, fresh);
		if (out.printed == 0 && s.printing && s.printing->printed()) {
			out.printed = out.frames;
		}
	}
	return out;
}

apps::BattleScreen screenOf(std::initializer_list<Beat> beats) {
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), {});
	s.beats = beats;
	return s;
}

}  // namespace

void heldLetters() {
	const apps::BattleText words = lines();
	const apps::Pacing pacing;
	const Beat line = said(kEntry, pacing);
	const auto played = [&](std::uint32_t press, std::uint32_t release = kNever) {
		apps::BattleScreen s = screenOf({line});
		return play(s, words, pacing, press, release);
	};
	// With no key, and with one held from before the line, each letter has its time.
	const Played plain = played(kNever);
	PT_CHECK(plain.frames == line.frames && plain.printed == (kLetters - 1) * pacing.letter);
	{
		apps::BattleScreen s = screenOf({line});
		for (std::uint32_t f = 1; !s.printing || !s.printing->printed(); ++f) {
			(void)apps::stepBattleScreen(s, {}, pacing);
			apps::battle_parts::printLine(s, words, pacing, true, false);
			PT_CHECK(s.beatFrame == f && f <= plain.printed);
		}
		PT_CHECK(s.beatFrame == plain.printed && s.beats.front() == line);
	}
	// Held, a letter comes each frame, and the line is over as long after its last letter as ever.
	const Played held = played(kPress);
	PT_CHECK(held.printed > kPress && held.printed < kPress + kLetters);
	PT_CHECK(plain.frames - held.frames == plain.printed - held.printed);
	// Let go, the letters go back to their time.
	const Played tapped = played(kPress, kPress + 1);
	PT_CHECK(tapped.printed > held.printed && tapped.printed < plain.printed);
	PT_CHECK(plain.frames - tapped.frames == plain.printed - tapped.printed);

	// A line that stays a time whatever its letters does so, and its next page for what the first gave up.
	Beat fixed = line;
	fixed.frames = fixed.out = fixed.least = 200;
	apps::BattleScreen s = screenOf({fixed});
	PT_CHECK(play(s, words, pacing, kPress).frames == 200);
	Beat first = line, second = line;
	second.page = 1;
	second.frames = second.out = second.least = 90;
	s = screenOf({first, second});
	PT_CHECK(play(s, words, pacing, kPress).frames == first.frames + 90);

	// The ball of the one that comes in opens with its line's last letter: a trainer's, and the player's own.
	s = screenOf({line});
	s.nextFoe = apps::NextFoe{.letters = line.out, .frames = apps::kNextRowToLine};
	s.own = {.part = apps::OwnSwitch::Part::ComesOut, .backLetters = 7, .outLetters = line.out};
	const Played both = play(s, words, pacing, kPress);
	const std::uint32_t early = plain.printed - both.printed;
	PT_CHECK(early > 0 && s.own.outLetters == line.out - early && s.own.backLetters == 7);
	apps::NextFoe next{.letters = 50, .frames = apps::kNextRowToLine + 51};
	next.hasten(20);
	PT_CHECK(next.letters == 50);  // its line is over
	next.frames = apps::kNextRowToLine + 30;
	next.hasten(20);
	PT_CHECK(next.letters == 30);

	// A double battle's lines the same.
	apps::DoubleScreen d;
	d.beats = {line};
	d.own[2] = {.part = apps::OwnSwitch::Part::GoesBack, .backLetters = line.out};
	const auto moves = data();
	std::uint32_t frames = 0;
	while (!d.beats.empty() && frames < 1000) {
		++frames;
		(void)apps::stepDoubleScreen(d, {}, moves, pacing);
		apps::battle_parts::printLine(d, words, pacing, frames >= kPress, frames == kPress);
	}
	PT_CHECK(frames == held.frames && d.own[2].backLetters == line.out - (plain.printed - held.printed));
}

}  // namespace pt::battle_screen_test
