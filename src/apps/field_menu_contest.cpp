// 257's contest screen over the field (docs/design/contest.md, The screens): opened as the script opens the stage,
// stepped with the presses, drawn each frame, and handed back once the player has played it.

#include "apps/field_menu.h"
#include "apps/menu_draw.h"

namespace pt::apps {

void FieldMenus::openContest(const Game &game) {
	if (game.scripts().screen != script::Screen::ContestStage) {
		contest_.reset();  // a state loaded without 257's stage closes it
		return;
	}
	if (contest_ || contestEnded_) {
		return;
	}
	auto stage = game.contestStage();
	if (!stage) {
		contestError_ = rom::Error{"257's screen: " + stage.error().message};
		contestEnded_ = ContestPlayed{};  // played at once with no play, so the script goes on
		return;
	}
	contestLook_ = ContestLook{.font = &font_, .menu = &menu_, .moveNames = {}};
	for (const formats::Message &name : moveNames_) {
		contestLook_.moveNames.push_back(characters(name));
	}
	contest_.emplace(std::move(*stage));
}

bool FieldMenus::stepContest(const input::Actions &pressed) {
	if (!contest_) {
		return false;
	}
	if (auto stepped = contest_->step(pressed); !stepped) {
		contestError_ = stepped.error();
		contestEnded_ = ContestPlayed{};
		contest_.reset();
		return true;
	}
	if (auto played = contest_->played()) {
		contestEnded_ = std::move(*played);
		contest_.reset();
	}
	return true;
}

// Its picture changes most frames: drawn each one. Whether it was drawn.
rom::Result<bool> FieldMenus::contestOverlay(render::Renderer &renderer) {
	if (!contest_) {
		return false;
	}
	if (auto kept = keep(renderer, contestTexture_, contestPicture(contestLook_, *contest_)); !kept) {
		return std::unexpected(kept.error());
	}
	overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, contestTexture_.get()});
	return true;
}

}  // namespace pt::apps
