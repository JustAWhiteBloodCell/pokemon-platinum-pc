#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <string>

// The player's ROM when none is given on the command line (docs/design/release.md, The ROM): the path
// remembered in the config folder, else one the player picks in the system's file dialog, which is then
// remembered. In the Flatpak the dialog is the portal's, and the path it gives stays readable on later runs.
namespace pt::apps {

// The file in the config folder that holds the remembered path, one line.
inline constexpr const char *kRomPathFile = "rom-path.txt";

// The remembered path in `config`, if one is there and names a file that exists.
[[nodiscard]] std::optional<std::filesystem::path> rememberedRom(const std::filesystem::path &config);

// Writes `rom` as the remembered path in `config`, making the folder if needed.
[[nodiscard]] std::expected<void, std::string> rememberRom(const std::filesystem::path &config,
                                                          const std::filesystem::path &rom);

// Asks for a ROM with the system's open-file dialog and waits for the answer. Nothing if the player
// cancels; an error if the dialog cannot be shown.
[[nodiscard]] std::expected<std::optional<std::filesystem::path>, std::string> askForRom();

// The remembered ROM in `config`, else the one asked for (askForRom), remembered in `config` when there is
// one. An error when nothing is chosen.
[[nodiscard]] std::expected<std::filesystem::path, std::string> pickRom(
	const std::optional<std::filesystem::path> &config);

}  // namespace pt::apps
