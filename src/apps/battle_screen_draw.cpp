// The battle screens' pictures: the message box, the command and move menus, the question and the party.

#include "apps/battle_screen.h"

#include "apps/menu_draw.h"
#include "apps/party_medicine.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <ranges>
#include <string>
#include <span>
#include <string_view>
#include <utility>

#include "sim/options.h"

#include "apps/battle_screen_parts.h"

namespace pt::apps {

using namespace battle_parts;

namespace {

void putPixel(render::Picture &out, std::int64_t x, std::int64_t y, const std::array<std::uint8_t, 4> &c) {
	if (x >= 0 && y >= 0 && x < out.extent.width && y < out.extent.height) {
		std::ranges::copy(c, out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y) * out.extent.width + static_cast<std::size_t>(x)) * 4));
	}
}

// The foe's trainer's place, the picture's top left, and how far right of it they are `off` frames before they reach it
// (battle-view.md, Trainers' lines).
constexpr std::int64_t kTrainerLeft = 184, kTrainerTop = 10, kTrainerStep = 5;

void drawTrainer(render::Picture &out, const formats::Image &trainer, std::uint32_t off) {
	const std::int64_t left = kTrainerLeft + kTrainerStep * (off / 2);
	for (std::uint32_t y = 0; y < trainer.height; ++y) {
		for (std::uint32_t x = 0; x < trainer.width; ++x) {
			const std::uint8_t *p = &trainer.rgba[(std::size_t{y} * trainer.width + x) * 4];
			if (p[3] != 0) {
				putPixel(out, left + x, kTrainerTop + y, {p[0], p[1], p[2], 255});
			}
		}
	}
}

// What the picture draws text with: ink and shadow colours over what is there.
struct Pen {
	render::Picture &out;
	const formats::Font &font;
	std::array<std::uint8_t, 4> ink, shadow;

	// Returns the x after the text.
	std::int64_t write(std::span<const std::uint16_t> codes, std::int64_t x, std::int64_t y) const {
		for (const std::uint16_t code : codes) {
			if (code < 1 || code > font.glyphs.size()) {
				continue;
			}
			const std::size_t g = code - 1u;
			for (int gy = 0; gy < formats::Font::cell; ++gy) {
				for (int gx = 0; gx < formats::Font::cell; ++gx) {
					const std::uint8_t v = font.glyphs[g][static_cast<std::size_t>(gy * formats::Font::cell + gx)];
					if (v == 1 || v == 2) {
						put(x + gx, y + gy, v == 1 ? ink : shadow);
					}
				}
			}
			x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
		}
		return x;
	}
	void put(std::int64_t x, std::int64_t y, const std::array<std::uint8_t, 4> &c) const { putPixel(out, x, y, c); }
	// The cursor: a small arrow pointing right, in ink, its top left at (x, y).
	void cursor(std::int64_t x, std::int64_t y) const {
		for (std::int64_t row = 0; row < 7; ++row) {
			const std::int64_t length = row < 4 ? row + 1 : 7 - row;
			for (std::int64_t k = 0; k < length; ++k) {
				put(x + k, y + row, ink);
			}
		}
	}
};

// A window in the message box's frame and paper, `columns` x `rows` tiles at tile (left, top) of the screen: the
// field box's frame tiles, two columns at the left and three at the right, its colour 0 filled as the battle's box.
void panel(render::Picture &out, const MessageArt &art, std::uint32_t left, std::uint32_t top, std::uint32_t columns,
		   std::uint32_t rows) {
	const auto paper = rgba(art.windowColors[15]);
	for (std::uint32_t r = 0; r < rows; ++r) {
		const std::size_t band = r == 0 ? 0 : r + 1 == rows ? 12 : 6;
		for (std::uint32_t c = 0; c < columns; ++c) {
			std::optional<std::size_t> tile;
			if (c < 2) {
				tile = band + c;
			} else if (c + 3 >= columns) {
				tile = band + 3 + (c + 3 - columns);
			} else if (band != 6) {
				tile = band + 2;
			}
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					const std::uint8_t v = tile ? art.frame.pixel(*tile, x, y) : 0;
					putPixel(out, 8 * (left + c) + x, 8 * (top + r) + y,
							!tile ? paper : rgba(art.frameColors[v == 0 ? kMessageFrameFill : v]));
				}
			}
		}
	}
}

