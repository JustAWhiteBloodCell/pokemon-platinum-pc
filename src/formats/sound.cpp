#include "formats/sound.h"

#include <algorithm>
#include <format>
#include <set>
#include <string>
#include <string_view>

namespace pt::formats::sound {

namespace {

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

bool tagIs(Bytes b, std::size_t at, std::string_view tag) {
	return rom::fits(b, at, 4) && std::string_view(reinterpret_cast<const char *>(b.data()) + at, 4) == tag;
}

// The common header of a file inside the archive and its one DATA block. Returns the DATA block's data.
Result<Bytes> dataBlock(Bytes file, std::string_view tag) {
	if (!tagIs(file, 0, tag) || !rom::fits(file, 0, 24) || file[4] != 0xFF || file[5] != 0xFE ||
		rom::le32(file, 8) != file.size() || rom::le16(file, 12) != 16 || rom::le16(file, 14) != 1) {
		return fail(std::string(tag) + ": header");
	}
	if (!tagIs(file, 16, "DATA") || rom::le32(file, 20) != file.size() - 16) {
		return fail(std::string(tag) + ": DATA block");
	}
	return file;
}

// The standard IMA ADPCM tables (the 4-bit kind the console decodes in hardware).
constexpr std::array<std::int16_t, 89> imaSteps{
	7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
	31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
	130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
	544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
	2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
	9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
constexpr std::array<int, 8> imaIndex{-1, -1, -1, -1, 2, 4, 6, 8};

Result<Sound> readSound(Bytes f, std::size_t at, SoundKind kind) {
	if (!rom::fits(f, at, 10)) {
		return fail("bank: sound past the end");
	}
	Sound s;
	s.kind = kind;
	s.wave = rom::le16(f, at);
	const std::uint16_t slot = rom::le16(f, at + 2);
	s.baseKey = f[at + 4];
	s.attack = f[at + 5];
	s.decay = f[at + 6];
	s.sustain = f[at + 7];
	s.release = f[at + 8];
	s.pan = f[at + 9];
	if (std::max({s.baseKey, s.attack, s.decay, s.sustain, s.release, s.pan}) >= 128) {
		return fail("bank: a sound value of 128 or more");
	}
	if ((kind == SoundKind::Wave && slot >= 4) || (kind == SoundKind::Square && (s.wave > 6 || slot != 0))) {
		return fail("bank: wave archive slot or square duty");
	}
	s.slot = static_cast<std::uint8_t>(kind == SoundKind::Wave ? slot : 0);
	return s;
}

// A region: a 2-byte type, then a sound (drum sets and key splits).
Result<Sound> readRegion(Bytes f, std::size_t at) {
	if (!rom::fits(f, at, 12)) {
		return fail("bank: region past the end");
	}
	const std::uint16_t kind = rom::le16(f, at);
	if (kind > 3) {
		return fail("bank: region type " + std::to_string(kind));
	}
	return readSound(f, at + 2, static_cast<SoundKind>(kind));
}

}  // namespace

Result<Archive> Archive::read(Bytes b) {
	if (!tagIs(b, 0, "SDAT") || !rom::fits(b, 0, 0x40) || b[4] != 0xFF || b[5] != 0xFE ||
		rom::le32(b, 8) != b.size() || rom::le16(b, 12) != 0x40 || rom::le16(b, 14) != 4) {
		return fail("sound archive: header");
	}
	std::array<rom::Range, 4> blocks{};
	constexpr std::array<std::string_view, 4> tags{"SYMB", "INFO", "FAT ", "FILE"};
	for (std::size_t k = 0; k < 4; ++k) {
		const std::uint32_t o = rom::le32(b, 16 + 8 * k), s = rom::le32(b, 20 + 8 * k);
		if (s < 8 || !rom::fits(b, o, s) || !tagIs(b, o, tags[k])) {
			return fail("sound archive: block " + std::string(tags[k]));
		}
		blocks[k] = {o, o + s};
	}
	Archive a;
	a.data_ = b;
	const Bytes info = b.subspan(blocks[1].start, blocks[1].size());
	if (!rom::fits(info, 0, 40)) {
		return fail("sound archive: INFO head");
	}
	// Each list: a count and record offsets from INFO's start, 0 for an empty slot.
	auto list = [&](std::size_t kind, std::size_t size, auto &&readOne) -> Result<void> {
		const std::uint32_t at = rom::le32(info, 8 + 4 * kind);
		if (!rom::fits(info, at, 4) || !rom::fits(info, at + 4, std::size_t{rom::le32(info, at)} * 4)) {
			return fail("sound archive: INFO list " + std::to_string(kind));
		}
		for (std::uint32_t i = 0, n = rom::le32(info, at); i < n; ++i) {
			const std::uint32_t r = rom::le32(info, at + 4 + 4 * i);
			if (r != 0 && !rom::fits(info, r, size)) {
				return fail("sound archive: INFO record past the block");
			}
			readOne(r == 0 ? std::optional<std::size_t>{} : std::optional<std::size_t>{r});
		}
		return {};
	};
	auto seqs = list(0, 12, [&](std::optional<std::size_t> r) {
		if (!r) {
			a.sequences_.emplace_back();
			return;
		}
		a.sequences_.push_back(SequenceInfo{rom::le16(info, *r), rom::le16(info, *r + 4), info[*r + 6], info[*r + 7],
											info[*r + 8], info[*r + 9]});
	});
	auto banks = list(2, 12, [&](std::optional<std::size_t> r) {
		if (!r) {
			a.banks_.emplace_back();
			return;
		}
		BankInfo bank{rom::le16(info, *r), {}};
		for (std::size_t k = 0; k < 4; ++k) {
			bank.waveArchives[k] = rom::le16(info, *r + 4 + 2 * k);
		}
		a.banks_.push_back(bank);
	});
	auto waves = list(3, 4, [&](std::optional<std::size_t> r) {
		a.waveArchives_.push_back(r ? std::optional<std::uint16_t>{rom::le16(info, *r)} : std::nullopt);
	});
	if (!seqs || !banks || !waves) {
		return fail(!seqs ? seqs.error().message : !banks ? banks.error().message : waves.error().message);
	}
	const Bytes fat = b.subspan(blocks[2].start, blocks[2].size());
	const std::size_t n = rom::fits(fat, 8, 4) ? rom::le32(fat, 8) : 0;
	if (!rom::fits(fat, 12, n * 16)) {
		return fail("sound archive: FAT");
	}
	for (std::size_t i = 0; i < n; ++i) {
		const std::uint32_t o = rom::le32(fat, 12 + 16 * i), s = rom::le32(fat, 16 + 16 * i);
		if (o < blocks[3].start || !rom::fits(b, o, s) || o + s > blocks[3].end) {
			return fail("sound archive: file " + std::to_string(i) + " outside FILE");
		}
		a.files_.push_back({o, o + s});
	}
	for (const auto &s : a.sequences_) {
		if (s && (s->file >= n || s->bank >= a.banks_.size())) {
			return fail("sound archive: a sequence's file or bank");
		}
	}
	for (const auto &bank : a.banks_) {
		if (bank && bank->file >= n) {
			return fail("sound archive: a bank's file");
		}
	}
	for (const auto &w : a.waveArchives_) {
		if (w && *w >= n) {
			return fail("sound archive: a wave archive's file");
		}
	}
	return a;
}

Result<Bytes> Archive::file(std::size_t index) const {
	if (index >= files_.size()) {
		return fail("sound archive: no file " + std::to_string(index));
	}
	return data_.subspan(files_[index].start, files_[index].size());
}

const Sound *Instrument::soundFor(std::uint8_t key) const {
	for (const Region &r : regions) {
		if (key <= r.top) {
			return r.sound.kind == SoundKind::None ? nullptr : &r.sound;
		}
	}
	return nullptr;
}

Result<Sequence> readSequence(Bytes file) {
	auto f = dataBlock(file, "SSEQ");
	if (!f) {
		return std::unexpected(f.error());
	}
	if (!rom::fits(file, 24, 4) || rom::le32(file, 24) != 28 || file.size() < 29) {
		return fail("SSEQ: events offset");
	}
	return Sequence{std::vector<std::uint8_t>(file.begin() + 28, file.end())};
}

namespace {

struct Walker {
	bool active = false;
	std::uint32_t pc = 0, wait = 0;
	std::vector<std::uint32_t> calls;
	bool noteWait = true;
	std::uint16_t program = 0;
	std::int8_t transpose = 0;
	// The cycle its channel's wave ends, while a note of length 0 holds it (kForever for a wave that loops).
	std::optional<std::uint64_t> heldUntil;
	// Each jump taken, as its target, then the calls it was taken in: a track that takes one twice repeats for ever.
	std::set<std::vector<std::uint32_t>> jumps;
};

constexpr std::uint64_t kForever = ~std::uint64_t{0};

// A safety bound on a walk, past any sequence that ends: over two hours at the slowest tempo the ROM uses.
constexpr std::uint64_t kMostTicks = 1u << 20;
constexpr std::size_t kCommandsPerTick = 4096;

// Runs one track's commands for a tick until it waits or ends; true when it is found to loop. Only what decides
// timing is kept.
Result<bool> walkTrack(const std::vector<std::uint8_t> &e, std::array<Walker, 16> &tracks, std::size_t t,
					   std::uint16_t &tempo, std::uint64_t now, const NoteCycles &noteCycles) {
	Walker &w = tracks[t];
	for (std::size_t n = 0; n < kCommandsPerTick; ++n) {
		if (!w.active || w.wait > 0 || w.heldUntil) {
			return false;
		}
		std::uint32_t pc = w.pc;
		bool bad = false;
		auto u8 = [&]() -> std::uint32_t {
			if (pc >= e.size()) {
				bad = true;
				return 0;
			}
			return e[pc++];
		};
		auto fixed = [&](int bytes) {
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
		const std::uint32_t cmd = u8();
		if (cmd >= 0xA0 && cmd <= 0xA2) {
			return fail(std::format("sequence: command {:#04x} makes the length known only as it plays", cmd));
		}
		if (cmd < 0x80) {
			(void)u8();
			const std::uint32_t length = varlen();
			if (w.noteWait) {
				w.wait = length;
			}
			if (w.noteWait && length == 0 && !bad) {
				if (!noteCycles) {
					return fail("sequence: a note held until its wave ends, and no waves to time it");
				}
				const auto key = static_cast<std::uint8_t>(std::clamp(static_cast<int>(cmd) + w.transpose, 0, 127));
				auto cycles = noteCycles(w.program, key);
				if (!cycles) {
					return std::unexpected(cycles.error());
				}
				w.heldUntil = *cycles ? now + **cycles : kForever;
			}
		} else if (cmd == 0x80) {
			w.wait = varlen();
		} else if (cmd == 0x81) {
			w.program = static_cast<std::uint16_t>(varlen());
		} else if (cmd == 0xC3) {
			w.transpose = static_cast<std::int8_t>(u8());
		} else if (cmd == 0x93) {
			const std::size_t which = u8() % tracks.size();
			const std::uint32_t at = fixed(3);
			tracks[which] = Walker{true, at, 0, {}, true, 0, 0, {}, {}};
		} else if (cmd == 0x94) {
			pc = fixed(3);
			std::vector<std::uint32_t> taken{pc};
			taken.insert(taken.end(), w.calls.begin(), w.calls.end());
			if (!bad && !w.jumps.insert(std::move(taken)).second) {
				return true;
			}
		} else if (cmd == 0x95) {
			const std::uint32_t at = fixed(3);
			if (w.calls.size() >= 3) {
				return fail(std::format("sequence: track {} calls over 3 deep", t));
			}
			w.calls.push_back(pc);
			pc = at;
		} else if (cmd == 0xC7) {
			w.noteWait = u8() != 0;
		} else if (cmd >= 0xC0 && cmd <= 0xD7) {
			(void)u8();
		} else if (cmd == 0xE1) {
			tempo = static_cast<std::uint16_t>(fixed(2));
		} else if (cmd == 0xE0 || cmd == 0xE3 || cmd == 0xFE) {
			(void)fixed(2);
		} else if (cmd == 0xFD) {
			if (w.calls.empty()) {
				w.active = false;
			} else {
				pc = w.calls.back();
				w.calls.pop_back();
			}
		} else if (cmd == 0xFF) {
			w.active = false;
		} else {
			return fail(std::format("sequence: command {:#04x} has no known timing", cmd));
		}
		if (bad) {
			return fail(std::format("sequence: track {} reads past the end", t));
		}
		w.pc = pc;
	}
	return fail(std::format("sequence: track {} runs {} commands without waiting", t, kCommandsPerTick));
}

}  // namespace

Result<std::optional<std::uint32_t>> updatesToEnd(const Sequence &sequence, const NoteCycles &noteCycles) {
	std::array<Walker, 16> tracks{};
	tracks[0].active = true;
	std::uint16_t tempo = 120;
	// The first tick comes in the first update: the counter starts full (sound.md, Length).
	std::uint32_t counter = 240, updates = 0;
	for (std::uint64_t ticks = 0; ticks < kMostTicks;) {
		++updates;
		for (; counter >= 240; counter -= 240, ++ticks) {
			const std::uint64_t now = std::uint64_t{updates} * updateCycles;
			for (std::size_t t = 0; t < tracks.size(); ++t) {
				Walker &w = tracks[t];
				if (w.active && w.heldUntil) {
					if (*w.heldUntil == kForever) {
						return std::nullopt;
					}
					if (now < *w.heldUntil) {
						continue;
					}
					w.heldUntil.reset();
				}
				if (w.active && w.wait > 0 && --w.wait > 0) {
					continue;
				}
				auto loops = walkTrack(sequence.events, tracks, t, tempo, now, noteCycles);
				if (!loops) {
					return std::unexpected(loops.error());
				}
				if (*loops) {
					return std::nullopt;
				}
			}
			if (std::ranges::none_of(tracks, [](const Walker &w) { return w.active; })) {
				return updates;
			}
		}
		if (tempo == 0) {
			return std::nullopt;
		}
		counter += tempo;
	}
	return std::nullopt;
}

std::uint16_t cryNumber(std::uint16_t species, std::uint8_t form) {
	constexpr std::uint16_t kShaymin = 492, kSkyCry = 494;
	constexpr std::uint8_t kSky = 1;
	return species == kShaymin && form == kSky ? kSkyCry : species;
}

std::size_t cryBank(std::uint16_t species) { return species == 0 || species > 0x1EF ? 1 : species; }

NoteCycles waveCycles(const Archive &archive, std::size_t bank) {
	return [&archive, bank](std::uint16_t program, std::uint8_t key) -> Result<std::optional<std::uint64_t>> {
		const auto &banks = archive.banks();
		if (bank >= banks.size() || !banks[bank]) {
			return fail(std::format("bank {} is not in the archive", bank));
		}
		auto file = archive.file(banks[bank]->file);
		auto read = file ? readBank(*file) : std::unexpected(file.error());
		if (!read) {
			return std::unexpected(read.error());
		}
		const Sound *sound = program < read->instruments.size() ? read->instruments[program].soundFor(key) : nullptr;
		if (sound == nullptr || sound->kind != SoundKind::Wave) {
			return fail(std::format("bank {}: program {} key {} plays no wave", bank, program, key));
		}
		if (sound->baseKey != key) {
			return fail(std::format("bank {}: program {} plays key {} off its base key {}", bank, program, key,
									sound->baseKey));
		}
		const std::uint16_t slot = banks[bank]->waveArchives[sound->slot];
		const auto &archives = archive.waveArchives();
		if (slot >= archives.size() || !archives[slot]) {
			return fail(std::format("bank {}: wave archive {} is not in the archive", bank, slot));
		}
		auto waves = archive.file(*archives[slot]);
		auto decoded = waves ? readWaveArchive(*waves) : std::unexpected(waves.error());
		if (!decoded) {
			return std::unexpected(decoded.error());
		}
		if (sound->wave >= decoded->size()) {
			return fail(std::format("wave archive {} has no wave {}", slot, sound->wave));
		}
		const Wave &w = (*decoded)[sound->wave];
		if (w.loops) {
			return std::optional<std::uint64_t>{};
		}
		// Each sample lasts `timer` ticks of the half-speed clock: twice as many cycles.
		return std::optional<std::uint64_t>{2ull * w.timer * w.samples.size()};
	};
}

Result<Bank> readBank(Bytes file) {
	auto f = dataBlock(file, "SBNK");
	if (!f) {
		return std::unexpected(f.error());
	}
	if (!rom::fits(file, 56, 4)) {
		return fail("SBNK: instrument count");
	}
	const std::size_t n = rom::le32(file, 56);
	if (!rom::fits(file, 60, n * 4)) {
		return fail("SBNK: instrument table past the end");
	}
	Bank bank;
	for (std::size_t i = 0; i < n; ++i) {
		const std::uint8_t type = file[60 + 4 * i];
		const std::size_t at = rom::le16(file, 61 + 4 * i);
		Instrument inst;
		if (type >= 1 && type <= 3) {
			auto s = readSound(file, at, static_cast<SoundKind>(type));
			if (!s) {
				return std::unexpected(s.error());
			}
			inst.regions.push_back({127, *s});
		} else if (type == 16) {
			if (!rom::fits(file, at, 2) || file[at] > file[at + 1] || file[at + 1] >= 128) {
				return fail("SBNK: drum set keys");
			}
			const std::uint8_t low = file[at], high = file[at + 1];
			if (low > 0) {
				inst.regions.push_back({static_cast<std::uint8_t>(low - 1), Sound{}});
			}
			for (unsigned k = low; k <= high; ++k) {
				auto s = readRegion(file, at + 2 + 12 * (k - low));
				if (!s) {
					return std::unexpected(s.error());
				}
				inst.regions.push_back({static_cast<std::uint8_t>(k), *s});
			}
		} else if (type == 17) {
			if (!rom::fits(file, at, 8)) {
				return fail("SBNK: key split tops");
			}
			std::size_t next = at + 8;
			for (std::size_t k = 0; k < 8 && file[at + k] != 0; ++k) {
				const std::uint8_t top = file[at + k];
				if (top >= 128 || (!inst.regions.empty() && top <= inst.regions.back().top)) {
					return fail("SBNK: key split tops do not rise");
				}
				auto s = readRegion(file, next);
				if (!s) {
					return std::unexpected(s.error());
				}
				inst.regions.push_back({top, *s});
				next += 12;
			}
			if (inst.regions.empty()) {
				return fail("SBNK: key split without regions");
			}
		} else if (type != 0) {
			return fail("SBNK: instrument type " + std::to_string(type));
		}
		bank.instruments.push_back(std::move(inst));
	}
	return bank;
}

Result<std::vector<std::int16_t>> decodeAdpcm(Bytes data) {
	if (data.size() < 4 || data[2] > 88) {
		return fail("ADPCM: head");
	}
	std::int32_t sample = static_cast<std::int16_t>(rom::le16(data, 0));
	int index = data[2];
	std::vector<std::int16_t> out;
	out.reserve((data.size() - 4) * 2);
	for (std::size_t i = 4; i < data.size(); ++i) {
		for (int half = 0; half < 2; ++half) {
			const unsigned code = (data[i] >> (4 * half)) & 0xF;
			const std::int32_t step = imaSteps[static_cast<std::size_t>(index)];
			std::int32_t diff = step >> 3;
			if ((code & 1) != 0) diff += step >> 2;
			if ((code & 2) != 0) diff += step >> 1;
			if ((code & 4) != 0) diff += step;
			sample = (code & 8) != 0 ? std::max(sample - diff, -0x7FFF) : std::min(sample + diff, 0x7FFF);
			index = std::clamp(index + imaIndex[code & 7], 0, 88);
			out.push_back(static_cast<std::int16_t>(sample));
		}
	}
	return out;
}

Result<std::vector<Wave>> readWaveArchive(Bytes file) {
	auto f = dataBlock(file, "SWAR");
	if (!f) {
		return std::unexpected(f.error());
	}
	if (!rom::fits(file, 56, 4)) {
		return fail("SWAR: wave count");
	}
	const std::size_t n = rom::le32(file, 56);
	if (!rom::fits(file, 60, n * 4)) {
		return fail("SWAR: wave table past the end");
	}
	std::vector<Wave> out;
	for (std::size_t i = 0; i < n; ++i) {
		const std::size_t at = rom::le32(file, 60 + 4 * i);
		if (!rom::fits(file, at, 12)) {
			return fail("SWAR: wave " + std::to_string(i) + " head");
		}
		Wave w;
		const std::uint8_t encoding = file[at];
		if (encoding > 2 || file[at + 1] > 1) {
			return fail("SWAR: wave encoding or loop flag");
		}
		w.encoding = static_cast<Encoding>(encoding);
		w.loops = file[at + 1] == 1;
		w.rate = rom::le16(file, at + 2);
		w.timer = rom::le16(file, at + 4);
		const std::uint64_t startWords = rom::le16(file, at + 6), lengthWords = rom::le32(file, at + 8);
		const std::uint64_t bytes = 4 * (startWords + lengthWords);
		if (w.rate == 0 || bytes > file.size() || !rom::fits(file, at + 12, static_cast<std::size_t>(bytes))) {
			return fail("SWAR: wave " + std::to_string(i) + " data");
		}
		const Bytes data = file.subspan(at + 12, static_cast<std::size_t>(bytes));
		switch (w.encoding) {
		case Encoding::Pcm8:
			for (std::uint8_t v : data) {
				w.samples.push_back(static_cast<std::int16_t>(static_cast<std::int8_t>(v) * 256));
			}
			w.loopStart = static_cast<std::uint32_t>(startWords * 4);
			w.loopLength = static_cast<std::uint32_t>(lengthWords * 4);
			break;
		case Encoding::Pcm16:
			for (std::size_t k = 0; k + 1 < data.size(); k += 2) {
				w.samples.push_back(static_cast<std::int16_t>(rom::le16(data, k)));
			}
			w.loopStart = static_cast<std::uint32_t>(startWords * 2);
			w.loopLength = static_cast<std::uint32_t>(lengthWords * 2);
			break;
		case Encoding::Adpcm: {
			if (startWords == 0) {
				return fail("SWAR: ADPCM loop inside its head");
			}
			auto decoded = decodeAdpcm(data);
			if (!decoded) {
				return std::unexpected(decoded.error());
			}
			w.samples = std::move(*decoded);
			w.loopStart = static_cast<std::uint32_t>((startWords - 1) * 8);
			w.loopLength = static_cast<std::uint32_t>(lengthWords * 8);
			break;
		}
		}
		out.push_back(std::move(w));
	}
	return out;
}

}  // namespace pt::formats::sound
