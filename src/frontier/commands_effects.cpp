// The Frontier's waits, effects, records and sounds (frontier-scripts.md, Effects): commands 3, 5, 53, 54, 58, 63,
// 65-68, 71, 72, 74, 76, 87-89, 108, 111, 119 and 120.

#include <format>

#include "frontier/commands.h"
#include "script/command_parts.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

namespace id {
inline constexpr std::uint16_t kGoToScene = 3, kWait = 5, kSync = 53, kSyncReset = 54, kWaitKey = 58,
							   kRoomEffect = 63, kMakeParticles = 65, kFreeParticles = 66, kEmit = 67,
							   kWaitParticles = 68, kBattleStart = 71, kRecord = 72, kScore = 74, kShake = 76,
							   kWaitSound = 87, kMusic = 88, kWaitMusic = 89, kVideoWork = 108, kFreeVideo = 111,
							   kWaitIcon = 119, kDropWaitIcon = 120;
}  // namespace id

constexpr std::uint16_t kRoomSound = 0x45F, kBattleStartSound = 0x4B2;
constexpr std::uint16_t kRoomEffects = 6;  // overlay 104's table of room effects

// 3 (x K): the scene changes to K at its first entry (a `guess`: the game's 0xFFFF entry is the default); this
// script ends, as 4's does.
Result<Flow> onGoToScene(Machine &m) {
	auto scene = m.value();
	if (!scene) {
		return std::unexpected(scene.error());
	}
	if (*scene >= kSceneCount) {
		return fail(std::format("3: scene {} past the {} of the table", *scene, kSceneCount));
	}
	m.state().request = SceneRequest{static_cast<std::uint8_t>(*scene), 0};
	return Flow::End;
}

// 5 (h N, h V): V := N, and the script waits while every second frame takes 1 from V, until it is 0: 2 N frames
// (tools/harness/frontier_wait.py).
Result<Flow> onWait(Machine &m) {
	auto frames = m.u16();
	auto variable = frames ? m.u16() : std::unexpected(frames.error());
	if (!variable) {
		return std::unexpected(variable.error());
	}
	std::uint16_t *v = variableAt(m.state(), m.context(), *variable);
	if (v == nullptr) {
		return fail(std::format("5: {:#x} names no variable", *variable));
	}
	*v = *frames;
	m.context().waitOn = *variable;
	m.context().halfStep = false;
	m.context().until = Until::Count;
	return Flow::Yield;
}

// 53 (x N): the link's sync N; with no link it is over at once, and the script goes on the next frame.
Result<Flow> onSync(Machine &m) {
	auto number = m.value();
	if (!number) {
		return std::unexpected(number.error());
	}
	return Flow::Yield;
}

// 54: the link's sync is reset; with no link, nothing.
Result<Flow> onSyncReset(Machine &) { return Flow::Continue; }

// 58: the script waits for a new press of A or B.
Result<Flow> onWaitKey(Machine &m) {
	m.context().until = Until::Key;
	return Flow::Yield;
}

// 63 (x E) and 71 (h E): room effect E with sound 0x45F, or battle-start effect E with sound 0x4B2; the script waits
// until whoever draws the scene has played it.
Result<Flow> onEffect(Machine &m) {
	const bool room = m.command() == id::kRoomEffect;
	auto effect = room ? m.value() : m.u16();
	if (!effect) {
		return std::unexpected(effect.error());
	}
	if (room && *effect >= kRoomEffects) {
		return fail(std::format("63: room effect {} past the {}", *effect, kRoomEffects));
	}
	if (m.state().effect) {
		return fail(std::format("{}: an effect is already playing", m.command()));
	}
	m.state().effect = SceneEffect{room ? EffectKind::Room : EffectKind::BattleStart, *effect};
	m.state().sounds.push_back(room ? kRoomSound : kBattleStartSound);
	m.context().until = Until::Effect;
	return Flow::Yield;
}

Result<std::size_t> particleSlot(Machine &m, bool made) {
	auto slot = m.value();
	if (!slot) {
		return std::unexpected(slot.error());
	}
	if (*slot >= kParticleSlots || m.state().particles[*slot].has_value() != made) {
		return fail(std::format("{}: particle slot {} is {}", m.command(), *slot, made ? "empty" : "in use"));
	}
	return *slot;
}

// 65 (x S, x R, x C): a particle system in slot S from resource R, with setting C (the game keeps its low byte).
Result<Flow> onMakeParticles(Machine &m) {
	auto slot = particleSlot(m, false);
	auto resource = slot ? m.value() : std::unexpected(slot.error());
	auto setting = resource ? m.value() : std::unexpected(resource.error());
	if (!setting) {
		return std::unexpected(setting.error());
	}
	constexpr std::uint16_t kLowByte = 0xFF;
	m.state().particles[*slot] = Particles{*resource, static_cast<std::uint8_t>(*setting & kLowByte), {}};
	return Flow::Continue;
}

// 66 (x S): slot S's system is freed.
Result<Flow> onFreeParticles(Machine &m) {
	auto slot = particleSlot(m, true);
	if (!slot) {
		return std::unexpected(slot.error());
	}
	m.state().particles[*slot].reset();
	return Flow::Continue;
}

// 67 (x S, x E): emitter E of slot S's resource starts.
Result<Flow> onEmit(Machine &m) {
	auto slot = particleSlot(m, true);
	auto emitter = slot ? m.value() : std::unexpected(slot.error());
	if (!emitter) {
		return std::unexpected(emitter.error());
	}
	m.state().particles[*slot]->emitters.push_back(*emitter);
	return Flow::Continue;
}

// 68: the script waits until no emitter runs.
Result<Flow> onWaitParticles(Machine &m) {
	m.context().until = Until::Particles;
	return Flow::Yield;
}

