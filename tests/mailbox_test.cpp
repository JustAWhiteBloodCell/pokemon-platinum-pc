// The mailbox's rules (docs/design/mail.md) and its part of the saved script state, on synthetic letters.
#include <algorithm>
#include <cstdio>
#include <vector>

#include "apps/mail_writer.h"
#include "apps/mailbox_view.h"
#include "formats/mail.h"
#include "rom_fixture.h"
#include "script/state.h"
#include "sim/mailbox.h"

using namespace pt;
using test::failures;

namespace {

namespace mailbox = sim::mailbox;

constexpr std::uint8_t kKind = 5;
constexpr std::uint16_t kPaper = 142, kPotion = 17;

formats::MailRecord letter(std::uint8_t kind = kKind) {
	formats::MailRecord r = mailbox::emptyRecord();
	r[4] = 1;
	r[formats::mailKindAt] = kind;
	const auto put = [&](std::size_t at, std::uint16_t v) {
		r[at] = static_cast<std::uint8_t>(v & 0xFF);
		r[at + 1] = static_cast<std::uint8_t>(v >> 8);
	};
	put(8, 0x12B);
	put(10, 0x12C);
	put(0x18, 2 << 12 | 25);
	put(0x20, 1);
	put(0x22, 3);
	put(0x24, 1107);
	return r;
}

void read() {
	const auto mail = formats::mailOf(letter());
	PT_CHECK((mail && mail->kind == kKind && mail->gender == 1 && mail->name == std::vector<std::uint16_t>{0x12B, 0x12C}));
	PT_CHECK((mail && mail->icons[0] == formats::MailIcon{25, 2} && !mail->icons[1] && !mail->icons[2]));
	PT_CHECK((mail && mail->phrases[0] == formats::MailPhrase{1, 3, {1107, formats::kNoMailWord}}));
	PT_CHECK((mail && mail->phrases[1] == formats::MailPhrase{}));
	PT_CHECK(!formats::mailOf(mailbox::emptyRecord()) && !formats::mailOf(letter(formats::mailKinds)));
	// A name without an end mark stops at its eight letters.
	formats::MailRecord full = letter();
	std::fill(full.begin() + 8, full.begin() + 0x18, std::uint8_t{1});
	PT_CHECK(formats::mailOf(full)->name.size() == 8);
}

void boxes() {
	formats::Mailbox saved{};
	saved[3] = letter();
	const formats::Mailbox box = mailbox::startBox(saved);  // the zeros are no letters
	PT_CHECK((mailbox::filled(box) == std::vector<std::uint8_t>{3} && box[0] == mailbox::emptyRecord() && box[3] == letter()));
	PT_CHECK(mailbox::filled(mailbox::emptyBox()).empty());
}

void toBag() {
	std::vector<std::uint8_t> pockets(200, static_cast<std::uint8_t>(formats::Pocket::items));
	for (std::uint16_t item = mailbox::kFirstPaper; item < mailbox::kFirstPaper + formats::mailKinds; ++item) {
		pockets[item] = static_cast<std::uint8_t>(formats::Pocket::mail);
	}
	formats::Mailbox box = mailbox::emptyBox();
	box[1] = letter();
	box[2] = letter();
	sim::bag::Bag bag{};
	const auto kept = mailbox::toBag(box, 1, bag, pockets);
	PT_CHECK(kept == true && box[1] == mailbox::emptyRecord() && box[2] == letter());
	PT_CHECK(sim::bag::take(bag, pockets, kPaper, 1).has_value());
	const sim::bag::Bag before = bag;
	PT_CHECK(!mailbox::toBag(box, 1, bag, pockets) && !mailbox::toBag(box, box.size(), bag, pockets) && bag == before);
	// Every slot of the pocket taken by another paper: the letter goes, its paper with it.
	for (std::uint16_t item = mailbox::kFirstPaper; item < mailbox::kFirstPaper + formats::mailKinds; ++item) {
		while (sim::bag::room(bag, pockets, item, 1).value_or(false)) {
			PT_CHECK(sim::bag::add(bag, pockets, item, 1).has_value());
		}
	}
	const sim::bag::Bag full = bag;
	PT_CHECK(mailbox::toBag(box, 2, bag, pockets) == false && bag == full && mailbox::filled(box).empty());
	// Two, for a letter stopped after the switch.
	box[0] = letter();
	bag = {};
	PT_CHECK(mailbox::toBag(box, 0, bag, pockets, 2) == true && bag[static_cast<std::size_t>(formats::Pocket::mail)][0].count == 2);
}

void give() {
	std::vector<sim::battle::Battler> party(3);
	party[0].personality = 7;
	party[1].personality = 8;
	party[1].item = kPotion;
	party[2].egg = true;
	formats::Mailbox box = mailbox::emptyBox();
	box[4] = letter();
	std::vector<formats::HeldMail> letters{{7, letter(0)}};  // one it held before
	for (const std::size_t refused : {1U, 2U, 3U}) {
		PT_CHECK(!mailbox::give(box, 4, party, refused, letters));
	}
	PT_CHECK(!mailbox::give(box, 5, party, 0, letters) && box[4] == letter() && party[0].item == 0 && letters.size() == 1);
	PT_CHECK(mailbox::give(box, 4, party, 0, letters).has_value());
	PT_CHECK((party[0].item == kPaper && letters == std::vector<formats::HeldMail>{{7, letter()}} && mailbox::filled(box).empty()));
	PT_CHECK(mailbox::heldRecord(letters[0], kPaper) == letter() &&
			 mailbox::heldRecord(letters[0], kPotion) == mailbox::emptyRecord());
	// Taken: no letter, whatever paper comes next. A Pokémon that left the party takes its note with it.
	mailbox::letterGone(letters, party, 0);
	PT_CHECK(letters.size() == 1 && mailbox::heldRecord(letters[0], kPaper) == mailbox::emptyRecord());
	letters.push_back({99, letter()});
	mailbox::letterGone(letters, party, 1);
	PT_CHECK(letters.size() == 2 && letters[0].personality == 7 && letters[1].personality == 8);
	mailbox::letterGone(letters, party, party.size());
	PT_CHECK(letters.size() == 2);
}

void written() {
	formats::Mail mail{.kind = 3, .gender = 1, .name = {0x12B, 0x12C}};
	mail.icons = {formats::MailIcon{539, 0}, formats::MailIcon{486, 0, 1}, formats::MailIcon{26, 2, 2}};
	mail.phrases[1] = {3, 7, {1155, formats::kNoMailWord}};
	const formats::MailRecord r = formats::recordOf(mail, 0x89ABCDEF);
	PT_CHECK(formats::mailOf(r) == mail && r[0] == 0xEF && r[3] == 0x89 && r[5] == 2 && r[6] == 12);
	// The forms, five bits each (docs/design/mail.md, A letter's bytes); an unused phrase's sentence is 0.
	PT_CHECK(r[0x1E] == 0x20 && r[0x1F] == 0x08 && r[0x20] == 0xFF && r[0x22] == 0 && r[0x2A] == 7);
	// A name of eight letters has no room for its end mark: seven are kept.
	mail.name.assign(8, 0x130);
	PT_CHECK(formats::mailOf(formats::recordOf(mail, 0))->name.size() == 7);
}

void icons() {
	std::vector<std::uint8_t> rows(540, 0);
	rows[494] = 1;	// the egg's
	const auto icon = [&](std::uint16_t species, std::uint8_t form, bool egg = false) {
		sim::battle::Battler b;
		b.species = species;
		b.form = form;
		b.egg = egg;
		return apps::mailIconOf(b, rows);
	};
	using formats::MailIcon;
	// As the game's letters have them.
	PT_CHECK((icon(387, 0) == MailIcon{394, 0} && icon(387, 0, true) == MailIcon{501, 1} && icon(201, 5) == MailIcon{511, 0}));
	PT_CHECK((icon(386, 1) == MailIcon{503, 0} && icon(386, 3) == MailIcon{505, 0} && icon(412, 0) == MailIcon{419, 0}));
	PT_CHECK((icon(412, 2) == MailIcon{535, 0} && icon(413, 1) == MailIcon{536, 0} && icon(422, 1) == MailIcon{538, 0}));
	PT_CHECK((icon(423, 1) == MailIcon{539, 0} && icon(479, 5) == MailIcon{486, 0, 5} && icon(487, 1) == MailIcon{494, 0, 1}));
	PT_CHECK((icon(492, 1) == MailIcon{499, 0, 1} && icon(386, 9) == MailIcon{393, 0}));
	std::vector<sim::battle::Battler> party(4);
	const auto last = apps::mailIconsFrom(party, 3, rows), second = apps::mailIconsFrom(party, 1, rows);
	PT_CHECK(last[0] && !last[1] && !last[2] && second[2]);
}

void taken() {
	std::vector<sim::battle::Battler> party(2);
	party[0].personality = 7;
	party[1].personality = 8;
	party[1].item = kPotion;
	std::vector<formats::HeldMail> letters;
	PT_CHECK(!mailbox::letterOf(letters, party[1]));
	party[0].item = kPaper;	 // a paper without words
	PT_CHECK(mailbox::letterOf(letters, party[0]) && (*mailbox::letterOf(letters, party[0]))[formats::mailKindAt] == kKind);
	mailbox::hold(letters, party, 0, letter());
	PT_CHECK(mailbox::letterOf(letters, party[0]) == letter());
	formats::Mailbox box;
	box.fill(letter(0));
	PT_CHECK(mailbox::toBox(box, party, 0, letters) == false && party[0].item == kPaper);
	box[6] = mailbox::emptyRecord();
	PT_CHECK(!mailbox::toBox(box, party, 1, letters) && !mailbox::toBox(box, party, 2, letters));
	PT_CHECK(mailbox::toBox(box, party, 0, letters) == true && box[6] == letter() && party[0].item == 0);
	PT_CHECK(!mailbox::letterOf(letters, party[0]));
	// A save's party: its letters, not what lies under another item.
	std::vector<formats::PartyMember> saved(2);
	for (std::size_t n = 0; n < saved.size(); ++n) {
		saved[n].personality = static_cast<std::uint32_t>(n);
		std::ranges::copy(letter(), saved[n].battle.begin() + formats::kHeldMailAt);
	}
	saved[1].section(0)[2] = kPaper;
	PT_CHECK((mailbox::startLetters(saved) == std::vector<formats::HeldMail>{{1, letter()}}));
}

void plates() {
	PT_CHECK((apps::writerPlateAt({30, 30}) == 0U && apps::writerPlateAt({230, 135}) == 2U && !apps::writerPlateAt({30, 58})));
	PT_CHECK((apps::writerPlateAt({30, 170}) == apps::kCancelPlate && apps::writerPlateAt({200, 170}) == apps::kConfirmPlate));
	PT_CHECK((!apps::writerPlateAt({128, 170}) && !apps::writerPlateAt({30, 190})));
}

void state() {
	script::ScriptState s;
	PT_CHECK(script::load(script::save(s)).has_value());
	s.mailbox = mailbox::emptyBox();
	(*s.mailbox)[19] = letter();
	s.letters = {{0x89ABCDEF, letter(11)}};
	const auto bytes = script::save(s);
	const auto back = script::load(bytes);
	PT_CHECK(back && back->mailbox == s.mailbox && back->letters == s.letters);
	s.letters.assign(formats::kMostHeldMails + 1, {1, letter()});
	PT_CHECK(!script::load(script::save(s)));
	s.letters = {{1, letter(formats::mailKinds)}};
	PT_CHECK(!script::load(script::save(s)));
	s.letters = {{1, mailbox::emptyRecord()}};  // a letter that is gone
	PT_CHECK(script::load(script::save(s)).has_value());
	for (const std::size_t cut : {bytes.size() / 2, bytes.size() - 1}) {
		PT_CHECK(!script::load(std::span(bytes).first(cut)));
	}
}

void list() {
	// Ten rows: the list scrolls with two rows left under the cursor, or over it on the way back.
	constexpr std::size_t kRows = 10;
	std::size_t top = 0;
	std::vector<std::size_t> down, up;
	for (std::size_t c = 0; c < kRows; ++c) {
		down.push_back(top = apps::mailboxTop(top, c, kRows));
	}
	for (std::size_t c = kRows; c-- > 0;) {
		up.push_back(top = apps::mailboxTop(top, c, kRows));
	}
	PT_CHECK((down == std::vector<std::size_t>{0, 0, 0, 0, 0, 1, 2, 3, 3, 3}));
	PT_CHECK((up == std::vector<std::size_t>{3, 3, 3, 3, 3, 2, 1, 0, 0, 0}));
	PT_CHECK(apps::mailboxTop(5, 0, 3) == 0);
	PT_CHECK((apps::mailboxRowAt({160, 15}, 3, kRows) == 3U && apps::mailboxRowAt({160, 132}, 3, kRows) == 9U));
	PT_CHECK((!apps::mailboxRowAt({160, 134}, 0, kRows) && !apps::mailboxRowAt({100, 15}, 0, kRows)));
	PT_CHECK((!apps::mailboxRowAt({160, 40}, 0, 1) && apps::mailMenuRowAt({20, 60}) == 3U && !apps::mailMenuRowAt({130, 20})));
}

}  // namespace

int main() {
	read();
	boxes();
	toBag();
	give();
	written();
	icons();
	taken();
	plates();
	state();
	list();
	if (failures > 0) {
		std::fprintf(stderr, "mailbox_test: %d checks failed\n", failures);
	}
	return failures > 0 ? 1 : 0;
}
