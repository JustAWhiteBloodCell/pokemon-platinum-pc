// The offline sequence player on synthetic songs built here: timing, determinism whatever the buffer size, pan,
// instruments of each kind, calls, and errors for what it does not play. With PT_ROM set, the start of every sequence
// of the player's sound archive is played and none may fail.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "audio/player.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "sound_fixture.h"

using namespace pt;
using test::Blob;
namespace snd = formats::sound;
namespace make = test::sound;

namespace {

// A song from events, with a bank of: 0 a looping wave, 1 a square wave, 2 noise, 3 a wave panned hard left.
struct Fixture {
	audio::LoadedSong loaded;

	explicit Fixture(const Blob &events) {
		loaded.sequence = *snd::readSequence(make::sequence(events));
		loaded.bank = *snd::readBank(make::bank({
			make::single(1, {}),
			make::single(2, {.wave = 3, .baseKey = 69}),
			make::single(3, {.baseKey = 69}),
			make::single(1, {.pan = 0}),
		}));
		loaded.waves[0] = *snd::readWaveArchive(make::waveArchive({make::squareWave(16)}));
	}
	audio::Song song() const { return loaded.song(); }
};

std::vector<std::int16_t> play(const audio::Song &song, std::size_t samples, std::uint32_t seed = 0,
							   std::size_t chunk = 0) {
	audio::Player player(song, seed);
	std::vector<std::int16_t> out(samples * 2);
	if (chunk == 0)
		chunk = samples;
	for (std::size_t at = 0; at < samples; at += chunk) {
		const std::size_t n = std::min(chunk, samples - at);
		PT_CHECK(player.render(std::span(out).subspan(at * 2, n * 2)).has_value());
	}
	return out;
}

bool silent(std::span<const std::int16_t> s) {
	return std::all_of(s.begin(), s.end(), [](std::int16_t v) { return v == 0; });
}

// The first stereo frame that is not silent, or the frame count.
std::size_t firstSound(std::span<const std::int16_t> s) {
	const auto it = std::find_if(s.begin(), s.end(), [](std::int16_t v) { return v != 0; });
	return static_cast<std::size_t>(it - s.begin()) / 2;
}

constexpr std::size_t kSecond = audio::kSampleRate;

void emptySong() {
	Fixture f({0xFF});
	audio::Player player(f.song());
	std::vector<std::int16_t> out(800);
	PT_CHECK(player.render(out).has_value());
	PT_CHECK(silent(out));
	PT_CHECK(player.finished());
}

void playsNoteForItsLength() {
	// Program 0, key 60 for 48 ticks, then the end.
	Fixture f({0x81, 0, 60, 127, 48, 0xFF});
	audio::Player player(f.song());
	std::vector<std::int16_t> out(kSecond * 2);
	PT_CHECK(player.render(out).has_value());
	// 192 updates in a second at tempo 120 add 120 each; a tick passes at every 240: 96 ticks.
	PT_CHECK(player.ticks() == 96);
	// The first tick is at the second update, 171 samples in.
	PT_CHECK(firstSound(out) > 0 && firstSound(out) <= 172);
	PT_CHECK(!silent(std::span(out).subspan(0, kSecond / 2)));
	// The note ends after 48 ticks, half a second, and its release (127) is immediate.
	PT_CHECK(silent(std::span(out).subspan(kSecond + kSecond / 8)));
	PT_CHECK(player.finished());
}

void holdsLengthZeroUntilWaveEnds() {
	// Program 0 plays a one-shot wave of a second (8,192 samples at its key); its note of length 0 holds the track
	// until the wave ends, then program 1's square plays for 48 ticks, half a second (sound.md, Cries).
	Fixture f({0x81, 0, 60, 127, 0, 0x81, 1, 69, 127, 48, 0xFF});
	f.loaded.waves[0] = *snd::readWaveArchive(make::waveArchive({make::squareWave(2048, false)}));
	audio::Player player(f.song());
	std::vector<std::int16_t> out((kSecond + kSecond / 4) * 2);  // stereo
	PT_CHECK(player.render(std::span(out)).has_value());
	PT_CHECK(!player.finished());
	std::vector<std::int16_t> rest(kSecond * 2);
	PT_CHECK(player.render(std::span(rest)).has_value());
	PT_CHECK(player.finished());
}

void restsBeforeNote() {
	// A rest of 96 ticks, one second, then a note.
	Fixture f({0x80, 0x60, 60, 127, 24, 0xFF});
	const auto out = play(f.song(), kSecond * 2);
	const std::size_t first = firstSound(out);
	PT_CHECK(first >= kSecond - 200 && first <= kSecond + 200);
}

void tempoScalesTime() {
	// Tempo 240: the 96-tick rest takes half a second.
	Fixture f({0xE1, 240, 0, 0x80, 0x60, 60, 127, 24, 0xFF});
	const std::size_t first = firstSound(play(f.song(), kSecond));
	PT_CHECK(first >= kSecond / 2 - 200 && first <= kSecond / 2 + 200);
}

void sameWhateverTheBufferSize() {
	Fixture f({0xC7, 0, 60, 100, 30, 0xC0, 20, 64, 90, 40, 0x80, 30, 0x81, 1, 69, 127, 20, 0xFF});
	const auto whole = play(f.song(), kSecond);
	PT_CHECK(!silent(whole));
	PT_CHECK(play(f.song(), kSecond, 0, 1) == whole);
	PT_CHECK(play(f.song(), kSecond, 0, 7) == whole);
	PT_CHECK(play(f.song(), kSecond, 0, 1000) == whole);
}

void pans() {
	Fixture hardLeft({0xC0, 0, 60, 127, 24, 0xFF});
	const auto out = play(hardLeft.song(), kSecond / 4);
	bool left = false, right = false;
	for (std::size_t i = 0; i < out.size(); i += 2) {
		left = left || out[i] != 0;
		right = right || out[i + 1] != 0;
	}
	PT_CHECK(left && !right);
	Fixture soundPan({0x81, 3, 60, 127, 24, 0xFF});
	PT_CHECK(play(soundPan.song(), kSecond / 4) == out);
}

void squareAndNoise() {
	Fixture square({0x81, 1, 69, 127, 24, 0xFF});
	Fixture noise({0x81, 2, 69, 127, 24, 0xFF});
	const auto a = play(square.song(), kSecond / 4), b = play(noise.song(), kSecond / 4);
	PT_CHECK(!silent(a) && !silent(b) && a != b);
	// A square wave of key 69 is 440 Hz: about 110 rising edges in a quarter second.
	std::size_t edges = 0;
	for (std::size_t i = 2; i < a.size(); i += 2) {
		edges += a[i - 2] <= 0 && a[i] > 0;
	}
	PT_CHECK(edges >= 105 && edges <= 115);
}

// tune() lowers every note and moves every pan: an octave down halves the square wave's edges, and a pan of -64
// leaves only the left.
void tunes() {
	Fixture square({0x81, 1, 69, 127, 24, 0xFF});
	audio::Player player(square.song());
	player.tune(static_cast<std::int16_t>(-12 * audio::kPitchPerSemitone), -64);
	std::vector<std::int16_t> out(kSecond / 4 * 2);
	PT_CHECK(player.render(out).has_value());
	std::size_t edges = 0;
	bool right = false;
	for (std::size_t i = 2; i < out.size(); i += 2) {
		edges += out[i - 2] <= 0 && out[i] > 0;
		right = right || out[i + 1] != 0;
	}
	PT_CHECK(edges >= 50 && edges <= 58 && !right);
}

// Mono puts a hard-left channel at the centre: both sides sound, about equally (play-audio.md, Mono).
void mono() {
	Fixture hardLeft({0xC0, 0, 60, 127, 24, 0xFF});
	audio::Player player(hardLeft.song());
	player.setMono(true);
	std::vector<std::int16_t> out(kSecond / 4 * 2);
	PT_CHECK(player.render(out).has_value());
	double left = 0, right = 0;
	for (std::size_t i = 0; i < out.size(); i += 2) {
		left += std::abs(out[i]);
		right += std::abs(out[i + 1]);
	}
	PT_CHECK(left > 0 && right > 0.95 * left && right < 1.05 * left);
}

void callsAndReturns() {
	// Call a note at 8 twice, then end; the subroutine returns with FD.
	Fixture called({0x95, 9, 0, 0, 0x95, 9, 0, 0, 0xFF, 60, 127, 24, 0xFD});
	Fixture inline_({60, 127, 24, 60, 127, 24, 0xFF});
	PT_CHECK(play(called.song(), kSecond) == play(inline_.song(), kSecond));
	// More calls in a row than the stack holds.
	Fixture deep({0x95, 4, 0, 0, 0x95, 4, 0, 0});
	audio::Player player(deep.song());
	std::vector<std::int16_t> out(400);
	PT_CHECK(!player.render(out).has_value());
}

void opensTracks() {
	// Track 0 opens track 1 at 9 and plays with it: two notes at once are louder than one.
	Fixture two({0x93, 1, 9, 0, 0, 60, 100, 24, 0xFF, 60, 100, 24, 0xFF});
	Fixture one({60, 100, 24, 0xFF});
	const auto a = play(two.song(), kSecond / 4), b = play(one.song(), kSecond / 4);
	PT_CHECK(*std::max_element(a.begin(), a.end()) > *std::max_element(b.begin(), b.end()));
}

void randomIsSeeded() {
	// A rest of 1 to 200 ticks, at random, then a note.
	Fixture f({0xA0, 0x80, 1, 0, 200, 0, 60, 127, 24, 0xFF});
	PT_CHECK(play(f.song(), kSecond * 3, 7) == play(f.song(), kSecond * 3, 7));
	const std::size_t first = firstSound(play(f.song(), kSecond * 3, 7));
	PT_CHECK(first >= kSecond / 96 && first <= kSecond * 200 / 96 + 200);
}

void refusesWhatItDoesNotPlay() {
	Fixture unknown({0xB0, 0, 1, 0, 0xFF});
	audio::Player player(unknown.song());
	std::vector<std::int16_t> out(400, 1);
	auto r = player.render(out);
	PT_CHECK(!r.has_value() && r.error().message.find("0xb0") != std::string::npos);
	PT_CHECK(silent(out));
	std::fill(out.begin(), out.end(), std::int16_t{1});
	PT_CHECK(!player.render(out).has_value() && silent(out));

	Fixture loop({0x94, 0, 0, 0});
	audio::Player looping(loop.song());
	PT_CHECK(!looping.render(out).has_value());
	Fixture pastEnd({60, 127});
	audio::Player cut(pastEnd.song());
	PT_CHECK(!cut.render(out).has_value());
	Fixture noWaves({60, 127, 24, 0xFF});
	noWaves.loaded.waves[0].reset();
	audio::Player missing(noWaves.song());
	PT_CHECK(!missing.render(out).has_value());
}

void loadsFromArchive() {
	make::Archive a;
	a.files.push_back(make::sequence({60, 127, 24, 0xFF}));
	a.files.push_back(make::bank({make::single(1, {})}));
	a.files.push_back(make::waveArchive({make::squareWave(16)}));
	a.sequences.push_back({0, 0, 127});
	a.banks.push_back({1, {0, 0xFFFF, 0xFFFF, 0xFFFF}});
	a.waveArchives.push_back(2);
	const Blob b = make::archive(a);
	auto archive = snd::Archive::read(b);
	PT_CHECK(archive.has_value());
	if (!archive)
		return;
	auto loaded = audio::loadSong(*archive, 0);
	PT_CHECK(loaded.has_value() && loaded->waves[0].has_value() && !loaded->waves[1].has_value());
	if (loaded)
		PT_CHECK(!silent(play(loaded->song(), kSecond / 8)));
	PT_CHECK(!audio::loadSong(*archive, 1).has_value());

	a.banks[0].waves[1] = 3;  // a wave archive record that does not exist
	const Blob bad = make::archive(a);
	auto badArchive = snd::Archive::read(bad);
	PT_CHECK(badArchive && !audio::loadSong(*badArchive, 0).has_value());
}

void writesWav() {
	const std::vector<std::int16_t> s{1, -1, 0x1234, -0x8000};
	const auto w = audio::wav(s);
	PT_CHECK(w.size() == 44 + 8);
	PT_CHECK(std::string(w.begin(), w.begin() + 4) == "RIFF" && std::string(w.begin() + 8, w.begin() + 12) == "WAVE");
	PT_CHECK(w[24] == 0x00 && w[25] == 0x80 && w[44] == 1 && w[46] == 0xFF && w[50] == 0x00 && w[51] == 0x80);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("audio_test: PT_ROM not set, the player's ROM is not played\n");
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
	auto archive = snd::Archive::read(*data);
	PT_CHECK(archive.has_value());
	if (!archive)
		return;
	// The first second of each: the commands a sequence starts with are played. Banks and wave archives are read
	// once each, as many sequences share them.
	std::map<std::uint16_t, snd::Bank> banks;
	std::map<std::uint16_t, std::vector<snd::Wave>> waves;
	std::size_t played = 0, failed = 0;
	std::vector<std::int16_t> out(kSecond * 2);
	for (std::size_t i = 0; i < archive->sequences().size(); ++i) {
		const auto &info = archive->sequences()[i];
		if (!info)
			continue;
		const snd::BankInfo &bankInfo = *archive->banks()[info->bank];
		// The readers' own test reads every file; here they are taken as read.
		auto sequence = snd::readSequence(*archive->file(info->file));
		PT_CHECK(sequence.has_value());
		if (!sequence)
			continue;
		if (!banks.contains(bankInfo.file))
			banks[bankInfo.file] = *snd::readBank(*archive->file(bankInfo.file));
		audio::Song song{&*sequence, &banks[bankInfo.file], {}, info->volume};
		for (std::size_t k = 0; k < 4; ++k) {
			const std::uint16_t n = bankInfo.waveArchives[k];
			if (n == snd::noWaveArchive)
				continue;
			const std::uint16_t file = *archive->waveArchives()[n];
			if (!waves.contains(file))
				waves[file] = *snd::readWaveArchive(*archive->file(file));
			song.waves[k] = &waves[file];
		}
		auto r = audio::Player(song, 0).render(out);
		if (!r) {
			std::fprintf(stderr, "audio_test: sequence %zu: %s\n", i, r.error().message.c_str());
		}
		played += r.has_value();
		failed += !r;
	}
	PT_CHECK(failed == 0);
	std::printf("audio_test: player's ROM: %zu sequences played, %zu failed\n", played, failed);
}

}  // namespace

int main() {
	emptySong();
	playsNoteForItsLength();
	holdsLengthZeroUntilWaveEnds();
	restsBeforeNote();
	tempoScalesTime();
	sameWhateverTheBufferSize();
	pans();
	squareAndNoise();
	tunes();
	mono();
	callsAndReturns();
	opensTracks();
	randomIsSeeded();
	refusesWhatItDoesNotPlay();
	loadsFromArchive();
	writesWav();
	playersRom();
	return test::finish("audio_test");
}
