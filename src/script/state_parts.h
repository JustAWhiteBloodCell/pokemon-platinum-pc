#pragma once

// The helpers the script state's save and load share (state.cpp and the state_*.cpp files); not for other code.
#include <cstddef>
#include <cstdint>
#include <expected>
#include <initializer_list>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "script/state.h"

namespace pt::script::state_parts {

inline std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

// The message's marks, a bit each in one byte.
constexpr std::uint8_t kOtherGlyphsBit = 1, kAtOnceBit = 2, kUnhurriedBit = 4;
// More contexts or waiting sounds than these in a save is damage, not a state the game reaches.
constexpr std::uint32_t kMostContexts = 64;
constexpr std::uint32_t kMostSounds = 4096;

constexpr unsigned kByteBits = 8;

inline void put(std::vector<std::uint8_t> &out, std::uint64_t value, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(value >> (kByteBits * static_cast<unsigned>(i))));
	}
}

// Flags packed in one byte, the first in bit 0.
inline std::uint8_t packed(std::initializer_list<bool> bits) {
	unsigned byte = 0, at = 0;
	for (const bool b : bits) {
		byte |= (b ? 1u : 0u) << at++;
	}
	return static_cast<std::uint8_t>(byte);
}

// Unpacks `byte` into `bits`, the first from bit 0; false when a bit past them is set.
inline bool unpack(std::uint64_t byte, std::initializer_list<bool *> bits) {
	unsigned at = 0;
	for (bool *b : bits) {
		*b = (byte >> at++ & 1) != 0;
	}
	return byte >> at == 0;
}

// Reads that fail once past the end, so a short or damaged save is refused rather than read beyond.
struct Reader {
	std::span<const std::uint8_t> bytes;
	std::size_t at = 0;
	bool past = false;

	std::uint64_t get(int count) {
		if (past || bytes.size() - at < static_cast<std::size_t>(count)) {
			past = true;
			return 0;
		}
		std::uint64_t value = 0;
		for (int i = 0; i < count; ++i) {
			value |= std::uint64_t{bytes[at++]} << (kByteBits * static_cast<unsigned>(i));
		}
		return value;
	}
};

// The state's six parts, saved and loaded in this order by state.cpp's save and load, each named for the field it
// starts at: the variables and contexts, the bag's changes, the fade, the ribbons given, the records screen, and the
// Battle Frontier's scene.
void saveContexts(std::vector<std::uint8_t> &out, const ScriptState &s);
Result<void> loadContexts(Reader &r, ScriptState &s);
void saveItems(std::vector<std::uint8_t> &out, const ScriptState &s);
Result<void> loadItems(Reader &r, ScriptState &s);
void saveMail(std::vector<std::uint8_t> &out, const ScriptState &s);
Result<void> loadMail(Reader &r, ScriptState &s);
void saveCapsules(std::vector<std::uint8_t> &out, const ScriptState &s);  // state_capsules.cpp, after the mail
Result<void> loadCapsules(Reader &r, ScriptState &s);
void saveScreens(std::vector<std::uint8_t> &out, const ScriptState &s);
Result<void> loadScreens(Reader &r, ScriptState &s);
void saveRibbons(std::vector<std::uint8_t> &out, const ScriptState &s);
Result<void> loadRibbons(Reader &r, ScriptState &s);
void saveRecords(std::vector<std::uint8_t> &out, const ScriptState &s);
Result<void> loadRecords(Reader &r, ScriptState &s);
void saveFrontier(std::vector<std::uint8_t> &out, const ScriptState &s);
// A facility's foe member, and the Battle Castle's part of the Frontier's state (state_castle.cpp).
void putMon(std::vector<std::uint8_t> &out, const TowerFoeMon &p);
void getMon(Reader &r, TowerFoeMon &p);
// A copy of a party member (Battle Castle, Arcade); getMember is false for a bad mark.
void putMember(std::vector<std::uint8_t> &out, const FacilityMember &p);
bool getMember(Reader &r, FacilityMember &p);
void putCastle(std::vector<std::uint8_t> &out, const frontier::State &f);
Result<void> getCastle(Reader &r, frontier::State &f);
// The Battle Arcade's work block (state_arcade.cpp).
void putArcade(std::vector<std::uint8_t> &out, const frontier::State &f);
Result<void> getArcade(Reader &r, frontier::State &f);
void putFacilityBattle(std::vector<std::uint8_t> &out, const frontier::State &f);
Result<void> getFacilityBattle(Reader &r, frontier::State &f);
Result<void> loadFrontier(Reader &r, ScriptState &s);

}  // namespace pt::script::state_parts
