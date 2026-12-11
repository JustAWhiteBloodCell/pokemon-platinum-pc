#pragma once

// The first line of a harness record names its kind and format version (battle_turns.py, battle_doubles.py and
// battle_marsh.py: FORMAT). A replay reads only its own, so another kind of record, or an old one, is refused by
// name rather than misread.

#include <cstdio>
#include <initializer_list>
#include <istream>
#include <string>
#include <string_view>

namespace pt::test {

inline bool recordFormat(std::istream &in, std::string_view want, const char *path) {
	std::string line;
	if (std::getline(in, line) && line == want) {
		return true;
	}
	std::printf("%s is not a record of %s: record it again\n", path, std::string(want).c_str());
	return false;
}

// The same for a replay that reads more than one version: the place in `wants` of the record's, or -1.
inline int recordFormatOf(std::istream &in, std::initializer_list<std::string_view> wants, const char *path) {
	std::string line;
	if (std::getline(in, line)) {
		int at = 0;
		for (std::string_view want : wants) {
			if (line == want) {
				return at;
			}
			++at;
		}
	}
	std::printf("%s is not a record of %s: record it again\n", path, std::string(*wants.begin()).c_str());
	return -1;
}

}  // namespace pt::test
