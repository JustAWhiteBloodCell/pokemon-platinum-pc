// Sounds, music and cries: what the engine does for each command (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"

namespace pt::script {

namespace {

// 84 and 85 (script-commands/000-099.md, Commands 84 and 85): numbers read as they are; a fade already running is kept,
// and with no music playing none starts.
Result<Flow> fadeTo(Machine &m, std::uint16_t volume, std::uint16_t ticks) {
	if (volume > fullVolume) {
		return fail(std::format("84 fades to volume {}, past {}", volume, fullVolume));
	}
	VolumeFade &f = m.state().musicVolume;
	const bool silent = m.state().musicStopped && !m.state().musicOver;
	if (f.left == 0 && !silent) {
		f = VolumeFade{volumeNow(f), static_cast<std::uint8_t>(volume), ticks, ticks};
	}
	m.context().until = Until::Volume;
	return Flow::Yield;
}

Result<Flow> onPlaySound(Machine &m) {
	auto operand = m.u16();
	if (!operand) {
		return std::unexpected(operand.error());
	}
	auto n = value(m.state(), *operand);
	if (!n) {
		return std::unexpected(n.error());
	}
	if (auto asked = askSound(m, *n); !asked) {
		return std::unexpected(asked.error());
	}
	return Flow::Continue;
}

// 74 (script-commands/000-099.md, Command 74): a sound (a value) to stop, asked of whoever plays it; its player is
// quiet from now when the sound's player is known. The script goes on at once.
Result<Flow> onStopSound(Machine &m) {
	auto n = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!n) {
		return std::unexpected(n.error());
	}
	auto stopped = stopSound(m.state(), m.input(), *n);
	return stopped ? Result<Flow>(Flow::Continue) : std::unexpected(stopped.error());
}

// 75 waits on the player its sound plays on, whatever that player plays (script-commands/000-099.md, Commands 75, 78
// and 79).
Result<Flow> onWaitSound(Machine &m) {
	auto operand = m.u16();
	if (!operand) {
		return std::unexpected(operand.error());
	}
	auto n = value(m.state(), *operand);
	if (!n) {
		return std::unexpected(n.error());
	}
	if (!m.input().soundOf) {
		return fail("75 needs the sounds' lengths, and none are given");
	}
	auto length = m.input().soundOf(*n);
	if (!length) {
		return fail(length.error().message);
	}
	if (!*length || (*length)->player >= kSoundPlayers || m.state().playing[(*length)->player] == 0) {
		m.context().wait = kQuietSoundFrames - 1;
		return Flow::Yield;
	}
	m.context().until = Until::Sound;
	m.context().answer = (*length)->player;
	return Flow::Yield;
}

Result<Flow> onFadeMusic(Machine &m) {
	auto volume = m.u16();
	auto ticks = volume.and_then([&](std::uint16_t) { return m.u16(); });
	if (!ticks) {
		return std::unexpected(ticks.error());
	}
	return fadeTo(m, *volume, *ticks);
}

Result<Flow> onUnfadeMusic(Machine &m) {
	auto ticks = m.u16();
	if (!ticks) {
		return std::unexpected(ticks.error());
	}
	return fadeTo(m, fullVolume, *ticks);
}

// 82 (script-commands/000-099.md, Command 82): full volume, with a running fade's countdown kept.
Result<Flow> onRestartMusic(Machine &m) {
	ScriptState &s = m.state();
	if (s.musicStopped) {
		stopMusicOver(s);  // the game loads the field music's data again, which ends 87's sequence
	}
	s.musicStopped = false;
	s.musicOver.reset();
	s.musicVolume.from = s.musicVolume.to = fullVolume;
	++s.musicStarts;
	return Flow::Continue;
}

// 87 (script-commands/000-099.md, Command 87): its number is read as it is, never as a variable.
Result<Flow> onPlayOnPlayer7(Machine &m) {
	auto n = m.u16();
	if (!n) {
		return std::unexpected(n.error());
	}
	if (!m.input().soundOf) {
		return fail("87 needs the sounds' lengths, and none are given");
	}
	auto length = m.input().soundOf(*n);
	if (!length) {
		return fail(length.error().message);
	}
	if (!*length || (*length)->player != kMusicOverPlayer) {
		return Flow::Continue;
	}
	m.state().sounds.push_back(*n);
	m.state().musicOver = *n;
	if (auto started = startSound(m.state(), **length); !started) {
		return std::unexpected(started.error());
	}
	return Flow::Continue;
}

// 80 (script-commands/000-099.md, Command 80): the sequence's number as written; only the music's player is known.
Result<Flow> onPlayMusic(Machine &m) {
	constexpr std::uint8_t kMusicPlayer = 1;
	auto n = m.u16();
	if (!n) {
		return std::unexpected(n.error());
	}
	if (!m.input().soundOf) {
		return fail("80 needs the sounds' players, and none are given");
	}
	auto length = m.input().soundOf(*n);
	if (!length) {
		return fail(length.error().message);
	}
	if (!*length) {
		return fail(std::format("80 names sound {}, which the archive does not have", *n));
	}
	if ((*length)->player != kMusicPlayer) {
		return fail(std::format("80 plays sound {} on player {}; only the music's player 1 is known", *n,
								(*length)->player));
	}
	m.state().music = *n;
	m.state().musicOver.reset();
	return Flow::Continue;
}

Result<Flow> onPlayJingle(Machine &m) {
	auto n = m.u16();
	if (!n) {
		return std::unexpected(n.error());
	}
	if (!m.input().soundOf) {
		return fail("78 needs the sounds' lengths, and none are given");
	}
	auto length = m.input().soundOf(*n);
	if (!length) {
		return fail(length.error().message);
	}
	if (!*length) {
		return fail(std::format("78 names sound {}, which the archive does not have", *n));
	}
	m.state().sounds.push_back(*n);
	if (auto started = startSound(m.state(), SoundLength{kJinglePlayer, (*length)->updates}); !started) {
		return std::unexpected(started.error());
	}
	m.state().jingleWait = kJingleCountdown;
	m.state().musicPaused = true;
	return Flow::Continue;
}

Result<Flow> onWaitJingle(Machine &m) {
	if (m.state().playing[kJinglePlayer] == 0) {
		const std::uint32_t countdown = std::exchange(m.state().jingleWait, 0);
		m.context().wait = static_cast<std::uint16_t>(kQuietSoundFrames - 1 + kJingleCountFrames * countdown);
		m.context().until = Until::Resume;
		return Flow::Yield;
	}
	m.context().until = Until::Jingle;
	return Flow::Yield;
}

// 81 (script-commands/000-099.md, Command 81): its operand is read and not used. The current music stops: 87's while
// it is that, and the field's plays on.
Result<Flow> onStopMusic(Machine &m) {
	if (auto unused = m.u16(); !unused) {
		return std::unexpected(unused.error());
	}
	if (m.state().musicOver) {
		stopMusicOver(m.state());
	} else {
		m.state().musicStopped = true;
	}
	return Flow::Continue;
}

// 643 (script-commands/600-699.md, Command 643): a sequence and a volume, both values; the volume stops at 127.
Result<Flow> onSetVolume(Machine &m) {
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 2> v = *read;
	m.state().sequenceVolume =
		SequenceVolume{v[0], static_cast<std::uint8_t>(std::min<std::uint16_t>(v[1], kMaxSequenceVolume))};
	return Flow::Continue;
}

// 819 (script-commands/800-899.md, Command 819): a value, sound player 1's volume, in the same frame.
Result<Flow> onSetFieldVolume(Machine &m) {
	auto v = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!v) {
		return std::unexpected(v.error());
	}
	if (*v > fullVolume) {
		return fail(std::format("819 sets volume {}, past {}", *v, fullVolume));
	}
	m.state().fieldVolume = static_cast<std::uint8_t>(*v);
	return Flow::Continue;
}

