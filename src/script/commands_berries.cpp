// The berry trees' commands: what the engine does for each (docs/design/berries.md; script-commands/300-399.md,
// Commands 376-389). The tree is the one the script runs for, which whoever keeps the save gives in
// `Input::berryTree` and changes as asked.

#include <format>

#include "script/command_parts.h"

namespace pt::script {

namespace {

// What 387 makes of a tree, and what 384 reads of its moisture (script-commands/300-399.md, Commands 384 and 387).
constexpr std::uint8_t kPlantedStage = 1, kFullMoisture = 100, kDampMoisture = 50;
constexpr std::uint8_t kDry = 0, kDamp = 1, kWet = 2;
// The game record 387 counts and the score event 389 adds.
constexpr std::uint16_t kPlantedRecord = 4, kPickedEvent = 0;

// The tree as this script's changes not yet made leave it: the pick clears it, then the mulch is laid, then the last
// berry asked is planted.
Result<BerryTree> treeNow(Machine &m, std::uint16_t command) {
	if (!m.input().berryTree) {
		return fail(std::format("{} asks for the berry tree, and the person talked to has none here", command));
	}
	BerryTree tree = *m.input().berryTree;
	const ScriptState &s = m.state();
	if (s.berriesPicked) {
		tree = {};
	}
	if (s.mulchLaid) {
		tree.mulch = *s.mulchLaid;
	}
	if (!s.berriesPlanted.empty()) {
		tree.berry = s.berriesPlanted.back();
		tree.stage = kPlantedStage;
		tree.moisture = kFullMoisture;
		tree.ready = 0;
	}
	return tree;
}

using TreeRead = std::uint16_t (*)(const BerryTree &);

// 381-385: a variable, which gets what `read` takes of the tree.
Commands::Meaning readTree(std::uint16_t command, TreeRead read) {
	return [command, read](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		auto tree = treeNow(m, command);
		if (!tree) {
			return std::unexpected(tree.error());
		}
		auto set = setVariable(m.state(), *out, read(*tree));
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
}

std::uint16_t stageOf(const BerryTree &t) {
	return t.stage;
}

std::uint16_t berryItemOf(const BerryTree &t) {
	return t.berry == 0 ? 0 : static_cast<std::uint16_t>(kFirstBerryItem - 1 + t.berry);
}

std::uint16_t mulchItemOf(const BerryTree &t) {
	return t.mulch == 0 ? 0 : static_cast<std::uint16_t>(kFirstMulchItem - 1 + t.mulch);
}

std::uint16_t moistureLevelOf(const BerryTree &t) {
	return t.moisture == 0 ? kDry : t.moisture <= kDampMoisture ? kDamp : kWet;
}

std::uint16_t readyOf(const BerryTree &t) {
	return t.ready;
}

// 376: a byte, 0 for the bag on its Items pocket (the mulches), another for its Berries pocket. The script waits until
// the bag is left; 377 then gives the item picked.
Result<Flow> onBagPick(Machine &m) {
	auto mode = m.u8();
	if (!mode) {
		return std::unexpected(mode.error());
	}
	m.state().screen = *mode == 0 ? Screen::MulchBag : Screen::BerryBag;
	m.state().screenWords[0] = 0;
	m.state().screenFrames = 0;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 377: a variable, which gets the item 376's bag picked, 0 for none; the bag takes nothing.
Result<Flow> onItemPicked(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto set = setVariable(m.state(), *out, m.state().screenWords[0]);
	if (!set) {
		return std::unexpected(set.error());
	}
	m.state().screenWords[0] = 0;
	return Flow::Continue;
}

// 378: a pocket (a value, 0-7) and a variable, which gets 1 when the pocket holds any item, else 0.
Result<Flow> onPocketHolds(Machine &m) {
	auto pocket = values<1>(m);
	auto out = pocket.and_then([&](std::array<std::uint16_t, 1>) { return m.u16(); });
	if (!out) {
		return std::unexpected(out.error());
	}
	if ((*pocket)[0] >= kPockets) {
		return fail(std::format("378 asks about pocket {}, past the bag's {}", (*pocket)[0], kPockets));
	}
	if (!m.input().pocketHolds) {
		return fail("378 asks for the bag, and no bag is given here");
	}
	auto holds = m.input().pocketHolds(static_cast<std::uint8_t>((*pocket)[0]), m.state().items);
	if (!holds) {
		return fail(std::format("378: {}", holds.error().message));
	}
	auto set = setVariable(m.state(), *out, *holds ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 472: a variable: 1 when the bag's Berries pocket holds nothing, else 2 when the Poffin case is full, else 0.
Result<Flow> onPoffinHouseCheck(Machine &m) {
	constexpr std::uint8_t kBerryPocket = 4;
	constexpr std::uint16_t kReady = 0, kNoBerries = 1, kCaseFull = 2;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().pocketHolds || !m.input().poffinsHeld) {
		return fail("472 asks for the bag and the Poffin case, and they are not given here");
	}
	auto berries = m.input().pocketHolds(kBerryPocket, m.state().items);
	if (!berries) {
		return fail(std::format("472: {}", berries.error().message));
	}
	const std::size_t held = *m.input().poffinsHeld + m.state().poffinsMade.size();
	const std::uint16_t answer = !*berries ? kNoBerries : held >= kPoffinSlots ? kCaseFull : kReady;
	auto set = setVariable(m.state(), *out, answer);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 775 (script-commands/700-799.md, Command 775): a variable, which gets the Poffin case's free slots.
Result<Flow> onPoffinRoom(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().poffinsHeld) {
		return fail("775 asks for the Poffin case, and it is not given here");
	}
	const std::size_t held = *m.input().poffinsHeld + m.state().poffinsMade.size();
	const auto room = static_cast<std::uint16_t>(held >= kPoffinSlots ? 0 : kPoffinSlots - held);
	return setVariable(m.state(), *out, room).transform([] { return Flow::Continue; });
}

// A Poffin's kind from its flavours (tools/harness/script_poffin_fill.py): any flavour of kStrongFlavour or more makes
// kind 28; else none 27, one flavour i 6 i, two 5 times the stronger's index plus the other's (the lower index on a
// tie), three 25, and four or five 26.
std::uint8_t poffinKind(const std::array<std::uint8_t, kFlavours> &f) {
	constexpr std::uint8_t kStrongFlavour = 50, kStrong = 28, kNone = 27, kThree = 25, kMore = 26, kRow = 5;
	if (std::ranges::any_of(f, [](std::uint8_t v) { return v >= kStrongFlavour; })) {
		return kStrong;
	}
	std::vector<std::uint8_t> given;
	for (std::uint8_t i = 0; i < kFlavours; ++i) {
		if (f[i] != 0) {
			given.push_back(i);
		}
	}
	std::ranges::stable_sort(given, [&](std::uint8_t a, std::uint8_t b) { return f[a] > f[b]; });
	switch (given.size()) {
		case 0: return kNone;
		case 1: return static_cast<std::uint8_t>((kRow + 1) * given[0]);
		case 2: return static_cast<std::uint8_t>(kRow * given[0] + given[1]);
		case 3: return kThree;
		default: return kMore;
	}
}

// 649: a variable, five flavours and a smoothness (values, their low bytes kept). A Poffin of those goes to the case
// and the variable gets its kind; with the case full, nothing is made and the variable gets kCaseFull. A Poffin of no
// flavour gets three: each draw from the field generator sets flavour (draw % 5) to kDrawnFlavour, until three are set.
Result<Flow> onPoffinFill(Machine &m) {
	constexpr std::uint16_t kCaseFull = 0xFFFF;
	constexpr std::uint8_t kNoFlavourKind = 27, kDrawnFlavour = 2, kDrawnFlavours = 3;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto given = values<kFlavours + 1>(m);
	if (!given) {
		return std::unexpected(given.error());
	}
	if (!m.input().poffinsHeld) {
		return fail("649 asks for the Poffin case, and it is not given here");
	}
	std::array<std::uint8_t, kFlavours> f{};
	std::ranges::transform(std::span(*given).first(kFlavours), f.begin(),
						   [](std::uint16_t v) { return static_cast<std::uint8_t>(v); });
	std::uint16_t answer = kCaseFull;
	if (*m.input().poffinsHeld + m.state().poffinsMade.size() < kPoffinSlots) {
		const std::uint8_t kind = poffinKind(f);
		while (kind == kNoFlavourKind && std::ranges::count(f, kDrawnFlavour) < kDrawnFlavours) {
			auto draw = fieldDraw(m, "649");
			if (!draw) {
				return std::unexpected(draw.error());
			}
			f[*draw % kFlavours] = kDrawnFlavour;
		}
		m.state().poffinsMade.push_back(
				{kind, f[0], f[1], f[2], f[3], f[4], static_cast<std::uint8_t>((*given)[kFlavours]), 0});
		answer = kind;
	}
	auto set = setVariable(m.state(), *out, answer);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 386: an item (a value), the mulch to lay in the tree, or 0 for none. The game takes any item; the engine refuses one
// that is no mulch.
Result<Flow> onLayMulch(Machine &m) {
	auto item = values<1>(m);
	if (!item) {
		return std::unexpected(item.error());
	}
	const std::uint16_t v = (*item)[0];
	if (v != 0 && (v < kFirstMulchItem || v >= kFirstMulchItem + kMulches)) {
		return fail(std::format("386 with item {}: the mulches are items {}-{}", v, kFirstMulchItem,
								kFirstMulchItem + kMulches - 1));
	}
	m.state().mulchLaid = static_cast<std::uint8_t>(v == 0 ? 0 : v - kFirstMulchItem + 1);
	return Flow::Continue;
}

// 387: an item (a value), the berry to plant in the tree; game record 4 counts one more. The game takes any item; the
// engine refuses one that is not a berry, and more than kBerries at once.
Result<Flow> onPlantBerry(Machine &m) {
	auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!item) {
		return std::unexpected(item.error());
	}
	if (*item < kFirstBerryItem || *item >= kFirstBerryItem + kBerries) {
		return fail(std::format("387 with item {}: the berries are items {}-{}", *item, kFirstBerryItem,
								kFirstBerryItem + kBerries - 1));
	}
	auto &asked = m.state().berriesPlanted;
	if (asked.size() >= kBerries) {
		return fail(std::format("387: more than {} berries asked at once", kBerries));
	}
	if (auto counted = addToRecord(m, 387, kPlantedRecord, 1); !counted) {
		return counted;
	}
	asked.push_back(static_cast<std::uint8_t>(*item - kFirstBerryItem + 1));
	return Flow::Continue;
}

// 389: no operands. The tree's berries ready go to the bag, unchecked for room; score event 0 joins the score; the
// tree's record is cleared. The engine refuses a tree with no berry.
Result<Flow> onPickBerries(Machine &m) {
	auto tree = treeNow(m, 389);
	if (!tree) {
		return std::unexpected(tree.error());
	}
	if (tree->berry == 0) {
		return fail("389 at a berry tree with no berry");
	}
	if (auto scored = addScoreEvent(m, 389, kPickedEvent); !scored) {
		return scored;
	}
	if (tree->ready != 0) {
		m.state().items.push_back({berryItemOf(*tree), tree->ready, false});
	}
	m.state().berriesPlanted.clear();
	m.state().mulchLaid.reset();
	m.state().berriesPicked = true;
	return Flow::Continue;
}

}  // namespace

void addBerryCommands(Commands &c) {
	c.set(Command::BagPick, onBagPick);
	c.set(Command::ItemPicked, onItemPicked);
	c.set(Command::PocketHolds, onPocketHolds);
	c.set(Command::PatchStage, readTree(381, stageOf));
	c.set(Command::PatchBerry, readTree(382, berryItemOf));
	c.set(Command::PatchMulch, readTree(383, mulchItemOf));
	c.set(Command::PatchMoisture, readTree(384, moistureLevelOf));
	c.set(Command::PatchReady, readTree(385, readyOf));
	c.set(Command::LayMulch, onLayMulch);
	c.set(Command::PlantBerry, onPlantBerry);
	c.set(Command::PickBerries, onPickBerries);
	c.set(Command::PoffinHouseCheck, onPoffinHouseCheck);
	c.set(Command::PoffinFill, onPoffinFill);
	c.set(Command::PoffinRoom, onPoffinRoom);
}

}  // namespace pt::script
