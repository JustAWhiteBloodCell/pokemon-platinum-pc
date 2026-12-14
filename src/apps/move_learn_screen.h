#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/play_message.h"
#include "formats/text.h"
#include "input/controls.h"

// Command 548's move-learning screen (docs/design/field-menus.md, The move-learning screen): the moves to teach in a
// list, each with its battle or contest page, the questions on YES/NO, and the move written or given up.
namespace pt::apps {

// Bank 645 (script-commands/500-599.md, Command 548): message n of the screen is entry n; the list's last row says
// entry 32.
inline constexpr std::uint16_t kMoveLearnBank = 645, kMoveLearnCancelEntry = 32;
inline constexpr std::size_t kMoveLearnMessages = 11;
inline constexpr std::size_t kMoveLearnRows = 7;  // rows shown at once, CANCEL among them
inline constexpr std::size_t kKnownMoves = 4;
// Sounds (tools/harness/menu_move_learn.py): the list's cursor, a page, A and B; an answer, and a press at a wait.
inline constexpr std::uint16_t kMoveLearnSound = 0x5DD, kMoveLearnAnswerSound = 0x5DC;

enum class MoveLearnPage : std::uint8_t { Battle, Contest };


// The messages by their number in bank 645 (the screen's own numbering).
enum class LearnMessage : std::uint8_t {
	Prompt = 0,
	TeachIt = 1,
	StopTeaching = 2,
	Learnt = 3,
	Full = 4,
	Forgot = 5,
	LearntAfter = 6,
	GiveUp = 7,
	NotLearnt = 8,
	ForgetThat = 10,
};
// The questions on YES/NO, each with what YES and NO do (the explainer's reading, `likely`; YES with fewer than four
// moves confirmed by tools/harness/script_teach_move.py).
enum class LearnQuestion : std::uint8_t { Learn, Stop, Forget, GiveUp, ForgetThat };

// What the screen is given: the moves to list, the member's own, the messages, the names for the buffers and the
// player's text speed.
struct MoveLearnSetup {
	std::vector<std::uint16_t> moves;
	std::array<std::uint16_t, kKnownMoves> known{};
	std::array<formats::Message, kMoveLearnMessages> messages;
	std::vector<std::uint16_t> nickname, player;
	std::vector<std::vector<std::uint16_t>> moveNames;                      // by row of `moves`
	std::array<std::vector<std::uint16_t>, kKnownMoves> knownNames;  // by slot
	std::uint8_t letterFrames = 1;
};

class MoveLearnScreen {
public:
	explicit MoveLearnScreen(MoveLearnSetup setup);
	// One frame, with the presses: Up and Down move the list's cursor or YES/NO's, Left and Right turn the page,
	// Confirm picks or answers, Cancel goes to CANCEL's question or answers NO.
	void step(const input::Actions &pressed, const input::Actions &held);
	// The forget pick has ended (the summary screen's, the explainer's reading): a slot 0-3, or none.
	void forget(std::optional<std::uint8_t> slot);

	[[nodiscard]] std::uint32_t frame() const { return frame_; }
	// The sprites show the list a frame late: whether it was being browsed when the frame before began.
	[[nodiscard]] bool spritesBrowsing() const { return spritesBrowsing_; }
	[[nodiscard]] MoveLearnPage page() const { return page_; }
	[[nodiscard]] std::size_t row() const { return row_; }
	[[nodiscard]] std::size_t scroll() const { return scroll_; }
	// The move under the cursor, none on CANCEL.
	[[nodiscard]] std::optional<std::uint16_t> moveShown() const;
	[[nodiscard]] const std::vector<std::uint16_t> &moves() const { return setup_.moves; }
	// The message in the box and its letters printed; the prompt is shown whole.
	[[nodiscard]] LearnMessage message() const { return message_; }
	[[nodiscard]] const MessageBox &box() const { return box_; }
	[[nodiscard]] const formats::Message &text() const;
	[[nodiscard]] bool whole() const { return message_ == LearnMessage::Prompt; }
	// The page waits for a press (the ▼).
	[[nodiscard]] bool waiting() const;
	// YES/NO's cursor while a question is open (0 YES).
	[[nodiscard]] std::optional<std::uint8_t> answerCursor() const { return answerCursor_; }
	// The forget pick is asked for: whoever runs the screen calls forget().
	[[nodiscard]] bool forgetAsked() const { return phase_ == Phase::Forgetting; }
	// The fade: 16ths of black over the screen; before kMoveLearnBlackFrame the field still shows.
	[[nodiscard]] std::uint8_t black() const;
	[[nodiscard]] bool fieldShown() const;
	// The slot the move was written to, once learnt; ended() once the fade to black is done.
	[[nodiscard]] std::optional<std::uint8_t> learnt() const { return learnt_; }
	[[nodiscard]] bool ended() const;
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }
	[[nodiscard]] const MessageBuffers &buffers() const { return buffers_; }

private:
	enum class Phase : std::uint8_t { Opening, List, Printing, Asking, Forgetting, Closing };
	// What follows a message once it has printed (and its last wait is answered).
	enum class Then : std::uint8_t { Ask, Learn, ShowLearntAfter, Close };
	struct Answers {
		void (MoveLearnScreen::*yes)();
		void (MoveLearnScreen::*no)();
	};
	static const std::array<Answers, 5> kAnswers;

	void show(LearnMessage m, Then then, LearnQuestion asked = LearnQuestion::Learn);
	void toList();
	void ask();
	void printed();
	void close();
	void learnYes();
	void stopYes();
	void forgetYes();
	void forgetNo();
	void giveUpYes();
	void giveUpNo();
	void forgetThatYes();
	void stepList(const input::Actions &pressed);
	void stepAsking(const input::Actions &pressed);
	void stepPrinting(const input::Actions &pressed, const input::Actions &held);
	void fill(LearnMessage m);
	[[nodiscard]] std::size_t knownCount() const;

	MoveLearnSetup setup_;
	MessageBuffers buffers_;
	Phase phase_ = Phase::Opening;
	std::uint32_t frame_ = 0, at_ = 0;
	bool spritesBrowsing_ = true, browsing_ = true;
	MoveLearnPage page_ = MoveLearnPage::Battle;
	std::size_t row_ = 0, scroll_ = 0;
	LearnMessage message_ = LearnMessage::Prompt;
	Then then_ = Then::Ask;
	LearnQuestion question_ = LearnQuestion::Learn;
	MessageBox box_;
	std::optional<std::uint8_t> answerCursor_, slot_, learnt_;
	std::uint32_t printedAt_ = 0;
	std::vector<std::uint16_t> sounds_;
};

}  // namespace pt::apps
