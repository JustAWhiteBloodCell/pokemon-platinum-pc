// The contest's set-up and the reads before its stage (script-commands/200-299.md, The Contest Hall).

#include <format>

#include "script/command_parts.h"
#include "script/contest.h"

namespace pt::script {

namespace {

constexpr std::uint16_t kEntrants = 4;
constexpr std::uint16_t kPlayerEntrant = 3;  // entrant E is record 3 - E, and the player is record 0
constexpr std::uint64_t kDaySeconds = 86400;
constexpr std::uint32_t kReseedAdd = 10;
constexpr int kPokemonDraws = 4;  // each computer entrant's Pokémon, as 250's draws were counted
constexpr std::uint16_t kBoyLook = 0xBA, kGirlLook = 0xBB, kPracticeBoyLook = 0, kPracticeGirlLook = 0x61;
// Message bank 204's names: the ranks', practice's, the categories' and mode 5's.
constexpr std::uint16_t kFirstRankWord = 0x2E, kPracticeWord = 0x32, kFirstCategoryWord = 0x29, kMode5Word = 0x34,
						kLastCategoryWord = 0x2D;
constexpr std::uint8_t kMode5 = 5;
constexpr std::uint16_t kNormalKind = 0, kPracticeKind = 2;

Result<ScriptState::Contest *> contestOf(Machine &m, std::uint16_t command) {
	if (!m.state().contest) {
		return fail(std::format("{} reads the contest, and 250 has set none up", command));
	}
	return &*m.state().contest;
}

// The computer entrant record k = 3 - E names for E 0-2; none for the player's.
Result<std::optional<ComputerEntrant>> entrantOf(Machine &m, std::uint16_t command, std::uint16_t e) {
	auto contest = contestOf(m, command);
	if (!contest) {
		return std::unexpected(contest.error());
	}
	if (e >= kEntrants) {
		return fail(std::format("{}: no entrant {}", command, e));
	}
	if (e == kPlayerEntrant) {
		return std::optional<ComputerEntrant>{};
	}
	const std::uint16_t row = (*contest)->entrants[static_cast<std::size_t>(kPlayerEntrant - 1 - e)];
	if (row >= m.input().contestEntrants.size()) {
		return fail(std::format("{}: no row {} in the contest entrants' table", command, row));
	}
	return std::optional<ComputerEntrant>{m.input().contestEntrants[row]};
}

Result<Flow> putWord(Machine &m, std::uint16_t command, std::uint16_t at, Text text, std::uint16_t value) {
	if (at >= bufferCount) {
		return fail(std::format("{}: no word slot {}", command, at));
	}
	m.state().buffers[at] = text;
	m.state().bufferValues[at] = value;
	return Flow::Continue;
}

// 250: the rank, category, mode and party slot (values). The game puts the field generator aside for 251 and reseeds
// it from the clock's seconds of the day, (seconds × (word + 10)) & 0xFFFF; then it draws the theme, the third
// judge and the three computer entrants (pickEntrants), and each one's Pokémon. The script goes on.
Result<Flow> onSetUpContest(Machine &m) {
	auto given = values<4>(m);
	if (!given) {
		return std::unexpected(given.error());
	}
	const auto [rank, category, mode, slot] = *given;
	if (rank >= kContestRanks || category >= kContestCategories || linkMode(static_cast<std::uint8_t>(mode))) {
		return fail(std::format("250: rank {}, category {}, mode {} is not a contest play makes", rank, category, mode));
	}
	if (m.input().contestEntrants.empty() || !m.input().clockSeconds) {
		return fail("250 needs the contest entrants' table and the clock, and they are not given here");
	}
	const auto from = m.state().fieldSeed ? m.state().fieldSeed : m.input().fieldSeed;
	if (!from) {
		return fail("250 needs the field's generator");
	}
	auto fame = flag(m.state(), kFameFlag);
	if (!fame) {
		return std::unexpected(fame.error());
	}
	const auto daySeconds = static_cast<std::uint32_t>(*m.input().clockSeconds % kDaySeconds);
	m.state().fieldSeed = static_cast<std::uint16_t>(daySeconds * (*from + kReseedAdd));
	const auto draw = [&] { return fieldDraw(m, "250").value_or(0); };
	const std::uint16_t stageDraw = draw();
	const std::uint16_t judgeDraw = draw();
	const ContestRules rules{.rank = static_cast<std::uint8_t>(rank),
							 .category = static_cast<std::uint8_t>(category),
							 .mode = static_cast<std::uint8_t>(mode),
							 .late = *fame && m.state().section7Mark != 0};
	auto picked = pickEntrants(m.input().contestEntrants, rules, draw);
	if (!picked) {
		return fail(picked.error().message);
	}
	for (int i = 0; i < kPokemonDraws * (kEntrants - 1); ++i) {
		draw();
	}
	m.state().contest = ScriptState::Contest{.rank = rules.rank,
											 .category = rules.category,
											 .mode = rules.mode,
											 .slot = static_cast<std::uint8_t>(slot),
											 .entrants = *picked,
											 .seedBefore = *from,
											 .flashFrames = 0,
											 .stageDraw = stageDraw,
											 .judgeDraw = judgeDraw,
											 .places = std::nullopt};
	return Flow::Continue;
}

// 251: a value, not read. Puts the field generator back as 250 found it and closes the contest. The game also records
// the result, which needs the stage (257); play keeps none (O228).
Result<Flow> onCloseContest(Machine &m) {
	auto unused = values<1>(m);
	auto contest = unused ? contestOf(m, 251) : std::unexpected(unused.error());
	if (!contest) {
		return std::unexpected(contest.error());
	}
	m.state().fieldSeed = (*contest)->seedBefore;
	m.state().contest.reset();
	return Flow::Continue;
}

// 249 (a sync number) and 256 (no operands) wait for a link contest's players; off-link the script goes on 2 and 4
// frames later.
Result<Flow> holdContest(Machine &m, std::uint16_t command, std::uint16_t frames) {
	auto contest = contestOf(m, command);
	if (!contest) {
		return std::unexpected(contest.error());
	}
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(frames - 1);
	return Flow::Yield;
}

// 257 (docs/design/contest.md, What the script gives and takes): opens the contest's stage and waits until whoever
// plays it closes it, writing each record's place.
Result<Flow> onRunContest(Machine &m) {
	auto contest = contestOf(m, 257);
	if (!contest) {
		return std::unexpected(contest.error());
	}
	(*contest)->places.reset();
	m.state().screenFrames = 0;
	m.state().screen = Screen::ContestStage;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 198 (script-commands/100-199.md, Command 198): starts the player's spin into the contest outfit, for the field, and
// holds the script `kOutfitSpinHold` frames.
Result<Flow> onOutfitSpin(Machine &m) {
	m.state().outfitSpin = OutfitSpin{};
	m.context().until = Until::Frames;
	m.context().wait = kOutfitSpinHold - 1;
	return Flow::Yield;
}

Result<Flow> onContestSyncWait(Machine &m) {
	auto number = values<1>(m);
	return number ? holdContest(m, 249, 2) : std::unexpected(number.error());
}

Result<Flow> onJoinContest(Machine &m) {
	constexpr std::uint16_t kJoinFrames = 4;
	return holdContest(m, 256, kJoinFrames);
}

// 253 and 254: an entrant E and a word slot (values); the slot gets the entrant's trainer's name, or its Pokémon's.
Result<Flow> nameWord(Machine &m, std::uint16_t command, bool pokemon) {
	auto given = values<2>(m);
	auto entrant = given ? entrantOf(m, command, (*given)[0]) : std::unexpected(given.error());
	if (!entrant) {
		return std::unexpected(entrant.error());
	}
	const std::uint16_t at = (*given)[1];
	if (!*entrant) {
		return pokemon ? putWord(m, command, at, Text::MemberName, m.state().contest->slot)
					   : putWord(m, command, at, Text::PlayerName, 0);
	}
	return putWord(m, command, at, Text::ContestName, pokemon ? (*entrant)->nickname : (*entrant)->trainer);
}

Result<Flow> onEntrantName(Machine &m) { return nameWord(m, 253, false); }
Result<Flow> onEntrantPokemonName(Machine &m) { return nameWord(m, 254, true); }

// 255: a word slot and a number (values); the slot gets the number.
Result<Flow> onContestNumber(Machine &m) {
	auto given = values<2>(m);
	return given ? putWord(m, 255, (*given)[0], Text::Number, (*given)[1]) : std::unexpected(given.error());
}

// 258 and 259: a word slot (a value), which gets the contest's rank name (practice's in practice) or its category's.
Result<Flow> contestWord(Machine &m, std::uint16_t command, bool category) {
	auto at = values<1>(m);
	auto contest = at ? contestOf(m, command) : std::unexpected(at.error());
	if (!contest) {
		return std::unexpected(contest.error());
	}
	const ScriptState::Contest &c = **contest;
	const std::uint16_t entry =
		category ? (c.mode == kMode5 ? kMode5Word
									 : static_cast<std::uint16_t>(std::min<int>(kFirstCategoryWord + c.category,
																				kLastCategoryWord)))
				 : (practiceMode(c.mode) ? kPracticeWord : static_cast<std::uint16_t>(kFirstRankWord + c.rank));
	return putWord(m, command, (*at)[0], Text::ContestWord, entry);
}

Result<Flow> onContestRankWord(Machine &m) { return contestWord(m, 258, false); }
Result<Flow> onContestCategoryWord(Machine &m) { return contestWord(m, 259, true); }

Result<Flow> setRead(Machine &m, std::uint16_t command, std::uint16_t out, std::uint16_t value) {
	auto contest = contestOf(m, command);
	auto set = contest ? setVariable(m.state(), out, value) : std::unexpected(contest.error());
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 265: a variable, which gets the player's entrant number, 3.
Result<Flow> onPlayerEntrant(Machine &m) {
	auto out = m.u16();
	return out ? setRead(m, 265, *out, kPlayerEntrant) : std::unexpected(out.error());
}

// 266: an entrant (a value) and a variable, which gets the entrant's look: a computer's from the table, the player's
// 0xBA or 0xBB by gender, or 0 or 0x61 in practice.
Result<Flow> onEntrantLook(Machine &m) {
	auto e = values<1>(m);
	auto out = e ? m.u16() : std::unexpected(e.error());
	auto entrant = out ? entrantOf(m, 266, (*e)[0]) : std::unexpected(out.error());
	if (!entrant) {
		return std::unexpected(entrant.error());
	}
	const bool girl = m.state().gender != 0;
	const bool practice = practiceMode(m.state().contest->mode);
	const std::uint16_t own = practice ? (girl ? kPracticeGirlLook : kPracticeBoyLook) : (girl ? kGirlLook : kBoyLook);
	return setRead(m, 266, *out, *entrant ? (*entrant)->look : own);
}

// 268: a variable, which gets 2 for a practice contest, else 0 (1 is a link contest's).
Result<Flow> onContestKind(Machine &m) {
	auto out = m.u16();
	auto contest = out ? contestOf(m, 268) : std::unexpected(out.error());
	if (!contest) {
		return std::unexpected(contest.error());
	}
	return setRead(m, 268, *out, practiceMode((*contest)->mode) ? kPracticeKind : kNormalKind);
}

// 272: four variables, which get the contest's rank, category, mode and party slot.
Result<Flow> onContestSettings(Machine &m) {
	std::array<std::uint16_t, 4> out{};
	for (std::uint16_t &v : out) {
		auto read = m.u16();
		if (!read) {
			return std::unexpected(read.error());
		}
		v = *read;
	}
	auto contest = contestOf(m, 272);
	if (!contest) {
		return std::unexpected(contest.error());
	}
	const ScriptState::Contest &c = **contest;
	const std::array<std::uint16_t, 4> got{c.rank, c.category, c.mode, c.slot};
	for (std::size_t i = 0; i < out.size(); ++i) {
		if (auto set = setVariable(m.state(), out[i], got[i]); !set) {
			return std::unexpected(set.error());
		}
	}
	return Flow::Continue;
}

// 267: an entrant (a value) and a variable, which gets the entrant's place byte: before the stage, a computer
// entrant's record's +0x2E, and 1 for the player.
Result<Flow> onEntrantPlace(Machine &m) {
	constexpr std::uint16_t kPlayerPlace = 1;
	auto e = values<1>(m);
	auto out = e ? m.u16() : std::unexpected(e.error());
	auto entrant = out ? entrantOf(m, 267, (*e)[0]) : std::unexpected(out.error());
	if (!entrant) {
		return std::unexpected(entrant.error());
	}
	return setRead(m, 267, *out, *entrant ? (*entrant)->place : kPlayerPlace);
}

// 273: an entrant (a value), whose camera flashes start: a list of delays by rank and the entrant's flash bit (none
// for the player), each followed by a flash, which the engine does not show, and its sound (stepFlashes). The
// script goes on; a second 273 before they end stops the game.
Result<Flow> onStartFlashes(Machine &m) {
	auto e = values<1>(m);
	auto entrant = e ? entrantOf(m, 273, (*e)[0]) : std::unexpected(e.error());
	if (!entrant) {
		return std::unexpected(entrant.error());
	}
	ScriptState::Contest &c = *m.state().contest;
	if (c.flashFrames > 0) {
		return fail("273 starts flashes while others run");
	}
	c.flashBit = *entrant && flashBit(**entrant);
	c.flashFrames = flashFrames(c.rank, c.flashBit);
	return Flow::Continue;
}

}  // namespace

void stepFlashes(ScriptState &state) {
	ScriptState::Contest &c = *state.contest;
	if (c.flashFrames > 0 && flashes(c.rank, c.flashBit, --c.flashFrames)) {
		state.sounds.push_back(kFlashSound);
	}
}

namespace {

// 274: no operands; the script waits for 273's flashes to end.
Result<Flow> onWaitFlashes(Machine &m) {
	auto contest = contestOf(m, 274);
	if (!contest) {
		return std::unexpected(contest.error());
	}
	m.context().until = Until::Flashes;
	return Flow::Yield;
}

// 279 and 280: no operands. They set and clear the text printer's contest bits; off-link every message clears them
// again as it starts, so messages are as they were and the script goes on.
Result<Flow> onContestText(Machine &m) {
	auto contest = contestOf(m, 279);
	return contest ? Result<Flow>(Flow::Continue) : std::unexpected(contest.error());
}

// The stage's places by record, or a failure naming `command` before the stage (257) has run.
Result<std::array<std::uint8_t, 4>> placesOf(Machine &m, std::uint16_t command) {
	auto contest = contestOf(m, command);
	if (!contest) {
		return std::unexpected(contest.error());
	}
	if (!(*contest)->places) {
		return fail(std::format("{} reads the contest's places, and its stage (257) has not run", command));
	}
	return *(*contest)->places;
}

// The winner's record: the first with place 0, or none.
std::optional<std::uint16_t> winnerOf(const std::array<std::uint8_t, 4> &places) {
	for (std::uint16_t k = 0; k < places.size(); ++k) {
		if (places[k] == 0) {
			return k;
		}
	}
	return std::nullopt;
}

// 260 and 262: a word slot (a value), which gets the winner's trainer name or its Pokémon's, as 253 and 254 give.
Result<Flow> winnerWord(Machine &m, std::uint16_t command, bool pokemon) {
	auto at = values<1>(m);
	auto places = at ? placesOf(m, command) : std::unexpected(at.error());
	if (!places) {
		return std::unexpected(places.error());
	}
	const auto k = winnerOf(*places);
	if (!k) {
		return fail(std::format("{}: no entrant placed first", command));
	}
	if (*k == 0) {
		return pokemon ? putWord(m, command, (*at)[0], Text::MemberName, m.state().contest->slot)
					   : putWord(m, command, (*at)[0], Text::PlayerName, 0);
	}
	auto entrant = entrantOf(m, command, static_cast<std::uint16_t>(kPlayerEntrant - *k));
	if (!entrant) {
		return std::unexpected(entrant.error());
	}
	return putWord(m, command, (*at)[0], Text::ContestName, pokemon ? (*entrant)->nickname : (*entrant)->trainer);
}

Result<Flow> onWinnerName(Machine &m) { return winnerWord(m, 260, false); }
Result<Flow> onWinnerPokemonName(Machine &m) { return winnerWord(m, 262, true); }

// 263, 264 and 277: a variable, which gets the player's place (record 0's), the winner's entrant number (3 - its
// record, 0 with none), or 0 when the player won and 1 otherwise.
Result<Flow> placeRead(Machine &m, std::uint16_t command) {
	auto out = m.u16();
	auto places = out ? placesOf(m, command) : std::unexpected(out.error());
	if (!places) {
		return std::unexpected(places.error());
	}
	const auto winner = winnerOf(*places);
	const std::uint16_t value = command == 263   ? (*places)[0]
								: command == 264 ? static_cast<std::uint16_t>(winner ? kPlayerEntrant - *winner : 0)
												 : static_cast<std::uint16_t>(winner == 0 ? 0 : 1);
	return setRead(m, command, *out, value);
}

Result<Flow> onPlayerPlace(Machine &m) { return placeRead(m, 263); }
Result<Flow> onWinnerEntrant(Machine &m) { return placeRead(m, 264); }
Result<Flow> onPlayerLost(Machine &m) { return placeRead(m, 277); }

// The contest's ribbon, as a row of the ribbon table (Input::ribbonFields): 0x21 + 4 x category + rank.
std::uint16_t contestRibbon(const ScriptState::Contest &c) {
	constexpr std::uint16_t kFirstContestRibbon = 0x21, kRibbonsPerCategory = 4;
	return static_cast<std::uint16_t>(kFirstContestRibbon + kRibbonsPerCategory * c.category + c.rank);
}

// 269: a variable, which gets 1 when the entered Pokémon holds the contest's ribbon, else 0.
Result<Flow> onHasContestRibbon(Machine &m) {
	auto out = m.u16();
	auto contest = out ? contestOf(m, 269) : std::unexpected(out.error());
	if (!contest) {
		return std::unexpected(contest.error());
	}
	const auto &party = m.input().partyRibbons;
	const std::span<const std::uint16_t> fields = m.input().ribbonFields;
	const std::uint16_t k = contestRibbon(**contest);
	if (!party || (*contest)->slot >= party->size() || k >= fields.size()) {
		return fail("269 needs the party's ribbons and the ribbon table, and they are not given here");
	}
	const auto bit = ribbonBit(fields[k]);
	if (!bit) {
		return fail(std::format("269: ribbon {}'s field {} is no ribbon bit", k, fields[k]));
	}
	const bool held = ((*party)[(*contest)->slot][bit->run] >> bit->bit & 1) != 0;
	return setRead(m, 269, *out, held ? 1 : 0);
}

// 270: a word slot (a value), which gets the contest's ribbon's name.
Result<Flow> onContestRibbonWord(Machine &m) {
	auto at = values<1>(m);
	auto contest = at ? contestOf(m, 270) : std::unexpected(at.error());
	if (!contest) {
		return std::unexpected(contest.error());
	}
	return putWord(m, 270, (*at)[0], Text::RibbonName, contestRibbon(**contest));
}

// 271: a variable, which gets the prize for a win, 0x48 + 5 x rank + the category's place in (1, 2, 0, 4, 3), or
// 0xFFFF when the player did not place first.
Result<Flow> onContestPrize(Machine &m) {
	constexpr std::uint16_t kFirstPrize = 0x48, kNoPrize = 0xFFFF;
	constexpr std::array<std::uint8_t, kContestCategories> kCategoryOrder{1, 2, 0, 4, 3};
	auto out = m.u16();
	auto places = out ? placesOf(m, 271) : std::unexpected(out.error());
	if (!places) {
		return std::unexpected(places.error());
	}
	const ScriptState::Contest &c = *m.state().contest;
	const std::uint16_t prize = (*places)[0] != 0 ? kNoPrize
												  : static_cast<std::uint16_t>(kFirstPrize + kContestCategories * c.rank +
																			   kCategoryOrder.at(c.category));
	return setRead(m, 271, *out, prize);
}

}  // namespace

void addContestCommands(Commands &c) {
	c.set(Command::SetUpContest, onSetUpContest);
	c.set(Command::OutfitSpin, onOutfitSpin);
	c.set(Command::RunContest, onRunContest);
	c.set(Command::CloseContest, onCloseContest);
	c.set(Command::ContestSyncWait, onContestSyncWait);
	c.set(Command::JoinContest, onJoinContest);
	c.set(Command::EntrantName, onEntrantName);
	c.set(Command::EntrantPokemonName, onEntrantPokemonName);
	c.set(Command::ContestNumber, onContestNumber);
	c.set(Command::ContestRankWord, onContestRankWord);
	c.set(Command::ContestCategoryWord, onContestCategoryWord);
	c.set(Command::PlayerEntrant, onPlayerEntrant);
	c.set(Command::EntrantLook, onEntrantLook);
	c.set(Command::ContestKind, onContestKind);
	c.set(Command::ContestSettings, onContestSettings);
	c.set(Command::EntrantPlace, onEntrantPlace);
	c.set(Command::StartFlashes, onStartFlashes);
	c.set(Command::WaitFlashes, onWaitFlashes);
	c.set(Command::ContestTextOn, onContestText);
	c.set(Command::ContestTextOff, onContestText);
	c.set(Command::WinnerName, onWinnerName);
	c.set(Command::WinnerPokemonName, onWinnerPokemonName);
	c.set(Command::ContestPlace, onPlayerPlace);
	c.set(Command::WinnerEntrant, onWinnerEntrant);
	c.set(Command::PlayerLost, onPlayerLost);
	c.set(Command::HasContestRibbon, onHasContestRibbon);
	c.set(Command::ContestRibbonWord, onContestRibbonWord);
	c.set(Command::ContestPrize, onContestPrize);
}

}  // namespace pt::script
