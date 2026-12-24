#pragma once

#include <array>
#include <functional>
#include <cstdint>
#include <optional>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"

// The sound archive and its files: sequences, banks and wave archives (docs/re/sound.md).
namespace pt::formats::sound {

using rom::Bytes;
using rom::Error;
using rom::Result;

inline constexpr std::uint16_t noWaveArchive = 0xFFFF;

struct SequenceInfo {
	std::uint16_t file = 0, bank = 0;
	std::uint8_t volume = 0, channelPriority = 0, playerPriority = 0, player = 0;
};

struct BankInfo {
	std::uint16_t file = 0;
	std::array<std::uint16_t, 4> waveArchives{};  // record numbers of wave archives; noWaveArchive for none
};

// The archive's records and files, as views into its bytes, which the caller keeps alive.
class Archive {
public:
	[[nodiscard]] static Result<Archive> read(Bytes data);

	const std::vector<std::optional<SequenceInfo>> &sequences() const { return sequences_; }
	const std::vector<std::optional<BankInfo>> &banks() const { return banks_; }
	const std::vector<std::optional<std::uint16_t>> &waveArchives() const { return waveArchives_; }  // their files
	std::size_t fileCount() const { return files_.size(); }
	Result<Bytes> file(std::size_t index) const;

private:
	Bytes data_;
	std::vector<std::optional<SequenceInfo>> sequences_;
	std::vector<std::optional<BankInfo>> banks_;
	std::vector<std::optional<std::uint16_t>> waveArchives_;
	std::vector<rom::Range> files_;
};

// A sequence's events, from their start: offsets in commands count from here.
struct Sequence {
	std::vector<std::uint8_t> events;
};

enum class SoundKind : std::uint8_t { None = 0, Wave = 1, Square = 2, Noise = 3 };

// What one key of an instrument plays.
struct Sound {
	SoundKind kind = SoundKind::None;
	std::uint16_t wave = 0;  // the wave number, or the duty (0-6) of a square wave
	std::uint8_t slot = 0;   // which of the bank's four wave archives
	std::uint8_t baseKey = 60, attack = 127, decay = 127, sustain = 127, release = 127, pan = 64;
};

struct Instrument {
	// Regions by their top key, rising: a key plays the first region whose top is at least the key.
	struct Region {
		std::uint8_t top = 127;
		Sound sound;
	};
	std::vector<Region> regions;  // empty for an empty slot

	const Sound *soundFor(std::uint8_t key) const;
};

struct Bank {
	std::vector<Instrument> instruments;
};

enum class Encoding : std::uint8_t { Pcm8 = 0, Pcm16 = 1, Adpcm = 2 };

// A wave decoded to 16-bit samples, its loop in samples.
struct Wave {
	Encoding encoding = Encoding::Pcm8;
	bool loops = false;
	std::uint16_t rate = 0, timer = 0;
	std::uint32_t loopStart = 0, loopLength = 0;
	std::vector<std::int16_t> samples;
};

[[nodiscard]] Result<Sequence> readSequence(Bytes file);

// The sequencer's clock, in cycles of the 33.5 MHz clock: an update every 174,592, a frame every 560,190
// (docs/re/sound.md, Length).
inline constexpr std::uint32_t updateCycles = 174592, frameCycles = 560190;

// How long the wave a note plays lasts, in cycles, for a note of length 0 that holds its track until its channel ends;
// none for a wave that loops.
using NoteCycles = std::function<Result<std::optional<std::uint64_t>>(std::uint16_t program, std::uint8_t key)>;

// How many sequencer updates a sequence plays, from its start to the tick its last track ends; none when a track never
// ends. An error names a command whose timing is not known, a value only known as it plays (random, variables), or a
// note of length 0 with no `noteCycles` to time it.
[[nodiscard]] Result<std::optional<std::uint32_t>> updatesToEnd(const Sequence &sequence, const NoteCycles &noteCycles = {});

// The cycles each note of bank `bank`'s instruments plays its wave, read from the archive, which must outlive it.
[[nodiscard]] NoteCycles waveCycles(const Archive &archive, std::size_t bank);

// The bank, and wave archive, of a species' cry (docs/re/sound.md, Cries); its sequence is `crySequence`.
inline constexpr std::size_t crySequence = 2;
[[nodiscard]] std::size_t cryBank(std::uint16_t species);
// The number a Pokémon cries as: its species, but Shaymin's Sky form cries as 494, after the last species.
[[nodiscard]] std::uint16_t cryNumber(std::uint16_t species, std::uint8_t form);
[[nodiscard]] Result<Bank> readBank(Bytes file);
[[nodiscard]] Result<std::vector<Wave>> readWaveArchive(Bytes file);

// The console's 4-bit ADPCM (the IMA kind): a 4-byte head (first sample, step index), then codes, low nibble first.
[[nodiscard]] Result<std::vector<std::int16_t>> decodeAdpcm(Bytes data);

}  // namespace pt::formats::sound
