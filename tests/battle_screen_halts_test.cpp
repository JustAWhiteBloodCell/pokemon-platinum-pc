// Why a battler does not move, on the battle screens (docs/design/battle-view.md, Halts).

#include <cstdint>
#include <utility>
#include <vector>

#include "apps/battle_screen_halts.h"
#include "battle_screen.h"
#include "rom_fixture.h"

namespace pt::battle_screen_test {

namespace {

using sim::battle::Halt;
using Kind = Halt::Kind;

constexpr std::uint16_t kTackle = 33, kUsed = 3 * kTackle;
constexpr std::uint16_t kFell = 30, kHurtItself = 797;

struct Shown {
	std::vector<std::uint16_t> lines, sounds;
	std::uint32_t frames = 0;
};

template <typename Beats>
Shown shownOf(const Beats &beats) {
	Shown out;
	for (const Beat &b : beats) {
		out.frames += b.frames;
		if (b.kind == Beat::Kind::Line) {
			out.lines.push_back(b.entry);
		} else if (b.kind == Beat::Kind::Sound) {
			out.sounds.push_back(static_cast<std::uint16_t>(b.number));
		}
	}
	return out;
}

Shown told(const std::vector<Halt> &halts, bool scene = true) {
	apps::Pacing pacing;
	if (!scene) {
		pacing.move = pacing.moveNoScene;
	}
	const auto d = data();
	const auto state = battle(sim::battle::Kind::Wild);
	apps::BattleScreen s = apps::openBattle(state, d, text(), pacing);
	s.beats.clear();
	sim::battle::Turn turn;
	turn.halts = halts;
	auto after = state;
	after.battlers[0].hp = halts.empty() || halts[0].kind != Kind::HurtsItself ? state.battlers[0].hp : halts[0].hp;
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	return shownOf(s.beats);
}

// Each cause has its line, by the battler's form, and its status's sound; with the battle scene off the line alone.
void causes() {
	struct Row {
		Kind kind;
		std::uint16_t line;
		std::uint16_t sound;
		std::size_t count;
	};
	const std::vector<Row> rows{
		{Kind::Frozen, 111, 2052, 2}, {Kind::Thaws, 114, 0, 0}, {Kind::Melts, 117, 0, 0}, {Kind::Loafs, 832, 0, 0},
		{Kind::Recharges, 360, 0, 0}, {Kind::Flinches, 181, 0, 0}, {Kind::Sleeps, 299, 2013, 1}, {Kind::Wakes, 302, 0, 0},
		{Kind::Disabled, 609, 0, 0}, {Kind::Taunted, 613, 0, 0}, {Kind::Dazed, 150, 2001, 4}, {Kind::ClearsUp, 153, 0, 0},
		{Kind::Paralysed, 130, 1970, 1}, {Kind::HeldByLove, 172, 0, 0},
	};
	for (const Row &row : rows) {
		for (const std::uint8_t b : {std::uint8_t{0}, std::uint8_t{1}}) {
			const Halt halt{.kind = row.kind, .battler = b, .move = kTackle};
			const Shown on = told({halt}), off = told({halt}, false);
			PT_CHECK(on.lines == std::vector{static_cast<std::uint16_t>(row.line + b)} && off.lines == on.lines);
			PT_CHECK(on.sounds == std::vector(row.count, row.sound) && off.sounds.empty());
		}
	}
	// In love: by whose line it is and with whom.
	PT_CHECK(told({{.kind = Kind::InLove, .battler = 0, .other = 1}}).lines == std::vector<std::uint16_t>{166});
	PT_CHECK(told({{.kind = Kind::InLove, .battler = 1, .other = 0}}).lines == std::vector<std::uint16_t>{168});
	// Its ability ends what Mold Breaker let land.
	PT_CHECK(told({{.kind = Kind::Soothed, .battler = 1, .cured = sim::battle::kParalysed}}).lines == std::vector<std::uint16_t>{741});
	// Frozen: 179 frames from its letters being out to the next step, as the game's.
	const Shown frozen = told({{.kind = Kind::Frozen}}), thawed = told({{.kind = Kind::Thaws}});
	PT_CHECK(frozen.frames - thawed.frames == 179 - 45);
}

// A hit on itself drains its bar, and one that leaves nothing fells it.
void itself() {
	const Halt dazed{.kind = Kind::Dazed};
	Halt hurt{.kind = Kind::HurtsItself, .hp = 5};
	PT_CHECK((told({hurt}).lines == std::vector<std::uint16_t>{kHurtItself}));
	hurt.hp = 0;
	const Shown fell = told({hurt});
	PT_CHECK((fell.lines == std::vector<std::uint16_t>{kHurtItself, kFell}));
	PT_CHECK((told({dazed}).lines == std::vector<std::uint16_t>{150}));
}

// In a double battle each halt stands at its place among the actions; a hit's thaw comes after the hit.
void inADouble() {
	const apps::Pacing pacing;
	const auto d = data();
	const auto one = battle(sim::battle::Kind::Trainer);
	auto state = one;
	state.count = sim::battle::kDoubleCount;
	state.battlers = {one.battlers[0], one.battlers[1], one.battlers[0], one.battlers[1]};
	apps::DoubleScreen s = apps::openDouble(state, d);
	s.beats.clear();
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .target = 3, .move = kTackle, .hit = true, .damage = 1, .thawed = true},
					{.battler = 2, .target = 1, .move = kTackle, .hit = false}};
	turn.halts = {{.kind = Kind::Wakes, .battler = 0, .before = 0}, {.kind = Kind::Paralysed, .battler = 1, .before = 1},
				  {.kind = Kind::Flinches, .battler = 3, .before = 2}};
	apps::playDoubleTurn(s, turn, state, d, text(), pacing);
	PT_CHECK((shownOf(s.beats).lines == std::vector<std::uint16_t>{302, kUsed, 116, 132, kUsed, 12, 183}));
}

// A berry that cures says what went, the sounds of eating it first; one line for a status and confusion at once.
void eaten() {
	const auto line = [](std::uint32_t cured, bool calmed, std::uint8_t b = 0) {
		const Shown shown = told({{.kind = Kind::Eats, .battler = b, .item = 1, .cured = cured, .calmed = calmed}});
		PT_CHECK(shown.lines.size() == 1 && (shown.sounds == std::vector<std::uint16_t>{2026, 2026, 1807}));
		return shown.lines.at(0);
	};
	using namespace sim::battle;
	PT_CHECK(line(kParalysed, false) == 875 && line(kPoisoned, false) == 878 && line(kBurned, false) == 881);
	PT_CHECK(line(kFreezeBit, false) == 884 && line(3, false) == 887 && line(0, true) == 890 && line(kPoisoned, true) == 896);
	PT_CHECK(line(kFreezeBit, false, 1) == 885 && told({{.kind = Kind::Eats, .item = 1, .calmed = true}}, false).sounds.empty());
}

// Heal Block's bar names the move after Heal Block itself.
void healBlocked() {
	PT_CHECK((told({{.kind = Kind::HealBlocked, .battler = 1, .move = kTackle}}).lines == std::vector<std::uint16_t>{1058}));
}

}  // namespace

void halts() {
	healBlocked();
	eaten();
	causes();
	itself();
	inADouble();
}

}  // namespace pt::battle_screen_test
