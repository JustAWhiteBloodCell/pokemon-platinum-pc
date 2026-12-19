#include "apps/story_frontier.h"

#include <format>

#include "formats/frontier_script.h"
#include "frontier/commands.h"
#include "frontier/state.h"
#include "script/tower.h"

namespace pt::story {

namespace {

void walk(std::uint8_t k, const rom::Result<rom::Bytes> &scenes, const fs::Tree &tree,
		  const frontier::Commands &commands, std::set<std::uint8_t> &walked, std::set<std::string> &out) {
	if (!walked.insert(k).second) {
		return;
	}
	auto row = scenes ? formats::frontier::sceneAt(*scenes, k) : std::unexpected(scenes.error());
	auto bytes = row ? tree.member("frontier/script/fr_script.narc", row->file) : std::unexpected(row.error());
	auto file = bytes ? formats::frontier::readScriptFile(*bytes) : std::unexpected(bytes.error());
	if (!file) {
		out.insert(std::format("Battle Frontier scene {} that does not read", k));
		return;
	}
	for (const auto &[at, c] : file->commands) {
		if (commands.find(c.id) == nullptr) {
			out.insert(std::format("frontier command {}", c.id));
		}
		constexpr std::uint16_t kTowerScene = 132;
		if (c.id == kTowerScene && c.length >= 2 && !script::towerSceneCaseMade(rom::le16(*bytes, at + 2))) {
			out.insert(std::format("frontier command 132 case {:#x}", rom::le16(*bytes, at + 2)));
		}
		if (c.id != frontier::command::kChangeScene || c.length < 2) {
			continue;
		}
		const std::uint16_t next = rom::le16(*bytes, at + 2);
		if (next >= frontier::kFirstLocal || next >= formats::frontier::kSceneCount) {
			out.insert(std::format("frontier scene {} going on to a scene it names by a variable", k));
			continue;
		}
		walk(static_cast<std::uint8_t>(next), scenes, tree, commands, walked, out);
	}
}

}  // namespace

std::set<std::string> frontierRefusals(std::uint8_t scene, const rom::Result<rom::Bytes> &scenes, const fs::Tree &tree,
									   const frontier::Commands &commands) {
	std::set<std::uint8_t> walked;
	std::set<std::string> out;
	walk(scene, scenes, tree, commands, walked, out);
	return out;
}

}  // namespace pt::story
