#pragma once

#include <array>
#include <cstdint>

// The player's options (docs/re/options.md): the save's options word and what each setting is.
namespace pt::sim::options {

// The rows of the options screen, in its order; Close has no setting.
enum class Row : std::uint8_t { TextSpeed, Sound, Scene, Style, Buttons, Frame, Close };
inline constexpr std::size_t kRows = 7, kSettings = 6;
// Each setting's number of values, by row.
inline constexpr std::array<std::uint8_t, kSettings> kChoices{3, 2, 2, 2, 3, 20};

// The word's fields (options.md, The word): bits 0-3 text speed (0 slow, 1 mid, 2 fast), 4-5 sound (0 stereo, 1
// mono), 6 battle style (0 shift, 1 set), 7 battle scene (0 on, 1 off), 8-9 buttons (0 normal, 1 Start as X, 2 L as
// A), 10-14 the frame (0-19).
struct Options {
	std::array<std::uint8_t, kSettings> values{1, 0, 0, 0, 0, 0};  // by row
	bool operator==(const Options &) const = default;

	[[nodiscard]] std::uint8_t at(Row row) const { return values[static_cast<std::size_t>(row)]; }
};
inline constexpr std::uint16_t kNewGameWord = 0x0001;
inline constexpr std::uint8_t kShiftStyle = 0;  // Style's value for SHIFT; 1 is SET
inline constexpr std::uint8_t kSceneOff = 1;    // Scene's value for OFF; 0 is ON

// The word's fields; a value past its row's count reads as that count's last (the screen's choices).
[[nodiscard]] Options fromWord(std::uint16_t word);
// The word with the fields of `o` in it; bit 15 is kept from `word`.
[[nodiscard]] std::uint16_t toWord(const Options &o, std::uint16_t word = 0);

// The frames a message waits between letters at a text speed: 8, 4 and 1 for slow, mid and fast.
[[nodiscard]] std::uint8_t letterFrames(std::uint8_t textSpeed);

}  // namespace pt::sim::options
