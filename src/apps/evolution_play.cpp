#include "apps/evolution_play.h"

#include <algorithm>
#include <string>
#include <utility>

#include "apps/battle_screen.h"
#include "apps/menu_draw.h"
#include "sim/machine.h"
#include "sim/options.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

constexpr std::uint16_t kPlainMoveNames = 647;  // the moves' names in small letters, by move

Result<std::vector<formats::Message>> messagesOf(const fs::Tree &tree, const formats::Font &font, std::uint16_t bank) {
	auto file = tree.member(kBankArchive, bank);
	auto read = file ? formats::readBank(*file, font.glyphs.size()) : std::unexpected(file.error());
	if (!read) {
		return std::unexpected(Error{"message bank " + std::to_string(bank) + ": " + read.error().message});
	}
	return read;
}

std::vector<std::uint16_t> wordsAt(const std::vector<formats::Message> &bank, std::size_t n) {
	return n < bank.size() ? characters(bank[n]) : std::vector<std::uint16_t>{};
}

}  // namespace

Result<EvolutionPlay> EvolutionPlay::create(const fs::Tree &tree) {
	auto art = readEvolutionArt(tree);
	if (!art) {
		return std::unexpected(art.error());
	}
	auto lines = messagesOf(tree, art->font, kEvolutionBank);
	auto species = messagesOf(tree, art->font, kSpeciesNames);
	auto moves = messagesOf(tree, art->font, kPlainMoveNames);
	if (!lines || !species || !moves) {
		return std::unexpected(!lines ? lines.error() : !species ? species.error() : moves.error());
	}
	for (const EvolutionLine line : kEvolutionLines) {
		if (static_cast<std::size_t>(line) >= lines->size()) {
			return std::unexpected(Error{"message bank " + std::to_string(kEvolutionBank) + " has no entry " +
										 std::to_string(static_cast<unsigned>(line))});
		}
	}
	return EvolutionPlay(tree, std::move(*art), std::move(*lines), std::move(*species), std::move(*moves));
}

Result<void> EvolutionPlay::open(const Game &game) {
	const sim::evolution::Evolving &evolving = *game.wild().evolving;
	if (evolving.member >= game.wild().party.size()) {
		return std::unexpected(Error{"the member that evolves is not in the party"});
	}
	const sim::battle::Battler &member = game.wild().party[evolving.member];
	const sim::options::Options options = sim::options::fromWord(game.scripts().options);
	auto box = readMessageArt(*tree_, options.at(sim::options::Row::Frame));
	if (!box) {
		return std::unexpected(box.error());
	}
	box_ = std::move(*box);
	// A species whose sprite the reader refuses (O41) is not drawn; the evolution goes on.
	const auto sprite = [&](std::uint16_t species) {
		sim::battle::Battler as = member;
		as.species = species;
		auto made = assets::pokemonSprite(
			*tree_, {.species = species, .female = isFemale(as, game.battleData()).value_or(false)});
		return made ? std::optional(std::move(*made)) : std::nullopt;
	};
	old_ = sprite(evolving.from);
	new_ = sprite(evolving.to);
	from_ = evolving.from;
	to_ = evolving.to;
	EvolutionSetup setup;
	std::ranges::transform(kEvolutionLines, setup.lines.begin(),
						   [&](EvolutionLine line) { return lines_[static_cast<std::size_t>(line)]; });
	const auto end = std::ranges::find_if(member.nickname, [](std::uint16_t c) { return c == 0 || c == script::kNameEnd; });
	setup.name.assign(member.nickname.begin(), end);
	if (setup.name.empty()) {
		setup.name = wordsAt(species_, member.species);
	}
	setup.newSpecies = wordsAt(species_, evolving.to);
	setup.letterFrames = sim::options::letterFrames(options.at(sim::options::Row::TextSpeed));
	setup.changed = evolving.changed;
	setup.stoppable = sim::evolution::stoppable(evolving);
	screen_.emplace(std::move(setup));
	return {};
}