// Chatot's recorded cry in place of its own (sound.md, Chatot's recorded cry): one draw for its rate, and the sound it
// makes 77 wait for.
Result<Flow> recordedCry(Machine &m) {
	constexpr std::uint16_t kPlainRate = 0x8000, kRateSpan = 0x2000;
	constexpr std::uint32_t kUpdates = 192;  // a second, whatever the rate
	auto draw = fieldDraw(m, "76");
	if (!draw) {
		return std::unexpected(draw.error());
	}
	m.state().chatterRate = static_cast<std::uint16_t>(kPlainRate + *draw % kRateSpan);
	auto started = startSound(m.state(), SoundLength{kCryPlayer, kUpdates});
	return started ? Result<Flow>(Flow::Continue) : std::unexpected(started.error());
}

// The second operand is unused but looked up, so a bad variable is still an error.
Result<Flow> onPlayCry(Machine &m) {
	auto ops = pair(m);
	if (!ops) {
		return std::unexpected(ops.error());
	}
	auto species = value(m.state(), ops->first);
	auto unused = value(m.state(), ops->second);
	if (!species || !unused) {
		return std::unexpected(species ? unused.error() : species.error());
	}
	m.state().cries.push_back(*species);
	if (*species == kChatotSpecies && !m.state().chatter.empty()) {
		return recordedCry(m);
	}
	if (!m.input().cryOf) {
		return Flow::Continue;
	}
	auto length = m.input().cryOf(*species);
	if (!length) {
		return fail(length.error().message);
	}
	if (*length) {
		if (auto started = startSound(m.state(), **length); !started) {
			return std::unexpected(started.error());
		}
	}
	return Flow::Continue;
}

