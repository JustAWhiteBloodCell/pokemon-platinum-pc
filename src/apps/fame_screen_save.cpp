#include "apps/fame_screen_save.h"

#include <algorithm>
#include <string>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

// Frames from the scene's end (FameScreen::ended), in the game's pictures (field-menus.md, The game clear's save): the
// box opens at +54, its first letter and the clock a frame later.
constexpr std::uint32_t kBoxAfter = 54;
// The game's write takes as long as its flash does (about 1,400 frames in the harness); the engine's is done at once,
// and the clock turns once (128 frames) after the saving line is out: the engine's choice, not the game's. Two frames
// later the saved line's first letter replaces the saving line; the clock goes the frame after.
constexpr std::uint32_t kWriteFrames = kClockPictures * kClockFrames, kResultAfter = 2;
// After the saved line's last letter: the sound, then the fade out by two 16ths every 2 frames, then the credits.
constexpr std::uint32_t kSoundAfter = 5, kFadeAfter = 48, kFadeStepFrames = 2, kCreditsAfterFade = 21;
constexpr std::uint8_t kFadeStep = 2, kBlack = 16;
// The box on the screen, and the clock in the box: tile (30, 3).
constexpr std::int64_t kClockX = 240, kClockY = 24;
constexpr std::uint32_t kClockTiles = 2;
constexpr unsigned kTile = 8;

MessageBox boxOf(std::vector<bool> breaks) {
	MessageBox box;
	box.breaks = std::move(breaks);
	return box;
}

void print(MessageBox &box, std::uint8_t each, std::uint32_t frame, std::optional<std::uint32_t> &out) {
	if (!box.printed()) {
		printFrame(box, each, false);
	}
	if (box.printed() && !out) {
		out = frame;
	}
}

}  // namespace

Result<ClearSaveArt> readClearSaveArt(const fs::Tree &tree, const std::vector<formats::Message> &bank,
									  std::uint8_t style, bool saved, const std::vector<std::uint16_t> &name) {
	const std::uint16_t result = saved ? kClearSavedEntry : kClearUnsavedEntry;
	if (bank.size() <= std::max(kClearSavingEntry, result)) {
		return std::unexpected(Error{"176's save, bank 213: too short"});
	}
	auto box = readMessageArt(tree, style);
	if (!box) {
		return std::unexpected(Error{"176's save: " + box.error().message});
	}
	auto frames = tree.archive("graphic/pl_winframe.narc");
	auto member = frames ? frames->member(kClockMember) : std::unexpected(frames.error());
	auto clock = member ? formats::g2d::readTiles(*member) : std::unexpected(member.error());
	if (!clock) {
		return std::unexpected(Error{"176's save, the clock: " + clock.error().message});
	}
	if (clock->count() < kClockPictures * kClockTiles * kClockTiles) {
		return std::unexpected(Error{"176's save, the clock: " + std::to_string(clock->count()) + " tiles, not 32"});
	}
	ClearSaveArt art{std::move(*box), std::move(*clock), bank[kClearSavingEntry], bank[result], {}};
	art.buffers[0] = name;
	return art;
}

ClearSaveScreen::ClearSaveScreen(std::vector<bool> saving, std::vector<bool> result, std::uint8_t letterFrames)
	: saving_(boxOf(std::move(saving))), result_(boxOf(std::move(result))), letterFrames_(letterFrames) {}

void ClearSaveScreen::step() {
	++frame_;
	if (frame_ <= kBoxAfter) {
		return;
	}
	if (!savingOut_ || frame_ < *savingOut_ + kWriteFrames + kResultAfter) {
		print(saving_, letterFrames_, frame_, savingOut_);
		return;
	}
	print(result_, letterFrames_, frame_, resultOut_);
}

ClearSaveShot ClearSaveScreen::shot() const {
	ClearSaveShot shot;
	if (frame_ < kBoxAfter) {
		return shot;
	}
	shot.box = true;
	const std::uint32_t result = savingOut_ ? *savingOut_ + kWriteFrames + kResultAfter : UINT32_MAX;
	if (frame_ > kBoxAfter && frame_ <= result) {
		shot.clock = (frame_ - kBoxAfter - 1) / kClockFrames % kClockPictures;
	}
	shot.result = frame_ >= result;
	shot.letters = shot.result ? result_.letters : saving_.letters;
	if (resultOut_ && frame_ >= *resultOut_ + kFadeAfter) {
		const std::uint32_t steps = (frame_ - *resultOut_ - kFadeAfter) / kFadeStepFrames + 1;
		shot.black = static_cast<std::uint8_t>(std::min<std::uint32_t>(kBlack, steps * kFadeStep));
	}
	return shot;
}

std::optional<std::uint16_t> ClearSaveScreen::sound() const {
	return resultOut_ && frame_ == *resultOut_ + kSoundAfter ? std::optional(kClearSavedSound) : std::nullopt;
}

bool ClearSaveScreen::ended() const { return resultOut_ && frame_ >= *resultOut_ + kFadeAfter + kCreditsAfterFade; }

render::Picture clearSavePicture(const ClearSaveArt &art, const formats::Font &font, const ClearSaveShot &shot) {
	render::Picture out = blackScreen();
	if (!shot.box) {
		return out;
	}
	render::Picture box = messagePicture(shot.result ? art.result : art.saving, 0, font, art.box, art.buffers, {},
										 shot.letters);
	if (shot.clock) {
		const std::size_t first = std::size_t{*shot.clock} * kClockTiles * kClockTiles;
		for (std::uint32_t t = 0; t < kClockTiles * kClockTiles; ++t) {
			for (unsigned y = 0; y < kTile; ++y) {
				for (unsigned x = 0; x < kTile; ++x) {
					const std::uint8_t v = art.clock.pixel(first + t, x, y);
					if (v != 0) {
						putPixel15(box, kClockX + (t % kClockTiles) * kTile + x, kClockY + (t / kClockTiles) * kTile + y,
								   art.box.frameColors[v]);
					}
				}
			}
		}
	}
	pasteOpaque(out, box, kMessageBoxAt[0], kMessageBoxAt[1]);
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			const unsigned v = narrow8(out.rgba[i + c]);
			out.rgba[i + c] = widen5(v - (v * shot.black) / kBlendFull);
		}
	}
	return out;
}

}  // namespace pt::apps
