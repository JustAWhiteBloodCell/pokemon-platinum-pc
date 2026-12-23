#include "formats/frontier_script.h"

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <utility>

#include "rom/bytes.h"

namespace pt::formats::frontier {
namespace {

using rom::Error;
using rom::fits;
using rom::le16;
using rom::le32;

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

constexpr std::uint16_t kEntryEnd = 0xFD13;
constexpr std::uint16_t kMovementEnd = 0xFD13;
constexpr std::size_t kEntryBytes = 4, kCommandBytes = 2, kStepBytes = 4;
// Scene row fields (frontier-scripts.md, Scenes).
constexpr std::size_t kSceneFile = 0x0C, kSceneMessages = 0x0E;
constexpr std::array<std::size_t, kSceneLayers> kSceneLayerAt{0x16, 0x1C};  // screen, tiles, colours: u16 each
constexpr std::uint16_t kNoLayer = 0xFFFF;
constexpr std::size_t kSceneCameraScrolls = 0x22, kSceneBackFollows = 0x23;

// Each command's operands (frontier-scripts.md, Operands), from the explainer's reading of the 204 handlers and
// confirmed by tools/re/check_frontier_scripts.py's walk of every file.
constexpr std::array<std::string_view, kCommandCount> kOperands{{
	"", "", "", "x", "xx", "hh", "vh", "vv", "vx", "vx",                      // 0-9
	"W", "bW", "W", "", "bW", "h", "h", "h", "", "hhhh",                       // 10-19
	"", "bbbbh", "bbbbh", "hh", "hhh", "", "bbbbh", "bbbbh", "hhh", "",       // 20-29
	"", "hb", "xh", "xx", "W", "x", "W", "x", "xb", "",                        // 30-39
	"xw", "", "W", "x", "W", "x", "xb", "x", "xx", "xx",                       // 40-49
	"x", "x", "", "x", "", "", "vx", "", "", "x",                              // 50-59
	"v", "hx", "hv", "x", "v", "xxx", "x", "xx", "", "xxxhhh",                 // 60-69
	"h", "h", "h", "hx", "h", "v", "xxxx", "", "xxxxxx", "",                   // 70-79
	"", "", "", "x", "xx", "x", "x", "x", "h", "",                             // 80-89
	"h", "h", "xxx", "x", "", "", "", "", "", "",                              // 90-99
	"", "", "", "bbbv", "v", "xxv", "h", "b", "", "hxxv",                      // 100-109
	"", "", "v", "v", "v", "v", "", "v", "v", "",                              // 110-119
	"", "bx", "bx", "b", "b", "bx", "bxhb", "bx", "b", "v",                    // 120-129
	"x", "x", "hxv", "b", "", "", "v", "xxv", "hh", "xxxx",                    // 130-139
	"x", "", "", "", "", "bbbv", "v", "xxv", "h", "b",                         // 140-149
	"h", "xxxxxv", "x", "", "", "", "", "", "", "",                            // 150-159
	"bbbx", "v", "xxv", "h", "", "h", "xv", "xx", "xx", "b",                   // 160-169
	"", "", "xxxv", "h", "xv", "xxv", "vv", "v", "bbbv", "",                   // 170-179
	"v", "", "", "", "xxxxxv", "x", "", "", "", "",                            // 180-189
	"", "bxxv", "v", "xxv", "h", "", "b", "", "xxx", "",                       // 190-199
	"x", "x", "b", "b",                                                        // 200-203
}};

constexpr std::size_t operandBytes(Operand kind) {
	switch (kind) {
	case Operand::Byte:
		return 1;
	case Operand::Half:
	case Operand::Value:
	case Operand::Variable:
		return 2;
	case Operand::Word:
	case Operand::Offset:
		return 4;
	}
	return 0;
}

// The commands whose W is a list of records (frontier-scripts.md, Lists).
constexpr std::array kListCommands{std::uint16_t{34}, std::uint16_t{36}, std::uint16_t{42}, std::uint16_t{44}};

bool ends(std::uint16_t id) {
	return id == command::end || id == command::close || id == command::sceneEnd || id == command::jump ||
	       id == command::back;
}

Result<std::size_t> relative(Bytes data, std::size_t from, std::int32_t offset, std::size_t at) {
	const auto target = static_cast<std::int64_t>(from) + offset;
	if (target < 0 || target >= static_cast<std::int64_t>(data.size())) {
		return fail(std::format("frontier script: command at {:#x} points outside the file", at));
	}
	return static_cast<std::size_t>(target);
}

}  // namespace

std::string_view operandKinds(std::uint16_t id) {
	return id < kCommandCount ? kOperands[id] : std::string_view{"?"};
}

Result<std::size_t> operandLength(std::uint16_t id) {
	if (id >= kCommandCount) {
		return fail(std::format("frontier script: command {} past the table of {}", id, kCommandCount));
	}
	std::size_t n = 0;
	for (char c : kOperands[id]) {
		n += operandBytes(static_cast<Operand>(c));
	}
	return n;
}

bool takesList(std::uint16_t id) {
	return std::ranges::find(kListCommands, id) != kListCommands.end();
}

Result<ScriptFile> readScriptFile(Bytes data) {
	ScriptFile file;
	std::size_t at = 0;
	while (fits(data, at, kCommandBytes) && le16(data, at) != kEntryEnd) {
		if (!fits(data, at, kEntryBytes)) {
			return fail("frontier script: entry table past the end");
		}
		auto target = relative(data, at + kEntryBytes, static_cast<std::int32_t>(le32(data, at)), at);
		if (!target) {
			return fail(std::format("frontier script: entry {} outside the file", file.entries.size()));
		}
		file.entries.push_back(*target);
		at += kEntryBytes;
	}
	if (!fits(data, at, kCommandBytes)) {
		return fail("frontier script: entry table without its end");
	}
	if (file.entries.empty()) {
		return fail("frontier script: no entries");
	}
	file.headerEnd = at + kCommandBytes;

	enum Owner : std::uint8_t { Free, Header, Code, Movement };
	std::vector<std::uint8_t> owner(data.size(), Free);
	std::fill_n(owner.begin(), file.headerEnd, std::uint8_t{Header});
	auto claim = [&](std::size_t from, std::size_t to, Owner what) -> Result<void> {
		for (std::size_t k = from; k < to; ++k) {
			if (owner[k] != Free) {
				return fail(std::format("frontier script: bytes at {:#x} belong to two things", k));
			}
			owner[k] = what;
		}
		return {};
	};
	std::vector<std::size_t> todo(file.entries.begin(), file.entries.end());
	std::set<std::size_t> movements;
	while (!todo.empty()) {
		std::size_t o = todo.back();
		todo.pop_back();
		while (!file.commands.contains(o)) {
			if (o < file.headerEnd || !fits(data, o, kCommandBytes)) {
				return fail(std::format("frontier script: a jump or entry to {:#x}, outside the commands", o));
			}
			const std::uint16_t id = le16(data, o);
			auto n = operandLength(id);
			if (!n) {
				return fail(std::format("frontier script: command {} at {:#x} past the table", id, o));
			}
			const std::size_t next = o + kCommandBytes + *n;
			if (!fits(data, o, kCommandBytes + *n)) {
				return fail(std::format("frontier script: command at {:#x} runs past the end", o));
			}
			if (auto r = claim(o, next, Code); !r) {
				return std::unexpected(r.error());
			}
			file.commands.emplace(o, Command{id, o, *n});
			std::size_t operand = o + kCommandBytes;
			for (char c : kOperands[id]) {
				const auto kind = static_cast<Operand>(c);
				const std::size_t bytes = operandBytes(kind);
				operand += bytes;
				if (kind == Operand::Offset) {
					auto t = relative(data, operand, static_cast<std::int32_t>(le32(data, operand - bytes)), o);
					if (!t) {
						return std::unexpected(t.error());
					}
					(takesList(id) ? file.lists.insert(*t), void() : todo.push_back(*t));
				} else if (kind == Operand::Word && id == command::move) {
					auto t = relative(data, next, static_cast<std::int32_t>(le32(data, operand - bytes)), o);
					if (!t) {
						return std::unexpected(t.error());
					}
					movements.insert(*t);
				}
			}
			if (ends(id)) {
				break;
			}
			o = next;
		}
	}
	for (std::size_t s : movements) {
		std::vector<MovementStep> steps;
		std::size_t o = s;
		while (true) {
			if (!fits(data, o, kCommandBytes)) {
				return fail(std::format("frontier script: movement list at {:#x} has no end", s));
			}
			if (le16(data, o) == kMovementEnd) {
				if (auto r = claim(o, o + kCommandBytes, Movement); !r) {
					return std::unexpected(r.error());
				}
				break;
			}
			if (!fits(data, o, kStepBytes)) {
				return fail(std::format("frontier script: movement list at {:#x} has no end", s));
			}
			if (auto r = claim(o, o + kStepBytes, Movement); !r) {
				return std::unexpected(r.error());
			}
			steps.push_back({le16(data, o), le16(data, o + 2)});
			o += kStepBytes;
		}
		file.movements.emplace(s, std::move(steps));
	}
	return file;
}

Result<Scene> sceneAt(Bytes table, std::uint8_t scene) {
	if (scene >= kSceneCount) {
		return fail(std::format("frontier scene {} past the table of {}", scene, kSceneCount));
	}
	const std::size_t row = scene * kSceneStride;
	if (!fits(table, row, kSceneStride)) {
		return fail(std::format("frontier scene {}: the table is short", scene));
	}
	Scene out{le16(table, row + kSceneFile), le16(table, row + kSceneMessages)};
	for (std::size_t n = 0; n < kSceneLayers; ++n) {
		const std::size_t at = row + kSceneLayerAt[n];
		if (le16(table, at) != kNoLayer) {
			out.layers[n] = SceneLayer{le16(table, at), le16(table, at + 2), le16(table, at + 4)};
		}
	}
	out.cameraScrolls = table[row + kSceneCameraScrolls] == 1;
	out.backFollows = table[row + kSceneBackFollows] == 1;
	return out;
}

}  // namespace pt::formats::frontier
