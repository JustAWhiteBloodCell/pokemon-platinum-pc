#include "user/directories.h"

#include <cstdlib>
#include <string>

namespace pt::user {

namespace {

constexpr std::string_view kProgram = "pokemon-platinum-pc";

std::optional<std::filesystem::path> below(const Environment &environment, std::string_view variable, std::string_view rest) {
	const char *value = environment(variable);
	if (value == nullptr || !std::filesystem::path(value).is_absolute()) {
		return std::nullopt;
	}
	return std::filesystem::path(value) / rest / kProgram;
}

// The variable named for this kind of folder, or else the place in the home folder.
std::optional<std::filesystem::path> either(const Environment &environment, std::string_view variable, std::string_view home) {
	if (auto named = below(environment, variable, "")) {
		return named;
	}
	return below(environment, "HOME", home);
}

}  // namespace

Environment processEnvironment() {
	return [](std::string_view name) { return std::getenv(std::string(name).c_str()); };
}

#if defined(_WIN32)
std::optional<std::filesystem::path> cacheDirectory(const Environment &environment) {
	return below(environment, "LOCALAPPDATA", "");
}
std::optional<std::filesystem::path> dataDirectory(const Environment &environment) {
	return below(environment, "APPDATA", "");
}
std::optional<std::filesystem::path> configDirectory(const Environment &environment) {
	return below(environment, "APPDATA", "");
}
#elif defined(__APPLE__)
std::optional<std::filesystem::path> cacheDirectory(const Environment &environment) {
	return either(environment, "XDG_CACHE_HOME", "Library/Caches");
}
std::optional<std::filesystem::path> dataDirectory(const Environment &environment) {
	return either(environment, "XDG_DATA_HOME", "Library/Application Support");
}
std::optional<std::filesystem::path> configDirectory(const Environment &environment) {
	return either(environment, "XDG_CONFIG_HOME", "Library/Application Support");
}
#else
std::optional<std::filesystem::path> cacheDirectory(const Environment &environment) {
	return either(environment, "XDG_CACHE_HOME", ".cache");
}
std::optional<std::filesystem::path> dataDirectory(const Environment &environment) {
	return either(environment, "XDG_DATA_HOME", ".local/share");
}
std::optional<std::filesystem::path> configDirectory(const Environment &environment) {
	return either(environment, "XDG_CONFIG_HOME", ".config");
}
#endif

}  // namespace pt::user
