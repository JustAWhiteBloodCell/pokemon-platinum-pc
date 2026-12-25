// A member's menu and SWITCH in play (docs/design/field-menus.md, A member's menu, Switching two members). With
// PT_SWITCH_PICTURES, a folder, the pictures to compare with those of tools/harness/menu_switch.py go there.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <string>

#include "apps/party_member.h"
#include "field_menu.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace pt::field_menu_test {

namespace {

constexpr std::uint16_t kRoute201 = 342;
using apps::MemberItem;

void writePicture(const render::Picture &p, const std::string &path) {
	std::ofstream out(path, std::ios::binary);
	out << std::format("P6 {} {} 255\n", p.extent.width, p.extent.height);
	for (std::size_t i = 0; i < p.rgba.size(); i += render::kRgbaBytes) {
		out.write(reinterpret_cast<const char *>(&p.rgba[i]), 3);
	}
}

}  // namespace

// The menu's rows by member and zone, and the slide by frame, without the player's ROM.
void memberRows() {
	sim::battle::Battler b{.species = 387};
	b.moves = {33, 91, 148, 45};
	const auto items = [](const apps::MemberMenu &m) {
		std::vector<MemberItem> out;
		for (const apps::MemberRow &row : m.rows) {
			out.push_back(row.item);
		}
		return out;
	};
	const auto menu = apps::memberMenuOf(1, b, kRoute201);
	PT_CHECK(menu.member == 1 && menu.cursor == 0);
	PT_CHECK(items(menu) == (std::vector{MemberItem::Move, MemberItem::Move, MemberItem::Switch, MemberItem::Cancel}));
	PT_CHECK(menu.rows[0].move == 91 && menu.rows[1].move == 148);
	PT_CHECK(items(apps::memberMenuOf(1, b, apps::kNoSwitchZone)).back() == MemberItem::Cancel);
	PT_CHECK(!std::ranges::contains(items(apps::memberMenuOf(1, b, apps::kNoSwitchZone)), MemberItem::Switch));
	b.egg = true;
	PT_CHECK(items(apps::memberMenuOf(1, b, kRoute201)) == (std::vector{MemberItem::Switch, MemberItem::Cancel}));

	// The slide as the harness measured it: 8 pixels every second frame, out, gone for four frames, and in.
	apps::PartySwitch s{0, 1, std::nullopt};
	PT_CHECK(s.out() == 0 && !s.traded());
	const auto outAt = [&](std::uint32_t frame) {
		s.frames = frame;
		return s.out();
	};
	PT_CHECK(outAt(6) == 0 && outAt(7) == 8 && outAt(8) == 8 && outAt(9) == 16 && outAt(35) == 120 && !s.traded());
	PT_CHECK(outAt(37) == 128 && outAt(40) == 128 && !s.traded());
	PT_CHECK(outAt(41) == 120 && s.traded() && outAt(69) == 8 && outAt(apps::kSwitchEnds) == 0 && !s.traded());
}

