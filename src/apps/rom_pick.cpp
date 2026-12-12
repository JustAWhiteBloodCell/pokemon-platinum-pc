#include "apps/rom_pick.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <fstream>
#include <system_error>

namespace pt::apps {
namespace {

// What the dialog's callback hands back to askForRom, which waits for `done`.
struct Answer {
	std::atomic<bool> done = false;
	std::optional<std::filesystem::path> chosen;
	std::string error;
};

void answered(void *userdata, const char *const *files, int /*filter*/) {
	auto &answer = *static_cast<Answer *>(userdata);
	if (files == nullptr) {
		answer.error = SDL_GetError();
	} else if (files[0] != nullptr) {
		answer.chosen = files[0];
	}
	answer.done = true;
}

// How long askForRom sleeps between looks at the dialog, in milliseconds.
constexpr Uint32 kDialogPoll = 10;

}  // namespace

std::optional<std::filesystem::path> rememberedRom(const std::filesystem::path &config) {
	std::ifstream in(config / kRomPathFile);
	std::string line;
	if (!in || !std::getline(in, line) || line.empty()) {
		return std::nullopt;
	}
	std::error_code error;
	if (!std::filesystem::is_regular_file(line, error)) {
		return std::nullopt;
	}
	return std::filesystem::path(line);
}

std::expected<void, std::string> rememberRom(const std::filesystem::path &config, const std::filesystem::path &rom) {
	std::error_code error;
	std::filesystem::create_directories(config, error);
	if (error) {
		return std::unexpected("cannot make " + config.string() + ": " + error.message());
	}
	std::ofstream out(config / kRomPathFile, std::ios::trunc);
	out << rom.string() << '\n';
	if (!out) {
		return std::unexpected("cannot write " + (config / kRomPathFile).string());
	}
	return {};
}

std::expected<std::optional<std::filesystem::path>, std::string> askForRom() {
	if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
		return std::unexpected(std::string("the file dialog needs video: ") + SDL_GetError());
	}
	const SDL_DialogFileFilter filters[] = {{"Nintendo DS ROM", "nds"}};
	Answer answer;
	SDL_ShowOpenFileDialog(answered, &answer, nullptr, filters, 1, nullptr, false);
	while (!answer.done) {
		SDL_PumpEvents();
		SDL_Delay(kDialogPoll);
	}
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
	if (!answer.error.empty()) {
		return std::unexpected("the file dialog failed: " + answer.error);
	}
	return answer.chosen;
}

std::expected<std::filesystem::path, std::string> pickRom(const std::optional<std::filesystem::path> &config) {
	if (config) {
		if (auto remembered = rememberedRom(*config)) {
			return *remembered;
		}
	}
	auto asked = askForRom();
	if (!asked) {
		return std::unexpected(asked.error());
	}
	if (!*asked) {
		return std::unexpected(std::string("no ROM chosen: give one with --rom, or pick one when asked"));
	}
	if (config) {
		if (auto kept = rememberRom(*config, **asked); !kept) {
			return std::unexpected(kept.error());
		}
	}
	return **asked;
}

}  // namespace pt::apps
