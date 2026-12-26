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
	const auto menu = apps::memberMenuOf(1, b, kRoute201, false);
	PT_CHECK(menu.member == 1 && menu.cursor == 0);
	PT_CHECK(items(menu) == (std::vector{MemberItem::Move, MemberItem::Move, MemberItem::Switch, MemberItem::Item, MemberItem::Cancel}));
	PT_CHECK(menu.rows[0].move == 91 && menu.rows[1].move == 148);
	PT_CHECK(items(apps::memberMenuOf(1, b, apps::kNoSwitchZone, false)).back() == MemberItem::Cancel);
	PT_CHECK(!std::ranges::contains(items(apps::memberMenuOf(1, b, apps::kNoSwitchZone, false)), MemberItem::Switch));
	PT_CHECK(!std::ranges::contains(items(apps::memberMenuOf(1, b, kRoute201, true)), MemberItem::Item));  // MAIL's place
	PT_CHECK(items(apps::itemMenuOf(1)) == (std::vector{MemberItem::Give, MemberItem::Take, MemberItem::Cancel}));
	b.egg = true;
	PT_CHECK(items(apps::memberMenuOf(1, b, kRoute201, false)) == (std::vector{MemberItem::Switch, MemberItem::Cancel}));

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
	PT_CHECK(step(Action::Up) && menus->memberMenu() && menus->memberMenu()->cursor == 3);
	PT_CHECK(step(Action::Confirm) && !menus->memberMenu() && menus->party() == 0u);
	const auto toSwitch = [&] {
		PT_CHECK(step(Action::Confirm) && menus->memberMenu());
		PT_CHECK(step(Action::Up) && step(Action::Up) && step(Action::Up) && step(Action::Confirm));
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

// ITEM (field-menus.md, A member's item): TAKE from a member that holds nothing, one whose item fits and one whose does
// not; GIVE through the bag, to a member that holds nothing and to one that does, B in the bag and an item that cannot
// be held. The bag and the held items after each.
void memberItems(const rom::Image &image) {
	using input::Action;
	constexpr std::uint16_t kRepel = 79, kSuperRepel = 76, kBicycleItem = 450, kFullStack = 999;
	constexpr std::size_t kItems = 0, kKeyItems = 7;
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = kRoute201;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.party = {sim::battle::Battler{.species = 387, .level = 12, .hp = 30, .maxHp = 36},
					 sim::battle::Battler{.species = 396, .level = 8, .hp = 9, .maxHp = 25, .item = kSuperRepel}};
	const auto start = [&](std::uint16_t supers) {
		options.bag = {};
		options.bag[kItems] = {{kRepel, 15}, {kSuperRepel, supers}};
		options.bag[kKeyItems] = {{kBicycleItem, 1}};
		return apps::Game::create(image, options);
	};
	auto game = start(5);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	std::vector<std::string> errors;
	const auto step = [&](std::optional<Action> a) {
		return apps::stepMenusInPlay(*menus, **game, a ? press(*a) : input::Actions{}, {}, errors);
	};
	const auto steps = [&](std::initializer_list<Action> all) {
		for (const Action a : all) {
			PT_CHECK(step(a));
		}
	};
	// Until the text has printed, however fast it does.
	const auto print = [&] {
		constexpr int kMostFrames = 600;
		for (int frame = 0; frame < kMostFrames; ++frame) {
			PT_CHECK(step(std::nullopt));
		}
	};
	const auto held = [&](std::size_t member) { return (*game)->wild().party[member].item; };
	const auto count = [&](std::uint16_t item) {
		return sim::bag::count((*game)->wild().bag, (*game)->itemPockets(), item).value_or(0);
	};
	const auto itemMenu = [&](std::uint8_t member) {
		PT_CHECK(menus->party() == member);
		steps({Action::Confirm, Action::Up, Action::Up, Action::Confirm});  // CANCEL, then ITEM
		PT_CHECK(menus->memberMenu() && menus->memberMenu()->kind == apps::MemberMenuKind::Item && menus->memberMenu()->rows.size() == 3);
	};
	const auto take = [&](std::uint8_t member, apps::Taking answer) {
		itemMenu(member);
		steps({Action::Down, Action::Confirm});
		PT_CHECK(menus->taking() && menus->taking()->answer == answer);
		steps({Action::Confirm});  // not while it prints
		PT_CHECK(menus->taking().has_value());
		print();
		steps({Action::Confirm});
		PT_CHECK(!menus->taking() && !menus->memberMenu() && menus->party() == member);
	};

	steps({Action::Menu, Action::Confirm});
	take(0, apps::Taking::NothingHeld);
	steps({Action::Down});
	take(1, apps::Taking::Taken);
	PT_CHECK(held(1) == 0 && count(kSuperRepel) == 6 && errors.empty());

	// B leaves the bag for the members; then the first item, a Repel, to the member that holds nothing now.
	itemMenu(1);
	steps({Action::Confirm});
	PT_CHECK(menus->pockets().has_value());
	steps({Action::Cancel});
	PT_CHECK(!menus->pockets() && menus->party() == 1u && !menus->give());
	const auto give = [&] {
		itemMenu(1);
		steps({Action::Confirm, Action::Confirm});
		PT_CHECK(!menus->pockets() && menus->give() && menus->party() == 1u);
	};
	give();
	PT_CHECK(menus->give() && menus->give()->stage == apps::GiveStage::Given);
	print();
	steps({Action::Confirm});
	PT_CHECK(!menus->give() && menus->party() == 1u && held(1) == kRepel && count(kRepel) == 14);

	// The exchange question: a page, YES/NO; NO leaves all as it is, YES trades a Super Repel for the Repel.
	for (const bool yes : {false, true}) {
		itemMenu(1);
		steps({Action::Confirm});
		steps({yes ? Action::Down : Action::Up, Action::Confirm});
		PT_CHECK(menus->give() && menus->give()->stage == apps::GiveStage::Holding);
		print();
		steps({Action::Confirm});
		print();
		PT_CHECK(menus->give() && menus->give()->stage == apps::GiveStage::Switching);
		if (!yes) {
			steps({Action::Down});
		}
		steps({Action::Confirm});
		if (yes) {
			print();
			steps({Action::Confirm});
		}
		PT_CHECK(!menus->give() && menus->party() == 1u);
	}
	PT_CHECK(held(1) == kSuperRepel && count(kSuperRepel) == 5 && count(kRepel) == 15 && errors.empty());

	// The Bicycle cannot be held: the bag says so and stays open.
	itemMenu(1);
	steps({Action::Confirm, Action::Left, Action::Up, Action::Confirm});
	PT_CHECK(menus->pockets() && !menus->give() && count(kBicycleItem) == 1);
	steps({Action::Confirm, Action::Cancel});
	PT_CHECK(!menus->pockets() && menus->party() == 1u && held(1) == kSuperRepel);

	// A full stack has no room for the item back.
	game = start(kFullStack);
	menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	steps({Action::Menu, Action::Confirm, Action::Down});
	take(1, apps::Taking::NoRoom);
	PT_CHECK(held(1) == kSuperRepel && count(kSuperRepel) == kFullStack && errors.empty());
	PT_CHECK(!(*game)->takeItem(0) && !(*game)->takeItem(1) && held(1) == kSuperRepel);
	std::printf("field_menu_test: ITEM's GIVE and TAKE move the item between the member and the bag\n");
}

}  // namespace pt::field_menu_test
