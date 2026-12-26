// Letters written, read and taken in play (docs/design/mail.md): on a paper from the bag, from a member's ITEM and from
// the mailbox, with the keys and the mouse, and what the save then holds. The names and words are synthetic.
#include <algorithm>
#include <cstdio>
#include <optional>
#include <string>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "rom_fixture.h"
#include "sim/mailbox.h"
#include "sim/options.h"

using namespace pt;
#include "play.h"

namespace pt::play_test {
namespace {

using apps::LetterStage;
using enum input::Action;
constexpr std::uint16_t kGrass = 137, kSteel = 142, kPotion = 17, kNameLetter = 0x12B;
constexpr std::uint8_t kFastText = 2;
constexpr int kRest = 90;  // frames that end every fade and message below but the mailbox's

formats::PartyMember member(std::uint32_t personality, std::uint16_t species, std::uint16_t item) {
	formats::PartyMember m;
	m.personality = personality;
	m.section(0)[0] = static_cast<std::uint8_t>(species & 0xFF);
	m.section(0)[1] = static_cast<std::uint8_t>(species >> 8);
	m.section(0)[2] = static_cast<std::uint8_t>(item);
	m.section(1)[0] = 33;
	m.battle[4] = 6;
	m.battle[6] = m.battle[8] = 20;
	return m;
}

struct Played {
	apps::FieldMenus &menus;
	apps::Game &game;
	std::vector<std::string> errors{};
	std::vector<std::uint16_t> sounds{};

	void step(std::optional<input::Action> key = std::nullopt, const input::Pointer &pointer = {}) {
		input::Actions pressed;
		if (key)
			pressed.set(static_cast<std::size_t>(*key));
		if (!apps::stepMenusInPlay(menus, game, pressed, {}, errors, pointer))
			PT_CHECK(game.step({}, false).has_value());
		sounds.insert(sounds.end(), menus.sounds().begin(), menus.sounds().end());
	}
	void rest(int frames = kRest) {
		for (int k = 0; k < frames; ++k)
			step();
	}
	void press(std::initializer_list<input::Action> keys, int gap = kRest) {
		for (const input::Action a : keys) {
			step(a);
			rest(gap);
		}
	}
	// The field menu's cursor to `entry`, which it has.
	void to(apps::FieldEntry entry) {
		constexpr int kMost = 10;
		const auto there = [&] { return menus.menu() && menus.menu()->entries[menus.menu()->cursor] == entry; };
		if (!menus.menu())
			press({Menu}, 30);
		for (int n = 0; n < kMost && !there(); ++n)
			press({Down}, 4);
		PT_CHECK(there());
	}
	void click(float x, float y, int gap = kRest) {
		step(std::nullopt, input::Pointer{.at = std::array{x / 256, y / 192}, .moved = true, .clicked = true});
		rest(gap);
	}
	[[nodiscard]] std::optional<LetterStage> stage() const { return menus.letters().screen.stage(); }
	// A plate's phrase: the first word of STATUS, a group that is open from the start.
	void phrase() {
		press({Confirm});
		PT_CHECK(stage() == LetterStage::Phrase && menus.letters().screen.phrase());
		PT_CHECK(menus.letters().screen.phrase()->view.sentenceKind == 3);
		press({Confirm, Right, Down, Confirm, Confirm, Down, Confirm, Confirm});
		PT_CHECK(stage() == LetterStage::Write);
	}
};

}  // namespace

void lettersWritten(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree, {kNameLetter, kNameLetter + 1});
	PT_CHECK(blank && menus);
	if (!blank || !menus)
		return;
	blank->zone = 342;  // Route 201, off the grass
	blank->x = 115;
	blank->y = 854;
	blank->name.fill(0xFFFF);
	blank->party = {member(7, 387, 0), member(8, 390, kPotion), member(9, 393, 0)};
	apps::PlayOptions o = base;
	PT_CHECK(apps::startFromSave(*blank, o).has_value());
	o.bag[static_cast<std::size_t>(formats::Pocket::mail)] = {{kGrass, 2}, {kSteel, 1}};
	o.saveFile = blankChip();
	sim::options::Options settings = sim::options::fromWord(o.scripts.options);
	settings.values[static_cast<std::size_t>(sim::options::Row::TextSpeed)] = kFastText;
	o.scripts.options = sim::options::toWord(settings);
	auto made = apps::Game::create(image, o);
	PT_CHECK(made.has_value());
	if (!made)
		return;
	apps::Game &game = **made;
	Played p{*menus, game};
	apps::LetterScreen &letter = menus->letters().screen;
	const auto holds = [&](std::size_t n) { return sim::mailbox::letterOf(game.scripts().letters, game.wild().party[n]); };
	const std::size_t kMail = static_cast<std::size_t>(formats::Pocket::mail);

