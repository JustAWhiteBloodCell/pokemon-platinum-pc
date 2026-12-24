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
		SDL_SetAudioStreamGetCallback(out_, wanted, this);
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
		SDL_LockAudioStream(out_);
		if (auto heard = audio_->hear(cue); !heard) {
			failed(heard.error());
		}
		SDL_UnlockAudioStream(out_);
	}
}

std::optional<std::uint16_t> Speaker::playing(std::uint8_t player) {
	if (!audio_) {
		return std::nullopt;
	}
	SDL_LockAudioStream(out_);
	const auto sequence = audio_->playing(player);
	SDL_UnlockAudioStream(out_);
	return sequence;
}

void SDLCALL Speaker::wanted(void *speaker, SDL_AudioStream *out, int bytes, int) {
	auto &self = *static_cast<Speaker *>(speaker);
	const int chunkBytes = static_cast<int>(self.chunk_.size() * sizeof(std::int16_t));
	for (; bytes > 0; bytes -= chunkBytes) {
		if (auto rendered = self.audio_->render(self.chunk_); !rendered) {
			self.failed(rendered.error());
		}
		SDL_PutAudioStreamData(out, self.chunk_.data(), chunkBytes);
	}
}

void Speaker::failed(const rom::Error &e) {
	if (e.message != error_) {
		error_ = e.message;
		std::fprintf(stderr, "pt_play: audio: %s\n", e.message.c_str());
	}
}

}  // namespace pt::play
