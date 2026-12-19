#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "apps/menu_window.h"
#include "apps/play_message.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "rom/rom.h"

// Command 517's Geonet (docs/design/field-menus.md, Geonet; script-commands/500-599.md, Command 517): the greeting,
// a menu to see the globe, register the player's place or leave, the country and region lists, and the globe with the
// place registered.
namespace pt::apps {

// The places the lists offer (script-commands/500-599.md, Command 517): the table at ARM9 0x020F6FB0, rows of
// kGeonetRowBytes. Row 0 holds the country list's order; rows 1 to 18 a country's regions, each with the bank of its
// regions' names. An order lists ids; an id's name is its bank's entry of that number.
inline constexpr std::size_t kGeonetTableAt = 0xF6FB0, kGeonetTableRows = 19, kGeonetRowBytes = 12;
inline constexpr std::uint16_t kGeonetCountryBank = 694;
struct GeonetRegions {
	std::uint8_t country = 0;
	std::uint16_t bank = 0;
	std::vector<std::uint8_t> order;
	bool operator==(const GeonetRegions &) const = default;
};
struct GeonetPlaces {
	std::vector<std::uint8_t> countries;
	std::vector<GeonetRegions> regions;
	bool operator==(const GeonetPlaces &) const = default;
};
// `arm9` from its load address, 0x02000000.
[[nodiscard]] rom::Result<GeonetPlaces> readGeonetPlaces(rom::Bytes arm9);

// Bank 356's entries the screen shows: the greeting, the menu's question, registering's three questions, the place
// to save and its question, the menu's rows, the place line (buffer 0 the country, 1 the region) and the globe's help.
inline constexpr std::uint16_t kGeonetBank = 356;
enum class GeonetText : std::uint8_t {
	Greeting = 0,
	Menu = 1,
	Register = 2,
	Countries = 3,
	Regions = 4,
	Save = 5,
	SeeList = 10,
	RegisterRow = 11,
	Exit = 12,
	Place = 13,
	Help = 14,
};
inline constexpr std::size_t kGeonetTexts = 15;
inline constexpr std::size_t kGeonetMenuRows = 3;
// The lists' rows shown at once (their window is 14 tiles high, a row 2).
inline constexpr std::size_t kGeonetListRows = 7;
// Sounds (the explainer's reading, `likely`): a choice, back or the help, the globe's zoom.
inline constexpr std::uint16_t kGeonetChooseSound = 0x5DC, kGeonetBackSound = 0x5DD, kGeonetZoomSound = 0x5C2;

using GeonetName = std::vector<std::uint16_t>;
struct GeonetSetup {
	std::array<formats::Message, kGeonetTexts> texts;
	std::vector<GeonetName> countryNames;                      // bank 694, by id
	std::map<std::uint8_t, std::vector<GeonetName>> regionNames;  // by country, by id
	GeonetPlaces places;
	std::uint8_t country = 0, region = 0;  // saved; country 0 for none
	std::uint8_t letterFrames = 1;
};

enum class GeonetPhase : std::uint8_t { Printing, Menu, YesNo, Countries, Regions, Globe, Ended };

class GeonetScreen {
public:
	explicit GeonetScreen(GeonetSetup setup);
	// One frame: Up and Down move a cursor, Confirm chooses or answers YES, Cancel goes back or answers NO; on the
	// globe its help line shows first, and Confirm, Cancel or Menu hide it; then Cancel leaves, Menu (the DS's X)
	// shows it again and Confirm zooms.
	void step(const input::Actions &pressed, const input::Actions &held);

