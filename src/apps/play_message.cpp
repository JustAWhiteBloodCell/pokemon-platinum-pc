// The message box: its art and picture, printing and turning pages, and the buffers its letters read.

#include "apps/play.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <format>
#include <map>
#include <memory>
#include <numbers>
#include <numeric>
#include <set>

#include "apps/pt_zone_draw.h"
#include "assets/zone_people.h"
#include "formats/gamescript.h"
#include "formats/sound.h"
#include "formats/species.h"
#include "rom/bytes.h"
#include "script/looks.h"
#include "script/phrase_words.h"
#include "script/score.h"
#include "script/shop.h"
#include "sim/eggs.h"
#include "sim/mart.h"
#include "sim/medicine.h"
#include "sim/new_game.h"
#include "sim/options.h"
#include "sim/trade.h"
#include "apps/play_parts.h"

namespace pt::apps {

using rom::Error;
using rom::Result;
using namespace parts;

void printFrame(MessageBox &box, std::uint8_t each, bool held, bool fresh) {
	if (box.scroll > 0) {
		--box.scroll;
		box.wait = static_cast<std::uint8_t>(each + 1);
		box.held = held;
		box.fresh = fresh;
		return;
	}
	bool forced = false;
	if (box.sped) {
		forced = *box.sped > 0 ? --*box.sped == 0 : box.held;
	}
	box.wait = static_cast<std::uint8_t>(forced || box.wait == 0 ? 0 : box.wait - 1);
	if (box.wait > 0) {
		if (box.fresh && !box.sped) {
			box.sped = 0;
			box.wait = 1;
		}
	} else {
		bool again = true;
		while (again && !box.printed()) {
			const bool lineBreak = box.breaks[box.letters];
			++box.letters;
			const bool shorter = std::exchange(box.first, false) || lineBreak;
			box.wait = static_cast<std::uint8_t>(shorter ? each - 1 : each);
			again = box.wait == 0 || (shorter && forced);
		}
	}
	box.held = held;
	box.fresh = fresh;
}

void stepArrow(MessageBox &box, bool waited) {
	if (!waited || !box.shown || !box.printed() || (box.waits && box.last)) {
		box.arrow = 0;
	} else if (box.wait > 0) {
		--box.wait;
	} else {
		box.arrow = static_cast<std::uint8_t>(box.arrow % kArrowRound + 1);
	}
}

namespace {

constexpr std::uint32_t kArrowMember = 22, kArrowTiles = 4;  // the arrows' file, and the tiles of a picture

bool pageEnd(const formats::Token &t) {
	return t.kind == formats::Token::Kind::Layout && (t.code == formats::text::pageWait || t.code == formats::text::scrollWait);
}

}  // namespace

std::optional<render::Matrix> inverse(const render::Matrix &m) {
	std::array<std::array<double, 8>, 4> a{};
	for (std::size_t r = 0; r < 4; ++r) {
		for (std::size_t c = 0; c < 4; ++c) {
			a[r][c] = m[c * 4 + r];
		}
		a[r][4 + r] = 1;
	}
	for (std::size_t c = 0; c < 4; ++c) {
		std::size_t pivot = c;
		for (std::size_t r = c + 1; r < 4; ++r) {
			if (std::fabs(a[r][c]) > std::fabs(a[pivot][c])) {
				pivot = r;
			}
		}
		if (std::fabs(a[pivot][c]) < 1e-12) {
			return std::nullopt;
		}
		std::swap(a[c], a[pivot]);
		const double d = a[c][c];
		for (double &v : a[c]) {
			v /= d;
		}
		for (std::size_t r = 0; r < 4; ++r) {
			if (r != c) {
				const double f = a[r][c];
				for (std::size_t k = 0; k < 8; ++k) {
					a[r][k] -= f * a[c][k];
				}
			}
		}
	}
	render::Matrix out{};
	for (std::size_t r = 0; r < 4; ++r) {
		for (std::size_t c = 0; c < 4; ++c) {
			out[c * 4 + r] = static_cast<float>(a[r][4 + c]);
		}
	}
	return out;
}

rom::Result<MessageArt> readMessageArt(const fs::Tree &tree, std::uint8_t style) {
	if (style >= kFrameStyles) {
		return std::unexpected(Error{"frame style " + std::to_string(style) + " is past the " + std::to_string(kFrameStyles)});
	}
	const auto memberOf = [&](const char *archive, std::size_t n) -> Result<rom::Bytes> {
		auto a = tree.archive(archive);
		if (!a) {
			return std::unexpected(Error{std::string(archive) + ": " + a.error().message});
		}
		auto m = a->member(n);
		if (!m) {
			return std::unexpected(Error{std::string(archive) + " member " + std::to_string(n) + ": " + m.error().message});
		}
		return *m;
	};
	const auto colorsOf = [&](const char *archive, std::size_t n) -> Result<std::array<std::uint16_t, 16>> {
		auto bytes = memberOf(archive, n);
		auto palettes = bytes ? formats::g2d::readPalettes(*bytes) : std::unexpected(bytes.error());
		if (!palettes) {
			return std::unexpected(Error{std::string(archive) + " member " + std::to_string(n) + ": " + palettes.error().message});
		}
		if (palettes->colors.size() < 16) {
			return std::unexpected(Error{std::string(archive) + " member " + std::to_string(n) + ": fewer than 16 colours"});
		}
		std::array<std::uint16_t, 16> out{};
		std::copy_n(palettes->colors.begin(), 16, out.begin());
		return out;
	};
	MessageArt art;
	auto tiles = memberOf("graphic/pl_winframe.narc", style + 2u);
	auto frame = tiles ? formats::g2d::readTiles(*tiles) : std::unexpected(tiles.error());
	if (!frame) {
		return std::unexpected(Error{"the message frame's tiles: " + frame.error().message});
	}
	if (frame->count() < 18) {
		return std::unexpected(Error{"the message frame's tiles: " + std::to_string(frame->count()) + ", not 18"});
	}
	art.frame = std::move(*frame);
	auto arrowTiles = memberOf("graphic/pl_winframe.narc", kArrowMember);
	auto arrows = arrowTiles ? formats::g2d::readTiles(*arrowTiles) : std::unexpected(arrowTiles.error());
	if (!arrows || arrows->count() < kArrowTiles * kArrowPictures) {
		return std::unexpected(Error{"the page arrow's tiles: " + (arrows ? "too few" : arrows.error().message)});
	}
	art.arrows = std::move(*arrows);
	auto frameColors = colorsOf("graphic/pl_winframe.narc", style + 25u);
	auto windowColors = colorsOf("graphic/pl_font.narc", 7);
	if (!frameColors || !windowColors) {
		return std::unexpected(!frameColors ? frameColors.error() : windowColors.error());
	}
	art.frameColors = *frameColors;
	art.windowColors = *windowColors;
	return art;
}

namespace {

std::array<std::uint8_t, 4> rgbaOf(std::uint16_t c) {
	const auto five = [&](int shift) { return static_cast<std::uint8_t>((c >> shift & 31) << 3 | (c >> shift & 31) >> 2); };
	return {five(0), five(5), five(10), 255};
}

// Which frame tile a cell of the box shows (from the first, play.md), the window's own cells, or a clear cell.
enum class Cell : std::uint8_t { Frame, Window, Clear };

std::pair<Cell, std::size_t> frameTile(std::uint32_t column, std::uint32_t row, MessageWindow w) {
	constexpr std::uint32_t height = 4;
	const std::uint32_t window = w.column, width = w.width;
	const std::size_t band = row == 0 ? 0 : row > height ? 12 : 6;  // top, middle or bottom
	if (column + 2 < window || column >= window + width + 3) {
		return {Cell::Clear, 0};
	}
	if (column < window) {
		return {Cell::Frame, band + column + 2 - window};
	}
	if (column >= window + width) {
		return {Cell::Frame, band + 3 + (column - window - width)};
	}
	if (band != 6) {
		return {Cell::Frame, band + 2};
	}
	return {Cell::Window, 0};
}

}  // namespace

render::Picture messagePicture(const formats::Message &message, std::uint16_t page, const formats::Font &font,
							   const MessageArt &art, const MessageBuffers &buffers, MessageWindow window, std::size_t letters,
							   std::uint8_t scroll, std::optional<std::uint8_t> arrow) {
	const auto [width, height] = kMessageBox;
	render::Picture out{kMessageBox, std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
	const auto put = [&](std::int64_t x, std::int64_t y, const std::array<std::uint8_t, 4> &c) {
		if (x >= 0 && y >= 0 && x < width && y < height) {
			std::ranges::copy(c, out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)) * 4));
		}
	};
	const auto paper = rgbaOf(art.windowColors[15]);
	const auto plainInk = rgbaOf(art.windowColors[1]), plainShadow = rgbaOf(art.windowColors[2]);
	auto ink = plainInk, shadow = plainShadow;
	// A tile in the frame's colours, its top left at (left, up); colour 0 leaves what is there.
	const auto frameCell = [&](const formats::g2d::Tiles &tiles, std::size_t tile, std::int64_t left, std::int64_t up) {
		for (unsigned y = 0; y < 8; ++y) {
			for (unsigned x = 0; x < 8; ++x) {
				const std::uint8_t v = tiles.pixel(tile, x, y);
				if (v != 0) {
					put(left + x, up + y, rgbaOf(art.frameColors[v]));
				}
			}
		}
	};
	for (std::uint32_t row = 0; row < height / 8; ++row) {
		for (std::uint32_t column = 0; column < width / 8; ++column) {
			const auto [cell, tile] = frameTile(column, row, window);
			if (cell == Cell::Clear) {
				continue;
			}
			if (cell == Cell::Frame) {
				frameCell(art.frame, tile, column * 8, row * 8);
				continue;
			}
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					put(column * 8 + x, row * 8 + y, paper);
				}
			}
		}
	}
	// The letters by line, from the last new box on: a page that scrolls in goes on under the lines before it.
	struct Letter {
		std::size_t glyph;
		std::int64_t x;
		std::array<std::uint8_t, 4> ink, shadow;
		bool tall;
	};
	bool tall = false;
	std::vector<std::vector<Letter>> lines(1);
	std::size_t firstLine = 0;  // the line at the window's top
	std::uint16_t at = 0;
	std::int64_t x = 0;
	std::size_t drawn = 0;
	const auto add = [&](std::uint16_t code) {
		if ((at == page && drawn++ >= letters) || code < 1 || code > font.glyphs.size()) {
			return;
		}
		const std::size_t g = code - 1u;
		lines.back().push_back({g, x, ink, shadow, tall});
		x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
	};
	const formats::Token *wait = nullptr;
	for (const formats::Token &t : message.tokens) {
		if (pageEnd(t)) {
			wait = &t;
			continue;
		}
		if (const formats::Token *ended = std::exchange(wait, nullptr)) {
			if (at++ == page) {
				break;
			}
			x = 0;
			if (ended->code == formats::text::scrollWait) {
				firstLine = lines.size() - 1;
				lines.emplace_back();
			} else {
				firstLine = 0;
				lines.assign(1, {});
				ink = plainInk;
				shadow = plainShadow;
			}
		}
		if (t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline) {
			x = 0;
			lines.emplace_back();
			drawn += at == page ? 1 : 0;
		} else if (t.kind == formats::Token::Kind::Character) {
			add(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code == 0xFF00 && !t.params.empty()) {
			const std::uint16_t p = t.params[0] == 255 ? 0 : t.params[0];
			ink = rgbaOf(art.windowColors[(2u * p + 1) % 16]);
			shadow = rgbaOf(art.windowColors[(2u * p + 2) % 16]);
		} else if (t.kind == formats::Token::Kind::Command && t.code == formats::text::letterSize && !t.params.empty()) {
			tall = t.params[0] == formats::text::tallLetters;
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == 0x01 && !t.params.empty() &&
				   t.params[0] < buffers.size()) {
			for (const std::uint16_t code : buffers[t.params[0]]) {
				if (code == 0xFFFF) {
					break;
				}
				add(code);
			}
		}
	}
	// Two by two tiles over the frame's right side. The loop stopped at the wait that ends the page, or passed the last.
	if (arrow && (at > page || wait != nullptr) && art.arrows.count() >= kArrowTiles * (*arrow + 1u)) {
		constexpr std::uint32_t kLeft = 5, kUp = 24, kAcross = 2;  // from the window's right side, and the box's top
		const std::uint32_t side = (window.column + window.width) * 8;
		for (std::uint32_t i = 0; i < kArrowTiles; ++i) {
			frameCell(art.arrows, std::size_t{kArrowTiles} * *arrow + i, side + kLeft + i % kAcross * 8, kUp + i / kAcross * 8);
		}
	}
	constexpr std::int64_t kLine = formats::Font::cell, kWindow = 2 * kLine;
	const std::int64_t left = std::int64_t{window.column} * 8, top = 8;  // the window's top left in the box
	const std::int64_t down = std::int64_t{scroll} * kLine / kScrollFrames;
	for (std::size_t line = 0; line < lines.size(); ++line) {
		const std::int64_t y = (static_cast<std::int64_t>(line) - static_cast<std::int64_t>(firstLine)) * kLine + down;
		for (const Letter &l : lines[line]) {
			// A tall letter's rows but the first two are each drawn twice, into the line below.
			constexpr int kOnce = 2;
			const int rows = l.tall ? 2 * formats::Font::cell - kOnce : formats::Font::cell;
			for (int gy = 0; gy < rows; ++gy) {
				const int from = l.tall && gy >= kOnce ? kOnce + (gy - kOnce) / 2 : gy;
				for (int gx = 0; gx < formats::Font::cell; ++gx) {
					const std::uint8_t v = font.glyphs[l.glyph][static_cast<std::size_t>(from * formats::Font::cell + gx)];
					if ((v == 1 || v == 2) && y + gy >= 0 && y + gy < kWindow) {
						put(left + l.x + gx, top + y + gy, v == 1 ? l.ink : l.shadow);
					}
				}
			}
		}
	}
	return out;
}

