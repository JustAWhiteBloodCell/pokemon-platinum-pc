#include "apps/field_menu_scratch.h"

#include <algorithm>
#include <utility>

#include "apps/field_menu.h"
#include "apps/play.h"

namespace pt::apps {

rom::Result<void> ScratchMenu::open(const fs::Tree &tree, std::uint32_t seed) {
	if (!art_) {
		auto items = sim::scratch::readItems(tree.image());
		auto art = items ? readScratchArt(tree.image(), tree) : std::unexpected(items.error());
		if (!art) {
			return std::unexpected(art.error());
		}
		items_ = *items;
		art_ = std::make_shared<const ScratchArt>(std::move(*art));
	}
	screen_.emplace(items_, seed);
	return {};
}

bool ScratchMenu::step(const fs::Tree &tree, const Game &game, const input::Actions &pressed, const input::Actions &held,
					   const input::Pointer &pointer, std::vector<std::uint16_t> &sounds) {
	if (game.scripts().screen != script::Screen::CardPick) {
		screen_.reset();  // a state loaded without 738's screen closes it
		return false;
	}
	if (ended_) {
		return true;
	}
	if (!screen_) {
		if (auto opened = open(tree, game.wild().field.state); !opened) {
			ended_ = std::unexpected(opened.error());
			return true;
		}
	}
	const bool down = pointer.at && (pointer.held || pointer.clicked);
	screen_->step(pressed, held, down ? scratchPointAt(*pointer.at) : std::nullopt, pointer.clicked);
	sounds.insert(sounds.end(), screen_->sounds().begin(), screen_->sounds().end());
	if (screen_->stage() == ScratchStage::Closed) {
		ended_ = ScratchEnd{screen_->prizes(), screen_->seed()};
		screen_.reset();
	}
	return true;
}

std::optional<rom::Result<ScratchEnd>> ScratchMenu::takeEnded() { return std::exchange(ended_, std::nullopt); }

render::Picture ScratchMenu::picture(const MessageArt &text, const MenuArt &menu) const {
	return scratchPicture({art_.get(), &text, &menu}, *screen_);
}

rom::Result<void> FieldMenus::scratchOverlay(render::Renderer &renderer) {
	// Its picture changes most frames: drawn each one.
	if (auto kept = keep(renderer, scratchTexture_, scratch_.picture(text_, menu_)); !kept) {
		return std::unexpected(kept.error());
	}
	overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, scratchTexture_.get()});
	return {};
}

}  // namespace pt::apps
