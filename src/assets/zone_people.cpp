#include "assets/zone_people.h"

#include "formats/encounters.h"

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

// Overlay 5's bytes, whole.
Result<rom::Bytes> lookOverlay(const rom::Image &image) {
	const auto overlay = std::ranges::find(image.overlays(), kLookOverlay, &rom::Overlay::id);
	if (overlay == image.overlays().end()) {
		return std::unexpected(Error{"no overlay 5"});
	}
	if (overlay->compressed) {
		return std::unexpected(Error{"overlay 5 is compressed: reading it is not supported"});
	}
	return image.file(overlay->fileId);
}

// The first two words {u32 look, u32 value} of each record of `size` bytes, from the overlay's offset `table` to look
// 0xFFFF.
Result<std::map<std::uint16_t, std::uint32_t>> readPairs(rom::Bytes overlay, std::uint32_t start, std::uint32_t table,
														 std::size_t size = 8) {
	if (table < start || table - start >= overlay.size()) {
		return std::unexpected(Error{"the look table lies outside the overlay"});
	}
	std::map<std::uint16_t, std::uint32_t> looks;
	for (std::size_t at = table - start, n = 0;; at += size, ++n) {
		if (at + 8 > overlay.size() || n >= kMostLooks) {
			return std::unexpected(Error{"the look table does not end"});
		}
		const std::uint32_t look = word(overlay, at);
		if (look == kEnd) {
			break;
		}
		if (look > kEnd) {
			return std::unexpected(Error{"look " + std::to_string(look) + " is past 16 bits"});
		}
		looks[static_cast<std::uint16_t>(look)] = word(overlay, at + 4);
	}
	if (looks.empty()) {
		return std::unexpected(Error{"the look table is empty"});
	}
	return looks;
}

}  // namespace

Result<std::map<std::uint16_t, std::uint32_t>> readLooks(rom::Bytes overlay, std::uint32_t start, std::size_t members) {
	auto looks = readPairs(overlay, start, kLookTable.offset);
	if (!looks) {
		return looks;
	}
	for (const auto &[look, member] : *looks) {
		if (member >= members) {
			return std::unexpected(Error{"look " + std::to_string(look) + " names member " + std::to_string(member) +
										 " of " + std::to_string(members)});
		}
	}
	return looks;
}

Result<std::set<std::uint16_t>> readShadowless(rom::Bytes overlay, std::uint32_t start) {
	constexpr std::uint32_t kShadowBits = 3u << 4;
	auto looks = readPairs(overlay, start, kLookBits.offset);
	if (!looks) {
		return std::unexpected(looks.error());
	}
	std::set<std::uint16_t> out;
	for (const auto &[look, bits] : *looks) {
		if ((bits & kShadowBits) == 0) {
			out.insert(look);
		}
	}
	return out;
}

Result<std::set<std::uint16_t>> readShadowless(const rom::Image &image) {
	auto overlay = lookOverlay(image);
	if (!overlay) {
		return std::unexpected(overlay.error());
	}
	return readShadowless(*overlay, 0);
}

Result<std::map<std::uint16_t, LookPrints>> readPrints(rom::Bytes overlay, std::uint32_t start) {
	constexpr std::uint32_t kPrintShift = 6, kPrintMask = 0xF;
	auto looks = readPairs(overlay, start, kLookBits.offset);
	if (!looks) {
		return std::unexpected(looks.error());
	}
	std::map<std::uint16_t, LookPrints> out;
	for (const auto &[look, bits] : *looks) {
		const std::uint32_t kind = bits >> kPrintShift & kPrintMask;
		if (kind > static_cast<std::uint32_t>(LookPrints::Bicycle)) {
			return std::unexpected(Error{"look " + std::to_string(look) + " leaves prints of kind " + std::to_string(kind)});
		}
		if (kind != 0) {
			out.emplace(look, static_cast<LookPrints>(kind));
		}
	}
	return out;
}

Result<std::map<std::uint16_t, LookPrints>> readPrints(const rom::Image &image) {
	auto overlay = lookOverlay(image);
	if (!overlay) {
		return std::unexpected(overlay.error());
	}
	return readPrints(*overlay, 0);
}

Result<std::map<std::uint16_t, std::uint32_t>> readLooks(const rom::Image &image, const fs::Tree &tree) {
	auto overlay = lookOverlay(image);
	if (!overlay) {
		return std::unexpected(overlay.error());
	}
	return readLooks(*overlay, 0, count(tree, kCharacters));
}

