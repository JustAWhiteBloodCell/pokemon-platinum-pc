#include <algorithm>
#include <format>
#include <limits>
#include <optional>
#include <utility>

#include "formats/save.h"

// Which copy of each block the game loads, and where the next save goes (docs/re/saves.md, Halves and blocks).
namespace pt::formats {
namespace {

using rom::le16, rom::le32;

constexpr std::size_t kSizeAt = 8, kMagicAt = 12, kIdAt = 16, kCrcAt = 18;
constexpr std::uint32_t kLastCount = std::numeric_limits<std::uint32_t>::max();

std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{std::move(message)}); }

SaveFooter footerAt(Bytes block, std::size_t at) {
	return {le32(block, at), le32(block, at + 4), le32(block, at + kSizeAt), le32(block, at + kMagicAt),
			le16(block, at + kIdAt), le16(block, at + kCrcAt)};
}

// Whether count `a` comes after `b`: 0 comes after the last u32, and no other pair wraps.
bool countAfter(std::uint32_t a, std::uint32_t b) {
	if ((a == 0 && b == kLastCount) || (a == kLastCount && b == 0)) {
		return a == 0;
	}
	return a > b;
}

bool footerAfter(const SaveFooter &a, const SaveFooter &b) {
	return a.first != b.first ? countAfter(a.first, b.first) : countAfter(a.second, b.second);
}

// One block's two copies: the halves of the newest valid one and of the other, if that is valid too.
struct Copies {
	std::array<Result<SaveFooter>, 2> footers;
	std::optional<std::size_t> newest, other;
};

Bytes copyOf(Bytes chip, std::size_t half, std::size_t id) {
	return chip.subspan(half * saveHalfSize + saveBlockOffset[id], saveBlockSize[id]);
}

Copies copiesOf(Bytes chip, std::size_t id) {
	Copies c{{readSaveFooter(copyOf(chip, 0, id), id), readSaveFooter(copyOf(chip, 1, id), id)}, {}, {}};
	const auto &[lower, upper] = c.footers;
	if (lower && upper) {
		c.newest = footerAfter(*upper, *lower) ? 1 : 0;
		c.other = 1 - *c.newest;
	} else if (lower || upper) {
		c.newest = upper ? 1 : 0;
	}
	return c;
}

// Whether the other half's copy of block `id` is damaged and its footer says it was saved after `chosen`.
bool damagedAfter(Bytes chip, std::size_t id, std::size_t half, const SaveFooter &chosen) {
	const Bytes other = copyOf(chip, 1 - half, id);
	const SaveFooter f = footerAt(other, other.size() - saveFooterSize);
	return f.magic == saveFooterMagic && f.block == id && !readSaveFooter(other, id) && footerAfter(f, chosen);
}

}  // namespace

Result<SaveFooter> readSaveFooter(Bytes block, std::size_t id) {
	if (id >= saveBlockSize.size()) {
		return fail(std::format("save: there is no block {}", id));
	}
	if (block.size() != saveBlockSize[id]) {
		return fail(std::format("save: block {} of {:#x} bytes, not {:#x}", id, block.size(), saveBlockSize[id]));
	}
	const std::size_t at = block.size() - saveFooterSize;
	const SaveFooter f = footerAt(block, at);
	if (f.magic != saveFooterMagic) {
		return fail(std::format("save: block {}'s footer has {:#x} where {:#x} belongs", id, f.magic, saveFooterMagic));
	}
	if (f.size != block.size() || f.block != id) {
		return fail(std::format("save: block {}'s footer names block {} of {:#x} bytes", id, f.block, f.size));
	}
	if (const std::uint16_t crc = saveCrc16(block.first(at)); crc != f.crc) {
		return fail(std::format("save: block {}'s CRC is {:#06x}, its footer says {:#06x}", id, crc, f.crc));
	}
	return f;
}

