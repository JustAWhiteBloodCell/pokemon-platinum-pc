#include "audio/player.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace pt::audio {

namespace {

namespace fs = formats::sound;

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

// The sequencer updates every 64 x 2,728 cycles of the 33,513,982 Hz clock, about 192 times a second
// (docs/re/sound.md, Harness questions). Tempo is added each update; a tick passes at every 240.
constexpr std::uint64_t kClock = 33513982;
constexpr std::uint64_t kUpdateCycles = 64 * 2728;
constexpr std::uint32_t kTickAt = 240;
// A track that runs this many commands without waiting is stuck in a loop.
constexpr int kCommandsPerTick = 4096;
constexpr int kCentre = 64;     // a pan's middle, of 0 (left) to 127
constexpr double kSilent = 72;  // dB of attenuation at which a released channel stops

std::string hex(unsigned v) {
	constexpr char digits[] = "0123456789abcdef";
	return std::string("0x") + digits[(v >> 4) & 0xF] + digits[v & 0xF];
}

double square(double x) { return x * x; }

}  // namespace

Song LoadedSong::song() const {
	Song s{&sequence, &bank, {}, volume};
	for (std::size_t k = 0; k < 4; ++k) {
		s.waves[k] = waves[k] ? &*waves[k] : nullptr;
	}
	return s;
}

Result<LoadedSong> loadSong(const fs::Archive &archive, std::size_t index, std::optional<std::size_t> bankIndex) {
	if (index >= archive.sequences().size() || !archive.sequences()[index]) {
		return fail("no sequence " + std::to_string(index) + " in the sound archive");
	}
	const fs::SequenceInfo &info = *archive.sequences()[index];
	const std::size_t banked = bankIndex.value_or(info.bank);
	if (banked >= archive.banks().size() || !archive.banks()[banked]) {
		return fail("sequence " + std::to_string(index) + ": its bank " + std::to_string(banked) + " is empty");
	}
	const fs::BankInfo &bankInfo = *archive.banks()[banked];
	LoadedSong out;
	out.volume = info.volume;
	auto sequenceFile = archive.file(info.file);
	auto bankFile = archive.file(bankInfo.file);
	if (!sequenceFile || !bankFile) {
		return fail(!sequenceFile ? sequenceFile.error().message : bankFile.error().message);
	}
	auto sequence = fs::readSequence(*sequenceFile);
	auto bank = fs::readBank(*bankFile);
	if (!sequence || !bank) {
		return fail(!sequence ? sequence.error().message : bank.error().message);
	}
	out.sequence = std::move(*sequence);
	out.bank = std::move(*bank);
	for (std::size_t k = 0; k < 4; ++k) {
		const std::uint16_t n = bankInfo.waveArchives[k];
		if (n == fs::noWaveArchive) {
			continue;
		}
		if (n >= archive.waveArchives().size() || !archive.waveArchives()[n]) {
			return fail("bank " + std::to_string(banked) + ": wave archive " + std::to_string(n) + " missing");
		}
		auto file = archive.file(*archive.waveArchives()[n]);
		if (!file) {
			return std::unexpected(file.error());
		}
		auto waves = fs::readWaveArchive(*file);
		if (!waves) {
			return std::unexpected(waves.error());
		}
		out.waves[k] = std::move(*waves);
	}
	return out;
}

Result<LoadedSong> loadCry(const fs::Archive &archive, std::uint16_t species) {
	return loadSong(archive, fs::crySequence, fs::cryBank(species));
}

Player::Player(const Song &song, std::uint32_t seed) : song_(song), rng_(seed) {
	tracks_[0].active = song.sequence != nullptr;
}

std::uint32_t Player::random() {
	rng_ = rng_ * 1103515245u + 12345u;
	return rng_ >> 16;
}

bool Player::finished() const {
	return std::none_of(tracks_.begin(), tracks_.end(), [](const Track &t) { return t.active; }) &&
		   std::none_of(channels_.begin(), channels_.end(), [](const Channel &c) { return c.active; });
}