	// The bag, at its Mail pocket.
	p.to(apps::FieldEntry::Bag);
	p.press({Confirm}, 40);
	for (int n = 0; n < 8 && menus->pockets() && menus->pockets()->at.pocket != kMail; ++n)
		p.press({Right}, 40);
	PT_CHECK(menus->pockets() && menus->pockets()->at.pocket == kMail);
	// CHECK: the bare paper.
	p.press({Confirm, Confirm});
	PT_CHECK(p.stage() == LetterStage::Look && letter.mail().kind == 0 && letter.mail().name.empty());
	p.click(128, 90);
	PT_CHECK(!letter.open() && menus->pockets() && game.scripts().letters.empty());
	// GIVE, to the first member: stopped at first, which changes nothing.
	const auto give = [&] { p.press({Confirm, Down, Confirm}); };
	give();
	PT_CHECK(menus->give() && menus->give()->mail && menus->party() == 0);
	p.press({Confirm});
	PT_CHECK(p.stage() == LetterStage::Write && letter.plate() == 0 && letter.black() == 0);
	p.sounds.clear();
	p.press({Up, Left, Down, Down, Down, Down, Left, Right, Left, Up, Down}, 4);
	PT_CHECK(letter.plate() == apps::kConfirmPlate && p.sounds == std::vector<std::uint16_t>(8, 0x5DC));
	p.press({Confirm});
	PT_CHECK(p.stage() == LetterStage::Empty && p.sounds.back() == 0x5DD);
	p.press({Confirm});
	PT_CHECK(p.stage() == LetterStage::Write);
	p.press({Cancel});
	PT_CHECK(p.stage() == LetterStage::Stop);
	p.press({Down, Confirm});
	PT_CHECK(p.stage() == LetterStage::Write);
	p.click(50, 170);  // CANCEL
	PT_CHECK(p.stage() == LetterStage::Stop);
	p.click(220, 110);	// YES
	PT_CHECK(!letter.open() && !menus->give() && menus->pockets() && game.wild().party[0].item == 0);
	// Written on the first plate; the third is left without a phrase.
	const auto recordBefore = game.scripts().records[0x2D], scoreBefore = game.scripts().score;
	give();
	p.press({Confirm});
	p.phrase();
	p.click(100, 120, 4);  // the third plate, by the mouse
	PT_CHECK(p.stage() == LetterStage::ToPhrase && letter.plate() == 2);
	p.rest();
	p.press({Cancel, Up, Confirm});	 // left without a phrase
	PT_CHECK(p.stage() == LetterStage::Write && letter.mail().phrases[2].kind == formats::kNoMailWord);
	p.click(200, 170);	// CONFIRM
	PT_CHECK(!letter.open() && menus->give() && menus->give()->stage == apps::GiveStage::Given);
	const auto first = holds(0);
	PT_CHECK(game.scripts().records[0x2D] == recordBefore + 1 && game.scripts().score > scoreBefore);
	PT_CHECK(first && game.wild().party[0].item == kGrass && game.wild().bag[kMail][0].count == 1);
	if (first) {
		const auto mail = formats::mailOf(*first);
		const std::vector<std::uint16_t> name{kNameLetter, kNameLetter + 1};
		PT_CHECK(mail && mail->name == name && mail->phrases[0].kind == 3);
		PT_CHECK(mail && mail->icons[0] && mail->icons[0]->number == 394 && mail->icons[1]->number == 397 &&
				 mail->icons[2]->number == 400);
	}
	p.press({Confirm});
	PT_CHECK(!menus->give() && menus->pockets());
	// To the holder of a Potion: asked first, and the Potion is back in the bag.
	give();
	p.press({Down, Confirm, Confirm});
	PT_CHECK(menus->give()->stage == apps::GiveStage::Switching && !letter.open());
	p.press({Confirm});
	PT_CHECK(p.stage() == LetterStage::Write);
	p.phrase();
	p.press({Down, Down, Down}, 4);
	p.press({Confirm});
	PT_CHECK(menus->give()->stage == apps::GiveStage::Switched && game.wild().party[1].item == kGrass && holds(1));
	p.press({Confirm, Cancel, Cancel}, 60);
	auto bag = game.wild().bag;
	PT_CHECK(sim::bag::take(bag, game.itemPockets(), kPotion, 1).has_value());