EvolutionMove EvolutionPlay::moveOf(const Game &game, const sim::evolution::Offer &offer) const {
	EvolutionMove move{.name = wordsAt(moves_, offer.move), .learnt = offer.learnt, .known = {}};
	const sim::battle::Battler &member = game.wild().party.at(game.wild().evolving->member);
	for (std::size_t k = 0; k < kEvolutionMoves; ++k) {
		move.known[k] = wordsAt(moves_, member.moves[k]);
		move.hidden[k] = sim::machine::hidden(game.machineMoves(), member.moves[k]);
	}
	return move;
}

Result<void> EvolutionPlay::serve(Game &game) {
	const EvolutionAsk ask = *screen_->ask();
	switch (ask.kind) {
	case EvolutionAsk::Kind::Change: return game.evolve();
	case EvolutionAsk::Kind::Answer: return game.answerEvolutionMove(ask.slot);
	case EvolutionAsk::Kind::Move: {
		const std::optional<std::uint16_t> asked = game.wild().evolving->asked;
		auto offer = asked ? Result<std::optional<sim::evolution::Offer>>(sim::evolution::Offer{*asked, false})
						   : game.evolutionMove();
		if (!offer) {
			return std::unexpected(offer.error());
		}
		screen_->offered(*offer ? std::optional(moveOf(game, **offer)) : std::nullopt);
		return {};
	}
	case EvolutionAsk::Kind::Stop:
		game.stopEvolution();
		screen_.reset();
		return {};
	case EvolutionAsk::Kind::End: {
		auto ended = game.endEvolution();
		screen_.reset();
		return ended;
	}
	}
	return {};
}

Result<bool> EvolutionPlay::step(Game &game, const input::Actions &pressed, const input::Actions &held) {
	sounds_.clear();
	cries_.clear();
	const auto &evolving = game.wild().evolving;
	if (!evolving || evolving->from != from_ || evolving->to != to_) {
		screen_.reset();
	}
	if (!evolving) {
		return false;
	}
	// Without an end the field would wait for ever.
	const auto dropped = [&](const Error &error) {
		screen_.reset();
		game.stopEvolution();
		return std::unexpected(error);
	};
	if (!screen_) {
		if (auto opened = open(game); !opened) {
			return dropped(opened.error());
		}
	}
	screen_->step(pressed, held);
	sounds_ = screen_->sounds();
	if (screen_->oldCries()) {
		cries_.push_back(from_);
	}
	if (screen_->newCries()) {
		cries_.push_back(to_);
	}
	if (screen_->ask()) {
		if (auto served = serve(game); !served) {
			return dropped(served.error());
		}
	}
	return true;
}

std::optional<std::uint16_t> EvolutionPlay::music() const { return screen_ ? screen_->music() : std::nullopt; }

Result<render::Scene> EvolutionPlay::scene(render::Renderer &renderer) {
	if (!screen_ || !box_) {
		return std::unexpected(Error{"no evolution is shown"});
	}
	auto made = renderer.makeTexture(
		evolutionPicture({&art_, &*box_, old_ ? &*old_ : nullptr, new_ ? &*new_ : nullptr}, *screen_),
		{render::Filter::Nearest, true});
	if (!made) {
		return std::unexpected(Error{"the evolution's picture: " + made.error().message});
	}
	if (texture_) {
		leaving_.push_back(std::move(texture_));
	}
	texture_ = std::make_shared<const render::Texture>(std::move(*made));
	constexpr std::array<std::uint8_t, 4> white{255, 255, 255, 255};
	vertices_ = {{{-1, -1, 0}, white, {0, 0}}, {{1, -1, 0}, white, {1, 0}}, {{1, 1, 0}, white, {1, 1}}, {{-1, 1, 0}, white, {0, 1}}};
	indices_ = {0, 1, 2, 0, 2, 3};
	batches_ = {{0, static_cast<std::uint32_t>(indices_.size()), {texture_.get(), render::Blend::None}}};
	return render::Scene{vertices_, indices_, {batches_}, {}};
}

void EvolutionPlay::pictureEnded() { gone_ = std::exchange(leaving_, {}); }

void EvolutionPlay::forget() {
	texture_.reset();
	leaving_.clear();
	gone_.clear();
}

}  // namespace pt::apps
