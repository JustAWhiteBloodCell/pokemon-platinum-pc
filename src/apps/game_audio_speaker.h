#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "apps/game_audio.h"
#include "fs/tree.h"

// pt_play's speaker (play-audio.md).
namespace pt::play {

// The audio device and what plays on it. Audio runs at 1x on the device's clock whatever the speed: it hears the cues
// the steps leave and never holds a step (play-audio.md, Speed). Without a device it hears nothing. It starts SDL's
// audio and quits it when it goes, so no audio thread runs while the process exits (pt_play once hung at exit with
// its audio threads up).
class Speaker {
public:
	Speaker(const fs::Tree &tree, bool mute);
	Speaker(const Speaker &) = delete;
	Speaker &operator=(const Speaker &) = delete;
	~Speaker();
	[[nodiscard]] bool on() const { return audio_.has_value(); }
	void hear(const apps::AudioCue &cue);
	// Keeps the device about three pictures ahead.
	void feed();

private:
	void failed(const rom::Error &e);
	std::optional<apps::GameAudio> audio_;
	SDL_AudioStream *out_ = nullptr;
	bool started_ = false;  // SDL's audio subsystem, by this speaker
	std::vector<std::int16_t> chunk_ = std::vector<std::int16_t>(2 * 512);
	std::string error_;
};

}  // namespace pt::play