Result<void> Player::render(std::span<std::int16_t> stereo) {
	if (error_) {
		std::fill(stereo.begin(), stereo.end(), std::int16_t{0});
		return std::unexpected(*error_);
	}
	for (std::size_t i = 0; i + 1 < stereo.size(); i += 2) {
		// Updates due by this sample: the update count times its length in samples, in whole clock cycles.
		while (updates_ * kUpdateCycles * kSampleRate <= samples_ * kClock) {
			if (auto u = update(); !u) {
				error_ = u.error();
				std::fill(stereo.begin() + static_cast<std::ptrdiff_t>(i), stereo.end(), std::int16_t{0});
				return u;
			}
			++updates_;
		}
		double left = 0, right = 0;
		for (Channel &c : channels_) {
			if (!c.active) {
				continue;
			}
			double value = 0;
			if (c.sound.kind == fs::SoundKind::Wave) {
				const std::uint64_t at = c.position >> 32;
				value = c.wave->samples[static_cast<std::size_t>(at)] / 32768.0;
			} else if (c.sound.kind == fs::SoundKind::Square) {
				value = ((c.position >> 32) % 8) <= c.sound.wave ? 0.5 : -0.5;
			} else {
				value = (c.noise & 1) != 0 ? 0.5 : -0.5;
			}
			left += value * c.gainLeft;
			right += value * c.gainRight;
			// Advance; a wave past its end loops or stops, noise steps its register once a step.
			const std::uint64_t before = c.position >> 32;
			c.position += c.step;
			if (c.sound.kind == fs::SoundKind::Wave) {
				const std::uint64_t end = std::uint64_t{c.wave->loopStart} + c.wave->loopLength;
				const std::uint64_t size = std::min<std::uint64_t>(end, c.wave->samples.size());
				while ((c.position >> 32) >= size && c.active) {
					if (c.wave->loops && c.wave->loopLength > 0) {
						c.position -= std::uint64_t{c.wave->loopLength} << 32;
					} else {
						c.active = false;
					}
				}
			} else if (c.sound.kind == fs::SoundKind::Noise) {
				for (std::uint64_t k = before; k < (c.position >> 32); ++k) {
					const bool bit = (c.noise & 1) != 0;
					c.noise = static_cast<std::uint16_t>(c.noise >> 1);
					if (bit) {
						c.noise ^= 0x6000;
					}
				}
			}
		}
		const auto out = [](double v) {
			return static_cast<std::int16_t>(std::clamp(std::lround(v * 0.5 * 32767), -32768L, 32767L));
		};
		stereo[i] = out(left);
		stereo[i + 1] = out(right);
		++samples_;
	}
	return {};
}

Result<void> Player::update() {
	tempoCounter_ += tempo_;
	while (tempoCounter_ >= kTickAt) {
		tempoCounter_ -= kTickAt;
		if (auto t = tick(); !t) {
			return t;
		}
	}
	for (Channel &c : channels_) {
		if (c.active) {
			stepEnvelope(c);
		}
		if (c.active) {
			setGain(c);
		}
	}
	return {};
}

// Volumes multiply as squares of their 0-127 values, pan splits power (our own curves, sound.md).
void Player::setGain(Channel &c) {
	const Track &t = tracks_[c.track];
	const double envelope = c.attacking ? c.level : std::pow(10.0, -c.attenuation / 20);
	const double gain = envelope * square(c.velocity / 127.0) * square(t.volume / 127.0) *
						square(t.expression / 127.0) * square(song_.volume / 127.0);
	const int pan = mono_ ? kCentre : std::clamp(int{c.sound.pan} + int{t.pan} - kCentre + pan_, 0, 127);
	c.gainLeft = gain * std::sqrt((127 - pan) / 127.0);
	c.gainRight = gain * std::sqrt(pan / 127.0);
}

Result<void> Player::tick() {
	++ticks_;
	for (Channel &c : channels_) {
		if (c.active && c.held && c.gate > 0 && --c.gate == 0) {
			c.held = false;
		}
	}
	for (std::size_t t = 0; t < kTracks; ++t) {
		Track &track = tracks_[t];
		if (!track.active) {
			continue;
		}
		if (track.wait > 0 && --track.wait > 0) {
			continue;
		}
		if (track.waitNote) {
			const auto sounding = [&](const Channel &c) { return c.active && c.track == t && c.age == *track.waitNote; };
			if (std::ranges::any_of(channels_, sounding)) {
				continue;
			}
			track.waitNote.reset();
		}
		if (auto r = runTrack(t); !r) {
			return r;
		}
	}
	return {};
}

// The envelope, our own curve: attack rises linearly, decay and release fall linearly in dB (sound.md).
void Player::stepEnvelope(Channel &c) {
	const fs::Sound &s = c.sound;
	if (c.attacking) {
		c.level = s.attack >= 127 ? 1.0 : c.level + 1.0 / (127 - s.attack);
		if (c.level >= 1.0) {
			c.attacking = false;
			c.attenuation = 0;
		}
		if (c.held) {
			return;
		}
	}
	if (c.held) {
		const double target = s.sustain == 0 ? kSilent : -20 * std::log10(s.sustain / 127.0);
		c.attenuation = std::min(target, c.attenuation + 96.0 / ((127 - s.decay) * 2 + 1));
		return;
	}
	if (c.attacking) {
		c.attacking = false;
		c.attenuation = -20 * std::log10(std::max(c.level, 1e-4));
	}
	c.attenuation += 96.0 / ((127 - s.release) * 2 + 1);
	if (c.attenuation >= kSilent) {
		c.active = false;
	}
}

