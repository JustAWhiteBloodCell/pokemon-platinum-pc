#include "sim/honey.h"

#include <algorithm>
#include <format>
#include <limits>
#include <span>

#include "formats/encounters.h"
#include "fs/tree.h"

namespace pt::sim::honey {

namespace {

constexpr std::int32_t kWholeDay = 1440, kReadyBelow = 1080;
constexpr std::uint32_t kPercent = 0x290;  // a draw divided by it is 0-99
constexpr std::uint8_t kKeepBelow = 90;    // the same tree again: its group is kept below this
constexpr std::uint8_t kNone = 0, kCommon = 1, kBetter = 2, kRare = 3;  // the groups
constexpr std::size_t kFirstMember = 2;    // the lists' members of the archive
constexpr std::size_t kSpeciesCount = 493;  // species.md, Ids
constexpr std::uint32_t kLevelSpread = 0x1746;                          // a draw divided by it is 0-10
constexpr std::uint8_t kLowestLevel = 5, kHighestLevel = 15;

// The first row whose `below` is above the draw gives the value.
struct Row {
	std::uint8_t below = 0, value = 0;
};
constexpr std::array<Row, 3> kGroups{{{10, kNone}, {30, kBetter}, {100, kCommon}}};
constexpr std::array<Row, 4> kSpecialGroups{{{1, kRare}, {10, kNone}, {30, kCommon}, {100, kBetter}}};
constexpr std::array<Row, 6> kSlotRows{{{5, 5}, {10, 4}, {20, 3}, {40, 2}, {60, 1}, {100, 0}}};
// How the tree shakes, by group.
constexpr std::array<std::array<Row, 4>, 4> kShakes{{{{{1, 2}, {19, 1}, {99, 0}, {100, 3}}},
                                                     {{{19, 2}, {79, 1}, {99, 0}, {100, 3}}},
                                                     {{{75, 2}, {95, 1}, {96, 0}, {100, 3}}},
                                                     {{{5, 2}, {6, 1}, {7, 0}, {100, 3}}}}};

std::uint8_t percent(Lcg &field) { return static_cast<std::uint8_t>(field.next() / kPercent); }

std::uint8_t pick(std::span<const Row> rows, Lcg &field) {
	const std::uint8_t drawn = percent(field);
	return std::ranges::find_if(rows, [&](const Row &r) { return drawn < r.below; })->value;
}

}  // namespace

rom::Result<std::array<std::uint16_t, kSlots>> parseList(rom::Bytes member) {
	constexpr std::size_t kEntry = 4;
	if (member.size() < kSlots * kEntry) {
		return std::unexpected(rom::Error{"a honey tree's species are cut short"});
	}
	std::array<std::uint16_t, kSlots> out{};
	for (std::size_t n = 0; n < kSlots; ++n) {
		const std::uint32_t species = rom::le32(member, n * kEntry);
		if (species == 0 || species > kSpeciesCount) {
			return std::unexpected(rom::Error{std::format("a honey tree's species {} is {}, not a species", n, species)});
		}
		out[n] = static_cast<std::uint16_t>(species);
	}
	return out;
}

rom::Result<Tables> readTables(const rom::Image &image) {
	auto zones = rom::codeAt(image, kZoneTable, formats::honeyTrees * sizeof(std::uint32_t));
	if (!zones) {
		return std::unexpected(rom::Error{"the honey trees' zones: " + zones.error().message});
	}
	Tables out;
	for (std::size_t n = 0; n < out.zones.size(); ++n) {
		const std::uint32_t zone = rom::le32(*zones, n * sizeof(std::uint32_t));
		if (zone > std::numeric_limits<std::uint16_t>::max()) {
			return std::unexpected(rom::Error{std::format("honey tree {}'s zone is {:#x}", n, zone)});
		}
		out.zones[n] = static_cast<std::uint16_t>(zone);
	}
	for (std::size_t n = 0; n < kLists; ++n) {
		auto file = fs::Tree(image).member(formats::kGardenArchive, kFirstMember + n);
		auto list = file ? parseList(*file) : std::unexpected(file.error());
		if (!list) {
			return std::unexpected(list.error());
		}
		out.species[n] = *list;
	}
	return out;
}

std::optional<std::size_t> treeOf(const Zones &zones, std::uint16_t zone) {
	const auto at = std::ranges::find(zones, zone);
	return at == zones.end() ? std::nullopt : std::optional(static_cast<std::size_t>(at - zones.begin()));
}

Tree look(const formats::HoneyTree &tree) {
	return tree.minutes == 0 ? Tree::Bare : tree.minutes > kReadyBelow || tree.minutes < 0 ? Tree::Waiting : Tree::Ready;
}

std::array<std::size_t, 4> specialTrees(std::uint32_t trainerId) {
	std::array<std::size_t, 4> out{};
	for (std::size_t n = 0; n < out.size(); ++n) {
		std::size_t tree = (trainerId >> (8 * (out.size() - 1 - n)) & 0xFF) % formats::honeyTrees;
		const auto earlier = std::span(out).first(n);
		while (std::ranges::find(earlier, tree) != earlier.end()) {
			tree = (tree + 1) % formats::honeyTrees;
		}
		out[n] = tree;
	}
	return out;
}

void slather(formats::Honey &honey, std::size_t tree, std::uint32_t trainerId, Lcg &field) {
	formats::HoneyTree &t = honey.trees[tree];
	if (honey.last == tree && percent(field) < kKeepBelow) {
		t.minutes = kWholeDay;
		t.slot = pick(kSlotRows, field);
		t.shake = pick(kShakes[t.group % kShakes.size()], field);
		return;
	}
	const auto special = specialTrees(trainerId);
	const bool rare = std::ranges::find(special, tree) != special.end();
	t = {.group = rare ? pick(kSpecialGroups, field) : pick(kGroups, field)};
	if (t.group != kNone) {
		t.minutes = kWholeDay;
		t.slot = pick(kSlotRows, field);
		t.list = static_cast<std::uint8_t>(t.group - 1);
	}
	t.shake = pick(kShakes[t.group], field);
	honey.last = static_cast<std::uint8_t>(tree);
}

bool raisesLevels(std::uint8_t ability) {
	constexpr std::uint8_t kPressure = 0x2E, kHustle = 0x37, kVitalSpirit = 0x48;
	return ability == kPressure || ability == kHustle || ability == kVitalSpirit;
}

rom::Result<Met> meet(const Species &species, const formats::HoneyTree &tree, bool highLevels, Lcg &field) {
	if (tree.list >= kLists || tree.slot >= kSlots) {
		return std::unexpected(rom::Error{std::format("the honey tree's list {} or slot {} is past the tables", tree.list, tree.slot)});
	}
	Met met{species.at(tree.list).at(tree.slot), static_cast<std::uint8_t>(field.next() / kLevelSpread + kLowestLevel)};
	if (highLevels && (field.next() & 0x8000) != 0) {
		met.level = kHighestLevel;
	}
	return met;
}

void pass(formats::Honey &honey, std::uint32_t minutes) {
	for (formats::HoneyTree &t : honey.trees) {
		t.minutes = t.minutes <= 0 || static_cast<std::uint32_t>(t.minutes) <= minutes
						? 0
						: t.minutes - static_cast<std::int32_t>(minutes);
	}
}

}  // namespace pt::sim::honey
