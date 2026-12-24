// The link desks' commands with no link: what play answers where the game would search for other players or read
// a Nintendo Wi-Fi Connection profile, which play never has (game-scripts.md, The link desks with no link).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <format>

#include "script/command_parts.h"

namespace pt::script {

namespace {

// 569's answer when the player backs out of the Colosseum rules (game-scripts.md, The link desks with no link).
constexpr std::uint16_t kRulesBackedOut = 2;
// 242's and 243's answer when the search ends with no other player (the same).
constexpr std::uint16_t kSearchCancelled = 1;
// 675's answer with no Wi-Fi profile saved (the same).
constexpr std::uint16_t kNoProfile = 0;
// The Union Room's people who stand for linked players, which 322 hides with nobody linked (300-399.md, Command 322).
constexpr std::uint16_t kFirstLinkedPerson = 11, kLastLinkedPerson = 50;
// 312's line with nobody in the Union Room (300-399.md, Command 312).
constexpr std::uint16_t kNobodyLine = 166;

// Each operand read, as the game reads it, and `answer` put in the last, a variable.
template <std::size_t kValues> Commands::Meaning answers(Command command, std::uint16_t answer) {
	return [command, answer](Machine &m) -> Result<Flow> {
		for (std::size_t operand = 0; operand < kValues; ++operand) {
			if (auto v = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); }); !v) {
				return std::unexpected(v.error());
			}
		}
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		if (auto set = setVariable(m.state(), *out, answer); !set) {
			return fail(std::format("{}: {}", command, set.error().message));
		}
		return Flow::Continue;
	};
}

// 759 (the same): a value; with no Wi-Fi profile it does nothing.
Result<Flow> onWifiFeature(Machine &m) {
	auto v = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	return v ? Result<Flow>(Flow::Continue) : std::unexpected(v.error());
}

// 179 (the same): a variable. With no profile the game opens the Wi-Fi menu and, when the player backs out, leaves
// the variable as it was (tools/harness/script_wifi_menu.py); play opens no menu and goes on at once.
Result<Flow> onWifiMenu(Machine &m) {
	auto out = m.u16();
	return out ? Result<Flow>(Flow::Continue) : std::unexpected(out.error());
}

// 178 (the same): a value, then a variable, which gets 0 with no Wi-Fi profile; the script goes on in the next frame
// (tools/harness/script_story_screens.py).
Result<Flow> onWifiTerminal(Machine &m) {
	auto n = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	auto out = n ? m.u16() : std::unexpected(n.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	auto set = setVariable(m.state(), *out, kNoProfile);
	return set ? Result<Flow>(Flow::Yield) : std::unexpected(set.error());
}

// 322 (300-399.md, Command 322): with nobody linked, the people with ids 11 to 50 are hidden.
Result<Flow> onUnionPeople(Machine &m) {
	auto &asked = m.state().peopleShown;
	for (std::uint16_t id = kFirstLinkedPerson; id <= kLastLinkedPerson; ++id) {
		if (asked.size() >= kPeopleShown) {
			return fail(std::format("322: at most {} people are shown or hidden at once", kPeopleShown));
		}
		asked.push_back(PersonShown{id, false});
	}
	return Flow::Continue;
}

// 312 (300-399.md, Command 312): a variable, which gets the line that nobody is there.
Result<Flow> onUnionLine(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto set = setVariable(m.state(), *out, kNobodyLine);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

}  // namespace

void addLinkCommands(Commands &c) {
	c.set(Command::LinkLead, answers<3>(Command::LinkLead, kSearchCancelled));
	c.set(Command::LinkJoin, answers<3>(Command::LinkJoin, kSearchCancelled));
	c.set(Command::ColosseumRules, answers<0>(Command::ColosseumRules, kRulesBackedOut));
	c.set(Command::WifiProfile, answers<0>(Command::WifiProfile, kNoProfile));
	c.set(Command::WifiFeature, onWifiFeature);
	c.set(Command::WifiMenu, onWifiMenu);
	c.set(Command::WifiTerminal, onWifiTerminal);
	// 163 (game-scripts.md, The link desks with no link): the Wi-Fi club, which needs Wi-Fi friends; play goes on at
	// once, to the 161 and the fade in after it.
	c.set(Command::WifiClub, [](Machine &) -> Result<Flow> { return Flow::Continue; });
	// 339 (the same): the warp to the Union Room, which play does not enter (O216); the desk's script goes on.
	c.set(Command::UnionRoom, [](Machine &) -> Result<Flow> { return Flow::Continue; });
	c.set(Command::UnionPeople, onUnionPeople);
	c.set(Command::UnionLine, onUnionLine);
	// 314 and 315 (300-399.md, Commands 314 and 315): the talk with the desk person starts and ends; with nobody
	// linked nothing changes that play keeps.
	c.set(Command::UnionTalkStart, [](Machine &) -> Result<Flow> { return Flow::Continue; });
	c.set(Command::UnionTalkEnd, [](Machine &) -> Result<Flow> { return Flow::Continue; });
}

}  // namespace pt::script
