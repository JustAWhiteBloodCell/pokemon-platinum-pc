#pragma once

// Command 738's scratch-card screen's states and input (docs/design/field-menus.md, The scratch cards;
// docs/re/script-commands/700-799.md, Commands 738, 739 and 740): three cards picked from a strip, then each scratched
// with the pen. The game takes touches only; on the PC the mouse is the pen, and the pad moves over the cards and the
// spots, Confirm held rubbing the spot it is on.

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "input/controls.h"
#include "sim/rng.h"
#include "sim/scratch_cards.h"

namespace pt::apps {

inline constexpr std::size_t kScratchCards = 3, kStripCards = 4;

// The screen's pass, in frames; it reads the pen twice a pass, so once a frame here.
inline constexpr std::uint32_t kScratchPass = 2;

// The game's states (menu_scratch_cards.py), its state 5 in parts.
enum class ScratchStage : std::uint8_t {
	FadeIn,
	StripIn,
	Picking,
	Picked,    // the picked card grows and the strip slides out
	CardIn,
	Panel,     // the card's number before it can be scratched
	Scratching,
	Asking,    // whether to give the card up
	Won,
	Lost,      // the film goes for the last kScratchShown frames
	CardOut,
	FadeOut,
	Closed,
};
[[nodiscard]] std::uint32_t scratchFrames(ScratchStage stage);  // how long a timed one lasts; 0 for the others
inline constexpr std::uint32_t kScratchShown = 60;

// The sounds it starts (`likely`, the explainer's reading).
inline constexpr std::uint16_t kScratchSlideSound = 0x54F, kScratchButtonSound = 0x5E4, kScratchPanelSound = 0x551,
							   kScratchRubSound = 0x54E, kScratchSpotSound = 0x5E2, kScratchWonSound = 0x550,
							   kScratchLostSound = 0x5F3;

// A place on the lower screen, in pixels.
struct ScratchPoint {
	std::int32_t x = 0, y = 0;
	bool operator==(const ScratchPoint &) const = default;
};

class ScratchScreen {
public:
	// `seed`: the LCRNG's state as the screen opens; the field does not step until it closes.
	ScratchScreen(const sim::scratch::Items &items, std::uint32_t seed);

	// One frame: `pen` where the mouse is held down on the lower screen, `tapped` when it went down on this frame.
	void step(const input::Actions &pressed, const input::Actions &held, std::optional<ScratchPoint> pen = {},
			  bool tapped = false);

	[[nodiscard]] ScratchStage stage() const { return stage_; }
	[[nodiscard]] std::uint32_t frames() const { return frames_; }  // in the stage
	// The card being picked or played, 0-2; the strip place each was picked from, which gives its colour.
	[[nodiscard]] std::size_t number() const { return number_; }
	[[nodiscard]] const std::array<std::uint8_t, kScratchCards> &picks() const { return picks_; }
	[[nodiscard]] const sim::scratch::Card &card() const { return card_; }
	[[nodiscard]] const sim::scratch::Film &film() const { return film_; }
	// The pad's place: on the strip, on the spots, and on the question's answers (0 gives the card up).
	[[nodiscard]] std::uint8_t stripCursor() const { return stripCursor_; }
	[[nodiscard]] std::uint8_t spotCursor() const { return spotCursor_; }
	[[nodiscard]] std::uint8_t answerCursor() const { return answerCursor_; }
	// The passes of scratching since the second spot counted: the markers' colours turn with them.
	[[nodiscard]] std::uint32_t glow() const { return glowing_ / kScratchPass; }
	// Whether the pad was used last, so that its place is shown.
	[[nodiscard]] bool padUsed() const { return padUsed_; }
	// What the cards have won, and the LCRNG's state after the cards drawn.
	[[nodiscard]] const std::array<sim::scratch::Prize, kScratchCards> &prizes() const { return prizes_; }
	[[nodiscard]] std::uint32_t seed() const { return rng_.state; }
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }

private:
	void to(ScratchStage stage);
	void timed();
	void pick(const input::Actions &pressed, std::optional<ScratchPoint> pen);
	void scratch(const input::Actions &pressed, const input::Actions &held, std::optional<ScratchPoint> pen, bool tapped);
	void rub(ScratchPoint at);
	void ask(const input::Actions &pressed, std::optional<ScratchPoint> pen, bool tapped);
	void drawCard();
	void nextCard();

	sim::scratch::Items items_;
	sim::Lcg rng_;
	ScratchStage stage_ = ScratchStage::FadeIn;
	std::uint32_t frames_ = 0;
	std::size_t number_ = 0;
	std::array<std::uint8_t, kScratchCards> picks_{};
	std::array<sim::scratch::Prize, kScratchCards> prizes_{};
	sim::scratch::Card card_;
	sim::scratch::Film film_;
	std::uint8_t stripCursor_ = 0, spotCursor_ = 4, answerCursor_ = 0;
	std::uint32_t swept_ = 0;  // how far Confirm's rubbing is along the spot
	std::uint32_t glowing_ = 0;
	bool padUsed_ = true;
	bool released_ = true;     // the pen was up since the question closed
	std::vector<std::uint16_t> sounds_;
};

// What the pen touches: a card of the strip; the button under the card, narrower on the last; an answer.
[[nodiscard]] std::optional<std::uint8_t> stripCardAt(ScratchPoint at);
[[nodiscard]] bool onScratchButton(ScratchPoint at, bool last);
[[nodiscard]] std::optional<std::uint8_t> scratchAnswerAt(ScratchPoint at);

}  // namespace pt::apps
