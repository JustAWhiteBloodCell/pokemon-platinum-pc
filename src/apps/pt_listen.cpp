// Plays one sequence of the player's sound archive with the offline player (docs/re/sound.md): renders it, then writes
// a WAV file or plays it on the default audio device.
//
// usage: pt_listen [--rom ROM] --sequence N [--seconds S] [--seed N] [--wav OUT.wav] [--play] [--updates] [--cry SPECIES]
//   --sequence  the sequence's record number in the archive
//   --seconds   how much to render (10 by default); rendering stops early when the song ends
//   --seed      the seed of the player's random commands (0 by default)
//   --wav       writes the samples as a 16-bit stereo WAV file
//   --play      plays them (the default when --wav is not given)
//   --updates   prints how many sequencer updates the sequence plays before it ends, and nothing else
//   --cry       with --updates: the species whose cry the sequence plays, its bank and waves
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "audio/player.h"
#include "fs/tree.h"
#include "rom/rom.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_listen: %s\n", message.c_str());
	return 1;
}

int play(const std::vector<std::int16_t> &stereo) {
	if (!SDL_Init(SDL_INIT_AUDIO)) {
		return fail(std::string("audio: ") + SDL_GetError());
	}
	const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, static_cast<int>(audio::kSampleRate)};
	SDL_AudioStream *stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
	if (stream == nullptr) {
		const std::string error = SDL_GetError();
		SDL_Quit();
		return fail("audio device: " + error);
	}
	SDL_PutAudioStreamData(stream, stereo.data(), static_cast<int>(stereo.size() * sizeof(std::int16_t)));
	SDL_FlushAudioStream(stream);
	SDL_ResumeAudioStreamDevice(stream);
	while (SDL_GetAudioStreamQueued(stream) > 0) {
		SDL_Delay(50);
	}
	SDL_Delay(100);  // what the device still holds
	SDL_DestroyAudioStream(stream);
	SDL_Quit();
	return 0;
}

}  // namespace

int main(int argc, char **argv) {
	const char *fromEnvironment = std::getenv("PT_ROM");
	std::string romPath = fromEnvironment != nullptr ? fromEnvironment : "";
	long sequence = -1;
	double seconds = 10;
	std::uint32_t seed = 0;
	std::string wavPath;
	bool playIt = false, updates = false;
	long cry = -1;
	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		if (arg == "--play") {
			playIt = true;
			continue;
		}
		if (arg == "--updates") {
			updates = true;
			continue;
		}
		if (i + 1 >= argc) {
			return fail("missing a value after " + std::string(arg));
		}
		const char *value = argv[++i];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--sequence") {
			sequence = std::strtol(value, nullptr, 10);
		} else if (arg == "--seconds") {
			seconds = std::strtod(value, nullptr);
		} else if (arg == "--seed") {
			seed = static_cast<std::uint32_t>(std::strtoul(value, nullptr, 10));
		} else if (arg == "--cry") {
			cry = std::strtol(value, nullptr, 10);
		} else if (arg == "--wav") {
			wavPath = value;
		} else {
			return fail("unknown option " + std::string(arg));
		}
	}
	if (romPath.empty() || sequence < 0 || !(seconds > 0 && seconds <= 3600)) {
		return fail("give the ROM (--rom or PT_ROM), a sequence (--sequence N) and up to 3600 seconds");
	}
	auto image = rom::Image::load(romPath);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	auto data = tree.file("data/sound/pl_sound_data.sdat");
	if (!data) {
		return fail(data.error().message);
	}
	auto archive = formats::sound::Archive::read(*data);
	if (!archive) {
		return fail(archive.error().message);
	}
	if (updates) {
		const auto &infos = archive->sequences();
		if (static_cast<std::size_t>(sequence) >= infos.size() || !infos[static_cast<std::size_t>(sequence)]) {
			return fail("no sequence " + std::to_string(sequence));
		}
		auto file = archive->file(infos[static_cast<std::size_t>(sequence)]->file);
		auto read = file ? formats::sound::readSequence(*file) : std::unexpected(file.error());
		const auto waves = cry >= 0 ? formats::sound::waveCycles(
										  *archive, formats::sound::cryBank(static_cast<std::uint16_t>(cry)))
									: formats::sound::NoteCycles{};
		auto n = read ? formats::sound::updatesToEnd(*read, waves) : std::unexpected(read.error());
		if (!n) {
			return fail("sequence " + std::to_string(sequence) + ": " + n.error().message);
		}
		if (*n) {
			std::printf("pt_listen: sequence %ld: player %u, %u updates\n", sequence,
						unsigned{infos[static_cast<std::size_t>(sequence)]->player}, **n);
		} else {
			std::printf("pt_listen: sequence %ld: player %u, never ends\n", sequence,
						unsigned{infos[static_cast<std::size_t>(sequence)]->player});
		}
		return 0;
	}
	auto loaded = audio::loadSong(*archive, static_cast<std::size_t>(sequence));
	if (!loaded) {
		return fail(loaded.error().message);
	}
	audio::Player player(loaded->song(), seed);
	const auto frames = static_cast<std::size_t>(seconds * audio::kSampleRate);
	std::vector<std::int16_t> stereo;
	// In blocks of a tenth of a second, stopping when the song has ended.
	constexpr std::size_t kBlock = audio::kSampleRate / 10;
	while (stereo.size() / 2 < frames && !player.finished()) {
		const std::size_t at = stereo.size();
		stereo.resize(at + 2 * std::min(kBlock, frames - at / 2));
		if (auto r = player.render(std::span(stereo).subspan(at)); !r) {
			return fail("sequence " + std::to_string(sequence) + ": " + r.error().message);
		}
	}
	std::printf("pt_listen: sequence %ld: %.2f s, %llu ticks%s\n", sequence,
				static_cast<double>(stereo.size() / 2) / audio::kSampleRate,
				static_cast<unsigned long long>(player.ticks()), player.finished() ? ", ended" : "");
	if (!wavPath.empty()) {
		const auto bytes = audio::wav(stereo);
		std::ofstream out(wavPath, std::ios::binary);
		out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
		if (!out) {
			return fail("cannot write " + wavPath);
		}
	}
	if (playIt || wavPath.empty()) {
		return play(stereo);
	}
	return 0;
}
