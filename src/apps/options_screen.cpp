#include "apps/options_screen.h"

#include <algorithm>
#include <limits>
#include <string>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;
using sim::options::Row;

constexpr char kArchive[] = "graphic/config_gra.narc";
constexpr std::size_t kColorsMember = 0, kTilesMember = 1, kBarMember = 2;
constexpr std::size_t kWordsNeeded = 53;
// Bank 220 (options.md, Words): the title; each row's label, its first choice and its help, in the screen's order;
// the question and its answers.
constexpr std::size_t kTitle = 0, kQuestion = 49, kYes = 50, kNo = 51;
constexpr std::array<std::size_t, sim::options::kRows> kLabels{3, 6, 4, 5, 7, 8, 42};
constexpr std::array<std::size_t, sim::options::kSettings> kFirstChoice{10, 17, 13, 15, 19, 22};
constexpr std::array<std::size_t, sim::options::kRows> kHelp{43, 46, 44, 45, 47, 48, 52};
constexpr std::uint8_t kClose = static_cast<std::uint8_t>(Row::Close);
constexpr std::size_t kFill = 1;  // the backdrop's tile
// Where things are (options.md, The screen), in pixels on the screen.
constexpr std::int64_t kTitleX = 10, kHelpX = 4, kTitleY = 2, kRowsX = 8, kRowsY = 24, kRowStep = 16, kLabelX = 4,
					   kChoiceX = 100, kChoiceStep = 48, kButtonGap = 12, kFrameChoiceX = 148, kBarY = 24;
constexpr std::uint32_t kRowsColumns = 30, kRowsTiles = 14;
constexpr std::uint8_t kInk = 1, kShadow = 2, kChosenInk = 3, kChosenShadow = 4;

template <class T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

void paste(render::Picture &out, const render::Picture &in, std::int64_t x0, std::int64_t y0) {
	for (std::uint32_t y = 0; y < in.extent.height; ++y) {
		for (std::uint32_t x = 0; x < in.extent.width; ++x) {
			const std::size_t i = (std::size_t{y} * in.extent.width + x) * 4;
			const std::int64_t ox = x0 + x, oy = y0 + y;
			if (in.rgba[i + 3] == 0 || ox < 0 || oy < 0 || ox >= out.extent.width || oy >= out.extent.height) {
				continue;
			}
			std::copy_n(in.rgba.begin() + static_cast<std::ptrdiff_t>(i), 4,
						out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(oy) * out.extent.width + static_cast<std::size_t>(ox)) * 4));
		}
	}
}

std::vector<std::uint16_t> word(const OptionsArt &art, std::size_t n) {
	return n < art.words.size() ? characters(art.words[n]) : std::vector<std::uint16_t>{};
}

std::int64_t text(render::Picture &out, const OptionsArt &art, std::size_t n, std::int64_t x, std::int64_t y, bool chosen) {
	const auto codes = word(art, n);
	writeLetters(out, art.font, codes, x, y, art.menu.windowColors[chosen ? kChosenInk : kInk],
				 art.menu.windowColors[chosen ? kChosenShadow : kShadow]);
	return lettersWidth(art.font, codes);
}

void drawRow(render::Picture &out, const OptionsArt &art, const OptionsScreen &screen, std::size_t row) {
	const std::int64_t y = kRowsY + kRowStep * static_cast<std::int64_t>(row);
	text(out, art, kLabels[row], kRowsX + kLabelX, y, false);
	if (row >= sim::options::kSettings) {
		return;
	}
	const std::uint8_t value = screen.now.values[row];
	if (static_cast<Row>(row) == Row::Frame) {
		text(out, art, kFirstChoice[row] + value, kRowsX + kFrameChoiceX, y, true);
		return;
	}
	std::int64_t x = kChoiceX;
	for (std::uint8_t i = 0; i < sim::options::kChoices[row]; ++i) {
		const std::int64_t width = text(out, art, kFirstChoice[row] + i, kRowsX + x, y, i == value);
		x = static_cast<Row>(row) == Row::Buttons ? x + width + kButtonGap : x + kChoiceStep;
	}
}