void Game::setOptions(std::uint16_t word) {
	scripts_.options = word;
	box_.frame = frameOf(word);
}

rom::Result<void> PlayDrawing::drawBox(const MessageBox &box, render::Scene &scene) {
	if (!box.shown) {
		return {};
	}
	const auto drawnAs = [](const MessageBox &b) { return std::tuple{b.shown, b.page, b.letters, b.frame, b.buffers, b.scroll, arrowOf(b)}; };
	if (drawnAs(box) != drawnAs(boxDrawn_) || !boxTexture_) {
		const script::Message &m = *box.shown;
		auto bytes = banks_->member(m.bank);
		auto bank = bytes ? formats::readBank(*bytes, font_.glyphs.size()) : std::unexpected(Error{bytes.error().message});
		if (!bank || m.index >= bank->size()) {
			return std::unexpected(Error{"message " + std::to_string(m.index) + " of bank " + std::to_string(m.bank) +
										 ": " + (bank ? "past the bank" : bank.error().message)});
		}
		auto texture = renderer_.makeTexture(messagePicture((*bank)[m.index], box.page, font_,
															arts_[std::min<std::size_t>(box.frame, kFrameStyles - 1)], box.buffers,
															{}, box.letters, box.scroll, arrowOf(box)),
											 {render::Filter::Nearest, true});
		if (!texture) {
			return std::unexpected(Error{texture.error().message});
		}
		if (boxTexture_) {
			boxLeaving_.push_back(std::move(boxTexture_));
		}
		boxTexture_ = std::make_shared<const render::Texture>(std::move(*texture));
		boxDrawn_ = box;
	}
	return drawQuad(scene, static_cast<float>(kMessageBoxAt[0]), static_cast<float>(kMessageBoxAt[1]),
					static_cast<float>(kMessageBox.width), static_cast<float>(kMessageBox.height), boxTexture_.get());
}