std::vector<std::uint16_t> plainCodes(std::string_view text) {
	std::vector<std::uint16_t> out;
	for (const char c : text) {
		out.push_back(c >= 'A' && c <= 'Z' ? static_cast<std::uint16_t>(kCapitalA + (c - 'A')) : kSpace);
	}
	return out;
}

// The command menu: Fight, Bag, Pokémon and Run (or Cancel) in two rows, the cursor at `cursor`.
void drawCommands(render::Picture &out, const Pen &pen, const BattleText &text, std::uint8_t cursor,
				  bool cancel = false, bool marsh = false) {
	panel(out, text.box, 18, 18, 14, 6);
	for (std::uint8_t k = 0; k < 4; ++k) {
		const std::int64_t x = kCommandGrid.x(k), y = kCommandGrid.y(k);
		const std::size_t word = marsh                ? std::size_t{kMarshWords[k]}
								 : k == 3 && cancel ? kCancelWord
													: std::size_t{kCommandWords} + k;
		if (word < text.battle.size()) {
			pen.write(characters(text.battle[word]), x, y);
		}
		if (k == cursor) {
			pen.cursor(x - kCursorLead, y + 4);
		}
	}
}

// The moves of `self` in two rows, and the PP and type of the one at `cursor`.
void drawMoves(render::Picture &out, const Pen &pen, const BattleText &text, const Battler &self, std::uint8_t cursor,
			   const std::array<std::uint8_t, 4> &maxPp, const std::array<std::uint8_t, 4> &types) {
	panel(out, text.box, 0, 18, 22, 6);
	panel(out, text.box, 22, 18, 10, 6);
	for (std::uint8_t k = 0; k < 4; ++k) {
		const std::int64_t x = kMoveGrid.x(k), y = kMoveGrid.y(k);
		if (self.moves[k] != 0 && self.moves[k] < text.moves.size()) {
			pen.write(characters(text.moves[self.moves[k]]), x, y);
		}
		if (k == cursor) {
			pen.cursor(x - kCursorLead, y + 4);
		}
	}
	const std::uint16_t move = self.moves[cursor & 3];
	if (move != 0) {
		std::int64_t x = kPpWord < text.battle.size() ? pen.write(characters(text.battle[kPpWord]), 192, 156) + 6 : 214;
		x = pen.write(numberCodes(self.pp[cursor & 3]), x, 156);
		if (kHpNumbers < text.battle.size()) {
			x = pen.write(characters(text.battle[kHpNumbers]), x, 156);  // the '/' between two numbers
		}
		pen.write(numberCodes(maxPp[cursor & 3]), x, 156);
		if (types[cursor & 3] < text.types.size()) {
			pen.write(characters(text.types[types[cursor & 3]]), 192, 172);
		}
	}
}

// A question's two answers, bank entries `words` and the next, one over the other, the cursor at `cursor`.
void drawQuestion(render::Picture &out, const Pen &pen, const BattleText &text, std::uint16_t words, std::uint8_t cursor) {
	panel(out, text.box, 16, 18, 16, 6);
	for (std::uint8_t k = 0; k < 2; ++k) {
		const std::int64_t x = 144, y = 156 + 16 * k;
		const std::size_t word = std::size_t{words} + k;
		if (word < text.battle.size()) {
			pen.write(characters(text.battle[word]), x, y);
		}
		if (k == cursor) {
			pen.cursor(x - 8, y + 4);
		}
	}
}

// Two columns of three: each member's name, and its HP over its full HP below.
void drawMembers(render::Picture &out, const Pen &pen, const BattleText &text, std::span<const Battler> members,
				 std::uint8_t cursor) {
	panel(out, text.box, 0, 12, 32, 12);
	for (std::uint8_t k = 0; k < std::min<std::size_t>(members.size(), 6); ++k) {
		const Battler &member = members[k];
		const std::int64_t x = k % 2 == 0 ? 16 : 136, y = 102 + 30 * (k / 2);
		pen.write(battlerName(member, text), x, y);
		std::int64_t right = pen.write(numberCodes(member.hp), x + 8, y + 13);
		if (kHpNumbers < text.battle.size()) {
			right = pen.write(characters(text.battle[kHpNumbers]), right, y + 13);
		}
		pen.write(numberCodes(member.maxHp), right, y + 13);
		if (k == cursor) {
			pen.cursor(x - 8, y + 4);
		}
	}
}

