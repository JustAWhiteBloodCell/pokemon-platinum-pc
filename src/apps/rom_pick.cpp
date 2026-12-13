#include "apps/rom_pick.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <system_error>

#include "rom/rom.h"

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

std::vector<std::filesystem::path> romFolders(const std::filesystem::path &home, const std::filesystem::path &media) {
	const std::filesystem::path emuDeck = std::filesystem::path("Emulation") / "roms" / "nds";
	std::vector<std::filesystem::path> folders{home / emuDeck};
	std::error_code error;
	std::vector<std::filesystem::path> cards;
	for (const auto &entry : std::filesystem::directory_iterator(media, error)) {
		cards.push_back(entry.path());
		for (const auto &inner : std::filesystem::directory_iterator(entry.path(), error)) {
			cards.push_back(inner.path());
		}
	}
	std::ranges::sort(cards);
	for (const auto &card : cards) {
		folders.push_back(card / emuDeck);
	}
	for (const char *name : {"ROMs", "roms", "Downloads"}) {
		folders.push_back(home / name);
		folders.push_back(home / name / "nds");
	}
	return folders;
}

std::optional<std::filesystem::path> findRom(const std::vector<std::filesystem::path> &folders) {
	for (const auto &folder : folders) {
		std::error_code error;
		std::vector<std::filesystem::path> files;
		for (const auto &entry : std::filesystem::directory_iterator(folder, error)) {
			std::string extension = entry.path().extension().string();
			std::ranges::transform(extension, extension.begin(), [](unsigned char c) { return std::tolower(c); });
			if (extension == ".nds" && entry.is_regular_file(error)) {
				files.push_back(entry.path());
			}
		}
		std::ranges::sort(files);
		for (const auto &file : files) {
			std::vector<std::uint8_t> first(rom::headerSize);
			std::ifstream in(file, std::ios::binary);
			if (!in.read(reinterpret_cast<char *>(first.data()), static_cast<std::streamsize>(first.size()))) {
				continue;
			}
			auto header = rom::readHeaderFields(first);
			if (header && rom::checkSupported(*header)) {
				return file;
			}
		}
	}
	return std::nullopt;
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

std::expected<std::filesystem::path, std::string> pickRom(const std::optional<std::filesystem::path> &config,
                                                         const std::vector<std::filesystem::path> &folders) {
	if (config) {
		if (auto remembered = rememberedRom(*config)) {
			return *remembered;
		}
	}
	std::optional<std::filesystem::path> chosen = findRom(folders);
	if (!chosen) {
		auto asked = askForRom();
		if (!asked) {
			return std::unexpected(asked.error());
		}
		chosen = *asked;
	}
	if (!chosen) {
		return std::unexpected(std::string("no ROM chosen: give one with --rom, or pick one when asked"));
	}
	if (config) {
		if (auto kept = rememberRom(*config, *chosen); !kept) {
			return std::unexpected(kept.error());
		}
	}
	return *chosen;
}

}  // namespace pt::apps
