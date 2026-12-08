#include "script/score.h"

namespace pt::script {

Result<std::vector<std::uint16_t>> scorePoints(rom::Bytes arm9) {
	if (!rom::fits(arm9, kScorePoints.offset, sizeof(std::uint16_t) * kScoreEvents)) {
		return std::unexpected(Error{"608's points table lies outside the ARM9 code"});
	}
	std::vector<std::uint16_t> out;
	for (std::size_t i = 0; i < kScoreEvents; ++i) {
		out.push_back(rom::le16(arm9, kScorePoints.offset + sizeof(std::uint16_t) * i));
	}
	return out;
}

}  // namespace pt::script