// The line that battler `self` can't be switched out, over the members.
void drawStays(render::Picture &out, const Pen &pen, const BattleText &text, const Battler &self) {
	if (kCantBeSwitched >= text.members.size()) {
		return;
	}
	constexpr std::int64_t kLeft = 16, kTop = 156, kRow = 16;
	panel(out, text.box, 0, 18, 32, 6);
	const std::array<std::vector<std::uint16_t>, 1> name{battlerName(self, text)};
	std::vector<formats::Message> rows(1);
	for (const formats::Token &t : text.members[kCantBeSwitched].tokens) {
		if (t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline) {
			rows.emplace_back();
		} else {
			rows.back().tokens.push_back(t);
		}
	}
	for (std::size_t k = 0; k < rows.size(); ++k) {
		pen.write(characters(rows[k], name), kLeft, kTop + kRow * static_cast<std::int64_t>(k));
	}
}

// The new move's question: its two buttons over the message box, or the list of moves to forget one from.
void drawLearn(render::Picture &out, const Pen &pen, const BattleText &text, const MoveQuestion &learn) {
	constexpr std::int64_t kTile = 8, kRow = 16;
	constexpr std::uint32_t kBottom = 18;  // the message box's top row
	const auto window = [&](std::uint32_t left, std::span<const std::vector<std::uint16_t>> rows, std::uint8_t cursor) {
		const auto height = static_cast<std::uint32_t>(2 * rows.size() + 2);
		const std::uint32_t top = kBottom - height;
		panel(out, text.box, left, top, kScreenWidth / 8 - left, height);
		for (std::size_t k = 0; k < rows.size(); ++k) {
			const std::int64_t x = kTile * (left + 3), y = kTile * (top + 1) + kRow * static_cast<std::int64_t>(k);
			pen.write(rows[k], x, y);
			if (k == cursor) {
				pen.cursor(x - kCursorLead, y + 4);
			}
		}
	};
	if (learn.answer) {
		const MessageBuffers buffers = learnButtonBuffers(learn);
		std::array<std::vector<std::uint16_t>, 2> buttons;
		for (std::size_t k = 0; k < buttons.size(); ++k) {
			const auto entry = static_cast<std::uint16_t>(std::to_underlying(learn.line) + 1 + k);
			if (const formats::Message *word = messageOf(text, kBattleBank, entry)) {
				buttons[k] = characters(*word, buffers);
			}
		}
		window(4, buttons, *learn.answer);
	} else if (learn.row) {
		std::array<std::vector<std::uint16_t>, kLearnRows> rows;
		std::ranges::copy(learn.known, rows.begin());
		rows[kLearnMoves] = learn.move;
		window(16, rows, *learn.row);
	}
}

// The message box, with the letters its line has printed (printingFor).
template <typename Screen>
render::Picture shownLine(const Screen &screen, const formats::Message *message, std::uint16_t page, const BattleText &text,
						  const MessageBuffers &buffers) {
	if (message == nullptr) {
		return messagePicture({}, page, text.font, text.box, buffers);
	}
	const std::optional<std::uint32_t> frames = printingFor(screen);
	return messagePicture(*message, page, text.font, text.box, buffers, {},
						  frames ? lettersAfter(*message, page, buffers, screen.letterFrames, *frames)
								 : std::numeric_limits<std::size_t>::max());
}

}  // namespace

