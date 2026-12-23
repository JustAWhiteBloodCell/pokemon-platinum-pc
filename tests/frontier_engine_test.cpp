// The Frontier script engine on synthetic files built here: flow, variables, comparisons and the field's event
// variables (docs/re/frontier-scripts.md).

#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "frontier/animations.h"
#include "frontier/commands.h"
#include "script/runner.h"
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

constexpr std::uint16_t kUnplayed = 90;  // a command (h) the engine does not play yet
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
	unknown.op(command::kSet).h(kLocal0).h(1).op(171).op(command::kEnd);
	const Blob u = unknown.done();
	auto state = begin(0, {}, u);
	PT_CHECK(state.has_value());
	auto ran = step(*state, field, commands, u);
	PT_CHECK(!ran && ran.error().unknown && ran.error().command == 171 && state->contexts[0].locals[0] == 1);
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

// 708 from a field script (script-commands/700-799.md, Command 708): it asks for the scene and waits; the engine
// starts the scene's entry 0 on its first frame, plays it, and clears the scene when it is over, and the field script
// goes on. The script state saves and loads the scene mid-way.
void fromTheField() {
	Asm scene;  // a variable set, then a command the engine does not play yet (90), for the second part below
	scene.op(command::kSet).h(kLocal0).h(1).op(kUnplayed).h(0).op(command::kEnd);
	const Blob unplayed = scene.done();
	Asm closes;  // the field's variable 0x4060 := 1, and the screen closes
	closes.op(command::kSetEventVariable).h(0x4060).h(1).op(command::kClose);
	const Blob sceneFile = closes.done();
	// The field script: 708 5, then 0x4061 := 2 and the end.
	Blob field;
	test::append32(field, 2);
	test::append16(field, 0xFD13);
	test::append16(field, 708);
	field.push_back(5);
	test::append16(field, static_cast<std::uint16_t>(script::Command::SetNumber));
	test::append16(field, 0x4061);
	test::append16(field, 2);
	test::append16(field, 2);  // end
	const script::Files files = [&field](std::uint16_t) -> rom::Result<rom::Bytes> { return rom::Bytes(field); };
	const script::Commands fieldCommands = script::Commands::engine();
	const Commands commands = Commands::engine();
	script::Input input;
	input.frontierScene = [](std::uint8_t k) -> std::optional<formats::frontier::Scene> {
		return k == 5 ? std::optional<formats::frontier::Scene>{formats::frontier::Scene{6, 304}} : std::nullopt;
	};
	script::ScriptState s;
	PT_CHECK(script::start(s, files, {0, 0, 0}).has_value());
	PT_CHECK(script::step(s, fieldCommands, files, input).has_value());
	PT_CHECK(s.frontier && s.frontier->scene == 5 && s.frontier->file == 6 && s.frontier->messages == 304 &&
	         !s.frontier->started && s.contexts.size() == 1);
	auto reloaded = script::load(script::save(s));
	PT_CHECK(reloaded && *reloaded == s);
	PT_CHECK(stepScene(s, commands, sceneFile).has_value() && !s.frontier);
	PT_CHECK(script::variable(s, 0x4060).value_or(0) == 1 && script::variable(s, 0x4061).value_or(0) == 0);
	for (int frame = 0; frame < 4 && !s.contexts.empty(); ++frame) {
		PT_CHECK(script::step(s, fieldCommands, files, input).has_value());
	}
	PT_CHECK(s.contexts.empty() && script::variable(s, 0x4061).value_or(0) == 2);
	// A scene mid-way, its script at a command not played: saved and loaded whole; the error names the command.
	script::ScriptState t;
	t.frontier = State{};
	t.frontier->file = 6;
	auto stopped = stepScene(t, commands, unplayed);
	PT_CHECK(!stopped && stopped.error().command == kUnplayed && t.frontier && t.frontier->started &&
	         t.frontier->contexts.size() == 1 && t.frontier->contexts[0].locals[0] == 1);
	auto again = script::load(script::save(t));
	PT_CHECK(again && *again == t);
	// 708 without the scene table, or past it, fails.
	script::ScriptState u;
	PT_CHECK(script::start(u, files, {0, 0, 0}).has_value());
	PT_CHECK(!script::step(u, fieldCommands, files, {}));
	script::ScriptState v;
	field[8] = 17;
	PT_CHECK(script::start(v, files, {0, 0, 0}).has_value());
	PT_CHECK(!script::step(v, fieldCommands, files, input));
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
			// The harness's runs stop at 34, or at 74 in modes 2 and 3, so the test stops there too.
			constexpr std::uint16_t kScore = 74;
			const Commands::Meaning *meaning = id == command::kLoadLooks || id == kScore ? nullptr : commands.find(id);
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

// 132's cases on the field's work block (tools/harness/frontier_tower_cases.py): the battle, a won battle stepping the
// Tower generator, the streak, the mode, the print bits, the looks, the set over at battle 8; without a block 0x64
// gives 1 and another case fails.
void towerCases() {
	constexpr std::uint16_t kCase = 132;
	Asm a;
	for (const auto [s, v, r] : std::initializer_list<std::array<std::uint16_t, 3>>{
			 {0x21, 0, 0x8000}, {0x22, 0, 0x8001}, {0x24, 0, 0x8002}, {0x2B, 0, 0x8003}, {0x2C, 2, 0x8003},
			 {0x37, 0, 0x8004}, {0x37, 1, 0x8005}, {0x37, 2, 0x8006}, {0x23, 0, 0x8007}}) {
		a.op(kCase).h(s).h(v).h(r);
	}
	a.op(command::kEnd);
	const Blob file = a.done();
	const Commands commands = Commands::engine();
	script::ScriptState field;
	script::TowerWork w;
	w.mode = 2;
	w.gender = 1;
	w.streak = 10;
	w.flags = 2 << 5;
	field.tower = w;
	script::Input input;
	input.towerPartnerLooks = std::array<std::uint16_t, 8>{141, 145, 142, 143, 144, 0, 256, 1026};
	auto state = begin(5, {6, 304}, file);
	PT_CHECK(state && step(*state, field, commands, file, kCommandsPerFrame, &input));
	if (!state) {
		return;
	}
	PT_CHECK(state->contexts.empty());
	PT_CHECK(field.tower->battle == 2 && field.tower->won == 1 && field.tower->random == 1);
	PT_CHECK(field.tower->flags == (2 << 5 | 2 << 1));
	Asm b;
	b.op(kCase).h(0x21).h(0).h(0x8008).op(kCase).h(0x22).h(0).h(0x8009).op(kCase).h(0x24).h(0).h(0x800A);
	b.op(kCase).h(0x37).h(0).h(0x800B).op(kCase).h(0x37).h(1).h(0x800C).op(kCase).h(0x37).h(2).h(0x800D);
	b.op(kCase).h(0x23).h(0).h(0x800E).op(kCase).h(0x2B).h(0).h(0x800F).op(command::kEnd);
	const Blob shared = b.done();
	field.tower = w;
	field.tower->battle = 7;
	auto t = begin(5, {6, 304}, shared);
	PT_CHECK(t && step(*t, field, commands, shared, kCommandsPerFrame, &input));
	if (t) {
		PT_CHECK((t->shared == std::array<std::uint16_t, 8>{7, 8, 11, 0x61, 142, 2, 1, 2}));
	}
	field.tower.reset();
	Asm c;
	c.op(kCase).h(0x64).h(0).h(0x8008).op(kCase).h(0x21).h(0).h(0x8009).op(command::kEnd);
	const Blob bare = c.done();
	auto u = begin(5, {6, 304}, bare);
	PT_CHECK(u && !step(*u, field, commands, bare, kCommandsPerFrame, &input) && u->shared[0] == 1);
}

// 51 holds the script until the object's sequence is over: a tick of 2 frames for each unit of its length and one
// more (the explainer's reading; the Tower's first scene in towerWalks checks it against the harness). A looping
// sequence holds it until 50, and with no animations given 44 fails.
void animationWait() {
	constexpr std::uint16_t kSet = 1, kTicks = 20, kLooping = 1;
	Asm a;
	a.op(command::kLoadSets).to("sets").op(command::kAddObjects).to("objects").op(command::kWaitAnimation).h(0);
	a.op(command::kAnimate).h(0).h(kLooping).op(command::kWaitAnimation).h(0).op(command::kEnd);
	a.at("sets").h(kSet).h(kListEnd);
	a.at("objects").h(kSet).h(0).h(0).h(0).u8(1).u8(0).h(kListEnd);
	const Blob file = a.done();
	const Commands commands = Commands::engine();
	script::Input input;
	input.sceneAnimation = [](std::uint16_t set, std::uint16_t sequence) -> std::optional<script::SceneAnimation> {
		if (set != kSet || sequence > kLooping) {
			return std::nullopt;
		}
		return script::SceneAnimation{kTicks, sequence == kLooping};
	};
	auto state = begin(5, {6, 304}, file);
	script::ScriptState field;
	PT_CHECK(state && step(*state, field, commands, file, kCommandsPerFrame, &input));
	if (!state) {
		return;
	}
	int frames = 0;
	while (state->contexts[0].until == Until::Animated && frames < 100) {
		PT_CHECK(step(*state, field, commands, file, kCommandsPerFrame, &input).has_value());
		++frames;
		if (state->objects[0]->sequence == kLooping) {
			break;
		}
	}
	PT_CHECK(frames == 2 * (kTicks + 1));
	for (int i = 0; i < 100; ++i) {
		PT_CHECK(step(*state, field, commands, file, kCommandsPerFrame, &input).has_value());
	}
	PT_CHECK(!state->contexts.empty() && state->contexts[0].until == Until::Animated);
	state->animating = 0;  // as 50 does
	PT_CHECK(step(*state, field, commands, file, kCommandsPerFrame, &input) && state->contexts.empty());
	auto bare = begin(5, {6, 304}, file);
	PT_CHECK(bare && !step(*bare, field, commands, file));
}

// The scene commands (frontier-scripts.md, Scene commands): looks, people and objects from lists, 34 going on in the
// next frame; 20 holds the script 2 × 6 × 1 + 3 frames after 19 6 1 1 0; 56 draws from the field generator and goes
// on two frames later (tools/harness/frontier_tower_scene.py); 4 asks for scene 7 and the scene is not over.
void scene() {
	constexpr std::uint16_t kLook = 5, kSet = 7, kSound = 0x608, kShared0 = 0x8008;
	Asm a;
	a.op(command::kLoadLooks).to("looks").op(command::kAddPeople).to("people").op(command::kLoadSets).to("sets");
	a.op(command::kAddObjects).to("objects").op(command::kShowObject).h(2).op(command::kAnimate).h(2).h(4);
	a.op(command::kStopWaiting).h(2).op(command::kFade).h(6).h(1).h(1).h(0).op(command::kWaitFade);
	a.op(command::kSound).h(kSound).op(command::kRandom).h(kShared0).h(4);
	a.op(command::kRemovePerson).h(2).op(command::kDropLook).h(kLook).op(command::kRemoveObject).h(2);
	a.op(command::kDropSet).h(kSet).op(command::kChangeScene).h(7).h(0);
	a.at("looks").h(kPlayerMark).u8(0).h(kLook).u8(1).h(kLook).u8(1).h(kPartnerMark).u8(0).h(kListEnd).u8(0).u8(0);
	a.at("people").h(1).h(kPlayerMark).u8(0).h(24).h(40).u8(1).u8(0);
	a.h(2).h(kLook).u8(3).h(56).h(40).u8(2).u8(0).h(kListEnd).u8(0);
	a.at("sets").h(kSet).h(kListEnd);
	a.at("objects").h(kSet).h(10).h(20).h(3).u8(1).u8(2).h(kListEnd);
	const Blob file = a.done();
	const Commands commands = Commands::engine();
	auto state = begin(5, {6, 304}, file);
	script::ScriptState field;
	script::Input input;
	input.fieldSeed = 1;
	input.sceneAnimation = [](std::uint16_t set, std::uint16_t sequence) {
		return set == kSet ? std::optional(script::SceneAnimation{sequence * 5u, false}) : std::nullopt;
	};
	PT_CHECK(state && step(*state, field, commands, file, kCommandsPerFrame, &input));
	if (!state) {
		return;
	}
	PT_CHECK(state->looks.size() == 2 && !state->people[0]);  // 34 yields
	PT_CHECK(step(*state, field, commands, file, kCommandsPerFrame, &input).has_value());
	PT_CHECK((state->looks == std::vector<Look>{{kPlayerMark, 0}, {kLook, 1}}));
	PT_CHECK(state->people[kPlayerSlot] && state->people[kPlayerSlot]->id == 1 && state->people[0]);
	PT_CHECK((state->people[0] == Person{2, kLook, 3, 56, 40, 2, 0}));
	PT_CHECK((state->objects[2] == SceneObject{kSet, 10, 20, 4, true, 2 * (20 + 1), false}) && state->animating == 0);
	PT_CHECK(state->fade && state->fade->in && !state->fade->white && state->contexts[0].until == Until::Fade);
	script::ScriptState saved;
	saved.frontier = *state;
	saved.frontier->started = true;
	PT_CHECK(script::load(script::save(saved)) == saved);
	int frames = 0;
	while (state->sounds.empty() && frames < 40 && step(*state, field, commands, file, kCommandsPerFrame, &input)) {
		++frames;
	}
	PT_CHECK(frames == 15 && state->sounds == std::vector<std::uint16_t>{kSound});
	const std::uint32_t drawn = 1u * 0x41C64E6Du + 0x6073u;
	PT_CHECK(field.fieldSeed == drawn && state->shared[0] == (drawn >> 16) % 4);
	PT_CHECK(step(*state, field, commands, file, kCommandsPerFrame, &input) && state->people[0]);
	PT_CHECK(step(*state, field, commands, file, kCommandsPerFrame, &input).has_value());  // 56: two frames
	PT_CHECK(state->request == (SceneRequest{7, 0}) && !over(*state) && state->contexts.empty());
	PT_CHECK(!state->people[0] && state->people[kPlayerSlot] && !state->objects[2] && state->objectSets.empty());
	auto unloaded = begin(5, {6, 304}, file);
	script::ScriptState bare;
	bool refused = false;
	for (int f = 0; unloaded && f < 20 && !refused; ++f) {
		refused = !step(*unloaded, bare, commands, file);  // 56 needs the field generator
	}
	PT_CHECK(refused);
}

// The Battle Tower's first scene (708 5, file 6) with the field's 0x40DC at 1, run in the engine: its first walk,
// its second, and the pair that follows (the explainer's movement ticks) let the script go on in the frames
// tools/harness/frontier_tower_scene.py logs, counted from the scene's first frame. 132 is not played yet and gives 0;
// 51 waits on the ROM's animation (42 frames, as the harness saw).
void towerWalks() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		return;
	}
	auto image = rom::Image::load(path);
	if (!image) {
		return;
	}
	fs::Tree tree(*image);
	auto table = rom::codeAt(*image, kScenes, formats::frontier::kSceneCount * formats::frontier::kSceneStride);
	auto row = table ? formats::frontier::sceneAt(*table, 5) : std::unexpected(table.error());
	auto file = row ? tree.member("frontier/script/fr_script.narc", row->file) : std::unexpected(row.error());
	PT_CHECK(file.has_value());
	if (!file) {
		return;
	}
	constexpr std::uint16_t kTowerOperation = 132;
	auto animations = readSceneAnimations(*image, tree);
	PT_CHECK(animations.has_value());
	if (!animations) {
		return;
	}
	std::vector<std::pair<int, std::uint16_t>> ran;
	int frame = 0;
	Commands commands = Commands::engine();
	for (std::uint16_t id = 0; id < formats::frontier::kCommandCount; ++id) {
		const Commands::Meaning *meaning = commands.find(id);
		Commands::Meaning logged = [&, id, played = meaning ? *meaning : Commands::Meaning{}](Machine &m) {
			ran.emplace_back(frame, id);
			if (id == kTowerOperation) {
				auto skip = m.u16().and_then([&](std::uint16_t) { return m.value(); });
				auto out = skip ? m.variable() : std::unexpected(skip.error());
				return out ? (**out = 0, Result<Flow>(Flow::Continue)) : Result<Flow>(std::unexpected(out.error()));
			}
			return played ? played(m) : Result<Flow>{std::unexpected(Error{"no meaning", id, true})};
		};
		commands.set(id, logged);
	}
	script::ScriptState field;
	PT_CHECK(script::setVariable(field, 0x40DC, 1).has_value());
	script::Input input;
	input.fieldSeed = 0;
	input.sceneAnimation = [&](std::uint16_t set, std::uint16_t sequence) { return animations->of(set, sequence); };
	auto state = begin(5, *row, *file);
	for (; state && frame < 300; ++frame) {
		if (!step(*state, field, commands, *file, kCommandsPerFrame, &input)) {
			break;
		}
		// The camera's point stands where the game's does before the first walk (frontier_scene_rooms.py, scene 5).
		constexpr int kPlaced = 40;
		if (frame == kPlaced) {
			PT_CHECK(state->cameraX == -64 && state->cameraY == -80);
		}
	}
	// The frame of the first command run after each 41, and of the first 40.
	std::vector<int> after41;
	for (std::size_t i = 1; i < ran.size(); ++i) {
		if (ran[i - 1].second == command::kWaitMoves) {
			after41.push_back(ran[i].first);
		}
	}
	const auto first40 = std::ranges::find(ran, command::kMove, &std::pair<int, std::uint16_t>::second);
	PT_CHECK(first40 != ran.end() && first40->first == 58);
	PT_CHECK(after41.size() >= 3 && after41[0] == 116 && after41[1] == 154 && after41[2] == 276);
	if (after41.size() >= 3) {
		std::printf("frontier_engine_test: the Tower's walks end at %d, %d, %d (harness 116, 154, 276)\n", after41[0],
					after41[1], after41[2]);
	}
}

}  // namespace

int main() {
	towerWalks();
	towerCases();
	animationWait();
	scene();
	flow();
	refusals();
	variables();
	factoryOpening();
	fromTheField();
	return test::finish("frontier_engine_test");
}
