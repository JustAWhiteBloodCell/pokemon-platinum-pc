// The user's folders from the environment, by the XDG base directory rules.
#include <cstdio>
#include <map>
#include <string>

#include "user/directories.h"

using namespace pt;

namespace {

int failures = 0;

void check(bool ok, const char *what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what);
		++failures;
	}
}

user::Environment with(std::map<std::string, std::string, std::less<>> variables) {
	return [variables = std::move(variables)](std::string_view name) -> const char * {
		const auto found = variables.find(name);
		return found == variables.end() ? nullptr : found->second.c_str();
	};
}

}  // namespace

int main() {
	const auto home = with({{"HOME", "/home/p"}});
	check(user::cacheDirectory(home) == "/home/p/.cache/pokemon-platinum-pc", "cache below HOME");
	check(user::dataDirectory(home) == "/home/p/.local/share/pokemon-platinum-pc", "data below HOME");
	check(user::configDirectory(home) == "/home/p/.config/pokemon-platinum-pc", "config below HOME");

	const auto xdg = with({{"HOME", "/home/p"}, {"XDG_CACHE_HOME", "/c"}, {"XDG_DATA_HOME", "/d"}, {"XDG_CONFIG_HOME", "/e"}});
	check(user::cacheDirectory(xdg) == "/c/pokemon-platinum-pc", "XDG_CACHE_HOME first");
	check(user::dataDirectory(xdg) == "/d/pokemon-platinum-pc", "XDG_DATA_HOME first");
	check(user::configDirectory(xdg) == "/e/pokemon-platinum-pc", "XDG_CONFIG_HOME first");

	// A relative path is not to be used, by the rules: the next choice is taken.
	const auto relative = with({{"HOME", "/home/p"}, {"XDG_CACHE_HOME", "c"}});
	check(user::cacheDirectory(relative) == "/home/p/.cache/pokemon-platinum-pc", "a relative XDG_CACHE_HOME is passed over");
	check(!user::cacheDirectory(with({{"HOME", "home"}})), "a relative HOME is nothing");
	check(!user::dataDirectory(with({})), "no environment, no folder");
	check(!user::configDirectory(with({{"HOME", ""}})), "an empty HOME is nothing");

	user::processEnvironment()("HOME");  // reads the process's environment without failing
	return failures == 0 ? 0 : 1;
}
