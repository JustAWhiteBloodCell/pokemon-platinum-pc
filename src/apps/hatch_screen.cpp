#include "apps/hatch_screen.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <string>

#include "apps/menu_draw.h"
#include "convert/g2d.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;
namespace g2d = formats::g2d;

// egg_data.narc's members (field-menus.md, The hatch scene).
constexpr const char *kArchive = "demo/egg/data/egg_data.narc";
constexpr std::size_t kBackTiles = 0, kBackScreen = 1, kEggAnimations = 2, kEggCells = 3, kEggTiles = 4,
					  kStreakAnimations = 5, kStreakCells = 6, kStreakTiles = 7, kBackColors = 8, kEggColors = 9,
					  kStreakColors = 10;

// Overlay 119's shake tables (field-menus.md, The hatch scene): per shake, ten s16 steps in x, then in y, each list
// ended by kStepsEnd; then ten floats of scale in x, then in y, the x list ended by 0.
constexpr std::uint32_t kHatchOverlay = 119;
constexpr rom::CodeTable kXSteps{kHatchOverlay, 0x16F8}, kYSteps{kHatchOverlay, 0x1748};
constexpr rom::CodeTable kXScales{kHatchOverlay, 0x17EC}, kYScales{kHatchOverlay, 0x188C};
constexpr std::size_t kShakeEntries = 10;
constexpr std::int16_t kStepsEnd = 0xFF;

template <typename T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(bytes.error());
	if (!out) {
		return std::unexpected(
			Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

// The frames after 428 on which the game's pictures change (tools/harness/menu_hatch.py; field-menus.md, The hatch
// scene): the fade in from black, the egg's stages, each shake's first step, the egg hidden, the white flash's first
// step, the streaks' first move, the Pokémon and the window shown, the flash's way back and the Pokémon's own. The
// registers, sprites and palettes change 3 frames before the pictures show them.
constexpr std::uint32_t kPictureLag = 3;
constexpr std::uint32_t kFadeInFrame = 27 + kPictureLag;
constexpr std::array<std::uint8_t, 7> kFadeIn{16, 13, 10, 8, 5, 2, 0};
constexpr std::array<std::uint32_t, 5> kAnimationFrames{101 + kPictureLag, 123 + kPictureLag, 159 + kPictureLag,
														211 + kPictureLag, 273 + kPictureLag};
constexpr std::array<std::pair<std::uint32_t, std::size_t>, 5> kShakeStarts{
	{{103 + kPictureLag, 0}, {125 + kPictureLag, 0}, {149 + kPictureLag, 1}, {201 + kPictureLag, 2},
	 {263 + kPictureLag, 3}}};
constexpr std::uint32_t kEggHidden = 283 + kPictureLag, kWhiteFrame = 301 + kPictureLag,
						kStreaksMove = 303 + kPictureLag, kShown = 335 + kPictureLag, kWhiteBack = 385 + kPictureLag,
						kPokemonBack = 387 + kPictureLag;
constexpr std::uint8_t kWhiteStep = 2, kWhiteFull = 16;
// The messages: entry 0 starts printing; entry 1 waits for it and for the cry and the fanfare after it (measured for
// Turtwig: the fanfare starts at 456 and entry 1 at 733; another species' cry is longer or shorter, O108).
constexpr std::uint32_t kFirstMessage = 421 + kPictureLag, kSecondMessage = 733 + kPictureLag;
// The streaks' rows as they appear, their step a tick, and where each stops and is hidden.
// Both streaks show egg_data's one streak cell, 256 x 48 from its origin, wider than drawCellAt reaches.
constexpr std::size_t kStreakCell = 0;
constexpr std::uint32_t kStreakReach = 256;
constexpr std::int32_t kStreakTop = -16, kStreakBottom = 144, kStreakStep = 4, kTopEnd = -48, kBottomEnd = 192;
// After the answer: the fade to black's first step (6 frames after the answer's sound in the registers) and its
// levels.
constexpr std::uint32_t kFadeOutAfter = 6 + kPictureLag;
constexpr std::array<std::uint8_t, 6> kFadeOut{2, 5, 7, 10, 13, 16};
// The egg's actor and its sprite's box (64 x 64, its top left 32 up and left of the actor); the streaks' actors.
constexpr std::int32_t kEggX = 128, kEggY = 120, kEggHalf = 32;
// The Pokémon's front sprite: its middle's x and the row it stands on before its blank rows.
constexpr std::int32_t kPokemonX = 128, kPokemonY = 96;
// The DS's affine sprites: 256 is a scale of 1.
constexpr float kAffineOne = 256;
constexpr int kAffineShift = 8;

std::uint32_t ticksSince(std::uint32_t frame, std::uint32_t from) { return (frame - from) / kHatchTickFrames; }

// Each colour raised toward white by `steps` 16ths, on 5 bits.
void whiten(render::Picture &picture, std::uint8_t steps) {
	if (steps == 0) {
		return;
	}
	for (std::size_t i = 0; i < picture.rgba.size(); i += render::kRgbaBytes) {
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			const unsigned v = narrow8(picture.rgba[i + c]);
			picture.rgba[i + c] = widen5(v + ((kChannelMask - v) * steps) / kBlendFull);
		}
	}
}

}  // namespace

