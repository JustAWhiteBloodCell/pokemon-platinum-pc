#include "formats/gamescript.h"

#include <algorithm>
#include <format>

namespace pt::formats {
namespace {

using rom::fits;
using rom::le16;
using rom::le32;

constexpr std::uint16_t entryEnd = 0xFD13;
constexpr std::uint16_t movementEnd = 0xFE;

// Operand bytes of each command, read off the code that runs it and confirmed by walking every script of the ROM
// (game-scripts.md). For a command with a mode the value here is its length for a mode outside its table. The
// checker compares this table with the code.
constexpr std::array<std::uint8_t, command::count> commandLengths{{
	0, 0, 0, 4, 2, 5, 5, 5, 5, 2, 8, 2, 2, 5, 5, 5, 8, 4, 4, 2,  // 0-19
	2, 0, 4, 5, 5, 5, 4, 0, 5, 5, 2, 2, 2, 4, 2, 2, 2, 2, 4, 4,  // 20-39
	4, 4, 4, 1, 1, 2, 2, 1, 0, 0, 0, 0, 0, 0, 6, 3, 1, 0, 3, 2,  // 40-59
	0, 6, 2, 0, 6, 6, 2, 0, 6, 6, 6, 0, 1, 2, 2, 2, 4, 0, 2, 0,  // 60-79
	2, 2, 0, 2, 4, 2, 2, 2, 1, 2, 2, 0, 0, 0, 6, 0, 0, 0, 2, 2,  // 80-99
	2, 2, 4, 0, 0, 4, 6, 6, 3, 4, 0, 4, 4, 6, 4, 0, 0, 4, 0, 0,  // 100-119
	2, 2, 2, 6, 6, 6, 6, 4, 4, 0, 0, 6, 6, 6, 6, 6, 6, 6, 6, 6,  // 120-139
	6, 6, 6, 6, 6, 6, 6, 4, 4, 4, 8, 4, 6, 6, 4, 4, 0, 0, 0, 0,  // 140-159
	0, 0, 0, 0, 2, 0, 6, 4, 4, 0, 0, 1, 0, 0, 0, 0, 0, 0, 4, 2,  // 160-179
	0, 0, 2, 4, 2, 4, 2, 4, 8, 0, 10, 2, 2, 2, 6, 0, 0, 2, 0, 2,  // 180-199
	1, 1, 2, 2, 0, 1, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3, 3, 1, 6, 1,  // 200-219
	1, 1, 2, 3, 3, 3, 3, 4, 2, 4, 4, 6, 6, 2, 2, 0, 2, 2, 2, 0,  // 220-239
	0, 4, 8, 8, 2, 2, 0, 0, 2, 2, 8, 2, 4, 4, 4, 4, 0, 0, 2, 2,  // 240-259
	2, 2, 2, 2, 2, 2, 4, 4, 2, 2, 2, 2, 8, 2, 0, 0, 0, 2, 0, 0,  // 260-279
	0, 2, 4, 10, 2, 6, 2, 2, 2, 2, 0, 3, 4, 2, 0, 0, 2, 0, 0, 0,  // 280-299
	2, 2, 4, 4, 2, 0, 2, 2, 4, 2, 0, 2, 2, 2, 0, 0, 2, 0, 0, 4,  // 300-319
	2, 2, 0, 4, 2, 2, 4, 2, 2, 2, 2, 0, 2, 2, 0, 0, 0, 0, 2, 0,  // 320-339
	0, 4, 2, 2, 0, 2, 0, 4, 2, 2, 2, 0, 2, 0, 0, 2, 0, 0, 2, 0,  // 340-359
	9, 1, 1, 1, 1, 0, 2, 0, 0, 0, 0, 0, 0, 1, 1, 2, 1, 2, 4, 5,  // 360-379
	3, 2, 2, 2, 2, 2, 2, 2, 2, 0, 6, 10, 4, 4, 6, 6, 4, 0, 0, 2,  // 380-399
	2, 0, 0, 2, 8, 4, 2, 2, 4, 4, 2, 4, 2, 2, 4, 2, 0, 3, 3, 2,  // 400-419
	4, 2, 0, 0, 0, 0, 4, 4, 0, 2, 4, 6, 2, 2, 2, 0, 2, 2, 2, 4,  // 420-439
	4, 4, 4, 4, 8, 2, 2, 2, 4, 4, 2, 6, 6, 0, 2, 2, 4, 4, 6, 5,  // 440-459
	0, 10, 0, 1, 1, 1, 4, 6, 6, 2, 4, 2, 2, 4, 0, 4, 0, 6, 8, 2,  // 460-479
	2, 6, 4, 4, 2, 2, 6, 7, 2, 2, 0, 0, 0, 2, 4, 2, 2, 2, 0, 0,  // 480-499
	4, 6, 4, 4, 0, 2, 4, 4, 8, 8, 1, 6, 2, 2, 1, 10, 0, 0, 0, 2,  // 500-519
	4, 0, 2, 0, 0, 3, 0, 4, 4, 1, 4, 4, 2, 0, 2, 4, 2, 2, 2, 0,  // 520-539
	1, 2, 0, 4, 0, 2, 0, 2, 4, 2, 1, 2, 2, 2, 0, 0, 0, 3, 4, 2,  // 540-559
	6, 4, 3, 4, 2, 2, 2, 2, 4, 2, 6, 2, 4, 8, 2, 0, 0, 0, 0, 6,  // 560-579
	8, 4, 2, 2, 6, 10, 2, 1, 1, 1, 2, 8, 0, 3, 2, 2, 2, 0, 4, 0,  // 580-599
	0, 0, 2, 0, 0, 2, 0, 0, 2, 3, 4, 2, 2, 0, 0, 2, 2, 10, 6, 2,  // 600-619
	2, 2, 2, 0, 3, 2, 1, 3, 6, 2, 4, 2, 4, 4, 0, 0, 2, 4, 2, 2,  // 620-639
	5, 6, 2, 4, 2, 4, 2, 2, 2, 14, 2, 3, 2, 0, 2, 2, 2, 4, 3, 2,  // 640-659
	2, 0, 0, 2, 2, 2, 4, 8, 4, 4, 4, 2, 6, 6, 2, 2, 2, 0, 6, 4,  // 660-679
	2, 4, 10, 2, 0, 4, 4, 2, 0, 0, 0, 3, 0, 6, 3, 2, 2, 0, 2, 0,  // 680-699
	2, 4, 2, 0, 2, 0, 0, 1, 1, 4, 0, 2, 6, 0, 0, 4, 6, 0, 0, 4,  // 700-719
	4, 2, 6, 6, 6, 2, 0, 2, 1, 6, 6, 6, 2, 4, 10, 2, 4, 4, 0, 0,  // 720-739
	6, 6, 6, 4, 2, 6, 4, 2, 6, 0, 8, 3, 0, 4, 0, 3, 8, 7, 6, 2,  // 740-759
	0, 2, 2, 0, 2, 3, 4, 4, 0, 6, 10, 4, 8, 4, 4, 2, 4, 0, 2, 0,  // 760-779
	0, 2, 2, 4, 0, 2, 2, 2, 2, 2, 0, 6, 4, 4, 2, 2, 4, 2, 4, 0,  // 780-799
	0, 2, 0, 2, 8, 2, 2, 2, 2, 8, 2, 2, 8, 0, 0, 4, 0, 0, 0, 2,  // 800-819
	4, 6, 2, 4, 0, 0, 1, 1, 3, 3, 3, 3, 3, 6, 1, 3, 3, 3, 1, 2,  // 820-839
}};

// Commands whose length depends on their first operand, a mode of `modeBytes` bytes. Lengths include the mode.
struct Modal {
	std::uint16_t id;
	std::size_t modeBytes;
	std::size_t otherwise;
	std::array<std::int8_t, 9> byMode;  // -1 past the table
};

constexpr Modal modal[] = {
	{463, 1, 1, {{1, 1, 3, -1, -1, -1, -1, -1, -1}}},
	{464, 1, 1, {{1, 1, 3, -1, -1, -1, -1, -1, -1}}},
	{465, 1, 1, {{1, 1, 3, -1, -1, -1, -1, -1, -1}}},
	{541, 2, 2, {{6, 6, 6, 6, 4, 4, 2, -1, -1}}},
	{565, 2, 2, {{4, 8, 2, 8, 6, 8, 4, -1, -1}}},
	{567, 2, 2, {{8, 8, -1, -1, -1, -1, -1, -1, -1}}},
	{574, 2, 2, {{2, 4, 4, 4, 2, 6, 6, 2, 2}}},
	{636, 2, 2, {{4, 4, 4, -1, -1, -1, -1, -1, -1}}},
};

// Script numbers from `first` up live in `file`, with `messages`, as entry number - first. Highest first.
struct Range {
	std::uint16_t first, file, messages;
};

constexpr std::array<Range, 30> numberRanges{{
	{10490, 499, 541},
	{10450, 500, 16},
	{10400, 400, 203},
	{10300, 1051, 552},
	{10200, 407, 379},
	{10150, 1116, 621},
	{10100, 1115, 622},
	{10000, 409, 381},
	{9950, 411, 383},
	{9900, 397, 213},
	{9800, 212, 217},
	{9700, 422, 429},
	{9600, 412, 213},
	{9500, 501, 547},
	{9400, 426, 432},
	{9300, 406, 374},
	{9200, 423, 430},
	{9100, 0, 11},
	{9000, 213, 221},
	{8970, 425, 7},
	{8950, 498, 539},
	{8900, 424, 431},
	{8800, 497, 538},
	{8000, 408, 380},
	{7000, 404, 369},
	{5000, 1114, 213},
	{3000, 1114, 213},
	{2800, 413, 397},
	{2500, 1, 17},
	{2000, 211, 213},
}};

std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{std::move(message)}); }

}  // namespace

