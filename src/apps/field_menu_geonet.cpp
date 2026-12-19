#include "apps/field_menu_geonet.h"

#include <algorithm>
#include <format>
#include <string>

#include "apps/field_menu.h"
#include "apps/menu_draw.h"
#include "apps/play.h"
#include "rom/bytes.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

// A table row: the country (u8), a member of the places' archive (u8, not read here), the bank of its regions' names
// (u16), the address of its order (u32) and the order's length (u32).
constexpr std::size_t kRowBank = 2, kRowOrder = 4, kRowCount = 8;
constexpr std::uint32_t kArm9Base = 0x02000000;
// The longest list the table holds (the countries: 130 in the US ROM); more is corrupt.
constexpr std::uint32_t kMostPlaces = 255;

// The screen's windows on the DS's upper screen, in tiles (field-menus.md, Geonet): the place window, the menu, the
// lists. A window's picture starts a tile up and left of it, at its frame.
constexpr std::uint32_t kPlaceColumn = 2, kPlaceRow = 1, kPlaceWidth = 27, kPlaceHeight = 6;
constexpr std::uint32_t kMenuColumn = 19, kMenuRow = 11, kMenuWidth = 12;
constexpr std::uint32_t kListColumn = 3, kListRow = 2, kListWidth = 26;
constexpr std::int64_t kLine = 16;

bool pressedAny(const input::Actions &pressed, input::Action a) { return input::has(pressed, a); }

std::int32_t frameAt(std::uint32_t tile) { return static_cast<std::int32_t>((tile - 1) * kTileSize); }

}  // namespace

Result<GeonetPlaces> readGeonetPlaces(rom::Bytes arm9) {
	const auto fail = [](std::string what) { return std::unexpected(Error{"Geonet's places: " + what}); };
	if (arm9.size() < kGeonetTableAt + kGeonetTableRows * kGeonetRowBytes) {
		return fail("the ARM9 code ends before the table");
	}
	const auto orderOf = [&](std::size_t row) -> Result<std::vector<std::uint8_t>> {
		const std::size_t at = kGeonetTableAt + row * kGeonetRowBytes;
		const std::uint32_t address = rom::le32(arm9, at + kRowOrder), count = rom::le32(arm9, at + kRowCount);
		if (address < kArm9Base || count > kMostPlaces || address - kArm9Base > arm9.size() - count) {
			return std::unexpected(Error{std::format("row {}: an order of {} at {:#x}", row, count, address)});
		}
		const auto from = arm9.begin() + (address - kArm9Base);
		return std::vector<std::uint8_t>(from, from + count);
	};
	GeonetPlaces out;
	auto countries = orderOf(0);
	if (!countries) {
		return fail(countries.error().message);
	}
	out.countries = std::move(*countries);
	for (std::size_t row = 1; row < kGeonetTableRows; ++row) {
		auto order = orderOf(row);
		if (!order) {
			return fail(order.error().message);
		}
		const std::size_t at = kGeonetTableAt + row * kGeonetRowBytes;
		out.regions.push_back({arm9[at], rom::le16(arm9, at + kRowBank), std::move(*order)});
	}
	return out;
}

GeonetScreen::GeonetScreen(GeonetSetup setup) : setup_(std::move(setup)) { show(GeonetText::Greeting, Then::Start); }

const formats::Message &GeonetScreen::message() const {
	return setup_.texts[static_cast<std::size_t>(text_.value_or(GeonetText::Greeting))];
}

GeonetName GeonetScreen::countryName(std::uint8_t country) const {
	return country < setup_.countryNames.size() ? setup_.countryNames[country] : GeonetName{};
}

GeonetName GeonetScreen::regionName(std::uint8_t country, std::uint8_t region) const {
	const auto names = setup_.regionNames.find(country);
	return names != setup_.regionNames.end() && region < names->second.size() ? names->second[region] : GeonetName{};
}

const GeonetRegions *GeonetScreen::regionsOf(std::uint8_t country) const {
	const auto found = std::ranges::find(setup_.places.regions, country, &GeonetRegions::country);
	return found != setup_.places.regions.end() ? &*found : nullptr;
}

