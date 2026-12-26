// The mailbox's rules (docs/design/mail.md) and its part of the saved script state, on synthetic letters.
#include <algorithm>
#include <cstdio>
#include <vector>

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
	state();
	list();
	if (failures > 0) {
		std::fprintf(stderr, "mailbox_test: %d checks failed\n", failures);
	}
	return failures > 0 ? 1 : 0;
}
