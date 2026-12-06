// Message banks and the font on synthetic data built here; and, when PT_ROM names the player's ROM, every bank of it.

#include <cstdlib>

#include "formats/text.h"
#include "fs/tree.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;
using Words = std::vector<std::uint16_t>;

namespace {

constexpr std::size_t glyphs = 509;

// A bank as text.md lays it out: table and messages obfuscated with the seed and the message number.
Blob buildBank(const std::vector<Words> &messages, std::uint16_t seed) {
	Blob bank;
	test::append16(bank, static_cast<std::uint32_t>(messages.size()));
	test::append16(bank, seed);
	std::size_t offset = 4 + 8 * messages.size();
	for (std::size_t i = 0; i < messages.size(); ++i) {
		std::uint32_t key = seed * 0x2FDu * static_cast<std::uint32_t>(i + 1) & 0xFFFF;
		key |= key << 16;
		test::append32(bank, static_cast<std::uint32_t>(offset) ^ key);
		test::append32(bank, static_cast<std::uint32_t>(messages[i].size()) ^ key);
		offset += 2 * messages[i].size();
	}
	for (std::size_t i = 0; i < messages.size(); ++i) {
		std::uint32_t key = 0x91BD3u * static_cast<std::uint32_t>(i + 1) & 0xFFFF;
		for (std::uint16_t w : messages[i]) {
			test::append16(bank, w ^ key);
			key = (key + 0x493D) & 0xFFFF;
		}
	}
	return bank;
}

// 9-bit codes into the low 15 bits of words, ended by 0x1FF, the last word filled with ones.
Words pack(const Words &codes) {
	Words out{0xF100};
	std::uint32_t acc = 0;
	int bits = 0;
	auto put = [&](std::uint32_t code) {
		acc |= code << bits;
		bits += 9;
		while (bits >= 15) {
			out.push_back(static_cast<std::uint16_t>(acc & 0x7FFF));
			acc >>= 15;
			bits -= 15;
		}
	};
	for (std::uint16_t c : codes)
		put(c);
	put(0x1FF);
	if (bits > 0)
		out.push_back(static_cast<std::uint16_t>((acc | (0x7FFFu << bits)) & 0x7FFF));
	out.push_back(0xFFFF);
	return out;
}

const std::vector<Words> sample{
	{0x12B, 0x1DE, 0xE000, 0x12C, 0x25BC, 0xFFFF},
	{0xFFFE, 0x0101, 2, 3, 0, 0x145, 0xFFFE, 0xFF00, 1, 2, 0x25BD, 0xFFFF},
	{0xFFFF},
};

void readsBack() {
	auto bank = formats::readBank(buildBank(sample, 0x1234), glyphs);
	PT_CHECK(bank.has_value());
	if (!bank)
		return;
	PT_CHECK(bank->size() == 3);
	const auto &a = (*bank)[0].tokens;
	PT_CHECK(a.size() == 5 && a[0].code == 0x12B && a[2].kind == formats::Token::Kind::Layout &&
	         a[2].code == formats::text::newline && a[4].code == formats::text::pageWait);
	const auto &b = (*bank)[1].tokens;
	PT_CHECK(b.size() == 4 && b[0].kind == formats::Token::Kind::Command && b[0].code == 0x0101 &&
	         (b[0].params == Words{3, 0}) && b[2].code == 0xFF00 && (b[2].params == Words{2}));
	PT_CHECK((*bank)[2].tokens.empty());
}

void packed() {
	Words codes{0x12B, 0x145, 0x1DE, 0x1, 0x1FD};
	auto bank = formats::readBank(buildBank({pack(codes)}, 7), glyphs);
	PT_CHECK(bank && (*bank)[0].packed && (*bank)[0].tokens.size() == codes.size());
	if (bank)
		for (std::size_t i = 0; i < codes.size() && i < (*bank)[0].tokens.size(); ++i)
			PT_CHECK((*bank)[0].tokens[i].code == codes[i]);
	Words badFill = pack({0x12B});
	badFill[badFill.size() - 2] &= 0x3FFF;  // a zero among the ones after the end marker
	PT_CHECK(!formats::readBank(buildBank({badFill}, 7), glyphs));
	PT_CHECK(!formats::readBank(buildBank({{0x12B, 0xF100, 0x10, 0xFFFF}}, 7), glyphs));  // not at the start
	PT_CHECK(!formats::readBank(buildBank({{0xF100, 0x8000, 0xFFFF}}, 7), glyphs));  // top bit set
}

void refusesTruncated() {
	Blob bank = buildBank(sample, 99);
	for (std::size_t n = 0; n < bank.size(); ++n)
		PT_CHECK(!formats::readBank(Blob(bank.begin(), bank.begin() + static_cast<std::ptrdiff_t>(n)), glyphs));
}

void refusesCorrupt() {
	auto refused = [](const std::vector<Words> &messages) {
		return !formats::readBank(buildBank(messages, 5), glyphs).has_value();
	};
	PT_CHECK(refused({{0x12B}}));  // no end
	PT_CHECK(refused({{0x12B, 0xFFFF, 0x12B, 0xFFFF}}));  // FFFF inside
	PT_CHECK(refused({{0x0, 0xFFFF}}));  // code 0
	PT_CHECK(refused({{static_cast<std::uint16_t>(glyphs + 1), 0xFFFF}}));  // past the font
	PT_CHECK(refused({{0xFFFE, 0x0101, 5, 1, 0xFFFF}}));  // parameters past the end
	PT_CHECK(refused({{0xFFFE, 0x0101, 0xFFFF}}));  // command cut short
	Blob bank = buildBank(sample, 5);
	Blob extra = bank;
	extra.push_back(0);  // a byte past the last message
	PT_CHECK(!formats::readBank(extra, glyphs));
	Blob moved = bank;
	moved[4] ^= 2;  // first offset no longer where the table ends
	PT_CHECK(!formats::readBank(moved, glyphs));
	Blob huge = bank;
	test::put32(huge, 8, rom::le32(huge, 8) ^ 0x7FFF0000);  // length far past the bank
	PT_CHECK(!formats::readBank(huge, glyphs));
	Blob many = bank;
	test::put16(many, 0, 0xFFFF);  // table larger than the bank
	PT_CHECK(!formats::readBank(many, glyphs));
}

void font() {
	Blob data;
	for (std::uint32_t v : {16u, 16u + 64u * 2u, 2u})
		test::append32(data, v);
	data.insert(data.end(), {16, 16, 2, 2});
	Blob glyph(64, 0xFF);  // all value 3: background
	glyph[16 * 3 + 2 * 7] = 0x7F;  // bottom-right tile, last row: low byte of the word
	glyph[16 * 3 + 2 * 7 + 1] = 0xFF;  // first pixel (top two bits of the word) 3, ..., last pixel 3; see below
	data.insert(data.end(), glyph.begin(), glyph.end());
	Blob second(64, 0);
	second[0] = 0;
	second[1] = 0x40;  // word 0x4000: first pixel of the top-left tile is 1
	data.insert(data.end(), second.begin(), second.end());
	data.insert(data.end(), {7, 3});
	auto f = formats::readFont(data);
	PT_CHECK(f.has_value());
	if (!f)
		return;
	PT_CHECK(f->glyphs.size() == 2 && (f->widths == std::vector<std::uint8_t>{7, 3}));
	PT_CHECK(f->glyphs[1][0] == 1 && f->glyphs[1][1] == 0);
	// Word 0xFF7F: pixels 3,3,3,3,1,3,3,3 from the top bits down, in row 15, columns 8-15.
	PT_CHECK(f->glyphs[0][16 * 15 + 12] == 1 && f->glyphs[0][16 * 15 + 11] == 3);
	for (std::size_t n = 0; n < data.size(); ++n)
		PT_CHECK(!formats::readFont(Blob(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(n))));
	Blob wrong = data;
	test::put32(wrong, 8, 0x40000000);  // count far past the data
	PT_CHECK(!formats::readFont(wrong));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("text_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	fs::Tree tree(*image);
	auto fontData = tree.member("graphic/pl_font.narc", 0);
	auto f = fontData ? formats::readFont(*fontData) : std::unexpected(fontData.error());
	PT_CHECK(f.has_value() && f->glyphs.size() == 509);
	if (!f)
		return;
	std::size_t banks = 0, messages = 0, packedCount = 0;
	for (const char *archivePath : {"msgdata/pl_msg.narc", "msgdata/msg.narc"}) {
		auto archive = tree.archive(archivePath);
		PT_CHECK(archive.has_value());
		for (std::size_t i = 0; archive && i < archive->size(); ++i) {
			auto bank = formats::readBank(*archive->member(i), f->glyphs.size());
			PT_CHECK(bank.has_value());
			if (!bank) {
				std::fprintf(stderr, "%s %zu: %s\n", archivePath, i, bank.error().message.c_str());
				continue;
			}
			++banks;
			messages += bank->size();
			for (const auto &m : *bank)
				packedCount += m.packed;
		}
	}
	PT_CHECK(banks == 1348 && messages == 76264 && packedCount == 1735);
	std::printf("text_test: player's ROM: %zu banks, %zu messages, %zu packed\n", banks, messages, packedCount);
}

}  // namespace

int main() {
	readsBack();
	packed();
	refusesTruncated();
	refusesCorrupt();
	font();
	playersRom();
	return test::finish("text_test");
}
