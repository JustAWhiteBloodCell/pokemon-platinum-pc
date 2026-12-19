#include <algorithm>

#include "formats/save.h"

// The Pokétch's save section 5 (script-commands/300-399.md, Commands 305-308), copied as stored.
namespace pt::formats {

Result<void> readWatch(Bytes block0, Save &s) {
	if (block0.size() < watchAt + watchBytes) {
		return std::unexpected(rom::Error{"save: block 0 ends before the Pokétch's section"});
	}
	std::ranges::copy(block0.subspan(watchAt, watchBytes), s.watch.begin());
	return {};
}

void writeWatch(std::uint8_t *block0, const Save &s) { std::ranges::copy(s.watch, block0 + watchAt); }

}  // namespace pt::formats
