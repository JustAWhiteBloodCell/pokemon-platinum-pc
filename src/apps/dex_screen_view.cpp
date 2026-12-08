// The Pokédex's list page from the player's ROM (docs/design/pokedex-screen.md), for comparing with the game's.
//
// usage: dex_screen_view [--rom ROM] --picture OUT.ppm [--seen A,B,...] [--caught A,B,...] [--cursor N] [--national 1]
//   --rom      the player's ROM; PT_ROM by default
//   --seen     the species seen, by national number; --caught ones count as seen too
//   --cursor   the row the cursor is on; 0 by default
//   --national the national order; the regional one by default
//   --entry    the entry page of that species instead, caught if it is in --caught
//   --area     the area page of that species instead, at day, its lit areas at --blend sixteenths (16 by default), or
//              with --marks 1 its markers at that blend; at --time T (0 morning, 1 day, 2 night)
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

#include "apps/dex_screen.h"
#include "apps/menu_draw.h"
#include "assets/battle_art.h"
#include "formats/species.h"
#include "rom/rom.h"

using namespace pt;

namespace {

constexpr std::uint8_t kGameLanguage = 2;  // the game's own language code (sim/dex.h, entryText)

int fail(const std::string &message) {
	std::fprintf(stderr, "dex_screen_view: %s\n", message.c_str());
	return 1;
}

void markAll(sim::dex::Bits &bits, const std::string &list) {
	std::size_t at = 0;
	while (at < list.size()) {
		const std::size_t comma = std::min(list.find(',', at), list.size());
		sim::dex::mark(bits, static_cast<std::uint16_t>(std::atoi(list.substr(at, comma - at).c_str())));
		at = comma + 1;
	}
}

int write(const render::Picture &drawn, const std::string &path) {
	std::ofstream out(path, std::ios::binary);
	out << "P6\n" << drawn.extent.width << " " << drawn.extent.height << "\n255\n";
	for (std::size_t k = 0; k < drawn.rgba.size(); k += render::kRgbaBytes) {
		out.write(reinterpret_cast<const char *>(&drawn.rgba[k]), render::kColorChannels);
	}
	return out ? 0 : fail("cannot write " + path);
}

}  // namespace

int main(int argc, char **argv) {
	std::string romPath = std::getenv("PT_ROM") != nullptr ? std::getenv("PT_ROM") : "";
	std::string picture;
	sim::dex::Bits seen{}, caught{};
	std::uint16_t cursor = 0;
	bool national = false;
	std::uint16_t entry = 0, areaOf = 0;
	std::uint8_t blend = apps::kBlendFull;
	bool marks = false;
	std::uint8_t time = apps::kDexDay;
	for (int i = 1; i + 1 < argc; i += 2) {
		const std::string_view arg = argv[i];
		const std::string value = argv[i + 1];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--picture") {
			picture = value;
		} else if (arg == "--seen") {
			markAll(seen, value);
		} else if (arg == "--caught") {
			markAll(seen, value);
			markAll(caught, value);
		} else if (arg == "--cursor") {
			cursor = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--time") {
			time = static_cast<std::uint8_t>(std::atoi(value.c_str()));
		} else if (arg == "--marks") {
			marks = value == "1";
		} else if (arg == "--blend") {
			blend = static_cast<std::uint8_t>(std::atoi(value.c_str()));
		} else if (arg == "--area") {
			areaOf = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--entry") {
			entry = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--national") {
			national = value != "0";
		} else {
			return fail("unknown option " + std::string(arg));
		}
	}
	if (romPath.empty() || picture.empty()) {
		return fail("give --picture, and --rom or PT_ROM");
	}
	auto image = rom::Image::load(romPath);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	auto art = apps::readDexArt(tree);
	if (!art) {
		return fail(art.error().message);
	}
	// The Pokémon's picture: its front battle sprite, if the ROM gives one.
	const auto sheet = [&](std::uint16_t species) -> std::optional<formats::Image> {
		if (species == 0) {
			return std::nullopt;
		}
		auto sprite = assets::pokemonSprite(tree, assets::SpriteChoice{species});
		return sprite ? std::optional(sprite->picture) : std::nullopt;
	};
	if (areaOf != 0) {
		auto page = apps::readDexEntryArt(tree);
		auto area = page ? apps::readDexAreaArt(tree, *page) : std::unexpected(page.error());
		if (!area) {
			return fail(area.error().message);
		}
		auto shown = apps::dexArea(*area, areaOf, time, national);
		if (!shown) {
			return fail(shown.error().message);
		}
		shown->blend = blend;
		shown->lit = !marks;
		shown->marked = marks;
		const auto shownSheet = sheet(areaOf);
		return write(apps::dexAreaPicture(*art, *page, *area, *shown, shownSheet ? &*shownSheet : nullptr), picture);
	}
	if (entry != 0) {
		auto page = apps::readDexEntryArt(tree);
		auto personal = tree.archive("poketool/personal/pl_personal.narc");
		auto items = tree.archive("itemtool/itemdata/pl_item_data.narc");
		if (!page || !personal || !items) {
			return fail((!page ? page.error() : !personal ? personal.error() : items.error()).message);
		}
		auto bytes = personal->member(entry);
		auto species = bytes ? formats::readSpecies(*bytes, items->size()) : std::unexpected(bytes.error());
		auto banks = sim::dex::entryText(formats::dex::Record(), kGameLanguage);
		if (!species || !banks) {
			return fail((!species ? species.error() : banks.error()).message);
		}
		const std::uint16_t number = national ? entry : entry < art->regional.size() ? art->regional[entry] : 0;
		auto shown = apps::readDexEntry(tree, *art, entry, number, sim::dex::marked(caught, entry), national, species->types, *banks);
		if (!shown) {
			return fail(shown.error().message);
		}
		const auto shownSheet = sheet(entry);
		return write(apps::dexEntryPicture(*art, *page, *shown, shownSheet ? &*shownSheet : nullptr), picture);
	}
	auto screen = apps::openDexScreen(*art, seen, caught, national);
	if (!screen) {
		return fail(screen.error().message);
	}
	if (!screen->listing.rows.empty()) {
		screen->cursor = std::min<std::uint16_t>(cursor, static_cast<std::uint16_t>(screen->listing.rows.size() - 1));
	}
	const auto &rows = screen->listing.rows;
	const auto middle = screen->cursor < rows.size() && rows[screen->cursor]
							? sheet(screen->listing.entries[*rows[screen->cursor]].species)
							: std::nullopt;
	return write(apps::dexListPicture(*art, *screen, middle ? &*middle : nullptr), picture);
}
