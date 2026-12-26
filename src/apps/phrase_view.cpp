#include "apps/phrase_view.h"

#include "apps/phrase_view_parts.h"

namespace pt::apps {

using namespace phrase_parts;

namespace {

template <typename T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(std::span<const std::uint8_t>)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(
			Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

Result<std::vector<formats::Message>> bank(const fs::Tree &tree, std::uint16_t n, const formats::Font &font,
										   std::size_t least) {
	auto file = tree.member("msgdata/pl_msg.narc", n);
	auto lines = file ? formats::readBank(*file, font.glyphs.size()) : std::unexpected(Error{file.error().message});
	if (lines && lines->size() < least) {
		return std::unexpected(Error{"bank " + std::to_string(n) + " is short"});
	}
	if (!lines) {
		return std::unexpected(Error{"bank " + std::to_string(n) + ": " + lines.error().message});
	}
	return lines;
}

}  // namespace

// A u16 of ARM9 at RAM address `at`.
Result<std::uint16_t> arm9u16(const rom::Image &image, std::uint32_t at) {
	if (at < kArm9Base) {
		return std::unexpected(Error{"the phrase lists: an address below ARM9"});
	}
	auto bytes = rom::codeAt(image, rom::CodeTable{std::nullopt, at - kArm9Base}, sizeof(std::uint16_t));
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	return rom::le16(*bytes, 0);
}

Result<std::array<std::vector<std::uint16_t>, kPhraseGroups>> readGroupLists(const rom::Image &image) {
	auto table = rom::codeAt(image, kGroupLists, kPhraseGroups * kListRowBytes);
	if (!table) {
		return std::unexpected(Error{"the phrase lists' table: " + table.error().message});
	}
	std::array<std::vector<std::uint16_t>, kPhraseGroups> out;
	for (std::size_t g = 0; g < kPhraseGroups; ++g) {
		std::uint32_t at = rom::le32(*table, g * kListRowBytes + kListAt);
		const std::uint32_t count = rom::le32(*table, g * kListRowBytes + kListCount);
		const std::uint32_t end = at + kMaxListBytes;
		while (out[g].size() < count) {
			auto entry = at < end ? arm9u16(image, at) : std::unexpected(Error{"a phrase list runs too long"});
			if (!entry) {
				return std::unexpected(entry.error());
			}
			at += kEntryBytes;
			if (*entry != kRun) {
				out[g].push_back(*entry);
				continue;
			}
			auto n = arm9u16(image, at);
			auto first = n ? arm9u16(image, at + kEntryBytes) : std::unexpected(n.error());
			if (!first || *n == 0) {
				return std::unexpected(first ? Error{"a phrase list's run of no words"} : first.error());
			}
			out[g].push_back(*first);
			at += kEntryBytes * (1U + *n);
		}
	}
	return out;
}

Result<PhraseArt> readPhraseArt(const fs::Tree &tree) {
	PhraseArt art;
	const std::array<std::pair<formats::g2d::Screen *, std::size_t>, 6> screens{
		{{&art.frame, kFrameScreen},
		 {&art.list, kListScreen},
		 {&art.backdrop, kBackdropScreen},
		 {&art.modes, kModeScreen},
		 {&art.buttons[0], kChosenButton},
		 {&art.buttons[1], kOtherButton}}};
	for (const auto &[into, n] : screens) {
		auto read = member<formats::g2d::Screen>(tree, n, formats::g2d::readScreen);
		if (!read) {
			return std::unexpected(read.error());
		}
		*into = std::move(*read);
	}
	const std::array<std::pair<formats::g2d::Tiles *, std::size_t>, 4> tiles{
		{{&art.frameTiles, kFrameTiles}, {&art.listTiles, kListTiles}, {&art.backdropTiles, kBackdropTiles},
		 {&art.modeTiles, kModeTiles}}};
	for (const auto &[into, n] : tiles) {
		auto read = member<formats::g2d::Tiles>(tree, n, formats::g2d::readTiles);
		if (!read) {
			return std::unexpected(read.error());
		}
		*into = std::move(*read);
	}
	auto cells = member<formats::g2d::Cells>(tree, kCells, formats::g2d::readCells);
	auto spriteTiles = cells ? member<formats::g2d::Tiles>(tree, kSpriteTiles, formats::g2d::readTiles)
							 : std::unexpected(cells.error());
	auto spriteColors = spriteTiles
							? member<formats::g2d::Palettes>(tree, kSpriteColors, formats::g2d::readPalettes)
							: std::unexpected(spriteTiles.error());
	if (!spriteColors) {
		return std::unexpected(spriteColors.error());
	}
	if (cells->cells.size() <= std::max({kSentenceFrame, kLeftArrow, kRightArrow, kPlateCursor, kWordCursor, kDownArrow, kUpArrow,
										 kGroupsCancelCursor})) {
		return std::unexpected(Error{std::string(kArchive) + ": too few cells"});
	}
	auto buttonCells = member<formats::g2d::Cells>(tree, kButtonCells, formats::g2d::readCells);
	auto buttonTiles = buttonCells ? member<formats::g2d::Tiles>(tree, kButtonTiles, formats::g2d::readTiles)
								   : std::unexpected(buttonCells.error());
	auto buttonColors = buttonTiles
							? member<formats::g2d::Palettes>(tree, kButtonColors, formats::g2d::readPalettes)
							: std::unexpected(buttonTiles.error());
	if (!buttonColors) {
		return std::unexpected(buttonColors.error());
	}
	if (buttonCells->cells.size() <= std::max(kUpButton, kDownButton)) {
		return std::unexpected(Error{std::string(kArchive) + ": too few button cells"});
	}
	art.buttonCells = std::move(*buttonCells);
	art.buttonTiles = std::move(*buttonTiles);
	art.buttonColors = std::move(*buttonColors);
	art.cells = std::move(*cells);
	art.spriteTiles = std::move(*spriteTiles);
	art.spriteColors = std::move(*spriteColors);
	auto colors = member<formats::g2d::Palettes>(tree, kColors, formats::g2d::readPalettes);
	auto modeColors = colors ? member<formats::g2d::Palettes>(tree, kModeColors, formats::g2d::readPalettes)
							 : std::unexpected(colors.error());
	if (!modeColors) {
		return std::unexpected(modeColors.error());
	}
	if (colors->colors.empty() || modeColors->colors.empty()) {
		return std::unexpected(Error{std::string(kArchive) + ": a palette with no colours"});
	}
	art.colors = std::move(colors->colors);
	art.modeColors = std::move(modeColors->colors);
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	if (!font) {
		return std::unexpected(Error{"the phrase screen's font: " + font.error().message});
	}
	art.font = std::move(*font);
	auto bf = tree.member("graphic/pl_font.narc", kButtonFont);
	auto bfont = bf ? formats::readFont(*bf) : std::unexpected(Error{bf.error().message});
	if (!bfont) {
		return std::unexpected(Error{"button font: " + bfont.error().message});
	}
	art.buttonFont = std::move(*bfont);
	auto menu = readMenuArt(tree);
	if (!menu) {
		return std::unexpected(Error{"the phrase screen's YES/NO window: " + menu.error().message});
	}
	art.menu = std::move(*menu);
	auto box = readMessageArt(tree);
	if (!box) {
		return std::unexpected(Error{"the phrase screen's message box: " + box.error().message});
	}
	art.box = std::move(*box);
	auto groups = bank(tree, kGroupBank, art.font, kLocked + 1);
	auto plates = groups ? bank(tree, kPlateBank, art.font, kCancel + 1) : std::unexpected(groups.error());
	auto lines = plates ? bank(tree, kLineBank, art.font, kLastLine + 1) : std::unexpected(plates.error());
	if (!lines) {
		return std::unexpected(lines.error());
	}
	art.groups = std::move(*groups);
	art.plates = std::move(*plates);
	art.lines = std::move(*lines);
	for (std::size_t kind = 0; kind < kSentenceBanks.size(); ++kind) {
		auto sentences = bank(tree, kSentenceBanks[kind], art.font, 1);
		if (!sentences) {
			return std::unexpected(sentences.error());
		}
		art.sentences[kind] = std::move(*sentences);
	}
	for (std::size_t b = 0; b < kWordBanks.size(); ++b) {
		auto words = bank(tree, kWordBanks[b], art.font, kWordCounts[b]);
		if (!words) {
			return std::unexpected(words.error());
		}
		art.words.push_back(std::move(*words));
	}
	auto lists = readGroupLists(tree.image());
	if (!lists) {
		return std::unexpected(lists.error());
	}
	art.lists = std::move(*lists);
	if (art.colors.size() < (kFirstKindRow + kPhraseSentenceKinds) * kRowColors) {
		return std::unexpected(Error{std::string(kArchive) + ": the palette has no row for the phrase's kind"});
	}
	for (const std::uint8_t k : {kQuitInk, kQuitShadow}) {
		art.menu.windowColors[k] = colorAt(art.colors, kQuitRow, k);
	}
	return art;
}

// The first id of word bank `bank` (the order of kWordBanks).
std::uint16_t firstId(std::size_t bank) {
	std::uint32_t first = 0;
	for (std::size_t b = 0; b < bank && b < kWordCounts.size(); ++b) {
		first += kWordCounts[b];
	}
	return static_cast<std::uint16_t>(first);
}

bool wordUnlocked(std::uint16_t id, std::size_t group, const PhraseLocks &locks) {
	if (group < kSpeciesGroups) {
		return id < locks.seen.size() && locks.seen[id];
	}
	if (group < kMoveGroups) {
		return locks.moves;
	}
	const std::uint16_t greetings = firstId(kGreetingsBank), trendy = firstId(kTrendyBank);
	if (group == kGreetingsGroup && id >= greetings && id < greetings + kGreetings) {
		return ((locks.greetings >> (id - greetings)) & 1U) != 0;
	}
	if (group == kTrendyGroup) {
		const unsigned n = id - trendy;
		return id >= trendy && n < kPhraseTrendyWords && ((locks.trendy >> n) & 1U) != 0;
	}
	return true;
}

std::vector<std::uint16_t> phraseWords(const PhraseArt &art, std::size_t group, const PhraseLocks &locks) {
	if (group >= art.lists.size()) {
		return {};
	}
	std::vector<std::uint16_t> out;
	for (const std::uint16_t id : art.lists[group]) {
		if (wordUnlocked(id, group, locks)) {
			out.push_back(id);
		}
	}
	return out;
}

std::array<bool, kPhraseLetters> phraseLetters(const PhraseArt &art, const PhraseView &view) {
	std::array<bool, kPhraseLetters> out{};
	for (std::size_t g = 0; g < kPhraseGroups; ++g) {
		if (!view.groups[g]) {
			continue;
		}
		for (const std::uint16_t id : phraseWords(art, g, view.locks)) {
			const formats::Message *word = wordText(art, id);
			const std::vector<std::uint16_t> codes = word != nullptr ? characters(*word) : std::vector<std::uint16_t>{};
			if (!codes.empty()) {
				out[phraseLetter(codes.front())] = true;
			}
		}
	}
	return out;
}

const formats::Message *phraseWordText(const PhraseArt &art, std::uint16_t id) { return wordText(art, id); }

std::size_t phraseLetter(std::uint16_t code) {
	return code >= kLetterA && code < kLetterA + kAlphabet ? std::size_t{code} - kLetterA : kAlphabet;
}

std::vector<std::uint16_t> phraseColors(const PhraseArt &art, std::size_t sentenceKind) {
	std::vector<std::uint16_t> out = art.colors;
	const std::size_t row = (kFirstKindRow + sentenceKind) * kRowColors;
	if (sentenceKind < kPhraseSentenceKinds && row + kRowColors <= art.colors.size()) {
		std::copy_n(art.colors.begin() + static_cast<std::ptrdiff_t>(row), kRowColors, out.begin());
	}
	return out;
}

std::size_t phraseSlots(const PhraseArt &art, std::uint16_t sentence, std::size_t sentenceKind) {
	if (sentenceKind >= art.sentences.size() || sentence >= art.sentences[sentenceKind].size()) {
		return 0;
	}
	const std::vector<formats::Token> &tokens = art.sentences[sentenceKind][sentence].tokens;
	return static_cast<std::size_t>(std::ranges::count_if(tokens, [](const formats::Token &t) {
		return t.kind == formats::Token::Kind::Command && t.code == kSlotCommand;
	}));
}

PhrasePlaces phrasePlaces(const PhraseArt &art, std::uint16_t sentence, std::size_t sentenceKind) {
	PhrasePlaces out;
	if (sentenceKind >= art.sentences.size() || sentence >= art.sentences[sentenceKind].size()) {
		return out;
	}
	std::int64_t x = kPhraseWindow.x, y = kPhraseWindow.y;
	for (const formats::Token &t : art.sentences[sentenceKind][sentence].tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			const std::uint16_t code = t.code;
			x += lettersWidth(art.font, std::span(&code, 1));
		} else if (t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline) {
			x = kPhraseWindow.x;
			y += kSentenceLine;
		} else if (t.kind == formats::Token::Kind::Command && t.code == kSlotCommand && !t.params.empty()) {
			if (t.params[0] < out.at.size()) {
				out.at[t.params[0]] = {static_cast<std::int32_t>(x + kSlotGap), static_cast<std::int32_t>(y)};
				out.count = std::max<std::size_t>(out.count, t.params[0] + 1U);
			}
			x += kSlotGap + kSlotWidth + kSlotGap;
		}
	}
	return out;
}

}  // namespace pt::apps
