#include "apps/game_audio_speaker.h"

#include <cstdio>

namespace pt::play {

Speaker::Speaker(const fs::Tree &tree, bool mute) {
	if (mute) {
		return;
	}
	auto made = apps::GameAudio::create(tree);
	const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, static_cast<int>(audio::kSampleRate)};
	if (!made) {
		std::fprintf(stderr, "pt_play: no audio: %s\n", made.error().message.c_str());
	} else if (!(started_ = SDL_InitSubSystem(SDL_INIT_AUDIO)) ||
			   (out_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr)) == nullptr) {
		std::fprintf(stderr, "pt_play: no audio device: %s\n", SDL_GetError());
	} else {
		audio_ = std::move(*made);
		SDL_ResumeAudioStreamDevice(out_);
	}
}

Speaker::~Speaker() {
	if (out_ != nullptr) {
		SDL_DestroyAudioStream(out_);
	}
	if (started_) {
		SDL_QuitSubSystem(SDL_INIT_AUDIO);  // closes the device and joins SDL's audio threads
	}
}

void Speaker::hear(const apps::AudioCue &cue) {
	if (audio_) {
		if (auto heard = audio_->hear(cue); !heard) {
			failed(heard.error());
		}
	}
}

void Speaker::feed() {
	constexpr int kAhead = static_cast<int>(audio::kSampleRate / 20) * 4;
	while (audio_ && SDL_GetAudioStreamQueued(out_) < kAhead) {
		if (auto rendered = audio_->render(chunk_); !rendered) {
			failed(rendered.error());
		}
		SDL_PutAudioStreamData(out_, chunk_.data(), static_cast<int>(chunk_.size() * sizeof(std::int16_t)));
	}
}

void Speaker::failed(const rom::Error &e) {
	if (e.message != error_) {
		error_ = e.message;
		std::fprintf(stderr, "pt_play: audio: %s\n", e.message.c_str());
	}
}

}  // namespace pt::play