Result<std::size_t> operandLength(Bytes data, std::size_t at) {
	if (!fits(data, at, 2))
		return fail(std::format("script: a command at {:#x} past the end", at));
	std::uint16_t id = le16(data, at);
	if (id >= command::count)
		return fail(std::format("script: command {} at {:#x} past the command table", id, at));
	for (const Modal &m : modal) {
		if (m.id != id)
			continue;
		if (!fits(data, at + 2, m.modeBytes))
			return fail(std::format("script: command {} at {:#x} has no mode", id, at));
		std::size_t mode = m.modeBytes == 1 ? data[at + 2] : le16(data, at + 2);
		if (mode < m.byMode.size() && m.byMode[mode] >= 0)
			return static_cast<std::size_t>(m.byMode[mode]);
		return m.otherwise;
	}
	return commandLengths[id];
}

Result<ScriptFile> readScriptFile(Bytes data) {
	ScriptFile file;
	std::size_t at = 0;
	// Entries until FD13, or until the table reaches the first script.
	while (fits(data, at, 2) && le16(data, at) != entryEnd) {
		if (!fits(data, at, 4))
			return fail("script: entry table past the end");
		auto rel = static_cast<std::int32_t>(le32(data, at));
		std::int64_t target = static_cast<std::int64_t>(at) + 4 + rel;
		if (target < 0 || target >= static_cast<std::int64_t>(data.size()))
			return fail(std::format("script: entry {} outside the file", file.entries.size()));
		file.entries.push_back(static_cast<std::size_t>(target));
		at += 4;
		if (at >= *std::ranges::min_element(file.entries))
			break;
	}
	if (file.entries.empty())
		return fail("script: no entries");
	file.headerEnd = fits(data, at, 2) && le16(data, at) == entryEnd ? at + 2 : at;

	std::vector<std::uint8_t> owner(data.size(), 0);  // 1 header, 2 command, 3 movement list
	std::fill_n(owner.begin(), file.headerEnd, std::uint8_t{1});
	auto claim = [&](std::size_t from, std::size_t to, std::uint8_t what) -> Result<void> {
		for (std::size_t k = from; k < to; ++k) {
			if (owner[k] != 0)
				return fail(std::format("script: bytes at {:#x} belong to two things", k));
			owner[k] = what;
		}
		return {};
	};
	std::vector<std::size_t> todo(file.entries.begin(), file.entries.end());
	std::set<std::size_t> lists;
	while (!todo.empty()) {
		std::size_t o = todo.back();
		todo.pop_back();
		while (!file.commands.contains(o)) {
			if (o < file.headerEnd || !fits(data, o, 2))
				return fail(std::format("script: a jump or entry to {:#x}, outside the commands", o));
			auto n = operandLength(data, o);
			if (!n)
				return std::unexpected(n.error());
			if (!fits(data, o + 2, *n))
				return fail(std::format("script: command at {:#x} runs past the end", o));
			Command c{le16(data, o), o, *n};
			if (auto r = claim(o, o + 2 + *n, 2); !r)
				return std::unexpected(r.error());
			file.commands.emplace(o, c);
			bool branches = c.id == command::jump || c.id == command::jumpIf || c.id == command::call ||
			                c.id == command::callIf || c.id == command::start || c.id == command::move;
			if (branches) {
				if (*n < 4)
					return fail("script: a branching command without its target");
				std::int64_t t = static_cast<std::int64_t>(o + 2 + *n) +
				                 static_cast<std::int32_t>(le32(data, o + 2 + *n - 4));
				if (t < 0 || t >= static_cast<std::int64_t>(data.size()))
					return fail(std::format("script: command at {:#x} points outside the file", o));
				(c.id == command::move ? lists.insert(static_cast<std::size_t>(t)), void()
				                       : todo.push_back(static_cast<std::size_t>(t)));
			}
			if (c.id == command::end || c.id == command::back || c.id == command::jump)
				break;
			o += 2 + *n;
		}
	}
	for (std::size_t s : lists) {
		std::vector<MovementStep> steps;
		std::size_t o = s;
		while (true) {
			if (!fits(data, o, 4))
				return fail(std::format("script: movement list at {:#x} has no end", s));
			MovementStep step{le16(data, o), le16(data, o + 2)};
			if (auto r = claim(o, o + 4, 3); !r)
				return std::unexpected(r.error());
			o += 4;
			if (step.action == movementEnd)
				break;
			steps.push_back(step);
		}
		file.movements.emplace(s, std::move(steps));
	}
	return file;
}

