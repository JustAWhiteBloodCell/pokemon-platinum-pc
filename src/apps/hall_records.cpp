#include "apps/hall_records.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

#include "apps/menu_draw.h"
#include "apps/pointing.h"
#include "formats/species.h"
#include "sim/battle/party.h"

namespace pt::apps {

namespace {

using input::Action;

constexpr char kArchive[] = "graphic/dendou_pc.narc";
constexpr std::uint16_t kTextBank = 352, kMonthBank = 414, kMoveBank = 647;
constexpr std::size_t kMonths = 12;
enum class Entry : std::uint8_t { Title, Level, Trainer, Count };

constexpr std::int64_t kTile = 8, kLine = 16;
// The two windows, in tiles: the title's at (1, 1) and the lines' at (1, 19).
constexpr std::uint32_t kColumns = 30, kTitleRows = 2, kLineRows = 4;
constexpr std::int64_t kTextX = kTile, kTitleY = kTile, kLinesTop = 19 * kTile;
// The first line: the nickname, "/", the species, the gender's sign, the level's word and its number's right end.
constexpr std::int64_t kSlashX = 80, kSpeciesX = 102, kSignX = 182, kLevelX = 202, kLevelEnd = 243;
constexpr std::uint16_t kSlash = 0x1B1;
constexpr std::int64_t kMoveX = 104;  // the moves' second column
constexpr std::size_t kInk = 1, kShadow = 2;

constexpr std::array<std::array<std::int64_t, 2>, kHallMembers> kPlaces{
	{{120, 56}, {40, 56}, {200, 56}, {136, 112}, {216, 112}, {56, 112}}};
constexpr std::int64_t kHalfWide = 40, kHalfHigh = 28;  // what the mouse takes for a member
constexpr std::int64_t kSpriteHalf = assets::kSpriteSize / 2;

// The sounds: a press of A, and B's.
constexpr std::uint16_t kChooseSound = 0x5DC, kLeaveSound = 0x60E;

// Frames from the press, as the game's (tools/harness/hall_records.py): the title and the lines go, then the pictures;
// after the time the game loads the next ones for, they show, then the title and the lines.
constexpr std::uint16_t kTextGone = 4, kMembersGone = 8, kTitleAfter = 3, kLinesAfter = 4;
constexpr std::uint16_t kTurnCry = 11;
constexpr std::uint16_t kOpenFrames = 20, kOpenEach = 5;  // black before the fade in, and more for each member
constexpr std::uint16_t kOpenCry = 24;
constexpr std::uint16_t kFadeOut = 3, kClosed = 20, kStepFrames = 2;
constexpr std::array<std::uint8_t, 6> kIn{13, 10, 8, 5, 2, 0}, kOut{2, 5, 7, 10, 13, 16};

rom::Result<std::vector<formats::Message>> bankOf(const fs::Tree &tree, std::uint16_t n, std::size_t glyphs, std::size_t least) {
	auto bytes = tree.member(kBankArchive, n);
	auto bank = bytes ? formats::readBank(*bytes, glyphs) : std::unexpected(rom::Error{bytes.error().message});
	if (!bank || bank->size() < least) {
		return std::unexpected(rom::Error{"the Hall of Fame's records: bank " + std::to_string(n) + " does not read"});
	}
	return bank;
}

constexpr std::uint16_t kNameEnd = 0xFFFF;
// A name in the save's codes, to its end mark.
template <std::size_t N>
std::vector<std::uint16_t> nameOf(const std::array<std::uint16_t, N> &codes) {
	return {codes.begin(), std::ranges::find(codes, kNameEnd)};
}

sim::battle::Battler battlerOf(const formats::FameMember &m) {
	sim::battle::Battler b;
	b.species = m.species;
	b.personality = m.personality;
	return b;
}

std::optional<bool> femaleOf(const formats::FameMember &m, const sim::battle::Data *data) {
	const std::uint8_t gender = data ? sim::battle::genderOf(battlerOf(m), *data) : formats::kGenderless;
	return gender == formats::kGenderless ? std::nullopt : std::optional(gender == formats::kFemale);
}

// A member that is not chosen, halfway to what is under the members: they do not show through each other.
void pasteHalf(render::Picture &out, const render::Picture &under, const formats::Image &image, std::int64_t left, std::int64_t top) {
	for (std::uint32_t y = 0; y < image.height; ++y) {
		for (std::uint32_t x = 0; x < image.width; ++x) {
			const std::size_t from = (std::size_t{y} * image.width + x) * render::kRgbaBytes;
			const std::int64_t px = left + x, py = top + y;
			if (image.rgba[from + 3] == 0 || px < 0 || py < 0 || px >= kScreenWidth || py >= kScreenHeight) {
				continue;
			}
			const std::size_t to = static_cast<std::size_t>(py * kScreenWidth + px) * render::kRgbaBytes;
			for (std::size_t c = 0; c < render::kColorChannels; ++c) {
				out.rgba[to + c] = widen5((narrow8(image.rgba[from + c]) + narrow8(under.rgba[to + c])) / 2);
			}
		}
	}
}

}  // namespace

rom::Result<HallArt> readHallArt(const fs::Tree &tree, std::size_t glyphs) {
	const auto read = [&]<typename T>(std::size_t n, rom::Result<T> (*parse)(rom::Bytes)) -> rom::Result<T> {
		auto bytes = tree.member(kArchive, n);
		auto out = bytes ? parse(*bytes) : std::unexpected(rom::Error{bytes.error().message});
		if (!out) {
			return std::unexpected(rom::Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
		}
		return out;
	};
	auto back = read(0, formats::g2d::readScreen);
	auto tiles = back ? read(1, formats::g2d::readTiles) : std::unexpected(back.error());
	auto colors = tiles ? read(2, formats::g2d::readPalettes) : std::unexpected(tiles.error());
	auto texts = colors ? bankOf(tree, kTextBank, glyphs, static_cast<std::size_t>(Entry::Count)) : std::unexpected(colors.error());
	auto months = texts ? bankOf(tree, kMonthBank, glyphs, kMonths) : std::unexpected(texts.error());
	auto moves = months ? bankOf(tree, kMoveBank, glyphs, 1) : std::unexpected(months.error());
	if (!moves) {
		return std::unexpected(moves.error());
	}
	return HallArt{std::move(*back), std::move(*tiles), std::move(*colors), std::move(*texts), std::move(*months), std::move(*moves)};
}

std::optional<std::size_t> hallMemberAt(std::array<int, 2> pixel, std::size_t count) {
	for (std::size_t n = 0; n < std::min(count, kHallMembers); ++n) {
		const auto [x, y] = kPlaces[n];
		if (pixel[0] >= x - kHalfWide && pixel[0] < x + kHalfWide && pixel[1] >= y - kHalfHigh && pixel[1] < y + kHalfHigh) {
			return n;
		}
	}
	return std::nullopt;
}

namespace {

void writeText(render::Picture &out, const HallLook &look, std::span<const std::uint16_t> codes, std::int64_t x, std::int64_t y) {
	writeLetters(out, look.party->font, codes, x, y, look.menu->windowColors[kInk], look.menu->windowColors[kShadow]);
}

const formats::Message &textOf(const HallArt &art, Entry n) { return art.texts[static_cast<std::size_t>(n)]; }

// The members over everything else, the chosen one in front and then the lower number.
void drawMembers(render::Picture &out, const HallLook &look, std::size_t count, std::size_t chosen) {
	const render::Picture under = out;
	const auto paste = [&](std::size_t n) {
		if (n >= look.sprites.size() || !look.sprites[n]) {
			return;
		}
		const formats::Image &image = look.sprites[n]->picture;
		const std::int64_t left = kPlaces[n][0] - kSpriteHalf, top = kPlaces[n][1] - kSpriteHalf;
		if (n == chosen) {
			pasteOpaque(out, image.rgba, image.width, image.height, left, top);
		} else {
			pasteHalf(out, under, image, left, top);
		}
	};
	for (std::size_t n = count; n-- > 0;) {
		if (n != chosen) {
			paste(n);
		}
	}
	if (chosen < count) {
		paste(chosen);
	}
}

// The chosen member's lines, or its moves.
void drawLines(render::Picture &out, const HallLook &look, const formats::FameMember &m, bool moves) {
	const HallArt &art = *look.art;
	const formats::Font &font = look.party->font;
	const auto write = [&](std::span<const std::uint16_t> codes, std::int64_t x, std::int64_t y) { writeText(out, look, codes, x, y); };
	if (moves) {
		// The first empty move ends the list.
		for (std::size_t n = 0; n < m.moves.size() && m.moves[n] != 0; ++n) {
			if (m.moves[n] < art.moves.size()) {
				write(characters(art.moves[m.moves[n]]), n % 2 == 0 ? kTextX : kMoveX, kLinesTop + static_cast<std::int64_t>(n / 2) * kLine);
			}
		}
		return;
	}
	write(nameOf(m.nickname), kTextX, kLinesTop);
	write(std::array{kSlash}, kSlashX, kLinesTop);
	if (m.species < look.species.size()) {
		write(characters(look.species[m.species]), kSpeciesX, kLinesTop);
	}
	if (const auto female = femaleOf(m, look.data)) {
		drawGenderSign(out, *look.party, *female, kSignX, kLinesTop);
	}
	write(characters(textOf(art, Entry::Level)), kLevelX, kLinesTop);
	const std::vector<std::uint16_t> level = numberCodes(m.level);
	write(level, kLevelEnd - lettersWidth(font, level), kLinesTop);
	std::vector<std::uint16_t> trainer = characters(textOf(art, Entry::Trainer));
	std::ranges::copy(nameOf(m.trainerName), std::back_inserter(trainer));
	write(trainer, kTextX, kLinesTop + kLine);
}

}  // namespace

render::Picture hallPicture(const HallLook &look, const formats::FameEntry &entry, const HallShown &shown) {
	const HallArt &art = *look.art;
	render::Picture out = blackScreen();
	drawLayer(out, art.back, art.tiles, art.colors.colors);
	const std::size_t count = std::min(entry.members.size(), kHallMembers);
	pasteOpaque(out, menuWindow(*look.menu, kColumns, kTitleRows), 0, 0);
	if (shown.title) {
		constexpr std::uint32_t kCentury = 2000;
		const std::size_t month = entry.date.month;
		const std::array buffers{numberCodes(entry.number), numberCodes(kCentury + entry.date.year),
								 month >= 1 && month <= kMonths ? characters(art.months[month - 1]) : std::vector<std::uint16_t>{},
								 numberCodes(entry.date.day)};
		writeText(out, look, characters(textOf(art, Entry::Title), buffers), kTextX, kTitleY);
	}
	pasteOpaque(out, menuWindow(*look.menu, kColumns, kLineRows), 0, kLinesTop - kTile);
	if (shown.lines && shown.member < count) {
		drawLines(out, look, entry.members[shown.member], shown.moves);
	}
	if (shown.members) {
		drawMembers(out, look, count, shown.member);
	}
	return out;
}

rom::Result<void> HallRecords::open(const fs::Tree &tree, std::vector<formats::FameEntry> entries,
									const sim::battle::Data *data, std::size_t glyphs) {
	if (!art_) {
		auto art = readHallArt(tree, glyphs);
		if (!art) {
			return std::unexpected(art.error());
		}
		art_ = std::move(*art);
	}
	tree_ = &tree;
	data_ = data;
	entries_ = std::move(entries);
	std::erase_if(entries_, [](const formats::FameEntry &e) { return e.members.empty(); });
	state_.emplace();
	drawn_.reset();
	if (entries_.empty()) {
		enter(Stage::Ended);
	} else {
		takeSprites(0);
	}
	return {};
}

void HallRecords::takeSprites(std::size_t entry) {
	sprites_.clear();
	for (const formats::FameMember &m : entries_[entry].members) {
		auto sprite = assets::pokemonSprite(*tree_, {.species = m.species, .female = femaleOf(m, data_).value_or(false),
													 .shiny = sim::battle::isShiny(m.personality, m.trainerId), .form = m.form,
													 .personality = m.personality});
		sprites_.push_back(sprite ? std::optional(std::move(*sprite)) : std::nullopt);
	}
}

void HallRecords::enter(Stage stage) {
	state_->stage = stage;
	state_->frames = 0;
}

void HallRecords::turn(std::size_t entry, std::size_t member) {
	State &s = *state_;
	s.from = s.entry;
	s.fromMember = s.member;
	s.entry = entry;
	s.member = member;
	enter(Stage::Turning);
}

// The frames the game loads the next pictures for: 29 for six, 11 for two.
std::uint16_t HallRecords::loadFrames() const {
	return static_cast<std::uint16_t>(2 + (9 * entries_[state_->entry].members.size() + 1) / 2);
}

void HallRecords::step(const input::Actions &pressed, const input::Pointer &pointer, std::vector<std::uint16_t> &sounds) {
	if (!state_) {
		return;
	}
	State &s = *state_;
	s.cry.reset();
	++s.frames;
	const auto members = [&](std::size_t entry) { return entries_[entry].members.size(); };
	switch (s.stage) {
	case Stage::Opening:
		if (s.frames == kOpenCry) {
			s.cry = entries_[0].members[0].species;
		}
		if (s.frames >= kOpenFrames + kOpenEach * members(0) + kIn.size() * kStepFrames) {
			enter(Stage::Show);
		}
		return;
	case Stage::Turning:
		if (s.frames == kTurnCry) {
			s.cry = entries_[s.entry].members[s.member].species;
		}
		if (s.frames == kMembersGone) {
			takeSprites(s.entry);
		}
		if (s.frames >= kMembersGone + loadFrames() + kLinesAfter) {
			enter(Stage::Show);
		}
		return;
	case Stage::Closing:
		if (s.frames >= kClosed) {
			enter(Stage::Ended);
		}
		return;
	case Stage::Ended:
		return;
	case Stage::Show:
		break;
	}
	const bool several = entries_.size() > 1;
	const std::size_t older = (s.entry + 1) % entries_.size(), newer = (s.entry + entries_.size() - 1) % entries_.size();
	bool choose = input::has(pressed, Action::Confirm), left = input::has(pressed, Action::Left),
		 right = input::has(pressed, Action::Right);
	const auto pixel = pointing::pixel(pointer);
	if (pointer.clicked && pixel) {
		// Ours: a member is chosen by a click, the chosen one's lines turn, and the title's two halves turn the entries.
		const auto member = hallMemberAt(*pixel, members(s.entry));
		if ((*pixel)[1] < static_cast<int>(kTile * (kTitleRows + 1))) {
			((*pixel)[0] < static_cast<int>(kScreenWidth / 2) ? left : right) = true;
		} else if ((*pixel)[1] >= static_cast<int>(kLinesTop - kTile) || member == s.member) {
			choose = true;
		} else if (member) {
			s.member = *member;
			s.cry = entries_[s.entry].members[s.member].species;
			return;
		}
	}
	if (input::has(pressed, Action::Cancel)) {
		sounds.push_back(kLeaveSound);
		enter(Stage::Closing);
	} else if (choose) {
		sounds.push_back(kChooseSound);
		s.moves = !s.moves;
	} else if (left && several) {
		turn(older, 0);
	} else if (right && several) {
		turn(newer, 0);
	} else if (input::has(pressed, Action::Up) && s.member > 0) {
		s.cry = entries_[s.entry].members[--s.member].species;
	} else if (input::has(pressed, Action::Up) && several) {
		turn(older, members(older) - 1);
	} else if (input::has(pressed, Action::Down) && s.member + 1 < members(s.entry)) {
		s.cry = entries_[s.entry].members[++s.member].species;
	} else if (input::has(pressed, Action::Down) && several) {
		turn(newer, 0);
	}
}

HallShown HallRecords::shown() const {
	const State &s = *state_;
	if (s.stage != Stage::Turning) {
		return {s.entry, s.member, s.moves, true, true, true};
	}
	if (s.frames < kMembersGone) {
		const bool text = s.frames < kTextGone;
		return {s.from, s.fromMember, s.moves, text, true, text};
	}
	const std::uint16_t shows = static_cast<std::uint16_t>(kMembersGone + loadFrames());
	return {s.entry, s.member, s.moves, s.frames >= shows + kTitleAfter, s.frames >= shows, false};
}

std::uint8_t HallRecords::black() const {
	const State &s = *state_;
	if (s.stage == Stage::Ended) {
		return kBlendFull;
	}
	const bool in = s.stage == Stage::Opening;
	if (!in && s.stage != Stage::Closing) {
		return 0;
	}
	const std::size_t from = in ? kOpenFrames + kOpenEach * entries_[0].members.size() : kFadeOut;
	if (s.frames < from) {
		return in ? std::uint8_t{kBlendFull} : std::uint8_t{0};
	}
	const std::array<std::uint8_t, 6> &steps = in ? kIn : kOut;
	return steps[std::min((s.frames - from) / kStepFrames, steps.size() - 1)];
}

bool HallRecords::changed() {
	const HallShown now = shown();
	return std::exchange(drawn_, now) != now;
}

render::Picture HallRecords::picture(HallLook look) const {
	look.art = &*art_;
	look.sprites = sprites_;
	look.data = data_;
	const HallShown now = shown();
	return now.entry < entries_.size() ? hallPicture(look, entries_[now.entry], now) : blackScreen();
}

}  // namespace pt::apps
