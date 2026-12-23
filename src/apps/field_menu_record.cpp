#include "apps/field_menu_record.h"

#include <algorithm>

#include "apps/field_menu.h"
#include "apps/menu_draw.h"
#include "apps/play.h"

namespace pt::apps {

namespace {

// Where the texts go in the window, from its top left (the explainer's reading of overlay 6's tables, `likely`; the
// harness's screenshot shows the same layout): the title and its line centred on kCentre, the categories' names at
// kCategoryX from kFirstRowY, a row kRowStep apart, the headings at kHeadingY, each column ending at its x.
constexpr std::int64_t kCentre = 120, kTitleY = 0, kSubtitleY = 16, kHeadingY = 40, kCategoryX = 8, kFirstRowY = 56,
					   kRowStep = 16;
constexpr std::array<std::int64_t, kRecordPlaceCount> kColumnEnds{112, 152, 192, 232};
constexpr std::uint8_t kBufferGroup = 0x01;

// The message's letters, a buffer command (group 0x01) replaced by `buffer`'s.
std::vector<std::uint16_t> filled(const formats::Message &message, const std::vector<std::uint16_t> &buffer) {
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == kBufferGroup) {
			out.insert(out.end(), buffer.begin(), buffer.end());
		}
	}
	return out;
}

}  // namespace

render::Picture contestRecordPicture(const MenuArt &art, const MessageArt &text, const formats::Font &font,
									 std::span<const formats::Message> bank,
									 const std::vector<std::uint16_t> &playerName, const ContestRecordCounts &counts) {
	render::Picture out = menuWindow(art, kRecordColumns, kRecordRows);
	const std::uint16_t ink = text.windowColors[1], shadow = text.windowColors[2];
	const auto entry = [&](std::size_t n) { return n < bank.size() ? bank[n] : formats::Message{}; };
	const auto write = [&](const std::vector<std::uint16_t> &codes, std::int64_t x, std::int64_t y) {
		writeLetters(out, font, codes, kTileSize + x, kTileSize + y, ink, shadow);
	};
	const auto centred = [&](const std::vector<std::uint16_t> &codes, std::int64_t y) {
		write(codes, kCentre - lettersWidth(font, codes) / 2, y);
	};
	const auto ending = [&](const std::vector<std::uint16_t> &codes, std::int64_t x, std::int64_t y) {
		write(codes, x - lettersWidth(font, codes), y);
	};
	centred(filled(entry(kRecordTitle), playerName), kTitleY);
	centred(characters(entry(kRecordSubtitle)), kSubtitleY);
	for (std::size_t place = 0; place < kRecordPlaceCount; ++place) {
		ending(characters(entry(kRecordPlaces + place)), kColumnEnds[place], kHeadingY);
	}
	for (std::size_t category = 0; category < kRecordCategoryCount; ++category) {
		const std::int64_t y = kFirstRowY + kRowStep * static_cast<std::int64_t>(category);
		write(characters(entry(kRecordCategories + category)), kCategoryX, y);
		for (std::size_t place = 0; place < kRecordPlaceCount; ++place) {
			const std::size_t cell = kRecordPlaceCount * category + place;
			const auto number = numberCodes(std::min(counts[cell], kRecordMost));
			ending(filled(entry(kRecordCells + cell), number), kColumnEnds[place], y);
		}
	}
	return out;
}

// 278 shows the record over the field (field-menus.md, The contest record): the save's counts, or zeros without one.
void FieldMenus::openContestRecord(const Game &game) {
	if (game.scripts().screen != script::Screen::ContestRecord) {
		recordPicture_.reset();  // a state loaded without 278's screen closes it
		return;
	}
	if (recordPicture_ || recordClosed_) {
		return;
	}
	auto file = tree_->member(kBankArchive, kRecordBank);
	auto bank = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
	const formats::Save *save = game.startSave();
	static_assert(formats::contestRecordCounts == std::tuple_size_v<ContestRecordCounts>);
	ContestRecordCounts counts{};
	if (save) {
		std::ranges::copy(save->contestRecord, counts.begin());
	}
	std::vector<std::uint16_t> name(game.playerName().begin(),
									std::ranges::find(game.playerName(), script::kNameEnd));
	recordPicture_ = contestRecordPicture(menu_, text_, font_, bank ? std::span<const formats::Message>(*bank)
															 : std::span<const formats::Message>{},
										  name, counts);
	recordTexture_.reset();
}

bool FieldMenus::stepContestRecord(const input::Actions &pressed) {
	if (input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Cancel)) {
		recordPicture_.reset();
		recordTexture_.reset();
		recordClosed_ = true;
	}
	return true;
}

}  // namespace pt::apps
