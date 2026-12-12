#include "apps/fame_screen.h"

#include <algorithm>
#include <cstring>
#include <string>

#include "apps/menu_draw.h"
#include "apps/play.h"
#include "convert/g2d.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;
namespace g2d = formats::g2d;

// dendou_demo.narc's members (field-menus.md, The Hall of Fame).
constexpr const char *kArchive = "graphic/dendou_demo.narc";
constexpr std::size_t kMemberBack = 0, kGroupBack = 1, kFrame = 2, kTiles = 3, kColors = 4;
constexpr const char *kTrainers = "poketool/trgra/trfgra.narc";
constexpr std::uint32_t kTrainerMembers = 5, kTrainerColors = 1, kTrainerCells = 2;
constexpr std::uint32_t kPictureSize = 80;
constexpr std::uint32_t kPictureHalf = kPictureSize / 2;

template <typename T>
Result<T> member(const fs::Tree &tree, const char *archive, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(archive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(bytes.error());
	if (!out) {
		return std::unexpected(
			Error{std::string(archive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

// The scene's frames after 176, as the registers and sprites change (tools/harness/menu_fame.py; field-menus.md, The
// Hall of Fame); the pictures show each change kPictureLag frames later.
constexpr std::uint32_t kPictureLag = 1;
// The fade in from black: a 16th every 2 frames.
constexpr std::uint32_t kFadeIn = 20 + kPictureLag, kFadeStepFrames = 2;
constexpr std::uint8_t kBlack = 16;
// Each member: its first frame, and the next member's that many frames later.
constexpr std::uint32_t kFirstMember = 56 + kPictureLag, kMemberFrames = 315;
// Within a member: the slide in, the cry, the three pieces of text, the leave (window and text) and the sprite hidden.
constexpr std::uint32_t kSlideFrames = 28, kCryAfter = 70, kLeaveAfter = 223, kHiddenAfter = 254;
constexpr std::array<std::uint32_t, 3> kTextAfter{71, 115, 156};
// The sprite's middle slides between these x, even members from the right, odd ones from the left; its row.
constexpr std::array<std::int32_t, 2> kEvenX{192, 72}, kOddX{64, 184};
constexpr std::int32_t kMemberY = 96;
// The window: 96 wide, its left edge sliding with the sprite; rows 32-160, which leave upward to -160.
constexpr std::int32_t kWindowWidth = 96, kWindowTop = 32, kWindowHeight = 128, kLeaveTop = -160;
constexpr std::array<std::int32_t, 2> kEvenLeft{-96, 24}, kOddLeft{352, 136};
constexpr std::int32_t kScreenRight = 256, kScreenBottom = 192;
// The text: a column 136 wide at x 120 for even members, 0 for odd ones; lines 16 apart; leaves 256 up.
constexpr std::int32_t kColumnWidth = 136, kEvenColumn = 120, kOddColumn = 0, kLine = 16, kTextLeave = 256;
constexpr std::int32_t kHeadingY = 16, kNameY = 48, kSpeciesY = 64, kTrainerY = 96, kOriginY = 112;
// Bank 351's entries.
constexpr std::size_t kHeading = 0, kSpeciesLine = 1, kTrainerLine = 4, kGroupTitle = 12, kGroupLine = 13;
// The group scene starts this many frames after the last member's first: the trainer rises from 232 to 104 while
// the window (88-168, 144 high) drops from -144 to 24; the window widens to the screen in 12 frames; then the two
// lines (at rows 4 and 172) and the members, one every 10 frames, each 8 steps of 2 frames.
constexpr std::uint32_t kGroupAfter = 257;
constexpr std::int32_t kTrainerX = 128, kTrainerFrom = 232, kTrainerTo = 104;
constexpr std::int32_t kGroupLeft = 88, kGroupRight = 168, kGroupHeight = 144, kGroupFrom = -144, kGroupTo = 24;
constexpr std::uint32_t kWidenAfter = 70, kWidenFrames = 12;
constexpr std::uint32_t kTitleAfter = 82, kGroupLineAfter = 85;
constexpr std::int32_t kTitleY = 4, kGroupLineY = 172;
constexpr std::uint32_t kLineUpAfter = 128, kLineUpEach = 10, kLineUpSteps = 8, kLineUpStepFrames = 2;
constexpr std::array<std::int32_t, 6> kLineUpX{160, 96, 192, 64, 224, 32}, kLineUpY{96, 96, 88, 88, 80, 80};
constexpr std::int32_t kLineUpFromLeft = -40, kLineUpFromRight = 296;
// A or B is read from 77 frames after the last member stands (measured with two members, tools/harness/menu_fame.py;
// for other counts a guess, O183); the window then closes 3 rows a frame for 24 frames from the fourth frame after
// the press, the screen fades to black in two steps, and the music fades for 30 frames.
constexpr std::uint32_t kReadyAfterLast = kLineUpSteps * kLineUpStepFrames + 77;
constexpr std::uint32_t kCloseAfter = 3 + kPictureLag, kCloseFrames = 24, kFadeOutAfter = 28, kMusicFade = 30;
constexpr std::int32_t kCloseStep = 3;
constexpr std::array<std::uint8_t, 2> kFadeOut{8, 16};
// The trainer's line's numbers (entry 13): the id in 5 digits with zeros, the hours in up to 3, the minutes in 2.
constexpr script::BufferNumber kIdDigits{0, 5, script::NumberPad::Zeros}, kHourDigits{0, 3, script::NumberPad::None},
	kMinuteDigits{0, 2, script::NumberPad::Zeros}, kLevelDigits{0, 3, script::NumberPad::None};
// Text colours: row 1's 1 and 2.
constexpr std::size_t kTextRow = 1, kInk = 1, kShadow = 2;
constexpr std::uint16_t kBufferGroup = 0x01;

// a + (b - a) x k / n, rounded down.
std::int32_t between(std::int32_t a, std::int32_t b, std::uint32_t k, std::uint32_t n) {
	const std::int64_t step = std::int64_t{b - a} * k;
	const auto d = static_cast<std::int64_t>(n);
	return a + static_cast<std::int32_t>(step >= 0 ? step / d : -((-step + d - 1) / d));
}

std::vector<std::uint16_t> digits(script::BufferNumber pad, std::uint32_t value) {
	pad.value = value;
	return paddedDigits(pad);
}

}  // namespace

Result<FameArt> readFameArt(const fs::Tree &tree) {
	auto tiles = member<g2d::Tiles>(tree, kArchive, kTiles, g2d::readTiles);
	auto memberBack = member<g2d::Screen>(tree, kArchive, kMemberBack, g2d::readScreen);
	auto groupBack = member<g2d::Screen>(tree, kArchive, kGroupBack, g2d::readScreen);
	auto frame = member<g2d::Screen>(tree, kArchive, kFrame, g2d::readScreen);
	auto colors = member<g2d::Palettes>(tree, kArchive, kColors, g2d::readPalettes);
	for (const auto *failed : {tiles ? nullptr : &tiles.error(), memberBack ? nullptr : &memberBack.error(),
							   groupBack ? nullptr : &groupBack.error(), frame ? nullptr : &frame.error(),
							   colors ? nullptr : &colors.error()}) {
		if (failed) {
			return std::unexpected(*failed);
		}
	}
	if (colors->colors.size() < (kTextRow + 1) * kRowColors) {
		return std::unexpected(Error{std::string(kArchive) + " member 4: fewer than two rows of colours"});
	}
	return FameArt{std::move(*tiles), std::move(*memberBack), std::move(*groupBack), std::move(*frame),
				   std::move(*colors)};
}

Result<formats::Image> trainerFront(const fs::Tree &tree, std::uint16_t trainerClass) {
	const std::size_t first = std::size_t{trainerClass} * kTrainerMembers;
	auto tiles = member<g2d::Tiles>(tree, kTrainers, first, g2d::readTiles);
	auto colors = member<g2d::Palettes>(tree, kTrainers, first + kTrainerColors, g2d::readPalettes);
	auto cells = member<g2d::Cells>(tree, kTrainers, first + kTrainerCells, g2d::readCells);
	if (!tiles || !colors || !cells) {
		return std::unexpected(!tiles ? tiles.error() : !colors ? colors.error() : cells.error());
	}
	// The picture is the class's first cell, drawn about its middle.
	auto image = convert::cellImage(*cells, 0, *tiles, *colors, {.half = kPictureHalf});
	if (!image) {
		return std::unexpected(Error{"trainer class " + std::to_string(trainerClass) + ": " + image.error().message});
	}
	return image;
}

FameScreen::FameScreen(std::array<formats::Message, kFameEntries> entries, std::vector<FameMember> members,
					   std::vector<std::uint16_t> trainerName, FameTrainer trainer)
	: entries_(std::move(entries)), members_(std::move(members)), trainerName_(std::move(trainerName)),
	  trainer_(std::move(trainer)) {}

std::uint32_t FameScreen::groupStart() const {
	const auto last = static_cast<std::uint32_t>(members_.empty() ? 0 : members_.size() - 1);
	return kFirstMember + kMemberFrames * last + kGroupAfter;
}

std::uint32_t FameScreen::groupReady() const {
	const auto last = static_cast<std::uint32_t>(members_.empty() ? 0 : members_.size() - 1);
	return groupStart() + kLineUpAfter + kLineUpEach * last + kReadyAfterLast;
}

void FameScreen::step(const input::Actions &pressed) {
	++frame_;
	cry_.reset();
	for (std::size_t m = 0; m < members_.size(); ++m) {
		if (frame_ == kFirstMember + kMemberFrames * m + kCryAfter) {
			cry_ = members_[m].species;
		}
	}
	using input::Action;
	const bool read = input::has(pressed, Action::Confirm) || input::has(pressed, Action::Cancel);
	if (!closed_ && frame_ >= groupReady() && read) {
		closed_ = frame_ + kCloseAfter;
	}
}

bool FameScreen::ended() const { return closed_ && frame_ >= *closed_ + kFadeOutAfter + kMusicFade; }

std::vector<FameLine> FameScreen::linesOf(std::size_t entry, const std::array<std::vector<std::uint16_t>, 4> &buffers,
										  std::int32_t left, std::int32_t width, std::int32_t y) const {
	std::vector<FameLine> out(1, FameLine{{}, left, width, y});
	for (const formats::Token &t : entries_.at(entry).tokens) {
		using Kind = formats::Token::Kind;
		if (t.kind == Kind::Character) {
			out.back().codes.push_back(t.code);
		} else if (t.kind == Kind::Layout && t.code == formats::text::newline) {
			out.push_back(FameLine{{}, left, width, y + kLine * static_cast<std::int32_t>(out.size())});
		} else if (t.kind == Kind::Command && t.code >> 8 == kBufferGroup && !t.params.empty() &&
				   t.params[0] < buffers.size()) {
			const auto &b = buffers[t.params[0]];
			out.back().codes.insert(out.back().codes.end(), b.begin(), b.end());
		}
	}
	return out;
}

void FameScreen::memberShot(FameShot &shot, std::size_t m, std::uint32_t at) const {
	const FameMember &member = members_[m];
	const bool even = m % 2 == 0;
	const std::uint32_t slid = std::min(at, kSlideFrames);
	const auto &xs = even ? kEvenX : kOddX;
	const auto &lefts = even ? kEvenLeft : kOddLeft;
	const std::int32_t left = between(lefts[0], lefts[1], slid, kSlideFrames);
	shot.window = {std::clamp(left, 0, kScreenRight), std::clamp(left + kWindowWidth, 0, kScreenRight), kWindowTop,
				   kWindowTop + kWindowHeight};
	std::int32_t textShift = 0;
	if (at >= kLeaveAfter) {
		const std::uint32_t left2 = std::min(at - kLeaveAfter, kSlideFrames);
		const std::int32_t top = between(kWindowTop, kLeaveTop, left2, kSlideFrames);
		shot.window.top = std::max(top, 0);
		shot.window.bottom = std::max(top + kWindowHeight, 0);
		textShift = between(0, -kTextLeave, left2, kSlideFrames);
	}
	if (at < kHiddenAfter) {
		shot.sprites.push_back({m, between(xs[0], xs[1], slid, kSlideFrames), kMemberY});
	}
	if (at >= kLeaveAfter + kSlideFrames) {
		return;  // the text is cleared
	}
	const std::int32_t column = even ? kEvenColumn : kOddColumn;
	const auto add = [&](std::size_t entry, const std::array<std::vector<std::uint16_t>, 4> &buffers, std::int32_t y) {
		for (FameLine &line : linesOf(entry, buffers, column, kColumnWidth, y + textShift)) {
			shot.lines.push_back(std::move(line));
		}
	};
	if (at >= kTextAfter[0]) {
		add(kHeading, {}, kHeadingY);
	}
	if (at >= kTextAfter[1]) {
		shot.lines.push_back({member.nickname, column, kColumnWidth, kNameY + textShift});
		const std::size_t line = kSpeciesLine + std::min<std::uint8_t>(member.gender, 2);
		add(line, {member.speciesName, digits(kLevelDigits, member.level)}, kSpeciesY);
	}
	if (at >= kTextAfter[2]) {
		add(kTrainerLine, {trainerName_}, kTrainerY);
		if (member.origin) {
			add(*member.origin, {member.place}, kOriginY);
		}
	}
}

void FameScreen::groupShot(FameShot &shot, std::uint32_t at) const {
	shot.group = true;
	const std::uint32_t risen = std::min(at, kSlideFrames);
	shot.trainerY = between(kTrainerFrom, kTrainerTo, risen, kSlideFrames);
	const std::int32_t top = between(kGroupFrom, kGroupTo, risen, kSlideFrames);
	shot.window = {kGroupLeft, kGroupRight, std::max(top, 0), std::max(top + kGroupHeight, 0)};
	if (at >= kWidenAfter) {
		const std::uint32_t widened = std::min(at - kWidenAfter, kWidenFrames);
		shot.window.left = between(kGroupLeft, 0, widened, kWidenFrames);
		shot.window.right = between(kGroupRight, kScreenRight - 1, widened, kWidenFrames);
	}
	if (at >= kTitleAfter) {
		for (FameLine &line : linesOf(kGroupTitle, {}, 0, kScreenRight, kTitleY)) {
			shot.lines.push_back(std::move(line));
		}
	}
	if (at >= kGroupLineAfter) {
		const std::array<std::vector<std::uint16_t>, 4> buffers{
			trainer_.name, digits(kIdDigits, trainer_.id), digits(kHourDigits, trainer_.hours),
			digits(kMinuteDigits, trainer_.minutes)};
		for (FameLine &line : linesOf(kGroupLine, buffers, 0, kScreenRight, kGroupLineY)) {
			shot.lines.push_back(std::move(line));
		}
	}
	for (std::size_t m = 0; m < members_.size() && m < kLineUpX.size(); ++m) {
		const std::uint32_t start = kLineUpAfter + kLineUpEach * static_cast<std::uint32_t>(m);
		if (at < start) {
			break;
		}
		const std::uint32_t steps = std::min((at - start) / kLineUpStepFrames, kLineUpSteps);
		const std::int32_t from = m % 2 == 0 ? kLineUpFromLeft : kLineUpFromRight;
		shot.sprites.push_back({m, between(from, kLineUpX[m], steps, kLineUpSteps), kLineUpY[m]});
	}
	if (closed_ && frame_ >= *closed_) {
		const auto closing = static_cast<std::int32_t>(std::min(frame_ - *closed_, kCloseFrames));
		shot.window.top = std::max(shot.window.top, kGroupTo + kCloseStep * closing);
		shot.window.bottom = std::min(shot.window.bottom, kGroupTo + kGroupHeight - kCloseStep * closing);
	}
}

FameShot FameScreen::shot() const {
	FameShot shot;
	const std::uint32_t faded = frame_ < kFadeIn ? 0 : (frame_ - kFadeIn) / kFadeStepFrames;
	shot.black = static_cast<std::uint8_t>(kBlack - std::min<std::uint32_t>(kBlack, faded));
	shot.window = {0, 0, 0, 0};
	if (frame_ >= groupStart()) {
		groupShot(shot, frame_ - groupStart());
	} else if (frame_ >= kFirstMember) {
		const std::uint32_t since = frame_ - kFirstMember;
		const std::size_t m = since / kMemberFrames;
		if (m < members_.size()) {
			memberShot(shot, m, since % kMemberFrames);
		}
	}
	if (closed_ && frame_ >= *closed_ + kFadeOutAfter) {
		const std::size_t step = (frame_ - *closed_ - kFadeOutAfter) / kFadeStepFrames;
		shot.black = kFadeOut[std::min(step, kFadeOut.size() - 1)];
	}
	return shot;
}

render::Picture famePicture(const FameLook &look, const FameScreen &screen) {
	const FameArt &art = *look.art;
	const FameShot shot = screen.shot();
	render::Picture out = blackScreen();
	drawLayer(out, art.frame, art.tiles, art.colors.colors);
	if (!shot.window.empty()) {
		// Inside the window the frame is not drawn: the backdrop and the sprites show.
		render::Picture inside = blackScreen();
		drawLayer(inside, shot.group ? art.groupBack : art.memberBack, art.tiles, art.colors.colors);
		const auto paste = [&](const formats::Image *image, std::int32_t x, std::int32_t y) {
			if (image && image->width == kPictureSize && image->height == kPictureSize) {
				const auto half = static_cast<std::int32_t>(kPictureHalf);
				pasteOpaque(inside, image->rgba, image->width, image->height, x - half, y - half);
			}
		};
		if (shot.trainerY) {
			paste(look.trainer, kTrainerX, *shot.trainerY);
		}
		for (const FameSprite &s : shot.sprites) {
			paste(s.member < look.pokemon.size() ? look.pokemon[s.member] : nullptr, s.x, s.y);
		}
		for (std::int32_t y = std::max(shot.window.top, 0); y < std::min(shot.window.bottom, kScreenBottom); ++y) {
			const std::int32_t from = std::max(shot.window.left, 0), to = std::min(shot.window.right, kScreenRight);
			if (to > from) {
				const std::size_t at = (static_cast<std::size_t>(y) * kScreenWidth + static_cast<std::size_t>(from)) *
									   render::kRgbaBytes;
				std::memcpy(&out.rgba[at], &inside.rgba[at], static_cast<std::size_t>(to - from) * render::kRgbaBytes);
			}
		}
	}
	if (look.font) {
		const std::uint16_t ink = art.colors.colors[kTextRow * kRowColors + kInk];
		const std::uint16_t shadow = art.colors.colors[kTextRow * kRowColors + kShadow];
		for (const FameLine &line : shot.lines) {
			const std::int64_t x = line.left + (line.width - lettersWidth(*look.font, line.codes)) / 2;
			writeLetters(out, *look.font, line.codes, x, line.y, ink, shadow);
		}
	}
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			const unsigned v = narrow8(out.rgba[i + c]);
			out.rgba[i + c] = widen5(v - (v * shot.black) / kBlendFull);
		}
	}
	return out;
}

}  // namespace pt::apps
