// What the battle says of stat stages: moves that change them, and Intimidate.

#include "apps/battle_screen_stages.h"

#include "sim/battle/effects.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>
#include <vector>

namespace pt::apps::battle_parts {

namespace {

using sim::battle::Ability;
using sim::battle::StageNote;
using Kind = StageNote::Kind;

// Bank 368: the first of three entries, for the player's battler, a wild one's and a trainer's.
constexpr std::uint16_t kRose = 750, kRoseSharply = 753, kFell = 762, kFellHarshly = 765, kNoHigher = 142, kNoLower = 145,
						kNoneHigher = 768, kNoneLower = 771, kKeepsOne = 704, kKeepsAll = 669;
// The first of seven, by whose ability it is and at whom (pairForm).
constexpr std::uint16_t kCutsAttack = 662, kSuppressed = 727;
constexpr std::uint16_t kRoseSound = 2059, kFellSound = 2058;
constexpr std::uint32_t kSoundToLine = 86;  // with the battle scene on; off, neither sound nor wait
constexpr std::uint32_t kPageStays = 104;   // a page before another

void changes(const StageTeller &teller, std::uint8_t battler, bool up) {
	if (teller.scene()) {
		teller.beats.push_back(sound(up ? kRoseSound : kFellSound, panOf(battler)));
		teller.beats.push_back({Beat::Kind::Wait, 0, 0, 0, 0, kSoundToLine});
	}
}

std::uint16_t movedLine(int amount) {
	return amount > 1 ? kRoseSharply : amount > 0 ? kRose : amount < -1 ? kFellHarshly : kFell;
}

void tellStays(const StageTeller &teller, const StageNote &note) {
	const std::uint16_t form = teller.form(note.battler);
	const bool up = note.amount > 0;
	const auto entry = [&](std::uint16_t first) { return static_cast<std::uint16_t>(first + form); };
	switch (note.kind) {
	case Kind::Limit: say(teller, {.entry = entry(up ? kNoHigher : kNoLower), .side = note.battler, .stat = note.stage}); break;
	case Kind::BothLimit: say(teller, {.entry = entry(up ? kNoneHigher : kNoneLower), .side = note.battler}); break;
	case Kind::Kept: {
		const std::uint8_t ability = teller.who(note.battler).ability;
		const bool all = ability == Ability::ClearBody || ability == Ability::WhiteSmoke;
		say(teller, {.entry = entry(all ? kKeepsAll : kKeepsOne), .side = note.battler, .ability = ability,
					 .stat = all ? std::uint8_t{0} : note.stage});
		break;
	}
	case Kind::Moved: break;
	}
}

void tellMoved(const StageTeller &teller, std::span<const StageNote> notes) {
	const StageNote *last = nullptr;
	for (const StageNote &note : notes) {
		if (note.kind != Kind::Moved) {
			continue;
		}
		if (last == nullptr || last->battler != note.battler) {
			changes(teller, note.battler, note.amount > 0);
		}
		say(teller, {.entry = static_cast<std::uint16_t>(movedLine(note.amount) + teller.form(note.battler)), .side = note.battler,
					 .stat = note.stage});
		last = &note;
	}
}

}  // namespace

void say(const StageTeller &teller, Beat said) {
	const formats::Message *message = messageOf(teller.text, kBattleBank, said.entry);
	if (message == nullptr) {
		return;
	}
	said.bank = kBattleBank;
	MessageBuffers buffers;
	buffers[0] = battlerName(teller.who(said.side), teller.text);
	buffers[1] = secondBuffer(said, teller.text);
	laterBuffers(buffers, said, teller.text, [&](std::uint8_t b) { return battlerName(teller.who(b), teller.text); });
	if (said.moveFirst) {
		std::swap(buffers[0], buffers[1]);
	}
	const std::uint16_t pages = pagesOf(*message);
	for (std::uint16_t page = 0; page < pages; ++page) {
		said.page = page;
		said.out = static_cast<std::uint32_t>(apps::lettersOf(*message, page, buffers)) * teller.pacing.letter;
		said.frames = said.out + (page + 1 < pages ? kPageStays : endsWaiting(*message) ? teller.pacing.waited : teller.pacing.hold);
		teller.beats.push_back(said);
	}
}

void timeMenuLine(const StageTeller &teller) {
	if (teller.beats.size() != 1) {
		return;
	}
	const Beat menu = teller.beats.front();
	if (menu.kind != Beat::Kind::Line || menu.out != 0 || messageOf(teller.text, menu.bank, menu.entry) == nullptr) {
		return;
	}
	teller.beats.clear();
	say(teller, menu);
}

std::uint16_t pairForm(std::uint16_t one, std::uint16_t other) {
	constexpr std::array<std::array<std::uint16_t, 3>, 3> kPlaces{{{0, 1, 2}, {3, 4, 4}, {5, 6, 6}}};
	return kPlaces[one % 3u][other % 3u];
}

StageTeller tellerOf(BattleScreen &screen, const BattleText &text, const Pacing &pacing) {
	return {.beats = screen.beats, .text = text, .pacing = pacing,
			.who = [&screen](std::uint8_t b) -> const Battler & {
				const std::size_t side = b & 1u;
				return side == 0 && screen.coming ? *screen.coming
					   : !screen.entering[side].empty() ? screen.entering[side].back() : screen.shown.battlers[side];
			},
			.form = [&screen](std::uint8_t b) { return formOf(b & 1, screen.shown); },
			.trainer = [&screen](std::uint8_t) { return screen.trainerNames; }};
}

StageTeller tellerOf(DoubleScreen &screen, const BattleText &text, const Pacing &pacing) {
	return {.beats = screen.beats, .text = text, .pacing = pacing,
			.who = [&screen](std::uint8_t b) -> const Battler & { return screen.shown.battlers[b & 3]; },
			.form = [&screen](std::uint8_t b) { return doubleForm(screen.shown.kind, b); },
			.trainer = [&screen](std::uint8_t b) { return screen.trainerNames[trainerOf(screen, b)]; }, .ofFour = true};
}

bool tellsFirst(std::span<const sim::battle::Action> actions) {
	for (const sim::battle::Action &a : actions) {
		if (a.battler != actions.front().battler) {
			break;
		}
		if (!a.stages.empty()) {
			return a.stages.front().kind != Kind::Moved;
		}
	}
	return false;
}

void tellStages(const StageTeller &teller, const sim::battle::Action &action, bool &waits, const std::function<void()> &animate) {
	if (action.stages.empty()) {
		return;
	}
	if (action.stages.front().kind != Kind::Moved) {
		tellStays(teller, action.stages.front());
	}
	if (std::ranges::contains(action.stages, Kind::Moved, &StageNote::kind)) {
		if (std::exchange(waits, false)) {
			animate();
		}
		tellMoved(teller, action.stages);
	}
}

void tellIntimidate(const StageTeller &teller, std::uint8_t b, std::span<const std::uint8_t> foes, const BattleState &state) {
	if (teller.who(b).ability != Ability::Intimidate || teller.who(b).hp == 0) {
		return;
	}
	for (const std::uint8_t foe : foes) {
		const Battler &at = teller.who(foe);
		if (at.hp == 0 || at.stages[sim::battle::Attack] == sim::battle::kMinStage || state.mist[foe % 2u] != 0) {
			continue;
		}
		const std::uint16_t own = teller.form(b), theirs = teller.form(foe);
		constexpr auto kIntimidate = std::to_underlying(Ability::Intimidate);
		if (sim::battle::keptByAbility(at, sim::battle::Attack)) {
			say(teller, {.entry = static_cast<std::uint16_t>(kSuppressed + pairForm(theirs, own)), .side = foe, .ability = at.ability,
						 .other = b, .otherAbility = kIntimidate});
			continue;
		}
		changes(teller, foe, false);
		say(teller, {.entry = static_cast<std::uint16_t>(kCutsAttack + pairForm(own, theirs)), .side = b, .ability = kIntimidate,
					 .stat = sim::battle::Attack, .other = foe});
	}
}

std::vector<std::uint8_t> foesBySpeed(const BattleState &state, std::uint8_t b) {
	std::vector<std::uint8_t> foes;
	std::ranges::copy_if(state.speedOrder, std::back_inserter(foes), [&](std::uint8_t f) { return f < state.count && f % 2 != b % 2; });
	return foes;
}

}  // namespace pt::apps::battle_parts
