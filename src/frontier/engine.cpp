#include "frontier/engine.h"

#include <format>
#include <string>
#include <utility>

#include "frontier/arcade_board.h"
#include "frontier/commands.h"
#include "sim/options.h"
#include "rom/bytes.h"

namespace pt::frontier {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

constexpr std::size_t kCommandBytes = 2;

}  // namespace

std::uint16_t *variableAt(State &state, Context &c, std::uint16_t id) {
	if (id >= kFirstLocal && id < kFirstShared) {
		return &c.locals[id - kFirstLocal];
	}
	if (id >= kFirstShared && id < kFirstExtra) {
		return &state.shared[id - kFirstShared];
	}
	if (id >= kFirstExtra && id <= kLastVariable) {
		return &c.extras[id - kFirstExtra];
	}
	return nullptr;
}

Result<std::uint8_t> Machine::u8() {
	Context &c = context();
	if (!rom::fits(file_, c.pc, 1)) {
		return fail("operand past the end of the file");
	}
	return file_[c.pc++];
}

Result<std::uint16_t> Machine::u16() {
	Context &c = context();
	if (!rom::fits(file_, c.pc, 2)) {
		return fail("operand past the end of the file");
	}
	const std::uint16_t v = rom::le16(file_, c.pc);
	c.pc += 2;
	return v;
}

Result<std::int32_t> Machine::s32() {
	Context &c = context();
	if (!rom::fits(file_, c.pc, 4)) {
		return fail("operand past the end of the file");
	}
	const auto v = static_cast<std::int32_t>(rom::le32(file_, c.pc));
	c.pc += 4;
	return v;
}

Result<std::uint16_t> Machine::value() {
	auto id = u16();
	if (!id) {
		return id;
	}
	if (*id < kFirstLocal || *id == kListEnd || *id == kPlayerMark || *id == kPartnerMark) {
		return *id;
	}
	const std::uint16_t *v = variableAt(state_, context(), *id);
	if (v == nullptr) {
		return fail(std::format("value {:#x} names no variable", *id));
	}
	return *v;
}

Result<std::uint16_t *> Machine::variable() {
	auto id = u16();
	if (!id) {
		return std::unexpected(id.error());
	}
	std::uint16_t *v = variableAt(state_, context(), *id);
	if (v == nullptr) {
		return fail(std::format("{:#x} names no variable", *id));
	}
	return v;
}

Result<void> Machine::jump(std::int32_t relative) {
	Context &c = context();
	const std::int64_t target = std::int64_t{c.pc} + relative;
	if (target < 0 || target + static_cast<std::int64_t>(kCommandBytes) > static_cast<std::int64_t>(file_.size())) {
		return fail(std::format("jump to {} outside the file", target));
	}
	c.pc = static_cast<std::uint32_t>(target);
	return {};
}

Result<void> Machine::call(std::int32_t relative) {
	Context &c = context();
	if (c.calls.size() >= kCallDepth) {
		return fail("call stack full");
	}
	const std::uint32_t from = c.pc;
	if (auto j = jump(relative); !j) {
		return j;
	}
	c.calls.push_back(from);
	return {};
}

Result<void> Machine::back() {
	Context &c = context();
	if (c.calls.empty()) {
		return fail("return with no call to return to");
	}
	c.pc = c.calls.back();
	c.calls.pop_back();
	return {};
}

Commands Commands::engine() {
	Commands c;
	addFlow(c);
	addScene(c);
	addTower(c);
	addFactory(c);
	addCastle(c);
	addArcade(c);
	addText(c);
	addEffects(c);
	addSaves(c);
	return c;
}

void Commands::set(std::uint16_t id, Meaning meaning) {
	if (id < table_.size()) {
		table_[id] = std::move(meaning);
	}
}

const Commands::Meaning *Commands::find(std::uint16_t id) const {
	return id < table_.size() && table_[id] ? &table_[id] : nullptr;
}

