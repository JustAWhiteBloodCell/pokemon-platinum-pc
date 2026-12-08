#include "script/runner.h"

#include "formats/sound.h"

#include <algorithm>
#include <format>
#include <utility>

namespace pt::script {

namespace {

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

constexpr std::uint16_t entryEnd = 0xFD13;

// The choice menu's answer this frame, if it ends: keys count from `menuDeaf` frames after 67, one a frame, A before B
// before up before down; up and down wrap only with 4 or more options, and never in 68's list (game-scripts.md,
// Choice menus, List menus).
std::optional<std::uint16_t> answered(Menu &menu, const Input &input) {
	if (++menu.age < menuDeaf) {
		return std::nullopt;
	}
	const auto count = static_cast<std::uint8_t>(menu.options.size());
	const std::uint8_t wrapsFrom = menu.list ? std::uint8_t{0xFF} : std::uint8_t{4};
	if (input.press || (input.pressed & pad::a) != 0) {
		return menu.options[menu.cursor].value;
	}
	if ((input.pressed & pad::b) != 0) {
		return menu.cancel ? std::optional<std::uint16_t>{menuCancelled} : std::nullopt;
	}
	if ((input.pressed & pad::up) != 0) {
		menu.cursor = menu.cursor > 0 ? static_cast<std::uint8_t>(menu.cursor - 1)
				: count >= wrapsFrom ? static_cast<std::uint8_t>(count - 1) : menu.cursor;
	} else if ((input.pressed & pad::down) != 0) {
		menu.cursor = menu.cursor + 1 < count ? static_cast<std::uint8_t>(menu.cursor + 1)
				: count >= wrapsFrom ? std::uint8_t{0} : menu.cursor;
	}
	return std::nullopt;
}

// What a Leave or Page wait gives this frame, if it ends (game-scripts.md, Commands 58 and 59). A direction turns
// the player; of several, up comes first, then down, left, right.
std::optional<std::uint16_t> leftSign(ScriptState &state, Until until, const Input &input) {
	if (until == Until::Page && input.messageOut) {
		return 2;
	}
	if (until == Until::Leave && (input.pressed & (pad::a | pad::b)) != 0) {
		return 0;
	}
	constexpr std::array<std::uint16_t, 4> ways{pad::up, pad::down, pad::left, pad::right};
	for (std::uint8_t f = 0; f < ways.size(); ++f) {
		if ((input.pressed & ways[f]) != 0) {
			state.turnPlayer = f;
			return 0;
		}
	}
	if ((input.pressed & pad::x) != 0) {
		return 1;
	}
	return std::nullopt;
}

// What the YES/NO menu gives this frame, if it is answered (game-scripts.md, Command 62): A the entry under the
// cursor, B NO; up and down move the cursor, which stops at the ends.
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
	if (c.stack.size() >= callDepth) {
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
		if (!rom::fits(data, at, 2) || rom::le16(data, at) == entryEnd || at >= first || !rom::fits(data, at, 4)) {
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
	if (length.player >= soundPlayers) {
		return fail(std::format("sound player {} is past the last, {}", length.player, soundPlayers - 1));
	}
	state.playing[length.player] =
		length.updates && *length.updates < endless - soundStartUpdates ? *length.updates + soundStartUpdates : endless;
	return {};
}

Result<void> step(ScriptState &state, const Commands &commands, const Files &files, const Input &input,
				  std::size_t limit) {
	std::vector<bool> ended(state.contexts.size(), false);
	Result<void> out;
	state.soundCycles += formats::sound::frameCycles;
	const std::uint32_t updates = state.soundCycles / formats::sound::updateCycles;
	state.soundCycles %= formats::sound::updateCycles;
	for (std::uint32_t &left : state.playing) {
		if (left != endless) {
			left -= std::min(left, updates);
		}
	}
	if (state.board && state.board->request != boardRequest::none &&
		++state.board->frames >= (state.board->request == boardRequest::build ? 1 : boardFrames)) {
		state.board->request = boardRequest::none;
		state.board->frames = 0;
	}
	for (Door &d : state.doors) {
		if (d.animation != doorStill && d.elapsed < doorFrames) {
			++d.elapsed;
		}
	}
	state.soundTick = !state.soundTick;
	if (state.soundTick && state.musicVolume.left > 0) {
		--state.musicVolume.left;
	}
	if (state.fade && state.fade->elapsed < fadeFrames(*state.fade)) {
		++state.fade->elapsed;
	}
	if (state.cutIn && ++state.cutIn->elapsed == cutInCryFrame) {
		state.cries.push_back(state.cutIn->species);
	}
	if (state.cutIn && state.cutIn->elapsed >= cutInFrames) {
		state.cutIn.reset();
	}
	if (state.mount) {
		Mount &m = *state.mount;
		if (++m.elapsed == mountCutInFrame) {
			state.cutIn = CutIn{m.slot, m.species, 0};
		}
		if (m.kind == MountKind::Surf && m.elapsed == mountRideFrame) {
			state.surfAsked = true;
		}
		if (m.kind == MountKind::Climb && m.elapsed == mountRideFrame) {
			state.climbAsked = true;
		}
		if (m.kind == MountKind::Waterfall && m.elapsed == waterfallFrames) {
			state.waterfallAsked = true;
		}
		if (m.kind != MountKind::Climb && m.elapsed >= (m.kind == MountKind::Surf ? mountFrames : waterfallFrames)) {
			state.mount.reset();
		}
	}
	if (state.breakEffect && ++state.breakEffect->elapsed >= breakFrames) {
		const std::uint16_t done = state.breakEffect->variable;
		state.breakEffect.reset();
		if (auto set = setVariable(state, done, 1); !set) {
			return std::unexpected(set.error());
		}
	}
	for (std::size_t i = 0; i < state.contexts.size() && out; ++i) {
		Context &c = state.contexts[i];
		// A press on any frame ends 400's count at its next lowering.
		if (c.until == Until::Timer && (input.press || (input.pressed & pad::b) != 0)) {
			c.answer = 1;
		}
		if (c.wait > 0) {
			--c.wait;
			continue;
		}
		if (c.until == Until::MessageOut && !input.messageOut) {
			continue;
		}
		if (c.until == Until::Press && !input.press && (input.pressed & pad::b) == 0) {
			continue;
		}
		if (c.until == Until::Still && !input.still) {
			continue;
		}
		if (c.until == Until::Called && state.calling) {
			continue;
		}
		if (c.until == Until::Moved && state.moving > 0) {
			continue;
		}
		if (c.until == Until::Battle && state.battle) {
			continue;
		}
		if (c.until == Until::Board && state.board && state.board->request != boardRequest::none) {
			continue;
		}
		if (c.until == Until::Shop && state.shop) {
			continue;
		}
		if (c.until == Until::Starter && state.starterScreen) {
			continue;
		}
		if (c.until == Until::Warp && state.warpTo) {
			continue;
		}
		if (c.until == Until::Mount && state.mount) {
			continue;
		}
		if (c.until == Until::Fade && state.fade && state.fade->elapsed < fadeFrames(*state.fade)) {
			continue;
		}
		if (c.until == Until::Volume) {
			// The game goes on 2 frames after the fade's last tick.
			if (state.musicVolume.left == 0) {
				c.wait = 1;
				c.until = Until::Frames;
			}
			continue;
		}
		if (c.until == Until::Count) {
			auto left = variable(state, c.answer);
			if (!left) {
				out = std::unexpected(std::move(left.error()));
				break;
			}
			const auto lowered = static_cast<std::uint16_t>(*left - 1);
			if (auto set = setVariable(state, c.answer, lowered); !set) {
				out = std::unexpected(std::move(set.error()));
				break;
			}
			// The game lowers it on every other frame and goes on at the next of them after 0.
			c.wait = 1;
			if (lowered == 0) {
				c.until = Until::Frames;
			}
			continue;
		}
		if (c.until == Until::Timer) {
			c.wait = 1;
			if (--c.answer == 0) {
				c.until = Until::Frames;
			}
			continue;
		}
		if (c.until == Until::Door) {
			const auto door = std::ranges::find(state.doors, c.answer, &Door::tag);
			if (door == state.doors.end()) {
				out = fail(std::format("361 waits for door {}, which 362 freed", c.answer));
				break;
			}
			if (door->animation != doorStill && door->elapsed < doorFrames) {
				continue;
			}
		}
		if (c.until == Until::Gift) {
			if (state.gift) {
				continue;
			}
			if (auto set = setVariable(state, c.answer, state.giftAdded ? 1 : 0); !set) {
				out = std::unexpected(std::move(set.error()));
				break;
			}
		}
		if (c.until == Until::Save) {
			if (state.saveAsked) {
				continue;
			}
			if (auto set = setVariable(state, c.answer, state.saveWritten ? 1 : 0); !set) {
				out = std::unexpected(std::move(set.error()));
				break;
			}
		}
		if (c.until == Until::Sound || c.until == Until::Jingle) {
			const std::size_t player = c.until == Until::Sound ? c.answer : jinglePlayer;
			if (player < soundPlayers && state.playing[player] > 0) {
				continue;
			}
			const std::uint32_t countdown = c.until == Until::Jingle ? std::exchange(state.jingleWait, 0) : 0;
			c.wait = static_cast<std::uint16_t>(soundTail - 1 + 2 * countdown);
			c.until = c.until == Until::Jingle ? Until::Resume : Until::Frames;
			continue;
		}
		if (c.until == Until::Choice) {
			if (!state.choice) {
				out = fail("62 waits for a YES/NO menu that is not there");
				break;
			}
			const auto answer = chosen(state, input);
			if (!answer) {
				continue;
			}
			state.choice.reset();
			if (auto set = setVariable(state, c.answer, *answer); !set) {
				out = std::unexpected(std::move(set.error()));
				break;
			}
			// The script goes on in the next frame.
			c.until = Until::Frames;
			continue;
		}
		if (c.until == Until::Menu) {
			if (!state.menu || !state.menu->shown) {
				out = fail("67 waits for a choice menu that is not there");
				break;
			}
			const auto answer = answered(*state.menu, input);
			if (!answer) {
				continue;
			}
			state.menu.reset();
			if (auto set = setVariable(state, c.answer, *answer); !set) {
				out = std::unexpected(std::move(set.error()));
				break;
			}
			c.until = Until::Frames;
			c.wait = menuAfter - 1;
			continue;
		}
		if (c.until == Until::Leave || c.until == Until::Page) {
			const auto left = leftSign(state, c.until, input);
			if (!left) {
				continue;
			}
			if (auto set = setVariable(state, c.answer, *left); !set) {
				out = std::unexpected(std::move(set.error()));
				break;
			}
		}
		if (c.until == Until::Resume) {
			state.musicPaused = false;
		}
		c.until = Until::Frames;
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
	return out;
}

}  // namespace pt::script
