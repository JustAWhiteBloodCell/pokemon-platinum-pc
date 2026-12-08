#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "formats/sound.h"
#include "rom/rom.h"

// Plays one sequence into 16-bit stereo samples, offline: no device, no clock. The same song, seed and calls give the
// same samples. The update rate and the envelope, volume and pan curves are our own (docs/re/sound.md, Harness
// questions).
namespace pt::audio {

using rom::Error;
using rom::Result;

inline constexpr std::uint32_t kSampleRate = 32768;  // about the console's mixing rate (sound.md)
inline constexpr std::size_t kChannels = 16;
inline constexpr std::size_t kTracks = 16;
// Player::tune's pitch units in a semitone (sound.md, Cries: a guess).
inline constexpr double kPitchPerSemitone = 64;

// What a sequence plays with. The waves are the four wave archives the bank's record names, absent when unnamed.
struct Song {
	const formats::sound::Sequence *sequence = nullptr;
	const formats::sound::Bank *bank = nullptr;
	std::array<const std::vector<formats::sound::Wave> *, 4> waves{};
	std::uint8_t volume = 127;
};

class Player {
public:
	explicit Player(const Song &song, std::uint32_t seed = 0);

	// Fills `stereo` (left, right, left, ...) with the next samples. After an error the player stays silent.
	[[nodiscard]] Result<void> render(std::span<std::int16_t> stereo);
	// No track runs and no channel sounds.
	bool finished() const;
	// Sequencer ticks so far.
	std::uint64_t ticks() const { return ticks_; }
	// Shifts every note by `pitch` (64 a semitone) and every pan by `pan` (64 is the centre), from the next update on.
	void tune(std::int16_t pitch, std::int8_t pan) {
		pitch_ = pitch;
		pan_ = pan;
	}
	// Mono: every channel is put at the centre, from the next update on, whatever its own pan; the levels stay
	// (play-audio.md, Mono).
	void setMono(bool mono) { mono_ = mono; }

private:
	struct Track {
		bool active = false;
		std::uint32_t pc = 0;
		std::vector<std::uint32_t> calls;
		std::uint32_t wait = 0;
		std::uint16_t program = 0;
		std::uint8_t volume = 127, expression = 127, pan = 64, bendRange = 2, priority = 64;
		std::int8_t transpose = 0, bend = 0;
		bool noteWait = true;
		// A note of length 0 on a wave that does not loop holds the track until the wave ends: its note's number.
		std::optional<std::uint64_t> waitNote;
	};
	struct Channel {
		bool active = false;
		std::size_t track = 0;
		formats::sound::Sound sound;
		const formats::sound::Wave *wave = nullptr;
		std::uint8_t key = 60, velocity = 127;
		std::uint32_t gate = 0;   // ticks until release; 0 holds it until its wave ends
		bool held = true;         // false once released
		bool attacking = true;
		double level = 0;         // envelope, 0 to 1
		double attenuation = 0;   // dB below full once attack is over
		std::uint64_t position = 0;  // in samples, 32.32
		std::uint64_t step = 0;
		std::uint16_t noise = 0x7FFF;
		std::uint64_t age = 0;
		double gainLeft = 0, gainRight = 0;  // set once an update, so a sample costs no curves
	};

	Result<void> update();
	Result<void> tick();
	Result<void> runTrack(std::size_t t);
	Result<void> noteOn(std::size_t t, std::uint8_t key, std::uint8_t velocity, std::uint32_t length);
	void stepEnvelope(Channel &c);
	void setPitch(Channel &c);
	void setGain(Channel &c);
	std::uint32_t random();

	Song song_;
	std::array<Track, kTracks> tracks_{};
	std::array<Channel, kChannels> channels_{};
	std::array<std::int16_t, 32> variables_{};
	std::uint32_t rng_;
	std::int16_t pitch_ = 0;  // tune(): 64 a semitone
	std::int8_t pan_ = 0;     // tune(): added to each channel's pan
	bool mono_ = false;
	std::uint16_t tempo_ = 120;
	std::uint32_t tempoCounter_ = 0;
	std::uint64_t samples_ = 0, updates_ = 0, ticks_ = 0, notes_ = 0;
	std::optional<Error> error_;
};

// A sequence of the archive with its bank and waves, read and ready to play. Owns what it read.
struct LoadedSong {
	formats::sound::Sequence sequence;
	formats::sound::Bank bank;
	std::array<std::optional<std::vector<formats::sound::Wave>>, 4> waves;
	std::uint8_t volume = 127;

	Song song() const;
};
// `bank`, when given, in place of the bank the sequence's record names.
[[nodiscard]] Result<LoadedSong> loadSong(const formats::sound::Archive &archive, std::size_t sequence,
										  std::optional<std::size_t> bank = std::nullopt);
// A species' cry: sequence `crySequence` with the species' bank (sound.md, Cries).
[[nodiscard]] Result<LoadedSong> loadCry(const formats::sound::Archive &archive, std::uint16_t species);

// 16-bit stereo samples as a WAV file.
std::vector<std::uint8_t> wav(std::span<const std::int16_t> stereo, std::uint32_t rate = kSampleRate);

}  // namespace pt::audio
