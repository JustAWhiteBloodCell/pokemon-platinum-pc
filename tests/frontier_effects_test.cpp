// The Frontier's waits, effects, records and sounds (frontier-scripts.md, Effects) on a synthetic script built here:
// each wait holds the script until what it waits for is over, and the state saves and loads mid-way.

#include <cstdio>
#include <vector>

#include "frontier/commands.h"
#include "rom_fixture.h"

using namespace pt;
using namespace pt::frontier;

namespace {

constexpr std::uint16_t kCounter = 0x8000, kSoundPlayer = 1, kSound = 0x600, kRecord = 5, kScoreEvent = 2;

test::Blob file(std::initializer_list<std::uint16_t> words) {
	test::Blob b;
	test::append32(b, 4);
	test::append16(b, kListEnd);
	test::append16(b, 0);
	for (const std::uint16_t v : words) {
		test::append16(b, v);
	}
	test::append16(b, command::kEnd);
	return b;
}

struct Run {
	State state;
	script::ScriptState field;
	script::Input input;
	test::Blob code;
	Commands commands = Commands::engine();
	std::vector<std::uint32_t> caps = std::vector<std::uint32_t>(script::kRecordCount, 999);
	std::vector<std::uint16_t> points = {0, 0, 7};

	explicit Run(test::Blob b) : code(std::move(b)) {
		input.recordCaps = caps;
		input.scorePoints = points;
		input.soundOf = [](std::uint16_t n) -> rom::Result<std::optional<script::SoundLength>> {
			if (n != kSound) {
				return std::optional<script::SoundLength>{};
			}
			return std::optional(script::SoundLength{kSoundPlayer, 100});
		};
		PT_CHECK(start(state, code, 0).has_value());
	}
	bool frame(std::uint16_t pressed = 0) {
		input.pressed = pressed;
		return step(state, field, commands, code, kCommandsPerFrame, &input).has_value();
	}
	Until until() const { return state.contexts.empty() ? Until::Nothing : state.contexts[0].until; }
};

void waits() {
	// 5 3: six frames (tools/harness/frontier_wait.py); then 58 waits for A or B through other keys.
	Run r(file({5, 3, kCounter, 58, 72, kRecord, 74, kScoreEvent}));
	PT_CHECK(r.frame() && r.until() == Until::Count && r.state.contexts[0].locals[0] == 3);
	for (int frame = 0; frame < 4; ++frame) {
		PT_CHECK(r.frame());
	}
	PT_CHECK(r.until() == Until::Count && r.state.contexts[0].locals[0] == 1);
	PT_CHECK(r.frame() && r.frame() && r.until() == Until::Key);
	PT_CHECK(r.frame(script::pad::up) && r.until() == Until::Key);
	PT_CHECK(r.frame(script::pad::b) && r.state.contexts.empty());
	PT_CHECK(r.field.records[kRecord] == 1 && r.field.score == 7);
}

void effects() {
	Run r(file({63, 2, 65, 0, 4, 0x105, 67, 0, 1, 68, 66, 0, 71, 9, 87, kSound, 88, 7, 89, 108, 119, 76, 2, 3, 1, 1,
				53, 1, 54, 120, 111, 3, 4}));
	PT_CHECK(r.frame() && r.until() == Until::Effect && r.state.effect == (SceneEffect{EffectKind::Room, 2}));
	PT_CHECK(r.state.sounds == std::vector<std::uint16_t>{0x45F});
	PT_CHECK(r.frame() && r.until() == Until::Effect);
	r.state.effect.reset();
	PT_CHECK(r.frame() && r.until() == Until::Particles && r.state.particles[0] &&
			 *r.state.particles[0] == (Particles{4, 5, {1}}));
	auto reloaded = script::load(script::save([&] {
		script::ScriptState s;
		s.frontier = r.state;
		s.frontier->started = true;
		return s;
	}()));
	PT_CHECK(reloaded && reloaded->frontier && reloaded->frontier->particles == r.state.particles &&
			 reloaded->frontier->effect == r.state.effect && reloaded->frontier->contexts == r.state.contexts);
	r.state.particles[0]->emitters.clear();
	PT_CHECK(r.frame() && !r.state.particles[0] && r.state.effect == (SceneEffect{EffectKind::BattleStart, 9}));
	r.state.effect.reset();
	r.field.playing[kSoundPlayer] = 5;
	PT_CHECK(r.frame() && r.until() == Until::Sound);
	r.field.playing[kSoundPlayer] = 0;
	PT_CHECK(r.frame() && r.until() == Until::Music && r.state.music == 7 && r.state.musicChanging);
	r.state.musicChanging = false;
	// 108, 119 and the shake (2, 3) every 2 frames twice; 53 yields a frame.
	PT_CHECK(r.frame() && r.state.videoWork && r.state.waitIcon && r.state.shake);
	PT_CHECK(r.state.shake == (Shake{2, 3, 1, 1, 0}));
	PT_CHECK(r.frame() && r.state.shake == (Shake{2, 3, 1, 1, 1}));
	// 54, 120, 111 and 3 4: the request, and the script ends.
	PT_CHECK(!r.state.waitIcon && !r.state.videoWork && r.state.request == (SceneRequest{4, 0}));
	PT_CHECK(r.state.contexts.empty());
	PT_CHECK(r.frame() && r.state.shake == (Shake{-2, -3, 1, 0, 0}));
	PT_CHECK(r.frame() && r.frame() && !r.state.shake);
}

// The saves (frontier-scripts.md, Saves): 113, 112 and 109 give 0, as the engine keeps no battle videos; 130 adds
// battle points; 115 waits until the field's save is written.
void saves() {
	const std::uint16_t set = command::kSet;
	Run r(file({set, kCounter, 9, set, kCounter + 1, 9, set, kCounter + 2, 9, 113, kCounter, 112, kCounter + 1, 109, 2,
				0, 0, kCounter + 2, 130, 5, 115, kCounter + 3}));
	r.input.battlePoints = 10;
	PT_CHECK(r.frame() && r.until() == Until::Save && r.field.saveAsked && !r.field.saveWritten);
	const auto &locals = r.state.contexts[0].locals;
	PT_CHECK(locals[0] == 0 && locals[1] == 0 && locals[2] == 0 && r.field.pointsNow == 15 &&
			 r.field.records[0x44] == 5);
	PT_CHECK(r.frame() && r.until() == Until::Save);
	r.field.saveAsked = false;
	PT_CHECK(r.frame() && r.state.contexts.empty());
	Run full(file({130, 9999}));
	full.input.battlePoints = 10;
	PT_CHECK(full.frame() && full.field.pointsNow == 9999 && full.field.records[0x44] == full.caps[0x44]);
	Run none(file({130, 1}));
	PT_CHECK(!none.frame());
}

void refusals() {
	for (const test::Blob &bad : {file({66, 0}), file({65, 8, 0, 0}), file({65, 0, 0, 0, 65, 0, 0, 0}), file({63, 6}),
								  file({5, 1, 0x7000}), file({72, 0x94})}) {
		Run r(bad);
		PT_CHECK(!r.frame());
	}
}

// 103 31's task moves the back layer down one pixel every second frame, wrapping at 256, until 32
// (tools/harness/frontier_scene_rooms.py); the state saves and loads it.
void backScroll() {
	Run r(file({5, 100, kCounter}));
	r.state.lights = true;
	r.state.backY = 0xFE;
	for (int frame = 0; frame < 4; ++frame) {
		PT_CHECK(r.frame());
	}
	PT_CHECK(r.state.backY == 0);
	auto saved = script::save([&] {
		script::ScriptState s;
		s.frontier = r.state;
		s.frontier->started = true;
		return s;
	}());
	auto loaded = script::load(saved);
	if (!loaded) {
		std::fprintf(stderr, "%s\n", loaded.error().message.c_str());
	}
	PT_CHECK(loaded && loaded->frontier && loaded->frontier->backY == 0 && !loaded->frontier->backTicks);
	r.state.lights = false;
	PT_CHECK(r.frame() && r.frame() && r.state.backY == 0);
}

}  // namespace

int main() {
	waits();
	effects();
	saves();
	refusals();
	backScroll();
	return test::finish("frontier_effects_test");
}