Result<void> start(State &state, rom::Bytes file, std::size_t entry) {
	if (state.contexts.size() >= kContextCount) {
		return fail(std::format("frontier: more than {} scripts at once", kContextCount));
	}
	auto read = formats::frontier::readScriptFile(file);
	if (!read) {
		return fail(read.error().message);
	}
	if (entry >= read->entries.size()) {
		return fail(std::format("frontier script file {} has no entry {}", state.file, entry));
	}
	Context c;
	c.pc = static_cast<std::uint32_t>(read->entries[entry]);
	state.contexts.push_back(std::move(c));
	return {};
}

Result<State> begin(std::uint8_t scene, const formats::frontier::Scene &row, rom::Bytes file) {
	State state;
	state.scene = scene;
	state.file = row.file;
	state.messages = row.messages;
	if (auto started = start(state, file, 0); !started) {
		return std::unexpected(started.error());
	}
	return state;
}

namespace {

// Runs script `index` until it yields, ends or fails.
Result<Flow> run(State &state, script::ScriptState &field, const Commands &commands, rom::Bytes file,
				 std::size_t index, std::size_t limit, const script::Input *input) {
	for (std::size_t n = 0; n < limit; ++n) {
		const std::uint32_t at = state.contexts[index].pc;
		const auto where = [&] { return std::format("frontier script file {} at {:#x}", state.file, at); };
		if (!rom::fits(file, at, kCommandBytes)) {
			return fail(std::format("{}: past the end of the file", where()));
		}
		const std::uint16_t id = rom::le16(file, at);
		const Commands::Meaning *meaning = commands.find(id);
		if (meaning == nullptr) {
			return std::unexpected(
				Error{std::format("{}: frontier command {} has no known meaning", where(), id), id, true});
		}
		state.contexts[index].pc = at + kCommandBytes;
		Machine m(state, field, file, index, id, input);
		auto flow = (*meaning)(m);
		if (!flow) {
			state.contexts[index].pc = at;
			Error e = std::move(flow.error());
			e.message = std::format("{}: frontier command {}: {}", where(), id, e.message);
			e.command = id;
			return std::unexpected(std::move(e));
		}
		if (*flow != Flow::Continue) {
			return *flow;
		}
	}
	return fail(std::format("frontier script file {}: more than {} commands without yielding", state.file, limit));
}

// 16 and 17 (frontier-scripts.md, Text): the field's box has its letter's wait before the first letter too, so the
// message is all out a letter's wait and 2 frames later than the field's printer says; the script then runs on in a
// pass, an odd number of frames after 16 ran (tools/harness/frontier_text_pace.py).
bool printedOver(const State &state, Context &c, const script::ScriptState &field, const script::Input *input) {
	if (input == nullptr || !input->messageOut) {
		return false;
	}
	constexpr std::uint8_t kBoxFrames = 2;
	const std::uint8_t speed = sim::options::fromWord(field.options).at(sim::options::Row::TextSpeed);
	const auto after = static_cast<std::uint16_t>(static_cast<std::uint16_t>(state.frame) - c.waitOn);
	std::uint8_t more = static_cast<std::uint8_t>(sim::options::letterFrames(speed) + kBoxFrames);
	more = static_cast<std::uint8_t>(more + ((after + more) % 2 == 0 ? 1 : 0));
	c.until = Until::Frames;
	c.frames = more;
	return false;
}

// Whether context `c`'s wait is over (frontier-scripts.md, The engine): checked each frame before it runs; once
// over, the script runs in that frame (a `guess`).
Result<bool> waitOver(State &state, Context &c, script::ScriptState &field, const script::Input *input) {
	switch (c.until) {
	case Until::Count:
	case Until::Key:
	case Until::Effect:
	case Until::Particles:
	case Until::Sound:
	case Until::Music:
		return effectsWaitOver(state, c, field, input);
	case Until::Never:
		return false;
	case Until::Save:
		return !field.saveAsked;
	case Until::Frames:
		return c.frames == 0 || --c.frames == 0;
	case Until::Battle:
		return !state.battle;
	case Until::Board: {
		if (!state.arcadeBoard) {
			return true;
		}
		if (!state.arcade || !field.fieldSeed) {
			return fail("the Arcade's board is open without its work block or the field generator");
		}
		const bool stop = input != nullptr && (input->pressed & script::pad::a) != 0;
		if (!stepBoard(*state.arcadeBoard, *state.arcade, stop, *field.fieldSeed)) {
			return false;
		}
		state.arcadeBoard.reset();
		return true;
	}
	case Until::Screen:
		return stepFactoryScreen(state, input != nullptr ? input->pressed : 0);
	case Until::Printed:
		return printedOver(state, c, field, input);
	case Until::Menu:
	case Until::YesNo:
		return answered(state, c, input);
	case Until::Nothing:
		return true;
	case Until::Fade:
		return !state.fade || state.fade->elapsed >= fadeFrames(*state.fade);
	case Until::Frame:
		return false;
	case Until::Moved:
		return state.moves.empty();
	case Until::Animated:
		return (state.animating & (1u << c.slot)) == 0;
	}
	return fail(std::format("frontier script file {}: a wait of kind {} is not played", state.file,
							static_cast<int>(c.until)));
}

}  // namespace

