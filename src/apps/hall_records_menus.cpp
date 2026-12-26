// The field menus' part of 177's screen (docs/design/hall-records.md): it opens with the script's screen over the save's
// records, has every frame while it is there, and asks play to close the script's screen after its way out.
#include <utility>

#include "apps/field_menu.h"
#include "apps/menu_draw.h"

namespace pt::apps {

bool FieldMenus::stepHall(const Game &game, const input::Actions &pressed) {
	if (game.scripts().screen != script::Screen::HallOfFame) {
		hall_.screen.close();  // a state loaded without the screen closes it
		hall_.ended = false;
		return false;
	}
	if (hall_.ended) {
		return true;
	}
	if (!hall_.screen.isOpen()) {
		auto records = game.fameRecords();
		auto opened = records ? hall_.screen.open(*tree_, std::move(*records), data_, font_.glyphs.size())
							  : std::unexpected(records.error());
		if (!opened) {
			hall_.error = opened.error();
			hall_.ended = true;
			return true;
		}
	}
	hall_.screen.step(pressed, pointer_, sounds_);
	hall_.ended = hall_.screen.ended();
	return true;
}

rom::Result<void> FieldMenus::hallOverlay(render::Renderer &renderer) {
	if (hall_.screen.changed() || !hall_.texture) {
		const HallLook look{.art = nullptr, .party = &partyArt_, .menu = &menu_, .species = species_, .sprites = {}, .data = nullptr};
		if (auto kept = keep(renderer, hall_.texture, hall_.screen.picture(look)); !kept) {
			return kept;
		}
	}
	overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, hall_.texture.get()});
	return mailBlack(renderer, hall_.screen.black());
}

}  // namespace pt::apps