	[[nodiscard]] GeonetPhase phase() const { return phase_; }
	// The message in the box, its page and letters; none on the globe without its help.
	[[nodiscard]] std::optional<GeonetText> text() const { return text_; }
	[[nodiscard]] const MessageBox &box() const { return box_; }
	[[nodiscard]] bool waiting() const;
	// The cursor of the menu, the YES/NO (0 YES) or a list, and a list's top row.
	[[nodiscard]] std::size_t cursor() const { return cursor_; }
	[[nodiscard]] std::size_t top() const { return top_; }
	// The list's rows' names.
	[[nodiscard]] std::vector<GeonetName> rows() const;
	// The place chosen, shown in the window at the top while it is asked about, and the place saved.
	[[nodiscard]] std::optional<std::pair<std::uint8_t, std::uint8_t>> chosen() const { return chosen_; }
	[[nodiscard]] std::uint8_t country() const { return setup_.country; }
	[[nodiscard]] std::uint8_t region() const { return setup_.region; }
	[[nodiscard]] bool zoomed() const { return zoomed_; }
	// The place registered this time, once; the caller writes it to the save.
	[[nodiscard]] std::optional<std::pair<std::uint8_t, std::uint8_t>> takeRegistered();
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }
	[[nodiscard]] const GeonetSetup &setup() const { return setup_; }
	[[nodiscard]] const MessageBuffers &buffers() const { return buffers_; }
	[[nodiscard]] const formats::Message &message() const;
	// A place's name, its country's and its region's (empty without one).
	[[nodiscard]] GeonetName countryName(std::uint8_t country) const;
	[[nodiscard]] GeonetName regionName(std::uint8_t country, std::uint8_t region) const;

private:
	// What follows a message once it has printed and its waits are answered.
	enum class Then : std::uint8_t { Start, OpenMenu, AskRegister, OpenCountries, OpenRegions, AskSave, Globe };
	void show(GeonetText t, Then then);
	void printed();
	void toMenu();
	void toGlobe();
	void showHelp();
	void choosePlace(std::uint8_t country, std::uint8_t region);
	void stepPrinting(const input::Actions &pressed, const input::Actions &held);
	void stepMenu(const input::Actions &pressed);
	void stepYesNo(const input::Actions &pressed);
	void stepList(const input::Actions &pressed);
	void stepGlobe(const input::Actions &pressed, const input::Actions &held);
	[[nodiscard]] std::size_t rowCount() const;
	[[nodiscard]] const GeonetRegions *regionsOf(std::uint8_t country) const;

	GeonetSetup setup_;
	MessageBuffers buffers_;
	GeonetPhase phase_ = GeonetPhase::Printing;
	std::optional<GeonetText> text_;
	Then then_ = Then::Start;
	MessageBox box_;
	std::size_t cursor_ = 0, top_ = 0;
	std::optional<std::pair<std::uint8_t, std::uint8_t>> chosen_, registered_;
	bool help_ = false, zoomed_ = false;
	std::vector<std::uint16_t> sounds_;
};

// The screen's art: the grid behind it (members 5, 6 and 7 of application/wifi_earth/wifi_earth.narc: tiles,
// colours, tile map), the menus' and the message box's art and the font.
inline constexpr const char *kGeonetArchive = "application/wifi_earth/wifi_earth.narc";
inline constexpr std::size_t kGeonetGridTiles = 5, kGeonetGridColors = 6, kGeonetGridScreen = 7;
struct GeonetArt {
	formats::g2d::Tiles gridTiles;
	formats::g2d::Palettes gridColors;
	formats::g2d::Screen gridScreen;
};
[[nodiscard]] rom::Result<GeonetArt> readGeonetArt(const fs::Tree &tree);

// Our one screen (field-menus.md, Geonet): the grid; the place window at tile (2, 1), 27 x 6; the menu at (19, 11),
// the lists at (3, 2), 26 x 14, and YES/NO at (25, 13), as on the game's upper screen; the message box. The globe
// (O153) is not drawn.
struct GeonetLook {
	const GeonetArt *art = nullptr;
	const MenuArt *menu = nullptr;
	const MessageArt *text = nullptr;
	const formats::Font *font = nullptr;
	std::vector<std::uint16_t> yes, no;
};
[[nodiscard]] render::Picture geonetPicture(const GeonetLook &look, const GeonetScreen &screen);

}  // namespace pt::apps
