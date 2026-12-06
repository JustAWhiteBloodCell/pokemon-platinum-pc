#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string_view>

namespace pt::user {

// Reads one environment variable; nothing if it is not set.
using Environment = std::function<const char *(std::string_view name)>;

// The process's own environment.
[[nodiscard]] Environment processEnvironment();

// Where this system keeps, for this program, what can be made again (cache), what the player made (data: saves, engine
// save states) and what the player chose (config). Nothing if the environment does not say: a program then runs without
// that folder rather than guessing one. Only an absolute path counts, as the XDG base directory rules ask.
// Linux and other Unix: XDG_CACHE_HOME, XDG_DATA_HOME, XDG_CONFIG_HOME, or .cache, .local/share and .config in HOME.
// macOS: the same variables, or Library/Caches and Library/Application Support in HOME. Windows: LOCALAPPDATA and
// APPDATA. On macOS and Windows, data and config share
// a folder. Only Linux is built so far (open-items.md O10).
[[nodiscard]] std::optional<std::filesystem::path> cacheDirectory(const Environment &environment);
[[nodiscard]] std::optional<std::filesystem::path> dataDirectory(const Environment &environment);
[[nodiscard]] std::optional<std::filesystem::path> configDirectory(const Environment &environment);

}  // namespace pt::user