// 72 (h R): game record R + 1. 74 (h K): score event K's points join the trainer score.
Result<Flow> onRecord(Machine &m) {
	auto which = m.u16();
	if (!which) {
		return std::unexpected(which.error());
	}
	if (m.input() == nullptr) {
		return fail(std::format("{} needs the records' caps and the score's points", m.command()));
	}
	const std::string who = std::to_string(m.command());
	auto added = m.command() == id::kRecord ? script::addToRecord(m.field(), *m.input(), who, *which, 1)
											: script::addScoreEvent(m.field(), *m.input(), who, *which);
	return added ? Result<Flow>(Flow::Continue) : std::unexpected(added.error());
}

// 76 (x X, x Y, x F, x N): the scene shakes by (X, Y), the offsets negated every F + 1 frames, N + 1 times; a shake
// still running stops first. The game keeps F and N as bytes. The script goes on.
Result<Flow> onShake(Machine &m) {
	std::array<std::uint16_t, 4> o{};
	for (std::uint16_t &v : o) {
		auto read = m.value();
		if (!read) {
			return std::unexpected(read.error());
		}
		v = *read;
	}
	constexpr std::uint16_t kLowByte = 0xFF;
	const auto [x, y, frames, count] = o;
	m.state().shake = Shake{static_cast<std::int16_t>(x), static_cast<std::int16_t>(y),
							static_cast<std::uint8_t>(frames & kLowByte), static_cast<std::int16_t>(count & kLowByte), 0};
	return Flow::Continue;
}

// 87 (x N): the script waits until sound N's player is quiet (85 started it).
Result<Flow> onWaitSound(Machine &m) {
	auto sound = m.value();
	if (!sound) {
		return std::unexpected(sound.error());
	}
	if (m.input() == nullptr || !m.input()->soundOf) {
		return fail("87 needs the sounds' lengths");
	}
	auto length = m.input()->soundOf(*sound);
	if (!length) {
		return fail(std::format("87: sound {}: {}", *sound, length.error().message));
	}
	if (!*length) {
		return Flow::Continue;  // no such sound plays
	}
	m.context().waitOn = (*length)->player;
	m.context().until = Until::Sound;
	return Flow::Yield;
}

// 88 (h M): the music changes to M (a `guess`: or fades), for whoever plays music; 89 waits until it has.
Result<Flow> onMusic(Machine &m) {
	auto music = m.u16();
	if (!music) {
		return std::unexpected(music.error());
	}
	m.state().music = *music;
	m.state().musicChanging = true;
	return Flow::Continue;
}

Result<Flow> onWaitMusic(Machine &m) {
	m.context().until = Until::Music;
	return Flow::Yield;
}

// 108 and 111: the battle video's work is made and freed (the engine keeps no video). 119 and 120: the box's waiting
// icon shows and goes.
Result<Flow> onFlag(Machine &m) {
	const std::uint16_t c = m.command();
	bool &flag = c == id::kVideoWork || c == id::kFreeVideo ? m.state().videoWork : m.state().waitIcon;
	flag = c == id::kVideoWork || c == id::kWaitIcon;
	return Flow::Continue;
}

}  // namespace

Result<bool> effectsWaitOver(State &state, Context &c, script::ScriptState &field, const script::Input *input) {
	switch (c.until) {
	case Until::Count: {
		std::uint16_t *v = variableAt(state, c, c.waitOn);
		if (v == nullptr) {
			return fail(std::format("5 waits on {:#x}, which names no variable", c.waitOn));
		}
		c.halfStep = !c.halfStep;
		if (c.halfStep) {
			return false;
		}
		return --*v == 0;
	}
	case Until::Key:
		return input != nullptr && (input->pressed & (script::pad::a | script::pad::b)) != 0;
	case Until::Effect:
		return !state.effect;
	case Until::Particles:
		return std::ranges::none_of(state.particles, [](const std::optional<Particles> &p) {
			return p && !p->emitters.empty();
		});
	case Until::Sound:
		return c.waitOn >= field.playing.size() || field.playing[c.waitOn] == 0;
	case Until::Music:
		return !state.musicChanging;
	default:
		return fail(std::format("a wait of kind {} is not an effect's", static_cast<int>(c.until)));
	}
}

void stepShake(State &state) {
	if (!state.shake) {
		return;
	}
	Shake &s = *state.shake;
	if (++s.elapsed > s.stepFrames) {
		s.elapsed = 0;
		s.x = static_cast<std::int16_t>(-s.x);
		s.y = static_cast<std::int16_t>(-s.y);
		if (--s.count < 0) {
			state.shake.reset();
		}
	}
}

void addEffects(Commands &c) {
	c.set(id::kGoToScene, onGoToScene);
	c.set(id::kWait, onWait);
	c.set(id::kSync, onSync);
	c.set(id::kSyncReset, onSyncReset);
	c.set(id::kWaitKey, onWaitKey);
	c.set(id::kRoomEffect, onEffect);
	c.set(id::kBattleStart, onEffect);
	c.set(id::kMakeParticles, onMakeParticles);
	c.set(id::kFreeParticles, onFreeParticles);
	c.set(id::kEmit, onEmit);
	c.set(id::kWaitParticles, onWaitParticles);
	c.set(id::kRecord, onRecord);
	c.set(id::kScore, onRecord);
	c.set(id::kShake, onShake);
	c.set(id::kWaitSound, onWaitSound);
	c.set(id::kMusic, onMusic);
	c.set(id::kWaitMusic, onWaitMusic);
	for (const std::uint16_t flag : {id::kVideoWork, id::kFreeVideo, id::kWaitIcon, id::kDropWaitIcon}) {
		c.set(flag, onFlag);
	}
}

}  // namespace pt::frontier
