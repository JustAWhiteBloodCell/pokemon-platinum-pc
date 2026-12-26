// 435's mailbox in play (docs/design/mail.md): a letter read, given and erased, with the keys and the mouse, and what
// the save then holds. The letters are synthetic.
#include <algorithm>
#include <cstdio>
#include <optional>
#include <string>

#include "apps/field_menu.h"
#include "apps/mailbox_menu.h"
#include "apps/play.h"
#include "rom_fixture.h"
#include "sim/mailbox.h"
#include "sim/options.h"

using namespace pt;
#include "play.h"

namespace pt::play_test {
namespace {

using apps::MailboxStage;
constexpr std::uint16_t kLetterA = 0x12B, kPotion = 17;
constexpr int kQuestion = 220;			// frames that end every wait below: a question printed fast, a letter's fades
constexpr std::uint8_t kFastText = 2;	// a new save's slow text takes over 300 frames for the menu's question

// The letter the scratch runs put in the game: name, icons and phrases by its number.
formats::MailRecord letter(std::uint8_t kind) {
	formats::MailRecord r = sim::mailbox::emptyRecord();
	const auto put = [&](std::size_t at, unsigned v) {
		r[at] = static_cast<std::uint8_t>(v & 0xFF);
		r[at + 1] = static_cast<std::uint8_t>(v >> 8);
	};
	r[4] = kind % 2;
	r[formats::mailKindAt] = kind;
	const unsigned letters = kind % 2 == 1 ? 7 : 3, icons = 1U + kind % 3;
	for (unsigned n = 0; n < letters; ++n)
		put(8 + 2 * n, kLetterA + (kind + n) % 26);
	for (unsigned n = 0; n < icons; ++n)
		put(0x18 + 2 * n, (n + kind) % 3 << 12 | (32 + 30 * n + kind));
	for (unsigned n = 0; n < 3; ++n) {
		const std::size_t at = 0x20 + 8 * n;
		put(at, (kind + n) % 5);
		put(at + 2, kind % 4 + n);
		put(at + 4, 1113U + 3U * kind + n);
		put(at + 6, 1139U + kind);
	}
	return r;
}

formats::PartyMember member(std::uint32_t personality, std::uint16_t item) {
	constexpr std::uint8_t kTackle = 33;
	constexpr std::uint16_t kTurtwig = 387;
	formats::PartyMember m;
	m.personality = personality;
	m.section(0)[0] = static_cast<std::uint8_t>(kTurtwig & 0xFF);
	m.section(0)[1] = static_cast<std::uint8_t>(kTurtwig >> 8);
	m.section(0)[2] = static_cast<std::uint8_t>(item);
	m.section(1)[0] = kTackle;
	m.battle[4] = 6;
	m.battle[6] = m.battle[8] = 20;
	return m;
}

}  // namespace

void mailboxUsed(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(blank && menus);
	if (!blank || !menus)
		return;
	blank->zone = 415;
	blank->x = blank->y = 6;
	blank->name.fill(0xFFFF);
	blank->party = {member(7, 0), member(8, kPotion)};
	for (std::uint8_t n = 0; n < 12; ++n)
		blank->mailbox[n + 2] = letter(n);  // records 0 and 1 are zeros, no letters
	apps::PlayOptions o = base;
	PT_CHECK(apps::startFromSave(*blank, o).has_value());
	o.saveFile = blankChip();
	o.scripts.screen = script::Screen::Mailbox;
	sim::options::Options settings = sim::options::fromWord(o.scripts.options);
	settings.values[static_cast<std::size_t>(sim::options::Row::TextSpeed)] = kFastText;
	o.scripts.options = sim::options::toWord(settings);
	auto made = apps::Game::create(image, o);
	PT_CHECK(made.has_value());
	if (!made)
		return;
	std::vector<std::string> errors;
	const auto step = [&](std::optional<input::Action> key = std::nullopt, const input::Pointer &pointer = {}) {
		input::Actions pressed;
		if (key)
			pressed.set(static_cast<std::size_t>(*key));
		if (!apps::stepMenusInPlay(*menus, **made, pressed, {}, errors, pointer))
			PT_CHECK((*made)->step({}, false).has_value());
	};
	const auto rest = [&](int frames = kQuestion) {
		for (int k = 0; k < frames; ++k)
			step();
	};
	const auto press = [&](std::initializer_list<input::Action> keys, int gap = kQuestion) {
		for (const input::Action a : keys) {
			step(a);
			rest(gap);
		}
	};
	const auto click = [&](float x, float y) {
		step(std::nullopt, input::Pointer{.at = std::array{x / 256, y / 192}, .moved = true, .clicked = true});
		rest();
	};
	apps::MailboxMenu &box = menus->mailbox();
	using enum input::Action;
	step();
	PT_CHECK(box.stage() == MailboxStage::List && box.rows().size() == 12 && box.cursor() == 0);
	press({Up, Down, Down, Up}, 4);
	PT_CHECK(box.cursor() == 1 && box.rows()[1].girl && !box.rows()[0].girl);
	press({Down, Down, Down, Down}, 4);
	press({Up, Up, Up, Up, Up}, 4);
	for (int n = 0; n < 12; ++n) {  // READ, each letter
		press({Confirm});
		PT_CHECK(box.stage() == MailboxStage::Menu);
		press({Confirm});
		PT_CHECK(box.stage() == MailboxStage::Letter && box.black() == 0);
		press({n % 2 == 0 ? Confirm : Cancel});
		PT_CHECK(box.stage() == MailboxStage::List && box.cursor() == static_cast<std::size_t>(n));
		press({Down}, 4);
	}
	PT_CHECK(box.cursor() == 12);
	press({Up, Up, Up, Up, Up, Up, Up, Up, Up, Up, Up, Up}, 4);
	// GIVE with the mouse: the holder of a Potion is refused, and the letter stays.
	click(170, 20);
	PT_CHECK(box.stage() == MailboxStage::Menu);
	click(20, 48);
	PT_CHECK(box.stage() == MailboxStage::Party);
	press({Down, Confirm});
	PT_CHECK(box.stage() == MailboxStage::PartySays);
	press({Confirm});
	PT_CHECK(box.stage() == MailboxStage::Notice);
	press({Confirm});
	PT_CHECK(box.stage() == MailboxStage::List && box.rows().size() == 12 && (*made)->scripts().letters.empty());
	// GIVE to the one with empty hands.
	press({Confirm, Down, Down, Confirm});
	press({Confirm});
	PT_CHECK(box.stage() == MailboxStage::PartySays && (*made)->wild().party[0].item == 137);
	press({Confirm});
	PT_CHECK(box.stage() == MailboxStage::List && box.rows().size() == 11);
	// ERASE: NO at first leaves it; YES and then NO puts the paper in the bag.
	press({Confirm, Down, Confirm});
	press({Down, Confirm});
	PT_CHECK(box.stage() == MailboxStage::List && box.rows().size() == 11);
	press({Confirm, Down, Confirm, Confirm});
	PT_CHECK(box.stage() == MailboxStage::HoldIt);
	press({Confirm});
	press({Down, Confirm});
	PT_CHECK(box.stage() == MailboxStage::Notice);
	press({Confirm});
	PT_CHECK(box.stage() == MailboxStage::List && box.rows().size() == 10);
	step(Cancel);
	for (int frames = 1; (*made)->scripts().screen && frames < 20; ++frames)
		step();
	PT_CHECK(!(*made)->scripts().screen && !box.open() && errors.empty());
	for (const std::string &e : errors)
		std::fprintf(stderr, "play_test: the mailbox: %s\n", e.c_str());
	auto bytes = (*made)->saveBytes();
	auto back = bytes ? formats::readSave(*bytes) : std::unexpected(bytes.error());
	PT_CHECK(back.has_value());
	if (!back)
		return;
	formats::Mailbox left = sim::mailbox::startBox(blank->mailbox);
	left[2] = left[3] = sim::mailbox::emptyRecord();
	PT_CHECK(back->mailbox == left && back->party[0].item() == 137 && back->party[1].item() == kPotion);
	const auto given = letter(0);
	PT_CHECK(std::ranges::equal(given, std::span(back->party[0].battle).subspan(formats::kHeldMailAt, given.size())));
	auto bag = (*made)->wild().bag;
	PT_CHECK(sim::bag::take(bag, (*made)->itemPockets(), 138, 1).has_value());
	// Loaded from that save, the members change places: the letter stays with its holder.
	const auto again = [&](const formats::Save &from) {
		apps::PlayOptions next = base;
		PT_CHECK(apps::startFromSave(from, next).has_value());
		next.saveFile = *bytes;
		return apps::Game::create(image, next);
	};
	const auto saved = [](const apps::Game &game) {
		auto out = game.saveBytes();
		return out ? formats::readSave(*out) : std::unexpected(out.error());
	};
	const auto letterOf = [](const formats::PartyMember &m) {
		formats::MailRecord out{};
		std::ranges::copy(std::span(m.battle).subspan(formats::kHeldMailAt, out.size()), out.begin());
		return out;
	};
	auto second = again(*back);
	PT_CHECK(second.has_value());
	if (!second)
		return;
	PT_CHECK((*second)->scripts().letters.size() == 1 && (*second)->swapMembers(0, 1).has_value());
	const auto moved = saved(**second);
	PT_CHECK(moved && moved->party[1].personality == 7 && moved->party[1].item() == 137 && letterOf(moved->party[1]) == given);
	PT_CHECK(moved && letterOf(moved->party[0]) != given);
	// The paper taken and given back: the old words do not come back with it.
	PT_CHECK((*second)->takeItem(1).has_value() && (*second)->giveItem(1, 137).has_value());
	const auto bare = saved(**second);
	PT_CHECK(bare && bare->party[1].item() == 137 && letterOf(bare->party[1]) == sim::mailbox::emptyRecord());
}

}  // namespace pt::play_test
