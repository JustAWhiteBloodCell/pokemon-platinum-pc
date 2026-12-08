#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/game_audio.h"
#include "apps/field_menu.h"
#include "apps/naming_screen.h"
#include "apps/play.h"
#include "formats/g2d.h"
#include "formats/model_texture.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"

// Rowan's talk between NEW GAME and the bedroom (docs/design/intro.md, docs/re/intro.md): the game's lines, menus and
// pictures on the top screen, its order of steps, and the naming screen for each name.
namespace pt::apps {

inline constexpr const char *kIntroArchive = "demo/intro/intro.narc";
// The talk's lines and menu words: bank 389 (intro.md, Talk).
inline constexpr std::uint16_t kTalkBank = 389;

// Who stands on the top screen.
enum class Figure : std::uint8_t { None, Rowan, Boy, Girl, Rival, Both };

// What the talk does at each step: say a line, or wait in a menu or a choice. The order is the game's (intro.md, Talk).
struct TalkOp {
	enum class Kind : std::uint8_t {
		Show,         // `figure` stands from now on
		Say,          // line `entry`, +1 for the girl when `byGender`
		InfoMenu,     // control info, adventure info or none
		Ball,         // the game's touch of the Poké Ball: Confirm here; its Pokémon comes out
		Leave,        // the ball's Pokémon fades out
		Gender,       // the boy or the girl, Left and Right; Show the chosen one after
		YesNo,        // NO goes to `back`
		NamePlayer,   // the naming screen for the player
		RivalMenu,    // a new name, or one of four given names
		Done,
	};
	Kind kind = Kind::Say;
	std::uint16_t entry = 0;
	Figure figure = Figure::None;
	bool byGender = false;
	std::uint8_t back = 0;  // YesNo: the step NO goes to
	bool clearName = false; // YesNo: NO clears the player's name
	// Show after the first: frames held between the old figure's fade out and the new one's fade in, and after the
	// fade in before what follows (intro.md, Figure changes).
	std::uint8_t before = 0, after = 0;
};

[[nodiscard]] std::span<const TalkOp> talkOps();

struct IntroTalk {
	std::uint8_t at = 0;              // the step in talkOps()
	std::uint16_t page = 0;           // of the line said
	std::size_t letters = 0;          // of the page printed so far (lettersOf)
	std::uint8_t tick = 0;            // frames since the last letter
	bool held = false;                // Confirm was held the frame before
	// Frames since Rowan first came in, while the screen fades in from black; no line shows meanwhile.
	std::optional<std::uint16_t> fading;
	// A figure changing (intro.md, Figure changes): the one fading out, and the frames since the press that began it,
	// which the change's times count from `start` frames on.
	struct Change {
		Figure from = Figure::None;
		std::uint16_t frames = 0;
		std::uint8_t start = 0;
	};
	std::optional<Change> change;
	// Frames since the closing began, after the player's fade in (intro.md, The closing).
	std::optional<std::uint16_t> closing;
	// Frames since the ball's press (intro.md, The ball), up to kBallSettled; its Pokémon stands while it has a value.
	std::optional<std::uint16_t> ball;
	// Frames since the press that sends the ball's Pokémon away.
	std::optional<std::uint16_t> leaving;
	std::optional<std::uint16_t> line;  // the line the box shows
	Figure figure = Figure::None;
	bool lit = false;                 // the background shows: black until Rowan first stands
	bool girl = false;
	std::uint8_t cursor = 0;          // in the menu that is open
	bool menuOpen = false;
	// The info pages said before the menu comes back, if a branch is taken.
	std::vector<std::uint16_t> pages;
	std::vector<std::uint16_t> player, rival;
	std::optional<bool> naming;       // a naming screen is open: true for the rival
	NamingScreen namingScreen;
	bool done = false;
	// What this frame asks to be heard (intro.md, Sound): sounds started, the music started or faded out, a cry.
	std::vector<std::uint16_t> sounds;
	bool musicStarts = false, musicFades = false;
	std::optional<std::uint16_t> cry;
	std::optional<std::uint8_t> musicIn, fadeIn;  // frames until the music starts, or fades
};

struct IntroArt {
	formats::g2d::Tiles backgroundTiles;
	formats::g2d::Screen background, figureScreen;
	std::vector<std::uint16_t> colors;  // 16 rows: the background's, then the figures' rows set as they stand
	std::array<formats::g2d::Tiles, 4> figures;  // Rowan, the boy, the girl, the rival
	std::array<std::array<std::uint16_t, 16>, 4> figureColors{};
	std::array<formats::g2d::Tiles, 4> boyShrink, girlShrink;  // the closing's four steps
	formats::Image ballPokemon;  // kBallSpecies's front picture
	formats::Font font;
	MessageArt box;
	MenuArt menu;
	std::vector<formats::Message> talk;  // bank 389
	NamingArt naming;
};

[[nodiscard]] rom::Result<IntroArt> readIntroArt(const fs::Tree &tree);

// The talk at its first step.
[[nodiscard]] IntroTalk startTalk();
// The talk's timing (intro.md, Timing): a letter every 4 frames, one a frame while Confirm stays held; a new page's
// first letter, and the first after a line break, 3 frames on. Rowan's first coming in fades the screen in by 16 steps
// of 8 frames, the first 17 frames after the press, and his line starts 3 frames after the fade's 138.
inline constexpr std::uint8_t kLetterFrames = 4;
inline constexpr std::uint16_t kFadeDelay = 9, kFadeStep = 8, kFadeFrames = 138;
// A figure change, in frames from its start: the old figure fades out by 16 steps of 2 frames from kChangeOut, the
// new one fades in the same way from kChangeIn (plus the Show's `before`), and the next line's first letter shows on
// kChangeLine (plus `before` and `after`). The start is kAfterLine frames after a line's last press, kAfterMenu after
// a menu's. With two figures the second fades in from kChangeSecond, and the line comes kBothLater frames later.
inline constexpr std::uint16_t kChangeOut = 5, kChangeIn = 45, kChangeLine = 81, kChangeSecond = 83, kBothLater = 38;
inline constexpr std::uint8_t kAfterLine = 5, kAfterMenu = 1;
// The closing (intro.md, The closing): the player's figure gives way to the shrink's steps on these frames, the screen
// darkens to these levels of 16 on kCloseDark + 2k, and the talk ends the frame after it is black.
inline constexpr std::array<std::uint16_t, 4> kShrinkSteps{3, 21, 39, 57};
inline constexpr std::uint16_t kCloseDark = 79;
inline constexpr std::array<std::uint8_t, 6> kCloseLevels{2, 5, 7, 10, 13, 16};
inline constexpr std::uint16_t kCloseEnd = kCloseDark + 2 * (kCloseLevels.size() - 1) + 1;
// The ball (intro.md, The ball): species 427 comes out. Frames count from the press; the box is empty from kBallBox,
// line 19's first letter shows on kBallSettled + 3, and after line 19 the Pokémon fades out as a figure does, line 20's
// first letter showing on kLeaveLine from the change's start.
inline constexpr std::uint16_t kBallSpecies = 427;
inline constexpr std::uint16_t kBallBox = 2, kBallSettled = 210, kLeaveLine = 103;
// Where the ball's Pokémon is on a frame since the press: the top left of its picture's coloured part, its pink tint
// in sixteenths, and how far the other layers are whitened, in sixteenths.
struct BallPose {
	bool shown = false;
	std::int32_t x = 0, y = 0;
	std::uint8_t tint = 0, white = 0;
};
[[nodiscard]] BallPose ballPose(std::uint16_t frames);
// The talk's sound (intro.md, Sound): its music starts kMusicAfter frames after line 0's last press and fades out over
// kMusicFade frames from kFadeAfter frames after line 30's last press. Each page's press, each cursor move and each
// menu's choice play kSelectSound; the ball plays kBallSound and its Pokémon's cry on these frames from its press.
inline constexpr std::uint16_t kTalkMusic = 0x405, kSelectSound = 0x5DC, kBallSound = 0x706;
inline constexpr std::uint8_t kMusicAfter = 6, kFadeAfter = 4;
inline constexpr std::uint16_t kMusicFade = 50, kBallSoundFrame = 23, kBallCryFrame = 127;
// The sixteenths of the way a fade of 16 steps of 2 frames from `from` has gone on frame `at`.
[[nodiscard]] std::uint8_t changeLevel(std::int32_t at, std::int32_t from);
// One frame, with the actions pressed this frame and those held. Typed letters go to the naming screen while it is
// open (typeNaming).
void stepTalk(IntroTalk &talk, input::Actions pressed, const IntroArt &art, input::Actions held = {});
// What the talk's last step asks to be heard (intro.md, Sound): its music, fade, sounds and the ball's cry.
[[nodiscard]] AudioCue talkCue(const IntroTalk &talk);
// Whether the talk is fading in, changing figures or printing a page, when presses wait.
[[nodiscard]] bool talkBusy(const IntroTalk &talk, const IntroArt &art);
// The screen's brightness, 0 (black) to 16, while the talk fades in and as it closes.
[[nodiscard]] std::uint8_t talkBrightness(const IntroTalk &talk);

// The top screen as the talk shows it: the background, who stands there, the line's page in the field's message box
// and the menu. The naming screen when one is open.
[[nodiscard]] render::Picture talkPicture(const IntroArt &art, const IntroTalk &talk);

}  // namespace pt::apps