std::vector<GeonetName> GeonetScreen::rows() const {
	std::vector<GeonetName> out;
	if (phase_ == GeonetPhase::Countries) {
		for (const std::uint8_t c : setup_.places.countries) {
			out.push_back(countryName(c));
		}
	} else if (phase_ == GeonetPhase::Regions && chosen_) {
		if (const GeonetRegions *regions = regionsOf(chosen_->first)) {
			for (const std::uint8_t r : regions->order) {
				out.push_back(regionName(chosen_->first, r));
			}
		}
	}
	return out;
}

std::size_t GeonetScreen::rowCount() const {
	if (phase_ == GeonetPhase::Countries) {
		return setup_.places.countries.size();
	}
	const GeonetRegions *regions = chosen_ ? regionsOf(chosen_->first) : nullptr;
	return regions ? regions->order.size() : 0;
}

std::optional<std::pair<std::uint8_t, std::uint8_t>> GeonetScreen::takeRegistered() {
	return std::exchange(registered_, std::nullopt);
}

bool GeonetScreen::waiting() const {
	if (phase_ != GeonetPhase::Printing || !box_.printed()) {
		return false;
	}
	const auto &tokens = message().tokens;
	const bool endsWaiting = !tokens.empty() && tokens.back().kind == formats::Token::Kind::Layout &&
							 tokens.back().code == formats::text::pageWait;
	return box_.page + 1 < box_.pages || endsWaiting;
}

void GeonetScreen::show(GeonetText t, Then then) {
	phase_ = GeonetPhase::Printing;
	text_ = t;
	then_ = then;
	buffers_ = {};
	box_ = MessageBox{};
	box_.pages = pagesOf(message());
	box_.breaks = lineBreaksOf(message(), 0, buffers_);
}

void GeonetScreen::toMenu() {
	chosen_.reset();
	show(GeonetText::Menu, Then::OpenMenu);
}

// The globe opens with its help line (entry 14) shown: Confirm, Cancel or Menu hide it, Menu shows it again.
void GeonetScreen::toGlobe() {
	phase_ = GeonetPhase::Globe;
	chosen_.reset();
	showHelp();
}

void GeonetScreen::showHelp() {
	help_ = true;
	text_ = GeonetText::Help;
	buffers_ = {};
	box_ = MessageBox{};
	box_.breaks = lineBreaksOf(message(), 0, buffers_);
}

void GeonetScreen::choosePlace(std::uint8_t country, std::uint8_t region) {
	chosen_ = {country, region};
	show(GeonetText::Save, Then::AskSave);
}

// What a message leads to once it is out (script-commands/500-599.md, Command 517).
void GeonetScreen::printed() {
	cursor_ = top_ = 0;
	switch (then_) {
	case Then::Start:
		if (setup_.country != 0) {
			toGlobe();
		} else {
			toMenu();
		}
		return;
	case Then::OpenMenu:
		phase_ = GeonetPhase::Menu;
		return;
	case Then::AskRegister:
	case Then::AskSave:
		phase_ = GeonetPhase::YesNo;
		return;
	case Then::OpenCountries:
		phase_ = GeonetPhase::Countries;
		return;
	case Then::OpenRegions:
		phase_ = GeonetPhase::Regions;
		return;
	case Then::Globe:
		toGlobe();
		return;
	}
}

void GeonetScreen::step(const input::Actions &pressed, const input::Actions &held) {
	sounds_.clear();
	switch (phase_) {
	case GeonetPhase::Printing:
		stepPrinting(pressed, held);
		return;
	case GeonetPhase::Menu:
		stepMenu(pressed);
		return;
	case GeonetPhase::YesNo:
		stepYesNo(pressed);
		return;
	case GeonetPhase::Countries:
	case GeonetPhase::Regions:
		stepList(pressed);
		return;
	case GeonetPhase::Globe:
		stepGlobe(pressed, held);
		return;
	case GeonetPhase::Ended:
		return;
	}
}

