// The Underground guide's commands, file 1117 entry 5 on the first visit: what play does for each with no link
// (docs/re/script-commands/300-399.md, Command 338; 400-499.md, Commands 415 and 416).

#include "script/command_parts.h"

namespace pt::script {

namespace {

// The message bank 415 prints from (400-499.md, Commands 415 and 416).
constexpr std::uint16_t kGuideBank = 636;
// The word slot 415 fills with the player's name.
constexpr std::size_t kGuideNameSlot = 0;

// 338: a raw number, a status sent to linked players; alone it changes nothing that play keeps.
Result<Flow> onLinkStatus(Machine &m) {
	auto n = m.u16();
	return n ? Result<Flow>(Flow::Continue) : std::unexpected(n.error());
}

// 415: a value, a message of bank 636, printed with word slot 0 the player's name; the script waits until it is
// all out, not for a press.
Result<Flow> onGuideMessage(Machine &m) {
	auto index = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!index) {
		return std::unexpected(index.error());
	}
	m.state().buffers[kGuideNameSlot] = Text::PlayerName;
	m.state().message = Message{kGuideBank, *index};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

// 416: closes 415's window.
Result<Flow> onGuideClose(Machine &m) {
	m.state().message.reset();
	m.state().windowOpen = false;
	return Flow::Continue;
}

}  // namespace

void addUndergroundCommands(Commands &c) {
	c.set(Command::LinkStatus, onLinkStatus);
	c.set(Command::GuideMessage, onGuideMessage);
	c.set(Command::GuideClose, onGuideClose);
}

}  // namespace pt::script
