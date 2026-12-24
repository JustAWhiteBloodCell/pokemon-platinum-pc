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

void veil(render::Picture &picture, std::uint8_t shade, std::uint8_t level) {
	for (std::size_t i = 0; i < picture.rgba.size(); i += render::kRgbaBytes) {
		const std::uint32_t under = picture.rgba[i + render::kAlpha] * (std::uint32_t{render::kOpaque} - level) / render::kOpaque;
		const std::uint32_t alpha = under + level;
		for (std::size_t c = 0; c < render::kColorChannels && alpha != 0; ++c) {
			picture.rgba[i + c] = static_cast<std::uint8_t>((picture.rgba[i + c] * under + std::uint32_t{shade} * level) / alpha);
		}
		picture.rgba[i + render::kAlpha] = static_cast<std::uint8_t>(alpha);
	}
}

rom::Result<void> FieldMenus::legendOverlay(render::Renderer &renderer, const script::LegendRun &run,
											const MessageBox &box) {
	render::Picture shown{{kScreenWidth, kScreenHeight},
						  std::vector<std::uint8_t>(std::size_t{kScreenWidth} * kScreenHeight * render::kRgbaBytes)};
	if (box.shown) {
		auto file = tree_->member(kBankArchive, box.shown->bank);
		auto bank = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
		if (!bank || box.shown->index >= bank->size()) {
			return std::unexpected(rom::Error{"763's message " + std::to_string(box.shown->index) + ": " +
											  (bank ? "past its bank" : bank.error().message)});
		}
		pasteOpaque(shown, messagePicture((*bank)[box.shown->index], box.page, font_, text_, box.buffers, {}, box.letters,
										  box.scroll, arrowOf(box)),
					kMessageBoxAt[0], kMessageBoxAt[1]);
	}
	follow(legendClock_, run);
	const LegendShot shot = legendShot(run, legendClock_, {});
	const auto level = [](float share) { return static_cast<std::uint8_t>(share * render::kOpaque); };
	if (shot.shown.empty()) {
		veil(shown, 0, legendDarkness(run));
	} else if (shot.white > 0) {
		veil(shown, render::kOpaque, level(shot.white));
	} else {
		veil(shown, 0, level(shot.black));
	}
	if (auto kept = keep(renderer, legendTexture_, shown); !kept) {
		return std::unexpected(kept.error());
	}
	overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, legendTexture_.get()});
	return {};
}

}  // namespace pt::apps
