#include "apps/field_menu_legend.h"

#include "apps/field_menu.h"
#include "apps/menu_draw.h"
#include "render/types.h"

namespace pt::apps {

std::uint8_t legendDarkness(const script::LegendRun &run) {
	if (run.part > 0 || run.frame >= kLegendDark) {
		return render::kOpaque;
	}
	return static_cast<std::uint8_t>(render::kOpaque * run.frame / kLegendDark);
}

rom::Result<void> FieldMenus::legendOverlay(render::Renderer &renderer, const script::LegendRun &run,
											const MessageBox &box) {
	render::Picture shown = blackScreen();
	for (std::size_t i = render::kAlpha; i < shown.rgba.size(); i += render::kRgbaBytes) {
		shown.rgba[i] = legendDarkness(run);
	}
	if (box.shown) {
		auto file = tree_->member(kBankArchive, box.shown->bank);
		auto bank = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
		if (!bank || box.shown->index >= bank->size()) {
			return std::unexpected(rom::Error{"763's message " + std::to_string(box.shown->index) + ": " +
											  (bank ? "past its bank" : bank.error().message)});
		}
		pasteOpaque(shown, messagePicture((*bank)[box.shown->index], box.page, font_, text_, box.buffers, {}, box.letters,
										  box.scroll),
					kMessageBoxAt[0], kMessageBoxAt[1]);
	}
	if (auto kept = keep(renderer, legendTexture_, shown); !kept) {
		return std::unexpected(kept.error());
	}
	overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, legendTexture_.get()});
	return {};
}

}  // namespace pt::apps
