#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "apps/play.h"
#include "audio/player.h"
#include "formats/sound.h"
#include "fs/tree.h"

// The audio of play (docs/design/play-audio.md): what the simulation's state asks to be heard, played through
// src/audio's player. It reads the state, as drawing does; the simulation never waits on it.
namespace pt::apps {

// What one simulation step asks to be heard.
struct AudioCue {
	std::optional<std::uint16_t> music;  // the sequence the field or the battle plays now; none: what plays goes on
	std::vector<std::uint16_t> sounds;   // sequences started this step, in order
	bool operator==(const AudioCue &) const = default;
};

// Each zone's music by day and by night (the zone table's +0x0A), by zone number.
[[nodiscard]] rom::Result<std::vector<std::array<std::uint16_t, 2>>> zoneMusic(const fs::Tree &tree);

// The cue of the game's last step: its zone's day music, and the sounds the step asked for.
[[nodiscard]] AudioCue cueOf(const Game &game, std::span<const std::array<std::uint16_t, 2>> zones);

// The players of the sound archive, mixed. A sequence starts on the player its record names, in place of what that
// player plays; music that is already playing goes on. Deterministic: the same cues and render calls give the same
// samples.
class GameAudio {
public:
	// The archive's bytes are views into the tree's image, which must outlive this.
	[[nodiscard]] static rom::Result<GameAudio> create(const fs::Tree &tree);

	// A step's cue. A sequence that cannot be read is an error, and nothing of the cue after it starts.
	[[nodiscard]] rom::Result<void> hear(const AudioCue &cue);
	// The next samples of every player, added (left, right, left, ...).
	[[nodiscard]] rom::Result<void> render(std::span<std::int16_t> stereo);
	// The sequence a player plays, if any.
	[[nodiscard]] std::optional<std::uint16_t> playing(std::uint8_t player) const;
	[[nodiscard]] std::optional<std::uint16_t> music() const { return music_; }

private:
	struct Voice {
		std::uint16_t sequence = 0;
		std::unique_ptr<audio::Player> player;
	};
	explicit GameAudio(formats::sound::Archive archive) : archive_(std::move(archive)) {}
	rom::Result<void> start(std::uint16_t sequence);

	formats::sound::Archive archive_;
	std::map<std::uint16_t, std::unique_ptr<const audio::LoadedSong>> songs_;  // by sequence, read once
	std::map<std::uint8_t, Voice> voices_;  // by player
	std::optional<std::uint16_t> music_;
	std::vector<std::int16_t> scratch_;
};

}  // namespace pt::apps
