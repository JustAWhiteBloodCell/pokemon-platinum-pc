#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "rom/rom.h"
#include "script/runner.h"
#include "script/state.h"

// Command 165's interview with phrases (docs/re/script-commands/100-199.md, Command 165): a topic picked from a menu,
// answered on the phrase screen and saved at once, as often as the player wants.
namespace pt::script::interview {

inline constexpr std::uint16_t kBank = 420;  // of pl_msg.narc
inline constexpr std::uint32_t kMenuColumns = 13;  // the topic menu's window, in tiles

// The phrases a new game's save starts with: for each topic a kind and a sentence, then its first word's message bank
// and entry and its second's, in ARM9 at 0x020E54A2.
inline constexpr rom::CodeTable kNewPhrases{std::nullopt, 0xE54A2};
[[nodiscard]] rom::Result<InterviewPhrases> readNewPhrases(const rom::Image &image);

// Whether a save has the phrases: each of a kind there is, which the player may have changed, and not zeros alone.
inline constexpr std::uint16_t kSentenceKinds = 5;
[[nodiscard]] bool saved(const InterviewPhrases &phrases);

// Whether the interview waits for the phrase screen, and that screen's answer: the phrase, or none when left.
[[nodiscard]] bool wantsPhrase(const ScriptState &state);
[[nodiscard]] Result<void> answer(ScriptState &state, std::optional<InterviewPhrase> phrase);

// One frame of the interview while its screen is open; it closes the screen at its end.
[[nodiscard]] Result<void> step(ScriptState &state, const Input &input);

// Whether a loaded run is one the interview can be in.
[[nodiscard]] bool valid(const InterviewRun &run);

}  // namespace pt::script::interview