void GeonetScreen::stepPrinting(const input::Actions &pressed, const input::Actions &held) {
	using input::Action;
	if (!box_.printed()) {
		if (box_.held) {
			box_.sped = 0;
		}
		printFrame(box_, setup_.letterFrames, input::has(held, Action::Confirm) || input::has(held, Action::Cancel));
		return;
	}
	if (waiting()) {
		if (!pressedAny(pressed, Action::Confirm) && !pressedAny(pressed, Action::Cancel)) {
			return;
		}
		sounds_.push_back(kPageSound);
		if (box_.page + 1 < box_.pages) {
			++box_.page;
			box_.letters = 0;
			box_.first = true;
			box_.wait = 1;
			box_.breaks = lineBreaksOf(message(), box_.page, buffers_);
			return;
		}
	}
	printed();
}

void GeonetScreen::stepMenu(const input::Actions &pressed) {
	using input::Action;
	if (pressedAny(pressed, Action::Up)) {
		cursor_ = (cursor_ + kGeonetMenuRows - 1) % kGeonetMenuRows;
	} else if (pressedAny(pressed, Action::Down)) {
		cursor_ = (cursor_ + 1) % kGeonetMenuRows;
	}
	enum : std::size_t { kSee, kRegister, kExit };
	const bool back = pressedAny(pressed, Action::Cancel);
	if (!back && !pressedAny(pressed, Action::Confirm)) {
		return;
	}
	sounds_.push_back(kGeonetChooseSound);
	if (back || cursor_ == kExit) {
		phase_ = GeonetPhase::Ended;
	} else if (cursor_ == kSee) {
		toGlobe();
	} else {
		show(GeonetText::Register, Then::AskRegister);
	}
}

void GeonetScreen::stepYesNo(const input::Actions &pressed) {
	using input::Action;
	if (pressedAny(pressed, Action::Up) || pressedAny(pressed, Action::Down)) {
		cursor_ ^= 1;
	}
	const bool no = pressedAny(pressed, Action::Cancel);
	if (!no && !pressedAny(pressed, Action::Confirm)) {
		return;
	}
	sounds_.push_back(kGeonetChooseSound);
	if (no || cursor_ != 0) {
		toMenu();
	} else if (then_ == Then::AskRegister) {
		show(GeonetText::Countries, Then::OpenCountries);
	} else if (chosen_) {
		// YES to the place: the save gets it (saves.md, Section 30) and the globe opens.
		setup_.country = chosen_->first;
		setup_.region = chosen_->second;
		registered_ = chosen_;
		toGlobe();
	}
}

void GeonetScreen::stepList(const input::Actions &pressed) {
	using input::Action;
	const std::size_t count = rowCount();
	if (pressedAny(pressed, Action::Up) && cursor_ > 0) {
		--cursor_;
	} else if (pressedAny(pressed, Action::Down) && cursor_ + 1 < count) {
		++cursor_;
	}
	top_ = std::min(top_, cursor_);
	if (cursor_ >= top_ + kGeonetListRows) {
		top_ = cursor_ + 1 - kGeonetListRows;
	}
	const bool countries = phase_ == GeonetPhase::Countries;
	if (pressedAny(pressed, Action::Cancel)) {
		sounds_.push_back(kGeonetChooseSound);
		if (countries) {
			toMenu();
		} else {
			show(GeonetText::Countries, Then::OpenCountries);
		}
		return;
	}
	if (!pressedAny(pressed, Action::Confirm) || cursor_ >= count) {
		return;
	}
	sounds_.push_back(kGeonetChooseSound);
	if (countries) {
		const std::uint8_t country = setup_.places.countries[cursor_];
		if (regionsOf(country)) {
			chosen_ = {country, 0};
			show(GeonetText::Regions, Then::OpenRegions);
		} else {
			choosePlace(country, 0);
		}
	} else if (const GeonetRegions *regions = chosen_ ? regionsOf(chosen_->first) : nullptr) {
		choosePlace(chosen_->first, regions->order[cursor_]);
	}
}

