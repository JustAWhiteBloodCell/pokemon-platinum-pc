// The Pokétch in play (docs/design/poketch.md, The panel).

#include "apps/poketch_view.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

#include "apps/menu_draw.h"
#include "apps/pointing.h"
#include "apps/poketch_parts.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

constexpr std::uint16_t kAppNameBank = 457, kSpeciesNameBank = 412;
constexpr std::uint16_t kNameEnd = 0xFFFF;

Result<std::vector<std::vector<std::uint16_t>>> names(const fs::Archive &banks, std::uint16_t bank,
														std::size_t glyphs) {
	auto file = banks.member(bank);
	auto read = file ? formats::readBank(*file, glyphs) : std::unexpected(file.error());
	if (!read) {
		return std::unexpected(Error{"message bank " + std::to_string(bank) + ": " + read.error().message});
	}
	std::vector<std::vector<std::uint16_t>> out;
	for (const formats::Message &m : *read) {
		out.push_back(characters(m));
	}
	return out;
}

}  // namespace

Result<PoketchView> PoketchView::create(const fs::Tree &tree) {
	PoketchView view;
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	if (!font) {
		return std::unexpected(Error{"the Pokétch's font: " + font.error().message});
	}
	view.font_ = std::move(*font);
	auto banks = tree.archive("msgdata/pl_msg.narc");
	if (!banks) {
		return std::unexpected(banks.error());
	}
	auto apps = names(*banks, kAppNameBank, view.font_.glyphs.size());
	auto species = apps ? names(*banks, kSpeciesNameBank, view.font_.glyphs.size()) : std::unexpected(apps.error());
	if (!species) {
		return std::unexpected(species.error());
	}
	auto art = readPoketchArt(tree);
	if (!art) {
		return std::unexpected(art.error());
	}
	view.art_ = std::move(*art);
	auto places = readMapPlaces(tree.image());
	if (!places) {
		return std::unexpected(places.error());
	}
	view.places_ = *places;
	view.appNames_ = std::move(*apps);
	view.speciesNames_ = std::move(*species);
	return view;
}

bool PoketchView::step(Game &game, const input::Actions &pressed, const input::Pointer &pointer) {
	fade_.step(game.scripts().watch.given);
	const PoketchAsk ask = stepPoketch(screen_, pressed, game.scripts().watch, pointer, game.now());
	game.changeWatch({.page = ask.page, .next = ask.next, .resetSteps = ask.resetSteps, .markDay = ask.markDay,
					  .dot = ask.dot, .colour = ask.colour, .mark = ask.mark,
					  .markAt = ask.markAt});
	if (ask.toss) {
		tossed(screen_, (game.watchDraw() & 1u) != 0);
	}
	for (std::uint8_t k = 0; k < ask.draws; ++k) {
		(void)game.watchDraw();
	}
	if (ask.stopSpin) {
		stopped(screen_, game.watchDraw());
	}
	return screen_.focused;
}

void PoketchView::remember(const PanelMemory &memory, script::watch::App app) {
	screen_ = {};
	screen_.shown = memory.shown;
	screen_.roulette = memory.roulette;
	// The marking map has no buttons but its marks.
	const std::size_t buttons = app == script::watch::App::MarkingMap
									? script::watch::kMarks
									: static_cast<std::size_t>(poketch_parts::appPanel(app).buttons.count());
	screen_.button = memory.button < buttons ? memory.button : std::uint8_t{0};
}

bool PoketchView::under(const input::Pointer &pointer, const Game &game) const {
	const auto at = pointing::pixel(pointer);
	return at && screen_.shown && game.scripts().watch.given && (*at)[0] >= static_cast<int>(kScreenWidth - kPoketchWidth) &&
		   (*at)[1] >= static_cast<int>(kPoketchTop) && (*at)[1] < static_cast<int>(kPoketchTop + kPoketchHeight);
}

PoketchText PoketchView::text(const Game &game) const {
	PoketchText out;
	out.appNames = appNames_;
	out.speciesNames = speciesNames_;
	out.now = game.now();
	out.art = &art_;
	out.places = &places_;
	if (const auto tile = game.overworldTile(); tile && (*tile)[0] >= 0 && (*tile)[1] >= 0) {
		out.playerBlock = std::array{(*tile)[0] / kBlockTiles, (*tile)[1] / kBlockTiles};
	}
	for (const sim::roamers::Roamer &r : game.wild().roamers.each) {
		if (r.active) {
			out.roamerZones.push_back(r.zone);
		}
	}
	const sim::radar::Radar &radar = game.wild().radar;
	out.chain = radar.chain.length;
	for (std::size_t i = 0; i < radar.best.size(); ++i) {
		out.bestChains[i] = {radar.best[i].species, radar.best[i].length};
	}
	// Fixed marker n shows while variable 0x4036 + n is not 0 (the explainer's reading, `likely`).
	for (std::size_t n = 0; n < kFixedMarkers; ++n) {
		const auto value = script::variable(game.scripts(), static_cast<std::uint16_t>(kFixedMarkerVariable + n));
		out.markers[n] = value && *value != 0;
	}
	for (const sim::battle::Battler &b : game.wild().party) {
		PoketchMember m{{}, b.hp, b.maxHp, b.item != 0, b.egg, b.friendship};
		if (b.nickname[0] != 0) {
			for (const std::uint16_t code : b.nickname) {
				if (code == kNameEnd) {
					break;
				}
				m.name.push_back(code);
			}
		} else if (b.species < speciesNames_.size()) {
			m.name = speciesNames_[b.species];
		}
		out.party.push_back(std::move(m));
	}
	return out;
}

Result<std::optional<PlayDrawing::Overlay>> PoketchView::overlay(render::Renderer &renderer, const Game &game) {
	const std::optional<std::uint8_t> darkness = fade_.darkness();
	if (!screen_.shown || !game.scripts().watch.given || !darkness) {
		return std::nullopt;
	}
	render::Picture picture = poketchPicture(font_, screen_, game.scripts().watch, text(game));
	darkenPicture(picture, *darkness);
	auto made = renderer.makeTexture(std::move(picture), {render::Filter::Nearest, true});
	if (!made) {
		return std::unexpected(Error{"the Pokétch's picture: " + made.error().message});
	}
	if (texture_) {
		leaving_.push_back(std::move(texture_));
	}
	texture_ = std::make_shared<const render::Texture>(std::move(*made));
	constexpr float kLeft = static_cast<float>(kScreenWidth - kPoketchWidth);
	return PlayDrawing::Overlay{{kLeft, static_cast<float>(kPoketchTop)},
								{static_cast<float>(kPoketchWidth), static_cast<float>(kPoketchHeight)},
								texture_.get()};
}

void PoketchView::forget() {
	texture_.reset();
	leaving_.clear();
	gone_.clear();
}

}  // namespace pt::apps
