#include <memory>
#include <utility>

#include "apps/battle_screen_parts.h"
#include "formats/move_animation.h"
#include "formats/particles.h"
#include "fs/tree.h"

// A move's animation in the battle screen (docs/design/move-pictures.md): read from the ROM as it starts, dropped as
// it ends.
namespace pt::apps::battle_parts {

std::optional<WholeScript> readWhole(rom::Bytes script, formats::move_animation::Form form, const fs::Archive &effects) {
	auto steps = formats::move_animation::stepsOf(script, form);
	if (!steps || !MovePictures::whole(*steps)) {
		return std::nullopt;
	}
	WholeScript out{std::move(*steps), {}};
	for (const std::uint32_t number : MovePictures::filesOf(out.script)) {
		const auto bytes = effects.member(number);
		auto effect = bytes ? formats::particles::read(*bytes) : std::unexpected(bytes.error());
		if (!effect) {
			return std::nullopt;
		}
		out.files[number] = std::make_shared<const formats::particles::Effect>(std::move(*effect));
	}
	return out;
}

namespace {

// Frames from a script's end to the hit, as Tackle and Scratch have them in the game.
constexpr std::uint32_t kAfterPictures = 12;

// None for a move that is not drawn whole, or whose script can't be read: it keeps its sounds.
std::optional<MovePictures> readPictures(const Beat &asked, bool doubles, const fs::Tree &tree) {
	using formats::move_animation::Form;
	auto scripts = tree.archive(formats::move_animation::kArchive);
	auto effects = tree.archive(formats::particles::kMoveArchive);
	const auto script = scripts ? scripts->member(asked.number) : std::unexpected(scripts.error());
	if (!script || !effects) {
		return std::nullopt;
	}
	auto read = readWhole(*script, asked.entry != 0 ? Form::Second : Form::First, *effects);
	const auto battler = [](std::uint8_t b) { return static_cast<std::uint8_t>(b % MovePictures::kBattlers); };
	return read ? std::optional<MovePictures>(std::in_place, std::move(read->script), std::move(read->files),
											  MoveUse{battler(asked.side), battler(asked.other), doubles})
				: std::nullopt;
}

Tint tintOf(MoveTint tint) { return {tint.colour, tint.strength}; }

}  // namespace

void stepPictures(std::optional<Beat> &asked, std::optional<MovePictures> &moving, bool doubles, const fs::Tree &tree) {
	if (asked) {
		moving = readPictures(*std::exchange(asked, std::nullopt), doubles, tree);
	}
	if (moving) {
		moving->frame();
		if (moving->ended() && moving->sinceEnd() >= kAfterPictures) {
			moving.reset();
		}
	}
}

void stageMove(BattleStage &stage, const std::optional<MovePictures> &moving) {
	if (!moving) {
		return;
	}
	for (std::size_t b = 0; b < stage.pokemon.size(); ++b) {
		const auto [right, down] = moving->moved(b);
		stage.pokemon[b].right = right;
		stage.pokemon[b].down = down;
		if (moving->tint(b).strength != 0) {
			stage.pokemon[b].tint = tintOf(moving->tint(b));
		}
	}
	stage.backdrop = tintOf(moving->backdrop());
	stage.over = [&moving](formats::Image &out) { moving->draw(out); };
}

}  // namespace pt::apps::battle_parts