std::optional<std::array<render::Vertex, 4>> overlayCorners(const render::Matrix &view, std::array<float, 2> at,
														   std::array<float, 2> size) {
	// Any depth would do, clear of the near plane at 0: the way back through the view moves it by some 1e-5.
	constexpr float kNear = 1.0f / 64;
	return cornersAt(view, at, size, kNear);
}

std::optional<std::array<render::Vertex, 4>> cornersAt(const render::Matrix &view, std::array<float, 2> at,
													  std::array<float, 2> size, float depth) {
	const auto [x0, y0] = at;
	const float x1 = x0 + size[0], y1 = y0 + size[1];
	return cornersAt(view, ScreenCorners{{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}}, depth);
}

std::optional<std::array<render::Vertex, 4>> cornersAt(const render::Matrix &view, const ScreenCorners &corners,
													  float depth) {
	const auto undo = inverse(view);
	if (!undo) {
		return std::nullopt;
	}
	// From the DS screen's pixels to clip space (y down), then back through the view.
	const auto place = [&](float px, float py) {
		const std::array<float, 4> clip{px / 128 - 1, py / 96 - 1, depth, 1};
		std::array<float, 4> p{};
		for (std::size_t r = 0; r < 4; ++r) {
			for (std::size_t c = 0; c < 4; ++c) {
				p[r] += (*undo)[c * 4 + r] * clip[c];
			}
		}
		return std::array<float, 3>{p[0] / p[3], p[1] / p[3], p[2] / p[3]};
	};
	constexpr std::array<std::uint8_t, 4> white{255, 255, 255, 255};
	return std::array<render::Vertex, 4>{{{place(corners[0][0], corners[0][1]), white, {0, 0}},
										  {place(corners[1][0], corners[1][1]), white, {1, 0}},
										  {place(corners[2][0], corners[2][1]), white, {1, 1}},
										  {place(corners[3][0], corners[3][1]), white, {0, 1}}}};
}