// 77 waits for the cries' player as 75 does for a sound's (script-commands/000-099.md, Command 77).
Result<Flow> onWaitCry(Machine &m) {
	if (!m.input().cryOf) {
		return fail("77 needs the cries' lengths, and none are given");
	}
	if (m.state().playing[kCryPlayer] == 0) {
		m.context().wait = kQuietSoundFrames - 1;
		return Flow::Yield;
	}
	m.context().until = Until::Sound;
	m.context().answer = kCryPlayer;
	return Flow::Yield;
}

// 200 (script-commands/200-299.md, Command 200): a byte, 1 to get on the bike, else to get off. Getting on plays the
// bike's music; getting off drops the music a script set, so the zone's own plays again. The field makes the change.
Result<Flow> onBike(Machine &m) {
	auto on = m.u8();
	if (!on) {
		return std::unexpected(on.error());
	}
	if (*on != 0) {
		m.state().music = kBikeMusic;
	} else {
		m.state().music.reset();
	}
	m.state().bikeAsked = *on != 0;
	return Flow::Continue;
}

// 199 (script-commands/300-399.md, Command 199): 1 on the bike, else 0.
Result<std::uint16_t> onBicycleAnswer(Machine &m) { return std::uint16_t{m.input().onBicycle}; }

// 703 (script-commands/700-799.md, Command 703): no operands. The field's music becomes the Cycling Road's, held in the
// save until the next zone entry.
Result<Flow> onHoldMusic(Machine &m) {
	constexpr std::uint16_t kCyclingRoadMusic = 0x4A5;
	m.state().heldMusic = kCyclingRoadMusic;
	return Flow::Continue;
}

// 201 (script-commands/200-299.md, Command 201): a byte, 1 to set the slope ride, anything else to clear it.
Result<Flow> onSlopeRide(Machine &m) {
	auto on = m.u8();
	if (!on) {
		return std::unexpected(on.error());
	}
	m.state().slopeRide = *on == 1;
	return Flow::Continue;
}

}  // namespace

void stepMusicFade(ScriptState &state) {
	state.soundTick = !state.soundTick;
	if (state.soundTick && state.musicVolume.left > 0) {
		--state.musicVolume.left;
	}
}

Result<void> stopSound(ScriptState &state, const Input &input, std::uint16_t n) {
	state.soundsStopped.push_back(n);
	if (!input.soundOf) {
		return {};
	}
	auto length = input.soundOf(n);
	if (!length) {
		return fail(length.error().message);
	}
	if (*length && (*length)->player < kSoundPlayers) {
		state.playing[(*length)->player] = 0;
	}
	return {};
}

void stopMusicOver(ScriptState &state) {
	if (state.musicOver) {
		std::erase(state.sounds, *state.musicOver);  // started in this very step
		state.soundsStopped.push_back(*state.musicOver);
		state.playing[kMusicOverPlayer] = 0;
		state.musicOver.reset();
	}
}

void zoneMusicStarts(ScriptState &state) {
	state.musicStopped = false;
	state.music.reset();
	stopMusicOver(state);
}

void addSoundCommands(Commands &c) {
	c.set(Command::Bike, onBike);
	c.set(Command::OnBicycle, given(Command::OnBicycle, onBicycleAnswer));
	c.set(Command::HoldMusic, onHoldMusic);
	c.set(Command::SlopeRide, onSlopeRide);
	c.set(Command::PlaySound, onPlaySound);
	c.set(Command::StopSound, onStopSound);
	c.set(Command::WaitSound, onWaitSound);
	c.set(Command::FadeMusic, onFadeMusic);
	c.set(Command::UnfadeMusic, onUnfadeMusic);
	c.set(Command::RestartMusic, onRestartMusic);
	c.set(Command::PlayOnPlayer7, onPlayOnPlayer7);
	c.set(Command::PlayMusic, onPlayMusic);
	c.set(Command::PlayJingle, onPlayJingle);
	c.set(Command::WaitJingle, onWaitJingle);
	c.set(Command::StopMusic, onStopMusic);
	c.set(Command::SetVolume, onSetVolume);
	c.set(Command::SetMusicVolume, onSetFieldVolume);
	c.set(Command::PlayCry, onPlayCry);
	c.set(Command::WaitCry, onWaitCry);
}

}  // namespace pt::script
