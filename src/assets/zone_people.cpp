#include "assets/zone_people.h"

#include "formats/encounters.h"
#include "formats/model.h"
#include "formats/model_texture.h"

namespace pt::assets {

namespace {

constexpr const char *kCharacters = "data/mmodel/mmodel.narc";
constexpr const char *kEvents = "fielddata/eventdata/zone_event.narc";
constexpr std::uint32_t kEnd = 0xFFFF;
constexpr std::size_t kMostLooks = 4096;  // far past the 440 there are: a table that does not end is refused

std::uint32_t word(rom::Bytes b, std::size_t at) {
	return static_cast<std::uint32_t>(b[at]) | static_cast<std::uint32_t>(b[at + 1]) << 8 |
		   static_cast<std::uint32_t>(b[at + 2]) << 16 | static_cast<std::uint32_t>(b[at + 3]) << 24;
}

std::size_t count(const fs::Tree &tree, const char *path) {
	auto archive = tree.archive(path);
	return archive ? archive->size() : 0;
}

}  // namespace

Result<std::map<std::uint16_t, std::uint32_t>> readLooks(rom::Bytes overlay, std::uint32_t ramAddress, std::size_t members) {
	if (kLookTableAddress < ramAddress || kLookTableAddress - ramAddress >= overlay.size()) {
		return std::unexpected(Error{"the look table lies outside the overlay"});
	}
	std::map<std::uint16_t, std::uint32_t> looks;
	for (std::size_t at = kLookTableAddress - ramAddress, n = 0;; at += 8, ++n) {
		if (at + 8 > overlay.size() || n >= kMostLooks) {
			return std::unexpected(Error{"the look table does not end"});
		}
		const std::uint32_t look = word(overlay, at), member = word(overlay, at + 4);
		if (look == kEnd) {
			break;
		}
		if (look > 0xFFFF || member >= members) {
			return std::unexpected(Error{"look " + std::to_string(look) + " names member " + std::to_string(member) +
										 " of " + std::to_string(members)});
		}
		looks[static_cast<std::uint16_t>(look)] = member;
	}
	if (looks.empty()) {
		return std::unexpected(Error{"the look table is empty"});
	}
	return looks;
}

Result<std::map<std::uint16_t, std::uint32_t>> readLooks(const rom::Image &image, const fs::Tree &tree) {
	for (const rom::Overlay &overlay : image.overlays()) {
		if (overlay.id != kLookOverlay) {
			continue;
		}
		if (overlay.compressed) {
			return std::unexpected(Error{"overlay 5 is compressed: reading it is not supported"});
		}
		auto bytes = image.file(overlay.fileId);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		return readLooks(*bytes, overlay.ramAddress, count(tree, kCharacters));
	}
	return std::unexpected(Error{"no overlay 5"});
}

Result<std::map<std::string, std::uint32_t>> characterModels(const fs::Tree &tree) {
	std::map<std::string, std::uint32_t> out;
	const std::size_t members = count(tree, kCharacters);
	for (std::size_t i = 0; i < members; ++i) {
		auto bytes = tree.member(kCharacters, i);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		if (bytes->size() < 4 || (*bytes)[0] != 'B' || (*bytes)[1] != 'M' || (*bytes)[2] != 'D' || (*bytes)[3] != '0') {
			continue;
		}
		if (auto model = formats::Model::readFile(*bytes)) {
			out.emplace(model->name, static_cast<std::uint32_t>(i));
		}
	}
	return out;
}

Result<Character> loadLook(const fs::Tree &tree, cache::Store *store, std::uint32_t textures,
						   const std::map<std::string, std::uint32_t> &models) {
	auto bytes = tree.member(kCharacters, textures);
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	auto set = formats::TextureSet::readFile(*bytes);
	if (!set) {
		return std::unexpected(Error{"member " + std::to_string(textures) + ": " + set.error().message});
	}
	std::uint32_t model = kBillboardModel;
	if (!set->palettes().empty()) {
		if (const auto named = models.find(set->palettes()[0].name); named != models.end()) {
			model = named->second;
		}
	}
	return loadCharacter(tree, store, textures, model);
}

std::optional<std::uint32_t> boardModel(std::uint16_t look) {
	if (look < kFirstBoardLook || look >= kFirstBoardLook + kBoardLooks) {
		return std::nullopt;
	}
	return kFirstBoardModel + (look - kFirstBoardLook);
}

Result<formats::Events> zoneEvents(const rom::Image &image, const fs::Tree &tree, std::uint16_t zone) {
	const auto &arm9 = image.header().arm9;
	if (static_cast<std::size_t>(arm9.romOffset) + arm9.size > image.bytes().size()) {
		return std::unexpected(Error{"the ARM9 code lies outside the ROM"});
	}
	const formats::ZoneLimits limits{count(tree, "fielddata/areadata/area_data.narc"),
									 count(tree, "fielddata/mapmatrix/map_matrix.narc"),
									 count(tree, "fielddata/script/scr_seq.narc"), count(tree, "msgdata/pl_msg.narc"),
									 count(tree, "fielddata/encountdata/pl_enc_data.narc"), count(tree, kEvents)};
	auto zones = formats::readZones(image.bytes().subspan(arm9.romOffset, arm9.size), arm9.ramAddress, limits);
	if (!zones) {
		return std::unexpected(zones.error());
	}
	if (zone >= zones->size()) {
		return std::unexpected(Error{"zone " + std::to_string(zone) + " is past the zone table"});
	}
	auto bytes = tree.member(kEvents, (*zones)[zone].events);
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	return formats::readEvents(*bytes);
}

}  // namespace pt::assets
