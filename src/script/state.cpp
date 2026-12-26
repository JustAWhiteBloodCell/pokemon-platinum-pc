#include "script/state.h"

#include <algorithm>
#include <format>
#include <utility>

#include "script/state_parts.h"

namespace pt::script {

using namespace state_parts;

namespace {

constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'S', 'C'};
constexpr std::uint32_t kVersion = 216;

// FNV-1a: enough to catch damage, not meant against tampering.
std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
	std::uint32_t hash = 2166136261u;
	for (const std::uint8_t byte : bytes) {
		hash = (hash ^ byte) * 16777619u;
	}
	return hash;
}

// The bytes around the body: the magic and version before it, the checksum after it.
constexpr int kVersionBytes = 4, kChecksumBytes = 4;

template <class State> auto slot(State &s, std::uint16_t id) -> decltype(&s.saved[0]) {
	if (id >= kFirstSaved && id < kFirstSaved + savedCount) {
		return &s.saved[static_cast<std::size_t>(id - kFirstSaved)];
	}
	if (id >= kFirstTemporary && id < kFirstTemporary + kTemporaryCount) {
		return &s.temporary[static_cast<std::size_t>(id - kFirstTemporary)];
	}
	return nullptr;
}

// The byte and bit of a flag, or null for an id outside both ranges. Bit n % 8 of byte n / 8, low bit first.
template <class State> auto flagByte(State &s, std::uint16_t id, std::uint8_t &bit) -> decltype(&s.flags[0]) {
	bit = static_cast<std::uint8_t>(1u << (id % kByteBits));
	if (id < savedFlagCount) {
		return &s.flags[id / kByteBits];
	}
	if (id >= kFirstTemporaryFlag && id < kFirstTemporaryFlag + kTemporaryFlagCount) {
		return &s.temporaryFlags[static_cast<std::size_t>(id - kFirstTemporaryFlag) / kByteBits];
	}
	return nullptr;
}

}  // namespace

Result<std::uint16_t> variable(const ScriptState &s, std::uint16_t id) {
	const std::uint16_t *v = slot(s, id);
	if (v == nullptr) {
		return fail(std::format("no variable {:#x}", id));
	}
	return *v;
}

Result<void> giftTaken(ScriptState &s, bool added) {
	if (!s.gift) {
		return fail("no Pokémon is being given");
	}
	s.gift.reset();
	s.giftAdded = added;
	return {};
}

Result<void> chooseStarter(ScriptState &s, std::uint8_t cursor) {
	if (!s.starterScreen) {
		return fail("no starter screen is open");
	}
	if (cursor >= kStarters.size()) {
		return fail(std::format("the starter screen has no cursor {}", cursor));
	}
	s.starterPick = kStarters[cursor];
	s.starterScreen = false;
	return {};
}

Result<void> choosePartyMember(ScriptState &s, std::optional<std::uint8_t> slot, bool summary) {
	if (!s.partyScreen) {
		return fail("no party screen is open");
	}
	if (summary && (!s.contestPick || !slot)) {
		return fail("a summary is picked only for a member on 404's or 656's screen");
	}
	if (s.contestPick) {
		s.contestPick->summary = summary;
	}
	if (slot && *slot >= kPartySize) {
		return fail(std::format("the party has no slot {}", *slot));
	}
	s.partyPick = slot.value_or(kNoPartyPick);
	s.partyScreen = false;
	return {};
}

Result<void> phraseWordsChosen(ScriptState &s, std::optional<std::array<std::uint16_t, 2>> words) {
	if (s.screen != Screen::PhraseWords) {
		return fail("580's screen is not open");
	}
	if (words) {
		for (std::size_t i = 0; i < words->size(); ++i) {
			if (auto set = setVariable(s, s.screenWords[i], (*words)[i]); !set) {
				return set;
			}
		}
		if (auto set = setVariable(s, s.screenVariable, 1); !set) {
			return set;
		}
	}
	s.screen.reset();
	return {};
}

Result<void> phraseWordChosen(ScriptState &s, std::optional<std::uint16_t> word) {
	if (s.screen != Screen::PhraseWord) {
		return fail("579's screen is not open");
	}
	if (word) {
		if (auto set = setVariable(s, s.screenWords[0], *word).and_then([&] { return setVariable(s, s.screenVariable, 1); });
			!set) {
			return set;
		}
	}
	s.screen.reset();
	return {};
}

Result<void> groupNamed(ScriptState &s, std::optional<GroupText> name) {
	if (s.screen != Screen::GroupName || !s.groups) {
		return fail("541's name entry is not open");
	}
	if (name && (*name)[0] != kGroupNameEnd) {
		const bool used = std::ranges::any_of(*s.groups, [&](const GroupRecord &g) { return g.group == *name; });
		constexpr std::uint16_t kStored = 0, kUsed = 2;
		if (!used) {
			(*s.groups)[0].group = *name;
		}
		if (auto set = setVariable(s, s.screenVariable, used ? kUsed : kStored); !set) {
			return set;
		}
	}
	s.screen.reset();
	return {};
}

