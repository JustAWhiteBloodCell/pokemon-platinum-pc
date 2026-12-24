// The zones' moving textures' table (formats/moving_texture.h): its rows, their rounds, and damaged files.
#include <array>
#include <cstring>

#include "formats/moving_texture.h"
#include "rom_fixture.h"

namespace {

using namespace pt;

constexpr std::size_t kRow = 52, kSteps = 16;

std::vector<std::uint8_t> table() {
	std::vector<std::uint8_t> out(4 + 2 * kRow, 0xFF);
	const std::uint32_t count = 2;
	std::memcpy(out.data(), &count, sizeof count);
	for (std::size_t k = 0; k < count; ++k) {
		std::uint8_t *row = &out[4 + k * kRow];
		std::memset(row, 0, kSteps);
		std::memcpy(row, k == 0 ? "pool" : "sixteen.letters!", k == 0 ? 4 : 16);
		const std::array<std::uint8_t, 6> steps{0, 3, 2, 1, 1, 4};
		std::memcpy(row + kSteps, steps.data(), k == 0 ? 6 : 2);
	}
	return out;
}

}  // namespace

int main() {
	const auto whole = table();
	const auto read = formats::readMovingTextures(whole);
	PT_CHECK(read.has_value() && read->size() == 2);
	if (read && read->size() == 2) {
		const auto &pool = (*read)[0];
		PT_CHECK(pool.name == "pool" && pool.steps.size() == 3);
		std::vector<int> shown;
		for (std::uint64_t f = 0; f < 24; f += 2) {
			shown.push_back(pool.pictureAt(f));
		}
		PT_CHECK((shown == std::vector<int>{0, 0, 0, 0, 2, 2, 1, 1, 1, 1, 1, 0}));
		PT_CHECK((*read)[1].name == "sixteen.letters!" && (*read)[1].pictureAt(100) == 0);
	}
	for (std::size_t size = 0; size < whole.size(); ++size) {
		PT_CHECK(!formats::readMovingTextures(std::span(whole).first(size)));
	}
	auto damaged = whole;
	damaged[4 + kSteps + 1] = 0;  // no time
	PT_CHECK(!formats::readMovingTextures(damaged));
	damaged = whole;
	damaged[4 + kSteps] = 0xFF;  // no picture
	PT_CHECK(!formats::readMovingTextures(damaged));
	damaged = whole;
	damaged[4] = 0;  // no name
	PT_CHECK(!formats::readMovingTextures(damaged));
	return test::finish("moving_texture_test");
}
