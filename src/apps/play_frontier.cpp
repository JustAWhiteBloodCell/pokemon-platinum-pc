#include "apps/play_frontier.h"

#include <format>

#include "formats/species.h"

namespace pt::apps {

namespace {

constexpr rom::CodeTable kSceneTable{104, 0x116B4};  // frontier-scripts.md, Scenes
constexpr const char *kScriptArchive = "frontier/script/fr_script.narc";
constexpr rom::CodeTable kPartnerLooks{104, 0x11FB4};  // frontier-scripts.md, The Battle Tower's 132
constexpr rom::CodeTable kClassLooks{104, 0x115B8};
constexpr rom::CodeTable kFactoryPoints{104, 0x11D54};  // frontier-factory.md, 103's cases
constexpr const char *kPersonal = "poketool/personal/pl_personal.narc", *kItems = "itemtool/itemdata/pl_item_data.narc";
constexpr const char *kTowerTrainers = "battle/b_pl_tower/pl_btdtr.narc", *kTowerSets = "battle/b_pl_tower/pl_btdpm.narc";

// Every member of `archive`, read by `read`.
template <typename T, typename Read>
rom::Result<std::vector<T>> readAll(const fs::Tree &tree, const char *archive, Read read) {
	auto members = tree.archive(archive);
	if (!members) {
		return std::unexpected(members.error());
	}
	std::vector<T> out;
	for (std::size_t i = 0; i < members->size(); ++i) {
		auto bytes = tree.member(archive, i);
		auto item = bytes ? read(*bytes) : std::unexpected(bytes.error());
		if (!item) {
			return std::unexpected(rom::Error{std::format("{} member {}: {}", archive, i, item.error().message)});
		}
		out.push_back(std::move(*item));
	}
	return out;
}

script::Result<rom::Bytes> fileOf(const FrontierData &data, std::uint16_t file) {
	if (file >= data.files.size()) {
		return std::unexpected(script::Error{std::format("no Battle Frontier script file {}", file)});
	}
	return rom::Bytes(data.files[file]);
}

}  // namespace

rom::Result<FrontierData> readFrontierData(const rom::Image &image, const fs::Tree &tree) {
	FrontierData out;
	auto table = rom::codeAt(image, kSceneTable, formats::frontier::kSceneCount * formats::frontier::kSceneStride);
	if (!table) {
		return std::unexpected(rom::Error{"the Battle Frontier's scene table: " + table.error().message});
	}
	for (std::size_t k = 0; k < formats::frontier::kSceneCount; ++k) {
		auto row = formats::frontier::sceneAt(*table, static_cast<std::uint8_t>(k));
		if (!row) {
			return std::unexpected(row.error());
		}
		out.scenes.push_back(*row);
	}
	auto archive = tree.archive(kScriptArchive);
	if (!archive) {
		return std::unexpected(archive.error());
	}
	for (std::size_t i = 0; i < archive->size(); ++i) {
		auto file = tree.member(kScriptArchive, i);
		if (!file) {
			return std::unexpected(file.error());
		}
		out.files.push_back(std::move(*file));
	}
	auto looks = rom::codeAt(image, kPartnerLooks, 2 * out.partnerLooks.size());
	if (!looks) {
		return std::unexpected(rom::Error{"the Tower partners' looks: " + looks.error().message});
	}
	for (std::size_t i = 0; i < out.partnerLooks.size(); ++i) {
		out.partnerLooks[i] = rom::le16(*looks, 2 * i);
	}
	auto classes = rom::codeAt(image, kClassLooks, 4 * out.classLooks.size());
	if (!classes) {
		return std::unexpected(rom::Error{"the trainer classes' looks: " + classes.error().message});
	}
	for (std::size_t i = 0; i < out.classLooks.size(); ++i) {
		out.classLooks[i] = {rom::le16(*classes, 4 * i), rom::le16(*classes, 4 * i + 2)};
	}
	auto trainers = readAll<formats::frontier::FacilityTrainer>(tree, kTowerTrainers,
																 formats::frontier::readFacilityTrainer);
	auto sets = trainers ? readAll<formats::frontier::FacilitySet>(tree, kTowerSets, formats::frontier::readFacilitySet)
						 : std::unexpected(trainers.error());
	if (!sets) {
		return std::unexpected(sets.error());
	}
	auto points = rom::codeAt(image, kFactoryPoints, out.factoryPoints.size());
	if (!points) {
		return std::unexpected(rom::Error{"the Factory's battle points: " + points.error().message});
	}
	std::ranges::copy(*points, out.factoryPoints.begin());
	auto arcade = frontier::readArcadeTables(image);
	if (!arcade) {
		return std::unexpected(arcade.error());
	}
	out.arcadeTables = std::move(*arcade);
	auto items = tree.archive(kItems);
	if (!items) {
		return std::unexpected(items.error());
	}
	auto species = readAll<formats::SpeciesRecord>(tree, kPersonal, [&items](rom::Bytes b) {
		return formats::readSpecies(b, items->size());
	});
	if (!species) {
		return std::unexpected(species.error());
	}
	for (const formats::SpeciesRecord &r : *species) {
		out.speciesTypes.push_back(r.types);
		out.speciesAbilities.push_back(r.abilities);
	}
	out.towerTrainers = std::move(*trainers);
	out.towerSets = std::move(*sets);
	auto animations = frontier::readSceneAnimations(image, tree);
	if (!animations) {
		return std::unexpected(animations.error());
	}
	out.animations = std::move(*animations);
	return out;
}

script::Result<void> stepFrontier(const FrontierData &data, script::ScriptState &field, const script::Input &input) {
	if (!field.frontier) {
		return {};
	}
	if (const auto request = field.frontier->request; request && field.frontier->contexts.empty()) {
		if (request->scene >= data.scenes.size()) {
			return std::unexpected(script::Error{std::format("no Battle Frontier scene {}", request->scene)});
		}
		const formats::frontier::Scene &row = data.scenes[request->scene];
		auto file = fileOf(data, row.file);
		if (!file) {
			return std::unexpected(file.error());
		}
		frontier::State next;
		next.scene = request->scene;
		next.file = row.file;
		next.messages = row.messages;
		if (auto started = frontier::start(next, *file, request->entry); !started) {
			return started;
		}
		next.started = true;
		// The Factory's work block is the Frontier's, not the scene's (frontier-factory.md, The work block).
		next.factory = std::move(field.frontier->factory);
		field.frontier = std::move(next);
	}
	auto file = fileOf(data, field.frontier->file);
	if (!file) {
		return std::unexpected(file.error());
	}
	// Play draws none of the scene's effects yet (O241): its effects, particles and music changes are over at once.
	frontier::State &scene = *field.frontier;
	scene.effect.reset();
	for (std::optional<frontier::Particles> &p : scene.particles) {
		if (p) {
			p->emitters.clear();
		}
	}
	scene.musicChanging = false;
	const std::optional<script::Message> before = sceneMessage(scene);
	if (auto stepped = frontier::stepScene(field, data.commands, *file, frontier::kCommandsPerFrame, &input); !stepped) {
		return stepped;
	}
	showSceneText(field, before);
	return {};
}

std::optional<script::Message> sceneMessage(const frontier::State &scene) {
	if (!scene.boxOpen || !scene.text) {
		return std::nullopt;
	}
	script::Message out;
	out.bank = scene.text->bank != 0 ? scene.text->bank : scene.messages;
	out.index = scene.text->entry;
	out.atOnce = scene.text->printing == frontier::Printing::AtOnce;
	return out;
}

void showSceneText(script::ScriptState &field, std::optional<script::Message> before) {
	std::optional<script::Message> now = field.frontier ? sceneMessage(*field.frontier) : std::nullopt;
	if (now) {
		field.message = std::move(now);
	} else if (before && field.message == before) {
		field.message.reset();  // the scene closed its box or ended: the field's own message, if any, stays
	}
}

void giveFrontier(script::Input &input, const formats::Save *save) {
	// A new game's records, and 726's new extra block 1, are all 0 (saves.md, Extra block 1).
	static const formats::Save none;
	const formats::Save &s = save ? *save : none;
	input.towerBest = s.frontier[0];
	input.frontierMarks = s.frontierMarks;
	input.frontierByte = s.frontierByte;
	input.towerPoints = s.towerPoints;
	input.frontierRecords = s.frontier;
	input.castleBits = s.castleBits;
	input.castleVisited = s.castleVisited != 0;
	input.arcadeBits = s.arcadeBits;
	input.hallBits = s.hallBits;
	input.hallCells = &s.hallCells;
	input.towerRoom = s.towerRoom;
	input.towerStored = s.towerStored;
	input.linkKind = s.linkKind;
}

std::optional<SceneWords> sceneWords(const script::ScriptState &field) {
	if (!field.frontier || !field.message || field.message != sceneMessage(*field.frontier)) {
		return std::nullopt;
	}
	SceneWords out;
	for (std::size_t n = 0; n < out.kinds.size() && n < field.frontier->words.size(); ++n) {
		const frontier::Word &w = field.frontier->words[n];
		using enum frontier::WordKind;
		switch (w.kind) {
		case None:
		case PartnerName:
			break;
		case Number:
			out.kinds[n] = script::Text::Number;
			break;
		case PlayerName:
			out.kinds[n] = script::Text::PlayerName;
			break;
		case MoveName:
			out.kinds[n] = script::Text::MoveName;
			break;
		case SpeciesName:
			out.kinds[n] = script::Text::SpeciesName;
			break;
		case Bank624Entry:
			out.kinds[n] = script::Text::Bank624Entry;
			break;
		case ItemName:
			out.kinds[n] = script::Text::ItemName;
			break;
		case FacilityTrainer:
			out.kinds[n] = script::Text::FacilityTrainerName;
			break;
		}
		out.values[n] = w.value;
	}
	return out;
}

}  // namespace pt::apps