rom::Result<void> PlayDrawing::drawQuad(render::Scene &scene, float x0, float y0, float width, float height,
										const render::Texture *texture, render::Blend blend) {
	const auto corners = overlayCorners(scene.main.transform, {x0, y0}, {width, height});
	if (!corners) {
		return std::unexpected(Error{"a picture over the field: the field's view has no inverse"});
	}
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	const auto first = static_cast<std::uint32_t>(indices_.size());
	vertices_.insert(vertices_.end(), corners->begin(), corners->end());
	for (const std::uint32_t i : kQuadCorners) {
		indices_.push_back(base + i);
	}
	over_.push_back({first, static_cast<std::uint32_t>(kQuadCorners.size()),
					 {texture, blend}});  // clear pixels show the field
	scene.vertices = vertices_;
	scene.indices = indices_;
	scene.main.over = over_;
	return {};
}

rom::Result<void> PlayDrawing::drawBehind(const render::Matrix &view, const sim::FieldState &state) {
	// The first just before the far plane, which would cut it, and each next one nearer.
	constexpr float kFarthest = 1 - 1.0f / 4096, kNearer = 1.0f / 65536;
	std::vector<DistortionBackdrop::Shown> shown;
	if (shownBackdrop_) {
		if (!backdrop_) {
			auto made = DistortionBackdrop::create(tree_);
			if (!made) {
				return std::unexpected(made.error());
			}
			backdrop_ = std::move(*made);
		}
		auto pictures = backdrop_->shown(renderer_, state.zone, *shownBackdrop_, state.frames);
		if (!pictures) {
			return std::unexpected(pictures.error());
		}
		shown = std::move(*pictures);
	} else if (behind_ != nullptr) {
		constexpr float kWide = render::kDsScreen.width, kTall = render::kDsScreen.height;
		shown.push_back({behind_, {{{0, 0}, {kWide, 0}, {kWide, kTall}, {0, kTall}}}});
	}
	std::vector<render::Batch> behind;
	for (const auto &[texture, at] : shown) {
		const auto corners = cornersAt(view, at, kFarthest - kNearer * static_cast<float>(behind.size()));
		if (!corners) {
			return std::unexpected(Error{"the pictures behind the zone: the field's view has no inverse"});
		}
		const auto base = static_cast<std::uint32_t>(vertices_.size());
		const auto first = static_cast<std::uint32_t>(indices_.size());
		vertices_.insert(vertices_.end(), corners->begin(), corners->end());
		for (const std::uint32_t i : kQuadCorners) {
			indices_.push_back(base + i);
		}
		behind.push_back({first, static_cast<std::uint32_t>(kQuadCorners.size()),
						  {texture, render::Blend::None, kFieldEdges.clearId}});
	}
	backdrops_ = behind.size();
	// Among the reflections, which go before all else and are taken out again.
	reflections_.insert(reflections_.begin(), behind.begin(), behind.end());
	return {};
}