Result<HatchArt> readHatchArt(const rom::Image &image, const fs::Tree &tree) {
	HatchArt art;
	auto backTiles = member<g2d::Tiles>(tree, kBackTiles, g2d::readTiles);
	auto backScreen = member<g2d::Screen>(tree, kBackScreen, g2d::readScreen);
	auto backColors = member<g2d::Palettes>(tree, kBackColors, g2d::readPalettes);
	auto eggCells = member<g2d::Cells>(tree, kEggCells, g2d::readCells);
	auto eggAnimations = member<g2d::Animations>(tree, kEggAnimations, g2d::readAnimations);
	auto eggTiles = member<g2d::Tiles>(tree, kEggTiles, g2d::readTiles);
	auto eggColors = member<g2d::Palettes>(tree, kEggColors, g2d::readPalettes);
	auto streakCells = member<g2d::Cells>(tree, kStreakCells, g2d::readCells);
	auto streakAnimations = member<g2d::Animations>(tree, kStreakAnimations, g2d::readAnimations);
	auto streakTiles = member<g2d::Tiles>(tree, kStreakTiles, g2d::readTiles);
	auto streakColors = member<g2d::Palettes>(tree, kStreakColors, g2d::readPalettes);
	for (const auto *failed : {backTiles.has_value() ? nullptr : &backTiles.error(),
							   backScreen.has_value() ? nullptr : &backScreen.error(),
							   backColors.has_value() ? nullptr : &backColors.error(),
							   eggCells.has_value() ? nullptr : &eggCells.error(),
							   eggAnimations.has_value() ? nullptr : &eggAnimations.error(),
							   eggTiles.has_value() ? nullptr : &eggTiles.error(),
							   eggColors.has_value() ? nullptr : &eggColors.error(),
							   streakCells.has_value() ? nullptr : &streakCells.error(),
							   streakAnimations.has_value() ? nullptr : &streakAnimations.error(),
							   streakTiles.has_value() ? nullptr : &streakTiles.error(),
							   streakColors.has_value() ? nullptr : &streakColors.error()}) {
		if (failed) {
			return std::unexpected(*failed);
		}
	}
	art.backTiles = std::move(*backTiles);
	art.backScreen = std::move(*backScreen);
	art.backColors = std::move(*backColors);
	art.eggCells = std::move(*eggCells);
	art.eggAnimations = std::move(*eggAnimations);
	art.eggTiles = std::move(*eggTiles);
	art.eggColors = std::move(*eggColors);
	art.streakCells = std::move(*streakCells);
	art.streakAnimations = std::move(*streakAnimations);
	art.streakTiles = std::move(*streakTiles);
	art.streakColors = std::move(*streakColors);
	constexpr std::size_t kStepBytes = 2 * kShakeEntries, kScaleBytes = 4 * kShakeEntries;
	auto xs = rom::codeAt(image, kXSteps, kStepBytes * kHatchShakes);
	auto ys = rom::codeAt(image, kYSteps, kStepBytes * kHatchShakes);
	auto sx = rom::codeAt(image, kXScales, kScaleBytes * kHatchShakes);
	auto sy = rom::codeAt(image, kYScales, kScaleBytes * kHatchShakes);
	if (!xs || !ys || !sx || !sy) {
		return std::unexpected(Error{"the hatch scene's shakes: " +
									 (!xs ? xs.error() : !ys ? ys.error() : !sx ? sx.error() : sy.error()).message});
	}
	const auto steps = [](rom::Bytes table, std::size_t shake) {
		std::vector<std::int16_t> out;
		for (std::size_t k = 0; k < kShakeEntries; ++k) {
			const auto v = static_cast<std::int16_t>(rom::le16(table, (shake * kShakeEntries + k) * 2));
			if (v == kStepsEnd) {
				break;
			}
			out.push_back(v);
		}
		return out;
	};
	const auto scales = [](rom::Bytes table, std::size_t shake, std::size_t count) {
		std::vector<float> out;
		for (std::size_t k = 0; k < count; ++k) {
			out.push_back(std::bit_cast<float>(rom::le32(table, (shake * kShakeEntries + k) * 4)));
		}
		return out;
	};
	for (std::size_t s = 0; s < kHatchShakes; ++s) {
		HatchShake &shake = art.shakes[s];
		shake.xs = steps(*xs, s);
		shake.ys = steps(*ys, s);
		std::size_t count = 0;
		while (count < kShakeEntries && std::bit_cast<float>(rom::le32(*sx, (s * kShakeEntries + count) * 4)) != 0) {
			++count;
		}
		shake.scaleX = scales(*sx, s, count);
		shake.scaleY = scales(*sy, s, count);
	}
	return art;
}

