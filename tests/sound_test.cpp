// The sound readers on synthetic files built here: the archive, sequences, banks and wave archives on good, truncated
// and corrupt input, and ADPCM decoding. With PT_ROM set, every sequence, bank and wave archive of the player's sound
// archive is read.

#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "formats/sound.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "sound_fixture.h"

using namespace pt;
using test::Blob;
namespace snd = formats::sound;
namespace make = test::sound;

namespace {

make::Archive smallArchive() {
	make::Archive a;
	a.files.push_back(make::sequence({60, 100, 48, 0xFF}));
	a.files.push_back(make::bank({make::single(1, {})}));
	a.files.push_back(make::waveArchive({make::squareWave(4)}));
	a.sequences.push_back({0, 0, 100});
	a.banks.push_back({1, {0, 0xFFFF, 0xFFFF, 0xFFFF}});
	a.waveArchives.push_back(2);
	return a;
}

void readsArchive() {
	const Blob b = make::archive(smallArchive());
	auto a = snd::Archive::read(b);
	PT_CHECK(a.has_value());
	if (!a)
		return;
	PT_CHECK(a->fileCount() == 3);
	PT_CHECK(a->sequences().size() == 1 && a->sequences()[0] && a->sequences()[0]->volume == 100);
	PT_CHECK(a->banks().size() == 1 && a->banks()[0]->waveArchives[0] == 0 && a->banks()[0]->waveArchives[1] == 0xFFFF);
	PT_CHECK(a->waveArchives().size() == 1 && *a->waveArchives()[0] == 2);
	auto seq = a->file(0);
	PT_CHECK(seq.has_value() && snd::readSequence(*seq).has_value());
	PT_CHECK(!a->file(3).has_value());
}

void refusesBadArchive() {
	const Blob good = make::archive(smallArchive());
	for (std::size_t n = 0; n < good.size(); n += 7) {
		PT_CHECK(!snd::Archive::read(Blob(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n))).has_value());
	}
	// A sequence naming a bank that does not exist, and a file past the FAT.
	make::Archive a = smallArchive();
	a.sequences[0].bank = 5;
	PT_CHECK(!snd::Archive::read(make::archive(a)).has_value());
	a = smallArchive();
	a.waveArchives[0] = 9;
	PT_CHECK(!snd::Archive::read(make::archive(a)).has_value());
	// Every byte flipped: reading may fail but never reads out of bounds (the sanitizers watch).
	for (std::size_t at = 0; at < good.size(); ++at) {
		Blob bad = good;
		bad[at] ^= 0xA5;
		if (auto r = snd::Archive::read(bad)) {
			for (std::size_t i = 0; i < r->fileCount(); ++i) {
				if (auto f = r->file(i)) {
					(void)snd::readSequence(*f);
					(void)snd::readBank(*f);
					(void)snd::readWaveArchive(*f);
				}
			}
		}
	}
}