std::size_t lettersOf(const formats::Message &message, std::uint16_t page, const MessageBuffers &buffers) {
	return lineBreaksOf(message, page, buffers).size();
}

std::vector<bool> lineBreaksOf(const formats::Message &message, std::uint16_t page, const MessageBuffers &buffers) {
	std::vector<bool> letters;
	std::uint16_t at = 0;
	bool waited = false;
	for (const formats::Token &t : message.tokens) {
		if (pageEnd(t)) {
			waited = true;
			continue;
		}
		if (std::exchange(waited, false)) {
			++at;
		}
		if (at != page) {
			continue;
		}
		if (t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline) {
			letters.push_back(true);
		} else if (t.kind == formats::Token::Kind::Character) {
			letters.push_back(false);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == 0x01 && !t.params.empty() &&
				   t.params[0] < buffers.size()) {
			const auto &buffer = buffers[t.params[0]];
			letters.insert(letters.end(), static_cast<std::size_t>(std::ranges::find(buffer, 0xFFFF) - buffer.begin()), false);
		}
	}
	return letters;
}

bool scrollsIn(const formats::Message &message, std::uint16_t page) {
	std::uint16_t at = 0;
	const formats::Token *wait = nullptr;
	for (const formats::Token &t : message.tokens) {
		if (pageEnd(t)) {
			wait = &t;
		} else if (const formats::Token *ended = std::exchange(wait, nullptr); ended && ++at == page) {
			return ended->code == formats::text::scrollWait;
		}
	}
	return false;
}