HatchShot hatchShotAt(const std::array<HatchShake, kHatchShakes> &shakes, std::uint32_t frame) {
	HatchShot shot;
	const std::size_t inStep = frame < kFadeInFrame ? 0 : ticksSince(frame, kFadeInFrame);
	shot.black = kFadeIn[std::min(inStep, kFadeIn.size() - 1)];
	shot.eggAnimation = static_cast<std::uint8_t>(std::ranges::count_if(kAnimationFrames, [&](std::uint32_t f) {
		return frame >= f;
	}));
	// Each shake moves the egg by its steps, a step a tick, and scales it; the moves add up, and a list that ends
	// leaves the egg where it is. Shakes end where they started.
	for (const auto &[start, index] : kShakeStarts) {
		if (frame < start) {
			break;
		}
		const HatchShake &s = shakes.at(index);
		const std::size_t done = ticksSince(frame, start) + 1;
		std::int32_t x = 0, y = 0;
		for (std::size_t k = 0; k < std::min(done, s.xs.size()); ++k) {
			x += s.xs[k];
		}
		for (std::size_t k = 0; k < std::min(done, s.ys.size()); ++k) {
			y += s.ys[k];
		}
		shot.eggX = x;
		shot.eggY = y;
		shot.scaleX = shot.scaleY = 1;
		if (done <= s.scaleX.size()) {
			shot.scaleX = s.scaleX[done - 1];
			shot.scaleY = s.scaleY[done - 1];
		}
	}
	shot.egg = frame < kEggHidden;
	// The white flash: 2 sixteenths a tick up to white, and after the Pokémon shows, back down; the Pokémon, white
	// as it shows, comes back a sixteenth a tick.
	if (frame >= kWhiteFrame) {
		const std::uint32_t up = kWhiteStep * ticksSince(frame, kWhiteFrame);
		shot.white = static_cast<std::uint8_t>(std::min<std::uint32_t>(kWhiteFull, up));
	}
	if (frame >= kWhiteBack) {
		const std::uint32_t back = kWhiteStep * ticksSince(frame, kWhiteBack);
		shot.white = static_cast<std::uint8_t>(back >= kWhiteFull ? 0 : kWhiteFull - back);
	}
	const std::uint32_t pokemonBack = frame < kPokemonBack ? 0 : ticksSince(frame, kPokemonBack);
	shot.pokemonWhite = static_cast<std::uint8_t>(pokemonBack >= kWhiteFull ? 0 : kWhiteFull - pokemonBack);
	// The streaks stand at the top and the bottom from the start; they move apart a step a tick until each is past
	// its end, where it is hidden.
	const std::uint32_t moved = frame < kStreaksMove ? 0 : ticksSince(frame, kStreaksMove);
	shot.streakTop = kStreakTop - kStreakStep * static_cast<std::int32_t>(moved);
	shot.streakBottom = kStreakBottom + kStreakStep * static_cast<std::int32_t>(moved);
	shot.topStreak = shot.streakTop > kTopEnd;
	shot.bottomStreak = shot.streakBottom < kBottomEnd;
	shot.pokemon = shot.window = frame >= kShown;
	return shot;
}

