#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "formats/g2d.h"
#include "formats/model_texture.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "sim/dex.h"

// The Pokédex's screen (docs/design/pokedex-screen.md): its list page on the upper screen.
namespace pt::apps {

// The list page shows nine rows on an arc; row 4 is the cursor's.
inline constexpr std::uint8_t kDexRowsShown = 9, kDexCentre = 4;
// Each row's centre, by its place on the arc (pokedex-screen.md, The list page): row r sits at entry r + 1.
inline constexpr std::array<std::int16_t, 11> kDexRowX{189, 185, 181, 177, 175, 170, 175, 177, 181, 185, 180};
inline constexpr std::array<std::int16_t, 11> kDexRowY{12, 22, 26, 42, 58, 82, 106, 122, 138, 142, 152};

// The art (pokedex-screen.md, The list page): resource/eng/zukan/zukan.narc member 0's colours, member 28's tiles,
// members 38, 39, 40 and 42's screens; the sprites' tiles 81, colours 3 and cells 79; pl_font member 0; banks 697 (the
// page's words) and 412 (the species' names).
struct DexArt {
	std::vector<std::uint16_t> colors;
	formats::g2d::Tiles tiles;
	formats::g2d::Screen back, inset, bars, nationalBars;  // 38, 39, 40, and 42 for the national order
	formats::g2d::Tiles spriteTiles;
	formats::g2d::Palettes spriteColors;
	formats::g2d::Cells cells;
	formats::g2d::Tiles unknownTiles;  // the picture box's mark for a number not seen
	formats::g2d::Cells unknownCells;
	formats::Font font, rowFont;  // pl_font.narc members 0 and 2
	std::vector<formats::Message> words, names;
	std::vector<std::uint16_t> regional;  // each species' regional number, pl_pokezukan.narc
	formats::dex::Lists lists;                 // the list orders, zukan_data.narc
};
inline constexpr std::uint16_t kDexWordsBank = 697, kDexNamesBank = 412;
inline constexpr std::uint16_t kDexSeenWord = 0, kDexCaughtWord = 1;
[[nodiscard]] rom::Result<DexArt> readDexArt(const fs::Tree &tree);

// The list page while it is open: the list and the cursor's row in it.
struct DexScreen {
	sim::dex::Listing listing;
	bool national = false;
	std::uint16_t cursor = 0;
	bool entry = false;  // the cursor's species' entry page is open
	bool area = false;   // and its area page over it
	bool cry = false;    // and its cry page over that
	bool size = false;   // and its size page over that
	bool weight = false;  // the size page showing its weight check
	std::uint32_t weightFrames = 0;  // since the weight check opened, for its seesaw
	bool formsGiven = false;  // the forms page given (the record's +0x318, which script command 556 sets)
	bool forms = false;       // the forms page over the weight check
	std::size_t form = 0;     // the forms page's form, counted from its first and wrapping
	std::uint32_t areaFrames = 0;  // since the area page opened, for its blink
	bool closed = false;
};

// The list page as it opens, its cursor on the first row.
[[nodiscard]] rom::Result<DexScreen> openDexScreen(const DexArt &art, const sim::dex::Bits &seen,
                                                  const sim::dex::Bits &caught, bool national);
// The number a row shows: in the national list the species, else its regional number; a gap shows its place in the
// whole order, its row + 1.
[[nodiscard]] std::uint16_t dexRowNumber(const DexArt &art, const DexScreen &screen, std::size_t row);

// One frame. On the list, Up and Down move the cursor a row within the list, Confirm on a species opens its entry
// page, and Cancel closes the screen; on the entry page, Right opens the area page and Cancel goes back to the list; on
// the area page, Left goes back to the entry page, Right opens the cry page and Cancel goes to the list; on the cry
// page, Left goes back and Right opens the size page; on the size page's height check, Left goes back to the cry page
// and Right opens its weight check, where Left goes back and, once formsGiven, Right opens the forms page; there Right
// or Confirm shows the next form (wrapping) and Left goes back. Cancel goes to the list.
void stepDexScreen(DexScreen &screen, const input::Actions &pressed);
// The mouse on it, as presses (controls.md, Party, bag, Pokédex, boxes, the trainer card): on the list a click on a
// row moves the cursor to it, a click on the cursor's row presses Confirm; on the other pages a click on the right half
// presses Right (the next page or form), on the left half Left (the page before).
[[nodiscard]] input::Actions pointedDex(DexScreen &screen, input::Actions pressed, const input::Pointer &pointer);

// Where the Pokémon's picture's 80 x 80 sheet stands, its top left, on the list page; the entry page's is
// kDexEntryShift further on each axis (pokedex-screen.md, The Pokémon's picture).
inline constexpr std::int32_t kDexPictureX = 16, kDexPictureY = 41, kDexEntryShift = -8;

// The list page, 256 x 192, opaque, with the middle row's Pokémon's picture if given (its front battle sprite,
// assets::pokemonSprite): layer 3 (screen 38, and 39 at tile (1, 4)); the
// rows' sprites and the scroll knob; layer 2 (screen 40, or 42 in the national order: its rows 29-31 at the top, rows
// 0-5 from row 18); the counts' words on layer 1.
[[nodiscard]] render::Picture dexListPicture(const DexArt &art, const DexScreen &screen,
											 const formats::Image *picture = nullptr);

// The entry page's own art (pokedex-screen.md, The entry page): colours 6, tiles 33 with screens 50, 51, 52, 54 and
// 57; the sprites' colours as the page loads them; the type icons' tiles 90 and cells 88; the
// footprints' cells (pokefoot.narc member 2); the page's title, bank 697 message 102.
struct DexEntryArt {
	std::vector<std::uint16_t> colors;
	formats::g2d::Tiles tiles;
	formats::g2d::Screen back, top, ring, box, bars;
	std::vector<std::uint16_t> nationalRow;  // colours 24's row 0, in place of 6's with the national order
	formats::g2d::Palettes spriteColors;     // hardware rows 0-12
	formats::g2d::Tiles typeTiles;
	formats::g2d::Cells typeCells, footCells;
};
[[nodiscard]] rom::Result<DexEntryArt> readDexEntryArt(const fs::Tree &tree);

// One species' entry page: what it shows, read for that species.
struct DexEntry {
	std::uint16_t species = 0, number = 0;
	bool caught = false, national = false;
	std::array<std::uint8_t, 2> types{};
	formats::Message entry, category, height, weight;
	formats::g2d::Tiles footprint;
};
// The category, height and weight are species 0's unless it is caught. Refused: a species outside 1-493, type 9 or
// past 17.
[[nodiscard]] rom::Result<DexEntry> readDexEntry(const fs::Tree &tree, const DexArt &art, std::uint16_t species,
												 std::uint16_t number, bool caught, bool national,
												 std::array<std::uint8_t, 2> types, const sim::dex::EntryText &banks);

// The entry page, 256 x 192, opaque, with the Pokémon's picture if given; the entry's text, footprint and types only for
// a species caught.
[[nodiscard]] render::Picture dexEntryPicture(const DexArt &art, const DexEntryArt &page, const DexEntry &entry,
											  const formats::Image *picture = nullptr);

// The area page's own art (pokedex-screen.md, The area page): tiles 33 with screens 64 (the map) and 57 (the frame),
// in the entry page's colours; the lit areas' pieces, tiles 30 and 31; the "Area Unknown" banner's tiles 93 and cells
// 91; the sprites' colours as the page loads them (the entry page's, with colours 14's five rows at hardware rows
// 2-6); the markers' cells 106 and tiles 108; and zukan_enc_platinum.narc's lists, member 2, each area's place on the
// map, and member 0, each area's marker place.
struct DexAreaArt {
	formats::g2d::Tiles tiles;
	formats::g2d::Screen map, frame;
	std::array<formats::g2d::Tiles, 2> pieces;
	formats::g2d::Tiles bannerTiles;
	formats::g2d::Cells bannerCells;
	formats::g2d::Palettes spriteColors;
	formats::dex::Areas lists;
	std::vector<std::uint8_t> places;
	formats::g2d::Cells markerCells;
	formats::g2d::Tiles markerTiles;
	std::vector<std::uint8_t> markerPlaces;
};
[[nodiscard]] rom::Result<DexAreaArt> readDexAreaArt(const fs::Tree &tree, const DexEntryArt &page);

// What the area page shows: the time of day (0 morning, 1 day, 2 night), the two grids of lit pieces (routes from the
// time's list, then the other list's areas not in it), the markers (a cell of the markers' cells, centred on a point),
// whether any area is known, and the blink: the lit pieces' and the markers' blend in sixteenths over the map, and
// which of the two shows.
inline constexpr std::size_t kDexAreaCells = 30;
using DexAreaGrid = std::array<std::array<std::uint8_t, kDexAreaCells>, kDexAreaCells>;
struct DexMarker {
	std::int16_t x = 0, y = 0;
	std::uint8_t cell = 0;
	bool operator==(const DexMarker &) const = default;
};
struct DexArea {
	std::uint8_t time = 1;
	std::array<DexAreaGrid, 2> grids{};
	std::vector<DexMarker> markers;
	bool unknown = true;
	std::uint8_t blend = 16;
	bool lit = true, marked = false;
};
// The area page of a species at a time (pokedex-screen.md, The area page). Refused: a species or time out of range, or
// an area whose place is past the grid or its record.
[[nodiscard]] rom::Result<DexArea> dexArea(const DexAreaArt &area, std::uint16_t species, std::uint8_t time, bool national);
inline constexpr std::uint8_t kDexMorning = 0, kDexDay = 1, kDexNight = 2;  // the area page's times
// The time the area page opens at for the game clock's hour: morning 4-9, day 10-19, night 20-3 (pokedex-screen.md,
// Time). Refused: an hour past 23.
[[nodiscard]] rom::Result<std::uint8_t> dexAreaTime(std::uint8_t hour);
// The blink `frames` after the page opens: the blend, and whether the lit pieces or the markers show.
void blinkDexArea(DexArea &area, std::uint32_t frames);
// The area page's picture's top left (pokedex-screen.md, The area page).
inline constexpr std::int32_t kDexAreaPictureX = 0, kDexAreaPictureY = 81;

// The area page, 256 x 192, opaque, with the Pokémon's picture if given: the map, the frame, the page's title, the
// time's word, the lit areas or the markers as the blink shows them and, with no area known, the "Area Unknown" banner.
// The size page's own art (pokedex-screen.md, The size page): screen 74 under the entry page's frame (57), tiles 33 in
// the entry page's colours.
struct DexSizeArt {
	formats::g2d::Screen back;
};
[[nodiscard]] rom::Result<DexSizeArt> readDexSizeArt(const fs::Tree &tree);

// What the size page's height check shows of one species: its picture's and the trainer's scale (256 / value) and y
// offset, zukan_data.narc members 6, 5, 10 and 9 for a boy, 4, 3, 8 and 7 for a girl; under them each one's name and height: the species' (its entry's
// height, DexEntry::height) and the player's (bank 697 message 95, or 96 for a girl).
struct DexSize {
	std::uint16_t species = 0;
	std::uint16_t scale = 0, trainerScale = 0;
	std::int16_t y = 0, trainerY = 0;
	formats::Message height;
	std::vector<std::uint16_t> player;
	bool girl = false;
};
// Refused: a species outside 1-493, a scale of 0.
[[nodiscard]] rom::Result<DexSize> dexSize(const formats::dex::Lists &lists, std::uint16_t species,
										   formats::Message height, std::vector<std::uint16_t> player, bool girl);

// The size page, 256 x 192, opaque: the Pokémon's picture and the trainer's (the player's front picture,
// apps::trainerFront) as near-black silhouettes, each if given.
[[nodiscard]] render::Picture dexSizePicture(const DexArt &art, const DexEntryArt &page, const DexSizeArt &size,
											 const DexSize &shown, const formats::Image *picture,
											 const formats::Image *trainer);

// The cry page's own art (pokedex-screen.md, The cry page): screen 70 under the entry page's frame (57), tiles 33 in
// the entry page's colours.
struct DexCryArt {
	formats::g2d::Screen back;
};
[[nodiscard]] rom::Result<DexCryArt> readDexCryArt(const fs::Tree &tree);
// The cry page's picture's top left.
inline constexpr std::int32_t kDexCryPictureX = 8, kDexCryPictureY = 25;
// The cry page, 256 x 192, opaque, with the Pokémon's picture if given.
[[nodiscard]] render::Picture dexCryPicture(const DexArt &art, const DexEntryArt &page, const DexCryArt &cry,
											const formats::Image *picture);

// The forms page's own art (pokedex-screen.md, The forms page): the panels' and the arrow's tiles 122 and cells 123 in
// colours 22; its background is the entry page's screen 50 under the frame.
struct DexFormsArt {
	formats::g2d::Tiles tiles;
	formats::g2d::Cells cells;
	formats::g2d::Palettes colors;
};
[[nodiscard]] rom::Result<DexFormsArt> readDexFormsArt(const fs::Tree &tree);
// One form the forms page shows: the form (Unown's letter), the gender (0 male, 1 female, 2 none) and its word in bank
// 697.
struct DexForm {
	std::uint8_t form = 0, gender = 0;
	std::uint16_t word = 0;
};
// A species' forms, in the order the record saw them.
struct DexForms {
	std::uint16_t species = 0;
	std::vector<DexForm> forms;
};
// From the Pokédex's record: the nine form species' forms, else the genders seen, or the one gender
// `genderRatio` (personal data) allows. Refused: a species outside 1-493.
[[nodiscard]] rom::Result<DexForms> dexForms(const formats::dex::Record &record, std::uint16_t species,
											 std::uint8_t genderRatio);
// The form's two pictures, each 80 x 80 or absent: the front one, and the back one with its drop (poke_height.narc's
// value for the back picture, as the battle's sprite has it).
struct DexFormPictures {
	const formats::Image *front = nullptr, *back = nullptr;
	std::int32_t backDrop = 0;
};
// Each picture's top left is its panel's centre less half its size, plus this, plus the back one's drop; both are cut
// off below kDexFormsPictureEnd (fitted to the game's frames for Turtwig and Grotle).
inline constexpr std::array<std::int32_t, 2> kDexFormsPictureShift{0, -7};
inline constexpr std::int32_t kDexFormsPictureEnd = 129;
// The forms page, 256 x 192, opaque: form `index` (wrapping) of `shown` and its pictures.
[[nodiscard]] render::Picture dexFormsPicture(const DexArt &art, const DexEntryArt &page, const DexFormsArt &forms,
											  const DexForms &shown, std::size_t index, const DexFormPictures &pictures);

// The size page's weight check (pokedex-screen.md, The weight check): its own art, screen 73 under the frame (57),
// tiles 33 in the entry page's colours; the seesaw's sprites, zukan.narc tiles 93 and cells 91 in colours 14; the
// beam's texture, tiles 36 (a 128 x 16 image) in colours 6's first row; and the balances' table in overlay 21.
struct DexBalanceRow {
	std::uint32_t most = 0;  // the row is for a difference up to this, in hectograms
	bool wobble = false;     // the beam wobbles before it tilts
	std::int32_t step = 0, angle = 0;  // the tilt's step a frame pair and its end, 0x10000 a turn
	bool hop = false;       // the lighter side's icon hops at the end
	std::int32_t hopSpeed = 0;
};
struct DexWeightArt {
	formats::g2d::Screen back;
	formats::g2d::Tiles tiles;
	formats::g2d::Cells cells;
	formats::g2d::Palettes colors;
	formats::g2d::Tiles beam;
	std::vector<DexBalanceRow> rows;
};
[[nodiscard]] rom::Result<DexWeightArt> readDexWeightArt(const fs::Tree &tree);

// What the weight check weighs: the species' weight (zukan_data.narc member 1) against the player's (380 hectograms,
// 340 for a girl); under them each one's name and weight (DexEntry::weight; bank 697 message 97, or 98 for a girl).
struct DexWeight {
	std::uint16_t species = 0;
	std::uint32_t weight = 0, trainerWeight = 0;
	formats::Message shown;
	std::vector<std::uint16_t> player;
	bool girl = false;
};
// Refused: a species outside 1-493.
[[nodiscard]] rom::Result<DexWeight> dexWeight(const formats::dex::Lists &lists, std::uint16_t species,
											   formats::Message shown, std::vector<std::uint16_t> player, bool girl);

// The seesaw `frames` after the weight check opens: the beam's angle (0x10000 a turn, positive lowers the player's
// side), and the lighter side's icon's hop up and shake across, in pixels.
struct DexBalance {
	std::int32_t angle = 0, hopY = 0, shakeX = 0;
	bool trainerHops = false;
	friend bool operator==(const DexBalance &, const DexBalance &) = default;
};
[[nodiscard]] DexBalance dexBalanceAt(const DexWeightArt &art, const DexWeight &shown, std::uint32_t frames);

// A species' icon (pl_poke_icon, as the party screen's): its cells, its tiles and its colours, its row in every row.
struct DexIcon {
	const formats::g2d::Cells *cells = nullptr;
	const formats::g2d::Tiles *tiles = nullptr;
	formats::g2d::Palettes colors;
};
// The icon with every row of `colors` given row `row`'s colours.
[[nodiscard]] DexIcon dexIcon(const formats::g2d::Cells &cells, const formats::g2d::Tiles &tiles,
							  const formats::g2d::Palettes &colors, std::uint8_t row);
// The weight check, 256 x 192, opaque, `frames` after it opens: the seesaw with the species' icon, if given, and the
// player's.
[[nodiscard]] render::Picture dexWeightPicture(const DexArt &art, const DexEntryArt &page, const DexWeightArt &weight,
											   const DexWeight &shown, std::uint32_t frames, const DexIcon *icon);

[[nodiscard]] render::Picture dexAreaPicture(const DexArt &art, const DexEntryArt &page, const DexAreaArt &area,
											 const DexArea &shown, const formats::Image *picture = nullptr);

}  // namespace pt::apps
