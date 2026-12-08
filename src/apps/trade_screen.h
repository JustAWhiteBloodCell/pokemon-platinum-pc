#pragma once

#include <cstdint>
#include <optional>
#include <vector>

// The trade demo command 553 plays after the swap (docs/re/trade.md, The demo): seven phases, the two Pokémon's cries,
// four messages and the sounds, at the game's frames. No key changes it. The logic steps every DS frame.
namespace pt::apps {

// Its messages, bank 350: entries 0-3 in order (the given Pokémon's nickname, the received one's and the other
// trainer's name stand in them); its music, and the fanfare that holds the music.
inline constexpr std::uint16_t kTradeBank = 350, kTradeMusic = 1170, kTradeFanfare = 1156;
inline constexpr std::uint32_t kTradeFrames = 2825;  // from its first frame to its exit
inline constexpr std::uint8_t kTradePhases = 7;

struct TradeScreen {
	std::uint16_t given = 0, received = 0;  // the species
	std::uint32_t frame = 0;                // DS frames since the demo started
	std::uint8_t phase = 0;                 // 0-6 (trade.md, The demo)
	std::uint32_t phaseFrame = 0;           // frames since the phase started
	std::optional<std::uint8_t> message;    // the entry of bank 350 shown, if any
	std::optional<std::uint16_t> music;     // the music asked for, from the first frame
	bool fanfare = false;                   // the fanfare plays over the held music
	bool done = false;                      // the demo has exited: the caller lets the script go on
	std::vector<std::uint16_t> sounds;      // sequences started on this frame
	std::vector<std::uint16_t> cries;       // species whose cries start on this frame
	bool operator==(const TradeScreen &) const = default;
};

// The master brightness on the screen with the ball, the Pokémon and the messages (trade.md, The demo): toward black or
// white by `level` sixteenths.
enum class TradeFade : std::uint8_t { Black, White };
struct TradeBrightness {
	TradeFade toward = TradeFade::Black;
	std::uint8_t level = 0;  // 0 (none) to 16 (all black or all white)
	bool operator==(const TradeBrightness &) const = default;
};
[[nodiscard]] TradeBrightness tradeBrightness(std::uint32_t frame);

// Whether engine A, which draws the ball, the Pokémon and the messages, shows on the top screen on `frame` (trade.md,
// The demo: bit 15 of 0x04000304); else on the bottom one.
[[nodiscard]] bool tradeOnTop(std::uint32_t frame);

// One DS frame. A screen that is done stays as it is.
void stepTrade(TradeScreen &screen);

}  // namespace pt::apps