void Player::setPitch(Channel &c) {
	const Track &t = tracks_[c.track];
	const double bend = t.bend * t.bendRange / 127.0 + pitch_ / kPitchPerSemitone;
	if (c.sound.kind == fs::SoundKind::Wave) {
		const double semitones = int{c.key} - int{c.sound.baseKey} + bend;
		const double step = c.wave->rate * std::exp2(semitones / 12) / kSampleRate;
		c.step = static_cast<std::uint64_t>(std::llround(step * 4294967296.0));
	} else {
		// Square waves and noise: key 69 is 440 Hz, 8 steps a period (sound.md).
		const double hz = 440 * std::exp2((int{c.key} - 69 + bend) / 12);
		c.step = static_cast<std::uint64_t>(std::llround(hz * 8 / kSampleRate * 4294967296.0));
	}
}

Result<void> Player::noteOn(std::size_t t, std::uint8_t key, std::uint8_t velocity, std::uint32_t length) {
	const fs::Bank &bank = *song_.bank;
	const Track &track = tracks_[t];
	if (track.program >= bank.instruments.size()) {
		return {};  // an empty program plays nothing
	}
	const fs::Sound *sound = bank.instruments[track.program].soundFor(key);
	if (sound == nullptr) {
		return {};
	}
	const fs::Wave *wave = nullptr;
	if (sound->kind == fs::SoundKind::Wave) {
		const auto *waves = song_.waves[sound->slot];
		if (waves == nullptr || sound->wave >= waves->size()) {
			return fail("program " + std::to_string(track.program) + " plays a wave that is not loaded");
		}
		wave = &(*waves)[sound->wave];
		if (wave->samples.empty()) {
			return {};
		}
	}
	// A free channel, else the quietest released one, else the oldest.
	auto pick = std::find_if(channels_.begin(), channels_.end(), [](const Channel &c) { return !c.active; });
	if (pick == channels_.end()) {
		pick = std::min_element(channels_.begin(), channels_.end(), [](const Channel &a, const Channel &b) {
			return std::pair{a.held, a.age} < std::pair{b.held, b.age};
		});
	}
	Channel &c = *pick;
	c = Channel{};
	c.active = true;
	c.track = t;
	c.sound = *sound;
	c.wave = wave;
	c.key = key;
	c.velocity = velocity;
	// Length 0 on a wave that plays once holds until the wave ends (sound.md, Cries).
	const bool untilEnd = length == 0 && wave != nullptr && !(wave->loops && wave->loopLength > 0);
	c.gate = untilEnd ? 0 : std::max<std::uint32_t>(length, 1);
	c.age = ++notes_;
	if (untilEnd && track.noteWait) {
		tracks_[t].waitNote = c.age;
	}
	setPitch(c);
	return {};
}