	// The party screen: ITEM, GIVE and the steel paper for the third member, stopped and then written.
	const auto party = [&] {
		p.to(apps::FieldEntry::Pokemon);
		p.press({Confirm}, 40);
	};
	party();
	p.press({Down, Down, Confirm, Down, Confirm, Confirm, Confirm});
	PT_CHECK(p.stage() == LetterStage::Write && !menus->give());
	p.press({Cancel, Confirm});
	PT_CHECK(!letter.open() && menus->party() == 2 && !menus->pockets() && game.wild().party[2].item == 0);
	p.press({Confirm, Down, Confirm, Confirm, Confirm});
	p.phrase();
	p.press({Down, Down, Down}, 4);
	p.press({Confirm});
	PT_CHECK(menus->give() && game.wild().party[2].item == kSteel && holds(2) && formats::mailOf(*holds(2))->icons[1] == std::nullopt);
	p.press({Confirm});
	PT_CHECK(menus->party() == 2 && !menus->give());
	// Its MAIL: READ, then TAKE to the PC.
	const auto written = holds(2);
	p.press({Confirm, Down, Confirm});
	PT_CHECK(menus->memberMenu() && menus->memberMenu()->kind == apps::MemberMenuKind::Mail);
	p.press({Confirm});
	PT_CHECK(p.stage() == LetterStage::Look && letter.mail() == formats::mailOf(*written));
	p.press({Cancel});
	PT_CHECK(!letter.open() && !menus->memberMenu() && menus->party() == 2);
	const auto take = [&] { p.press({Confirm, Down, Confirm, Down, Confirm}); };
	take();
	PT_CHECK(menus->letters().take && menus->letters().take->asking);
	p.press({Confirm});
	PT_CHECK(game.wild().party[2].item == 0 && !holds(2) && (*game.scripts().mailbox)[0] == written);
	p.press({Confirm});
	PT_CHECK(!menus->letters().take && menus->party() == 2);
	// TAKE of the first one's: not to the PC; kept at first, then its paper to the bag.
	p.press({Up, Up}, 4);
	take();
	p.press({Down, Confirm});
	PT_CHECK(menus->letters().take->entry == apps::MailTakeEntry::LosesWords);
	p.press({Cancel});
	PT_CHECK(!menus->letters().take && holds(0) == first);
	take();
	p.press({Cancel, Confirm});
	PT_CHECK(menus->letters().take->entry == apps::MailTakeEntry::Taken && game.wild().party[0].item == 0);
	p.press({Confirm, Cancel, Cancel});
	PT_CHECK(!menus->party() && p.errors.empty());
	for (const std::string &e : p.errors)
		std::fprintf(stderr, "play_test: letters: %s\n", e.c_str());