void readsBank() {
	make::Sound low{.wave = 1, .baseKey = 48, .pan = 10};
	make::Sound high{.wave = 2, .slot = 1, .baseKey = 72, .pan = 100};
	const Blob b = make::bank({
		make::single(1, {.wave = 3, .attack = 100}),
		{},
		make::single(2, {.wave = 4}),
		make::single(3, {}),
		make::split({{59, low}, {127, high}}),
		make::drums(36, {low, high}),
	});
	auto bank = snd::readBank(b);
	PT_CHECK(bank.has_value());
	if (!bank)
		return;
	PT_CHECK(bank->instruments.size() == 6);
	const auto &in = bank->instruments;
	PT_CHECK(in[0].soundFor(0)->kind == snd::SoundKind::Wave && in[0].soundFor(127)->wave == 3 &&
			 in[0].soundFor(60)->attack == 100);
	PT_CHECK(in[1].soundFor(60) == nullptr);
	PT_CHECK(in[2].soundFor(60)->kind == snd::SoundKind::Square && in[2].soundFor(60)->wave == 4);
	PT_CHECK(in[3].soundFor(60)->kind == snd::SoundKind::Noise);
	PT_CHECK(in[4].soundFor(59)->wave == 1 && in[4].soundFor(60)->wave == 2 && in[4].soundFor(60)->slot == 1);
	PT_CHECK(in[5].soundFor(35) == nullptr && in[5].soundFor(36)->pan == 10 && in[5].soundFor(37)->pan == 100 &&
			 in[5].soundFor(38) == nullptr);

	for (std::size_t n = 0; n < b.size(); ++n) {
		PT_CHECK(!snd::readBank(Blob(b.begin(), b.begin() + static_cast<std::ptrdiff_t>(n))).has_value());
	}
	// Corrupt: a square duty over 6, a value of 128, an unknown type, key split tops that fall.
	PT_CHECK(!snd::readBank(make::bank({make::single(2, {.wave = 7})})).has_value());
	PT_CHECK(!snd::readBank(make::bank({make::single(1, {.release = 128})})).has_value());
	PT_CHECK(!snd::readBank(make::bank({{5, Blob(10, 0)}})).has_value());
	PT_CHECK(!snd::readBank(make::bank({make::split({{80, low}, {70, high}})})).has_value());
	PT_CHECK(!snd::readBank(make::bank({make::single(1, {.slot = 4})})).has_value());
}

void readsSequence() {
	auto s = snd::readSequence(make::sequence({0xFE, 1, 0, 0xFF}));
	PT_CHECK(s.has_value() && s->events == (std::vector<std::uint8_t>{0xFE, 1, 0, 0xFF}));
	Blob bad = make::sequence({0xFF});
	test::put32(bad, 24, 32);
	PT_CHECK(!snd::readSequence(bad).has_value());
	PT_CHECK(!snd::readSequence(make::file("SSEQ", {})).has_value());
	PT_CHECK(!snd::readSequence(make::bank({})).has_value());  // another kind of file
	const Blob good = make::sequence({0xFF});
	for (std::size_t n = 0; n < good.size(); ++n) {
		PT_CHECK(!snd::readSequence(Blob(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n))).has_value());
	}
}