Result<std::map<std::uint16_t, Board>> readBoards(rom::Bytes overlay, std::uint32_t start, std::size_t members) {
	const auto inside = [&](std::uint32_t offset, std::size_t size) {
		return offset >= start && offset - start <= overlay.size() && overlay.size() - (offset - start) >= size;
	};
	if (!inside(kBoardTable.offset, 8 * kBoardCount)) {
		return std::unexpected(Error{"the board table lies outside the overlay"});
	}
	std::map<std::uint16_t, Board> boards;
	for (std::size_t i = 0; i < kBoardCount; ++i) {
		const std::size_t at = kBoardTable.offset - start + 8 * i;
		const std::uint32_t look = word(overlay, at), member = word(overlay, at + 4);
		if (look >= kEnd || member >= members || boards.contains(static_cast<std::uint16_t>(look))) {
			return std::unexpected(Error{"board " + std::to_string(i) + ": look " + std::to_string(look) + ", member " +
										 std::to_string(member) + " of " + std::to_string(members)});
		}
		boards[static_cast<std::uint16_t>(look)].member = member;
	}
	for (std::size_t n = 0;; ++n) {
		const std::uint32_t offset = kBoardOffsets.offset + static_cast<std::uint32_t>(16 * n);
		if (!inside(offset, 16) || n >= kMostLooks) {
			return std::unexpected(Error{"the board offsets do not end"});
		}
		const std::size_t at = offset - start;
		const std::uint32_t look = word(overlay, at);
		if (look == kEnd) {
			break;
		}
		const auto board = look < kEnd ? boards.find(static_cast<std::uint16_t>(look)) : boards.end();
		if (board == boards.end()) {
			return std::unexpected(Error{"a board offset for look " + std::to_string(look) + ", which is no board"});
		}
		for (std::size_t k = 0; k < 3; ++k) {
			board->second.offset[k] = static_cast<float>(static_cast<std::int32_t>(word(overlay, at + 4 + 4 * k))) / 4096.0f;
		}
	}
	return boards;
}

Result<std::map<std::uint16_t, Board>> readBoards(const rom::Image &image, const fs::Tree &tree) {
	auto overlay = lookOverlay(image);
	if (!overlay) {
		return std::unexpected(overlay.error());
	}
	return readBoards(*overlay, 0, count(tree, kBoardArchive));
}

Result<std::map<std::uint16_t, std::uint32_t>> readLookModels(rom::Bytes overlay, std::uint32_t start, std::size_t members) {
	constexpr std::size_t kKindRecord = 16;
	auto kinds = readPairs(overlay, start, kLookKinds.offset, kKindRecord);
	if (!kinds) {
		return kinds;
	}
	const auto models = readPairs(overlay, start, kKindModels.offset);
	if (!models) {
		return models;
	}
	std::map<std::uint16_t, std::uint32_t> out;
	for (const auto &[look, kind] : *kinds) {
		const auto model = kind < kEnd ? models->find(static_cast<std::uint16_t>(kind)) : models->end();
		if (model == models->end() || model->second >= members) {
			return std::unexpected(Error{"look " + std::to_string(look) + " is of kind " + std::to_string(kind) +
										 ", which has no model"});
		}
		out[look] = model->second;
	}
	return out;
}

Result<std::map<std::uint16_t, std::uint32_t>> readLookModels(const rom::Image &image, const fs::Tree &tree) {
	auto overlay = lookOverlay(image);
	if (!overlay) {
		return std::unexpected(overlay.error());
	}
	return readLookModels(*overlay, 0, count(tree, kCharacters));
}

Result<Character> loadLook(const fs::Tree &tree, cache::Store *store, std::uint16_t look,
						   const std::map<std::uint16_t, std::uint32_t> &sets,
						   const std::map<std::uint16_t, std::uint32_t> &models) {
	const auto set = sets.find(look), model = models.find(look);
	if (set == sets.end() || model == models.end()) {
		return std::unexpected(Error{"no look " + std::to_string(look) + " in the look table"});
	}
	return loadCharacter(tree, store, set->second, model->second);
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
	auto zones = formats::readZones(image.bytes().subspan(arm9.romOffset, arm9.size), limits);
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
