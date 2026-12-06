#include "formats/battlescript.h"

#include <algorithm>
#include <string>
#include <utility>

namespace pt::formats::battlescript {

namespace {

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

// Words per command, the command word included: what each command's handler takes from the script
// (battle-scripts.md, Command lengths). Commands that print a message take more by their message's tag.
constexpr std::array<std::uint8_t, commandCount> words{{
	1, 2, 2, 2, 2, 2, 2, 3, 2, 3, 1, 2, 2, 2, 1, 1,  // 0
	1, 1, 3, 3, 1, 3, 4, 2, 4, 2, 2, 2, 2, 1, 2, 3,  // 16
	5, 6, 1, 2, 1, 2, 1, 2, 1, 1, 2, 1, 1, 2, 2, 2,  // 32
	1, 3, 4, 4, 5, 3, 3, 5, 3, 4, 5, 2, 2, 2, 1, 1,  // 48
	2, 2, 3, 3, 1, 3, 4, 3, 2, 2, 2, 2, 2, 2, 5, 6,  // 64
	1, 2, 2, 2, 1, 3, 3, 2, 1, 2, 1, 1, 2, 2, 2, 2,  // 80
	1, 2, 1, 3, 2, 2, 2, 1, 2, 3, 2, 2, 3, 2, 1, 1,  // 96
	2, 2, 2, 1, 4, 1, 1, 1, 1, 2, 5, 2, 1, 1, 2, 3,  // 112
	2, 2, 2, 1, 1, 2, 2, 2, 1, 2, 2, 2, 1, 1, 2, 1,  // 128
	5, 4, 1, 2, 1, 1, 1, 2, 2, 1, 2, 5, 2, 2, 2, 2,  // 144
	3, 5, 4, 1, 1, 3, 5, 3, 3, 2, 1, 1, 2, 3, 2, 2,  // 160
	3, 1, 2, 1, 3, 2, 2, 2, 4, 2, 1, 2, 3, 2, 2, 2,  // 176
	2, 1, 1, 4, 2, 2, 2, 2, 3, 2, 2, 2, 2, 1, 1, 1,  // 192
	2, 3, 3, 2, 2, 2, 2, 2, 3, 2, 2, 3, 4, 2, 1,  // 208
}};

// Commands that print a message: the operand holding the message number (1-based). The tag follows it, then as many
// argument words as the tag takes.
constexpr std::array<std::pair<std::uint8_t, std::uint8_t>, 4> messageCommands{{{18, 1}, {19, 1}, {21, 1}, {22, 2}}};
// Argument words by message tag; a tag past the table takes none.
constexpr std::array<std::uint8_t, 61> messageArguments{{
	0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,  // 0
	2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3,  // 20
	3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4,  // 40
	6,  // 60
}};

// (command, operand): the operand is a jump, in words from the end of the command.
constexpr std::array<std::pair<std::uint8_t, std::uint8_t>, 89> jumps{{
	{32, 4}, {33, 5}, {39, 1}, {46, 1}, {51, 1}, {51, 2}, {51, 3}, {55, 4}, {59, 1}, {77, 1},
	{78, 4}, {79, 5}, {81, 1}, {82, 1}, {83, 1}, {87, 1}, {89, 1}, {92, 1}, {93, 1}, {94, 1},
	{95, 1}, {97, 1}, {99, 1}, {99, 2}, {100, 1}, {101, 1}, {102, 1}, {104, 1}, {105, 2}, {106, 1},
	{108, 2}, {112, 1}, {113, 1}, {114, 1}, {116, 3}, {121, 1}, {122, 4}, {123, 1}, {126, 1}, {127, 1},
	{127, 2}, {128, 1}, {129, 1}, {130, 1}, {133, 1}, {134, 1}, {135, 1}, {137, 1}, {138, 1}, {139, 1},
	{142, 1}, {144, 4}, {147, 1}, {151, 1}, {152, 1}, {154, 1}, {155, 4}, {156, 1}, {157, 1}, {158, 1},
	{159, 1}, {160, 2}, {161, 4}, {162, 3}, {165, 2}, {166, 4}, {169, 1}, {172, 1}, {173, 1}, {173, 2},
	{174, 1}, {176, 1}, {176, 2}, {178, 1}, {180, 2}, {181, 1}, {182, 1}, {188, 2}, {197, 1}, {200, 2},
	{201, 1}, {203, 1}, {204, 1}, {209, 2}, {210, 2}, {211, 1}, {213, 1}, {217, 1}, {219, 2},
}};

}  // namespace

Result<std::size_t> commandWords(const std::vector<std::uint32_t> &w, std::size_t at) {
	if (at >= w.size()) {
		return fail("battle script: a command past the end");
	}
	const std::uint32_t id = w[at];
	if (id >= commandCount) {
		return fail("battle script: command " + std::to_string(id) + " is past the table");
	}
	std::size_t n = words[id];
	for (const auto &[command, operand] : messageCommands) {
		if (command == id) {
			const std::size_t tagAt = at + operand + 1;
			if (tagAt >= w.size()) {
				return fail("battle script: a message without its tag");
			}
			n += w[tagAt] < messageArguments.size() ? std::size_t{messageArguments[w[tagAt]]} : 0u;
		}
	}
	if (at + n > w.size()) {
		return fail("battle script: command " + std::to_string(id) + " runs past the end");
	}
	return n;
}

std::vector<std::size_t> jumpOperands(std::uint32_t id) {
	std::vector<std::size_t> out;
	for (const auto &[command, operand] : jumps) {
		if (command == id) {
			out.push_back(operand);
		}
	}
	return out;
}

Result<Script> read(Bytes file) {
	if (file.empty() || file.size() % 4 != 0) {
		return fail("battle script: not a whole number of words");
	}
	std::vector<std::uint32_t> w(file.size() / 4);
	for (std::size_t k = 0; k < w.size(); ++k) {
		w[k] = rom::le32(file, 4 * k);
	}
	Script s;
	std::vector<bool> starts(w.size() + 1, false);
	starts[w.size()] = true;
	for (std::size_t at = 0; at < w.size();) {
		auto n = commandWords(w, at);
		if (!n) {
			return std::unexpected(n.error());
		}
		starts[at] = true;
		s.commands.push_back({w[at], at, std::vector<std::uint32_t>(w.begin() + static_cast<std::ptrdiff_t>(at + 1),
			w.begin() + static_cast<std::ptrdiff_t>(at + *n))});
		at += *n;
	}
	for (const Command &c : s.commands) {
		const auto end = static_cast<std::int64_t>(c.at + 1 + c.operands.size());
		for (std::size_t operand : jumpOperands(c.id)) {
			const std::int64_t to = end + static_cast<std::int32_t>(c.operands[operand - 1]);
			if (to < 0 || to > static_cast<std::int64_t>(w.size()) || !starts[static_cast<std::size_t>(to)]) {
				return fail("battle script: command " + std::to_string(c.id) + " at word " + std::to_string(c.at) +
							" jumps between commands");
			}
			s.targets.push_back(static_cast<std::size_t>(to));
		}
	}
	std::sort(s.targets.begin(), s.targets.end());
	s.targets.erase(std::unique(s.targets.begin(), s.targets.end()), s.targets.end());
	return s;
}

}  // namespace pt::formats::battlescript
