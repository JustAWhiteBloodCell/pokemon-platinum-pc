// Command 169 in play (docs/design/ball-capsules.md): the screen opens with the script's, a seal is put on a capsule
// with the mouse and with the keys, a member gets the capsule, two capsules change places, and the save holds it.
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "apps/ball_capsules_screen.h"
#include "apps/field_menu.h"
#include "apps/play.h"
#include "rom_fixture.h"
#include "sim/ball_capsules.h"

using namespace pt;
#include "play.h"

namespace pt::play_test {
namespace {

using Stage = apps::CapsuleScreen::Stage;
using input::Action;
constexpr int kFades = 40;	 // frames that end every fade below
constexpr formats::CapsuleDesign kDesign{1, 190, 70, 5, 170, 60};

formats::PartyMember member(std::uint32_t personality) {
	formats::PartyMember m;
	m.personality = personality;
	m.section(0)[0] = 25;
	m.section(1)[0] = 33;
	m.battle[4] = 6;
	m.battle[6] = m.battle[8] = 20;
	return m;
}

struct Play {
	apps::Game &game;
	apps::FieldMenus &menus;
	std::vector<std::string> errors;

	std::vector<std::uint16_t> step(std::optional<Action> key = {}, const input::Pointer &pointer = {},
									std::optional<Action> held = {}) {
		input::Actions pressed, down;
		if (key)
			pressed.set(static_cast<std::size_t>(*key));
		if (held)
			down.set(static_cast<std::size_t>(*held));
		(void)apps::stepMenusInPlay(menus, game, pressed, down, errors, pointer);
		return {menus.sounds().begin(), menus.sounds().end()};
	}
	void rest(int frames = kFades) {
		for (int f = 0; f < frames; ++f)
			(void)step();
	}
	static input::Pointer at(int x, int y, bool clicked, bool held = true) {
		return {.at = std::array{(static_cast<float>(x) + 0.5F) / 256, (static_cast<float>(y) + 0.5F) / 192},
				.moved = true, .clicked = clicked, .held = held};
	}
	[[nodiscard]] Stage stage() const { return menus.capsules().screen.stage(); }
	[[nodiscard]] formats::CapsuleDesign design(std::size_t n) const {
		return sim::capsules::designOf(game.goodsHeld().capsules, n);
	}
	[[nodiscard]] std::optional<std::size_t> holder(std::size_t n) const {
		return sim::capsules::holderOf(game.scripts().heldCapsules, game.wild().party, n);
	}
};

}  // namespace

void capsulesEdited(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(blank && menus);
	if (!blank || !menus)
		return;
	blank->zone = 415;
	blank->x = blank->y = 6;
	blank->name.fill(0xFFFF);
	blank->party = {member(10), member(11)};
	blank->sealCounts[0] = 3;
	blank->sealCounts[4] = 99;
	std::ranges::copy(kDesign, blank->capsules.begin());
	apps::PlayOptions o = base;
	PT_CHECK(apps::startFromSave(*blank, o).has_value());
	o.saveFile = blankChip();
	o.scripts.screen = script::Screen::BallCapsules;
	PT_CHECK(!apps::serveAtOnce(o.scripts) && o.scripts.screen);  // it stays for the menus
	auto game = apps::Game::create(image, o);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	Play p{**game, *menus, {}};
	p.rest();
	PT_CHECK(p.errors.empty() && p.stage() == Stage::Grid && menus->capsules().screen.black() == 0);

	// EDIT: a seal dragged from the list with the mouse, then one of the capsule's with the keys, off and back.
	(void)p.step(Action::Confirm);
	(void)p.step(Action::Down);
	(void)p.step(Action::Confirm);
	p.rest();
	PT_CHECK(p.stage() == Stage::Edit);
	PT_CHECK(p.step({}, Play::at(75, 22, true)) == std::vector<std::uint16_t>{0x5EB});
	(void)p.step({}, Play::at(200, 80, false));
	PT_CHECK(p.step({}, Play::at(200, 80, false, false)) == std::vector<std::uint16_t>{0x5EA});
	PT_CHECK(menus->capsules().screen.counts()[4] == 98 && p.game.goodsHeld().seals[4] == 99);	 // the case's until CONFIRM
	(void)p.step({}, Play::at(170, 60, false, false));
	(void)p.step(Action::Confirm);	// shows the arrow
	PT_CHECK(p.step(Action::Confirm) == std::vector<std::uint16_t>{0x5EB});
	(void)p.step({}, {}, Action::Left);
	PT_CHECK(p.step(Action::Confirm) == std::vector<std::uint16_t>{0x5EA});
	PT_CHECK(p.step(Action::Start) == std::vector<std::uint16_t>{0x5E2});
	const formats::CapsuleDesign placed{1, 190, 70, 5, 168, 60, 5, 200, 80}, sorted{5, 168, 60, 5, 200, 80, 1, 190, 70};
	PT_CHECK(p.design(0) == placed && p.game.goodsHeld().seals[4] == 98);
	p.rest(2 * kFades);
	PT_CHECK(p.stage() == Stage::Grid);
	(void)p.step(Action::Right);
	(void)p.step(Action::Left);
	PT_CHECK(p.design(0) == sorted);

	// CANCEL after a change, answered with YES: nothing has changed.
	(void)p.step(Action::Confirm);
	(void)p.step(Action::Down);
	(void)p.step(Action::Confirm);
	p.rest();
	(void)p.step({}, Play::at(185, 68, true));
	(void)p.step({}, Play::at(100, 100, false));
	(void)p.step({}, Play::at(100, 100, false, false));
	PT_CHECK(menus->capsules().screen.counts()[0] == 4);
	(void)p.step(Action::Cancel);
	PT_CHECK(p.stage() == Stage::QuitIt);
	(void)p.step(Action::Up);
	(void)p.step(Action::Confirm);
	p.rest(2 * kFades);
	PT_CHECK(p.design(0) == sorted && p.game.goodsHeld().seals[0] == 3 && p.stage() == Stage::Grid);

	// SET for the second member, written as the party screen's last message goes; then SHIFT with the next capsule.
	(void)p.step(Action::Confirm);
	(void)p.step(Action::Confirm);
	p.rest();
	PT_CHECK(p.stage() == Stage::Party);
	for (const Action key : {Action::Down, Action::Confirm, Action::Confirm})
		(void)p.step(key);
	PT_CHECK(p.stage() == Stage::PartySet && !p.holder(0));
	(void)p.step(Action::Confirm);
	PT_CHECK(p.holder(0) == 1u);
	p.rest();
	for (const Action key : {Action::Confirm, Action::Down, Action::Down, Action::Confirm, Action::Right, Action::Confirm})
		(void)p.step(key);
	PT_CHECK(p.stage() == Stage::Says && sim::capsules::bare(p.design(0)) && p.design(1) == sorted && p.holder(1) == 1u);
	(void)p.step(Action::Confirm);

	const auto kept = p.game.saveBytes();
	if (kept)
		keepFile("capsules", *kept);	// for tools/harness/ball_capsules_save.py
	const auto read = kept ? formats::readSave(*kept) : std::unexpected(rom::Error{"no save"});
	PT_CHECK(read && sim::capsules::designOf(read->capsules, 1) == sorted && read->sealCounts[4] == 98);
	PT_CHECK(read && read->party.size() == 2 && read->party[1].battle[formats::kHeldCapsuleAt] == 2);

	// B leaves, and the script goes on after the way out.
	(void)p.step(Action::Cancel);
	p.rest();
	PT_CHECK(!p.game.scripts().screen && !menus->capsules().screen.isOpen() && p.errors.empty());
}

}  // namespace pt::play_test
