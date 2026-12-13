#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// The player's ROM when none is given on the command line (docs/design/release.md, The ROM): the path
// remembered in the config folder, else one found in the folders where players keep ROMs, else one the player
// picks in the system's file dialog. A found or picked ROM is remembered. In the Flatpak the dialog is the
// portal's, and the path it gives stays readable on later runs.
namespace pt::apps {

// The file in the config folder that holds the remembered path, one line.
inline constexpr const char *kRomPathFile = "rom-path.txt";

// The remembered path in `config`, if one is there and names a file that exists.
[[nodiscard]] std::optional<std::filesystem::path> rememberedRom(const std::filesystem::path &config);

// Writes `rom` as the remembered path in `config`, making the folder if needed.
[[nodiscard]] std::expected<void, std::string> rememberRom(const std::filesystem::path &config,
                                                          const std::filesystem::path &rom);

// Where players keep DS ROMs, in the order searched: EmuDeck's folder in `home` and on each card under `media` (the
// Steam Deck's SD cards, at media/LABEL or media/USER/LABEL), then ~/ROMs, ~/roms and ~/Downloads, each with an nds
// folder of its own looked in too.
[[nodiscard]] std::vector<std::filesystem::path> romFolders(const std::filesystem::path &home,
                                                           const std::filesystem::path &media);

// The first file ending in .nds, by name within each folder, folders in order, whose header names the one game the
// engine runs (rom::checkSupported). Only the header is read; folders that are missing or unreadable are passed over.
[[nodiscard]] std::optional<std::filesystem::path> findRom(const std::vector<std::filesystem::path> &folders);

// Asks for a ROM with the system's open-file dialog and waits for the answer. Nothing if the player
// cancels; an error if the dialog cannot be shown.
[[nodiscard]] std::expected<std::optional<std::filesystem::path>, std::string> askForRom();

// The remembered ROM in `config`, else the one found in `folders` (findRom), else the one asked for (askForRom);
// a found or asked one is remembered in `config`. An error when nothing is chosen.
[[nodiscard]] std::expected<std::filesystem::path, std::string> pickRom(
	const std::optional<std::filesystem::path> &config, const std::vector<std::filesystem::path> &folders);

}  // namespace pt::apps
