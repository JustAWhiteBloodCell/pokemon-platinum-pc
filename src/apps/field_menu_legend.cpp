#include "apps/field_menu_legend.h"

#include <algorithm>
#include <utility>

#include "apps/field_menu.h"
#include "apps/menu_draw.h"
#include "apps/play.h"

namespace pt::apps {

namespace {

// The darkness on a line from `from` frames (kLegendBlack, or 0) to `to` frames (the other end).
std::uint8_t ramp(std::uint32_t frame, std::uint32_t from, std::uint32_t to, bool darkening) {
	if (frame <= from) {
		return darkening ? 0 : kLegendBlack;
	}
	if (frame >= to) {
		return darkening ? kLegendBlack : 0;
	}
	const std::uint32_t done = kLegendBlack * (frame - from) / (to - from);
	return static_cast<std::uint8_t>(darkening ? done : kLegendBlack - done);
}

bool confirmOrCancel(const input::Actions &keys) {
	return input::has(keys, input::Action::Confirm) || input::has(keys, input::Action::Cancel);
}

}  // namespace

LegendScene::LegendScene(LegendSetup setup) : setup_(std::move(setup)) {}

std::uint8_t LegendScene::fieldDarkness() const { return ramp(frame_, 0, kFieldDark, true); }

std::uint8_t LegendScene::sceneDarkness() const { return ramp(frame_, kSceneFrom, kSceneLit, false); }

void LegendScene::to(LegendPhase p) {
	phase_ = p;
	phaseFrame_ = 0;
}

void LegendScene::startMessage(std::size_t n) {
	message_ = n;
	after_.reset();
	box_ = MessageBox{};
	box_.pages = pagesOf(shown());
	box_.breaks = lineBreaksOf(shown(), 0);
}

void LegendScene::step(const input::Actions &pressed, const input::Actions &held) {
	sounds_.clear();
	if (phase_ == LegendPhase::Ended) {
		return;
	}
	++frame_;
	++phaseFrame_;
	switch (phase_) {
	case LegendPhase::Opening:
		if (frame_ >= kFirstMessage) {
			to(LegendPhase::Messages);
			startMessage(0);
		}
		return;
	case LegendPhase::Messages:
		stepMessage(pressed, held);
		return;
	case LegendPhase::Running:
		if (phaseFrame_ >= kRunning) {
			to(LegendPhase::Ended);
		}
		return;
	case LegendPhase::Ended:
		return;
	}
}

// A page prints at the player's speed (Confirm or Cancel held speeds it up); a printed page waits for Confirm or
// Cancel, which turns it; after the last page's key the box stays kAfterMessage frames, then the next message or the
// scene's run starts.
void LegendScene::stepMessage(const input::Actions &pressed, const input::Actions &held) {
	if (after_) {
		if (++*after_ < kAfterMessage) {
			return;
		}
		if (message_ + 1 < kLegendMessages) {
			startMessage(message_ + 1);
		} else {
			to(LegendPhase::Running);
		}
		return;
	}
	if (!box_.printed()) {
		if (box_.held) {
			box_.sped = 0;
		}
		printFrame(box_, setup_.letterFrames, confirmOrCancel(held));
		return;
	}
	if (!confirmOrCancel(pressed)) {
		return;
	}
	sounds_.push_back(kPageSound);
	if (box_.page + 1 < box_.pages) {
		++box_.page;
		box_.letters = 0;
		box_.first = true;
		box_.wait = 1;
		box_.breaks = lineBreaksOf(shown(), box_.page);
	} else {
		after_ = 0;
	}
}

render::Picture legendPicture(const LegendScene &scene, const formats::Font &font, const MessageArt &text) {
	render::Picture out{{kScreenWidth, kScreenHeight},
						std::vector<std::uint8_t>(std::size_t{kScreenWidth} * kScreenHeight * render::kRgbaBytes, 0)};
	const std::uint32_t alpha =
		scene.frame() < kFieldDark ? std::uint32_t{render::kOpaque} * scene.fieldDarkness() / kLegendBlack
								   : render::kOpaque;
	for (std::size_t i = render::kAlpha; i < out.rgba.size(); i += render::kRgbaBytes) {
		out.rgba[i] = static_cast<std::uint8_t>(alpha);
	}
	if (scene.phase() == LegendPhase::Messages) {
		pasteOpaque(out, messagePicture(scene.shown(), scene.box().page, font, text, {}, {}, scene.box().letters),
					kMessageBoxAt[0], kMessageBoxAt[1]);
	}
	return out;
}

// 763 covers the field with its scene (field-menus.md, The Spear Pillar scene): bank 234's messages, or none if the
// bank cannot be read, in which case the scene still runs its time.
void FieldMenus::openLegend(const Game &game) {
	if (game.scripts().screen != script::Screen::Legend) {
		legend_.reset();  // a state loaded without 763's screen closes it
		return;
	}
	if (legend_ || legendEnded_) {
		return;
	}
	LegendSetup setup;
	auto file = tree_->member(kBankArchive, kLegendBank);
	auto bank = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
	for (std::size_t i = 0; i < kLegendMessages; ++i) {
		if (bank && kLegendEntries[i] < bank->size()) {
			setup.messages[i] = (*bank)[kLegendEntries[i]];
		}
	}
	setup.letterFrames = letterFrames_;
	legend_.emplace(std::move(setup));
}

bool FieldMenus::stepLegend(const input::Actions &pressed, const input::Actions &held) {
	legend_->step(pressed, held);
	sounds_.insert(sounds_.end(), legend_->sounds().begin(), legend_->sounds().end());
	if (legend_->phase() == LegendPhase::Ended) {
		legend_.reset();
		legendEnded_ = true;
	}
	return true;
}

}  // namespace pt::apps