namespace battle_parts {

std::size_t lettersAfter(const formats::Message &message, std::uint16_t page, const MessageBuffers &buffers,
						 std::uint8_t each, std::uint32_t frames) {
	MessageBox box;
	box.breaks = lineBreaksOf(message, page, buffers);
	for (std::uint32_t f = 0; f < frames && !box.printed(); ++f) {
		printFrame(box, each, false);
	}
	return box.letters;
}

Leaving leavingOf(const std::deque<Beat> &beats, std::uint32_t beatFrame, std::uint8_t battler) {
	constexpr std::uint32_t kSinks = 18, kStepFrames = 2, kStepRows = 8;  // the last frames before the line
	constexpr std::array<std::uint32_t, 2> kBoxLeaves{14, 8};             // after the line began: the player's, a foe's
	const auto line = std::ranges::find_if(beats, [&](const Beat &b) {
		return b.kind == Beat::Kind::Line && b.bank == kBattleBank && b.entry >= kFainted && b.entry < kFainted + 3 &&
			   b.side == battler;
	});
	if (line == beats.end()) {
		return {};
	}
	if (line == beats.begin()) {
		return {.boxGone = beatFrame >= kBoxLeaves[battler % 2u]};
	}
	const Beat &now = beats.front();
	const bool next = line == beats.begin() + 1 && now.kind == Beat::Kind::Wait;
	const std::uint32_t left = next ? now.frames - std::min(now.frames, beatFrame) : kSinks;
	return {.sunk = (kSinks - std::min(kSinks, left)) / kStepFrames * kStepRows, .boxGone = false};
}

formats::Image sunkPicture(const formats::Image &picture, std::uint32_t rows) {
	const std::size_t stride = std::size_t{picture.width} * render::kRgbaBytes;
	formats::Image out{picture.width, picture.height, std::vector<std::uint8_t>(picture.rgba.size())};
	std::uint32_t floor = 0;  // one past the lowest row with a drawn pixel
	for (std::size_t p = render::kAlpha; p < picture.rgba.size(); p += render::kRgbaBytes) {
		floor = picture.rgba[p] != 0 ? static_cast<std::uint32_t>(p / stride) + 1 : floor;
	}
	if (rows < floor) {
		std::copy_n(picture.rgba.begin(), (floor - rows) * stride, out.rgba.begin() + static_cast<std::ptrdiff_t>(rows * stride));
	}
	return out;
}

void drawStats(render::Picture &out, const std::deque<Beat> &beats, const BattleText &text) {
	constexpr std::int64_t kLeft = 128, kTop = 48;
	constexpr LevelColumns kColumns{.plus = 98, .right = 116};
	if (beats.empty() || beats.front().kind != Beat::Kind::Stats) {
		return;
	}
	const Beat &beat = beats.front();
	pasteOpaque(out, levelWindow(text.window, text.font, text.stats, beat.stats, beat.number != 0, text.box.windowColors[1],
								 text.box.windowColors[2], kColumns), kLeft, kTop);
}

}  // namespace battle_parts

