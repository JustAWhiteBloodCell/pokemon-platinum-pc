#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/play_message.h"
#include "formats/text.h"
#include "input/controls.h"
#include "render/types.h"

// Command 763's Spear Pillar scene (docs/design/field-menus.md, The Spear Pillar scene; script-commands/700-799.md,
// Command 763): its start. The field fades to black, the scene fades in, and bank 234's entries 14 and 16 print in the
// field's message box, waiting for A or B at each page. What follows them in the game (about 10,000 more frames) is not
// made: the scene ends kRunning frames after entry 16, and its 3D view is black (O245). Play does not serve it yet.
namespace pt::apps {

// The messages made, in order (`confirmed`: the scene's print routine logged in tools/harness/menu_legend_scene.py; the
// game prints 18-26 after them, not made).
inline constexpr std::uint16_t kLegendBank = 234;
inline constexpr std::array<std::uint16_t, 2> kLegendEntries{14, 16};
inline constexpr std::size_t kLegendMessages = kLegendEntries.size();

// The timeline in frames from 763 (script-commands/700-799.md, Command 763; master brightness and the display
// registers traced every frame): the field darkens to black by kFieldDark; the scene is black until kSceneFrom (14
// of 16 from frame 26, drawn as 16) and lit by kSceneLit; the first message starts at kFirstMessage; a message's box stays kAfterMessage frames after its
// last key, then the next starts; the game's first cry comes kRunning frames after the last one's box, where this
// scene ends.
inline constexpr std::uint32_t kFieldDark = 10, kSceneFrom = 51, kSceneLit = 73, kFirstMessage = 193,
							   kAfterMessage = 24, kRunning = 1215;
inline constexpr std::uint8_t kLegendBlack = 16;  // the darkest brightness step, as the DS counts it

enum class LegendPhase : std::uint8_t { Opening, Messages, Running, Ended };

struct LegendSetup {
	std::array<formats::Message, kLegendMessages> messages;
	std::uint8_t letterFrames = 1;
};

class LegendScene {
public:
	explicit LegendScene(LegendSetup setup);
	// One frame: the timeline moves on; while a message is out, Confirm or Cancel takes the next.
	void step(const input::Actions &pressed, const input::Actions &held);

	[[nodiscard]] LegendPhase phase() const { return phase_; }
	// Frames since 763 opened the scene; and since the phase began.
	[[nodiscard]] std::uint32_t frame() const { return frame_; }
	[[nodiscard]] std::uint32_t phaseFrame() const { return phaseFrame_; }
	// The message printing, its index in kLegendEntries; valid in Messages.
	[[nodiscard]] std::size_t message() const { return message_; }
	[[nodiscard]] const formats::Message &shown() const { return setup_.messages[message_]; }
	[[nodiscard]] const MessageBox &box() const { return box_; }
	// A printed page waits for a key; after a message's last key it does not.
	[[nodiscard]] bool waiting() const { return phase_ == LegendPhase::Messages && !after_ && box_.printed(); }
	// The field's darkness while it fades out, 0 to kLegendBlack; past kFieldDark the scene covers it.
	[[nodiscard]] std::uint8_t fieldDarkness() const;
	// The scene's darkness, 0 lit to kLegendBlack black.
	[[nodiscard]] std::uint8_t sceneDarkness() const;
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }

private:
	void startMessage(std::size_t n);
	void stepMessage(const input::Actions &pressed, const input::Actions &held);
	void to(LegendPhase p);

	LegendSetup setup_;
	LegendPhase phase_ = LegendPhase::Opening;
	std::optional<std::uint32_t> after_;  // frames since the message's last key
	std::uint32_t frame_ = 0, phaseFrame_ = 0;
	std::size_t message_ = 0;
	MessageBox box_;
	std::vector<std::uint16_t> sounds_;
};

// The top screen: before kFieldDark, black at the field's darkness over the field; then black (the scene's view, not
// drawn yet), with the message box while a message is out.
[[nodiscard]] render::Picture legendPicture(const LegendScene &scene, const formats::Font &font, const MessageArt &text);

}  // namespace pt::apps