Result<LevelScripts> readLevelScripts(Bytes data) {
	LevelScripts out;
	std::size_t at = 0;
	std::size_t tableAt = 0;
	bool hasTable = false;
	while (true) {
		if (!fits(data, at, 1))
			return fail("level scripts: no end of the entries");
		std::uint8_t type = data[at];
		if (type == 0) {
			++at;
			break;
		}
		if (type > 4 || !fits(data, at, 5))
			return fail(std::format("level scripts: entry {} of type {} or past the end", out.entries.size(), type));
		LevelScripts::Entry e{type, le32(data, at + 1)};
		at += 5;
		if (type == 1) {
			if (hasTable)
				return fail("level scripts: two type 1 entries");
			hasTable = true;
			tableAt = at + e.value;
			if (tableAt < at)
				return fail("level scripts: table offset wraps");
		}
		out.entries.push_back(e);
	}
	std::size_t used = at;
	if (hasTable) {
		std::size_t t = tableAt;
		while (true) {
			if (!fits(data, t, 2))
				return fail("level scripts: table past the end");
			if (le16(data, t) == 0) {
				t += 2;
				break;
			}
			if (!fits(data, t, 6))
				return fail("level scripts: table row past the end");
			out.rows.push_back({le16(data, t), le16(data, t + 2), le16(data, t + 4)});
			t += 6;
		}
		if (tableAt < at)
			return fail("level scripts: table inside the entries");
		used = std::max(used, t);
	}
	for (std::size_t k = used; k < data.size(); ++k)
		if (data[k] != 0)
			return fail("level scripts: bytes after the tables");
	return out;
}