void readsWaves() {
	make::Wave pcm8{.loops = true, .rate = 16384, .loopStartWords = 1, .data = {0x01, 0x7F, 0x80, 0xFF, 1, 2, 3, 4}};
	make::Wave pcm16{.encoding = 1, .data = {0x34, 0x12, 0x00, 0x80}};
	// ADPCM: head (sample 100, index 0), then one word of codes: +7 steps and -7 steps alternating.
	make::Wave adpcm{.encoding = 2, .loops = true, .loopStartWords = 1, .data = {100, 0, 0, 0, 0xF7, 0xF7, 0x07, 0x00}};
	const Blob b = make::waveArchive({pcm8, pcm16, adpcm});
	auto waves = snd::readWaveArchive(b);
	PT_CHECK(waves.has_value());
	if (!waves)
		return;
	PT_CHECK(waves->size() == 3);
	const snd::Wave &a = (*waves)[0];
	PT_CHECK(a.encoding == snd::Encoding::Pcm8 && a.loops && a.rate == 16384 && a.timer == 16756991 / 16384);
	PT_CHECK(a.samples.size() == 8 && a.samples[0] == 256 && a.samples[1] == 127 * 256 && a.samples[2] == -128 * 256 &&
			 a.samples[3] == -256);
	PT_CHECK(a.loopStart == 4 && a.loopLength == 4);
	const snd::Wave &p = (*waves)[1];
	PT_CHECK(p.samples == (std::vector<std::int16_t>{0x1234, -0x8000}) && !p.loops);
	const snd::Wave &d = (*waves)[2];
	PT_CHECK(d.encoding == snd::Encoding::Adpcm && d.samples.size() == 8 && d.loopStart == 0 && d.loopLength == 8);
	// Step 7 with code 7: 7/8 + 7/4 + 7/2 + 7 = 0 + 1 + 3 + 7 in integer shifts = 11; the index rises by 8.
	PT_CHECK(d.samples[0] == 111);
	// Code F: the same size, downward, from step 16 (index 8): 2 + 4 + 8 + 16 = 30.
	PT_CHECK(d.samples[1] == 81);

	for (std::size_t n = 0; n < b.size(); ++n) {
		PT_CHECK(!snd::readWaveArchive(Blob(b.begin(), b.begin() + static_cast<std::ptrdiff_t>(n))).has_value());
	}
	PT_CHECK(!snd::readWaveArchive(make::waveArchive({{.encoding = 3, .data = Blob(4, 0)}})).has_value());
	// A rate of 0, set by hand: the fixture divides by the rate for the timer.
	Blob zeroRate = make::waveArchive({{.data = Blob(4, 0)}});
	test::put16(zeroRate, 60 + 4 + 2, 0);
	PT_CHECK(!snd::readWaveArchive(zeroRate).has_value());
	// An ADPCM wave whose loop would start inside its head, and a head with a step index over 88.
	PT_CHECK(!snd::readWaveArchive(make::waveArchive({{.encoding = 2, .data = Blob(8, 0)}})).has_value());
	PT_CHECK(!snd::decodeAdpcm(Blob{0, 0, 89, 0}).has_value());
	PT_CHECK(!snd::decodeAdpcm(Blob{0, 0, 0}).has_value());
	// Decoding clamps at the ends of 16 bits.
	auto loud = snd::decodeAdpcm(Blob{0xFF, 0x7F, 88, 0, 0x77});
	PT_CHECK(loud && (*loud)[0] == 0x7FFF && (*loud)[1] == 0x7FFF);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("sound_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	const pt::fs::Tree tree(*image);
	auto data = tree.file("data/sound/pl_sound_data.sdat");
	PT_CHECK(data.has_value());
	if (!data)
		return;
	auto a = snd::Archive::read(*data);
	PT_CHECK(a.has_value());
	if (!a)
		return;
	std::set<std::size_t> sequences, banks, waveArchives;
	std::size_t refused = 0, ending = 0, endless = 0, unmeasured = 0;
	for (const auto &s : a->sequences()) {
		if (s && sequences.insert(s->file).second) {
			auto f = a->file(s->file);
			auto sequence = f ? snd::readSequence(*f) : std::unexpected(f.error());
			refused += !sequence;
			if (sequence) {
				auto n = snd::updatesToEnd(*sequence);
				(n ? (*n ? ending : endless) : unmeasured) += 1;
			}
		}
	}
	for (const auto &b : a->banks()) {
		if (b && banks.insert(b->file).second) {
			auto f = a->file(b->file);
			refused += !(f && snd::readBank(*f));
		}
	}
	for (const auto &w : a->waveArchives()) {
		if (w && waveArchives.insert(*w).second) {
			auto f = a->file(*w);
			refused += !(f && snd::readWaveArchive(*f));
		}
	}
	PT_CHECK(refused == 0);
	PT_CHECK(sequences.size() == 967 && banks.size() == 521 && waveArchives.size() == 521);
	std::printf("sound_test: player's ROM: %zu sequences, %zu banks, %zu wave archives; %zu refused\n",
				sequences.size(), banks.size(), waveArchives.size(), refused);
	std::printf("sound_test: lengths: %zu sequences end, %zu never end, %zu are not timed alone (a value known only as "
				"they play, or a note held until its wave ends)\n", ending, endless,
				unmeasured);
}

}  // namespace