void switchInPlay(const rom::Image &image) {
	using input::Action;
	const fs::Tree tree(image);
	auto banks = tree.archive("msgdata/pl_msg.narc");
	auto names = banks ? banks->member(412) : std::unexpected(banks.error());
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto letters = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto species = names && letters ? formats::readBank(*names, letters->glyphs.size()) : std::unexpected(rom::Error{"no names"});
	PT_CHECK(species && species->size() > 387);
	if (!species || species->size() <= 387) {
		return;
	}
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = kRoute201;
	options.at = std::array<std::int32_t, 2>{115, 854};
	// tools/harness/menu_switch.py's party: three members that all have the first one's name.
	options.party = {
		sim::battle::Battler{.species = 387, .level = 12, .hp = 30, .maxHp = 36, .personality = 0},
		sim::battle::Battler{.species = 396, .level = 8, .hp = 9, .maxHp = 25, .personality = 0x10055, .item = 155},
		sim::battle::Battler{.species = 399, .level = 20, .hp = 0, .maxHp = 50, .personality = 0x200AA}};
	options.party[0].moves = {33, 15, 148, 45};
	const auto turtwig = apps::characters((*species)[387]);
	for (auto &b : options.party) {
		b.nickname.fill(0xFFFF);
		std::ranges::copy_n(turtwig.begin(), std::min<std::ptrdiff_t>(std::ssize(turtwig), 10), b.nickname.begin());
	}
	auto game = apps::Game::create(image, options);
	auto data = sim::battle::readData(image);  // for the gender signs
	auto menus = apps::FieldMenus::create(tree, {}, data ? &*data : nullptr);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(render::Error{"no device"});
	auto drawing = renderer ? apps::PlayDrawing::create(*renderer, image, tree, nullptr, options)
							: std::unexpected(rom::Error{"no renderer"});
	PT_CHECK(game && menus && drawing);
	if (!game || !menus || !drawing) {
		return;
	}
	std::vector<std::string> errors;
	std::vector<std::uint16_t> sounds;
	const auto step = [&](std::optional<Action> a) {
		const bool had = apps::stepMenusInPlay(*menus, **game, a ? press(*a) : input::Actions{}, {}, errors);
		sounds = menus->sounds();
		return had;
	};
	const char *folder = std::getenv("PT_SWITCH_PICTURES");
	const auto shot = [&](const std::string &name) -> std::optional<render::Picture> {
		auto overlays = menus->overlays(*renderer, {}, {});
		auto scene = overlays ? (*drawing)->at((*game)->state(), 4.0f / 3, {}, *overlays) : std::unexpected(overlays.error());
		auto drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
		PT_CHECK(drawn.has_value());
		if (!drawn) {
			return std::nullopt;
		}
		if (folder != nullptr) {
			writePicture(*drawn, std::string(folder) + "/" + name + ".ppm");
		}
		return *drawn;
	};
	const auto people = [&] {
		std::vector<std::uint16_t> out;
		for (const auto &b : (*game)->wild().party) {
			out.push_back(b.species);
		}
		return out;
	};
	using Party = std::vector<std::uint16_t>;
	using Sounds = std::vector<std::uint16_t>;
	const Party before{387, 396, 399}, after{396, 387, 399};

	PT_CHECK(step(Action::Menu) && step(Action::Confirm) && menus->party() == 0u);
	(void)shot("party");
	// Up from the first row wraps to CANCEL, which gives the members back.
	PT_CHECK(step(Action::Confirm) && menus->memberMenu() && sounds == Sounds{apps::kChoiceSound});
	(void)shot("menu");
	PT_CHECK(step(Action::Up) && menus->memberMenu() && menus->memberMenu()->cursor == 2);
	PT_CHECK(step(Action::Confirm) && !menus->memberMenu() && menus->party() == 0u);
	const auto toSwitch = [&] {
		PT_CHECK(step(Action::Confirm) && menus->memberMenu());
		PT_CHECK(step(Action::Up) && step(Action::Up) && step(Action::Confirm));
		PT_CHECK(!menus->memberMenu() && menus->switching());
	};
	// B, the member itself and CANCEL each give up, with the cursor on the picked member.
	for (const Action a : {Action::Cancel, Action::Confirm}) {
		toSwitch();
		PT_CHECK(step(a) && sounds == Sounds{apps::kChoiceSound} && !menus->switching() && menus->party() == 0u);
	}
	toSwitch();
	PT_CHECK(step(Action::Up) && menus->party() == 3u);
	PT_CHECK(step(Action::Confirm) && !menus->switching() && menus->party() == 0u && people() == before);

	toSwitch();
	(void)shot("switch");
	PT_CHECK(step(Action::Down) && menus->party() == 1u);
	(void)shot("second");
	PT_CHECK(step(Action::Confirm) && sounds == Sounds{apps::kChoiceSound});
	for (std::uint32_t frame = 1; frame <= apps::kSwitchEnds; ++frame) {
		PT_CHECK(people() == before && menus->switching());
		PT_CHECK(step(Action::Cancel));  // keys do nothing meanwhile
		PT_CHECK((sounds == Sounds{apps::kSlideSound}) == std::ranges::contains(apps::kSlideSounds, frame));
		if (folder != nullptr || frame == apps::kSwitchEnds) {
			(void)shot(std::format("swap-{:03}", frame + 1));
		}
	}
	for (std::uint32_t frame = apps::kSwitchEnds + 1; frame <= apps::kSwitchDone; ++frame) {
		PT_CHECK(people() == after && menus->switching() && step(Action::Confirm) && sounds.empty());
		(void)shot(std::format("swap-{:03}", frame + 1));
	}
	PT_CHECK(people() == after && !menus->switching() && menus->party() == 1u && errors.empty());
	PT_CHECK((*game)->wild().party[0].item == 155 && (*game)->wild().party[1].moves[1] == 15);
	// The members' places name them while a battle's end is not over.
	PT_CHECK(!(*game)->swapMembers(0, 3) && (*game)->swapMembers(0, 1) && people() == before);
	menus->forget();  // its textures go before the device
	std::printf("field_menu_test: SWITCH trades two members' places\n");
}

}  // namespace pt::field_menu_test