Result<void> nameChosen(ScriptState &s, bool written) {
	if (!s.naming || s.naming->closed) {
		return fail("no naming screen is open");
	}
	s.naming->closed = true;
	s.naming->written = written;
	return {};
}

Result<void> tradeMade(ScriptState &s, std::uint16_t given, std::uint16_t received, std::vector<std::uint16_t> nickname,
					   std::vector<std::uint16_t> trainerName) {
	if (!s.tradeDemo || s.tradeDemo->made) {
		return fail("no trade is asked for");
	}
	if (nickname.size() > kTradeNameLength || trainerName.size() > kTradeNameLength) {
		return fail("a trade's name is too long for the demo");
	}
	TradeDemo &d = *s.tradeDemo;
	d.made = true;
	d.given = given;
	d.received = received;
	d.nickname = std::move(nickname);
	d.trainerName = std::move(trainerName);
	return {};
}

void tradeFrame(ScriptState &s) {
	if (!s.tradeDemo || !s.tradeDemo->made) {
		return;
	}
	if (++s.tradeDemo->frames >= kTradeFrames - 1) {
		s.tradeDemo.reset();
	}
}

Result<void> setVariable(ScriptState &s, std::uint16_t id, std::uint16_t value) {
	std::uint16_t *v = slot(s, id);
	if (v == nullptr) {
		return fail(std::format("no variable {:#x}", id));
	}
	*v = value;
	return {};
}

Result<std::uint16_t> value(const ScriptState &s, std::uint16_t operand) {
	// Past the temporaries the game's lookup finds no variable and the operand is the number itself
	// (game-scripts.md, Values).
	if (operand < kFirstSaved || operand >= kFirstTemporary + kTemporaryCount) {
		return operand;
	}
	return variable(s, operand);
}

Result<bool> flag(const ScriptState &s, std::uint16_t id) {
	std::uint8_t bit = 0;
	const std::uint8_t *byte = flagByte(s, id, bit);
	if (byte == nullptr) {
		return fail(std::format("no flag {:#x}", id));
	}
	return id != 0 && (*byte & bit) != 0;
}

Result<void> setFlag(ScriptState &s, std::uint16_t id, bool on) {
	std::uint8_t bit = 0;
	std::uint8_t *byte = flagByte(s, id, bit);
	if (byte == nullptr) {
		return fail(std::format("no flag {:#x}", id));
	}
	if (id == 0) {
		return {};
	}
	*byte = static_cast<std::uint8_t>(on ? *byte | bit : *byte & ~bit);
	return {};
}

std::vector<std::uint8_t> save(const ScriptState &s) {
	std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
	put(out, kVersion, kVersionBytes);
	saveContexts(out, s);
	saveItems(out, s);
	saveScreens(out, s);
	saveMail(out, s);
	saveCapsules(out, s);
	saveRibbons(out, s);
	saveRecords(out, s);
	saveFrontier(out, s);
	put(out, checksum(out), kChecksumBytes);
	return out;
}

Result<ScriptState> load(std::span<const std::uint8_t> bytes) {
	constexpr std::size_t kFraming = kMagic.size() + std::size_t{kVersionBytes} + std::size_t{kChecksumBytes};
	if (bytes.size() < kFraming ||
		!std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) {
		return fail("not a script state");
	}
	const auto body = bytes.first(bytes.size() - std::size_t{kChecksumBytes});
	Reader end{bytes, bytes.size() - std::size_t{kChecksumBytes}};
	if (end.get(kChecksumBytes) != checksum(body)) {
		return fail("the script state is damaged");
	}
	Reader r{body, kMagic.size()};
	if (r.get(kVersionBytes) != kVersion) {
		return fail("a script state of another version");
	}
	ScriptState s;
	if (auto read = loadContexts(r, s); !read) {
		return std::unexpected(read.error());
	}
	if (auto read = loadItems(r, s); !read) {
		return std::unexpected(read.error());
	}
	if (auto read = loadScreens(r, s); !read) {
		return std::unexpected(read.error());
	}
	if (auto read = loadMail(r, s); !read) {
		return std::unexpected(read.error());
	}
	if (auto read = loadCapsules(r, s); !read) {
		return std::unexpected(read.error());
	}
	if (auto read = loadRibbons(r, s); !read) {
		return std::unexpected(read.error());
	}
	if (auto read = loadRecords(r, s); !read) {
		return std::unexpected(read.error());
	}
	if (auto read = loadFrontier(r, s); !read) {
		return std::unexpected(read.error());
	}
	if (r.past || r.at != body.size()) {
		return fail("the script state has the wrong length");
	}
	return s;
}

}  // namespace pt::script