// The question's letters, as the screen's art is not at hand when stepping: bank 220 message 49 has 32.
constexpr std::uint16_t kQuestionLetters = 32;

std::uint16_t questionFrames(const OptionsScreen &screen) {
	return static_cast<std::uint16_t>(kQuestionLetters * sim::options::letterFrames(screen.now.at(Row::TextSpeed)) + kOptionsAskAfter);
}

}  // namespace

Result<OptionsArt> readOptionsArt(const fs::Tree &tree) {
	OptionsArt art;
	auto colors = member<formats::g2d::Palettes>(tree, kColorsMember, formats::g2d::readPalettes);
	auto tiles = member<formats::g2d::Tiles>(tree, kTilesMember, formats::g2d::readTiles);
	auto bar = member<formats::g2d::Screen>(tree, kBarMember, formats::g2d::readScreen);
	if (!colors || !tiles || !bar) {
		return std::unexpected(!colors ? colors.error() : !tiles ? tiles.error() : bar.error());
	}
	if (colors->colors.size() < 16 || tiles->count() <= kFill) {
		return std::unexpected(Error{std::string(kArchive) + ": too few colours or tiles for the options screen"});
	}
	art.colors = std::move(colors->colors);
	art.tiles = std::move(*tiles);
	art.bar = std::move(*bar);
	auto menu = readMenuArt(tree, MenuStyle::Plain);
	if (!menu) {
		return std::unexpected(menu.error());
	}
	art.menu = std::move(*menu);
	for (std::uint8_t f = 0; f < kFrameStyles; ++f) {
		auto box = readMessageArt(tree, f);
		if (!box) {
			return std::unexpected(Error{"frame " + std::to_string(f) + ": " + box.error().message});
		}
		art.boxes[f] = std::move(*box);
	}
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	if (!font) {
		return std::unexpected(Error{"the options' font: " + font.error().message});
	}
	art.font = std::move(*font);
	auto bank = tree.member("msgdata/pl_msg.narc", kOptionsBank);
	auto words = bank ? formats::readBank(*bank, art.font.glyphs.size()) : std::unexpected(Error{bank.error().message});
	if (!words || words->size() < kWordsNeeded) {
		return std::unexpected(Error{"bank 220: " + (words ? std::string("fewer than 53 messages") : words.error().message)});
	}
	art.words = std::move(*words);
	return art;
}

OptionsScreen openOptionsScreen(std::uint16_t word) {
	const sim::options::Options o = sim::options::fromWord(word);
	OptionsScreen screen;
	screen.start = screen.now = o;
	return screen;
}

void stepOptionsScreen(OptionsScreen &screen, const input::Actions &pressed) {
	using input::Action;
	screen.sounds.clear();
	if (screen.kept) {
		return;
	}
	if (screen.question && !screen.asking) {
		++*screen.question;
		if (*screen.question >= questionFrames(screen)) {
			screen.asking = 0;
		}
		return;
	}
	if (screen.asking) {
		const std::uint8_t to = input::has(pressed, Action::Up) ? 0 : input::has(pressed, Action::Down) ? 1 : *screen.asking;
		if (to != *screen.asking) {
			screen.asking = to;
			screen.sounds.push_back(kOptionsMoveSound);
		} else if (input::has(pressed, Action::Confirm)) {
			screen.kept = *screen.asking == 0;
			screen.sounds.push_back(kOptionsMoveSound);
			if (*screen.kept) {
				screen.sounds.push_back(kOptionsKeepSound);
			}
		} else if (input::has(pressed, Action::Cancel)) {
			screen.kept = false;
			screen.sounds.push_back(kOptionsMoveSound);
		}
		return;
	}
	if (input::has(pressed, Action::Item)) {
		screen.controlsAsked = true;
		return;
	}
	const bool leave = input::has(pressed, Action::Cancel) || (input::has(pressed, Action::Confirm) && screen.row == kClose);
	if (leave) {
		if (screen.now == screen.start) {
			screen.sounds.push_back(kOptionsMoveSound);
			screen.kept = false;
		} else {
			screen.question = 0;
		}
		return;
	}
	if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
		const auto step = input::has(pressed, Action::Up) ? sim::options::kRows - 1 : 1;
		screen.row = static_cast<std::uint8_t>((screen.row + step) % sim::options::kRows);
		screen.sounds.push_back(kOptionsMoveSound);
	} else if ((input::has(pressed, Action::Left) || input::has(pressed, Action::Right)) && screen.row < kClose) {
		const std::uint8_t count = sim::options::kChoices[screen.row];
		std::uint8_t &v = screen.now.values[screen.row];
		v = static_cast<std::uint8_t>((v + (input::has(pressed, Action::Left) ? count - 1 : 1)) % count);
		screen.sounds.push_back(kOptionsMoveSound);
	}
}