HatchScreen::HatchScreen(std::array<formats::Message, 4> entries, std::vector<std::uint16_t> name,
						 std::uint8_t letterFrames)
	: entries_(std::move(entries)), letterFrames_(std::max<std::uint8_t>(letterFrames, 1)) {
	buffers_[0] = std::move(name);
}

HatchShot HatchScreen::shot(const std::array<HatchShake, kHatchShakes> &shakes) const {
	HatchShot shot = hatchShotAt(shakes, frame_);
	if (answer_ && frame_ >= answeredAt_ + kFadeOutAfter) {
		const std::size_t outStep = ticksSince(frame_, answeredAt_ + kFadeOutAfter);
		shot.black = kFadeOut[std::min(outStep, kFadeOut.size() - 1)];
	}
	return shot;
}

bool HatchScreen::ended() const {
	return answer_ && frame_ >= answeredAt_ + kFadeOutAfter + kHatchTickFrames * (kFadeOut.size() - 1);
}

void HatchScreen::step(const input::Actions &pressed, const input::Actions &held) {
	sounds_.clear();
	cried_ = false;
	++frame_;
	if (std::ranges::contains(kHatchShakeSoundFrames, frame_)) {
		sounds_.push_back(kHatchShakeSound);
	}
	if (frame_ == kHatchBreakFrame) {
		sounds_.push_back(kHatchBreakSound);
	}
	const auto open = [&](std::uint8_t entry) {
		message_ = entry;
		box_ = MessageBox{};
		box_.breaks = lineBreaksOf(entries_.at(entry), 0, buffers_);
	};
	if (frame_ == kFirstMessage) {
		open(0);
	}
	cried_ = frame_ == kHatchCryFrame;
	using input::Action;
	if (answer_ || !message_) {
		return;
	}
	if (list_) {
		if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
			list_ = static_cast<std::uint8_t>(*list_ ^ 1);
		}
		const bool no = input::has(pressed, Action::Cancel);
		if (no || input::has(pressed, Action::Confirm)) {
			answer_ = !no && *list_ == 0;
			answeredAt_ = frame_;
			sounds_.push_back(kHatchAnswerSound);
			list_.reset();
		}
		return;
	}
	// A or B held prints a letter on the next frame (field-menus.md, The hatch scene).
	if (!box_.printed()) {
		if (box_.held) {
			box_.sped = 0;
		}
		printFrame(box_, letterFrames_, input::has(held, Action::Confirm) || input::has(held, Action::Cancel));
	} else if (*message_ == 0 && frame_ >= kSecondMessage) {
		open(1);
	} else if (*message_ == 1) {
		list_ = 0;
	}
}

