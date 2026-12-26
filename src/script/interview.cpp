#include "script/interview.h"

#include <algorithm>
#include <expected>
#include <numeric>
#include <string>
#include <utility>

#include "script/phrase_words.h"

namespace pt::script::interview {

namespace {

// Bank 420's entries.
constexpr std::uint16_t kOpening = 0, kFirstQuestion = 1, kMindChanged = 5, kAnother = 6, kThanks = 7,
						kThanksForWord = 8, kFirstRow = 9;
constexpr std::uint8_t kRows = 5, kNotSaying = 4;  // the topics, then the row that names none
constexpr std::uint8_t kMenuTile = 1;  // the menu's window's left and top
constexpr std::uint16_t kKeySound = 0x5DC;
constexpr std::uint16_t kFadeSteps = 6;
constexpr std::uint8_t kYes = 0, kNo = 1;
// A new press of any of these takes the last message away.
constexpr std::uint16_t kLeaveKeys = pad::a | pad::b | pad::up | pad::down | pad::left | pad::right;

// Frames in the game (tools/harness/script_phrase_interview.py): from a menu's key to the next message, from YES to the
// menu again, from NO to the thanks, and black after the phrase screen before the field shows.
constexpr std::uint16_t kToMessage = 5, kToMenu = 8, kToThanks = 3, kBlackFrames = 45;

// The phrase's kind for each topic, as the game's table has them.
constexpr std::array<std::uint16_t, kInterviewTopics> kTopicKinds{0, 1, 2, 1};

void print(ScriptState &s, std::uint16_t entry) {
	s.message = Message{kBank, entry};
	s.windowOpen = true;
}

void turnTo(InterviewRun &run, InterviewPart part) {
	run.part = part;
	run.frame = 0;
}

void openMenu(ScriptState &s) {
	Menu menu;
	menu.x = menu.y = kMenuTile;
	menu.bank = kBank;
	menu.shown = true;
	for (std::uint8_t row = 0; row < kRows; ++row) {
		menu.options.push_back({static_cast<std::uint16_t>(kFirstRow + row), row});
	}
	s.menu = std::move(menu);
}

// The cursor of a menu of `rows` after this frame's keys, tested in the order up, down, A, B; the row taken, if one
// is (B takes the last). A menu of more than two rows wraps. Each key sounds, also where the cursor cannot move.
Result<std::optional<std::uint8_t>> pick(ScriptState &s, std::uint8_t &cursor, std::uint8_t rows, const Input &input) {
	constexpr std::uint8_t kWrapsPast = 2;
	const bool a = input.press || (input.pressed & pad::a) != 0;
	const std::uint8_t last = rows - 1;
	std::optional<std::uint8_t> taken;
	if ((input.pressed & pad::up) != 0) {
		cursor = cursor > 0 ? cursor - 1 : rows > kWrapsPast ? last : cursor;
	} else if ((input.pressed & pad::down) != 0) {
		cursor = cursor < last ? cursor + 1 : rows > kWrapsPast ? std::uint8_t{0} : cursor;
	} else if (a) {
		taken = cursor;
	} else if ((input.pressed & pad::b) != 0) {
		taken = last;
	} else {
		return taken;
	}
	if (auto asked = askSound(s, input, kKeySound); !asked) {
		return std::unexpected(asked.error());
	}
	return taken;
}

using Part = Result<void> (*)(ScriptState &, InterviewRun &, const Input &);

Result<void> onOpening(ScriptState &s, InterviewRun &run, const Input &input) {
	if (run.frame == 0) {
		print(s, kOpening);
	} else if (input.messageOut) {
		openMenu(s);
		turnTo(run, InterviewPart::Topics);
	}
	return {};
}

Result<void> onTopics(ScriptState &s, InterviewRun &run, const Input &input) {
	if (!s.menu) {
		if (run.frame >= kToMenu) {
			openMenu(s);
		}
		return {};
	}
	auto taken = pick(s, s.menu->cursor, kRows, input);
	if (!taken) {
		return std::unexpected(taken.error());
	}
	if (*taken) {
		s.menu.reset();
		run.topic = **taken == kNotSaying ? run.topic : **taken;
		turnTo(run, **taken == kNotSaying ? InterviewPart::MindChanged : InterviewPart::Question);
	}
	return {};
}

Result<void> onQuestion(ScriptState &s, InterviewRun &run, const Input &input) {
	if (run.frame == kToMessage) {
		print(s, static_cast<std::uint16_t>(kFirstQuestion + run.topic));
	} else if (run.frame > kToMessage && input.messageOut) {
		s.fade = Fade{.in = false, .white = false, .steps = kFadeSteps, .stepFrames = 1};
		turnTo(run, InterviewPart::FadeOut);
	}
	return {};
}

Result<void> onFadeOut(ScriptState &s, InterviewRun &run, const Input &) {
	if (run.frame >= fadeFrames(Fade{.steps = kFadeSteps})) {
		s.message.reset();
		s.windowOpen = false;
		turnTo(run, InterviewPart::Phrase);
	}
	return {};
}

Result<void> onPhrase(ScriptState &, InterviewRun &, const Input &) { return {}; }  // until `answer`

Result<void> onBack(ScriptState &s, InterviewRun &run, const Input &) {
	if (run.frame >= kBlackFrames) {
		s.fade = Fade{.in = true, .white = false, .steps = kFadeSteps, .stepFrames = 1};
		turnTo(run, InterviewPart::FadeIn);
	}
	return {};
}

Result<void> onFadeIn(ScriptState &s, InterviewRun &run, const Input &) {
	if (run.frame < fadeFrames(Fade{.steps = kFadeSteps})) {
		return {};
	}
	if (!run.confirmed) {
		turnTo(run, InterviewPart::MindChanged);
		run.frame = kToMessage - 1;  // the message is next
		return {};
	}
	if (!s.interviewPhrases) {
		return std::unexpected(Error{"165: no phrases to answer with"});
	}
	std::ranges::copy(run.words, (*s.interviewPhrases)[run.topic].begin() + kInterviewWordsAt);
	print(s, kAnother);
	turnTo(run, InterviewPart::Another);
	return {};
}

Result<void> onAnother(ScriptState &s, InterviewRun &run, const Input &input) {
	if (!s.choice) {
		if (run.frame > 0 && input.messageOut) {
			s.choice = kYes;
		}
		return {};
	}
	auto taken = pick(s, *s.choice, kNo + 1, input);
	if (!taken) {
		return std::unexpected(taken.error());
	}
	if (*taken) {
		s.choice.reset();
		turnTo(run, **taken == kYes ? InterviewPart::Topics : InterviewPart::Thanks);
	}
	return {};
}

// The key that ends the interview, once its last message is out.
void leaveOn(ScriptState &s, const Input &input) {
	if (input.messageOut && (input.press || (input.pressed & kLeaveKeys) != 0)) {
		s.message.reset();
		s.windowOpen = false;
		s.interview.reset();
		s.screen.reset();
	}
}

Result<void> onMindChanged(ScriptState &s, InterviewRun &run, const Input &input) {
	if (run.frame == kToMessage) {
		print(s, kMindChanged);
	} else if (run.frame > kToMessage) {
		leaveOn(s, input);
	}
	return {};
}

Result<void> onThanks(ScriptState &s, InterviewRun &run, const Input &input) {
	if (run.frame == kToThanks) {
		const bool named = run.words[0] != kNoPhraseWord;
		if (named) {
			s.buffers[0] = Text::PhraseWord;
			s.bufferValues[0] = run.words[0];
		}
		print(s, named ? kThanksForWord : kThanks);
	} else if (run.frame > kToThanks) {
		leaveOn(s, input);
	}
	return {};
}

// One handler per part, in InterviewPart's order.
constexpr std::array<Part, kInterviewParts> kParts{onOpening, onTopics, onQuestion, onFadeOut, onPhrase,
													onBack,	   onFadeIn, onAnother,	 onThanks,	onMindChanged};

}  // namespace

rom::Result<InterviewPhrases> readNewPhrases(const rom::Image &image) {
	constexpr std::size_t kRowBytes = 10, kPairsAt = 2, kPairBytes = 4;
	constexpr std::uint16_t kNoBank = 0xFFFF;
	auto code = rom::codeAt(image, kNewPhrases, kInterviewTopics * kRowBytes);
	if (!code) {
		return std::unexpected(code.error());
	}
	InterviewPhrases out{};
	for (std::size_t topic = 0; topic < out.size(); ++topic) {
		const std::size_t row = topic * kRowBytes;
		out[topic][0] = (*code)[row];
		out[topic][1] = (*code)[row + 1];
		for (std::size_t w = 0; w < kInterviewWords; ++w) {
			const std::size_t at = row + kPairsAt + w * kPairBytes;
			const std::uint16_t bank = rom::le16(*code, at), entry = rom::le16(*code, at + 2);
			std::uint16_t &word = out[topic][kInterviewWordsAt + w];
			if (bank == kNoBank) {
				word = kNoPhraseWord;
				continue;
			}
			const auto found = std::ranges::find(kWordBanks, bank);
			const auto n = static_cast<std::size_t>(found - kWordBanks.begin());
			if (found == kWordBanks.end() || entry >= kWordCounts[n]) {
				return std::unexpected(rom::Error{"165's first phrases: no word " + std::to_string(entry) + " of bank " +
												  std::to_string(bank)});
			}
			const auto before = kWordCounts.begin() + (found - kWordBanks.begin());
			word = static_cast<std::uint16_t>(std::accumulate(kWordCounts.begin(), before, std::uint32_t{entry}));
		}
	}
	return out;
}

bool kindsHold(const InterviewPhrases &phrases) {
	return std::ranges::equal(phrases, kTopicKinds, {}, [](const InterviewPhrase &p) { return p[0]; });
}

bool wantsPhrase(const ScriptState &state) {
	return state.screen == Screen::PhraseInterview && state.interview && state.interviewPhrases &&
		   state.interview->part == InterviewPart::Phrase;
}

Result<void> answer(ScriptState &state, std::optional<std::array<std::uint16_t, kInterviewWords>> words) {
	if (!wantsPhrase(state)) {
		return std::unexpected(Error{"165 waits for no phrase"});
	}
	InterviewRun &run = *state.interview;
	run.confirmed = words.has_value();
	run.words = words.value_or(run.words);
	turnTo(run, InterviewPart::Back);
	return {};
}

Result<void> step(ScriptState &state, const Input &input) {
	if (state.screen != Screen::PhraseInterview) {
		state.interview.reset();
		return {};
	}
	if (!state.interview) {
		state.interview.emplace();
	} else if (state.interview->frame < kLongestInterviewWait) {
		++state.interview->frame;
	}
	// The part's own copy: the last closes the interview in the state.
	InterviewRun run = *state.interview;
	const auto part = run.part;
	auto done = kParts.at(static_cast<std::size_t>(part))(state, run, input);
	if (state.interview) {
		// A part turned to on this frame counts from here: its first step is on the next.
		state.interview = run;
	}
	return done;
}

bool valid(const InterviewRun &run) {
	return static_cast<std::size_t>(run.part) < kInterviewParts && run.topic < kInterviewTopics &&
		   run.frame <= kLongestInterviewWait;
}

}  // namespace pt::script::interview