	// A save and a load: the second one's letter is there to read.
	auto bytes = game.saveBytes();
	auto back = bytes ? formats::readSave(*bytes) : std::unexpected(bytes.error());
	PT_CHECK(back.has_value());
	if (!back)
		return;
	PT_CHECK(back->mailbox[0] == *written);
	apps::PlayOptions next = o;
	PT_CHECK(apps::startFromSave(*back, next).has_value());
	next.saveFile = *bytes;
	next.scripts.screen = script::Screen::Mailbox;
	auto again = apps::Game::create(image, next);
	auto screens = apps::FieldMenus::create(tree, {kNameLetter});
	PT_CHECK(again && screens);
	if (!again || !screens)
		return;
	PT_CHECK(sim::mailbox::letterOf((*again)->scripts().letters, (*again)->wild().party[1]) == holds(1));
	// The mailbox's ERASE, and a new letter on its paper.
	Played q{*screens, **again};
	constexpr int kMailbox = 220;
	const auto erase = [&] { q.press({Confirm, Down, Confirm, Confirm, Confirm, Confirm}, kMailbox); };
	erase();
	PT_CHECK(screens->give() && screens->give()->record == 0 && screens->party() == 0);
	q.press({Down, Down, Confirm});
	PT_CHECK(q.stage() == LetterStage::Write);
	q.phrase();
	q.press({Down, Down, Down}, 4);
	q.press({Confirm});
	PT_CHECK(screens->give() && screens->give()->stage == apps::GiveStage::Given);
	PT_CHECK((*again)->wild().party[2].item == kSteel && sim::mailbox::filled(*(*again)->scripts().mailbox).empty());
	q.press({Confirm}, kMailbox);
	PT_CHECK(screens->mailbox().stage() == apps::MailboxStage::List && !screens->give() && !screens->party());
	// Stopped: the letter is erased and its paper in the bag.
	(void)(*again)->sendMail(2);
	q.rest(4);
	erase();
	q.press({Confirm, Cancel});
	q.press({Confirm}, kMailbox);
	PT_CHECK(screens->mailbox().stage() == apps::MailboxStage::Notice);
	PT_CHECK(sim::mailbox::filled(*(*again)->scripts().mailbox).empty() && (*again)->wild().party[2].item == 0);
	// The holder of another letter is refused, and the paper goes to the bag; stopped after the switch's YES, two do.
	const auto papers = [&](std::uint16_t item) {
		int count = 0;
		for (const auto &slot : (*again)->wild().bag[kMail])
			count += slot.item == item ? slot.count : 0;
		return count;
	};
	q.press({Confirm}, kMailbox);
	PT_CHECK((*again)->sendMail(1).has_value() && (*again)->giveItem(1, kPotion).has_value());
	PT_CHECK((*again)->giveItem(2, kSteel).has_value());
	const int grass = papers(kGrass), steel = papers(kSteel);
	erase();
	q.press({Down, Down, Confirm});
	PT_CHECK(screens->give() && screens->give()->stage == apps::GiveStage::MailHeld && !screens->letters().screen.open());
	q.press({Confirm}, kMailbox);
	PT_CHECK(screens->mailbox().stage() == apps::MailboxStage::Notice && papers(kGrass) == grass + 1);
	q.press({Confirm}, kMailbox);
	PT_CHECK((*again)->sendMail(2).has_value());
	q.rest(4);
	erase();
	q.press({Down, Confirm, Confirm, Confirm});
	PT_CHECK(q.stage() == LetterStage::Write);
	q.press({Cancel, Confirm}, kMailbox);
	PT_CHECK(screens->mailbox().stage() == apps::MailboxStage::Notice && papers(kSteel) == steel + 2);
	PT_CHECK((*again)->wild().party[1].item == kPotion && papers(kGrass) == grass + 1);
	PT_CHECK(q.errors.empty());
	for (const std::string &e : q.errors)
		std::fprintf(stderr, "play_test: letters: %s\n", e.c_str());
}

}  // namespace pt::play_test
