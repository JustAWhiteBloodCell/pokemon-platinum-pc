#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/play_message.h"
#include "formats/text.h"
#include "input/controls.h"

// The evolution scene's course (docs/design/evolution.md): the two species' change with B to stop it, then the moves.
// It knows no game: it asks for each change (EvolutionAsk) and is told the moves.
namespace pt::apps {

inline constexpr std::uint16_t kEvolutionBank = 368;  // evolution.md, The scene
inline constexpr std::size_t kEvolutionMoves = 4;
// Rows of the list a move is forgotten from: the member's moves, then the new one.
inline constexpr std::size_t kEvolutionRows = kEvolutionMoves + 1;

// Bank kEvolutionBank's entries (evolution.md, The scene).
enum class EvolutionLine : std::uint16_t {
	Learnt = 4,
	What = 916,
	Evolving = 917,
	Evolved = 918,
	Stopped = 919,
	WantsMove = 1193,
	KnowsFour = 1194,
	DeleteAsk = 1195,
	Which = 1196,
	GiveUpAsk = 1197,
	NotLearnt = 1198,
	Poof = 1199,
	Forgot = 1200,
	And = 1201,
	LearntAfter = 1202,
};
inline constexpr std::array kEvolutionLines{
	EvolutionLine::Learnt,	  EvolutionLine::What,		EvolutionLine::Evolving,  EvolutionLine::Evolved,
	EvolutionLine::Stopped,	  EvolutionLine::WantsMove, EvolutionLine::KnowsFour, EvolutionLine::DeleteAsk,
	EvolutionLine::Which,	  EvolutionLine::GiveUpAsk, EvolutionLine::NotLearnt, EvolutionLine::Poof,
	EvolutionLine::Forgot,	  EvolutionLine::And,		EvolutionLine::LearntAfter};

// What the scene is given: its lines by kEvolutionLines, the member's name, the species' names, the text speed, and
// whether the member has changed already (a state loaded among its moves) and whether B stops the change.
struct EvolutionSetup {
	std::array<formats::Message, kEvolutionLines.size()> lines;
	std::vector<std::uint16_t> name, newSpecies;
	std::uint8_t letterFrames = 1;
	bool changed = false;
	bool stoppable = true;  // by B
};

// What the scene asks for on a frame: the member to change, its next move (answered by offered()), the slot the new
// move takes or none, and the end, stopped or not.
struct EvolutionAsk {
	enum class Kind : std::uint8_t { Change, Move, Answer, Stop, End };
	Kind kind = Kind::Change;
	std::optional<std::uint8_t> slot{};  // Answer's
	bool operator==(const EvolutionAsk &) const = default;
};

// A move the new species learns: learnt into a free slot, or to be asked about.
struct EvolutionMove {
	std::vector<std::uint16_t> name;
	bool learnt = false;
	std::array<std::vector<std::uint16_t>, kEvolutionMoves> known;  // the member's moves' names, if not learnt
	std::array<bool, kEvolutionMoves> hidden{};                     // which of them are HMs' moves
};

// What the picture shows: each species' size in 256ths, the white over the two and over the backdrop and the black over
// all in 16ths, and the rows each bar covers.
struct EvolutionShot {
	std::uint16_t oldSize = 256, newSize = 0;
	std::uint8_t white = 0, backWhite = 0, black = 0;
	std::uint8_t bars = 0;
	bool operator==(const EvolutionShot &) const = default;
};
inline constexpr std::uint16_t kFullSize = 256;
// The shot `frame` frames after the first line's page is turned, of a change nobody stops.
[[nodiscard]] EvolutionShot evolutionShotAt(std::uint32_t frame);
// Whether a new press of B on that frame stops the change.
[[nodiscard]] bool evolutionStops(std::uint32_t frame);

class EvolutionScreen {
public:
	explicit EvolutionScreen(EvolutionSetup setup);
	void step(const input::Actions &pressed, const input::Actions &held);
	// What the last step asks for, if anything.
	[[nodiscard]] const std::optional<EvolutionAsk> &ask() const { return ask_; }
	// The answer to EvolutionAsk::Kind::Move: the next move, or none after the last.
	void offered(std::optional<EvolutionMove> move);

	[[nodiscard]] EvolutionShot shot() const;
	[[nodiscard]] const formats::Message &text() const { return textOf(line_); }
	[[nodiscard]] EvolutionLine line() const { return line_; }
	[[nodiscard]] const MessageBox &box() const { return box_; }
	// YES/NO's cursor (0 YES) while a question is open, and the row in the list of moves while it is.
	[[nodiscard]] std::optional<std::uint8_t> answer() const { return answer_; }
	[[nodiscard]] std::optional<std::uint8_t> row() const { return row_; }
	[[nodiscard]] const std::optional<EvolutionMove> &move() const { return move_; }
	// The sequences the last step started, whether each species cried on it, and the music that plays.
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }
	[[nodiscard]] bool oldCries() const { return oldCries_; }
	[[nodiscard]] bool newCries() const { return newCries_; }
	[[nodiscard]] std::optional<std::uint16_t> music() const { return music_; }

private:
	enum class Phase : std::uint8_t { Opening, Changing, Stopping, Telling, Asking, Picking, Waiting, Closing };

	[[nodiscard]] const formats::Message &textOf(EvolutionLine line) const;
	void show(EvolutionLine line, Phase phase);
	// The box prints a frame; true once its last page has been out, pressed on or held long enough.
	bool told(const input::Actions &pressed, const input::Actions &held);
	void stepChange(const input::Actions &pressed, const input::Actions &held);
	void stepStopping();
	void next();
	void stepAnswer(const input::Actions &pressed);
	void stepPick(const input::Actions &pressed);
	void nextMove();
	void close(EvolutionAsk::Kind end);

	EvolutionSetup setup_;
	MessageBuffers buffers_;
	Phase phase_ = Phase::Opening;
	EvolutionLine line_ = EvolutionLine::What;
	MessageBox box_;
	std::uint32_t frame_ = 0;    // of the scene
	std::uint32_t since_ = 0;    // of the phase
	std::uint32_t out_ = 0;      // since the line's last page was out
	EvolutionShot stopped_;      // the shot B stopped at
	std::optional<EvolutionMove> move_;
	std::optional<std::uint8_t> answer_, row_, slot_;
	EvolutionAsk::Kind end_ = EvolutionAsk::Kind::End;
	std::optional<EvolutionAsk> ask_;
	std::vector<std::uint16_t> sounds_;
	bool oldCries_ = false, newCries_ = false;
	std::optional<std::uint16_t> music_;
};

}  // namespace pt::apps
