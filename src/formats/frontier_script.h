#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <vector>

#include "rom/rom.h"

// The Battle Frontier's own scripts (docs/re/frontier-scripts.md): frontier/script/fr_script.narc, files of entry
// points and commands in a second command set of 204, which script command 708 starts; and the scene table that
// picks a file and a message bank for each scene. Commands are kept as numbers and operand bytes.
namespace pt::formats::frontier {

using rom::Bytes;
using rom::Result;

inline constexpr std::size_t kCommandCount = 204;

// The kinds of operand (frontier-scripts.md, Operands), one letter each as the doc writes them.
enum class Operand : char {
	Half = 'h',      // a u16 as it is
	Word = 'w',      // a u32: command 40's movement list, relative to the command's end
	Byte = 'b',      // a u8 as it is
	Value = 'x',     // a u16: a number below 0x8000, else a variable's content
	Variable = 'v',  // a u16 that names the variable the command writes
	Offset = 'W',    // an s32 relative to the operand's end: a jump target, or a list of records
};

// The operands of command `id`, in order, as their letters; empty for none. Ids past the table give "?".
std::string_view operandKinds(std::uint16_t id);

// Operand bytes of command `id`, or an error for an id past the table.
Result<std::size_t> operandLength(std::uint16_t id);

namespace command {
// Commands that steer the flow (frontier-scripts.md, Flow).
inline constexpr std::uint16_t end = 1;        // stop this script
inline constexpr std::uint16_t close = 2;      // stop and close the Frontier screen
inline constexpr std::uint16_t sceneEnd = 4;   // go to a scene, then stop
inline constexpr std::uint16_t jump = 10;      // W
inline constexpr std::uint16_t jumpIf = 11;    // b W
inline constexpr std::uint16_t call = 12;      // W
inline constexpr std::uint16_t back = 13;      // return from a call
inline constexpr std::uint16_t callIf = 14;    // b W
inline constexpr std::uint16_t move = 40;      // x w: an object walks the movement list at w
}  // namespace command

// Commands whose W names a list of records ended by 0xFD13, not more commands (frontier-scripts.md, Lists).
[[nodiscard]] bool takesList(std::uint16_t id);

struct Command {
	std::uint16_t id = 0;
	std::size_t offset = 0;  // of the command word
	std::size_t length = 0;  // operand bytes
};

struct MovementStep {
	std::uint16_t action = 0, count = 0;
};

struct ScriptFile {
	std::vector<std::size_t> entries;  // offsets of entry 0, 1, ...
	std::size_t headerEnd = 0;
	std::map<std::size_t, Command> commands;                     // every command reached from the entries
	std::set<std::size_t> lists;                                 // where each list a list command names starts
	std::map<std::size_t, std::vector<MovementStep>> movements;  // each list command 40 names, its end left out
};

// Reads a file and walks it from every entry through every jump and call. Refuses an entry or a target outside the
// file, a command id past the table, a command past the end, two commands or a command and a movement list sharing
// bytes, and a movement list without its end.
Result<ScriptFile> readScriptFile(Bytes data);

// A background layer of a scene's room: its screen, tiles and colours, members of frontier_bg.narc.
struct SceneLayer {
	std::uint16_t screen = 0, tiles = 0, colors = 0;
	bool operator==(const SceneLayer &) const = default;
};
inline constexpr std::size_t kSceneLayers = 2;

// One row of the scene table (frontier-scripts.md, Scenes): the script file (member of fr_script.narc) and the message
// bank (member of pl_msg.narc) of scene K, which 708 names, and its room's layers; a second layer is absent when its
// screen is 0xFFFF.
struct Scene {
	std::uint16_t file = 0, messages = 0;
	std::array<std::optional<SceneLayer>, kSceneLayers> layers{};
	bool cameraScrolls = false;  // +0x22 1: the first layer's scroll is the camera's point
	bool backFollows = false;    // +0x23 1: the second layer's too
};

inline constexpr std::size_t kSceneCount = 17;
inline constexpr std::size_t kSceneStride = 0x28;

// Row `scene` of the table's bytes; refused past the table or the bytes.
Result<Scene> sceneAt(Bytes table, std::uint8_t scene);

}  // namespace pt::formats::frontier
