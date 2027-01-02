#pragma once

#include "apps/distortion_backdrop.h"
#include "apps/play_types.h"

// The field's message box: its state, art, picture and printing (play.md, Talking).

namespace pt::apps {

// The inverse of a column-major 4x4 matrix, by elimination; none if it has none.
[[nodiscard]] std::optional<render::Matrix> inverse(const render::Matrix &m);
// A picture for the `over` of a screen drawn through `view`: its corners, from its top left and size in the DS screen's
// pixels; none for a view with no inverse. kQuadCorners are its two triangles.
[[nodiscard]] std::optional<std::array<render::Vertex, 4>> overlayCorners(const render::Matrix &view, std::array<float, 2> at,
																		 std::array<float, 2> size);
// The same at a depth, 0 to 1.
[[nodiscard]] std::optional<std::array<render::Vertex, 4>> cornersAt(const render::Matrix &view, std::array<float, 2> at,
																	std::array<float, 2> size, float depth);
// Any four corners of the DS screen's pixels, from the texture's top left clockwise.
[[nodiscard]] std::optional<std::array<render::Vertex, 4>> cornersAt(const render::Matrix &view,
																	const ScreenCorners &corners, float depth);
inline constexpr std::array<std::uint32_t, 6> kQuadCorners{0, 1, 2, 0, 2, 3};

// The message box as the simulation sees it (play.md, Talking): the message the scripts asked for, its page and how
// many it has, and how far the page has printed. A page ends at a wait for a new box or a scroll (play.md, O35). A
// press of Confirm while the page prints speeds it up; on a printed page but the last it turns the page; neither
// reaches the scripts.
// What each message buffer holds as the message is shown, in the game's character codes: a buffer command (group
// 0x01) in the text draws buffer n, its first parameter.
// The words a message may name: the script's buffers, or a message's own set (script::OwnWords), which is larger.
inline constexpr std::size_t kMessageWords = std::max(script::bufferCount, 1 + script::kOwnSpeciesWords);
using MessageBuffers = std::array<std::vector<std::uint16_t>, kMessageWords>;

struct MessageBox {
	std::optional<script::Message> shown;
	std::uint16_t page = 0;
	std::uint16_t pages = 1;
	// Taken when the message is shown, as the game puts the buffers into the text then. Not saved: load() takes them
	// again from the scripts' buffers.
	MessageBuffers buffers;
	std::uint8_t frame = 0;  // the frame the player chose (options.md); kept from the scripts' options word
	// Printing (options.md, Text speed): the page's letters printed, the frames until the next, whether that is the
	// box's first letter, and the speed-up, on to the page's end (a turned page's frames until its letter, then 0).
	std::uint16_t letters = 0;
	std::uint8_t wait = 1;
	bool first = true;
	std::optional<std::uint8_t> sped;
	bool held = false;          // Confirm or Cancel held the frame before
	bool fresh = false;         // and pressed anew then
	bool late = false;          // pressed anew on a pass's second frame: the next one's read takes it
	std::uint8_t scroll = 0;    // frames left of the text's move up to a page that scrolls in (kScrollFrames)
	std::uint8_t arrow = 0;     // frame 1 to kArrowRound of the arrow beside a printed page; 0: not up
	std::vector<bool> breaks;   // the page's letters, true at a line break; not saved: load() takes them again
	bool waits = false;         // the message ends at a wait (endsWaiting); not saved: load() takes it again
	// Frames until such a message is out, from the press it waited for (kLastPressFrames); none before the press.
	std::optional<std::uint8_t> last;
	bool operator==(const MessageBox &) const = default;
	[[nodiscard]] bool printed() const { return letters >= breaks.size(); }
	// The last page has printed, and been read if the message ends at a wait: command 44's wait for the text ends.
	[[nodiscard]] bool out() const { return shown && page + 1 >= pages && printed() && (!waits || last == 0); }
};

// The value of the floor box's variable that closes it (script-commands/200-299.md, Command 285;
// tools/harness/field_floor_box.py).
inline constexpr std::uint16_t kFloorBoxClosed = 0xFFFF;

// A page after a wait to scroll (0x25BD): the text moves up a line in this many frames, the last line stays above the
// page's own, and its first letter comes a letter's wait and a frame later (tools/harness/menu_legend_letters.py).
inline constexpr std::uint8_t kScrollFrames = 4;

// The arrow beside the box while a printed page waits for a press, up a frame after the last
// letter's wait (tools/harness/message_arrow.py): its pictures, how long each stays, and the round of them.
inline constexpr std::uint8_t kArrowPictures = 3, kArrowFrames = 9, kArrowRound = 4 * kArrowFrames;
// The picture on frame `arrow` of the round, from 1: 0, 1, 2, 1.
[[nodiscard]] constexpr std::uint8_t arrowPicture(std::uint8_t arrow) {
	const int step = (arrow - 1) / kArrowFrames;
	return static_cast<std::uint8_t>(step < kArrowPictures ? step : 1);
}
// One frame of it; `waited`: the box's page had printed the frame before.
void stepArrow(MessageBox &box, bool waited);
// The one a box shows if its page ends at a wait.
[[nodiscard]] inline std::optional<std::uint8_t> arrowOf(const MessageBox &box) {
	return box.arrow > 0 ? std::optional(arrowPicture(box.arrow)) : std::nullopt;
}

// The sound a press that turns the box's page plays (tools/harness/message_frame.py).
inline constexpr std::uint16_t kPageSound = 1500;
// A turned page's first letter comes this many frames after the press, one fewer than kTurnWait, at the fastest speed or
// after a page that a key had sped (options.md, The press that turns the page).
inline constexpr std::uint8_t kTurnWaitSped = 2;
// A message that ends at a wait: its script goes on this many frames after the press is read, or after one on a page no key
// has sped (talking.md, The message's keys).
inline constexpr std::uint8_t kLastPressFrames = 4, kLastPressUnsped = 6;

// How many pages a message has: one more than its waits for a new box or a scroll that have text after them.
std::uint16_t pagesOf(const formats::Message &message);

// The field message box's art, from the ROM (play.md, Talking; tools/harness/message_frame.py): the frame's tiles and
// colours, members style + 2 and style + 25 of graphic/pl_winframe.narc, and the window's colours, member 7 of
// graphic/pl_font.narc (paper 15, letters 1, their shadow 2). The style is the player's option; 0 until the save's
// options are read (O35).
struct MessageArt {
	formats::g2d::Tiles frame;
	formats::g2d::Tiles arrows;  // member 22: the page arrow's pictures, in the frame's colours
	std::array<std::uint16_t, 16> frameColors{}, windowColors{};
};
// Styles 0-19: the archive holds 20 frame tile sets of one size (members 2-21) and 20 palettes (25-44); the option's
// 5 bits could name 32 (play.md, Talking).
inline constexpr std::uint8_t kFrameStyles = 20;
[[nodiscard]] rom::Result<MessageArt> readMessageArt(const fs::Tree &tree, std::uint8_t style = 0);

// The message box's picture: the screen's tile rows 18-23, its whole width. The frame around a window 27 tiles wide
// and 4 high at tile (2, 19); page `page` of `message` in `font` from the window's top left, lines 16 rows apart.
// Lines end at line breaks; a buffer command (group 0x01) draws buffer n of `buffers` where it stands (play.md,
// Talking); the colour command (0xFF00) draws the letters after it in the window's colours 2p+1 and 2p+2, 255 in 1
// and 2; other commands are not drawn. The frame's colour 0 is transparent.
inline constexpr render::Extent kMessageBox{256, 48};
inline constexpr std::array<std::uint32_t, 2> kMessageBoxAt{0, 144};  // on the DS's screen, from its top left
// The window's first tile column and its width in tiles: the field's, or another screen's (starter-screen.md).
struct MessageWindow {
	std::uint32_t column = 2, width = 27;
};
// Only the page's first `letters` letters are drawn, as lettersOf counts them. A page that scrolls in stands under the
// line before it; `scroll`, the frames left of its move up. `arrow`: the arrow's picture beside a page that ends at a
// wait.
render::Picture messagePicture(const formats::Message &message, std::uint16_t page, const formats::Font &font,
							   const MessageArt &art, const MessageBuffers &buffers = {}, MessageWindow window = {},
							   std::size_t letters = std::numeric_limits<std::size_t>::max(), std::uint8_t scroll = 0,
							   std::optional<std::uint8_t> arrow = {});
// One frame of a box's printing at `each` frames a letter (options.md, Text speed; sim::options::letterFrames);
// `held`, Confirm or Cancel held this frame; `fresh`, pressed anew: seen while a letter waits, it prints that letter on
// the next frame, and from then every frame with the key held prints one.
void printFrame(MessageBox &box, std::uint8_t each, bool held, bool fresh = false);

// How many letters page `page` of `message` prints, one at a time: its characters, a buffer's characters where it
// stands, and each line break.
[[nodiscard]] std::size_t lettersOf(const formats::Message &message, std::uint16_t page, const MessageBuffers &buffers = {});
// The same letters in order, true for each line break.
[[nodiscard]] std::vector<bool> lineBreaksOf(const formats::Message &message, std::uint16_t page,
											 const MessageBuffers &buffers = {});
// Whether page `page` scrolls in: the wait before it is one to scroll.
[[nodiscard]] bool scrollsIn(const formats::Message &message, std::uint16_t page);
// Whether the text ends at a wait: it stays, with the arrow, until a press.
[[nodiscard]] bool endsWaiting(const formats::Message &message);
// A page as the printer needs it.
struct BoxPage {
	std::vector<bool> breaks;  // lineBreaksOf
	bool scrolls = false;      // scrollsIn
	bool waits = false;        // endsWaiting, of its message
};

}  // namespace pt::apps
