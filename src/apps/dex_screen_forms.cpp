#include "apps/dex_screen.h"

#include <algorithm>
#include <format>

#include "apps/dex_screen_parts.h"
#include "apps/menu_draw.h"

namespace pt::apps {

using namespace dex_parts;

namespace {

constexpr std::size_t kFormsTiles = 122, kFormsCells = 123, kFormsColors = 22;
constexpr std::uint16_t kFormsTitleWord = 106;
// The panel's cell (the front picture's, then the back's) and the arrow's, and their places: each panel centred on its
// picture's centre, the arrow at the screen's right.
constexpr std::size_t kFrontPanelCell = 0, kBackPanelCell = 2, kArrowCell = 1;
constexpr std::array<std::int32_t, 2> kPanelX{76, 180};
constexpr std::int32_t kPanelY = 96, kArrowX = 248, kArrowY = 96;
// The form's word, in the outlined font and the sprites' colours row 0: centred in a kWordWidth-wide box from kWordLeft,
// its top at kWordY.
constexpr std::int64_t kWordLeft = 64, kWordWidth = 128, kWordY = 136;

// Bank 697's words for a form: the genders', a genderless species', and each form species' first.
constexpr std::uint16_t kMaleWord = 13, kFemaleWord = 14, kGenderlessWord = 21, kSeaWord = 15, kCloakWord = 17,
						kUnownWord = 20, kDeoxysWord = 111, kShayminWord = 115, kGiratinaWord = 117, kRotomWord = 119;

// The species with forms the record keeps (docs/re/pokedex.md, The save).
constexpr std::uint16_t kUnown = 201, kDeoxys = 386, kBurmy = 412, kWormadam = 413, kShellos = 422, kGastrodon = 423,
						kRotom = 479, kGiratina = 487, kShaymin = 492;
// Gender ratios (personal data): male only, female only, genderless.
constexpr std::uint8_t kMaleOnly = 0, kFemaleOnly = 0xFE, kGenderless = 0xFF;
constexpr std::uint8_t kMale = 0, kFemale = 1, kNoGender = 2;

// Two forms of a bit each (Shellos's kind): bit 0 the first seen, bit 1 another; 0xFF none.
std::vector<std::uint8_t> twoForms(std::uint8_t byte) {
	constexpr std::uint8_t kNone = 0xFF;
	if (byte == kNone) {
		return {};
	}
	const auto first = static_cast<std::uint8_t>(byte & 1), second = static_cast<std::uint8_t>(byte >> 1 & 1);
	return first == second ? std::vector<std::uint8_t>{first} : std::vector<std::uint8_t>{first, second};
}

// `slots` fields of `bits` bits from bit 0 up, in the order seen, all ones empty.
std::vector<std::uint8_t> slotted(std::uint32_t word, unsigned slots, unsigned bits) {
	std::vector<std::uint8_t> out;
	const std::uint32_t mask = (1u << bits) - 1;
	for (unsigned k = 0; k < slots; ++k) {
		const std::uint32_t value = word >> (k * bits) & mask;
		if (value != mask) {
			out.push_back(static_cast<std::uint8_t>(value));
		}
	}
	return out;
}

DexForm formOf(std::uint8_t form, std::uint16_t first) { return {form, kNoGender, static_cast<std::uint16_t>(first + form)}; }

}  // namespace

Result<DexFormsArt> readDexFormsArt(const fs::Tree &tree) {
	auto tiles = member<formats::g2d::Tiles>(tree, kFormsTiles, formats::g2d::readTiles);
	auto cells = member<formats::g2d::Cells>(tree, kFormsCells, formats::g2d::readCells);
	auto colors = member<formats::g2d::Palettes>(tree, kFormsColors, formats::g2d::readPalettes);
	for (const Error *e : {tiles ? nullptr : &tiles.error(), cells ? nullptr : &cells.error(),
						   colors ? nullptr : &colors.error()}) {
		if (e != nullptr) {
			return std::unexpected(*e);
		}
	}
	if (cells->cells.size() <= kBackPanelCell || colors->colors.size() < kRowColors) {
		return std::unexpected(Error{std::format("{} members {} and {}: too few cells or colours", kArchive,
												 kFormsCells, kFormsColors)});
	}
	return DexFormsArt{std::move(*tiles), std::move(*cells), std::move(*colors)};
}

Result<DexForms> dexForms(const formats::dex::Record &record, std::uint16_t species, std::uint8_t genderRatio) {
	if (species < 1 || species > formats::dex::speciesCount) {
		return std::unexpected(Error{std::format("species {} has no forms page", species)});
	}
	DexForms out{species, {}};
	const auto all = [&](const std::vector<std::uint8_t> &forms, std::uint16_t first) {
		for (const std::uint8_t f : forms) {
			out.forms.push_back(formOf(f, first));
		}
	};
	// Deoxys's four slots of 4 bits: the spare top bytes of the caught and seen bits (+0x43, +0x83).
	const std::uint32_t deoxys = record.caught.back() | std::uint32_t{record.seen.back()} << 8;
	constexpr unsigned kDeoxysSlots = 4, kDeoxysBits = 4, kBurmySlots = 3, kBurmyBits = 2, kRotomSlots = 6, kRotomBits = 3;
	switch (species) {
	case kShellos: all(twoForms(record.shellos), kSeaWord); break;
	case kGastrodon: all(twoForms(record.gastrodon), kSeaWord); break;
	case kShaymin: all(twoForms(record.shaymin), kShayminWord); break;
	case kGiratina: all(twoForms(record.giratina), kGiratinaWord); break;
	case kBurmy: all(slotted(record.burmy, kBurmySlots, kBurmyBits), kCloakWord); break;
	case kWormadam: all(slotted(record.wormadam, kBurmySlots, kBurmyBits), kCloakWord); break;
	case kRotom: all(slotted(record.rotom, kRotomSlots, kRotomBits), kRotomWord); break;
	case kDeoxys: all(slotted(deoxys, kDeoxysSlots, kDeoxysBits), kDeoxysWord); break;
	case kUnown:
		for (const std::uint8_t letter : record.unown) {
			constexpr std::uint8_t kNone = 0xFF;
			if (letter == kNone) {
				break;
			}
			out.forms.push_back({letter, kNoGender, kUnownWord});
		}
		break;
	default: {
		const auto first = static_cast<std::uint8_t>(sim::dex::marked(record.gender, species) ? kFemale : kMale);
		const auto other = static_cast<std::uint8_t>(sim::dex::marked(record.otherGender, species) ? kFemale : kMale);
		const auto word = [](std::uint8_t g) { return g == kFemale ? kFemaleWord : kMaleWord; };
		if (genderRatio == kGenderless) {
			out.forms.push_back({0, kNoGender, kGenderlessWord});
		} else if (genderRatio == kMaleOnly || genderRatio == kFemaleOnly) {
			const std::uint8_t g = genderRatio == kMaleOnly ? kMale : kFemale;
			out.forms.push_back({0, g, word(g)});
		} else {
			out.forms.push_back({0, first, word(first)});
			if (other != first) {
				out.forms.push_back({0, other, word(other)});
			}
		}
	}
	}
	return out;
}

render::Picture dexFormsPicture(const DexArt &art, const DexEntryArt &page, const DexFormsArt &forms,
								const DexForms &shown, std::size_t index, const DexFormPictures &pictures) {
	render::Picture out = filled(page.colors[0]);
	drawPart(out, page.back, page.tiles, page.colors, 0, kScreenRows, 0, 0);
	// The panels and the arrow (sprites, priority 3), the pictures over them (the 3D layer, priority 2).
	drawCellAt(out, forms.cells, kFrontPanelCell, forms.tiles, forms.colors, kPanelX[0], kPanelY);
	drawCellAt(out, forms.cells, kBackPanelCell, forms.tiles, forms.colors, kPanelX[1], kPanelY);
	if (shown.forms.size() > 1) {
		drawCellAt(out, forms.cells, kArrowCell, forms.tiles, forms.colors, kArrowX, kArrowY);
	}
	const std::array<const formats::Image *, 2> sides{pictures.front, pictures.back};
	const std::array<std::int32_t, 2> drops{0, pictures.backDrop};
	for (std::size_t k = 0; k < sides.size(); ++k) {
		const formats::Image *p = sides[k];
		if (p == nullptr) {
			continue;
		}
		const std::int32_t top = kPanelY - static_cast<std::int32_t>(p->height / 2) + kDexFormsPictureShift[1] + drops[k];
		const auto rows = static_cast<std::uint32_t>(std::clamp<std::int32_t>(kDexFormsPictureEnd - top, 0,
																			  static_cast<std::int32_t>(p->height)));
		pasteOpaque(out, std::span(p->rgba).first(std::size_t{rows} * p->width * 4), p->width, rows,
					kPanelX[k] - static_cast<std::int32_t>(p->width / 2) + kDexFormsPictureShift[0], top);
	}
	drawPart(out, page.bars, page.tiles, page.colors, 0, kScreenRows, 0, 0);
	if (!shown.forms.empty()) {
		const DexForm &form = shown.forms[index % shown.forms.size()];
		if (form.word < art.words.size()) {
			const std::vector<std::uint16_t> word = characters(art.words[form.word]);
			writeOutlined(out, art.rowFont, word, kWordLeft + (kWordWidth - lettersWidth(art.rowFont, word)) / 2, kWordY,
						  std::span(forms.colors.colors).first(kRowColors));
		}
	}
	writeOutlined(out, art.rowFont, characters(art.words[kFormsTitleWord]), kTitleX, 0,
				  std::span(page.spriteColors.colors).subspan(kTitleRow * kRowColors, kRowColors));
	return out;
}

}  // namespace pt::apps
