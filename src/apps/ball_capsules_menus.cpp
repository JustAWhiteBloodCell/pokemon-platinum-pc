// 169's Ball Capsule editor in play (docs/design/ball-capsules.md): what its screen does to the game, and the field menus'
// part, which open it with the script's screen, draw it, and ask play to close the script's screen after its way out.
#include <algorithm>

#include "apps/ball_capsules_screen.h"
#include "apps/field_menu.h"
#include "apps/menu_draw.h"
#include "apps/play.h"
#include "formats/species.h"
#include "sim/battle/party.h"

namespace pt::apps {

namespace {

constexpr std::size_t kConfirmScore = 6;  // the score event of CONFIRM, also with no change

template <typename... F>
struct Each : F... {
	using F::operator()...;
};

}  // namespace

rom::Result<void> Game::capsules(const CapsuleAsk &ask) {
	namespace rules = sim::capsules;
	if (scripts_.screen != script::Screen::BallCapsules) {
		return std::unexpected(rom::Error{"the Ball Capsules are not open"});
	}
	auto &bytes = goodsHeld_.capsules;
	auto &held = scripts_.heldCapsules;
	const auto off = [](std::size_t capsule) { return capsule >= formats::kBallCapsules; };
	const auto bad = [] { return std::unexpected(rom::Error{"no such Ball Capsule or member"}); };
	return std::visit(
		Each{[&](const OpenCapsules &) -> rom::Result<void> {
				 rules::tidy(bytes, held);
				 return {};
			 },
			 [&](const SetCapsule &a) -> rom::Result<void> {
				 if (off(a.capsule) || a.member >= wild_.party.size() || wild_.party[a.member].egg) {
					 return bad();
				 }
				 rules::set(held, wild_.party, a.member, bytes, a.capsule);
				 return {};
			 },
			 [&](const RemoveCapsule &a) -> rom::Result<void> {
				 rules::remove(held, wild_.party, a.capsule);
				 return {};
			 },
			 [&](const ShiftCapsules &a) -> rom::Result<void> {
				 if (off(a.one) || off(a.other)) {
					 return bad();
				 }
				 rules::shift(bytes, held, wild_.party, a.one, a.other);
				 return {};
			 },
			 [&](const ConfirmCapsule &a) -> rom::Result<void> {
				 if (off(a.edit.capsule)) {
					 return bad();
				 }
				 rules::confirm(a.edit, bytes, held, wild_.party);
				 goodsHeld_.seals = a.counts;
				 return scorePoints_.empty() ? rom::Result<void>{} : addScore(scripts_, kConfirmScore);
			 },
			 [&](const SortCapsule &a) -> rom::Result<void> {
				 if (off(a.edit.capsule)) {
					 return bad();
				 }
				 rules::sort(a.edit, bytes);
				 return {};
			 },
			 [&](const CloseCapsules &) -> rom::Result<void> {
				 scripts_.screen.reset();
				 return {};
			 }},
		ask.what);
}

bool FieldMenus::stepCapsules(const Game &game, const input::Actions &pressed, const input::Actions &held) {
	if (game.scripts().screen != script::Screen::BallCapsules) {
		capsules_.screen.close();  // a state loaded without the screen closes it
		capsules_.ended = false;
		return false;
	}
	if (capsules_.ended) {
		return true;
	}
	if (!capsules_.screen.isOpen()) {
		if (!capsules_.art) {
			auto art = readCapsuleArt(*tree_, font_.glyphs.size());
			if (!art) {
				capsules_.error = art.error();
				capsules_.ended = true;
				return true;
			}
			capsules_.art = std::move(*art);
		}
		capsules_.screen.open();
	}
	using Stage = CapsuleScreen::Stage;
	const Stage before = capsules_.screen.stage();
	capsules_.screen.step(game, {pressed, held, pointer_, sounds_});
	capsules_.ended = capsules_.screen.stage() == Stage::Ended;
	const auto &party = game.wild().party;
	const auto holder = [&](std::size_t capsule) {
		return sim::capsules::holderOf(game.scripts().heldCapsules, party, capsule);
	};
	capsules_.grid = capsules_.screen.grid(game);
	for (std::size_t n = 0; n < capsules_.members.size(); ++n) {
		const auto member = holder(n);
		capsules_.members[n] = member ? party[*member].species : std::uint16_t{0};
	}
	if (capsules_.screen.stage() == Stage::Preview && before != Stage::Preview) {
		// The capsule's member, or the first that is no egg.
		capsules_.sprite.reset();
		const auto member = holder(capsules_.screen.cursor());
		const auto who = member ? party.begin() + static_cast<std::ptrdiff_t>(*member)
								: std::ranges::find(party, false, &sim::battle::Battler::egg);
		if (who != party.end()) {
			const bool female = data_ && sim::battle::genderOf(*who, *data_) == formats::kFemale;
			capsules_.sprite = assets::spriteOrClear(*tree_, {.species = who->species, .female = female,
															  .shiny = sim::battle::isShiny(who->personality, who->trainerId),
															  .form = who->form, .personality = who->personality});
		}
	}
	return true;
}

// Drawn each frame: the corners' marks and the party's icons move.
rom::Result<void> FieldMenus::capsulesOverlay(render::Renderer &renderer) {
	using Stage = CapsuleScreen::Stage;
	const CapsuleScreen &screen = capsules_.screen;
	const CapsuleLook look{&*capsules_.art, &partyArt_, &menu_, &yes_, &no_};
	const Stage stage = screen.stage();
	render::Picture shown;
	if (stage == Stage::Party || stage == Stage::PartyAsk || stage == Stage::PartySet) {
		std::array<const PartyIcon *, 6> icons{};
		std::array<std::uint8_t, 6> frames{};
		for (std::size_t n = 0; n < members_.size() && n < icons.size(); ++n) {
			if (members_[n]) {
				icons[n] = iconOf(members_[n]->species);
				frames[n] = partyIconFrame(*members_[n], screen.partyFrames());
			}
		}
		const bool asked = stage != Stage::Party;
		shown = partyPicture(partyArt_, members_, screen.member(), icons, frames,
							 screen.partyAgain() ? &look.art->partyAgain : &look.art->partyFirst, asked, asked);
		if (stage == Stage::PartyAsk) {
			drawCapsuleAsk(shown, look, screen.row());
		} else if (stage == Stage::PartySet) {
			drawCapsuleSet(shown, look);
		}
	} else if (stage == Stage::Edit || stage == Stage::QuitIt) {
		shown = capsuleEditorPicture(look, screen.editor());
	} else if (stage == Stage::Preview) {
		shown = capsuleStagePicture(look, capsules_.sprite ? &*capsules_.sprite : nullptr, screen.previewSize());
	} else {
		CapsuleGrid grid = capsules_.grid;
		for (std::size_t n = 0; n < grid.icons.size(); ++n) {
			grid.icons[n] = capsules_.members[n] != 0 ? iconOf(capsules_.members[n]) : nullptr;
		}
		shown = capsuleGridPicture(look, grid);
	}
	if (auto kept = keep(renderer, capsules_.texture, shown); !kept) {
		return kept;
	}
	overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, capsules_.texture.get()});
	return mailBlack(renderer, screen.black());
}

}  // namespace pt::apps
