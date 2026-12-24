#pragma once

#include <cstdint>
#include <vector>

#include "formats/frontier_script.h"
#include "formats/frontier_sets.h"
#include "frontier/animations.h"
#include "frontier/arcade_board.h"
#include "frontier/engine.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "script/state.h"
#include "sim/wild.h"

// What play needs from the ROM to run the Battle Frontier's scenes 708 asks for (frontier-scripts.md).
namespace pt::apps {

struct FrontierData {
	std::vector<formats::frontier::Scene> scenes;      // the scene table's rows
	std::vector<std::vector<std::uint8_t>> files;      // fr_script.narc's members
	frontier::SceneAnimations animations;
	std::array<std::uint16_t, script::kTowerPartners> partnerLooks{};  // 132 0x37 1's
	std::vector<formats::frontier::FacilityTrainer> towerTrainers;     // 132 0x28's
	std::vector<formats::frontier::FacilitySet> towerSets;
	script::ClassLooks classLooks{};  // 132 0x29's and 477 41's
	std::array<std::uint8_t, 8> factoryPoints{};  // 103 35's (frontier-factory.md, 103's cases)
	std::vector<std::array<std::uint8_t, 2>> speciesTypes;  // 103 18's, by species id
	std::vector<std::array<std::uint8_t, 2>> speciesAbilities;  // 197's, by species id
	frontier::ArcadeTables arcadeTables;                        // 195's and 197's
	frontier::Commands commands = frontier::Commands::engine();
};

[[nodiscard]] rom::Result<FrontierData> readFrontierData(const rom::Image &image, const fs::Tree &tree);

// One frame of the scene in `field.frontier`, if there is one: a change of scene 4 asked for starts the scene it
// names at its entry first (a `guess`: nothing but the field's variables and the Factory's work block goes over).
// The scene's effects, particles and music changes are over at once, as play draws none of them (O241).
[[nodiscard]] script::Result<void> stepFrontier(const FrontierData &data, script::ScriptState &field,
												const script::Input &input);

// The scene's box text (frontier::State::text) as the field's message, which play's box prints: its pages turn on a
// press, and its end (script::Input::messageOut) lets the scene go on. Kept in the field's message from the frame the
// scene shows it until the scene closes its box or ends; none when no box text is shown.
[[nodiscard]] std::optional<script::Message> sceneMessage(const frontier::State &scene);
void showSceneText(script::ScriptState &field, std::optional<script::Message> before);

// While the field's message is the scene's text: its word slots (122-127) as the field's buffer kinds and values, which
// the box puts into the text. A link partner's name is empty, as no link is played.
struct SceneWords {
	std::array<script::Text, script::bufferCount> kinds{};
	std::array<std::uint16_t, script::bufferCount> values{};
};
[[nodiscard]] std::optional<SceneWords> sceneWords(const script::ScriptState &field);

// A party member's copy a Frontier facility's battle fights with (frontier-castle.md, The party's copies): above level
// 50 brought to 50 with that level's experience and its stats worked out again, its HP short of the most by as much
// as before (`guess`). Refused: a species or growth rate past the data.
[[nodiscard]] rom::Result<sim::battle::Battler> facilityCopy(sim::battle::Battler b, const sim::battle::Data &data);
// A member a facility built for a foe trainer (script::TowerFoeMon) as a battler at `level`: its moves at their full
// PP, every IV its IVs, its effort values, held item and friendship, the ability by its personality, full HP.
// Refused: a form, a species past the data.
[[nodiscard]] rom::Result<sim::battle::Battler> facilityFoe(const script::TowerFoeMon &mon, std::uint8_t level,
															const sim::battle::Data &data);
// The battle the scene's 135 or 156 asks for (frontier::State::battle) begins, when none is on: the party members it
// names as their copies, with the HP, PP, status and held item the scene kept for them, against its foes
// (sim::wild::beginFacility).
[[nodiscard]] rom::Result<void> beginFrontierBattle(sim::wild::State &wild, const sim::wild::World &world,
													const script::ScriptState &field);
// The facility's battle ended as `last`, and left `fought`: both are kept for the scene, which goes on.
void endFrontierBattle(script::ScriptState &field, sim::wild::Outcome last,
					   frontier::FacilityFought fought);

}  // namespace pt::apps