void GeonetScreen::stepGlobe(const input::Actions &pressed, const input::Actions &held) {
	using input::Action;
	if (help_) {
		if (!box_.printed()) {
			printFrame(box_, setup_.letterFrames, false);
		}
		if (pressedAny(pressed, Action::Confirm) || pressedAny(pressed, Action::Cancel) ||
			pressedAny(pressed, Action::Menu)) {
			help_ = false;
			text_.reset();
		}
		return;
	}
	if (pressedAny(pressed, Action::Cancel)) {
		sounds_.push_back(kGeonetBackSound);
		if (setup_.country != 0) {
			phase_ = GeonetPhase::Ended;
		} else {
			toMenu();
		}
		return;
	}
	if (pressedAny(pressed, Action::Menu)) {
		sounds_.push_back(kGeonetBackSound);
		showHelp();
		return;
	}
	if (pressedAny(pressed, Action::Confirm)) {
		sounds_.push_back(kGeonetZoomSound);
		zoomed_ = !zoomed_;
	}
	(void)held;
}

Result<GeonetArt> readGeonetArt(const fs::Tree &tree) {
	const auto read = [&]<typename T>(std::size_t n, Result<T> (*parse)(rom::Bytes)) -> Result<T> {
		auto bytes = tree.member(kGeonetArchive, n);
		auto out = bytes ? parse(*bytes) : std::unexpected(bytes.error());
		if (!out) {
			return std::unexpected(Error{std::format("{} member {}: {}", kGeonetArchive, n, out.error().message)});
		}
		return out;
	};
	auto tiles = read(kGeonetGridTiles, formats::g2d::readTiles);
	auto colors = read(kGeonetGridColors, formats::g2d::readPalettes);
	auto screen = read(kGeonetGridScreen, formats::g2d::readScreen);
	if (!tiles || !colors || !screen) {
		return std::unexpected(!tiles ? tiles.error() : !colors ? colors.error() : screen.error());
	}
	return GeonetArt{std::move(*tiles), std::move(*colors), std::move(*screen)};
}

render::Picture geonetPicture(const GeonetLook &look, const GeonetScreen &screen) {
	render::Picture out = blackScreen();
	drawLayer(out, look.art->gridScreen, look.art->gridTiles, look.art->gridColors.colors);
	const MenuArt &menu = *look.menu;
	const std::uint16_t ink = menu.windowColors[1], shadow = menu.windowColors[2];
	// The place window: the place chosen while it is asked about, or on the globe the place line with the place saved.
	const auto placeWindow = [&](const std::vector<GeonetName> &lines) {
		render::Picture window = menuWindow(menu, kPlaceWidth, kPlaceHeight);
		for (std::size_t i = 0; i < lines.size(); ++i) {
			writeLetters(window, *look.font, lines[i], kTileSize, kTileSize + kLine * static_cast<std::int64_t>(i), ink,
						 shadow);
		}
		pasteOpaque(out, window, frameAt(kPlaceColumn), frameAt(kPlaceRow));
	};
	const auto place = [&](std::uint8_t country, std::uint8_t region) {
		std::vector<GeonetName> lines{screen.countryName(country)};
		if (GeonetName r = screen.regionName(country, region); !r.empty()) {
			lines.push_back(std::move(r));
		}
		return lines;
	};
	if (screen.chosen() && (screen.phase() == GeonetPhase::YesNo || screen.text() == GeonetText::Save)) {
		placeWindow(place(screen.chosen()->first, screen.chosen()->second));
	} else if (screen.phase() == GeonetPhase::Globe && screen.country() != 0) {
		const auto &placeText = screen.setup().texts[static_cast<std::size_t>(GeonetText::Place)];
		std::vector<GeonetName> lines{characters(placeText)};
		for (GeonetName &l : place(screen.country(), screen.region())) {
			lines.push_back(std::move(l));
		}
		placeWindow(lines);
	}
	if (screen.phase() == GeonetPhase::Menu) {
		const auto &texts = screen.setup().texts;
		std::vector<std::vector<std::uint16_t>> rows;
		for (const GeonetText t : {GeonetText::SeeList, GeonetText::RegisterRow, GeonetText::Exit}) {
			rows.push_back(characters(texts[static_cast<std::size_t>(t)]));
		}
		pasteOpaque(out, scriptMenuPicture(menu, *look.font, rows, {.cursor = screen.cursor(), .wide = kMenuWidth}),
					frameAt(kMenuColumn), frameAt(kMenuRow));
	} else if (screen.phase() == GeonetPhase::YesNo) {
		pasteOpaque(out, yesNoPicture(menu, *look.font, look.yes, look.no, static_cast<std::uint8_t>(screen.cursor())),
					kYesNoAt[0], kYesNoAt[1]);
	} else if (screen.phase() == GeonetPhase::Countries || screen.phase() == GeonetPhase::Regions) {
		const ScriptMenuLook list{
			.cursor = screen.cursor(), .list = true, .top = screen.top(), .wide = kListWidth, .rows = kGeonetListRows};
		pasteOpaque(out, scriptMenuPicture(menu, *look.font, screen.rows(), list), frameAt(kListColumn),
					frameAt(kListRow));
	}
	if (screen.text()) {
		const render::Picture box = messagePicture(screen.message(), screen.box().page, *look.font, *look.text,
												   screen.buffers(), {}, screen.box().letters);
		pasteOpaque(out, box, kMessageBoxAt[0], kMessageBoxAt[1]);
	}
	return out;
}