render::Picture battleScreenPicture(const BattleScreen &screen, const BattleArt &art, const assets::HpBoxArt &boxes,
									const BattleText &text, const formats::Image &trainer, const OpeningArt *opening) {
	BattleArt drawn{art.background, art.platforms, art.sprites, {}, text.box.frameColors[kMessageFrameFill], {}};
	if (screen.foeHidden) {
		drawn.sprites[1] = {};
	}
	for (std::size_t b = 0; b < screen.away.size(); ++b) {
		if (screen.away[b]) {
			drawn.sprites[b] = {};  // its box stays (battle-view.md, Two-turn moves)
		}
	}
	for (std::size_t side = 0; side < 2; ++side) {
		const Battler &b = screen.shown.battlers[side];
		if (b.hp == 0 && screen.drainHp[side] == 0) {
			const Leaving leaving = leavingOf(screen.beats, screen.beatFrame, static_cast<std::uint8_t>(side));
			drawn.sprites[side].picture = sunkPicture(drawn.sprites[side].picture, leaving.sunk);
			if (leaving.boxGone) {
				continue;
			}
		}
		HpBoxShown shown;
		shown.name = battlerName(b, text);
		shown.female = screen.female[side];
		shown.level = b.level;
		shown.hp = hpOf(screen, side);
		shown.maxHp = b.maxHp;
		if (side == 0 && screen.growth && b.level < 100) {
			const std::uint32_t base = (*screen.growth)[b.level];
			shown.exp = screen.exp - std::min(screen.exp, base);
			shown.expToNext = (*screen.growth)[b.level + 1] - base;
		}
		drawn.hpBoxes[side] = hpBoxPicture(boxes, text.font, side, shown);
	}
	MessageBuffers buffers;
	const formats::Message *message = nullptr;
	if (screen.asking && (screen.menu == BattleMenu::Question || screen.menu == BattleMenu::Members ||
						  (screen.line && screen.line->entry == kSwitchQuestion))) {
		message = messageOf(text, kBattleBank, kSwitchQuestion);
		buffers[0] = (*screen.asking)[0];
		buffers[1] = (*screen.asking)[1];
		buffers[2] = battlerName(screen.shown.battlers[1], text);
	} else if (screen.line) {
		message = messageOf(text, screen.line->bank, screen.line->entry);
		if (screen.line->side == kFoeTrainer) {
			std::ranges::copy(screen.trainerNames, buffers.begin());
			buffers[2] = screen.line->item != 0 ? itemName(text, screen.line->item) : battlerName(screen.shown.battlers[1], text);
		} else {
			const std::uint8_t side = screen.line->side;
			const std::size_t member = side - std::min(side, kFirstMember);
			buffers[0] = side == kPlayerSide										 ? screen.playerName
						 : side >= kFirstMember && member < screen.party.size() ? battlerName(screen.party[member], text)
																				 : battlerName(screen.shown.battlers[side & 1], text);
			buffers[1] = secondBuffer(*screen.line, text);
			laterBuffers(buffers, *screen.line, text, [&](std::uint8_t b) { return battlerName(screen.shown.battlers[b & 1u], text); });
			if (screen.line->moveFirst) {
				std::swap(buffers[0], buffers[1]);
			}
		}
	} else if (screen.menu == BattleMenu::Forfeit) {
		message = messageOf(text, kBattleBank, kForfeitQuestion);
	} else if (screen.menu != BattleMenu::None) {
		message = messageOf(text, kBattleBank, kWhatWill);
		buffers[0] = battlerName(screen.shown.battlers[0], text);
	}
	if (screen.learn) {
		message = messageOf(text, kBattleBank, std::to_underlying(screen.learn->line));
		buffers = learnBuffers(*screen.learn);
	}
	// With no line the box is empty, as on a turn's first frame.
	const std::uint16_t page = screen.learn ? screen.learn->page : screen.line ? screen.line->page : std::uint16_t{0};
	drawn.message = shownLine(screen, message, page, text, buffers);
	if (screen.opening && opening != nullptr) {
		drawn.stage = openingStage(*screen.opening, *opening, {trainer, {}}, {screen.balls[0], screen.balls[1], 0, 0});
	}
	if (screen.nextFoe && screen.nextFoe->empty) {
		stageNextFoe(drawn.stage, *screen.nextFoe, opening != nullptr ? *opening : OpeningArt{}, screen.balls[1]);
	}
	stageOwnSwitch(drawn.stage, screen.own, opening != nullptr ? *opening : OpeningArt{}, screen.balls[0]);
	if (screen.thrown && opening != nullptr) {
		drawn.stage = throwStage(*screen.thrown, opening->thrown, opening->colors);
	}
	render::Picture out = battlePicture(drawn);
	if (screen.trainerOff) {
		drawTrainer(out, trainer, *screen.trainerOff);
	}
	const Pen pen{out, text.font, rgba(text.box.windowColors[1]), rgba(text.box.windowColors[2])};
	drawStats(out, screen.beats, text);
	if (screen.learn) {
		drawLearn(out, pen, text, *screen.learn);
	}
	if (screen.menu == BattleMenu::Commands) {
		drawCommands(out, pen, text, screen.command, false, screen.shown.marsh);
	} else if (screen.menu == BattleMenu::Moves) {
		const std::size_t k = screen.member;
		if (screen.itemUse && k < screen.itemUse->looks.size() && k < screen.party.size()) {
			const FighterLooks &looks = screen.itemUse->looks[k];
			const Battler &member = k == screen.fighting ? screen.shown.battlers[0] : screen.party[k];
			drawMoves(out, pen, text, member, screen.move, looks.maxPp, looks.moveTypes);
		} else {
			drawMoves(out, pen, text, screen.shown.battlers[0], screen.move, screen.maxPp, screen.moveTypes);
		}
	} else if (screen.menu == BattleMenu::Members) {
		std::vector<Battler> members = screen.party;
		if (screen.fighting < members.size()) {
			members[screen.fighting] = screen.shown.battlers[0];
			members[screen.fighting].hp = hpOf(screen, 0);
		}
		drawMembers(out, pen, text, members, screen.member);
		if (screen.stays) {
			drawStays(out, pen, text, screen.shown.battlers[0]);
		}
	} else if (screen.menu == BattleMenu::Question) {
		drawQuestion(out, pen, text, kSwitchWords, screen.answerCursor);
	} else if (screen.menu == BattleMenu::Forfeit) {
		drawQuestion(out, pen, text, kYesNoWords, screen.answerCursor);
	}
	if (screen.notice || screen.noEffect) {
		panel(out, text.box, 0, 18, 32, 6);
		pen.write(plainCodes(screen.noEffect ? "NO EFFECT" : "NOT THERE YET"), 16, 156);
	}
	return out;
}

