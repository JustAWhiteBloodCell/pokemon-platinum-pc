#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "formats/g2d.h"
#include "assets/zone.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/renderer.h"

// The starter screen command 180 opens (docs/design/starter-screen.md): the case opens, three balls, the choice, and
// the YES/NO that takes it. The logic steps every DS frame and acts on the game's ticks, every other frame.
namespace pt::apps {

// The screen's messages, bank 360: the first line, "choose", and the question for each ball (starter-screen.md).
inline constexpr std::uint16_t kStarterBank = 360, kStarterIntro = 0, kStarterChoose = 7, kStarterAsk = 1;
// Sounds: a cursor move and A, and the case opening.
inline constexpr std::uint16_t kStarterMoveSound = 1500, kCaseOpenSound = 1738;

// What the logic needs of the messages: each one's pages, and whether it waits for A after its last.
struct StarterText {
	std::array<std::uint16_t, 8> pages{1, 1, 1, 1, 1, 1, 1, 1};
	std::array<bool, 8> waitsAtEnd{};
};

// From the ROM's messages.
[[nodiscard]] rom::Result<StarterText> readStarterText(const fs::Tree &tree);

enum class StarterStage : std::uint8_t {
	Opening,   // before the game's first tick, and its fade in
	Wait,      // the case shut (37 ticks)
	Case,      // the case opens (41 ticks)
	Camera,    // the camera moves in (7 ticks), then 7 ticks still
	Intro,     // message 0, then message 7
	Choose,    // Left, Right and A
	Zoom,      // the chosen Pokémon comes forward (7 ticks), its cry, 3 ticks
	Ask,       // the question with YES/NO
	ZoomBack,  // NO: 4 ticks back to the choice
	Closing,   // YES: the fade out
	Done,      // the pick is made: the caller hands it to the scripts
};

struct StarterScreen {
	std::uint32_t frame = 0;  // DS frames since 180 opened it
	StarterStage stage = StarterStage::Opening;
	std::uint32_t ticks = 0;  // in this stage
	std::uint8_t cursor = 0;  // the ball: 0-2
	std::uint8_t ballFrame = 0;  // the cursor's ball's animation, looping
	std::uint16_t hand = 0;      // the hand's bob, in 65536ths of a turn
	std::uint8_t caseFrame = 0;  // the case's opening, 0-40
	std::uint8_t camera = 0;     // of the camera's 7 steps in
	std::optional<std::uint16_t> message;  // of bank 360
	std::uint16_t page = 0;
	bool yesNo = false;
	std::uint8_t yesNoCursor = 0;  // 0 YES
	std::uint8_t fade = 16;        // black over the screen, 0-16
	input::Actions kept;                // presses since the last tick
	std::vector<std::uint16_t> sounds;  // started on this frame
	std::optional<std::uint16_t> cry;   // the species whose cry starts on this frame
	bool operator==(const StarterScreen &) const = default;
};

// One DS frame with the keys pressed since the last frame. Presses between ticks are kept for the next tick.
void stepStarter(StarterScreen &screen, input::Actions pressed, const StarterText &text);

// The camera at the screen's state, and the point it looks at (starter-screen.md, Layout).
[[nodiscard]] assets::FieldCamera starterCamera(const StarterScreen &screen, std::array<float, 3> &target);

// Where the hand over each ball is centred before its bob, which is 8 times the bob's sine, rounded down.
inline constexpr std::array<std::array<std::int32_t, 2>, 3> kStarterHandAt{{{78, 55}, {130, 82}, {172, 50}}};
// The YES/NO menu's picture's top left: its window 5 tiles wide at tile (23, 12) (starter-screen.md, Layout).
inline constexpr std::array<std::int32_t, 2> kStarterYesNoAt{176, 88};
inline constexpr std::uint32_t kStarterYesNoColumns = 5;
// The message window: 23 tiles wide from tile column 4.
inline constexpr MessageWindow kStarterWindow{4, 23};

// The models, the messages and the menu art, read once; draws the screen's picture.
class StarterDrawing {
	// A key only the class can make: its factory constructs through make_unique, which needs a public constructor.
	struct Made {
		explicit Made() = default;
	};

public:
	StarterDrawing(Made, render::Renderer &renderer) : renderer_(renderer) {}
	[[nodiscard]] static rom::Result<std::unique_ptr<StarterDrawing>> create(render::Renderer &renderer,
																		   const fs::Tree &tree, cache::Store *store);
	const StarterText &text() const { return text_; }
	[[nodiscard]] rom::Result<render::Scene> scene(const StarterScreen &screen, float aspect);
	// Textures the last picture drew may go once the picture after it ended.
	void pictureEnded();

private:
	// A model's batches in the drawing's vertices and indices, which hold every model whole.
	struct Model {
		struct Part {
			std::uint32_t first = 0, count = 0, group = 0;
			std::shared_ptr<const render::Texture> texture;
			bool blend = false;
		};
		std::vector<Part> parts;
		std::uint32_t lastGroup = 0;
	};
	// The scene's vertices placed at `at`, scaled and, if `turned`, half a turn about y, into the drawing's; its
	// images as textures.
	rom::Result<Model> upload(const assets::ZoneScene &scene, std::array<float, 3> at, std::array<float, 3> scale,
							  bool turned);
	// The model's parts of `group`, or of its last group past it, into this picture.
	void add(const Model &model, std::uint32_t group);
	rom::Result<void> drawOverlay(const StarterScreen &screen, render::Scene &scene);

	render::Renderer &renderer_;
	Model shut_, open_, surface_;
	std::array<Model, 3> balls_;
	std::vector<formats::Message> messages_;
	formats::Font font_;
	MessageArt art_;
	MenuArt menu_;
	std::vector<std::uint16_t> yes_, no_;
	formats::g2d::Tiles handTiles_;
	formats::g2d::Palettes handColors_;
	formats::g2d::Cells handCells_;
	StarterText text_;
	StarterScreen drawn_;  // the screen the overlay shows
	std::shared_ptr<const render::Texture> overlay_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
	std::vector<render::Vertex> vertices_;  // every model's, then the overlay's quad
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
	bool overlayDrawn_ = false;
};

}  // namespace pt::apps
