#pragma once

// Synthetic sound files laid out as docs/re/sound.md says: a sound archive, sequences, banks and wave archives.
// No game data: every byte is made here.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "rom_fixture.h"

namespace pt::test::sound {

// A file of the archive: the common header and one DATA block holding `data`.
inline Blob file(const std::string &tag, const Blob &data) {
	Blob b = text(tag);
	append16(b, 0xFEFF);
	append16(b, 0x0100);
	append32(b, static_cast<std::uint32_t>(data.size() + 24));
	append16(b, 16);
	append16(b, 1);
	Blob d = text("DATA");
	b.insert(b.end(), d.begin(), d.end());
	append32(b, static_cast<std::uint32_t>(data.size() + 8));
	b.insert(b.end(), data.begin(), data.end());
	return b;
}

inline Blob sequence(const Blob &events) {
	Blob d;
	append32(d, 28);
	d.insert(d.end(), events.begin(), events.end());
	return file("SSEQ", d);
}

struct Sound {
	std::uint16_t wave = 0, slot = 0;
	std::uint8_t baseKey = 60, attack = 127, decay = 127, sustain = 127, release = 127, pan = 64;
};

inline void appendSound(Blob &b, const Sound &s) {
	append16(b, s.wave);
	append16(b, s.slot);
	for (std::uint8_t v : {s.baseKey, s.attack, s.decay, s.sustain, s.release, s.pan}) {
		b.push_back(v);
	}
}

// An instrument: its type and the bytes its record points at.
struct Instrument {
	std::uint8_t type = 0;
	Blob data;
};

inline Instrument single(std::uint8_t type, const Sound &s) {
	Instrument i{type, {}};
	appendSound(i.data, s);
	return i;
}

// A key split: regions up to each top key, each a sound of `type`.
inline Instrument split(const std::vector<std::pair<std::uint8_t, Sound>> &regions, std::uint16_t type = 1) {
	Instrument i{17, Blob(8, 0)};
	for (std::size_t k = 0; k < regions.size(); ++k) {
		i.data[k] = regions[k].first;
		append16(i.data, type);
		appendSound(i.data, regions[k].second);
	}
	return i;
}

inline Instrument drums(std::uint8_t low, const std::vector<Sound> &keys) {
	Instrument i{16, {low, static_cast<std::uint8_t>(low + keys.size() - 1)}};
	for (const Sound &s : keys) {
		append16(i.data, 1);
		appendSound(i.data, s);
	}
	return i;
}

inline Blob bank(const std::vector<Instrument> &instruments) {
	Blob d(32, 0);
	append32(d, static_cast<std::uint32_t>(instruments.size()));
	std::size_t at = 60 + 4 * instruments.size();  // instrument data follows the table, offsets from the file's start
	for (const Instrument &i : instruments) {
		d.push_back(i.type);
		append16(d, i.type == 0 ? 0 : static_cast<std::uint32_t>(at));
		d.push_back(0);
		at += i.data.size();
	}
	for (const Instrument &i : instruments) {
		d.insert(d.end(), i.data.begin(), i.data.end());
	}
	return file("SBNK", d);
}

struct Wave {
	std::uint8_t encoding = 0;
	bool loops = false;
	std::uint16_t rate = 8192;
	std::uint16_t loopStartWords = 0;
	Blob data;  // a whole number of words
};

inline Blob waveArchive(const std::vector<Wave> &waves) {
	Blob d(32, 0);
	append32(d, static_cast<std::uint32_t>(waves.size()));
	std::size_t at = 60 + 4 * waves.size();
	for (const Wave &w : waves) {
		append32(d, static_cast<std::uint32_t>(at));
		at += 12 + w.data.size();
	}
	for (const Wave &w : waves) {
		d.push_back(w.encoding);
		d.push_back(w.loops ? 1 : 0);
		append16(d, w.rate);
		append16(d, static_cast<std::uint32_t>(16756991 / w.rate));
		append16(d, w.loopStartWords);
		append32(d, static_cast<std::uint32_t>(w.data.size() / 4 - w.loopStartWords));
		d.insert(d.end(), w.data.begin(), w.data.end());
	}
	return file("SWAR", d);
}

// A PCM8 wave of `words` words: a square of period 16 samples at full scale.
inline Wave squareWave(std::size_t words, bool loops = true) {
	Wave w;
	w.loops = loops;
	for (std::size_t k = 0; k < words * 4; ++k) {
		w.data.push_back(k % 16 < 8 ? 0x7F : 0x81);
	}
	return w;
}

struct Archive {
	struct Seq {
		std::uint16_t file, bank;
		std::uint8_t volume = 127;
	};
	struct Bank {
		std::uint16_t file;
		std::array<std::uint16_t, 4> waves{0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
	};
	std::vector<Seq> sequences;
	std::vector<Bank> banks;
	std::vector<std::uint16_t> waveArchives;  // their files
	std::vector<Blob> files;
};

// The archive: header, SYMB, INFO (8 lists), FAT and FILE, files 32-aligned.
inline Blob archive(const Archive &a) {
	Blob symb = text("SYMB");
	append32(symb, 8);
	Blob info = text("INFO");
	append32(info, 0);
	info.resize(64, 0);
	auto list = [&](std::size_t kind, std::size_t count, std::size_t recordSize, auto &&write) {
		put32(info, 8 + 4 * kind, static_cast<std::uint32_t>(info.size()));
		append32(info, static_cast<std::uint32_t>(count));
		const std::size_t table = info.size();
		info.resize(table + 4 * count, 0);
		for (std::size_t i = 0; i < count; ++i) {
			put32(info, table + 4 * i, static_cast<std::uint32_t>(info.size()));
			const std::size_t at = info.size();
			write(i);
			info.resize(at + recordSize, 0);
		}
	};
	list(0, a.sequences.size(), 12, [&](std::size_t i) {
		const auto &s = a.sequences[i];
		append16(info, s.file);
		append16(info, 0);
		append16(info, s.bank);
		info.insert(info.end(), {s.volume, 64, 64, 0, 0, 0});
	});
	list(1, 0, 0, [](std::size_t) {});
	list(2, a.banks.size(), 12, [&](std::size_t i) {
		append16(info, a.banks[i].file);
		append16(info, 0);
		for (std::uint16_t w : a.banks[i].waves) {
			append16(info, w);
		}
	});
	list(3, a.waveArchives.size(), 4, [&](std::size_t i) {
		append16(info, a.waveArchives[i]);
		append16(info, 0);
	});
	for (std::size_t kind = 4; kind < 8; ++kind) {
		list(kind, 0, 0, [](std::size_t) {});
	}
	put32(info, 4, static_cast<std::uint32_t>(info.size()));

	const std::size_t symbAt = 0x40, infoAt = symbAt + symb.size(), fatAt = infoAt + info.size();
	const std::size_t fatSize = 12 + 16 * a.files.size(), fileAt = fatAt + fatSize;
	Blob fat = text("FAT ");
	append32(fat, static_cast<std::uint32_t>(fatSize));
	append32(fat, static_cast<std::uint32_t>(a.files.size()));
	Blob block = text("FILE");
	append32(block, 0);
	append32(block, static_cast<std::uint32_t>(a.files.size()));
	append32(block, 0);
	for (const Blob &f : a.files) {
		while ((fileAt + block.size()) % 32 != 0) {
			block.push_back(0);
		}
		append32(fat, static_cast<std::uint32_t>(fileAt + block.size()));
		append32(fat, static_cast<std::uint32_t>(f.size()));
		append32(fat, 0);
		append32(fat, 0);
		block.insert(block.end(), f.begin(), f.end());
	}
	put32(block, 4, static_cast<std::uint32_t>(block.size()));

	Blob b = text("SDAT");
	append16(b, 0xFEFF);
	append16(b, 0x0100);
	append32(b, static_cast<std::uint32_t>(fileAt + block.size()));
	append16(b, 0x40);
	append16(b, 4);
	for (auto [at, size] : {std::pair{symbAt, symb.size()}, {infoAt, info.size()}, {fatAt, fatSize}, {fileAt, block.size()}}) {
		append32(b, static_cast<std::uint32_t>(at));
		append32(b, static_cast<std::uint32_t>(size));
	}
	b.resize(0x40, 0);
	for (const Blob *part : {&symb, &info, &fat, &block}) {
		b.insert(b.end(), part->begin(), part->end());
	}
	return b;
}

}  // namespace pt::test::sound