Result<std::optional<std::uint16_t>> trainerLine(Bytes offsets, Bytes pairs, std::uint16_t trainer, std::uint16_t kind) {
	const std::size_t at = 2 * static_cast<std::size_t>(trainer);
	if (!rom::fits(offsets, at, 2)) {
		return std::unexpected(Error{std::format("trainer {} is past the trainer message offsets", trainer)});
	}
	const std::size_t start = rom::le16(offsets, at);
	if (start % 4 != 0) {
		return std::unexpected(Error{std::format("trainer {}'s message offset {:#x} is not a pair's", trainer, start)});
	}
	for (std::size_t p = start; rom::fits(pairs, p, 4); p += 4) {
		if (rom::le16(pairs, p) != trainer) {
			break;
		}
		if (rom::le16(pairs, p + 2) == kind) {
			return static_cast<std::uint16_t>(p / 4);
		}
	}
	return std::optional<std::uint16_t>{};
}

ScriptRef resolveScript(std::uint16_t number, std::uint16_t zoneFile, std::uint16_t zoneMessages) {
	for (const Range &r : numberRanges)
		if (number >= r.first)
			return {r.file, r.messages, static_cast<std::uint16_t>(number - r.first)};
	if (number >= 1)
		return {zoneFile, zoneMessages, static_cast<std::uint16_t>(number - 1)};
	return {402, 355, 0};  // number 0: the code's fallback (game-scripts.md)
}

}  // namespace pt::formats