std::uint16_t pagesOf(const formats::Message &message) {
	std::uint16_t pages = 1;
	bool wait = false;
	for (const formats::Token &t : message.tokens) {
		if (pageEnd(t)) {
			wait = true;
		} else if (wait) {
			++pages;
			wait = false;
		}
	}
	return pages;
}

bool endsWaiting(const formats::Message &message) { return !message.tokens.empty() && pageEnd(message.tokens.back()); }

rom::Result<MessageBox> Game::boxFor(const script::ScriptState &scripts, const MessageBox &box) const {
	if (scripts.message == box.shown) {
		return box;
	}
	if (!scripts.message) {
		return MessageBox{};
	}
	const script::Message &m = *scripts.message;
	const std::string which = "message " + std::to_string(m.index) + " of bank " + std::to_string(m.bank);
	auto bytes = banks_(m.bank);
	if (!bytes) {
		return std::unexpected(Error{which + ": " + bytes.error().message});
	}
	auto bank = formats::readBank(*bytes, glyphs_);
	if (!bank) {
		return std::unexpected(Error{which + ": " + bank.error().message});
	}
	if (m.index >= bank->size()) {
		return std::unexpected(Error{which + ": the bank has " + std::to_string(bank->size())});
	}
	auto buffers = buffersOf(scripts);
	if (!buffers) {
		return std::unexpected(Error{which + ": " + buffers.error().message});
	}
	MessageBox out;
	out.shown = m;
	out.pages = pagesOf((*bank)[m.index]);
	out.buffers = std::move(*buffers);
	// 43 draws the whole text at once, so the box shows its last page printed (script-commands/000-099.md, Command 43).
	out.page = m.atOnce ? static_cast<std::uint16_t>(out.pages - 1) : std::uint16_t{0};
	out.breaks = lineBreaksOf((*bank)[m.index], out.page, out.buffers);
	out.waits = endsWaiting((*bank)[m.index]);
	// 54 prints its sign's text whole before the board comes up (Command 54).
	const bool signs = scripts.board && !scripts.board->up && out.pages == 1;
	if (m.atOnce || signs) {
		out.letters = static_cast<std::uint16_t>(out.breaks.size());
	}
	if (m.atOnce || signs || scripts.legend) {
		out.last = 0;  // text printed whole waits for nobody, and 763's scene waits for its last key itself
	}
	out.held = box.held;
	if (scripts.legend) {
		// 763's scene prints its first letter 2 frames after it opens the box (tools/harness/menu_legend_letters.py).
		constexpr std::uint8_t kLegendWait = 2;
		out.wait = kLegendWait;
		out.fresh = box.fresh;
	}
	return out;
}

rom::Result<BoxPage> Game::pageOf(const MessageBox &box) const {
	if (!box.shown) {
		return BoxPage{};
	}
	const script::Message &m = *box.shown;
	auto bytes = banks_(m.bank);
	auto bank = bytes ? formats::readBank(*bytes, glyphs_) : std::unexpected(Error{bytes.error().message});
	if (!bank || m.index >= bank->size()) {
		return std::unexpected(Error{"message " + std::to_string(m.index) + " of bank " + std::to_string(m.bank) + ": " +
									 (bank ? "past the bank" : bank.error().message)});
	}
	return BoxPage{lineBreaksOf((*bank)[m.index], box.page, box.buffers), scrollsIn((*bank)[m.index], box.page),
				   endsWaiting((*bank)[m.index])};
}