render::Picture doubleScreenPicture(const DoubleScreen &screen, const DoubleArt &art, const assets::HpBoxArt &boxes,
									const BattleText &text, const std::array<formats::Image, 2> &trainers, const OpeningArt *opening) {
	DoubleArt drawn{art.background, art.platforms, art.sprites, {}, text.box.frameColors[kMessageFrameFill], {}, {}};
	for (std::size_t b = 0; b < 4; ++b) {
		const Battler &battler = screen.shown.battlers[b];
		if (battler.hp == 0 && screen.drainHp[b] == 0) {
			const Leaving leaving = leavingOf(screen.beats, screen.beatFrame, static_cast<std::uint8_t>(b));
			drawn.sprites[b].picture = sunkPicture(drawn.sprites[b].picture, leaving.sunk);
			if (leaving.boxGone) {
				continue;
			}
		}
		if (screen.away[b]) {
			drawn.sprites[b] = {};
		}
		HpBoxShown shown;
		shown.name = battlerName(battler, text);
		shown.female = screen.female[b];
		shown.level = battler.level;
		shown.hp = static_cast<std::uint16_t>((screen.drainHp[b] + 255) / 256);
		shown.maxHp = battler.maxHp;
		drawn.hpBoxes[b] = doubleHpBoxPicture(boxes, text.font, b, shown);
	}
	MessageBuffers buffers;
	const formats::Message *message = nullptr;
	if (screen.line) {
		message = messageOf(text, screen.line->bank, screen.line->entry);
		if (screen.line->side == kFoeTrainer) {
			buffers = doubleOpeningNames(screen, screen.line->entry, text);
			if (screen.line->entry == kSentOut || screen.line->entry == kWithdrew || screen.line->entry == kTrainerUsed) {
				const auto b = static_cast<std::uint8_t>(screen.line->number & 3);
				std::ranges::copy(screen.trainerNames[trainerOf(screen, b)], buffers.begin());
				buffers[2] = screen.line->item != 0 ? itemName(text, screen.line->item) : battlerName(screen.shown.battlers[b], text);
			}
		} else {
			const std::uint8_t side = screen.line->side;
			const std::size_t member = side - std::min(side, kFirstMember);
			buffers[0] = side == kPlayerSide ? screen.playerName
						 : side >= kFirstMember && member < screen.party.size()
							 ? battlerName(screen.party[member], text)
							 : battlerName(screen.shown.battlers[side & 3], text);
			buffers[1] = secondBuffer(*screen.line, text);
			laterBuffers(buffers, *screen.line, text, [&](std::uint8_t b) { return battlerName(screen.shown.battlers[b & 3u], text); });
			if (screen.line->moveFirst) {
				std::swap(buffers[0], buffers[1]);
			}
		}
	} else if (screen.menu != BattleMenu::None) {
		message = messageOf(text, kBattleBank, kWhatWill);
		buffers[0] = battlerName(screen.shown.battlers[screen.asking & 3], text);
	}
	if (screen.learn) {
		message = messageOf(text, kBattleBank, std::to_underlying(screen.learn->line));
		buffers = learnBuffers(*screen.learn);
	}
	// With no line the box is empty, as on a turn's first frame.
	const std::uint16_t page = screen.learn ? screen.learn->page : screen.line ? screen.line->page : std::uint16_t{0};
	drawn.message = shownLine(screen, message, page, text, buffers);
	const OpeningArt none;
	if (screen.opening) {
		drawn.stage = openingStage(*screen.opening, opening != nullptr ? *opening : none, trainers, screen.balls);
	}
	for (const NextFoe &next : screen.nextFoes) {
		if (next.empty) {
			stageNextFoe(drawn.stage, next, opening != nullptr ? *opening : none, screen.balls[next.battler & 3]);
		}
	}
	for (const OwnSwitch &own : screen.own) {
		stageOwnSwitch(drawn.stage, own, opening != nullptr ? *opening : none, screen.balls[own.battler & 3]);
	}
	if (screen.thrown && opening != nullptr) {
		drawn.stage = throwStage(*screen.thrown, opening->thrown, opening->colors, screen.thrownAt);
	}
	render::Picture out = doubleBattlePicture(drawn);
	if (screen.trainerOff) {
		drawTrainer(out, trainers[screen.trainerShown & 1], *screen.trainerOff);
	}
	const Pen pen{out, text.font, rgba(text.box.windowColors[1]), rgba(text.box.windowColors[2])};
	drawStats(out, screen.beats, text);
	if (screen.learn) {
		drawLearn(out, pen, text, *screen.learn);
	}
	const std::size_t k = screen.asking / 2u & 1u;
	if (screen.menu == BattleMenu::Commands) {
		drawCommands(out, pen, text, screen.command, screen.asking == 2 && screen.shown.battlers[0].hp > 0,
					 screen.shown.marsh);
	} else if (screen.menu == BattleMenu::Moves && screen.itemUse && screen.member < screen.party.size()) {
		const FighterLooks &looks = screen.itemUse->looks[screen.member];
		const auto place = std::ranges::find(screen.out, screen.member);  // the one out has its PP as the battle left it
		const bool fights = place != screen.out.end() && !(screen.shown.multi && place != screen.out.begin());
		const Battler &member = fights ? screen.shown.battlers[static_cast<std::size_t>(2 * (place - screen.out.begin()))] : screen.party[screen.member];
		drawMoves(out, pen, text, member, screen.move, looks.maxPp, looks.moveTypes);
	} else if (screen.menu == BattleMenu::Moves) {
		drawMoves(out, pen, text, screen.shown.battlers[screen.asking & 3], screen.move, screen.looks[k].maxPp,
				  screen.looks[k].moveTypes);
	} else if (screen.menu == BattleMenu::Members) {
		std::vector<Battler> members = screen.party;
		for (std::size_t side = 0; side < 2; ++side) {
			if (screen.out[side] < members.size() && sameOne(members[screen.out[side]], screen.shown.battlers[2 * side])) {
				members[screen.out[side]] = screen.shown.battlers[2 * side];
				members[screen.out[side]].hp = static_cast<std::uint16_t>((screen.drainHp[2 * side] + 255) / 256);
			}
		}
		drawMembers(out, pen, text, members, screen.member);
		if (screen.stays) {
			drawStays(out, pen, text, screen.shown.battlers[screen.asking & 3]);
		}
	} else if (screen.menu == BattleMenu::Targets) {
		// The grid as kDoubleTargets: each battler's name, a fainted one's and the asking battler's left out.
		panel(out, text.box, 0, 18, 32, 6);
		for (std::uint8_t at = 0; at < 4; ++at) {
			const std::uint8_t b = kDoubleTargets[at];
			const std::int64_t x = kTargetGrid.x(at), y = kTargetGrid.y(at);
			if (b != screen.asking && screen.shown.battlers[b].hp > 0) {
				pen.write(battlerName(screen.shown.battlers[b], text), x, y);
			}
			if (at == screen.target) {
				pen.cursor(x - kCursorLead, y + 4);
			}
		}
	}
	if (screen.notice || screen.noEffect) {
		panel(out, text.box, 0, 18, 32, 6);
		pen.write(plainCodes(screen.noEffect ? "NO EFFECT" : "NOT THERE YET"), 16, 156);
	}
	return out;
}

}  // namespace pt::apps