Result<void> step(State &state, script::ScriptState &field, const Commands &commands, rom::Bytes file,
				  std::size_t limit, const script::Input *input) {
	if (state.fade && state.fade->elapsed < fadeFrames(*state.fade)) {
		++state.fade->elapsed;
	}
	++state.frame;
	stepShake(state);
	if (const std::optional<Person> &player = state.people[kPlayerSlot]) {
		state.cameraX = static_cast<std::int16_t>(player->x - kCameraLeft);
		state.cameraY = static_cast<std::int16_t>(player->y - kCameraUp);
	}
	if (state.lights) {
		// 103 31's task: the back layer one pixel down a pass (frontier-factory.md, 103's cases).
		state.backY = static_cast<std::uint8_t>(state.backY + (state.backTicks ? 1 : 0));
		state.backTicks = !state.backTicks;
	}
	for (Move &move : state.moves) {
		--move.left;
	}
	std::erase_if(state.moves, [](const Move &move) { return move.left == 0; });
	for (std::size_t slot = 0; slot < kObjectSlots; ++slot) {
		const auto bit = static_cast<std::uint8_t>(1u << slot);
		std::optional<SceneObject> &o = state.objects[slot];
		if ((state.animating & bit) != 0 && o && !o->loops && o->left > 0 && --o->left == 0) {
			state.animating = static_cast<std::uint8_t>(state.animating & ~bit);
		}
	}
	for (std::size_t i = 0; i < state.contexts.size() && !state.closed && !state.request; ++i) {
		Context &c = state.contexts[i];
		if (c.ended) {
			continue;
		}
		const Until before = c.until;
		if (auto waited = waitOver(state, c, field, input); !waited) {
			return std::unexpected(waited.error());
		} else if (!*waited) {
			c.until = before == Until::Frame ? Until::Nothing : c.until;
			continue;
		}
		c.until = Until::Nothing;
		auto flow = run(state, field, commands, file, i, limit, input);
		if (!flow) {
			return std::unexpected(flow.error());
		}
		state.contexts[i].ended = *flow == Flow::End;
	}
	std::erase_if(state.contexts, [](const Context &c) { return c.ended; });
	return {};
}

bool over(const State &state) {
	return state.closed || (state.contexts.empty() && !state.request);
}

Result<void> stepScene(script::ScriptState &field, const Commands &commands, rom::Bytes file, std::size_t limit,
					   const script::Input *input) {
	if (!field.frontier) {
		return {};
	}
	State &scene = *field.frontier;
	if (!scene.started) {
		if (auto started = start(scene, file, 0); !started) {
			return started;
		}
		scene.started = true;
	}
	if (auto stepped = step(scene, field, commands, file, limit, input); !stepped) {
		return stepped;
	}
	if (over(scene)) {
		field.frontier.reset();
	}
	return {};
}

}  // namespace pt::frontier