render::Picture hatchPicture(const HatchLook &look, const HatchScreen &screen) {
	const HatchArt &art = *look.art;
	const HatchShot shot = screen.shot(art.shakes);
	render::Picture out = blackScreen();
	drawLayer(out, art.backScreen, art.backTiles, art.backColors.colors);
	if (shot.egg) {
		// The egg's cell for its stage, drawn alone, then scaled about its box's middle as the DS's affine sprites
		// sample: each pixel of the box takes the source pixel at the scale's inverse, 256ths, truncated.
		render::Picture egg{{kScreenWidth, kScreenHeight}, std::vector<std::uint8_t>(out.rgba.size(), 0)};
		// The egg's one sequence holds the stages of its cracking as frames; the scene picks the frame.
		const auto &sequences = art.eggAnimations.sequences;
		const std::size_t cell = !sequences.empty() && shot.eggAnimation < sequences.front().frames.size()
									 ? sequences.front().frames[shot.eggAnimation].element.cell
									 : 0;
		drawCellAt(egg, art.eggCells, cell, art.eggTiles, art.eggColors, kEggX, kEggY);
		const auto pa = static_cast<std::int32_t>(kAffineOne / shot.scaleX);
		const auto pd = static_cast<std::int32_t>(kAffineOne / shot.scaleY);
		for (std::int32_t py = 0; py < 2 * kEggHalf; ++py) {
			for (std::int32_t px = 0; px < 2 * kEggHalf; ++px) {
				const std::int32_t sx = kEggX + ((pa * (px - kEggHalf)) >> kAffineShift);
				const std::int32_t sy = kEggY + ((pd * (py - kEggHalf)) >> kAffineShift);
				const bool inside = sx >= kEggX - kEggHalf && sx < kEggX + kEggHalf && sy >= kEggY - kEggHalf &&
									sy < kEggY + kEggHalf;
				if (!inside) {
					continue;
				}
				const std::size_t from =
					(static_cast<std::size_t>(sy) * kScreenWidth + static_cast<std::size_t>(sx)) * render::kRgbaBytes;
				if (egg.rgba[from + render::kAlpha] == 0) {
					continue;
				}
				const std::int64_t dx = kEggX - kEggHalf + shot.eggX + px, dy = kEggY - kEggHalf + shot.eggY + py;
				if (dx < 0 || dy < 0 || dx >= kScreenWidth || dy >= kScreenHeight) {
					continue;
				}
				const std::size_t to =
					(static_cast<std::size_t>(dy) * kScreenWidth + static_cast<std::size_t>(dx)) * render::kRgbaBytes;
				std::memcpy(&out.rgba[to], &egg.rgba[from], render::kRgbaBytes);
			}
		}
	}
	whiten(out, shot.white);
	if (shot.window && look.font && look.text) {
		// The window shows empty until entry 0 prints.
		const std::uint8_t entry = screen.message().value_or(0);
		const std::size_t letters = screen.message() ? screen.letters() : 0;
		render::Picture box =
			messagePicture(screen.entries().at(entry), 0, *look.font, *look.text, screen.buffers(), {}, letters);
		whiten(box, shot.white);
		pasteOpaque(out, box, kMessageBoxAt[0], kMessageBoxAt[1]);
	}
	if (shot.pokemon && look.pokemon) {
		const formats::Image &p = look.pokemon->picture;
		render::Picture sprite{{p.width, p.height}, p.rgba};
		whiten(sprite, shot.pokemonWhite);
		pasteOpaque(out, sprite, kPokemonX - static_cast<std::int32_t>(p.width / 2),
					kPokemonY + look.pokemon->height - static_cast<std::int32_t>(p.height / 2));
	}
	// The streaks keep their colours through the flash.
	if (auto streak = convert::cellImage(art.streakCells, kStreakCell, art.streakTiles, art.streakColors,
										{.half = kStreakReach})) {
		const std::array<std::pair<bool, std::int32_t>, 2> streaks{
			{{shot.topStreak, shot.streakTop}, {shot.bottomStreak, shot.streakBottom}}};
		for (const auto &[shown, row] : streaks) {
			if (shown) {
				pasteOpaque(out, streak->rgba, streak->width, streak->height, -std::int64_t{kStreakReach},
							std::int64_t{row} - kStreakReach);
			}
		}
	}
	if (screen.list() && look.font && look.menu) {
		const auto words = [&](std::size_t entry) { return characters(screen.entries().at(entry)); };
		pasteOpaque(out, yesNoPicture(*look.menu, *look.font, words(2), words(3), *screen.list()), kYesNoAt[0],
					kYesNoAt[1]);
	}
	// The fade to black darkens each colour in 16ths, on 5 bits.
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			const unsigned v = narrow8(out.rgba[i + c]);
			out.rgba[i + c] = widen5(v - (v * shot.black) / kBlendFull);
		}
	}
	return out;
}

}  // namespace pt::apps
