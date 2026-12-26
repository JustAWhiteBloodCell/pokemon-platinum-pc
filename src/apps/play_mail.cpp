// What the mailbox screen does to the game (docs/design/mail.md).

#include "apps/play.h"

#include "sim/mailbox.h"

namespace pt::apps {

namespace {

// A letter written adds to both (tools/harness/mail_letter.py).
constexpr std::size_t kLettersRecord = 0x2D, kLetterScore = 2;

constexpr const char *kNoBox = "the mailbox screen is not open, or play has no mailbox";

}  // namespace

rom::Result<bool> Game::eraseMail(std::uint8_t record, std::uint8_t papers) {
	if (scripts_.screen != script::Screen::Mailbox || !scripts_.mailbox) {
		return std::unexpected(rom::Error{kNoBox});
	}
	return sim::mailbox::toBag(*scripts_.mailbox, record, wild_.bag, itemPockets(), papers);
}

rom::Result<void> Game::giveMail(std::uint8_t record, std::uint8_t member) {
	if (scripts_.screen != script::Screen::Mailbox || !scripts_.mailbox) {
		return std::unexpected(rom::Error{kNoBox});
	}
	return sim::mailbox::give(*scripts_.mailbox, record, wild_.party, member, scripts_.letters);
}

rom::Result<void> Game::closeMailbox() {
	if (scripts_.screen != script::Screen::Mailbox) {
		return std::unexpected(rom::Error{kNoBox});
	}
	scripts_.screen.reset();
	return {};
}

rom::Result<void> Game::writeMail(const WrittenMail &written) {
	const std::uint16_t paper = sim::mailbox::paperOf(written.mail.kind);
	sim::bag::Bag bag = wild_.bag;
	if (written.record) {
		// The paper goes by the bag, as giveItem takes it from there.
		const std::size_t record = *written.record;
		if (!scripts_.mailbox || record >= scripts_.mailbox->size() ||
			(*scripts_.mailbox)[record][formats::mailKindAt] != written.mail.kind) {
			return std::unexpected(rom::Error{"a letter is written on a paper that the mailbox does not have"});
		}
		if (auto added = sim::bag::add(wild_.bag, itemPockets(), paper, 1); !added) {
			return std::unexpected(rom::Error{"a letter on a paper from the mailbox: " + added.error().message});
		}
	}
	if (auto given = giveItem(written.member, paper); !given) {
		wild_.bag = std::move(bag);
		return given;
	}
	if (written.record) {
		(*scripts_.mailbox)[*written.record] = sim::mailbox::emptyRecord();
	}
	sim::mailbox::hold(scripts_.letters, wild_.party, written.member, formats::recordOf(written.mail, wild_.trainerId));
	if (auto counted = countRecord(scripts_, kLettersRecord); !counted) {
		return counted;
	}
	return addScore(scripts_, kLetterScore);
}

rom::Result<void> Game::sendMail(std::uint8_t member) {
	if (!scripts_.mailbox) {
		return std::unexpected(rom::Error{"play has no mailbox"});
	}
	const auto sent = sim::mailbox::toBox(*scripts_.mailbox, wild_.party, member, scripts_.letters);
	if (!sent) {
		return std::unexpected(sent.error());
	}
	return *sent ? rom::Result<void>{} : std::unexpected(rom::Error{"TAKE: the mailbox is full"});
}

}  // namespace pt::apps
