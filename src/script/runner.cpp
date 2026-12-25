#include "script/runner.h"

#include "formats/sound.h"

#include <algorithm>
#include <format>
#include <limits>
#include <utility>

namespace pt::script {

namespace {

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

constexpr std::uint16_t kEntryEnd = 0xFD13;

// One step of 774's list (script-commands/700-799.md, Command 774): the cursor's row runs to the middle of the window,
// row 3 going up and 4 going down with 8 rows, and the list then scrolls under it; at the list's ends the row runs to
// the window's edge and stops.
void scrollStep(Menu &menu, bool down) {
	const auto count = static_cast<std::uint8_t>(menu.options.size());
	const auto rows = std::min(count, kListRows);
	const auto upHold = static_cast<std::uint8_t>(rows / 2 == 0 ? 0 : rows / 2 - 1);
	const auto downHold = static_cast<std::uint8_t>((rows + 1) / 2);
	auto row = static_cast<std::uint8_t>(menu.cursor - menu.top);
	if (!down) {
		if (menu.top == 0) {
			row = row > 0 ? static_cast<std::uint8_t>(row - 1) : row;
		} else if (row > upHold) {
			--row;
		} else {
			row = upHold;
			--menu.top;
		}
	} else if (menu.top == count - rows) {
		row = row + 1 < rows ? static_cast<std::uint8_t>(row + 1) : row;
	} else if (row < downHold) {
		++row;
	} else {
		row = downHold;
		++menu.top;
	}
	menu.cursor = static_cast<std::uint8_t>(menu.top + row);
}

// The choice menu's answer this frame, if it ends: keys count from `kMenuDeaf` frames after 67, one a frame, A before B
// before up before down before left and right; up and down wrap only with 4 or more options, and never in 68's list;
// left and right move by a column in 72's columns (game-scripts.md, Choice menus, List menus, Command 72).
std::optional<std::uint16_t> answered(Menu &menu, const Input &input) {
	if (++menu.age < kMenuDeaf) {
		return std::nullopt;
	}
	const auto count = static_cast<std::uint8_t>(menu.options.size());
	const std::uint8_t wrapsFrom = menu.list ? std::uint8_t{0xFF} : std::uint8_t{4};
	if (input.press || (input.pressed & pad::a) != 0) {
		return menu.options[menu.cursor].value;
	}
	if ((input.pressed & pad::b) != 0) {
		return menu.cancel ? std::optional<std::uint16_t>{kMenuCancelled} : std::nullopt;
	}
	if (menu.keptIn) {
		// 774's list: up and down a row, left and right a window's rows (script-commands/700-799.md, Command 774).
		const auto rows = std::min(count, kListRows);
		if ((input.pressed & (pad::up | pad::down)) != 0) {
			scrollStep(menu, (input.pressed & pad::up) == 0);
		} else if ((input.pressed & (pad::left | pad::right)) != 0) {
			for (std::uint8_t i = 0; i < rows; ++i) {
				scrollStep(menu, (input.pressed & pad::left) == 0);
			}
		}
		return std::nullopt;
	}
	if ((input.pressed & pad::up) != 0) {
		menu.cursor = menu.cursor > 0 ? static_cast<std::uint8_t>(menu.cursor - 1)
				: count >= wrapsFrom ? static_cast<std::uint8_t>(count - 1) : menu.cursor;
	} else if ((input.pressed & pad::down) != 0) {
		menu.cursor = menu.cursor + 1 < count ? static_cast<std::uint8_t>(menu.cursor + 1)
				: count >= wrapsFrom ? std::uint8_t{0} : menu.cursor;
	} else if (menu.columns > 1 && (input.pressed & (pad::left | pad::right)) != 0) {
		// 72's columns are filled down first, so a column over is a column's height away; the cursor stops at the
		// first and the last column (not run past them in the game).
		const auto rows = static_cast<std::uint8_t>((count + menu.columns - 1) / menu.columns);
		if ((input.pressed & pad::left) != 0) {
			menu.cursor = menu.cursor >= rows ? static_cast<std::uint8_t>(menu.cursor - rows) : menu.cursor;
		} else {
			menu.cursor = menu.cursor + rows < count ? static_cast<std::uint8_t>(menu.cursor + rows) : menu.cursor;
		}
	}
	return std::nullopt;
}

// What a Leave or Page wait gives this frame, if it ends (script-commands/000-099.md, Commands 58 and 59). A direction
// turns the player; of several, up comes first, then down, left, right.
std::optional<std::uint16_t> leftSign(ScriptState &state, Until until, const Input &input) {
	if (until == Until::Page && input.messageOut) {
		return 2;
	}
	if (until == Until::Leave && (input.pressed & (pad::a | pad::b)) != 0) {
		return 0;
	}
	constexpr std::array<std::uint16_t, 4> kWays{pad::up, pad::down, pad::left, pad::right};
	for (std::uint8_t f = 0; f < kWays.size(); ++f) {
		if ((input.pressed & kWays[f]) != 0) {
			state.turnPlayer = f;
			return 0;
		}
	}
	if ((input.pressed & pad::x) != 0) {
		return 1;
	}
	return std::nullopt;
}

// What the YES/NO menu gives this frame, if it is answered (script-commands/000-099.md, Command 62): A the entry under
// the cursor, B NO; up and down move the cursor, which stops at the ends.
std::optional<std::uint16_t> chosen(ScriptState &state, const Input &input) {
	std::uint8_t &cursor = *state.choice;
	if ((input.pressed & pad::a) != 0) {
		return cursor;
	}
	if ((input.pressed & pad::b) != 0) {
		return 1;
	}
	if ((input.pressed & pad::up) != 0) {
		cursor = 0;
	} else if ((input.pressed & pad::down) != 0) {
		cursor = 1;
	}
	return std::nullopt;
}


// What a waiting context does on a frame its wait is over (`Until`): hold, go on to run, or end its frame there and
// run the next (Done: the game's poll that finds a wait over ends the scripts' pass, open-items.md O34).
enum class Next : std::uint8_t { Hold, Go, Done };
using Wait = Result<Next> (*)(ScriptState &, Context &, const Input &);

Next holdIf(bool hold) { return hold ? Next::Hold : Next::Go; }
bool aOrB(const Input &input) { return input.press || (input.pressed & pad::b) != 0; }

Result<Next> afterFrames(ScriptState &, Context &, const Input &) { return Next::Go; }
Result<Next> afterMessage(ScriptState &, Context &, const Input &input) { return holdIf(!input.messageOut); }
Result<Next> afterPress(ScriptState &, Context &, const Input &input) { return holdIf(!aOrB(input)); }
Result<Next> afterPressOrWay(ScriptState &, Context &, const Input &input) {
	constexpr std::uint16_t kWays = pad::up | pad::down | pad::left | pad::right;
	return holdIf(!aOrB(input) && (input.pressed & kWays) == 0);
}
Result<Next> afterStill(ScriptState &, Context &, const Input &input) { return input.still ? Next::Done : Next::Hold; }

// Goes on `frames` frames after this poll, counting it: waits whose end the game's next pass finds, then runs the
// command in the pass after, its passes 2 frames apart in the field (open-items.md, O37 and O40).
Next goOnIn(Context &c, std::uint16_t frames) {
	c.wait = static_cast<std::uint16_t>(frames - 1);
	c.until = Until::Frames;
	return Next::Hold;
}

// The caller goes on 4 frames after the 21; this poll is the frame after it (script-commands/000-099.md, Commands 20
// and 21).
Result<Next> afterCalled(ScriptState &state, Context &c, const Input &) {
	constexpr std::uint16_t kAfterPoll = 3;
	return state.calling ? Next::Hold : goOnIn(c, kAfterPoll);
}
// The script goes on 3 frames after the count is back to 0; this poll is the frame after it (game-scripts.md,
// Movement lists).
Result<Next> afterMoved(ScriptState &state, Context &c, const Input &) {
	constexpr std::uint16_t kAfterPoll = 2;
	return state.moving > 0 ? Next::Hold : goOnIn(c, kAfterPoll);
}
Result<Next> afterBattle(ScriptState &state, Context &, const Input &) { return holdIf(state.battle.has_value()); }
// After an open or a close is served the script goes on 4 frames later; after 55's build, at once (game-scripts.md,
// Signboards).
Result<Next> afterBoard(ScriptState &state, Context &c, const Input &) {
	if (state.board && state.board->request != boardRequest::kNone) {
		return Next::Hold;
	}
	return c.answer == boardRequest::kBuild ? Next::Go : goOnIn(c, kAfterServe);
}
Result<Next> afterShop(ScriptState &state, Context &, const Input &) { return holdIf(state.shop.has_value()); }
Result<Next> afterGoodsShop(ScriptState &s, Context &, const Input &) { return holdIf(s.goodsShop.has_value()); }
Result<Next> afterWatering(ScriptState &s, Context &, const Input &) { return holdIf(wateringHolds(s.watering)); }
Result<Next> afterStarter(ScriptState &state, Context &, const Input &) { return holdIf(state.starterScreen); }
Result<Next> afterPartyPick(ScriptState &state, Context &, const Input &) { return holdIf(state.partyScreen); }
Result<Next> afterPicture(ScriptState &s, Context &, const Input &) { return holdIf(s.picture && s.picture->moving); }
Result<Next> afterTrade(ScriptState &state, Context &, const Input &) { return holdIf(state.tradeDemo.has_value()); }
Result<Next> afterWarp(ScriptState &state, Context &, const Input &) { return holdIf(state.warpTo.has_value()); }
Result<Next> afterMount(ScriptState &state, Context &, const Input &) { return holdIf(state.mount.has_value()); }
Result<Next> afterGymTurn(ScriptState &state, Context &, const Input &) { return holdIf(state.gymTurn.has_value()); }
Result<Next> afterEgg(ScriptState &state, Context &, const Input &) { return holdIf(state.gift.has_value()); }
Result<Next> afterFade(ScriptState &state, Context &, const Input &) {
	return holdIf(state.fade && state.fade->elapsed < fadeFrames(*state.fade));
}

// The game goes on 2 frames after the fade's last tick.
Result<Next> afterVolume(ScriptState &state, Context &c, const Input &) {
	if (state.musicVolume.left == 0) {
		c.wait = 1;
		c.until = Until::Frames;
	}
	return Next::Hold;
}

// The game lowers the variable on every other frame and goes on at the next of them after 0.
Result<Next> afterCount(ScriptState &state, Context &c, const Input &) {
	auto left = variable(state, c.answer);
	if (!left) {
		return std::unexpected(std::move(left.error()));
	}
	const auto lowered = static_cast<std::uint16_t>(*left - 1);
	if (auto set = setVariable(state, c.answer, lowered); !set) {
		return std::unexpected(std::move(set.error()));
	}
	c.wait = 1;
	if (lowered == 0) {
		c.until = Until::Frames;
	}
	return Next::Hold;
}

Result<Next> afterTimer(ScriptState &, Context &c, const Input &) {
	c.wait = 1;
	if (--c.answer == 0) {
		c.until = Until::Frames;
	}
	return Next::Hold;
}

// 618's phases: at each one's end the person is hidden or shown in turn, until none is left.
Result<Next> afterFlashes(ScriptState &state, Context &, const Input &) {
	return holdIf(state.contest && state.contest->flashFrames > 0);
}

Result<Next> afterBlink(ScriptState &state, Context &c, const Input &) {
	if (!state.blink) {
		return fail("618 waits with no person blinking");
	}
	Blink &b = *state.blink;
	if (b.phasesLeft == 0) {
		state.blink.reset();
		return Next::Go;
	}
	if (state.peopleShown.size() >= kPeopleShown) {
		return fail(std::format("618: at most {} people are shown or hidden at once", kPeopleShown));
	}
	--b.phasesLeft;
	b.hidden = !b.hidden;
	state.peopleShown.push_back(PersonShown{b.person, !b.hidden});
	c.wait = static_cast<std::uint16_t>(b.phaseFrames - 1);
	return Next::Hold;
}

Result<Next> afterDoor(ScriptState &state, Context &c, const Input &) {
	const auto door = std::ranges::find(state.doors, c.answer, &Door::tag);
	if (door == state.doors.end()) {
		return fail(std::format("361 waits for door {}, which 362 freed", c.answer));
	}
	return holdIf(door->animation != kDoorStill && door->elapsed < doorFrames(door->model, door->animation));
}

// Once `waiting` is over, the variable in `answer` gets `result`.
Result<Next> answerWhenDone(ScriptState &state, Context &c, bool waiting, bool result) {
	if (waiting) {
		return Next::Hold;
	}
	if (auto set = setVariable(state, c.answer, result ? 1 : 0); !set) {
		return std::unexpected(std::move(set.error()));
	}
	return Next::Go;
}
// 187 and 625 wait for their screen to close, give the variable its answer, then go on after the screen's way back:
// this poll is the frame after the one that closed it (625's frames are taken as 187's: guess).
Result<Next> afterNaming(ScriptState &state, Context &c, const Input &) {
	if (!state.naming) {
		return fail("187 or 625 waits for a naming screen that is gone");
	}
	if (!state.naming->closed) {
		return Next::Hold;
	}
	const bool written = state.naming->written;
	state.naming.reset();
	if (auto set = setVariable(state, c.answer, written ? kNameWritten : kNameKept); !set) {
		return std::unexpected(std::move(set.error()));
	}
	return goOnIn(c, static_cast<std::uint16_t>((written ? kNameWrittenFrames : kNameKeptFrames) - 1));
}
Result<Next> afterGift(ScriptState &state, Context &c, const Input &) {
	return answerWhenDone(state, c, state.gift.has_value(), state.giftAdded);
}
Result<Next> afterTramRide(ScriptState &state, Context &, const Input &) { return holdIf(state.tramRide.has_value()); }
Result<Next> afterSail(ScriptState &state, Context &, const Input &) { return holdIf(state.sail.has_value()); }
Result<Next> afterRecords(ScriptState &state, Context &, const Input &) { return holdIf(state.recordsScreen.has_value()); }
Result<Next> afterFrontierRecord(ScriptState &state, Context &, const Input &) {
	return holdIf(state.frontierRecord.has_value());
}
Result<Next> afterTowerRecord(ScriptState &state, Context &, const Input &) {
	return holdIf(state.towerRecord.has_value());
}
Result<Next> afterScreen(ScriptState &state, Context &, const Input &) { return holdIf(state.screen.has_value()); }
Result<Next> afterFrontier(ScriptState &state, Context &, const Input &) { return holdIf(state.frontier.has_value()); }
Result<Next> afterTeamPick(ScriptState &state, Context &, const Input &) {
	return holdIf(state.teamPickScreen.has_value());
}
// 368's water: its sound starts as this wait's frames end, plays `answer` frames, and stops as long before the script.
Result<Next> afterWater(ScriptState &state, Context &c, const Input &input) {
	const std::uint16_t moves = std::exchange(c.answer, std::uint16_t{0});
	if (moves != 0) {
		c.wait = static_cast<std::uint16_t>(moves - 1);
		return askSound(state, input, kWaterSound).transform([] { return Next::Hold; });
	}
	return stopSound(state, input, kWaterSound).transform([&] { return goOnIn(c, kWaterSoundMargin); });
}
Result<Next> afterExtraSave(ScriptState &state, Context &, const Input &) { return holdIf(state.extraSaveAsked); }
Result<Next> afterSave(ScriptState &state, Context &c, const Input &) {
	return answerWhenDone(state, c, state.saveAsked, state.saveWritten);
}

// 75 waits on its player and 79 on the jingle's, then the sound's tail; 79 also waits out 78's countdown.
Result<Next> afterSound(ScriptState &state, Context &c, const Input &) {
	const bool jingle = c.until == Until::Jingle;
	const std::size_t player = jingle ? kJinglePlayer : c.answer;
	if (player < kSoundPlayers && state.playing[player] > 0) {
		return Next::Hold;
	}
	const std::uint32_t countdown = jingle ? std::exchange(state.jingleWait, 0) : 0;
	c.wait = static_cast<std::uint16_t>(kSoundTail - 1 + kJingleCountFrames * countdown);
	c.until = jingle ? Until::Resume : Until::Frames;
	return Next::Hold;
}

// The answer goes to the variable in `answer`; the script goes on in the next frame.
Result<Next> answerThen(ScriptState &state, Context &c, std::optional<std::uint16_t> answer, std::uint16_t after) {
	if (!answer) {
		return Next::Hold;
	}
	if (auto set = setVariable(state, c.answer, *answer); !set) {
		return std::unexpected(std::move(set.error()));
	}
	c.until = Until::Frames;
	c.wait = after;
	return Next::Hold;
}
// The scripts' menus' sound (field-menus.md, The scripts' menus): as the cursor moves, on A and on B.
constexpr std::uint16_t kMenuSound = 1500;

Result<Next> afterChoice(ScriptState &state, Context &c, const Input &input) {
	if (!state.choice) {
		return fail("62 waits for a YES/NO menu that is not there");
	}
	const auto before = state.choice;
	const auto answer = chosen(state, input);
	if (answer || state.choice != before) {
		if (auto asked = askSound(state, input, kMenuSound); !asked) {
			return std::unexpected(asked.error());
		}
	}
	if (answer) {
		state.choice.reset();
	}
	return answerThen(state, c, answer, 0);
}
Result<Next> afterMenu(ScriptState &state, Context &c, const Input &input) {
	if (!state.menu || !state.menu->shown) {
		return fail("67 waits for a choice menu that is not there");
	}
	// The script goes on kMenuAfter frames after a press on an even frame after 67 or 71, one more on an odd one, and
	// one more again for 65's and 69's menus (game-scripts.md, Choice menus).
	const auto before = state.menu->cursor;
	const auto answer = answered(*state.menu, input);
	const bool refused = !answer && state.menu->age >= kMenuDeaf && (input.pressed & pad::b) != 0;
	if (answer || refused || state.menu->cursor != before) {
		if (auto asked = askSound(state, input, kMenuSound); !asked) {
			return std::unexpected(asked.error());
		}
	}
	// 774's list writes its place back after each move (script-commands/700-799.md, Command 774).
	if (const auto kept = state.menu->keptIn) {
		const auto row = static_cast<std::uint16_t>(state.menu->cursor - state.menu->top);
		const std::uint16_t top = state.menu->top;
		for (const auto &[variable, value] : {std::pair{(*kept)[0], top}, std::pair{(*kept)[1], row}}) {
			if (auto set = setVariable(state, variable, value); !set) {
				return std::unexpected(std::move(set.error()));
			}
		}
	}
	const auto after = static_cast<std::uint16_t>(kMenuAfter - 1 + (state.menu->age & 1) + (state.menu->own ? 1 : 0));
	if (answer) {
		state.menu.reset();
	}
	return answerThen(state, c, answer, after);
}

Result<Next> afterSign(ScriptState &state, Context &c, const Input &input) {
	const auto left = leftSign(state, c.until, input);
	if (!left) {
		return Next::Hold;
	}
	if (auto set = setVariable(state, c.answer, *left); !set) {
		return std::unexpected(std::move(set.error()));
	}
	return Next::Go;
}

Result<Next> afterResume(ScriptState &state, Context &, const Input &) {
	state.musicPaused = false;
	return Next::Go;
}

// Each wait's check, by `Until`.
constexpr std::array<Wait, static_cast<std::size_t>(kLastUntil) + 1> kWaits = [] {
	std::array<Wait, static_cast<std::size_t>(kLastUntil) + 1> w{};
	w.fill(afterFrames);
	const auto at = [&w](Until u, Wait f) { w[static_cast<std::size_t>(u)] = f; };
	at(Until::MessageOut, afterMessage);
	at(Until::Press, afterPress);
	at(Until::PressOrWay, afterPressOrWay);
	at(Until::Still, afterStill);
	at(Until::Called, afterCalled);
	at(Until::Moved, afterMoved);
	at(Until::Battle, afterBattle);
	at(Until::Board, afterBoard);
	at(Until::Leave, afterSign);
	at(Until::Page, afterSign);
	at(Until::Choice, afterChoice);
	at(Until::Fade, afterFade);
	at(Until::Count, afterCount);
	at(Until::Sound, afterSound);
	at(Until::Jingle, afterSound);
	at(Until::Resume, afterResume);
	at(Until::Menu, afterMenu);
	at(Until::Shop, afterShop);
	at(Until::GoodsShop, afterGoodsShop);
	at(Until::Watering, afterWatering);
	at(Until::Warp, afterWarp);
	at(Until::Volume, afterVolume);
	at(Until::Timer, afterTimer);
	at(Until::Save, afterSave);
	at(Until::ExtraSave, afterExtraSave);
	at(Until::TramRide, afterTramRide);
	at(Until::Sail, afterSail);
	at(Until::Records, afterRecords);
	at(Until::FrontierRecord, afterFrontierRecord);
	at(Until::TowerRecord, afterTowerRecord);
	at(Until::Screen, afterScreen);
	at(Until::Frontier, afterFrontier);
	at(Until::TeamPick, afterTeamPick);
	at(Until::Door, afterDoor);
	at(Until::Blink, afterBlink);
	at(Until::Flashes, afterFlashes);
	at(Until::Starter, afterStarter);
	at(Until::Gift, afterGift);
	at(Until::Mount, afterMount);
	at(Until::PartyPick, afterPartyPick);
	at(Until::Water, afterWater);
	at(Until::Trade, afterTrade);
	at(Until::Picture, afterPicture);
	at(Until::GymTurn, afterGymTurn);
	at(Until::Egg, afterEgg);
	at(Until::Naming, afterNaming);
	return w;
}();

}  // namespace

Result<std::uint8_t> Machine::u8() {
	Context &c = context();
	if (!rom::fits(file_, c.position, 1)) {
		return fail("operand past the end of the file");
	}
	return file_[c.position++];
}

Result<std::uint16_t> Machine::u16() {
	Context &c = context();
	if (!rom::fits(file_, c.position, 2)) {
		return fail("operand past the end of the file");
	}
	const std::uint16_t v = rom::le16(file_, c.position);
	c.position += 2;
	return v;
}

Result<std::int32_t> Machine::s32() {
	Context &c = context();
	if (!rom::fits(file_, c.position, 4)) {
		return fail("operand past the end of the file");
	}
	const auto v = static_cast<std::int32_t>(rom::le32(file_, c.position));
	c.position += 4;
	return v;
}

Result<void> Machine::jump(std::int32_t relative) {
	Context &c = context();
	const std::int64_t target = std::int64_t{c.position} + relative;
	// A target must leave room for a command word.
	if (target < 0 || target + 2 > static_cast<std::int64_t>(file_.size())) {
		return fail(std::format("jump to {} outside the file", target));
	}
	c.position = static_cast<std::uint32_t>(target);
	return {};
}

Result<void> Machine::call(std::int32_t relative) {
	Context &c = context();
	// The game refuses the push of a full stack and jumps anyway, so its return would go astray; here it is an error.
	if (c.stack.size() >= kCallDepth) {
		return fail("call stack full");
	}
	const std::uint32_t from = c.position;
	if (auto j = jump(relative); !j) {
		return j;
	}
	c.stack.push_back(from);
	return {};
}

Result<void> Machine::back() {
	Context &c = context();
	if (c.stack.empty()) {
		return fail("return with no call to return to");
	}
	c.position = c.stack.back();
	c.stack.pop_back();
	return {};
}

void Commands::set(std::uint16_t id, Meaning meaning) {
	if (id < table_.size()) {
		table_[id] = std::move(meaning);
	}
}

const Commands::Meaning *Commands::find(std::uint16_t id) const {
	return id < table_.size() && table_[id] ? &table_[id] : nullptr;
}

std::vector<std::uint16_t> Commands::known() const {
	std::vector<std::uint16_t> out;
	for (std::size_t id = 0; id < table_.size(); ++id) {
		if (table_[id]) {
			out.push_back(static_cast<std::uint16_t>(id));
		}
	}
	return out;
}

Result<void> start(ScriptState &state, const Files &files, const formats::ScriptRef &ref) {
	auto bytes = files(ref.file);
	if (!bytes) {
		return fail(std::format("script file {}: {}", ref.file, bytes.error().message));
	}
	// Only the entry table is read: the commands are checked as they run. Entries are 4-byte offsets, each from its
	// own end, up to the end mark or the first script (game-scripts.md), as readScriptFile reads them.
	const rom::Bytes data = *bytes;
	std::size_t at = 0, first = data.size(), position = 0;
	for (std::size_t n = 0;; ++n) {
		if (!rom::fits(data, at, 2) || rom::le16(data, at) == kEntryEnd || at >= first || !rom::fits(data, at, 4)) {
			return fail(std::format("script file {} has no entry {}", ref.file, ref.entry));
		}
		const std::int64_t target = static_cast<std::int64_t>(at) + 4 + static_cast<std::int32_t>(rom::le32(data, at));
		if (target < 0 || target >= static_cast<std::int64_t>(data.size())) {
			return fail(std::format("script file {}: entry {} outside the file", ref.file, n));
		}
		first = std::min(first, static_cast<std::size_t>(target));
		if (n == ref.entry) {
			position = static_cast<std::size_t>(target);
			break;
		}
		at += 4;
	}
	Context c;
	c.file = ref.file;
	c.messages = ref.messages;
	c.entry = ref.entry;
	c.position = static_cast<std::uint32_t>(position);
	state.contexts.push_back(std::move(c));
	return {};
}

Result<Flow> run(ScriptState &state, const Commands &commands, const Files &files, const Input &input,
				 std::size_t index, rom::Bytes file, std::size_t limit) {
	if (index >= state.contexts.size()) {
		return fail(std::format("no context {}", index));
	}
	for (std::size_t n = 0; n < limit; ++n) {
		const std::uint32_t at = state.contexts[index].position;
		const std::uint16_t fileId = state.contexts[index].file, entry = state.contexts[index].entry;
		const auto where = [&] { return std::format("script file {} entry {} at {:#x}", fileId, entry, at); };
		if (!rom::fits(file, at, 2)) {
			return fail(std::format("{}: past the end of the file", where()));
		}
		const std::uint16_t id = rom::le16(file, at);
		const Commands::Meaning *meaning = commands.find(id);
		if (meaning == nullptr) {
			// Unknown, or past the game's table: either way nothing can run it.
			return std::unexpected(Error{std::format("{}: command {} has no known meaning", where(), id), id, true});
		}
		state.contexts[index].position = at + 2;
		Machine m(state, files, input, index, file, id);
		auto flow = (*meaning)(m);
		if (!flow) {
			state.contexts[index].position = at;
			Error e = std::move(flow.error());
			e.message = std::format("{}: command {}: {}", where(), id, e.message);
			e.command = id;
			return std::unexpected(std::move(e));
		}
		if (*flow != Flow::Continue) {
			return *flow;
		}
	}
	const Context &c = state.contexts[index];
	return fail(std::format("script file {} entry {}: more than {} commands without yielding", c.file, c.entry, limit));
}

Result<void> startSound(ScriptState &state, const SoundLength &length) {
	if (length.player >= kSoundPlayers) {
		return fail(std::format("sound player {} is past the last, {}", length.player, kSoundPlayers - 1));
	}
	state.playing[length.player] =
		length.updates && *length.updates < kEndless - kSoundStartUpdates ? *length.updates + kSoundStartUpdates : kEndless;
	return {};
}

Result<void> askSound(ScriptState &state, const Input &input, std::uint16_t n) {
	state.sounds.push_back(n);
	if (!input.soundOf) {
		return {};
	}
	auto length = input.soundOf(n);
	if (!length) {
		return fail(length.error().message);
	}
	return *length ? startSound(state, **length) : Result<void>{};
}

Result<void> step(ScriptState &state, const Commands &commands, const Files &files, const Input &input,
				  std::size_t limit) {
	std::vector<bool> ended(state.contexts.size(), false);
	Result<void> out;
	state.soundCycles += formats::sound::frameCycles;
	const std::uint32_t updates = state.soundCycles / formats::sound::updateCycles;
	state.soundCycles %= formats::sound::updateCycles;
	for (std::uint32_t &left : state.playing) {
		if (left != kEndless) {
			left -= std::min(left, updates);
		}
	}
	if (state.board && state.board->request != boardRequest::kNone &&
		++state.board->frames >= (state.board->request == boardRequest::kBuild ? 1 : kBoardFrames)) {
		if (state.board->request == boardRequest::kClose) {
			state.message.reset();  // off the screen with its text; built still, for 56 to open or remove
		}
		state.board->up = std::exchange(state.board->request, boardRequest::kNone) == boardRequest::kOpen;
		state.board->frames = 0;
	}
	if (state.timedRun && *state.timedRun != std::numeric_limits<std::uint32_t>::max()) {
		++*state.timedRun;
	}
	// 800's screen ends by itself (script-commands/100-199.md, Commands 169, 170, 800 and 738).
	if (state.screen) {
		if (state.screenFrames < std::numeric_limits<std::uint16_t>::max()) {
			++state.screenFrames;
		}
		if (*state.screen == Screen::Overlay121 && state.screenFrames >= kTimedScreenFrames) {
			state.screen.reset();
		}
	}
	if (state.screenEffect && state.screenEffect->elapsed < std::numeric_limits<std::uint16_t>::max()) {
		++state.screenEffect->elapsed;
	}
	for (Door &d : state.doors) {
		if (d.animation != kDoorStill && d.elapsed < doorFrames(d.model, d.animation)) {
			++d.elapsed;
		}
	}
	if (state.walkways && state.walkways->turn &&
		++state.walkways->turn->elapsed >= walkwayTurnFrames(state.walkways->turn->kind)) {
		state.walkways->turn.reset();
	}
	if (state.propRounds && !state.propRounds->parked &&
		state.propRounds->elapsed < std::numeric_limits<std::uint16_t>::max()) {
		++state.propRounds->elapsed;
	}
	if (state.leagueProp && ++state.leagueProp->elapsed >= leaguePropFrames(state.leagueProp->balls)) {
		state.leagueProp.reset();
	}
	moveWater(state);
	if (state.propAnimation) {
		const std::uint16_t elapsed = ++state.propAnimation->elapsed;
		if (elapsed == kPropStartFrame) {
			state.sounds.push_back(kPropStartSound);
		} else if (elapsed == propEndFrame(state.propAnimation->set)) {
			state.sounds.push_back(kPropEndSound);
		} else if (elapsed >= propAnimationFrames(state.propAnimation->set)) {
			state.propAnimation.reset();
		}
	}
	stepMusicFade(state);
	stepPicture(state);
	if (state.fade && state.fade->elapsed < fadeFrames(*state.fade)) {
		++state.fade->elapsed;
	}
	if (state.cutIn && ++state.cutIn->elapsed == kCutInCryFrame) {
		state.cries.push_back(state.cutIn->species);
	}
	if (state.cutIn && state.cutIn->elapsed >= kCutInFrames) {
		state.cutIn.reset();
	}
	if (state.outfitSpin) {
		const std::uint16_t elapsed = ++state.outfitSpin->elapsed;
		state.contestOutfit = state.contestOutfit || elapsed >= kOutfitLookFrame;
		if (elapsed >= kOutfitSpinFrames) {
			state.outfitSpin.reset();
		}
	}
	if (state.mount) {
		Mount &m = *state.mount;
		if (++m.elapsed == kMountCutInFrame) {
			state.cutIn = CutIn{m.slot, m.species, 0};
		}
		// By MountKind: what the field is asked for.
		constexpr std::array<bool ScriptState::*, 3> kAsks{&ScriptState::surfAsked, &ScriptState::climbAsked,
														  &ScriptState::waterfallAsked};
		const auto kind = static_cast<std::size_t>(m.kind);
		if (m.elapsed == kMountAsks[kind]) {
			state.*kAsks[kind] = true;
		}
		if (const auto end = kMountEnds[kind]; end && m.elapsed >= *end) {
			state.mount.reset();
		}
	}
	if (state.contest) {
		stepFlashes(state);
	}
	if (state.personShake && ++state.personShake->elapsed >= shakeFrames(*state.personShake)) {
		state.personShake.reset();
	}
	if (state.breakEffect && ++state.breakEffect->elapsed >= kBreakFrames) {
		const std::uint16_t done = state.breakEffect->variable;
		state.breakEffect.reset();
		if (auto set = setVariable(state, done, 1); !set) {
			return std::unexpected(set.error());
		}
	}
	for (std::size_t i = 0; i < state.contexts.size() && out; ++i) {
		Context &c = state.contexts[i];
		// A press on any frame ends 400's count at its next lowering.
		if (c.until == Until::Timer && aOrB(input)) {
			c.answer = 1;
		}
		if (c.wait > 0) {
			--c.wait;
			continue;
		}
		auto next = kWaits[static_cast<std::size_t>(c.until)](state, c, input);
		if (!next) {
			out = std::unexpected(std::move(next.error()));
			break;
		}
		if (*next == Next::Hold) {
			continue;
		}
		c.until = Until::Frames;
		if (*next == Next::Done) {
			continue;
		}
		auto bytes = files(c.file);
		if (!bytes) {
			out = fail(std::format("script file {}: {}", c.file, bytes.error().message));
			break;
		}
		auto flow = run(state, commands, files, input, i, *bytes, limit);
		if (!flow) {
			out = std::unexpected(std::move(flow.error()));
		} else {
			// A meaning may have started contexts after this one.
			ended.resize(state.contexts.size(), false);
			ended[i] = *flow == Flow::End;
		}
	}
	ended.resize(state.contexts.size(), false);
	std::size_t keep = 0;
	for (std::size_t i = 0; i < state.contexts.size(); ++i) {
		if (!ended[i]) {
			if (keep != i) {
				state.contexts[keep] = std::move(state.contexts[i]);
			}
			++keep;
		}
	}
	state.contexts.resize(keep);
	if (state.contexts.empty()) {
		state.sightings = {};  // the sight script is over (Commands 182-185)
	}
	return out;
}

}  // namespace pt::script
