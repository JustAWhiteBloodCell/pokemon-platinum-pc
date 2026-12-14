// The Frontier script engine on synthetic files built here: flow, variables, comparisons and the field's event
// variables (docs/re/frontier-scripts.md).

#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "frontier/commands.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using namespace pt::frontier;
using test::Blob;

namespace {

// A tiny assembler: commands with their operands, and W offsets to labels resolved at the end.
struct Asm {
	Blob b;
	std::map<std::string, std::size_t> labels;
	std::multimap<std::string, std::size_t> fixups;  // where a W to the label is written
	Asm() {
		test::append32(b, 4);  // entry 0 at 8
		test::append16(b, 0xFD13);
		test::append16(b, 0);
	}
	Asm &op(std::uint16_t id) {
		test::append16(b, id);
		return *this;
	}
	Asm &h(std::uint16_t v) {
		test::append16(b, v);
		return *this;
	}
	Asm &u8(std::uint8_t v) {
		b.push_back(v);
		return *this;
	}
	Asm &to(const std::string &label) {
		fixups.emplace(label, b.size());
		test::append32(b, 0);
		return *this;
	}
	Asm &at(const std::string &label) {
		labels[label] = b.size();
		return *this;
	}
	Blob done() {
		for (const auto &[label, where] : fixups) {
			test::put32(b, where, static_cast<std::uint32_t>(static_cast<std::int64_t>(labels.at(label)) -
			                                                  static_cast<std::int64_t>(where + 4)));
		}
		return b;
	}
};

constexpr std::uint16_t kLocal0 = 0x8000, kShared1 = 0x8009, kExtra0 = 0x8010, kEventVariable = 0x4050;

Blob flowFile() {
	Asm a;
	a.op(command::kSet).h(kLocal0).h(5);
	a.op(command::kAdd).h(kLocal0).h(3);
	a.op(command::kCompare).h(kLocal0).h(8);
	a.op(command::kJumpIf).u8(1).to("equal");
	a.op(command::kSet).h(kShared1).h(99);  // skipped
	a.at("equal").op(command::kCall).to("sub");
	a.op(command::kSetEventVariable).h(kEventVariable).h(kLocal0);
	a.op(command::kGetEventVariable).h(kEventVariable).h(kShared1);
	a.op(command::kCompareValues).h(kShared1).h(kLocal0);
	a.op(command::kCallIf).u8(5).to("sub");  // not equal: no call
	a.op(command::kCopy).h(kExtra0).h(kShared1);
	a.op(command::kClose);
	a.at("sub").op(command::kSubtract).h(kLocal0).h(1);
	a.op(command::kBack);
	return a.done();
}

void flow() {
	const Blob file = flowFile();
	const Commands commands = Commands::engine();
	auto state = begin(3, {1, 365}, file);
	PT_CHECK(state.has_value());
	if (!state) {
		return;
	}
	script::ScriptState field;
	auto ran = step(*state, field, commands, file);
	PT_CHECK(ran.has_value());
	if (!ran) {
		std::fprintf(stderr, "%s\n", ran.error().message.c_str());
		return;
	}
	PT_CHECK(state->closed && over(*state) && state->contexts.empty());
	PT_CHECK(state->shared[1] == 7 && script::variable(field, kEventVariable).value_or(0) == 7);
	PT_CHECK(state->scene == 3 && state->file == 1 && state->messages == 365);
}

void refusals() {
	const Commands commands = Commands::engine();
	script::ScriptState field;
	// A command with no meaning yet stops the frame there, naming it.
	Asm unknown;
	unknown.op(command::kSet).h(kLocal0).h(1).op(57).op(command::kEnd);
	const Blob u = unknown.done();
	auto state = begin(0, {}, u);
	PT_CHECK(state.has_value());
	auto ran = step(*state, field, commands, u);
	PT_CHECK(!ran && ran.error().unknown && ran.error().command == 57 && state->contexts[0].locals[0] == 1);
	// A v operand that names no variable, a condition past the table, a return with no call.
	for (const Blob &bad : {Asm{}.op(command::kSet).h(0x4000).h(1).op(command::kEnd).done(),
	                        Asm{}.op(command::kJumpIf).u8(6).to("x").at("x").op(command::kEnd).done(),
	                        Asm{}.op(command::kBack).done()}) {
		auto s = begin(0, {}, bad);
		PT_CHECK(s.has_value() && !step(*s, field, commands, bad));
	}
	// A script that never yields is an error, not a hang.
	Asm loop;
	loop.at("top").op(command::kJump).to("top");
	const Blob l = loop.done();
	auto looping = begin(0, {}, l);
	PT_CHECK(looping.has_value() && !step(*looping, field, commands, l, 64));
	// The end ends the script; the scene is then over without being closed.
	Asm ends;
	ends.op(command::kEnd);
	const Blob e = ends.done();
	auto ending = begin(0, {}, e);
	PT_CHECK(ending && step(*ending, field, commands, e) && over(*ending) && !ending->closed);
	// More than eight scripts at once are refused.
	auto many = begin(0, {}, e);
	for (std::size_t i = 1; many && i < kContextCount; ++i) {
		PT_CHECK(start(*many, e, 0).has_value());
	}
	PT_CHECK(many && !start(*many, e, 0) && !start(*many, e, 1));
}

void variables() {
	State s;
	s.contexts.resize(2);
	PT_CHECK(variableAt(s, s.contexts[0], 0x8007) == &s.contexts[0].locals[7]);
	PT_CHECK(variableAt(s, s.contexts[1], 0x8008) == variableAt(s, s.contexts[0], 0x8008));
	PT_CHECK(variableAt(s, s.contexts[1], 0x8013) == &s.contexts[1].extras[3]);
	PT_CHECK(variableAt(s, s.contexts[0], 0x8014) == nullptr && variableAt(s, s.contexts[0], 0x7FFF) == nullptr);
}

// The scene table: overlay 104 at 0x116B4 (frontier-scripts.md, Scenes).
constexpr rom::CodeTable kScenes{104, 0x116B4};

// File 1 (the Battle Factory's scene 3) from entry 0, with the field variables tools/harness/frontier_flow.py set:
// the commands run, up to the first with no meaning yet, are those the game ran there.
void factoryOpening() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("frontier_engine_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	fs::Tree tree(*image);
	auto table = rom::codeAt(*image, kScenes, formats::frontier::kSceneCount * formats::frontier::kSceneStride);
	auto row = table ? formats::frontier::sceneAt(*table, 3) : std::unexpected(table.error());
	auto file = row ? tree.member("frontier/script/fr_script.narc", row->file) : std::unexpected(row.error());
	PT_CHECK(file.has_value());
	if (!file) {
		return;
	}
	struct Case {
		std::uint16_t level;
		std::uint8_t gender;
		std::vector<std::uint16_t> commands;
		std::uint16_t object;
	};
	const std::vector<Case> cases{
		{2, 0, {62, 62, 62, 64, 32, 11, 74}, 0},
		{3, 0, {62, 62, 62, 64, 32, 11, 32, 11, 74}, 0},
		{0, 0, {62, 62, 62, 64, 32, 11, 32, 11, 6, 34}, 0},
		{5, 1, {62, 62, 62, 64, 32, 11, 32, 11, 6, 34}, 0x61},
	};
	for (const Case &k : cases) {
		std::vector<std::uint16_t> ran;
		Commands commands = Commands::engine();
		for (std::uint16_t id = 0; id < formats::frontier::kCommandCount; ++id) {
			const Commands::Meaning *meaning = commands.find(id);
			Commands::Meaning logged = [&ran, id, played = meaning ? *meaning : Commands::Meaning{}](Machine &m) {
				ran.push_back(id);
				return played ? played(m) : Result<Flow>{std::unexpected(Error{"no meaning", id, true})};
			};
			commands.set(id, logged);
		}
		script::ScriptState field;
		field.gender = k.gender;
		PT_CHECK(script::setVariable(field, 0x40B8, k.level).has_value());
		auto state = begin(3, *row, *file);
		PT_CHECK(state.has_value());
		if (!state) {
			continue;
		}
		auto stepped = step(*state, field, commands, *file);
		PT_CHECK(!stepped && stepped.error().unknown && ran == k.commands && state->contexts[0].locals[7] == k.object);
	}
}

}  // namespace

int main() {
	flow();
	refusals();
	variables();
	factoryOpening();
	return test::finish("frontier_engine_test");
}