// How many updates a sequence plays: the first tick in the first update, a tick for each 240 of tempo, the end at the
// tick its last track reads its end (sound.md, Length).
void measuresLength() {
	// The updates; -1 for a sequence that never ends, -2 for an error.
	const auto updates = [](std::vector<std::uint8_t> events) -> std::int64_t {
		auto n = snd::updatesToEnd(snd::Sequence{std::move(events)});
		return !n ? -2 : *n ? std::int64_t{**n} : -1;
	};
	// A note of 48 ticks at tempo 120: a tick every other update, the end at tick 48.
	PT_CHECK(updates({60, 100, 48, 0xFF}) == 97);
	// At tempo 240, a tick an update.
	PT_CHECK(updates({0xE1, 240, 0, 60, 100, 48, 0xFF}) == 49);
	PT_CHECK(updates({0xE1, 240, 0, 0x80, 10, 0xFF}) == 11);
	// A length of two bytes: 0x81 0x00 is 128.
	PT_CHECK(updates({0xE1, 240, 0, 0x80, 0x81, 0x00, 0xFF}) == 129);
	// The longest track decides; a track opened after the one that opens it starts in the same tick.
	PT_CHECK(updates({0xE1, 240, 0, 0xFE, 3, 0, 0x93, 1, 15, 0, 0, 60, 100, 10, 0xFF, 60, 100, 30, 0xFF}) ==
			 std::optional<std::uint32_t>{31});
	// With note wait off a note does not hold its track.
	PT_CHECK(updates({0xE1, 240, 0, 0xC7, 0, 60, 100, 50, 0x80, 5, 0xFF}) == 6);
	// A call and its return.
	PT_CHECK(updates({0xE1, 240, 0, 0x95, 8, 0, 0, 0xFF, 0x80, 3, 0xFD}) == 4);
	// A note of length 0 holds its track until its wave ends: 10 updates' cycles from the note's update, at tempo 240
	// the end at the first tick in or after update 11; a wave that loops never ends; with no waves, an error.
	const auto held = [](std::optional<std::uint64_t> cycles, bool waves = true) -> std::int64_t {
		snd::NoteCycles timing;
		if (waves)
			timing = [cycles](std::uint16_t program, std::uint8_t key) -> rom::Result<std::optional<std::uint64_t>> {
				PT_CHECK(program == 3 && key == 62);
				return cycles;
			};
		auto n = snd::updatesToEnd(snd::Sequence{{0xE1, 240, 0, 0x81, 3, 0xC3, 2, 60, 100, 0, 0xFF}}, timing);
		return !n ? -2 : *n ? std::int64_t{**n} : -1;
	};
	PT_CHECK(held(10ull * snd::updateCycles) == 11);
	PT_CHECK(held(10ull * snd::updateCycles + 1) == 12);
	PT_CHECK(held(std::nullopt) == -1);
	PT_CHECK(held(0, false) == -2);
	// A loop, one with no wait in it, and a tempo of 0, never end.
	PT_CHECK(updates({0x80, 5, 0x94, 0, 0, 0}) == -1);
	PT_CHECK(updates({0x94, 0, 0, 0}) == -1);
	PT_CHECK(updates({0xE1, 0, 0, 60, 100, 1, 0xFF}) == -1);
	// Errors: a random or variable value, a command past the end, a command with no known timing, calls over 3 deep.
	PT_CHECK(updates({0xA0, 0x80, 1, 0, 5, 0, 0xFF}) == -2);
	PT_CHECK(updates({0xA1, 0x80, 0, 0xFF}) == -2);
	PT_CHECK(updates({60, 100}) == -2);
	PT_CHECK(updates({0x80, 0x85}) == -2);
	PT_CHECK(updates({0xF0, 0xFF}) == -2);
	PT_CHECK(updates({0x95, 0, 0, 0}) == -2);
}

int main() {
	readsArchive();
	refusesBadArchive();
	readsBank();
	readsSequence();
	readsWaves();
	measuresLength();
	playersRom();
	return test::finish("sound_test");
}
