// Chatot's cry, recorded through the microphone (script file 424, which Chatter starts from the party menu): what the
// engine does for each command, with its evidence in docs/re/script-commands/000-099.md, Commands 89 to 92, and
// 600-699.md, Commands 652 to 654.

#include <algorithm>
#include <format>

#include "script/command_parts.h"

namespace pt::script {

namespace {

// 652: a party slot (a value). The member's picture shows in the window 520 opens and 521 closes, and its species is
// marked seen; the script goes on kFrames later (the game's picture load).
Result<Flow> onShowMember(Machine &m) {
	constexpr std::uint16_t kFrames = 8;
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!slot) {
		return std::unexpected(slot.error());
	}
	const auto member = m.input().memberNote ? m.input().memberNote(*slot) : std::nullopt;
	if (*slot >= kNoPictureSlot || !member || member->species == 0 || member->species > kLastSpecies || member->gender > kLastPictureGender) {
		return fail(std::format("652: no party member in slot {} to show", *slot));
	}
	m.state().picture = SpeciesPicture{member->species, member->gender, 0, static_cast<std::uint8_t>(*slot)};
	m.state().seenSpecies.push_back(member->species);
	m.context().until = Until::Frames;
	m.context().wait = kFrames - 1;
	return Flow::Yield;
}

// 653 (no operands): the picture's Pokémon starts its movement, and the script goes on at the next frame.
Result<Flow> onMovePicture(Machine &m) {
	if (!m.state().picture) {
		return fail("653 moves a picture's Pokémon, and no picture is open");
	}
	m.state().picture->moving = kPictureMoveFrames;
	return Flow::Yield;
}

// 654: a variable, not read or written here; the script goes on when the movement is over, or kStillFrames later when
// it was before.
Result<Flow> onWaitPicture(Machine &m) {
	constexpr std::uint16_t kStillFrames = 4;
	auto unused = m.u16().and_then([&](std::uint16_t o) { return variable(m.state(), o); });
	if (!unused) {
		return fail(std::format("654: {}", unused.error().message));
	}
	if (m.state().picture && m.state().picture->moving > 0) {
		m.context().until = Until::Picture;
	} else {
		m.context().until = Until::Frames;
		m.context().wait = kStillFrames - 1;
	}
	return Flow::Yield;
}

// 90: a variable, 1 when the microphone starts, 0 when there is none or it is on already.
Result<std::uint16_t> onStartMicrophone(Machine &m) {
	const bool starts = m.input().microphone && !m.state().microphoneOn;
	m.state().microphoneOn = m.state().microphoneOn || starts;
	return std::uint16_t{starts};
}

// 91 (no operands): the microphone stops.
Result<Flow> onStopMicrophone(Machine &m) {
	m.state().microphoneOn = false;
	return Flow::Yield;
}

// 92 (no operands): what the microphone heard becomes the recorded cry, in the save from the step's end.
Result<Flow> onKeepRecording(Machine &m) {
	m.state().chatter = packChatter(m.input().heard);
	return Flow::Yield;
}

}  // namespace

std::vector<std::uint8_t> packChatter(std::span<const std::int8_t> heard) {
	constexpr int kStep = 16, kMiddle = 8, kHighHalf = 4;
	std::vector<std::uint8_t> packed(kChatterBytes, kMiddle | kMiddle << kHighHalf);
	for (std::size_t i = 0; i < std::min(heard.size(), 2 * kChatterBytes); ++i) {
		const int code = heard[i] / kStep + kMiddle;
		std::uint8_t &b = packed[i / 2];
		b = static_cast<std::uint8_t>(i % 2 == 0 ? (b & 0xF0) | code : (b & 0x0F) | code << kHighHalf);
	}
	return packed;
}

void stepPicture(ScriptState &s) {
	if (s.picture && s.picture->moving > 0) {
		--s.picture->moving;
	}
}

void addChatotCommands(Commands &c) {
	// 89: a variable, 1 when the save has a recorded cry, else 0.
	c.set(Command::HasRecordedCry, given(Command::HasRecordedCry, [](Machine &m) -> Result<std::uint16_t> {
			  return std::uint16_t{!m.state().chatter.empty()};
		  }));
	c.set(Command::StartMicrophone, given(Command::StartMicrophone, onStartMicrophone));
	c.set(Command::StopMicrophone, onStopMicrophone);
	c.set(Command::KeepRecording, onKeepRecording);
	c.set(Command::ShowMember, onShowMember);
	c.set(Command::MovePicture, onMovePicture);
	c.set(Command::WaitPicture, onWaitPicture);
}

}  // namespace pt::script
