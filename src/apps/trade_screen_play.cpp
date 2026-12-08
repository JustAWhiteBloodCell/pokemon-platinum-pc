#include "apps/trade_screen_play.h"

#include <utility>

#include "apps/menu_draw.h"
#include "script/state.h"

namespace pt::apps {

namespace {

using rom::Result;

constexpr std::uint16_t kSpeciesNames = 412;  // the species' names (text.md)
// The message buffers bank 350's lines use: the given Pokémon, the received one, its trainer.
constexpr std::size_t kGivenBuffer = 0, kReceivedBuffer = 1, kTrainerBuffer = 2;

Result<std::vector<formats::Message>> messagesOf(const fs::Tree &tree, const formats::Font &font, std::uint16_t bank) {
	auto file = tree.member(kBankArchive, bank);
	if (!file) {
		return std::unexpected(file.error());
	}
	return formats::readBank(*file, font.glyphs.size());
}

}  // namespace

Result<TradePlay> TradePlay::create(const fs::Tree &tree, cache::Store *store) {
	auto art = readTradeArt(tree);
	auto fontFile = tree.member(kFontArchive, kMessageFont);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	if (!art || !font) {
		return std::unexpected(!art ? art.error() : font.error());
	}
	auto box = readMessageArt(tree);
	auto lines = messagesOf(tree, *font, kTradeBank);
	auto species = messagesOf(tree, *font, kSpeciesNames);
	if (!box || !lines || !species) {
		return std::unexpected(!box ? box.error() : !lines ? lines.error() : species.error());
	}
	auto drawing = TradeDrawing::create(tree, store);
	if (!drawing) {
		return std::unexpected(drawing.error());
	}
	return TradePlay(tree, std::move(*art), std::move(*font), std::move(*box), std::move(*lines), std::move(*species),
					 std::move(*drawing));
}

Result<void> TradePlay::open(const script::TradeDemo &asked) {
	// The sprites plain: the Pokémon's gender and shininess are not read here (trade.md, In play).
	auto given = assets::pokemonSprite(*tree_, {asked.given, false, false, false});
	auto received = assets::pokemonSprite(*tree_, {asked.received, false, false, false});
	if (!given || !received) {
		return std::unexpected(!given ? given.error() : received.error());
	}
	given_ = std::move(*given);
	received_ = std::move(*received);
	buffers_ = {};
	if (asked.given < species_.size()) {
		buffers_[kGivenBuffer] = characters(species_[asked.given]);
	}
	buffers_[kReceivedBuffer] = asked.nickname;
	buffers_[kTrainerBuffer] = asked.trainerName;
	screen_ = TradeScreen{};
	screen_->given = asked.given;
	screen_->received = asked.received;
	return {};
}

Result<bool> TradePlay::step(const Game &game) {
	sounds_.clear();
	cries_.clear();
	const std::optional<script::TradeDemo> &asked = game.scripts().tradeDemo;
	if (!asked || !asked->made || asked->frames < kTradeDemoDelay ||
		std::uint32_t{asked->frames} - kTradeDemoDelay >= kTradeFrames) {
		screen_.reset();
		return false;
	}
	if (!screen_ || screen_->given != asked->given || screen_->received != asked->received) {
		if (auto opened = open(*asked); !opened) {
			screen_.reset();
			return std::unexpected(opened.error());
		}
	}
	const std::uint32_t frame = std::uint32_t{asked->frames} - kTradeDemoDelay;
	while (screen_->frame <= frame && !screen_->done) {
		stepTrade(*screen_);
		sounds_.insert(sounds_.end(), screen_->sounds.begin(), screen_->sounds.end());
		cries_.insert(cries_.end(), screen_->cries.begin(), screen_->cries.end());
	}
	return true;
}

Result<render::Scene> TradePlay::scene(render::Renderer &renderer) {
	if (!screen_ || !given_ || !received_) {
		return std::unexpected(rom::Error{"the trade demo is not shown"});
	}
	if (!texture_ || drawn_ != screen_) {
		std::optional<render::Picture> box;
		if (screen_->message && *screen_->message < lines_.size()) {
			box = messagePicture(lines_[*screen_->message], 0, font_, box_, buffers_);
		}
		auto made = renderer.makeTexture(tradePicture(art_, *screen_, *given_, *received_, box ? &*box : nullptr),
										 {render::Filter::Nearest, true});
		if (!made) {
			return std::unexpected(rom::Error{"the trade demo's picture: " + made.error().message});
		}
		if (texture_) {
			leaving_.push_back(std::move(texture_));
		}
		texture_ = std::make_shared<const render::Texture>(std::move(*made));
		drawn_ = screen_;
	}
	// The picture shows demo frame `frame` once the steps before it have run (as trade_screen_test draws it).
	return drawing_.scene(renderer, *texture_, tradeBallShown(screen_->frame));
}

void TradePlay::pictureEnded() { gone_ = std::exchange(leaving_, {}); }

void TradePlay::forget() {
	texture_.reset();
	drawn_.reset();
	leaving_.clear();
	gone_.clear();
	drawing_.forget();
}

}  // namespace pt::apps