// 517 opens Geonet over the field (field-menus.md, Geonet); unreadable, it closes at once so the script goes on.
void FieldMenus::openGeonet(const Game &game) {
	if (game.scripts().screen != script::Screen::Geonet) {
		geonet_.reset();  // a state loaded without 517's screen closes it
		return;
	}
	if (geonet_ || geonetEnded_) {
		return;
	}
	auto opened = readGeonet(game);
	if (!opened) {
		geonetEnded_ = std::optional<std::pair<std::uint8_t, std::uint8_t>>{};
		return;
	}
	geonet_ = std::move(*opened);
	geonetRegistered_.reset();
}

Result<GeonetScreen> FieldMenus::readGeonet(const Game &game) {
	if (!geonetArt_) {
		auto art = readGeonetArt(*tree_);
		if (!art) {
			return std::unexpected(art.error());
		}
		geonetArt_ = std::move(*art);
	}
	const rom::Image &image = tree_->image();
	auto arm9 = rom::codeAt(image, {std::nullopt, 0}, image.header().arm9.size);
	auto places = arm9 ? readGeonetPlaces(*arm9) : std::unexpected(arm9.error());
	if (!places) {
		return std::unexpected(places.error());
	}
	const auto bankOf = [&](std::uint16_t n) -> Result<std::vector<formats::Message>> {
		auto file = tree_->member(kBankArchive, n);
		return file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
	};
	auto texts = bankOf(kGeonetBank);
	auto countries = bankOf(kGeonetCountryBank);
	if (!texts || !countries || texts->size() < kGeonetTexts) {
		return std::unexpected(Error{"Geonet's banks 356 and 694: unreadable or too short"});
	}
	GeonetSetup setup;
	std::copy_n(texts->begin(), kGeonetTexts, setup.texts.begin());
	for (const formats::Message &m : *countries) {
		setup.countryNames.push_back(characters(m));
	}
	for (const GeonetRegions &r : places->regions) {
		auto names = bankOf(r.bank);
		if (!names) {
			return std::unexpected(names.error());
		}
		auto &list = setup.regionNames[r.country];
		for (const formats::Message &m : *names) {
			list.push_back(characters(m));
		}
	}
	setup.places = std::move(*places);
	const auto &record = game.scripts().geonet;
	setup.country = record ? record->country : 0;
	setup.region = record ? record->region : 0;
	setup.letterFrames = letterFrames_;
	return GeonetScreen(std::move(setup));
}

bool FieldMenus::stepGeonet(const input::Actions &pressed, const input::Actions &held) {
	geonet_->step(pressed, held);
	sounds_.insert(sounds_.end(), geonet_->sounds().begin(), geonet_->sounds().end());
	if (auto registered = geonet_->takeRegistered()) {
		geonetRegistered_ = registered;
	}
	if (geonet_->phase() == GeonetPhase::Ended) {
		geonet_.reset();
		geonetEnded_.emplace(geonetRegistered_);
	}
	return true;
}

}  // namespace pt::apps