std::uint16_t optionsWordAfter(const OptionsScreen &screen, std::uint16_t word) {
	return screen.kept.value_or(false) ? sim::options::toWord(screen.now, word) : word;
}

render::Picture optionsPicture(const OptionsArt &art, const OptionsScreen &screen) {
	render::Picture out{{256, 192}, std::vector<std::uint8_t>(256 * 192 * 4)};
	for (std::uint32_t y = 0; y < 192; ++y) {
		for (std::uint32_t x = 0; x < 256; ++x) {
			const std::uint8_t v = art.tiles.pixel(kFill, x % 8, y % 8);
			putPixel15(out, x, y, art.colors[v < art.colors.size() ? v : 0]);
		}
	}
	const auto title = word(art, kTitle);
	writeLetters(out, art.font, title, kTitleX, kTitleY, art.menu.windowColors[kInk], art.menu.windowColors[kShadow]);
	if (!screen.hint.empty()) {
		const std::int64_t hintX = 256 - kTitleX - lettersWidth(art.font, screen.hint);
		writeLetters(out, art.font, screen.hint, hintX, kTitleY, art.menu.windowColors[kInk],
					 art.menu.windowColors[kShadow]);
	}
	paste(out, menuWindow(art.menu, kRowsColumns, kRowsTiles), kRowsX - 8, kRowsY - 8);
	for (std::size_t row = 0; row < sim::options::kRows; ++row) {
		drawRow(out, art, screen, row);
	}
	const MessageArt &box = art.boxes[std::min<std::size_t>(screen.now.at(Row::Frame), kFrameStyles - 1)];
	const std::size_t help = screen.question ? kQuestion : kHelp[screen.row];
	const std::size_t shown = screen.question && !screen.asking
								  ? std::size_t{*screen.question} / sim::options::letterFrames(screen.now.at(Row::TextSpeed)) + 1u
								  : std::numeric_limits<std::size_t>::max();
	// The help line starts 4 pixels into its window: the letters are moved over the empty box.
	const render::Picture empty = messagePicture(formats::Message{}, 0, art.font, box);
	const render::Picture full = messagePicture(art.words[help], 0, art.font, box, {}, {}, shown);
	paste(out, empty, kMessageBoxAt[0], kMessageBoxAt[1]);
	render::Picture letters{full.extent, std::vector<std::uint8_t>(full.rgba.size())};
	for (std::size_t i = 0; i < full.rgba.size(); i += 4) {
		if (!std::equal(full.rgba.begin() + static_cast<std::ptrdiff_t>(i), full.rgba.begin() + static_cast<std::ptrdiff_t>(i + 4),
						empty.rgba.begin() + static_cast<std::ptrdiff_t>(i))) {
			std::copy_n(full.rgba.begin() + static_cast<std::ptrdiff_t>(i), 4, letters.rgba.begin() + static_cast<std::ptrdiff_t>(i));
		}
	}
	paste(out, letters, kMessageBoxAt[0] + kHelpX, kMessageBoxAt[1]);
	render::Picture bar{{256, 32}, std::vector<std::uint8_t>(256 * 32 * 4)};
	drawLayer(bar, art.bar, art.tiles, art.colors);
	paste(out, bar, 0, kBarY + kRowStep * screen.row);
	if (screen.asking) {
		paste(out, yesNoPicture(art.menu, art.font, word(art, kYes), word(art, kNo), *screen.asking), kYesNoAt[0], kYesNoAt[1]);
	}
	return out;
}

}  // namespace pt::apps