Result<SaveCopies> chooseSaveCopies(Bytes chip) {
	if (chip.size() < saveChipSize) {
		return fail(std::format("save: {:#x} bytes hold no two halves", chip.size()));
	}
	std::array<Copies, 2> blocks{copiesOf(chip, 0), copiesOf(chip, 1)};
	for (std::size_t id = 0; id < blocks.size(); ++id) {
		if (!blocks[id].newest) {
			return fail(std::format("save: no valid copy of block {} (lower half: {}; upper half: {})", id,
									blocks[id].footers[0].error().message,
									blocks[id].footers[1].error().message));
		}
	}
	SaveCopies out;
	out.halves = {*blocks[0].newest, *blocks[1].newest};
	const auto footer = [&](std::size_t id) { return *blocks[id].footers[out.halves[id]]; };
	const bool paired = footer(0).first == footer(1).first;
	if (blocks[0].other) {
		if (!paired) {
			out.halves[0] = *blocks[0].other;
			out.fallback = SaveFallback::Older;
		}
	} else if (blocks[1].other) {
		out.fallback = SaveFallback::Older;
		if (!paired) {
			out.halves[1] = *blocks[1].other;
			if (footer(0).first != footer(1).first) {
				return fail(std::format("save: block 0 is of save {}, and neither copy of block 1 is", footer(0).first));
			}
		}
	} else if (out.halves[0] != out.halves[1]) {
		out.fallback = SaveFallback::Older;
	}
	out.footers = {footer(0), footer(1)};
	for (std::size_t id = 0; id < blocks.size() && out.fallback == SaveFallback::None; ++id) {
		if (damagedAfter(chip, id, out.halves[id], out.footers[id])) {
			out.fallback = SaveFallback::Damaged;
		}
	}
	return out;
}

Result<void> putSaveBlocks(std::span<std::uint8_t> chip, const SaveCopies &from, Bytes state, Bytes storage) {
	const std::array<Bytes, 2> data{state, storage};
	for (std::size_t id = 0; id < data.size(); ++id) {
		if (chip.size() < saveChipSize || data[id].size() != saveBlockSize[id] - saveFooterSize) {
			return fail(std::format("save: block {} of {:#x} bytes for a chip of {:#x}", id, data[id].size(), chip.size()));
		}
	}
	const bool boxesChanged = !std::ranges::equal(storage, copyOf(chip, from.halves[1], 1).first(storage.size()));
	const std::uint32_t a = from.footers[0].first, b = from.footers[1].first;
	const bool both = boxesChanged || from.fallback == SaveFallback::Older || a != b;
	const std::uint32_t first = both ? (countAfter(b, a) ? b : a) + 1 : a;
	SaveCopies want = from;
	for (std::size_t id = 0; id < (both ? data.size() : 1); ++id) {
		want.halves[id] = 1 - from.halves[id];
		const auto block = chip.subspan(want.halves[id] * saveHalfSize + saveBlockOffset[id], saveBlockSize[id]);
		std::ranges::copy(data[id], block.begin());
		const auto put = [&](std::size_t at, std::uint32_t v, std::size_t bytes) {
			for (std::size_t i = 0; i < bytes; ++i) {
				block[data[id].size() + at + i] = static_cast<std::uint8_t>(v >> 8 * i);
			}
		};
		put(0, first, 4);
		put(4, from.footers[id].second + 1, 4);
		put(kSizeAt, static_cast<std::uint32_t>(saveBlockSize[id]), 4);
		put(kMagicAt, saveFooterMagic, 4);
		put(kIdAt, static_cast<std::uint32_t>(id), 2);
		put(kCrcAt, saveCrc16(data[id]), 2);
	}
	// The counts of a strange file could leave an old copy the newest: such a save is refused, not lost.
	const auto loads = chooseSaveCopies(chip);
	if (!loads || loads->halves != want.halves) {
		return fail(std::format("save: the footers' counts {} and {} leave an older copy in front of a new save", a, b));
	}
	return {};
}

}  // namespace pt::formats
