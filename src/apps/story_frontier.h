#pragma once

#include <cstdint>
#include <set>
#include <string>

#include "frontier/engine.h"
#include "fs/tree.h"
#include "rom/rom.h"

// pt_story's walk of the Battle Frontier's scenes (docs/re/frontier-scripts.md).
namespace pt::story {

// Every command of scene K's file, walked from each entry, that the Frontier engine has no meaning for, and the same
// for each scene its 4s go on to. Play does not change scenes yet, so each 4 is listed too. `scenes` is the scene
// table, or why it could not be read.
std::set<std::string> frontierRefusals(std::uint8_t scene, const rom::Result<rom::Bytes> &scenes, const fs::Tree &tree,
									   const frontier::Commands &commands);

}  // namespace pt::story
