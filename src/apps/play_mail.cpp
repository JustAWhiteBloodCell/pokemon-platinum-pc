// What the mailbox screen does to the game (docs/design/mail.md).

#include "apps/play.h"

#include "sim/mailbox.h"

namespace pt::apps {

namespace {

constexpr const char *kNoBox = "the mailbox screen is not open, or play has no mailbox";

}  // namespace

rom::Result<bool> Game::eraseMail(std::uint8_t record) {
	if (scripts_.screen != script::Screen::Mailbox || !scripts_.mailbox) {
		return std::unexpected(rom::Error{kNoBox});
	}
	return sim::mailbox::toBag(*scripts_.mailbox, record, wild_.bag, itemPockets());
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

}  // namespace pt::apps