Result<void> Player::runTrack(std::size_t t) {
	Track &track = tracks_[t];
	const std::vector<std::uint8_t> &e = song_.sequence->events;
	auto byte = [&](std::uint32_t at) -> Result<std::uint8_t> {
		if (at >= e.size()) {
			return fail("track " + std::to_string(t) + " reads past the sequence's end");
		}
		return e[at];
	};
	for (int n = 0; n < kCommandsPerTick && track.active && track.wait == 0 && !track.waitNote; ++n) {
		std::uint32_t pc = track.pc;
		auto first = byte(pc++);
		if (!first) {
			return std::unexpected(first.error());
		}
		std::uint8_t cmd = *first;
		std::uint8_t prefix = 0;
		while (cmd == 0xA0 || cmd == 0xA1 || cmd == 0xA2) {
			if (cmd == 0xA2) {
				return fail("command 0xa2 (if) is not played: the ROM never uses it");
			}
			prefix = cmd;
			auto next = byte(pc++);
			if (!next) {
				return std::unexpected(next.error());
			}
			cmd = *next;
		}
		bool bad = false;
		auto u8 = [&]() -> std::uint32_t {
			auto v = byte(pc++);
			bad = bad || !v;
			return v ? *v : 0;
		};
		auto fixed = [&](int bytes) -> std::uint32_t {
			std::uint32_t v = 0;
			for (int k = 0; k < bytes; ++k) {
				v |= u8() << (8 * k);
			}
			return v;
		};
		auto varlen = [&]() -> std::uint32_t {
			std::uint32_t v = 0;
			for (int k = 0; k < 4; ++k) {
				const std::uint32_t b = u8();
				v = v << 7 | (b & 0x7F);
				if (b < 0x80) {
					return v;
				}
			}
			bad = true;
			return 0;
		};
		// The last argument, or what a prefix puts in its place: a random value between two bounds, or a variable.
		auto last = [&](auto &&normal) -> std::int32_t {
			if (prefix == 0xA0) {
				const auto lo = static_cast<std::int16_t>(fixed(2)), hi = static_cast<std::int16_t>(fixed(2));
				return hi <= lo ? lo : lo + static_cast<std::int32_t>(random() % static_cast<std::uint32_t>(hi - lo + 1));
			}
			if (prefix == 0xA1) {
				return variables_[u8() % variables_.size()];
			}
			return static_cast<std::int32_t>(normal());
		};
		auto clamp7 = [](std::int32_t v) { return static_cast<std::uint8_t>(std::clamp(v, 0, 127)); };
		if (cmd < 0x80) {
			const std::uint8_t velocity = clamp7(static_cast<std::int32_t>(u8()));
			const auto length = static_cast<std::uint32_t>(std::max(0, last(varlen)));
			if (bad) {
				return fail("track " + std::to_string(t) + ": a note past the sequence's end");
			}
			track.pc = pc;
			if (auto on = noteOn(t, clamp7(cmd + track.transpose), velocity, length); !on) {
				return on;
			}
			if (track.noteWait) {
				track.wait = length;
			}
			continue;
		}
		std::int32_t value = 0;
		switch (cmd) {
		case 0x80: value = last(varlen); track.wait = static_cast<std::uint32_t>(std::max(0, value)); break;
		case 0x81: value = last(varlen); track.program = static_cast<std::uint16_t>(value); break;
		case 0x93: {
			const std::uint32_t which = u8() % kTracks, at = fixed(3);
			tracks_[which] = Track{};
			tracks_[which].active = true;
			tracks_[which].pc = at;
			break;
		}
		case 0x94: pc = fixed(3); break;
		case 0x95: {
			const std::uint32_t at = fixed(3);
			if (track.calls.size() >= 3) {
				return fail("track " + std::to_string(t) + ": calls nested over 3 deep");
			}
			track.calls.push_back(pc);
			pc = at;
			break;
		}
		case 0xC0: track.pan = clamp7(last(u8)); break;
		case 0xC1: track.volume = clamp7(last(u8)); break;
		case 0xC3: track.transpose = static_cast<std::int8_t>(last(u8)); break;
		case 0xC4: track.bend = static_cast<std::int8_t>(last(u8)); break;
		case 0xC5: track.bendRange = static_cast<std::uint8_t>(last(u8)); break;
		case 0xC6: track.priority = static_cast<std::uint8_t>(last(u8)); break;
		case 0xC7: track.noteWait = last(u8) != 0; break;
		// Modulation depth, speed and range: read, not yet applied (sound.md, Harness questions).
		case 0xCA: case 0xCB: case 0xCD: (void)last(u8); break;
		case 0xD5: track.expression = clamp7(last(u8)); break;
		case 0xE1: tempo_ = static_cast<std::uint16_t>(last([&] { return fixed(2); })); break;
		// Sweep pitch: read, not yet applied.
		case 0xE3: (void)last([&] { return fixed(2); }); break;
		case 0xFD:
			if (track.calls.empty()) {
				track.active = false;
			} else {
				pc = track.calls.back();
				track.calls.pop_back();
			}
			break;
		case 0xFE: (void)fixed(2); break;
		case 0xFF: track.active = false; break;
		default:
			return fail("command " + hex(cmd) + " is not played: the ROM's sequences never use it (sound.md)");
		}
		if (bad) {
			return fail("track " + std::to_string(t) + ": command " + hex(cmd) + " past the sequence's end");
		}
		track.pc = pc;
		// Pitch follows bend and transpose changes for the track's sounding channels.
		if (cmd == 0xC4 || cmd == 0xC5) {
			for (Channel &c : channels_) {
				if (c.active && c.track == t) {
					setPitch(c);
				}
			}
		}
	}
	if (track.active && track.wait == 0 && !track.waitNote) {
		return fail("track " + std::to_string(t) + " runs " + std::to_string(kCommandsPerTick) + " commands without waiting");
	}
	return {};
}

std::vector<std::uint8_t> wav(std::span<const std::int16_t> stereo, std::uint32_t rate) {
	std::vector<std::uint8_t> out;
	auto put = [&](std::uint32_t v, int bytes) {
		for (int k = 0; k < bytes; ++k) {
			out.push_back(static_cast<std::uint8_t>(v >> (8 * k)));
		}
	};
	auto text = [&](const char *s) { out.insert(out.end(), s, s + 4); };
	const auto data = static_cast<std::uint32_t>(stereo.size() * 2);
	text("RIFF");
	put(36 + data, 4);
	text("WAVE");
	text("fmt ");
	put(16, 4);
	put(1, 2);
	put(2, 2);
	put(rate, 4);
	put(rate * 4, 4);
	put(4, 2);
	put(16, 2);
	text("data");
	put(data, 4);
	for (std::int16_t s : stereo) {
		put(static_cast<std::uint16_t>(s), 2);
	}
	return out;
}

}  // namespace pt::audio
