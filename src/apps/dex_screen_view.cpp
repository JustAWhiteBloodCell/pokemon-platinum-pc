// The Pokédex's list page from the player's ROM (docs/design/pokedex-screen.md), for comparing with the game's.
//
// usage: dex_screen_view [--rom ROM] --picture OUT.ppm [--seen A,B,...] [--caught A,B,...] [--cursor N] [--national 1]
//   --rom      the player's ROM; PT_ROM by default
//   --seen     the species seen, by national number; --caught ones count as seen too
//   --cursor   the row the cursor is on; 0 by default
//   --national the national order; the regional one by default
//   --entry    the entry page of that species instead, caught if it is in --caught
//   --size     the size page of that species instead, its height check; --scale N and --offset N put the
//              Pokémon's scale and y offset in place of the ROM's (as tools/harness/dexscreen_picture.py's SCALE=);
//              --trainer-scale and --trainer-offset the trainer's; --girl 1 the player is a girl; --player C,C,... the
//              player's name in the font's codes
//   --weight   the size page of that species instead, its weight check --frames N after it opens (300 by default);
//              --mass HG weighs the Pokémon at HG hectograms in place of the ROM's
//   --cry      the cry page of that species instead
//   --forms    the forms page of that species instead, its form --form N (0 by default) of those a record holds:
//              --shellos B (the record's byte for Shellos), --gender G and --other-gender G (0 male, 1 female)
//   --area     the area page of that species instead, at day, its lit areas at --blend sixteenths (16 by default), or
//              with --marks 1 its markers at that blend; at --time T (0 morning, 1 day, 2 night)
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "apps/dex_screen.h"
#include "apps/fame_screen.h"
#include "apps/menu_draw.h"
#include "apps/party_screen.h"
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
	std::uint16_t entry = 0, areaOf = 0, sizeOf = 0, weightOf = 0, cryOf = 0, formsOf = 0;
	std::size_t formShown = 0;
	formats::dex::Record record;
	std::optional<int> gender, otherGender;
	std::uint32_t frames = 300;
	std::optional<std::uint32_t> mass;
	std::optional<std::uint16_t> scale, trainerScale;
	std::optional<std::int16_t> trainerOffset;
	bool girl = false;
	std::vector<std::uint16_t> player;
	std::optional<std::int16_t> offset;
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
		} else if (arg == "--player") {
			for (std::size_t at = 0; at < value.size();) {
				const std::size_t comma = std::min(value.find(',', at), value.size());
				player.push_back(static_cast<std::uint16_t>(std::stoi(value.substr(at, comma - at), nullptr, 0)));
				at = comma + 1;
			}
		} else if (arg == "--girl") {
			girl = value == "1";
		} else if (arg == "--trainer-scale") {
			trainerScale = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--trainer-offset") {
			trainerOffset = static_cast<std::int16_t>(std::atoi(value.c_str()));
		} else if (arg == "--scale") {
			scale = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--offset") {
			offset = static_cast<std::int16_t>(std::atoi(value.c_str()));
		} else if (arg == "--forms") {
			formsOf = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--form") {
			formShown = static_cast<std::size_t>(std::atoi(value.c_str()));
		} else if (arg == "--shellos") {
			record.shellos = static_cast<std::uint8_t>(std::stoi(value, nullptr, 0));
		} else if (arg == "--gender") {
			gender = std::atoi(value.c_str());
		} else if (arg == "--other-gender") {
			otherGender = std::atoi(value.c_str());
		} else if (arg == "--cry") {
			cryOf = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--weight") {
			weightOf = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--frames") {
			frames = static_cast<std::uint32_t>(std::atoi(value.c_str()));
		} else if (arg == "--mass") {
			mass = static_cast<std::uint32_t>(std::atoi(value.c_str()));
		} else if (arg == "--size") {
			sizeOf = static_cast<std::uint16_t>(std::atoi(value.c_str()));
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
	if (formsOf != 0) {
		auto page = apps::readDexEntryArt(tree);
		auto forms = page ? apps::readDexFormsArt(tree) : std::unexpected(page.error());
		auto personal = forms ? tree.archive("poketool/personal/pl_personal.narc") : std::unexpected(forms.error());
		auto items = personal ? tree.archive("itemtool/itemdata/pl_item_data.narc") : std::unexpected(personal.error());
		auto bytes = items ? personal->member(formsOf) : std::unexpected(items.error());
		auto species = bytes ? formats::readSpecies(*bytes, items->size()) : std::unexpected(bytes.error());
		if (!species) {
			return fail(species.error().message);
		}
		sim::dex::mark(record.gender, formsOf, gender.value_or(0) == 1);
		sim::dex::mark(record.otherGender, formsOf, otherGender.value_or(gender.value_or(0)) == 1);
		auto shown = apps::dexForms(record, formsOf, species->genderRatio);
		if (!shown) {
			return fail(shown.error().message);
		}
		const apps::DexForm form = shown->forms.empty() ? apps::DexForm{} : shown->forms[formShown % shown->forms.size()];
		const auto side = [&](bool back) -> std::optional<assets::PokemonSprite> {
			if (form.form != 0) {
				return std::nullopt;  // forms' pictures are not read (O41)
			}
			auto sprite = assets::pokemonSprite(tree, assets::SpriteChoice{formsOf, back, form.gender == 1});
			return sprite ? std::optional(std::move(*sprite)) : std::nullopt;
		};
		const auto front = side(false), back = side(true);
		const apps::DexFormPictures pictures{front ? &front->picture : nullptr, back ? &back->picture : nullptr,
											 back ? std::int32_t{back->height} : 0};
		return write(apps::dexFormsPicture(*art, *page, *forms, *shown, formShown, pictures), picture);
	}
	if (cryOf != 0) {
		auto page = apps::readDexEntryArt(tree);
		auto cry = page ? apps::readDexCryArt(tree) : std::unexpected(page.error());
		if (!cry) {
			return fail(cry.error().message);
		}
		const auto shownSheet = sheet(cryOf);
		return write(apps::dexCryPicture(*art, *page, *cry, shownSheet ? &*shownSheet : nullptr), picture);
	}
	if (weightOf != 0) {
		auto page = apps::readDexEntryArt(tree);
		auto weight = page ? apps::readDexWeightArt(tree) : std::unexpected(page.error());
		auto party = weight ? apps::readPartyArt(tree) : std::unexpected(weight.error());
		auto banks = sim::dex::entryText(formats::dex::Record(), kGameLanguage);
		auto entryShown = party && banks ? apps::readDexEntry(tree, *art, weightOf, weightOf, true, national, {}, *banks)
										 : std::unexpected(party ? banks.error() : party.error());
		auto shown = entryShown ? apps::dexWeight(art->lists, weightOf, entryShown->weight, player, girl)
								: std::unexpected(entryShown.error());
		if (!shown) {
			return fail(shown.error().message);
		}
		shown->weight = mass.value_or(shown->weight);
		const auto icon = apps::readPartyIcon(tree, *party, weightOf);
		const auto dexIcon = icon ? std::optional(apps::dexIcon(party->iconCells, icon->tiles, party->iconColors, icon->row))
								  : std::nullopt;
		return write(apps::dexWeightPicture(*art, *page, *weight, *shown, frames, dexIcon ? &*dexIcon : nullptr), picture);
	}
	if (sizeOf != 0) {
		auto page = apps::readDexEntryArt(tree);
		auto size = page ? apps::readDexSizeArt(tree) : std::unexpected(page.error());
		auto banks = sim::dex::entryText(formats::dex::Record(), kGameLanguage);
		auto entryShown = size && banks ? apps::readDexEntry(tree, *art, sizeOf, sizeOf, true, national, {}, *banks)
										: std::unexpected(size ? banks.error() : size.error());
		auto shown = entryShown ? apps::dexSize(art->lists, sizeOf, entryShown->height, player, girl)
								: std::unexpected(entryShown.error());
		if (!shown) {
			return fail(shown.error().message);
		}
		shown->scale = scale.value_or(shown->scale);
		shown->y = offset.value_or(shown->y);
		shown->trainerScale = trainerScale.value_or(shown->trainerScale);
		shown->trainerY = trainerOffset.value_or(shown->trainerY);
		const auto shownSheet = sheet(sizeOf);
		const auto trainer = apps::trainerFront(tree, girl ? 1 : 0);
		return write(apps::dexSizePicture(*art, *page, *size, *shown, shownSheet ? &*shownSheet : nullptr,
										  trainer ? &*trainer : nullptr),
					 picture);
	}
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