rom::Result<MessageBuffers> Game::buffersOf(const script::ScriptState &scripts) const {
	constexpr std::uint16_t kDigitZero = 0x121;  // the font's '0' (text.md, Characters)
	MessageBuffers out;
	const auto digits = [&](std::uint32_t value) {
		std::vector<std::uint16_t> d;
		do {
			d.insert(d.begin(), static_cast<std::uint16_t>(kDigitZero + value % 10));
			value /= 10;
		} while (value != 0);
		return d;
	};
	if (scripts.legend) {
		// 763's scene's messages name the player alone, as word 0 (script-commands/700-799.md, Command 763).
		script::ScriptState player;
		player.buffers[0] = script::Text::PlayerName;
		return buffersOf(player);
	}
	if (const std::optional<SceneWords> words = sceneWords(scripts)) {
		// A Battle Frontier scene's text, its word slots in the buffers (frontier-scripts.md, Text).
		script::ScriptState slots;
		slots.buffers = words->kinds;
		slots.bufferValues = words->values;
		return buffersOf(slots);
	}
	if (scripts.message && scripts.message->ownWords) {
		// 511's own words (script-commands/500-599.md, Command 511): a number, then species names.
		const script::OwnWords &own = *scripts.message->ownWords;
		out[0] = digits(own.number);
		auto bytes = banks_(*script::textBank(script::Text::SpeciesName));
		auto bank = bytes ? formats::readBank(*bytes, glyphs_) : std::unexpected(Error{bytes.error().message});
		for (std::size_t i = 0; i < own.species.size() && i + 1 < out.size(); ++i) {
			if (!bank || own.species[i] >= bank->size()) {
				return std::unexpected(Error{std::format("511's word {}: no species {}", i + 1, own.species[i])});
			}
			for (const formats::Token &t : (*bank)[own.species[i]].tokens) {
				if (t.kind == formats::Token::Kind::Character) {
					out[i + 1].push_back(t.code);
				}
			}
		}
		return out;
	}
	for (std::size_t n = 0; n < scripts.buffers.size(); ++n) {
		const script::Text kind = scripts.buffers[n];
		if (kind == script::Text::PaddedNumber) {
			out[n] = paddedDigits(scripts.bufferNumbers[n]);
			continue;
		}
		if (kind == script::Text::Number) {
			out[n] = digits(scripts.bufferValues[n]);
			continue;
		}
		if (kind == script::Text::PhraseWord) {
			// A phrase word's text, from its own bank (script-commands/500-599.md, Command 581); nothing for none.
			const std::uint16_t word = scripts.bufferValues[n];
			if (word == script::kNoPhraseWord) {
				continue;
			}
			const auto entry = script::phraseWordEntry(word);
			auto bytes = entry ? banks_(entry->first) : std::unexpected(Error{std::format("no phrase word {}", word)});
			auto bank = bytes ? formats::readBank(*bytes, glyphs_) : std::unexpected(Error{bytes.error().message});
			if (!bank || entry->second >= bank->size()) {
				return std::unexpected(Error{std::format("message buffer {}: phrase word {} has no text", n, word)});
			}
			for (const formats::Token &t : (*bank)[entry->second].tokens) {
				if (t.kind == formats::Token::Kind::Character) {
					out[n].push_back(t.code);
				}
			}
			continue;
		}
		if (const auto banked = script::textBank(kind)) {
			// The entry's letters and signs; its colour commands are not drawn (O35).
			const std::uint16_t number = *banked;
			auto bytes = banks_(number);
			auto bank = bytes ? formats::readBank(*bytes, glyphs_) : std::unexpected(Error{bytes.error().message});
			if (!bank) {
				return std::unexpected(Error{std::format("message buffer {}: {}", n, bank.error().message)});
			}
			std::uint16_t item = scripts.bufferValues[n];
			if (kind == script::Text::MachineMove) {
				// Not a TM or HM: move 0 (script-commands/200-299.md, Command 211).
				const std::size_t k = item - std::size_t{formats::item::firstMachine};
				item = item >= formats::item::firstMachine && k < wildWorld_->machineMoves.size()
						   ? wildWorld_->machineMoves[k]
						   : 0;
			}
			if (kind == script::Text::RibbonName) {
				// The ribbon's name entry (script-commands/500-599.md, Command 562).
				if (item >= ribbonNames_.size()) {
					return std::unexpected(Error{std::format("message buffer {}: no ribbon {}", n, item)});
				}
				item = ribbonNames_[item];
			}
			if (kind == script::Text::PlaceName) {
				// The zone's place (script-commands/200-299.md, Command 226).
				if (item >= wildWorld_->zonePlaces.size()) {
					return std::unexpected(Error{std::format("message buffer {}: no zone {}", n, item)});
				}
				item = wildWorld_->zonePlaces[item];
			}
			if (item >= bank->size()) {
				return std::unexpected(Error{std::format("message buffer {}: no entry {} in bank {}", n, item, number)});
			}
			for (const formats::Token &t : (*bank)[item].tokens) {
				if (t.kind == formats::Token::Kind::Character) {
					out[n].push_back(t.code);
				}
			}
			continue;
		}
		const std::uint16_t slot = scripts.bufferValues[n];
		if (kind == script::Text::MemberName && slot >= wild_.party.size()) {
			return std::unexpected(Error{std::format("message buffer {}: no party member {}", n, slot)});
		}
		std::array<std::uint16_t, 11> boxName{};
		const bool groupText = kind == script::Text::GroupName || kind == script::Text::GroupLeader;
		if (groupText && (!scripts.groups || slot >= scripts.groups->size())) {
			return std::unexpected(Error{std::format("message buffer {}: no group record {}", n, slot)});
		}
		const bool dayCareText = kind == script::Text::DayCareName || kind == script::Text::DayCareTrainer;
		if (dayCareText && (slot >= dayCare_.slots.size() || !dayCare_.slots[slot])) {
			return std::unexpected(Error{std::format("message buffer {}: no Pokémon in Day Care slot {}", n, slot)});
		}
		const std::vector<std::uint16_t> dayCareTrainerName =
			kind == script::Text::DayCareTrainer ? dayCareTrainer(slot) : std::vector<std::uint16_t>{};
		if (kind == script::Text::BoxMemberName) {
			script::Input boxes;
			giveBoxMembers(boxes, startSave_ ? &*startSave_ : nullptr, wild_.boxes);
			if (slot >= boxes.boxMembers->size() || !(*boxes.boxMembers)[slot]) {
				return std::unexpected(Error{std::format("message buffer {}: no Pokémon in box slot {}", n, slot)});
			}
			boxName = (*boxes.boxMembers)[slot]->nickname;
		}
		const std::span<const std::uint16_t> name =
			kind == script::Text::PlayerName      ? std::span<const std::uint16_t>(playerName_)
			: kind == script::Text::RivalName     ? std::span<const std::uint16_t>(rivalName_)
			: kind == script::Text::MemberName    ? std::span<const std::uint16_t>(wild_.party[slot].nickname)
			: kind == script::Text::BoxMemberName ? std::span<const std::uint16_t>(boxName)
			: kind == script::Text::DayCareName   ? std::span<const std::uint16_t>(dayCare_.slots[slot]->pokemon.nickname)
			: kind == script::Text::DayCareTrainer ? std::span<const std::uint16_t>(dayCareTrainerName)
			: kind == script::Text::GroupName     ? std::span<const std::uint16_t>((*scripts.groups)[slot].group)
			: kind == script::Text::GroupLeader   ? std::span<const std::uint16_t>((*scripts.groups)[slot].leader)
			: kind == script::Text::Letters       ? std::span<const std::uint16_t>(scripts.bufferLetters[n])
			: kind == script::Text::StoneWordText && scripts.stoneWord ? std::span<const std::uint16_t>(*scripts.stoneWord)
												  : std::span<const std::uint16_t>();
		// A new game's stone word is all 0, shown as nothing (guess).
		const bool zeroEnds = kind == script::Text::StoneWordText;
		for (const std::uint16_t code : name) {
			if (code == 0xFFFF || (zeroEnds && code == 0)) {
				break;
			}
			out[n].push_back(code);
		}
	}
	return out;
}

}  // namespace pt::apps
